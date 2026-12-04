/* Drawing the valley: one lit shader (sun, sky and fill light, baked sun shadows, distance haze,
   filmic tone mapping), a sky shader (gradient, sun, moon), and the few things that move. */
#define RAYMATH_STATIC_INLINE
#include "game.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include "external/glad.h"
#endif

#define RGB(r, g, b) ((Color){ r, g, b, 255 })
#define SHADOW_RES  4096
#define SHADOW_SLOT 10

/* shared by both fragment shaders: colour space and the ACES filmic curve */
#define GLSL_TONE \
    "vec3 lin(vec3 c){ return mix(c*0.0773993808, pow(c*0.9478672986 + 0.0521327014, vec3(2.4)), step(0.04045, c)); }\n" \
    "vec3 srgb(vec3 c){ return mix(c*12.92, 1.055*pow(c, vec3(0.41666)) - 0.055, step(0.0031308, c)); }\n" \
    "vec3 fit(vec3 v){ vec3 a = v*(v + 0.0245786) - 0.000090537; vec3 b = v*(0.983729*v + 0.4329510) + 0.238081; return a/b; }\n" \
    "vec3 tone(vec3 c){\n" \
    "  c = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777)*(c/0.6);\n" \
    "  c = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602)*fit(c);\n" \
    "  return srgb(clamp(c, 0.0, 1.0)); }\n" \
    "const vec3 SUN = vec3(-0.76846, 0.52057, 0.37183);\n" \
    "const vec3 MOON = vec3(0.39801, 0.19901, -0.89553);\n"

/* meshMode 1: baked meshes with their own normals. meshMode 0: raylib's immediate shapes, already in
   world space, flat-shaded from screen-space derivatives. meshMode 2: immediate shapes that were
   recorded into a mesh (see RenderBakeBegin): placed by matModel, shaded like mode 0. */
static const char *VS =
    "#version 330\n"
    "in vec3 vertexPosition; in vec3 vertexNormal; in vec4 vertexColor;\n"
    "uniform mat4 mvp; uniform mat4 matModel; uniform float meshMode; uniform vec3 silhouette;\n"
    "out vec3 fragPos; out vec3 fragNormal; out vec4 fragColor;\n"
    "vec3 lin(vec3 c){ return mix(c*0.0773993808, pow(c*0.9478672986 + 0.0521327014, vec3(2.4)), step(0.04045, c)); }\n"
    "void main(){\n"
    "  fragPos = meshMode > 0.5 ? (matModel*vec4(vertexPosition, 1.0)).xyz : vertexPosition;\n"
    "  fragNormal = meshMode > 1.5 ? mat3(matModel)*vertexNormal : vertexNormal; fragColor = vec4(lin(vertexColor.rgb), vertexColor.a);\n"
    "  gl_Position = mvp*vec4(vertexPosition, 1.0);\n"
    /* the outline pass (RenderSilhouette): the same place on screen, but a little nearer the eye, so
       that only what stands well in front of the player, not the grass at their feet, counts as
       hiding them */
    "  if (silhouette.x > 0.5) { float w = max(gl_Position.w - 1.6, 0.6);\n"
    "    gl_Position = vec4(gl_Position.xy*(w/gl_Position.w), silhouette.y*w + silhouette.z, w); } }\n";
static const char *FS =
    "#version 330\n"
    "in vec3 fragPos; in vec3 fragNormal; in vec4 fragColor;\n"
    "uniform vec4 colDiffuse; uniform vec3 viewPos; uniform vec3 emissive; uniform mat4 lightVP; uniform sampler2DShadow shadowMap;\n"
    "uniform float meshMode; uniform float night; uniform float fogOn; uniform float shadowOn;\n"
    "uniform float roomMode; uniform vec3 silhouette; uniform float fade;\n"
    "out vec4 finalColor;\n"
    GLSL_TONE
    "const vec3 FILL = vec3(0.68399, 0.45599, -0.56999);\n"
    /* How much sun reaches p: nine lookups, each of which the graphics card answers with four texels
       of the shadow map compared and blended, so the edge is soft over 6 x 6 texels. */
    "float shadow(vec3 p, vec3 n){\n"
    "  vec4 q = lightVP*vec4(p + n*0.45, 1.0); vec3 s = q.xyz/q.w*0.5 + 0.5;\n"
    "  if (s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0 || s.z > 1.0) return 1.0;\n"
    "  vec2 tx = 2.0/vec2(textureSize(shadowMap, 0)); float lit = 0.0;\n"
    "  for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++)\n"
    "    lit += texture(shadowMap, vec3(s.xy + vec2(i, j)*tx, s.z - 0.0005));\n"
    "  return lit/9.0; }\n"
    "void main(){\n"
    /* laying down depth only (RenderFaded): the colour is not kept, so none is worked out */
    "  if (fade < 0.0) { finalColor = vec4(0.0); return; }\n"
    /* the player is never cut out of the scenery: where it hides them, their outline is drawn over
       it instead, a flat, half-dotted colour */
    "  if (silhouette.x > 0.5) {\n"
    "    ivec2 sp = ivec2(gl_FragCoord.xy); if (((sp.x + sp.y) & 1) == 0) discard;\n"
    "    finalColor = vec4(1.0, 0.93, 0.62, 1.0); return; }\n"
    /* a room is seen from outside its walls, like a doll's house: whatever faces away is left out */
    "  if (roomMode > 0.5 && dot(fragNormal, viewPos - fragPos) < 0.0) discard;\n"
    "  vec3 base = fragColor.rgb*lin(colDiffuse.rgb); float alpha = fragColor.a*colDiffuse.a;\n"
    "  vec3 n;\n"
    "  if (meshMode > 0.5 && meshMode < 1.5) n = normalize(fragNormal);\n"
    "  else { n = cross(dFdx(fragPos), dFdy(fragPos)); float l = length(n); n = (l > 1e-12) ? n/l : vec3(0.0, 1.0, 0.0);\n"
    "    if (dot(n, viewPos - fragPos) < 0.0) n = -n; }\n"
    "  float glass = step(0.97, alpha)*step(alpha, 0.99);\n"          /* window panes carry alpha 250 */
    "  alpha = mix(alpha, 1.0, glass);\n"
    "  float day = 1.0 - night, up = n.y*0.5 + 0.5;\n"
    "  float sun = day*max(dot(n, SUN), 0.0);\n"                   /* no sun to shade: at night, or facing away from it */
    "  float sh = (shadowOn > 0.5 && sun > 0.0) ? shadow(fragPos, n) : 1.0;\n"
    "  vec3 light = vec3(1.0, 0.791, 0.503)*(1.082*sh*sun)\n"
    "             + vec3(0.392, 0.578, 1.0)*(0.175*day)*max(dot(n, FILL), 0.0)\n"
    "             + vec3(0.231, 0.296, 1.0)*(0.350*night)*max(dot(n, MOON), 0.0)\n"
    "             + mix(vec3(0.0685, 0.195, 0.0252), vec3(0.716, 0.838, 1.0), up)*(0.2546 - 0.1655*night)\n"
    "             + vec3(mix(0.20, 0.36, up));\n"
    "  vec3 c = base*light + emissive + glass*night*vec3(1.5, 0.867, 0.176);\n"
    "  if (fogOn > 0.5) c = mix(c, mix(vec3(0.479, 0.716, 0.921), vec3(0.0080, 0.0103, 0.0648), night),\n"
    "                           clamp((length(viewPos - fragPos) - 480.0)/1270.0, 0.0, 1.0));\n"
    "  finalColor = vec4(tone(c), alpha*fade); }\n";

static const char *SKY_VS =
    "#version 330\n"
    "in vec3 vertexPosition; uniform mat4 mvp; out vec3 dir;\n"
    "void main(){ dir = vertexPosition; gl_Position = mvp*vec4(vertexPosition, 1.0); }\n";
static const char *SKY_FS =
    "#version 330\n"
    "in vec3 dir; uniform float night; uniform vec3 camRight; uniform vec3 camUp; out vec4 finalColor;\n"
    GLSL_TONE
    "void main(){\n"
    "  vec3 v = normalize(dir); float glow = 1.0 - night;\n"
    "  vec3 top = mix(vec3(0.0284, 0.168, 0.745), vec3(0.00091, 0.00121, 0.0116), night);\n"
    "  vec3 hor = mix(vec3(0.552, 0.807, 1.0), vec3(0.0116, 0.0152, 0.117), night);\n"
    "  vec3 c = mix(hor, top, pow(clamp(v.y*1.5, 0.0, 1.0), 0.55));\n"
    "  float sd = max(dot(v, SUN), 0.0);\n"
    "  c += glow*(vec3(1.0, 0.82, 0.55)*pow(sd, 8.0)*0.35 + vec3(1.0, 0.9, 0.7)*pow(sd, 64.0)*0.6\n"
    "           + vec3(1.0, 0.97, 0.85)*smoothstep(0.9985, 0.9992, sd)*3.0);\n"
    "  c = mix(c, hor*1.08, glow*smoothstep(0.25, 0.0, abs(v.y))*0.25);\n"
    "  if (sd > 0.5) {\n"                                               /* the sun's soft disc */
    "    float r = length(v/sd - SUN)*11.54; vec4 s = vec4(0.0);\n"
    "    if (r < 0.18) s = vec4(mix(vec3(1.0, 0.973, 0.831), vec3(1.0, 0.922, 0.644), r/0.18), 1.0);\n"
    "    else if (r < 0.24) s = mix(vec4(1.0, 0.922, 0.644, 1.0), vec4(1.0, 0.761, 0.305, 0.55), (r - 0.18)/0.06);\n"
    "    else if (r < 0.55) s = mix(vec4(1.0, 0.761, 0.305, 0.55), vec4(1.0, 0.644, 0.223, 0.12), (r - 0.24)/0.31);\n"
    "    else if (r < 1.0) s = mix(vec4(1.0, 0.644, 0.223, 0.12), vec4(1.0, 0.578, 0.188, 0.0), (r - 0.55)/0.45);\n"
    "    c = mix(c, s.rgb, s.a*glow); }\n"
    "  float md = dot(v, MOON);\n"
    "  if (md > 0.5) {\n"                                               /* crescent moon with a faint halo */
    "    vec3 p = v/md - MOON; vec2 uv = vec2(dot(p, camRight), dot(p, camUp))*13.64; float r = length(uv);\n"
    "    if (r < 1.0 && length(uv - vec2(0.234, 0.172)) > 0.453) {\n"
    "      if (r < 0.484) c = mix(c, vec3(1.0, 0.965, 0.686), night);\n"
    "      else c = mix(c, vec3(1.0, 0.956, 0.644), 0.35*(1.0 - (r - 0.469)/0.531)*night); } }\n"
    "  finalColor = vec4(tone(c), 1.0); }\n";

static Shader lit, sky;
static bool silhouetteOn;
static int locRoom, locSil, locFade, locView, locEmissive, locLightVP, locShadowMap, locMesh, locNight, locFog, locShadowOn;
static int locSkyNight, locSkyRight, locSkyUp;
static Material mat, skyMat, starMat;
static Mesh water, stars, cloud[NUM_CLOUDS], room[NUM_BUILDINGS], dome;
static bool loaded = false, shadowReady = false;
static unsigned shadowFbo, shadowTex;
static float nightT = 0;

static void SetF(int loc, float v) { SetShaderValue(lit, loc, &v, SHADER_UNIFORM_FLOAT); }
static void SetEmissive(float r, float g, float b) { float v[3] = { r, g, b }; SetShaderValue(lit, locEmissive, v, SHADER_UNIFORM_VEC3); }

void RenderInit(void) {
    lit = LoadShaderFromMemory(VS, FS);
    locView = GetShaderLocation(lit, "viewPos");
    locEmissive = GetShaderLocation(lit, "emissive");
    locLightVP = GetShaderLocation(lit, "lightVP");
    locShadowMap = GetShaderLocation(lit, "shadowMap");
    locMesh = GetShaderLocation(lit, "meshMode");
    locNight = GetShaderLocation(lit, "night");
    locFog = GetShaderLocation(lit, "fogOn");
    locShadowOn = GetShaderLocation(lit, "shadowOn");
    locRoom = GetShaderLocation(lit, "roomMode");
    locSil = GetShaderLocation(lit, "silhouette");
    locFade = GetShaderLocation(lit, "fade");
    SetF(locFade, 1);                               /* how solid: below 1 only for scenery that hides the player */
    sky = LoadShaderFromMemory(SKY_VS, SKY_FS);
    locSkyNight = GetShaderLocation(sky, "night");
    locSkyRight = GetShaderLocation(sky, "camRight");
    locSkyUp = GetShaderLocation(sky, "camUp");
    mat = LoadMaterialDefault();
    mat.shader = lit;
    skyMat = LoadMaterialDefault();
    skyMat.shader = sky;
    starMat = LoadMaterialDefault();
}

static Vector3 eyeAt;                               /* where the camera is (RenderLit) */
void RenderLit(Vector3 viewPos, bool world) {
    SetShaderValue(lit, locView, &viewPos, SHADER_UNIFORM_VEC3);
    eyeAt = viewPos;
    SetF(locNight, world ? nightT : 0);
    SetF(locFog, world ? 1 : 0);
    SetF(locShadowOn, world && shadowReady ? 1 : 0);
    SetF(locMesh, 0);
    SetEmissive(0, 0, 0);
    if (shadowReady) {
        int slot = SHADOW_SLOT;
        rlEnableShader(lit.id);
        rlActiveTextureSlot(SHADOW_SLOT);
        rlEnableTexture(shadowTex);
        rlSetUniform(locShadowMap, &slot, SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(0);
    }
}
void RenderBeginLit(void) { BeginShaderMode(lit); }
void RenderEndLit(void) { EndShaderMode(); }

static Mesh Upload(MeshBuf *b) {
    Mesh m = { 0 };
    m.vertexCount = b->count;
    m.triangleCount = b->count / 3;
    m.vertices = b->v; m.normals = b->n; m.colors = b->c;
    UploadMesh(&m, false);
    free(b->v); free(b->n); free(b->c); free(b->t);            /* the GPU has it now */
    m.vertices = NULL; m.normals = NULL; m.colors = NULL;
    b->v = b->n = b->t = NULL; b->c = NULL; b->count = b->cap = 0;
    return m;
}

/* ---------- the valley in chunks ---------- */
/* The ground, the scenery and the grass are each cut into square chunks, a mesh apiece, so that only
   the chunks the camera can see are sent to the graphics card. A triangle goes to the chunk its
   middle lies in; nothing about the triangles themselves changes. */
/* A chunk comes in two forms: as it is, and (scenery and grass) plainer, with fewer triangles, which
   is the one drawn when the whole chunk is further than LOD_DIST from the camera. */
#define LOD_DIST 130.0f
#define LOD_DIST_GROUND 80.0f
#define SKIRT    4.0f                                /* how far a chunk of ground hangs down round its rim */
typedef struct { Mesh mesh; unsigned ebo; int count; } Lod;  /* count: corners, three to a triangle */
typedef struct { Lod lod[2]; Vector3 mid; float r; } Chunk;  /* lod[1]: the plainer form, or lod[0] again where there is none */
typedef struct { Chunk *c; int n; bool plain; float far; } Chunked;     /* plain: lod[1] is a mesh of its own, drawn beyond far */
static Chunked terrain, scenery, grass;
static int chunksDrawn, chunksTotal, trisDrawn;

/* Scenery that can fade (see RenderFade) is found without looking: inside a chunk the triangles of
   one object lie side by side, and this table says where. Object i has the runs
   objRun[objAt[i]] .. objRun[objAt[i + 1] - 1], one for each chunk it reaches into. */
typedef struct { int obj, chunk, first, count; } ObjRun;     /* first and count are in corners */
static ObjRun *objRun;
static int objAt[MAX_OBJ + 2];
static const MeshBuf *sortBuf;
static const int *sortCell;
static int ByCellThenObj(const void *a, const void *b) {
    int s = *(const int *)a, t = *(const int *)b;
    if (sortCell[s] != sortCell[t]) return sortCell[s] - sortCell[t];
    float d = sortBuf->t[s * 9] - sortBuf->t[t * 9];
    return d < 0 ? -1 : d > 0 ? 1 : s - t;
}
static int ByObj(const void *a, const void *b) {
    const ObjRun *s = a, *t = b;
    return s->obj != t->obj ? s->obj - t->obj : s->chunk - t->chunk;
}

/* Triangles that meet at a corner share it: the same place, normal and colour are stored once, and
   a list of numbers says which three make each triangle. The ground is a grid, where six triangles
   meet at every corner, so the graphics card has a sixth of the corners to work out. Squeezes the
   mesh's corners down to the different ones and returns the list (count long). */
static unsigned *ShareCorners(Mesh *m, int count) {
    typedef struct { float v[3], n[3]; unsigned char c[4]; } Corner;
    unsigned *idx = malloc((count ? count : 1) * sizeof(unsigned));
    int size = 16, used = 0;
    while (size < count * 2) size *= 2;
    int *table = malloc(size * sizeof(int));
    memset(table, -1, size * sizeof(int));
    for (int i = 0; i < count; i++) {
        Corner k;
        memcpy(k.v, m->vertices + i * 3, 12); memcpy(k.n, m->normals + i * 3, 12); memcpy(k.c, m->colors + i * 4, 4);
        unsigned h = 2166136261u;
        for (int q = 0; q < (int)sizeof(Corner); q++) h = (h ^ ((const unsigned char *)&k)[q]) * 16777619u;
        int at = (int)(h & (unsigned)(size - 1));
        for (;; at = (at + 1) & (size - 1)) {
            int j = table[at];
            if (j < 0) break;
            if (!memcmp(k.v, m->vertices + j * 3, 12) && !memcmp(k.n, m->normals + j * 3, 12) && !memcmp(k.c, m->colors + j * 4, 4)) break;
        }
        if (table[at] < 0) {
            table[at] = used;
            memcpy(m->vertices + used * 3, k.v, 12); memcpy(m->normals + used * 3, k.n, 12); memcpy(m->colors + used * 4, k.c, 4);
            used++;
        }
        idx[i] = (unsigned)table[at];
    }
    free(table);
    m->vertexCount = used;
    return idx;
}
static void DrawRun(int first, int count) {
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, (const void *)((size_t)first * sizeof(unsigned)));
}

/* which square of the grid a triangle belongs to: the one the shape it is part of stands in, if it
   says, or else the one its middle lies in */
typedef struct { float x0, z0, size; int nx, nz; } Grid;
static int CellOf(const MeshBuf *b, int t, const Grid *g) {
    const float *v = b->v + t * 9, *a = b->t + t * 9;
    bool anchored = a[1] < NO_ANCHOR / 2;
    float x = anchored ? a[1] : (v[0] + v[3] + v[6]) / 3, z = anchored ? a[2] : (v[2] + v[5] + v[8]) / 3;
    int cx = (int)((x - g->x0) / g->size), cz = (int)((z - g->z0) / g->size);
    return (cz < 0 ? 0 : cz >= g->nz ? g->nz - 1 : cz) * g->nx + (cx < 0 ? 0 : cx >= g->nx ? g->nx - 1 : cx);
}
/* sorts the triangles of b into the chunks' meshes (form `which`); slot says which chunk a square is */
static void FillChunks(Chunked *out, int which, const MeshBuf *b, const Grid *g, const int *slot, bool objects) {
    int tris = b->count / 3, n = 0, runs = 0;
    int *cell = malloc((tris + 1) * sizeof(int)), *order = malloc((tris + 1) * sizeof(int));
    for (int t = 0; t < tris; t++) {
        cell[t] = slot[CellOf(b, t, g)];
        if (cell[t] < 0) continue;
        order[n++] = t;
        out->c[cell[t]].lod[which].mesh.triangleCount++;
    }
    for (int k = 0; k < out->n; k++) {
        Mesh *m = &out->c[k].lod[which].mesh;
        if (!m->triangleCount) continue;
        m->vertices = MemAlloc(m->triangleCount * 9 * sizeof(float));
        m->normals = MemAlloc(m->triangleCount * 9 * sizeof(float));
        m->colors = MemAlloc(m->triangleCount * 12);
    }
    if (objects) {                                  /* each object's triangles together, and a note of where */
        sortBuf = b; sortCell = cell;
        qsort(order, n, sizeof(int), ByCellThenObj);
        objRun = malloc((n + 1) * sizeof(ObjRun));  /* far more than needed; cut to size below */
    }
    for (int i = 0; i < n; i++) {                   /* vertexCount doubles as the fill mark */
        int t = order[i], k = cell[t];
        Mesh *m = &out->c[k].lod[which].mesh;
        memcpy(m->vertices + m->vertexCount * 3, b->v + t * 9, 9 * sizeof(float));
        memcpy(m->normals + m->vertexCount * 3, b->n + t * 9, 9 * sizeof(float));
        memcpy(m->colors + m->vertexCount * 4, b->c + t * 12, 12);
        int obj = objects ? (int)b->t[t * 9] : 0;
        if (obj > 0 && obj <= MAX_OBJ) {
            if (runs && objRun[runs - 1].obj == obj && objRun[runs - 1].chunk == k) objRun[runs - 1].count += 3;
            else objRun[runs++] = (ObjRun){ obj, k, m->vertexCount, 3 };
        }
        m->vertexCount += 3;
    }
    if (objects) {
        qsort(objRun, runs, sizeof(ObjRun), ByObj);
        objRun = realloc(objRun, (runs ? runs : 1) * sizeof(ObjRun));
        for (int i = 0, r = 0; i <= MAX_OBJ + 1; i++) {
            while (r < runs && objRun[r].obj < i) r++;
            objAt[i] = r;
        }
    }
    free(cell); free(order);
}
/* Where a chunk of ground in one form lies next to one in the other, their rims do not quite meet:
   one has points along it that the other skips. So every chunk of ground gets a skirt, a strip hanging
   down from its rim (the edges that only one of its triangles has), coloured and lit like the rim,
   and whatever shows through a gap is more ground. */
typedef struct { float a[3], b[3]; int from, to; } Edge;
static int ByEdge(const void *a, const void *b) { return memcmp(a, b, 6 * sizeof(float)); }
static void AddSkirt(Mesh *m) {
    int n = m->vertexCount, rim = 0;
    Edge *e = malloc((n + 1) * sizeof(Edge));
    for (int i = 0; i < n; i++) {
        int j = i - i % 3 + (i + 1) % 3;
        const float *p = m->vertices + i * 3, *q = m->vertices + j * 3;
        bool swap = memcmp(p, q, 3 * sizeof(float)) > 0;
        memcpy(e[i].a, swap ? q : p, 3 * sizeof(float)); memcpy(e[i].b, swap ? p : q, 3 * sizeof(float));
        e[i].from = i; e[i].to = j;
    }
    qsort(e, n, sizeof(Edge), ByEdge);
    for (int i = 0; i < n; i++) {
        bool same = (i > 0 && !ByEdge(&e[i], &e[i - 1])) || (i + 1 < n && !ByEdge(&e[i], &e[i + 1]));
        if (!same) e[rim++] = e[i];
    }
    m->vertices = MemRealloc(m->vertices, (n + rim * 6) * 3 * sizeof(float));
    m->normals = MemRealloc(m->normals, (n + rim * 6) * 3 * sizeof(float));
    m->colors = MemRealloc(m->colors, (n + rim * 6) * 4);
    for (int i = 0; i < rim; i++) {
        static const int FROM[6] = { 0, 1, 1, 0, 1, 0 }, DOWN[6] = { 0, 0, 1, 0, 1, 1 };
        for (int k = 0; k < 6; k++) {
            int src = FROM[k] ? e[i].to : e[i].from, at = n + i * 6 + k;
            memcpy(m->vertices + at * 3, m->vertices + src * 3, 3 * sizeof(float));
            memcpy(m->normals + at * 3, m->normals + src * 3, 3 * sizeof(float));
            memcpy(m->colors + at * 4, m->colors + src * 4, 4);
            if (DOWN[k]) m->vertices[at * 3 + 1] -= SKIRT;
        }
    }
    m->vertexCount = n + rim * 6;
    m->triangleCount = m->vertexCount / 3;
    free(e);
}
static void FreeBuf(MeshBuf *b) {
    free(b->v); free(b->n); free(b->c); free(b->t);
    b->v = b->n = b->t = NULL; b->c = NULL; b->count = b->cap = 0;
}
/* b: the triangles as they are; far: the plainer form of the same things, or NULL. objects: note
   where each object's triangles end up (ObjRun). */
static Chunked UploadChunks(MeshBuf *b, MeshBuf *far, float size, bool objects, bool skirts) {
    Chunked out = { 0 };
    int tris = b->count / 3;
    if (tris == 0) return out;
    float x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;
    for (int i = 0; i < b->count; i++) {
        x0 = fminf(x0, b->v[i * 3]); x1 = fmaxf(x1, b->v[i * 3]);
        z0 = fminf(z0, b->v[i * 3 + 2]); z1 = fmaxf(z1, b->v[i * 3 + 2]);
    }
    Grid g = { x0, z0, size, (int)((x1 - x0) / size) + 1, (int)((z1 - z0) / size) + 1 };
    int *slot = malloc(g.nx * g.nz * sizeof(int));
    memset(slot, -1, g.nx * g.nz * sizeof(int));
    for (int t = 0; t < tris; t++) {
        int k = CellOf(b, t, &g);
        if (slot[k] < 0) slot[k] = out.n++;
    }
    out.c = calloc(out.n, sizeof(Chunk));
    out.plain = far != NULL;
    out.far = LOD_DIST;
    if (far) FillChunks(&out, 1, far, &g, slot, false);
    FillChunks(&out, 0, b, &g, slot, objects);
    for (int k = 0; k < out.n; k++) {
        Chunk *c = &out.c[k];
        Vector3 lo = { 1e30f, 1e30f, 1e30f }, hi = { -1e30f, -1e30f, -1e30f };
        for (int i = 0; i < c->lod[0].mesh.vertexCount; i++) {
            Vector3 p = { c->lod[0].mesh.vertices[i * 3], c->lod[0].mesh.vertices[i * 3 + 1], c->lod[0].mesh.vertices[i * 3 + 2] };
            lo = Vector3Min(lo, p); hi = Vector3Max(hi, p);
        }
        c->mid = Vector3Scale(Vector3Add(lo, hi), 0.5f);
        c->r = Vector3Distance(lo, hi) * 0.5f;
        for (int w = 0; w < (far ? 2 : 1); w++) {
            Lod *l = &c->lod[w];
            if (skirts && l->mesh.vertexCount) AddSkirt(&l->mesh);
            l->count = l->mesh.vertexCount;
            if (!l->count) continue;
            unsigned *idx = ShareCorners(&l->mesh, l->count);
            UploadMesh(&l->mesh, false);
            rlEnableVertexArray(l->mesh.vaoId);
            glGenBuffers(1, &l->ebo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, l->ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(l->count * sizeof(unsigned)), idx, GL_STATIC_DRAW);
            rlDisableVertexArray();
            free(idx);
            MemFree(l->mesh.vertices); MemFree(l->mesh.normals); MemFree(l->mesh.colors);     /* the GPU has it now */
            l->mesh.vertices = l->mesh.normals = NULL; l->mesh.colors = NULL;
        }
        if (!far) c->lod[1] = c->lod[0];
    }
    free(slot);
    FreeBuf(b);
    if (far) FreeBuf(far);
    return out;
}

/* raylib's DrawMesh sets the shader up afresh on every call, which adds up over a hundred chunks. So
   it is called once, on a mesh with nothing in it, and what it left in the shader is reused: after
   that a chunk, or a part of one, costs no more than swapping the vertex array. */
static void ChunksBegin(const Chunked *set) {
    Mesh none = set->c[0].lod[0].mesh;
    none.vertexCount = none.triangleCount = 0;
    DrawMesh(none, mat, MatrixIdentity());
    rlEnableShader(lit.id);
}
static void ChunksEnd(void) { rlDisableVertexArray(); rlDisableShader(); }

/* the runs of the objects fading now, in the order they lie in the chunks (see RenderFade) */
#define FADE_RUNS 96
static ObjRun fadeRun[FADE_RUNS];
static float fadeRunAlpha[FADE_RUNS];
static int fadeRuns;

static bool ChunkFar(const Chunked *set, const Chunk *c) { return Vector3Distance(c->mid, eyeAt) - c->r > set->far; }

/* Draws the chunks in view (or all of them, as they are); with gaps, the fading objects are left out of them. */
static void DrawChunks(const Chunked *set, bool all, bool gaps) {
    if (set->n == 0) return;
    ChunksBegin(set);
    /* nearest first, so that what is in front is there to hide what lies behind before that is lit */
    static int order[1024];
    static float far[1024];
    int n = 0;
    for (int k = 0; k < set->n && n < 1024; k++) {
        const Chunk *c = &set->c[k];
        chunksTotal++;
        if (!all && !RenderSees(c->mid.x, c->mid.y, c->mid.z, c->r)) continue;
        float d = all ? 0 : Vector3DistanceSqr(c->mid, eyeAt);
        int at = n++;
        for (; at > 0 && far[at - 1] > d; at--) { far[at] = far[at - 1]; order[at] = order[at - 1]; }
        far[at] = d; order[at] = k;
    }
    for (int j = 0; j < n; j++) {
        int k = order[j];
        const Chunk *c = &set->c[k];
        bool plain = !all && ChunkFar(set, c);
        const Lod *l = &c->lod[plain];
        chunksDrawn++;
        trisDrawn += l->count / 3;
        if (!l->count) continue;
        rlEnableVertexArray(l->mesh.vaoId);
        int at = 0;
        for (int i = 0; gaps && !plain && i < fadeRuns; i++) {
            if (fadeRun[i].chunk != k) continue;
            if (fadeRun[i].first > at) DrawRun(at, fadeRun[i].first - at);
            at = fadeRun[i].first + fadeRun[i].count;
        }
        if (l->count > at) DrawRun(at, l->count - at);
    }
    ChunksEnd();
}

static void UnloadChunks(Chunked *set) {
    for (int k = 0; k < set->n; k++)
        for (int w = 0; w < (set->plain ? 2 : 1); w++) {
            Lod *l = &set->c[k].lod[w];
            if (l->count) { glDeleteBuffers(1, &l->ebo); UnloadMesh(l->mesh); }
        }
    if (set == &scenery) { free(objRun); objRun = NULL; }
    free(set->c);
    set->c = NULL; set->n = 0;
}

/* nothing that casts a shadow ever moves, so the sun's shadow map is rendered once */
static void BakeShadows(void) {
    shadowFbo = rlLoadFramebuffer();
    rlEnableFramebuffer(shadowFbo);
    shadowTex = rlLoadTextureDepth(SHADOW_RES, SHADOW_RES, false);
    glBindTexture(GL_TEXTURE_2D, shadowTex);        /* looked up as "is this nearer the sun than what is stored?", blended */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    rlFramebufferAttach(shadowFbo, shadowTex, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    bool ok = rlFramebufferComplete(shadowFbo);
    rlDisableFramebuffer();
    if (!ok) { TraceLog(LOG_WARNING, "RENDER: no shadow map, drawing without shadows"); return; }
    RenderTexture2D rt = { 0 };
    rt.id = shadowFbo;
    rt.texture.width = rt.depth.width = SHADOW_RES;
    rt.texture.height = rt.depth.height = SHADOW_RES;
    rt.depth.id = shadowTex;
    Camera3D sun = { { -0.76846f * 500, 0.52057f * 500, 0.37183f * 500 }, { 0, 0, 0 }, { 0, 1, 0 }, 680.0f, CAMERA_ORTHOGRAPHIC };
    rlSetClipPlanes(10, 1300);
    BeginTextureMode(rt);
    ClearBackground(WHITE);
    BeginMode3D(sun);
    Matrix lightVP = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    rlDisableBackfaceCulling();
    RenderLit(sun.position, false);
    SetF(locMesh, 1);
    DrawChunks(&terrain, true, false);
    DrawChunks(&scenery, true, false);
    SetF(locMesh, 0);
    EndMode3D();
    EndTextureMode();
    rlEnableBackfaceCulling();
    SetShaderValueMatrix(lit, locLightVP, lightVP);
    shadowReady = true;
}

void RenderLoadScene(void) {
    if (loaded) return;
    loaded = true;
    SceneGenerate(NULL);
    TraceLog(LOG_INFO, "RENDER: terrain %d, scenery %d, grass %d triangles", SCENE.terrain.count / 3, SCENE.scenery.count / 3, SCENE.grass.count / 3);
    terrain = UploadChunks(&SCENE.terrain, &SCENE.terrainFar, 120, false, true);     /* the ground is plain: bigger chunks, fewer of them */
    scenery = UploadChunks(&SCENE.scenery, &SCENE.sceneryFar, 60, true, false);      /* one screen of the map */
    grass = UploadChunks(&SCENE.grass, &SCENE.grassFar, 60, false, false);
    /* The ground changes form sooner. Its far form looks the same from much nearer, and it is where
       the saving is: far-off ground is a sheet of triangles thinner than a pixel, the dearest kind to fill. */
    terrain.far = LOD_DIST_GROUND;
    TraceLog(LOG_INFO, "RENDER: chunks: terrain %d, scenery %d, grass %d", terrain.n, scenery.n, grass.n);
    water = Upload(&SCENE.water);
    stars = Upload(&SCENE.stars);
    for (int i = 0; i < NUM_CLOUDS; i++) cloud[i] = Upload(&SCENE.cloud[i]);
    for (int i = 0; i < NUM_BUILDINGS; i++) room[i] = Upload(&SCENE.room[i]);
    dome = GenMeshSphere(1.0f, 16, 32);
    BakeShadows();
}

/* ---------- recorded shapes ---------- */
/* Characters and items are made of raylib's immediate shapes, which are rebuilt on the processor,
   vertex by vertex, every time they are drawn. One that never changes shape is instead recorded
   once into a mesh (slot by slot) and from then on drawn in one go wherever the matrix stack puts it:
       if (RenderBakeBegin(slot)) { ...draw it...; RenderBakeEnd(); }
       if (!RenderBaked(slot)) { ...draw it... }                                                   */
#define NUM_BAKED 64
static Mesh baked[NUM_BAKED];
static char bakedState[NUM_BAKED];                  /* 0 not tried, 1 recorded, 2 cannot be recorded */
static rlRenderBatch bakeBatch;
static bool bakeBatchReady;
static int bakeSlot = -1;

bool RenderBakeBegin(int slot) {
    if (slot < 0 || slot >= NUM_BAKED || bakedState[slot] || bakeSlot >= 0 || silhouetteOn) return false;
    if (!bakeBatchReady) { bakeBatch = rlLoadRenderBatch(1, 16384); bakeBatchReady = true; }
    rlDrawRenderBatchActive();                      /* what is waiting to be drawn goes first */
    rlSetRenderBatchActive(&bakeBatch);
    rlPushMatrix();
    rlLoadIdentity();                               /* recorded around the origin */
    bakeSlot = slot;
    return true;
}

void RenderBakeEnd(void) {
    if (bakeSlot < 0) return;
    rlPopMatrix();
    const rlVertexBuffer *vb = &bakeBatch.vertexBuffer[bakeBatch.currentBuffer];
    int total = 0, limit = vb->elementCount * 4;
    bool ok = true;
    for (int i = 0; i < bakeBatch.drawCounter; i++) {
        if (bakeBatch.draws[i].vertexCount > 0 && bakeBatch.draws[i].mode != RL_TRIANGLES) ok = false;
        total += bakeBatch.draws[i].vertexCount;
    }
    if (total == 0 || total % 3 != 0 || total >= limit - 2048) ok = false;      /* nearly full: it may have spilled */
    if (ok) {
        Mesh m = { 0 };
        m.vertexCount = total;
        m.triangleCount = total / 3;
        m.vertices = MemAlloc(total * 3 * sizeof(float));
        m.normals = MemAlloc(total * 3 * sizeof(float));
        m.colors = MemAlloc(total * 4);
        int at = 0, from = 0;
        for (int i = 0; i < bakeBatch.drawCounter; i++) {
            int n = bakeBatch.draws[i].vertexCount;
            memcpy(m.vertices + at * 3, vb->vertices + from * 3, n * 3 * sizeof(float));
            memcpy(m.normals + at * 3, vb->normals + from * 3, n * 3 * sizeof(float));
            memcpy(m.colors + at * 4, vb->colors + from * 4, n * 4);
            at += n;
            from += n + bakeBatch.draws[i].vertexAlignment;
        }
        UploadMesh(&m, false);
        baked[bakeSlot] = m;
    }
    bakedState[bakeSlot] = ok ? 1 : 2;
    /* rlgl can only empty a batch by drawing it, so it is drawn with nothing switched on */
    rlColorMask(false, false, false, false);
    rlDisableDepthMask();
    rlDrawRenderBatch(&bakeBatch);
    rlEnableDepthMask();
    rlColorMask(true, true, true, true);
    rlSetRenderBatchActive(NULL);
    bakeSlot = -1;
}

bool RenderBaked(int slot) {
    if (slot < 0 || slot >= NUM_BAKED || bakedState[slot] != 1 || bakeSlot >= 0) return false;
    /* raylib's own waiting shapes are not sent first: that would cost a buffer refill per character,
       and everything here is depth-tested, so the order does not show */
    SetF(locMesh, 2);
    DrawMesh(baked[slot], mat, MatrixIdentity());   /* DrawMesh applies the current matrix stack itself */
    SetF(locMesh, 0);
    return true;
}

static void BakeUnload(void) {
    for (int i = 0; i < NUM_BAKED; i++) { if (bakedState[i] == 1) UnloadMesh(baked[i]); bakedState[i] = 0; }
    if (bakeBatchReady) { rlUnloadRenderBatch(bakeBatch); bakeBatchReady = false; }
}

static void ViewFree(void);
void RenderUnload(void) {
    ViewFree();
    if (loaded) {
        UnloadChunks(&terrain); UnloadChunks(&scenery); UnloadChunks(&grass); UnloadMesh(water); UnloadMesh(stars); UnloadMesh(dome);
        for (int i = 0; i < NUM_CLOUDS; i++) UnloadMesh(cloud[i]);
        for (int i = 0; i < NUM_BUILDINGS; i++) UnloadMesh(room[i]);
        if (shadowReady) { rlUnloadTexture(shadowTex); rlUnloadFramebuffer(shadowFbo); }
        loaded = shadowReady = false;
    }
    BakeUnload();
    UnloadShader(lit);
    UnloadShader(sky);
}

/* Sky dome, sun, moon and stars, centred on the camera. Night falls as the player walks into the
   three night screens in the north-east and lifts again on the way out. */
void RenderSky(Camera3D cam, float dt) {
    float target = WorldNight(G.player.x, G.player.z) ? 1.0f : 0.0f;
    nightT += (target - nightT) * fminf(1.0f, dt * 2.2f);
    if (dt < 0) nightT = target;                              /* still pictures skip the fade */
    Vector3 f = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(f, cam.up)), up = Vector3CrossProduct(right, f);
    SetShaderValue(sky, locSkyNight, &nightT, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sky, locSkyRight, &right, SHADER_UNIFORM_VEC3);
    SetShaderValue(sky, locSkyUp, &up, SHADER_UNIFORM_VEC3);
    Matrix here = MatrixTranslate(cam.position.x, cam.position.y, cam.position.z);
    rlDisableDepthMask();
    DrawMesh(dome, skyMat, MatrixMultiply(MatrixScale(3000, 3000, 3000), here));
    if (nightT > 0.01f) {
        starMat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 255, 255, (unsigned char)(nightT * 255) };
        DrawMesh(stars, starMat, here);
    }
    rlEnableDepthMask();
}

static unsigned char Mix8(int a, int b, float t) { return (unsigned char)(a + (b - a) * t); }

void RenderRoom(int building) {
    if (!loaded) return;
    SetF(locMesh, 1);
    SetF(locRoom, 1);
    DrawMesh(room[building], mat, MatrixIdentity());
    SetF(locRoom, 0);
    SetF(locMesh, 0);
}

/* ---------- the player's outline through whatever hides them ---------- */
/* Between RenderSilhouette(true) and (false) the lit shader paints a flat, half-dotted colour, and
   only where something already drawn is in front: draw the player there before drawing them
   properly, and they show through walls and trees as an outline. */
void RenderSilhouette(bool on) {
    rlDrawRenderBatchActive();                      /* what was drawn so far keeps the state it was drawn in */
    float n = (float)rlGetCullDistanceNear(), f = (float)rlGetCullDistanceFar();
    Vector3 v = { on ? 1.0f : 0.0f, (f + n) / (f - n), -2 * f * n / (f - n) };     /* and how depth follows distance */
    SetShaderValue(lit, locSil, &v, SHADER_UNIFORM_VEC3);
    glDepthFunc(on ? GL_GREATER : GL_LEQUAL);
    if (on) rlDisableDepthMask(); else rlEnableDepthMask();
    silhouetteOn = on;
}

/* ---------- whole objects that fade when they hide the player ---------- */
#define FADE_SLOTS 8
#define FADE_TO    0.30f                            /* how solid a fully faded object still is */
static float objFade[MAX_OBJ];                      /* 0 solid .. 1 fully faded */
static float fadeList[FADE_SLOTS * 2];              /* (number, opacity) of the objects fading now */
static int fadeCount;                               /* fadeRun (above) lists their triangles */

/* does the line of sight, from the eye to just short of the player's chest, pass through object o? */
static bool ObjHides(const SceneObj *o, Vector3 eye, Vector3 chest) {
    const float m = 0.5f;
    if (fmaxf(eye.x, chest.x) < o->lo[0] - m || fminf(eye.x, chest.x) > o->hi[0] + m ||
        fmaxf(eye.z, chest.z) < o->lo[2] - m || fminf(eye.z, chest.z) > o->hi[2] + m ||
        fmaxf(eye.y, chest.y) < o->lo[1] - m || fminf(eye.y, chest.y) > o->hi[1] + m) return false;
    float len = Vector3Distance(eye, chest);
    if (len < 2) return false;
    int n = (int)(len * 2) + 1;
    float cx = (o->lo[0] + o->hi[0]) / 2, cz = (o->lo[2] + o->hi[2]) / 2;
    float rx = (o->hi[0] - o->lo[0]) / 2 * 0.85f + 0.3f, rz = (o->hi[2] - o->lo[2]) / 2 * 0.85f + 0.3f;
    for (int i = 0; i <= n; i++) {
        float u = (1 - 1.2f / len) * i / n;
        Vector3 p = Vector3Lerp(eye, chest, u);
        if (p.y < o->lo[1] - m || p.y > o->hi[1] + m) continue;
        if (o->round) { if ((p.x - cx) * (p.x - cx) / (rx * rx) + (p.z - cz) * (p.z - cz) / (rz * rz) < 1) return true; }
        else if (p.x > o->lo[0] - m && p.x < o->hi[0] + m && p.z > o->lo[2] - m && p.z < o->hi[2] + m) return true;
    }
    return false;
}

void RenderFade(Vector3 eye, float dt) {
    Vector3 chest = { G.player.x, GroundHeight(G.player.x, G.player.z) + 1.8f, G.player.z };
    bool on = G.intro >= 1 && G.inside < 0;
    float best[FADE_SLOTS];
    fadeCount = 0;
    for (int i = 1; i <= SCENE.numObj; i++) {
        bool hides = on && ObjHides(&SCENE.obj[i], eye, chest);
        if (!hides && objFade[i] <= 0) continue;
        float f = objFade[i];
        if (dt < 0) f = hides ? 1 : 0;
        else f = hides ? fminf(1, f + dt * 5) : fmaxf(0, f - dt * 3.5f);
        objFade[i] = f;
        if (f <= 0.002f) continue;
        /* the most faded ones get the slots */
        int at = fadeCount < FADE_SLOTS ? fadeCount++ : -1;
        if (at < 0) { for (int k = 0; k < FADE_SLOTS; k++) if (best[k] < f && (at < 0 || best[k] < best[at])) at = k; }
        if (at < 0) continue;
        best[at] = f;
        float e = f * f * (3 - 2 * f);
        fadeList[at * 2] = (float)i; fadeList[at * 2 + 1] = 1 - e * (1 - FADE_TO);
    }
    /* where their triangles are, sorted by chunk and place in it for DrawChunks to step over */
    fadeRuns = 0;
    for (int k = 0; k < fadeCount && objRun; k++) {
        int i = (int)fadeList[k * 2];
        if (fadeRuns + objAt[i + 1] - objAt[i] > FADE_RUNS) continue;          /* no room: it stays solid */
        for (int r = objAt[i]; r < objAt[i + 1]; r++) {
            int at = fadeRuns++;
            for (; at > 0 && (fadeRun[at - 1].chunk > objRun[r].chunk ||
                              (fadeRun[at - 1].chunk == objRun[r].chunk && fadeRun[at - 1].first > objRun[r].first)); at--) {
                fadeRun[at] = fadeRun[at - 1]; fadeRunAlpha[at] = fadeRunAlpha[at - 1];
            }
            fadeRun[at] = objRun[r]; fadeRunAlpha[at] = fadeList[k * 2 + 1];
        }
    }
}

/* The fading objects, drawn over the player with real transparency once everything solid is there.
   First only their depth, then their colour where it is the nearest of them: so an object shows as
   one veil, not as every wall and branch of it laid over one another. */
static void DrawFadeRuns(bool colour) {
    for (int i = 0; i < fadeRuns; i++) {
        if (ChunkFar(&scenery, &scenery.c[fadeRun[i].chunk])) continue;      /* drawn whole, in its plain form */
        if (colour) rlSetUniform(locFade, &fadeRunAlpha[i], SHADER_UNIFORM_FLOAT, 1);
        rlEnableVertexArray(scenery.c[fadeRun[i].chunk].lod[0].mesh.vaoId);
        DrawRun(fadeRun[i].first, fadeRun[i].count);
    }
}
void RenderFaded(void) {
    if (!loaded || fadeRuns == 0) return;
    rlDrawRenderBatchActive();
    SetF(locMesh, 1);
    rlEnableBackfaceCulling();
    ChunksBegin(&scenery);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    float depthOnly = -1;
    rlSetUniform(locFade, &depthOnly, SHADER_UNIFORM_FLOAT, 1);
    DrawFadeRuns(false);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthFunc(GL_EQUAL);
    rlDisableDepthMask();
    DrawFadeRuns(true);
    ChunksEnd();
    rlEnableDepthMask();
    glDepthFunc(GL_LEQUAL);
    rlDisableBackfaceCulling();
    SetF(locFade, 1);
    SetF(locMesh, 0);
}

/* the baked valley and the drifting clouds */
void RenderWorld(float t) {
    if (!loaded) return;
    chunksDrawn = chunksTotal = trisDrawn = 0;
    SetF(locMesh, 1);
    DrawChunks(&terrain, false, false);
    /* only outer faces are drawn, so a camera that ends up inside a house looks straight out of it */
    rlEnableBackfaceCulling();
    DrawChunks(&scenery, false, true);                         /* objects that are fading wait for RenderFaded */
    rlDisableBackfaceCulling();
    DrawChunks(&grass, false, false);
    SetF(locFog, 0);
    SetF(locShadowOn, 0);
    SetEmissive(0.479f * 0.32f * (1 - nightT), 0.578f * 0.32f * (1 - nightT), 0.807f * 0.32f * (1 - nightT));
    mat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ Mix8(255, 0x3a, nightT), Mix8(255, 0x42, nightT), Mix8(255, 0x70, nightT), 255 };
    for (int i = 0; i < NUM_CLOUDS; i++) {
        float x = fmodf(SCENE.cloudX[i] + SCENE.cloudV[i] * t + 1250.0f, 2500.0f) - 1250.0f;
        DrawMesh(cloud[i], mat, MatrixTranslate(x, SCENE.cloudY[i], SCENE.cloudZ[i]));
    }
    mat.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    SetEmissive(0, 0, 0);
    SetF(locFog, 1);
    SetF(locShadowOn, shadowReady ? 1 : 0);
    SetF(locMesh, 0);
}

/* the few moving parts, drawn with raylib's immediate shapes: two flags and the swing seats */
void RenderProps(float t) {
    for (int i = 0; i < NUM_BUILDINGS; i++) {                 /* doors, swung open by however near the player is */
        const Building *b = &BUILDINGS[i];
        float swing = G.doorOpen[i] * 105.0f, lw = b->doorW / b->leaves;
        rlPushMatrix();
        rlTranslatef(b->doorX, b->doorY, b->doorZ);
        rlRotatef(b->face * RAD2DEG, 0, 1, 0);
        for (int leaf = 0; leaf < b->leaves; leaf++) {
            float s = leaf ? 1.0f : -1.0f;                    /* which side the hinge is on */
            rlPushMatrix();
            rlTranslatef(s * b->doorW / 2, 0, 0);
            rlRotatef(s * swing, 0, 1, 0);
            DrawCube((Vector3){ -s * lw / 2, b->doorH / 2, 0 }, lw, b->doorH, 0.14f, b->doorCol);
            DrawSphereEx((Vector3){ -s * (lw - 0.35f), b->doorH * 0.45f, 0.14f }, 0.13f, 6, 8, RGB(0xe0, 0xb4, 0x40));
            rlPopMatrix();
        }
        rlPopMatrix();
    }
    rlPushMatrix();                                           /* castle flag */
    rlTranslatef((float)CASTLE_X, GroundHeight((float)CASTLE_X, (float)CASTLE_Z) + 40.6f, (float)CASTLE_Z - 8);
    rlRotatef(sinf(t * 2.3f) * 0.35f * RAD2DEG, 0, 1, 0);
    DrawCube((Vector3){ 1.3f, 0, 0 }, 2.6f, 1.4f, 0.1f, RGB(0xc0, 0x20, 0x20));
    rlPopMatrix();
    rlPushMatrix();                                           /* school flag */
    rlTranslatef((float)SCHOOL_X - 11, GroundHeight((float)SCHOOL_X, (float)SCHOOL_Z) + 15, (float)SCHOOL_Z + 7);
    rlRotatef(sinf(t * 2 + 1) * 0.4f * RAD2DEG, 0, 1, 0);
    DrawCube((Vector3){ 1.6f, 0, 0 }, 3.2f, 1.9f, 0.1f, RGB(0xd0, 0x20, 0x20));
    DrawCube((Vector3){ 0.8f, 0.4f, 0.03f }, 1.3f, 0.9f, 0.12f, RGB(0x28, 0x30, 0xc0));
    rlPopMatrix();
    float sx = (float)SHOE_X - 27, sz = (float)SHOE_Z + 9;    /* the swing in the shoe yard */
    for (int s = -1; s <= 1; s += 2) {
        rlPushMatrix();
        rlTranslatef(sx, GroundHeight(sx, sz), sz);
        rlRotatef(0.15f * RAD2DEG, 0, 1, 0);
        rlTranslatef(s * 1.3f, 5, 0);
        rlRotatef(sinf(t * 1.7f + s * 1.2f) * 0.38f * RAD2DEG, 1, 0, 0);
        DrawCylinder((Vector3){ -0.5f, -3.6f, 0 }, 0.04f, 0.04f, 3.6f, 6, RGB(0x55, 0x55, 0x55));
        DrawCylinder((Vector3){ 0.5f, -3.6f, 0 }, 0.04f, 0.04f, 3.6f, 6, RGB(0x55, 0x55, 0x55));
        DrawCube((Vector3){ 0, -3.6f, 0 }, 1.3f, 0.18f, 0.6f, s < 0 ? RGB(0x28, 0x30, 0xc0) : RGB(0xfc, 0xd0, 0x30));
        rlPopMatrix();
    }
}

/* see-through things go last: chimney smoke, then the river */
void RenderTranslucent(float t) {
    if (!loaded) return;
    BeginShaderMode(lit);
    for (int s = 0; s < 3; s++) {
        if (!RenderSees(SCENE.smoke[s].x + 2, SCENE.smoke[s].y + 6, SCENE.smoke[s].z + 1, 9)) continue;
        for (int k = 0; k < 9; k++) {
            float ph = k / 9.0f + s * 0.13f, l = fmodf(t * 0.16f + ph, 1.0f), r = 0.5f + l * 2.2f;
            float a = 0.55f * (1 - l) * fminf(1, l * 6);
            rlPushMatrix();
            rlTranslatef(SCENE.smoke[s].x + l * 3.5f + sinf(t + ph * 9) * 0.3f, SCENE.smoke[s].y + l * 11, SCENE.smoke[s].z + l * 1.5f);
            rlScalef(r, r, r);
            DrawSphereEx((Vector3){ 0, 0, 0 }, 1.0f, 7, 12, (Color){ 0xf2, 0xf2, 0xf4, (unsigned char)(a * 255) });
            rlPopMatrix();
        }
    }
    EndShaderMode();
    float glow = 0.35f + 0.12f * sinf(t * 2.0f);
    SetF(locMesh, 1);
    SetEmissive(0.003f * glow + 0.02f, 0.023f * glow + 0.05f, 0.117f * glow + 0.09f);
    DrawMesh(water, mat, MatrixIdentity());
    SetEmissive(0, 0, 0);
    SetF(locMesh, 0);
}

/* ---------- what the camera can see ---------- */
/* A cone around the view, wide enough to hold the whole picture: cheap, and never says no to
   something that is on screen. Used to skip drawing people and smoke that are out of sight. */
/* ---------- the 3D picture, at a size the graphics card can keep up with ----------
   Every pixel of the valley costs lighting and shadow lookups, and a 5K screen has 14.7 million of
   them. Past VIEW_MAX_PIXELS the 3D picture is drawn smaller, still antialiased, into a picture of
   its own and stretched over the window; the HUD is drawn over that at the screen's full sharpness. */
#define VIEW_MAX_PIXELS 5760000.0                   /* 3200 x 1800 */
static unsigned viewFbo, viewColour, viewDepth, viewFlatFbo, viewFlatTex;
static int viewW, viewH;
static bool viewOn, viewBroken;

static void ViewFree(void) {
    if (viewFbo) { glDeleteFramebuffers(1, &viewFbo); glDeleteFramebuffers(1, &viewFlatFbo); }
    if (viewColour) { glDeleteRenderbuffers(1, &viewColour); glDeleteRenderbuffers(1, &viewDepth); glDeleteTextures(1, &viewFlatTex); }
    viewFbo = viewFlatFbo = viewColour = viewDepth = viewFlatTex = 0;
    viewW = viewH = 0;
}
static bool ViewMake(int w, int h) {
    ViewFree();
    glGenFramebuffers(1, &viewFbo); glGenFramebuffers(1, &viewFlatFbo);
    glGenRenderbuffers(1, &viewColour); glGenRenderbuffers(1, &viewDepth); glGenTextures(1, &viewFlatTex);
    glBindRenderbuffer(GL_RENDERBUFFER, viewColour);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGB8, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, viewDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, w, h);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, viewFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, viewColour);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, viewDepth);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    /* the samples of each pixel are blended into this plain picture, which is what gets stretched */
    rlActiveTextureSlot(0);
    glBindTexture(GL_TEXTURE_2D, viewFlatTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, viewFlatFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, viewFlatTex, 0);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) { ViewFree(); viewBroken = true; return false; }
    viewW = w; viewH = h;
    return true;
}

/* Around BeginMode3D .. EndMode3D. On a screen small enough nothing happens and the picture goes
   straight to the window, as before. */
void RenderViewBegin(void) {
    int fw = GetRenderWidth(), fh = GetRenderHeight();
    double pixels = (double)fw * fh;
    viewOn = false;
    if (viewBroken || pixels <= VIEW_MAX_PIXELS) { if (viewFbo) ViewFree(); return; }
    double k = sqrt(VIEW_MAX_PIXELS / pixels);
    int w = (int)(fw * k + .5), h = (int)(fh * k + .5);
    if ((w != viewW || h != viewH) && !ViewMake(w, h)) return;
    rlDrawRenderBatchActive();
    glBindFramebuffer(GL_FRAMEBUFFER, viewFbo);
    glViewport(0, 0, viewW, viewH);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    viewOn = true;
}
void RenderViewEnd(void) {
    if (!viewOn) return;
    viewOn = false;
    rlDrawRenderBatchActive();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, viewFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, viewFlatFbo);
    glBlitFramebuffer(0, 0, viewW, viewH, 0, 0, viewW, viewH, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, GetRenderWidth(), GetRenderHeight());
    Texture2D flat = { viewFlatTex, viewW, viewH, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8 };
    DrawTexturePro(flat, (Rectangle){ 0, 0, (float)viewW, -(float)viewH },
                   (Rectangle){ 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() }, (Vector2){ 0, 0 }, 0, WHITE);
    rlDrawRenderBatchActive();
}
void RenderViewSize(int *w, int *h) { *w = viewW ? viewW : GetRenderWidth(); *h = viewH ? viewH : GetRenderHeight(); }

static Vector3 viewPos, viewDir;
static float viewTan = -1;                          /* < 0: no view set, everything counts as seen */

void RenderSetView(Camera3D cam) {
    float tv = tanf(cam.fovy * DEG2RAD / 2), th = tv * GetScreenWidth() / (float)GetScreenHeight();
    viewPos = cam.position;
    viewDir = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    viewTan = sqrtf(tv * tv + th * th);
}

bool RenderSees(float x, float y, float z, float r) {
    if (viewTan < 0) return true;
    Vector3 d = { x - viewPos.x, y - viewPos.y, z - viewPos.z };
    float along = Vector3DotProduct(d, viewDir);
    if (along < -r) return false;                   /* behind the camera */
    float side = sqrtf(fmaxf(0, Vector3DotProduct(d, d) - along * along));
    return side <= fmaxf(along, 0) * viewTan + r * sqrtf(1 + viewTan * viewTan);
}

/* how much of the valley the last frame drew (for --bench) */
int RenderFading(void) { return fadeRuns ? fadeCount : 0; }
void RenderStats(int *chunks, int *of, int *tris) { *chunks = chunksDrawn; *of = chunksTotal; *tris = trisDrawn; }
