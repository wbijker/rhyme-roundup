/* Nursery Valley: the terrain, the river, every building and every plant, built once in memory.
   The layout follows the 7 x 5 screen map: castle and four walled homes in the middle estate,
   Banbury Cross at its centre, the shoe house to the east, the crooked house to the west.
   Plants are scattered with a fixed-seed generator, so the valley is the same every time.
   Nothing here touches the GPU; render.c uploads the result. */
#include "game.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int Hex;                 /* 0xRRGGBB */
#define WIN   0x17cd0ffu                  /* window glass; bit 24 lets the shader light it at night */
#define PID   3.14159265358979323846
#define W     ((double)WORLD_W)
#define D     ((double)WORLD_D)
#define H     WorldH
#define STONE  0xb8b8c6u
#define STONE2 0x9e9eb0u
#define ROOFBLUE   0x3048c8u

SceneData SCENE;
Building BUILDINGS[NUM_BUILDINGS];
static FILE *dumpI = NULL, *dumpM = NULL;

/* ---------- random numbers: the sequence decides where every plant goes ---------- */

static uint32_t seed = 1337;
static double Rnd(void) {
    seed += 0x6D2B79F5u;
    uint32_t t = (seed ^ (seed >> 15)) * (1u | seed);
    t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
    return (double)(t ^ (t >> 14)) / 4294967296.0;
}
static double R(double a, double b) { return a + (b - a) * Rnd(); }
static double SStep(double a, double b, double x) {
    double t = (x - a) / (b - a);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

/* ---------- colour ---------- */

static double S2L(double c) { return c < 0.04045 ? c * 0.0773993808 : pow(c * 0.9478672986 + 0.0521327014, 2.4); }
static double L2S(double c) { return c < 0.0031308 ? c * 12.92 : 1.055 * pow(c, 0.41666) - 0.055; }
static double Clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static double Hue(double p, double q, double t) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1 / 6.0) return p + (q - p) * 6 * t;
    if (t < 1 / 2.0) return q;
    if (t < 2 / 3.0) return p + (q - p) * 6 * (2 / 3.0 - t);
    return p;
}
/* nudge a colour's lightness (in linear light) by a random amount up to +-a */
static Hex Jit(Hex hex, double a) {
    double d = R(-a, a);
    double r = S2L(((hex >> 16) & 255) / 255.0), g = S2L(((hex >> 8) & 255) / 255.0), b = S2L((hex & 255) / 255.0);
    double mx = fmax(r, fmax(g, b)), mn = fmin(r, fmin(g, b)), h = 0, s = 0, l = (mn + mx) / 2;
    if (mn != mx) {
        double dd = mx - mn;
        s = l <= 0.5 ? dd / (mx + mn) : dd / (2 - mx - mn);
        if (mx == r) h = (g - b) / dd + (g < b ? 6 : 0);
        else if (mx == g) h = (b - r) / dd + 2;
        else h = (r - g) / dd + 4;
        h /= 6;
    }
    l = Clamp01(l + d);
    h = h - floor(h);
    if (s == 0) r = g = b = l;
    else {
        double p = l <= 0.5 ? l * (1 + s) : l + s - l * s, q = 2 * l - p;
        r = Hue(q, p, h + 1 / 3.0); g = Hue(q, p, h); b = Hue(q, p, h - 1 / 3.0);
    }
    unsigned ri = (unsigned)floor(Clamp01(L2S(r)) * 255 + 0.5), gi = (unsigned)floor(Clamp01(L2S(g)) * 255 + 0.5),
             bi = (unsigned)floor(Clamp01(L2S(b)) * 255 + 0.5);
    return ri << 16 | gi << 8 | bi;
}

/* a slightly darker shade, without drawing a random number */
static Hex Shade0(Hex c) { return (((c >> 16) & 255) * 15 / 16) << 16 | (((c >> 8) & 255) * 15 / 16) << 8 | ((c & 255) * 15 / 16); }

/* ---------- mesh builder: shapes are written through a matrix stack into the current buffer ---------- */

static MeshBuf *B = &SCENE.scenery;
static double XS[16][3][4];               /* affine transforms, column vectors */
static double NM[3][3];                   /* cofactors of the current transform, for normals */
static int xt = 0;
static bool nmDirty = true;
static unsigned char cur[4] = { 255, 255, 255, 255 };
static double bb[6];
/* The object being built (0: none). Whatever is built from a Site() to the Pop() that closes it is
   one object; a tree is one; the castle is split into several by hand. */
static int curObj = 0, objDepth = -1;
static int ObjNew(void) {                                      /* starts a new object; returns the one it replaces */
    int was = curObj;
    curObj = 0;
    if (SCENE.numObj < MAX_OBJ - 1) {
        curObj = ++SCENE.numObj;
        SceneObj *o = &SCENE.obj[curObj];
        o->lo[0] = o->lo[1] = o->lo[2] = 1e30f; o->hi[0] = o->hi[1] = o->hi[2] = -1e30f; o->round = false;
    }
    return was;
}

static void SetCol(Hex c) {
    cur[0] = (c >> 16) & 255; cur[1] = (c >> 8) & 255; cur[2] = c & 255; cur[3] = (c >> 24) ? 250 : 255;
}
static void Identity(void) {
    xt = 0;
    memset(XS[0], 0, sizeof(XS[0]));
    XS[0][0][0] = XS[0][1][1] = XS[0][2][2] = 1;
    nmDirty = true;
}
static void Push(void) { memcpy(XS[xt + 1], XS[xt], sizeof(XS[0])); xt++; }
static void Pop(void) {
    xt--; nmDirty = true;
    if (objDepth >= 0 && xt < objDepth) { curObj = 0; objDepth = -1; }      /* the Site that began the object is closed */
}
static void Mul(const double a[3][4]) {                        /* current = current * a */
    double r[3][4];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            r[i][j] = XS[xt][i][0] * a[0][j] + XS[xt][i][1] * a[1][j] + XS[xt][i][2] * a[2][j] + (j == 3 ? XS[xt][i][3] : 0);
    memcpy(XS[xt], r, sizeof(r));
    nmDirty = true;
}
static void Move(double x, double y, double z) { double a[3][4] = { { 1, 0, 0, x }, { 0, 1, 0, y }, { 0, 0, 1, z } }; Mul(a); }
static void Scale(double x, double y, double z) { double a[3][4] = { { x, 0, 0, 0 }, { 0, y, 0, 0 }, { 0, 0, z, 0 } }; Mul(a); }
static void RotX(double t) { double c = cos(t), s = sin(t), a[3][4] = { { 1, 0, 0, 0 }, { 0, c, -s, 0 }, { 0, s, c, 0 } }; Mul(a); }
static void RotY(double t) { double c = cos(t), s = sin(t), a[3][4] = { { c, 0, s, 0 }, { 0, 1, 0, 0 }, { -s, 0, c, 0 } }; Mul(a); }
static void RotZ(double t) { double c = cos(t), s = sin(t), a[3][4] = { { c, -s, 0, 0 }, { s, c, 0, 0 }, { 0, 0, 1, 0 } }; Mul(a); }
/* position, then turn about x, y, z in that order of nesting (the last one acts on the shape first) */
static void At(double x, double y, double z, double rx, double ry, double rz) {
    Push(); Move(x, y, z);
    if (rx != 0) RotX(rx);
    if (ry != 0) RotY(ry);
    if (rz != 0) RotZ(rz);
}
/* start something standing on the ground at (x, z), turned by ry */
static void Site(double x, double z, double ry) {
    At(x, H(x, z), z, 0, ry, 0);
    if (!curObj) { ObjNew(); objDepth = xt; }
}

/* Scenery and grass are built twice over: as they are, and in a plainer form with fewer triangles
   that is drawn where it is far from the camera (see DrawChunks). lodEmit says which form what is
   being built belongs to: 1 the full one, 2 the plain one, 3 both, the same in each. */
static int lodEmit = 3;
/* A shape built in both forms says where it stands, so that both land in the same chunk. */
static bool anchored = false;
static double anchorX, anchorZ;
static MeshBuf *FarOf(MeshBuf *b) {
    return b == &SCENE.scenery ? &SCENE.sceneryFar : b == &SCENE.grass ? &SCENE.grassFar : b == &SCENE.terrain ? &SCENE.terrainFar : NULL;
}

static void Put(MeshBuf *mb, bool objects, const float p[3], const float nm[3]) {
    if (mb->count == mb->cap) {
        mb->cap = mb->cap ? mb->cap * 2 : 1 << 16;
        mb->v = realloc(mb->v, (size_t)mb->cap * 3 * sizeof(float));
        mb->n = realloc(mb->n, (size_t)mb->cap * 3 * sizeof(float));
        mb->c = realloc(mb->c, (size_t)mb->cap * 4);
        mb->t = realloc(mb->t, (size_t)mb->cap * 3 * sizeof(float));
    }
    memcpy(mb->v + mb->count * 3, p, 3 * sizeof(float));
    memcpy(mb->n + mb->count * 3, nm, 3 * sizeof(float));
    memcpy(mb->c + mb->count * 4, cur, 4);
    float *t = mb->t + mb->count * 3;
    t[0] = objects ? (float)curObj : 0;
    t[1] = anchored ? (float)anchorX : NO_ANCHOR; t[2] = anchored ? (float)anchorZ : NO_ANCHOR;
    if (curObj && objects) {
        SceneObj *o = &SCENE.obj[curObj];
        for (int k = 0; k < 3; k++) { if (p[k] < o->lo[k]) o->lo[k] = p[k]; if (p[k] > o->hi[k]) o->hi[k] = p[k]; }
    }
    mb->count++;
    if (mb->count % 3 == 0) {              /* wind every triangle counter-clockwise as seen from the side its normals point to */
        float *a = mb->v + (mb->count - 3) * 3, *b = a + 3, *c = a + 6, *na = mb->n + (mb->count - 3) * 3;
        float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float g[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
        float s[3] = { na[0] + na[3] + na[6], na[1] + na[4] + na[7], na[2] + na[5] + na[8] };
        if (g[0] * s[0] + g[1] * s[1] + g[2] * s[2] < 0) {
            for (int k = 0; k < 3; k++) {
                float t = b[k]; b[k] = c[k]; c[k] = t;
                t = na[3 + k]; na[3 + k] = na[6 + k]; na[6 + k] = t;
            }
            unsigned char *cb = mb->c + (mb->count - 2) * 4, tmp[4];
            memcpy(tmp, cb, 4); memcpy(cb, cb + 4, 4); memcpy(cb + 4, tmp, 4);
        }
    }
}
static void V(double x, double y, double z, double nx, double ny, double nz) {
    const double (*m)[4] = XS[xt];
    if (nmDirty) {
        NM[0][0] = m[1][1] * m[2][2] - m[1][2] * m[2][1]; NM[0][1] = m[1][2] * m[2][0] - m[1][0] * m[2][2]; NM[0][2] = m[1][0] * m[2][1] - m[1][1] * m[2][0];
        NM[1][0] = m[0][2] * m[2][1] - m[0][1] * m[2][2]; NM[1][1] = m[0][0] * m[2][2] - m[0][2] * m[2][0]; NM[1][2] = m[0][1] * m[2][0] - m[0][0] * m[2][1];
        NM[2][0] = m[0][1] * m[1][2] - m[0][2] * m[1][1]; NM[2][1] = m[0][2] * m[1][0] - m[0][0] * m[1][2]; NM[2][2] = m[0][0] * m[1][1] - m[0][1] * m[1][0];
        nmDirty = false;
    }
    double px = m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3], py = m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3],
           pz = m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3];
    double ax = NM[0][0] * nx + NM[0][1] * ny + NM[0][2] * nz, ay = NM[1][0] * nx + NM[1][1] * ny + NM[1][2] * nz,
           az = NM[2][0] * nx + NM[2][1] * ny + NM[2][2] * nz, l = sqrt(ax * ax + ay * ay + az * az);
    if (l < 1e-12) { ax = 0; ay = 1; az = 0; l = 1; }
    float p[3] = { (float)px, (float)py, (float)pz }, nm[3] = { (float)(ax / l), (float)(ay / l), (float)(az / l) };
    MeshBuf *far = FarOf(B);
    if ((lodEmit & 1) || !far) Put(B, B == &SCENE.scenery, p, nm);
    if ((lodEmit & 2) && far) Put(far, false, p, nm);
    if (dumpM) {
        if (px < bb[0]) bb[0] = px;
        if (py < bb[1]) bb[1] = py;
        if (pz < bb[2]) bb[2] = pz;
        if (px > bb[3]) bb[3] = px;
        if (py > bb[4]) bb[4] = py;
        if (pz > bb[5]) bb[5] = pz;
    }
}
/* one landmark part; with a dump file open its colour and bounding box are logged for checking */
static void Begin(Hex c) {
    SetCol(c);
    bb[0] = bb[1] = bb[2] = 1e9; bb[3] = bb[4] = bb[5] = -1e9;
}
static void End(void) {
    if (dumpM) fprintf(dumpM, "%x %.4f %.4f %.4f %.4f %.4f %.4f\n", cur[0] << 16 | cur[1] << 8 | cur[2], bb[0], bb[1], bb[2], bb[3], bb[4], bb[5]);
}

/* ---- unit shapes, centred on the origin like their three.js namesakes ---- */

static void uBox(double w, double h, double d) {
    double x = w / 2, y = h / 2, z = d / 2;
    static const double F[6][4][3] = {
        { { 1, -1, -1 }, { 1, 1, -1 }, { 1, 1, 1 }, { 1, -1, 1 } },     { { -1, -1, -1 }, { -1, -1, 1 }, { -1, 1, 1 }, { -1, 1, -1 } },
        { { -1, 1, -1 }, { -1, 1, 1 }, { 1, 1, 1 }, { 1, 1, -1 } },     { { -1, -1, -1 }, { 1, -1, -1 }, { 1, -1, 1 }, { -1, -1, 1 } },
        { { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } },     { { -1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 }, { 1, -1, -1 } } };
    static const double N[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    static const int I[6] = { 0, 1, 2, 0, 2, 3 };
    for (int f = 0; f < 6; f++)
        for (int k = 0; k < 6; k++) V(F[f][I[k]][0] * x, F[f][I[k]][1] * y, F[f][I[k]][2] * z, N[f][0], N[f][1], N[f][2]);
}
/* cylinder or cone; caps: 1 = bottom, 2 = top. The first vertex is on +z, as in three.js. */
static void uCyl(double rt, double rb, double h, int seg, int caps) {
    double slope = (rb - rt) / h;
    for (int i = 0; i < seg; i++) {
        double a0 = 2 * PID * i / seg, a1 = 2 * PID * (i + 1) / seg;
        double s0 = sin(a0), c0 = cos(a0), s1 = sin(a1), c1 = cos(a1);
        if (rt > 0) {
            V(s0 * rb, -h / 2, c0 * rb, s0, slope, c0); V(s1 * rb, -h / 2, c1 * rb, s1, slope, c1); V(s1 * rt, h / 2, c1 * rt, s1, slope, c1);
            V(s0 * rb, -h / 2, c0 * rb, s0, slope, c0); V(s1 * rt, h / 2, c1 * rt, s1, slope, c1); V(s0 * rt, h / 2, c0 * rt, s0, slope, c0);
        } else {
            double sm = sin((a0 + a1) / 2), cm = cos((a0 + a1) / 2);
            V(s0 * rb, -h / 2, c0 * rb, s0, slope, c0); V(s1 * rb, -h / 2, c1 * rb, s1, slope, c1); V(0, h / 2, 0, sm, slope, cm);
        }
        if ((caps & 1) && rb > 0) { V(0, -h / 2, 0, 0, -1, 0); V(s0 * rb, -h / 2, c0 * rb, 0, -1, 0); V(s1 * rb, -h / 2, c1 * rb, 0, -1, 0); }
        if ((caps & 2) && rt > 0) { V(0, h / 2, 0, 0, 1, 0); V(s0 * rt, h / 2, c0 * rt, 0, 1, 0); V(s1 * rt, h / 2, c1 * rt, 0, 1, 0); }
    }
}
/* unit sphere; half > 0 pulls the two hemispheres apart into a capsule */
static void uSphere(int rings, int slices, double half) {
    for (int i = 0; i < rings; i++) {
        double p0 = -PID / 2 + PID * i / rings, p1 = -PID / 2 + PID * (i + 1) / rings;
        double y0 = sin(p0), y1 = sin(p1), r0 = cos(p0), r1 = cos(p1);
        double o0 = (i * 2 < rings) ? -half : half, o1 = ((i + 1) * 2 <= rings) ? -half : half;
        for (int j = 0; j < slices; j++) {
            double t0 = 2 * PID * j / slices, t1 = 2 * PID * (j + 1) / slices;
            double ax = r0 * cos(t0), az = r0 * sin(t0), bx = r0 * cos(t1), bz = r0 * sin(t1);
            double cx = r1 * cos(t1), cz = r1 * sin(t1), dx = r1 * cos(t0), dz = r1 * sin(t0);
            if (i > 0 || half > 0) { V(ax, y0 + o0, az, ax, y0, az); V(bx, y0 + o0, bz, bx, y0, bz); V(cx, y1 + o1, cz, cx, y1, cz); }
            if (i < rings - 1 || half > 0) { V(ax, y0 + o0, az, ax, y0, az); V(cx, y1 + o1, cz, cx, y1, cz); V(dx, y1 + o1, dz, dx, y1, dz); }
        }
    }
    if (half > 0) uCyl(1, 1, 2 * half, slices, 0);
}
/* icosphere tables: detail 0-2, smooth (leaf crowns) or lumpy with flat faces (rocks) */
static float *icoV[3], *icoN[3], *rockV[3], *rockN[3];
static int icoCount[3];
static void BuildIco(void) {
    const double t = (1 + sqrt(5.0)) / 2;
    const double P[12][3] = { { -1, t, 0 }, { 1, t, 0 }, { -1, -t, 0 }, { 1, -t, 0 }, { 0, -1, t }, { 0, 1, t },
                              { 0, -1, -t }, { 0, 1, -t }, { t, 0, -1 }, { t, 0, 1 }, { -t, 0, -1 }, { -t, 0, 1 } };
    static const int F[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 },
                                  { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 },
                                  { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
    for (int d = 0; d < 3; d++) {
        int n = d + 1, count = 20 * n * n * 3, k = 0;
        float *v = malloc((size_t)count * 3 * sizeof(float));
        for (int f = 0; f < 20; f++)
            for (int i = 0; i < n; i++)
                for (int j = 0; j < n - i; j++)
                    for (int half = 0; half < 2; half++) {
                        if (half && i + j >= n - 1) continue;
                        int q[3][2] = { { i, j }, { i + 1, j }, { i, j + 1 } };
                        if (half) { q[0][0] = i + 1; q[0][1] = j; q[1][0] = i + 1; q[1][1] = j + 1; q[2][0] = i; q[2][1] = j + 1; }
                        for (int c = 0; c < 3; c++) {
                            double u = (double)q[c][0] / n, w = (double)q[c][1] / n, p[3], l = 0;
                            for (int a = 0; a < 3; a++) {
                                p[a] = P[F[f][0]][a] + (P[F[f][1]][a] - P[F[f][0]][a]) * u + (P[F[f][2]][a] - P[F[f][0]][a]) * w;
                                l += p[a] * p[a];
                            }
                            l = sqrt(l);
                            for (int a = 0; a < 3; a++) v[k++] = (float)(p[a] / l);
                        }
                    }
        icoCount[d] = count;
        icoV[d] = icoN[d] = v;
        rockV[d] = malloc((size_t)count * 3 * sizeof(float));
        rockN[d] = malloc((size_t)count * 3 * sizeof(float));
        for (int i = 0; i < count; i++) {
            const float *p = v + i * 3;
            float s = 1 + .12f * sinf(p[0] * 5 + p[1] * 3) * cosf(p[2] * 4);
            for (int a = 0; a < 3; a++) rockV[d][i * 3 + a] = p[a] * s;
        }
        for (int i = 0; i < count; i += 3) {
            const float *a = rockV[d] + i * 3, *b = a + 3, *c = a + 6;
            float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
            float n3[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
            if (n3[0] * a[0] + n3[1] * a[1] + n3[2] * a[2] < 0) { n3[0] = -n3[0]; n3[1] = -n3[1]; n3[2] = -n3[2]; }
            for (int q = 0; q < 9; q++) rockN[d][i * 3 + q] = n3[q % 3];
        }
    }
}
static void uIco(int detail, bool rock) {
    const float *v = rock ? rockV[detail] : icoV[detail], *n = rock ? rockN[detail] : icoN[detail];
    for (int i = 0; i < icoCount[detail]; i++) V(v[i * 3], v[i * 3 + 1], v[i * 3 + 2], n[i * 3], n[i * 3 + 1], n[i * 3 + 2]);
}
/* torus (or an arc of one) lying in the xy plane */
static void uTorus(double R0, double tube, int rs, int ts, double arc) {
    for (int i = 0; i < ts; i++)
        for (int j = 0; j < rs; j++) {
            double q[4][2] = { { i, j }, { i + 1, j }, { i + 1, j + 1 }, { i, j + 1 } }, p[4][6];
            for (int k = 0; k < 4; k++) {
                double u = q[k][0] / ts * arc, v = q[k][1] / rs * 2 * PID;
                p[k][3] = cos(v) * cos(u); p[k][4] = cos(v) * sin(u); p[k][5] = sin(v);
                p[k][0] = (R0 + tube * cos(v)) * cos(u); p[k][1] = (R0 + tube * cos(v)) * sin(u); p[k][2] = tube * sin(v);
            }
            static const int I[6] = { 0, 1, 2, 0, 2, 3 };
            for (int k = 0; k < 6; k++) V(p[I[k]][0], p[I[k]][1], p[I[k]][2], p[I[k]][3], p[I[k]][4], p[I[k]][5]);
        }
}
static void uHalfDisc(double r, int seg) {                     /* upper half, in the xy plane */
    for (int i = 0; i < seg; i++) {
        double a0 = PID * i / seg, a1 = PID * (i + 1) / seg;
        V(0, 0, 0, 0, 0, 1); V(cos(a0) * r, sin(a0) * r, 0, 0, 0, 1); V(cos(a1) * r, sin(a1) * r, 0, 0, 0, 1);
    }
}
static void uRing(double ri, double ro, int seg) {             /* flat on the ground */
    for (int i = 0; i < seg; i++) {
        double a0 = 2 * PID * i / seg, a1 = 2 * PID * (i + 1) / seg;
        V(cos(a0) * ri, 0, sin(a0) * ri, 0, 1, 0); V(cos(a0) * ro, 0, sin(a0) * ro, 0, 1, 0); V(cos(a1) * ro, 0, sin(a1) * ro, 0, 1, 0);
        V(cos(a0) * ri, 0, sin(a0) * ri, 0, 1, 0); V(cos(a1) * ro, 0, sin(a1) * ro, 0, 1, 0); V(cos(a1) * ri, 0, sin(a1) * ri, 0, 1, 0);
    }
}
/* triangular prism: the profile (-hw,0) (hw,0) (0,h) pulled along z */
static void uPrism(double hw, double h, double len) {
    double z = len / 2, l = sqrt(h * h + hw * hw), nx = h / l, ny = hw / l;
    for (int s = -1; s <= 1; s += 2) {
        V(s * hw, 0, -z, s * nx, ny, 0); V(s * hw, 0, z, s * nx, ny, 0); V(0, h, z, s * nx, ny, 0);
        V(s * hw, 0, -z, s * nx, ny, 0); V(0, h, z, s * nx, ny, 0); V(0, h, -z, s * nx, ny, 0);
        V(-hw, 0, s * z, 0, 0, s); V(hw, 0, s * z, 0, 0, s); V(0, h, s * z, 0, 0, s);
    }
    V(-hw, 0, -z, 0, -1, 0); V(hw, 0, -z, 0, -1, 0); V(hw, 0, z, 0, -1, 0);
    V(-hw, 0, -z, 0, -1, 0); V(hw, 0, z, 0, -1, 0); V(-hw, 0, z, 0, -1, 0);
}

/* ---- landmark parts: size, colour, then where ---- */

static void BoxR(double w, double h, double d, Hex c, double x, double y, double z, double rx, double ry, double rz) {
    Begin(c); At(x, y, z, rx, ry, rz); uBox(w, h, d); Pop(); End();
}
static void Box(double w, double h, double d, Hex c, double x, double y, double z) { BoxR(w, h, d, c, x, y, z, 0, 0, 0); }
/* seg of 8 or more means "round"; fewer is a deliberate prism (hexagon, pyramid) */
static int Segs(int seg, double r) { return seg >= 8 ? (r < 0.5 ? 12 : r < 3 ? 20 : 28) : seg; }
static void CylR(double rt, double rb, double h, Hex c, double x, double y, double z, int seg, double rx, double ry, double rz) {
    Begin(c); At(x, y, z, rx, ry, rz); uCyl(rt, rb, h, Segs(seg, fmax(rt, rb)), 3); Pop(); End();
}
static void Cyl(double rt, double rb, double h, Hex c, double x, double y, double z, int seg) { CylR(rt, rb, h, c, x, y, z, seg, 0, 0, 0); }
static void ConeR(double r, double h, Hex c, double x, double y, double z, int seg, double rx, double ry, double rz) {
    CylR(0, r, h, c, x, y, z, seg, rx, ry, rz);
}
static void Cone(double r, double h, Hex c, double x, double y, double z, int seg) { CylR(0, r, h, c, x, y, z, seg, 0, 0, 0); }
static void SphS(double r, Hex c, double x, double y, double z, double sx, double sy, double sz) {
    Begin(c); At(x, y, z, 0, 0, 0); Scale(r * sx, r * sy, r * sz);
    if (r < 0.4) uSphere(6, 8, 0); else if (r < 2) uSphere(8, 12, 0); else uSphere(12, 20, 0);
    Pop(); End();
}
static void Sph(double r, Hex c, double x, double y, double z) { SphS(r, c, x, y, z, 1, 1, 1); }
static void Torus(double R0, double tube, int rs, int ts, double arc, Hex c, double x, double y, double z, double rx, double ry, double rz) {
    Begin(c); At(x, y, z, rx, ry, rz); uTorus(R0, tube, rs, ts, arc); Pop(); End();
}
static void HalfDisc(double r, Hex c, double x, double y, double z) { Begin(c); At(x, y, z, 0, 0, 0); uHalfDisc(r, 18); Pop(); End(); }
/* gabled roof: span across, len along the ridge, rh high, overhanging by over; rz rolls it about the ridge */
static void Roof(double span, double len, double rh, Hex c, double y, double over, bool alongX, double px, double pz, double rz) {
    Begin(c); At(px, y, pz, 0, alongX ? PID / 2 : 0, rz); uPrism(span / 2 + over, rh, len + over * 2); Pop(); End();
}
static void Rod(double x1, double y1, double z1, double x2, double y2, double z2, double r, Hex c) {
    double d[3] = { x2 - x1, y2 - y1, z2 - z1 }, len = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (int i = 0; i < 3; i++) d[i] /= len;
    double up[3] = { 0, 0, 1 };
    if (fabs(d[2]) > 0.9) { up[0] = 1; up[2] = 0; }
    double u[3] = { d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2], d[0] * up[1] - d[1] * up[0] };
    double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    for (int i = 0; i < 3; i++) u[i] /= ul;
    double v[3] = { u[1] * d[2] - u[2] * d[1], u[2] * d[0] - u[0] * d[2], u[0] * d[1] - u[1] * d[0] };
    double m[3][4] = { { u[0], d[0], v[0], (x1 + x2) / 2 }, { u[1], d[1], v[1], (y1 + y2) / 2 }, { u[2], d[2], v[2], (z1 + z2) / 2 } };
    Begin(c); Push(); Mul(m); uCyl(r, r, len, 8, 3); Pop(); End();
}

/* ---- repeated small things ("instances"): position, scale, turn about y, colour, tilt ---- */

enum { K_BOX, K_CONE, K_SPH, K_CYL, K_ICO, K_ROCK, K_BLADE };
static void AddI(int k, double x, double y, double z, double sx, double sy, double sz, double ry, Hex col, double rx, double rz) {
    static const char *NAME[7] = { "box", "cone", "sph", "cyl", "ico", "rock", "blade" };
    if (dumpI) fprintf(dumpI, "%s %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %x\n", NAME[k], x, y, z, sx, sy, sz, rx, ry, rz, col);
    FILE *keep = dumpM;
    dumpM = NULL;
    MeshBuf *was = B;
    if (k == K_BLADE) B = &SCENE.grass;                        /* grass is kept apart: it casts no shadow */
    bool far = fabs(x) > W / 2 + 16 || fabs(z) > D / 2 + 16;   /* beyond the map: seen only from a distance */
    SetCol(col);
    At(x, y, z, rx, ry, rz);
    Scale(sx, sy, sz);
    anchored = true; anchorX = x; anchorZ = z;
    lodEmit = 1;                                               /* as it is */
    switch (k) {
    case K_BOX:   uBox(1, 1, 1); break;
    case K_CONE:  uCyl(0, 1, 1, far ? 8 : 12, 1); break;
    case K_SPH:   if (sx < 0.5) uSphere(4, 6, 0); else if (sx < 1) uSphere(6, 8, 0); else uSphere(8, 12, 0); break;
    case K_CYL:   uCyl(.8, 1, 1, sx < 0.2 ? 5 : 8, 0); break;
    case K_ICO:   uIco(!far && sx >= 2.0 ? 2 : 1, false); break;
    case K_ROCK:  uIco(sx < 0.6 ? 0 : sx < 2.5 ? 1 : 2, true); break;
    case K_BLADE: uCyl(0, 1, 1, 3, 0); break;
    }
    lodEmit = 2;                                               /* and plainer, for when it is far off */
    switch (k) {
    case K_BOX:   uBox(1, 1, 1); break;
    case K_CONE:  uCyl(0, 1, 1, 6, 1); break;
    case K_SPH:   if (sx < 0.5) uSphere(2, 4, 0); else if (sx < 1) uSphere(3, 5, 0); else uSphere(4, 6, 0); break;
    case K_CYL:   uCyl(.8, 1, 1, sx < 0.2 ? 3 : 4, 0); break;
    case K_ICO:   uIco(!far && sx >= 2.0 ? 1 : 0, false); break;
    case K_ROCK:  uIco(sx < 2.5 ? 0 : 1, true); break;
    case K_BLADE: V(0, -.5, 1, 0, 1, 1); V(.866, -.5, -.5, .866, 1, -.5); V(0, .5, 0, .866, 1, .5); break;      /* one face of the three */
    }
    lodEmit = 3;
    anchored = false;
    Pop();
    B = was;
    dumpM = keep;
}

/* walk along a polyline in steps: fn(x, z, heading, step length) at the middle of each step */
typedef void (*SegFn)(double x, double z, double ang, double sl);
static void Along(const P2 *pts, int n, double step, SegFn fn) {
    for (int i = 0; i < n - 1; i++) {
        P2 a = pts[i], b = pts[i + 1];
        double L = hypot(b.x - a.x, b.z - a.z), ang = atan2(b.x - a.x, b.z - a.z);
        int cnt = (int)floor(L / step + 0.5);
        if (cnt < 1) cnt = 1;
        for (int k = 0; k < cnt; k++) {
            double t = (k + .5) / cnt;
            fn(a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t, ang, L / cnt);
        }
    }
}
static void Block(const P2 *pts, int n, double r) {
    for (int i = 0; i < n - 1; i++) SolidLine(pts[i].x, pts[i].z, pts[i + 1].x, pts[i + 1].z, r);
}

static double wallH, wallT, fenceH, fenceWob;
static Hex wallCol, wallCap, fenceCol;
static int fenceStyle;
enum { ST_WHITE, ST_RAIL, ST_HEDGE, ST_GREY };

static void WallSeg(double x, double z, double ang, double sl) {
    double y = H(x, z);
    Hex c = Jit(wallCol, .05);
    AddI(K_BOX, x, y + wallH / 2 - .4, z, wallT, wallH + .8, sl + .04, ang, c, 0, 0);
    AddI(K_BOX, x, y + wallH + .2, z, wallT + .35, .45, sl + .06, ang, wallCap, 0, 0);
    ExclAdd(x, z, 2.6);
}
static void Wall(const P2 *pts, int n, double h, Hex col, double t, Hex cap) {
    wallH = h; wallCol = col; wallT = t; wallCap = cap;
    Along(pts, n, 2.4, WallSeg);
    Block(pts, n, t / 2 + .15);
}
static void FenceSeg(double x, double z, double ang, double sl) {
    double y = H(x, z), wob = fenceWob != 0 ? R(-fenceWob, fenceWob) : 0;
    AddI(K_BOX, x, y + fenceH / 2, z, .22, fenceH, .16, ang + PID / 2, fenceCol, 0, wob);
    AddI(K_BOX, x, y + fenceH * .35, z, .1, .14, sl + .02, ang, fenceCol, 0, 0);
    AddI(K_BOX, x, y + fenceH * .75, z, .1, .14, sl + .02, ang, fenceCol, 0, 0);
    ExclAdd(x, z, 1.5);
}
static void Fence(const P2 *pts, int n, Hex col, double h, double wobble) {
    fenceCol = col; fenceH = h; fenceWob = wobble;
    Along(pts, n, .9, FenceSeg);
    Block(pts, n, .3);
}
/* home boundaries: white dog-eared picket, red split rail, green hedge, grey pointed picket */
static void HedgeSeg(double x, double z, double ang, double sl) {
    double y = H(x, z);
    Hex c1 = Jit(0x2a8f2c, .05);
    AddI(K_BOX, x, y + 1.1, z, 1.8, 2.3, sl + .15, ang, c1, 0, 0);
    Hex c2 = Jit(0x38a836, .05);
    AddI(K_BOX, x, y + 2.3, z, 1.5, .35, sl + .1, ang, c2, 0, 0);
    ExclAdd(x, z, 2.2);
}
static void RailSeg(double x, double z, double ang, double sl) {
    double y = H(x, z), ox = sin(ang) * sl / 2, oz = cos(ang) * sl / 2;
    AddI(K_BOX, x - ox, y + .95, z - oz, .45, 1.9, .45, ang, 0x8a2016, 0, 0);
    Hex c1 = Jit(0xa8281c, .06);
    AddI(K_BOX, x, y + .7, z, .28, .3, sl + .4, ang, c1, 0, 0);
    Hex c2 = Jit(0xa8281c, .06);
    AddI(K_BOX, x, y + 1.45, z, .28, .3, sl + .4, ang, c2, 0, 0);
    ExclAdd(x, z, 2);
}
static void PicketSeg(double x, double z, double ang, double sl) {
    double y = H(x, z);
    Hex col = fenceStyle == ST_WHITE ? 0xfafafa : 0x9c9ca8;
    AddI(K_BOX, x, y + .5, z, .1, .14, sl + .02, ang, col, 0, 0);
    AddI(K_BOX, x, y + 1.15, z, .1, .14, sl + .02, ang, col, 0, 0);
    if (fenceStyle == ST_WHITE) {
        AddI(K_BOX, x, y + .68, z, .12, 1.36, .5, ang, col, 0, 0);
        AddI(K_BOX, x, y + 1.43, z, .12, .18, .3, ang, col, 0, 0);
    } else {
        AddI(K_BOX, x, y + .65, z, .12, 1.3, .36, ang, col, 0, 0);
        AddI(K_CONE, x, y + 1.48, z, .07, .38, .2, ang, col, 0, 0);
    }
    ExclAdd(x, z, 1.5);
}
static void FenceLine(const P2 *pts, int n, int st) {
    fenceStyle = st;
    if (st == ST_HEDGE) Along(pts, n, 2, HedgeSeg);
    else if (st == ST_RAIL) Along(pts, n, 3, RailSeg);
    else Along(pts, n, .72, PicketSeg);
    Block(pts, n, st == ST_HEDGE ? 1.0 : 0.35);
}
static void GatePosts(double x, double z, double ry, int st) {
    Site(x, z, ry);
    for (int s = -1; s <= 1; s += 2) {
        if (st == ST_HEDGE) { Box(2, 3.2, 2, 0x2a8f2c, s * 3.4, 1.6, 0); Sph(1.1, 0x38a836, s * 3.4, 3.5, 0); }
        else if (st == ST_RAIL) Box(.55, 2.4, .55, 0x8a2016, s * 3, 1.2, 0);
        else { Hex c = st == ST_WHITE ? 0xfafafa : 0x9c9ca8; Box(.45, 2, .45, c, s * 3, 1, 0); Sph(.32, c, s * 3, 2.15, 0); }
    }
    Pop();
}
/* north homes: gate in the south side */
static void HomeWalls(double cx, double z1, double z2, int st) {
    double d = cx < 0 ? -1 : 1, outer = d * 88, inner = d * 32;
    P2 a[2] = { { cx + d * 2.8, z2 }, { outer, z2 } };
    FenceLine(a, 2, st);
    P2 b[4] = { { outer, z1 }, { inner, z1 }, { inner, z2 }, { cx - d * 2.8, z2 } };
    FenceLine(b, 4, st);
    GatePosts(cx, z2, 0, st);
}
/* south homes: the gate is in the inner side; the south side is the estate wall */
static void SideGateHome(double cx, double z1, double z2, double gz, int st) {
    double d = cx < 0 ? -1 : 1, outer = d * 88, inner = d * 32;
    P2 a[3] = { { outer, z1 }, { inner, z1 }, { inner, gz - 2.8 } };
    FenceLine(a, 3, st);
    P2 b[2] = { { inner, gz + 2.8 }, { inner, z2 } };
    FenceLine(b, 2, st);
    GatePosts(inner, gz, PID / 2, st);
}

/* ---- plants ---- */

static bool InMap(double x, double z) { return fabs(x) < W / 2 && fabs(z) < D / 2; }

#define TREE_TALL 1.3                     /* trees are stretched upwards by this much; their footprint is unchanged */

/* Trees are still worked out where a river or a cliff face now is, so that every other plant keeps
   its place, and then taken away again. */
static bool OnBank(double x, double z) {
    double n = WorldBankN(x, z);
    return n > -.5 && n < 1.5;
}
static int markV, markF, markS, markT;
static bool thinned;                      /* this tree is one of those left out to keep the woods walkable */
static void TreeBegin(void) {
    markV = SCENE.scenery.count; markF = SCENE.sceneryFar.count; markS = NUM_SOLIDS; markT = NUM_TREES;
    ObjNew();
    if (curObj) SCENE.obj[curObj].round = true;
}
static bool NoPlants(double x, double z) {
    return WorldWater(x, z) < 12 || OnBank(x, z);
}
static void TreeEnd(double x, double z) {
    if (thinned || NoPlants(x, z)) { SCENE.scenery.count = markV; SCENE.sceneryFar.count = markF; NUM_SOLIDS = markS; NUM_TREES = markT; }
    curObj = 0;
}
static void Pine(double x, double z, double s) {
    TreeBegin();
    static const double T[4][3] = { { 3, 2.9, 3.6 }, { 4.9, 2.35, 3.2 }, { 6.6, 1.8, 2.8 }, { 8.1, 1.2, 2.3 } };
    double y = H(x, z);
    Hex g = Jit(0x23803a, .05);
    double r = R(0, 3);
    const double v = s * TREE_TALL;
    AddI(K_CYL, x, y + 1.1 * v, z, .42 * s, 2.2 * v, .42 * s, 0, 0x6b4423, 0, 0);
    for (int i = 0; i < 4; i++) {
        r += 1.3;
        Hex c = Jit(g, .03);
        AddI(K_CONE, x, y + T[i][0] * v, z, T[i][1] * s, T[i][2] * v, T[i][1] * s, r, c, 0, 0);
    }
    AddI(K_SPH, x, y + 9.3 * v, z, .3 * s, .4 * v, .3 * s, 0, 0x2f9a40, 0, 0);
    if (InMap(x, z)) { SolidCircle(x, z, .6 * s); TreeAdd(x, z, s); }
    TreeEnd(x, z);
}
static void Round(double x, double z, double s, Hex col) {
    TreeBegin();
    const double v = s * TREE_TALL, lift = 3.4 * (v - s);     /* a longer trunk carries the same crown higher */
    double y = H(x, z);
    AddI(K_CYL, x, y + 1.7 * v, z, .42 * s, 3.4 * v, .42 * s, 0, 0x7a4a26, 0, 0);
    y += lift;
    double ry = R(0, 3);
    Hex c = Jit(col, .05);
    AddI(K_ICO, x, y + 4.9 * s, z, 2.7 * s, 2.35 * s, 2.7 * s, ry, c, 0, 0);
    for (int k = 0; k < 4; k++) {
        double a = k * 1.57 + R(-.4, .4);
        double rr = R(1.4, 1.9) * s;
        double py = y + R(4.1, 5.4) * s;
        double sx = R(1.5, 1.95) * s;
        double sy = R(1.3, 1.6) * s;
        double sz = R(1.5, 1.95) * s;
        ry = R(0, 3);
        c = Jit(col, .07);
        AddI(K_ICO, x + cos(a) * rr, py, z + sin(a) * rr, sx, sy, sz, ry, c, 0, 0);
    }
    double px = x + R(-.4, .4) * s;
    double pz = z + R(-.4, .4) * s;
    c = Jit(col, .04);
    AddI(K_ICO, px, y + 6.6 * s, pz, 1.7 * s, 1.4 * s, 1.7 * s, 0, c, 0, 0);
    if (InMap(x, z)) { SolidCircle(x, z, .6 * s); TreeAdd(x, z, s); }
    TreeEnd(x, z);
}
static void Rock(double x, double z, double s, Hex col) {
    double sx = s * R(.9, 1.4);
    double sy = s * R(.6, 1);
    double sz = s * R(.9, 1.3);
    double ry = R(0, 3);
    Hex c = Jit(col, .06);
    double rx = R(-.3, .3);
    AddI(K_ROCK, x, H(x, z) + s * .3, z, sx, sy, sz, ry, c, rx, 0);
    ExclAdd(x, z, s + .5);
    if (s >= 1.2 && InMap(x, z)) SolidCircle(x, z, s * .85);
}
static void Flower(double x, double z, Hex col, double s) {
    AddI(K_CYL, x, H(x, z) + .35, z, .06, .7, .06, 0, 0x2a8a2a, 0, 0);
    AddI(K_SPH, x, H(x, z) + .8, z, s, s * .8, s, 0, col, 0, 0);
}
/* a grid of flowers; pal is indexed by column (byRow false) or row */
static void FlowerRows(double cx, double cz, int nx, int nz, double dx, double dz, const Hex *pal, int npal, bool byRow) {
    for (int i = 0; i < nx; i++)
        for (int j = 0; j < nz; j++)
            Flower(cx + (i - (nx - 1) / 2.0) * dx, cz + (j - (nz - 1) / 2.0) * dz, pal[(byRow ? j : i) % npal], .42);
}
static void VegRows(double cx, double z0, int n, bool pumpkins) {
    for (int i = 0; i < n; i++) {
        double z = z0 + i * 3.4;
        AddI(K_BOX, cx, H(cx, z) + .15, z, 18, .4, 1.7, 0, 0x7a4a24, 0, 0);
        for (int k = 0; k < 9; k++) {
            double x = cx - 8 + k * 2;
            if (pumpkins && (k + i) % 3 == 0) AddI(K_SPH, x, H(x, z) + .7, z, .85, .6, .85, 0, 0xf07a22, 0, 0);
            else AddI(K_SPH, x, H(x, z) + .7, z, .65, .5, .65, 0, i % 2 ? 0x3ac83a : 0x58d050, 0, 0);
        }
    }
}
static void Birdbath(double x, double z) {
    Site(x, z, 0);
    Cyl(1.6, 2, .5, 0xd8d8e0, 0, .25, 0, 24); Cyl(.4, .7, 2.2, 0xf4f4f4, 0, 1.4, 0, 8);
    Cyl(1.6, .6, .6, 0xf4f4f4, 0, 2.7, 0, 12); Cyl(1.4, 1.4, .1, 0x5cc8ff, 0, 3, 0, 12);
    Pop();
    SolidCircle(x, z, 1.9);
}
static void Arbor(double x, double z, double ry) {
    Site(x, z, ry);
    for (int s = -1; s <= 1; s += 2)
        for (int t = -1; t <= 1; t += 2) Box(.3, 4, .3, 0xf4f4f4, s * 2, 2, t * 1);
    Box(4.6, .3, 2.6, 0xf4f4f4, 0, 4.1, 0);
    for (int i = -2; i <= 2; i++) Box(.15, .2, 2.6, 0xf4f4f4, i, 4.4, 0);
    Pop();
}

/* ---- buildings ---- */

/* A way in: leaves a dark doorway in the wall and notes where it is. The door itself is drawn each
   frame so that it can swing open. (lx, cy, lz) is the middle of the door in the current frame. */
static void Door(int b, double lx, double cy, double lz, double w, double h, Hex col, double face, double roll, int leaves) {
    BoxR(w, h, .1, 0x1a1410, lx, cy, lz - .1, 0, 0, roll);
    const double (*m)[4] = XS[xt];
    double y0 = cy - h / 2;
    Building *d = &BUILDINGS[b];
    d->doorX = (float)(m[0][0] * lx + m[0][1] * y0 + m[0][2] * lz + m[0][3]);
    d->doorY = (float)(m[1][0] * lx + m[1][1] * y0 + m[1][2] * lz + m[1][3]);
    d->doorZ = (float)(m[2][0] * lx + m[2][1] * y0 + m[2][2] * lz + m[2][3]);
    d->face = (float)face; d->doorW = (float)w; d->doorH = (float)h; d->leaves = leaves;
    d->doorCol = (Color){ (col >> 16) & 255, (col >> 8) & 255, col & 255, 255 };
}

/* a gabled house standing on the current site, door on its +z side */
static void House(int b, double face, double w, double d, double h, Hex wall, Hex roofC, double rh, bool ridgeX, Hex door, bool chim, double over, bool bigDoor) {
    static const Hex BLOOM[4] = { 0xff4a6a, 0xffd040, 0xff80c0, 0xff5a3a };
    Box(w, h, d, wall, 0, h / 2, 0);
    if (ridgeX) Roof(d, w, rh, roofC, h, over, true, 0, 0, 0); else Roof(w, d, rh, roofC, h, over, false, 0, 0, 0);
    if (bigDoor) Door(b, 0, 1.9, d / 2 + .3, 1.8 * 1.3, 3 * 1.25, door, face, 0, 1); else Door(b, 0, 1.5, d / 2 + .3, 1.8, 3, door, face, 0, 1);
    for (int sx = -1; sx <= 1; sx += 2) {
        Box(1.7, 1.5, .3, WIN, sx * w * .3, h * .58, d / 2 + .1);
        Box(.3, 1.5, 1.7, WIN, sx * (w / 2 + .1), h * .58, 0);
    }
    if (chim) {
        Box(1.2, 3.2, 1.2, 0x8a4a3a, w * .28, h + rh * .6, -d * .15);
        Box(1.6, .35, 1.6, 0x6a3a2a, w * .28, h + rh * .6 + 1.7, -d * .15);
    }
    /* trim: door frame, step and knob, window frames, sills and flower boxes, ridge, plinth */
    Box(2.4, 3.4, .22, 0xf6f0e0, 0, 1.6, d / 2 + .02); Box(2.8, .3, 1.1, 0xb8b0a0, 0, .15, d / 2 + .55); Sph(.12, 0xe0b440, .6, 1.5, d / 2 + .3);
    for (int sx = -1; sx <= 1; sx += 2) {
        double wx = sx * w * .3, wy = h * .58;
        Box(2.15, 1.95, .2, 0xf6f0e0, wx, wy, d / 2 + .02); Box(.1, 1.5, .34, 0xf6f0e0, wx, wy, d / 2 + .12);
        Box(2.3, .22, .5, 0xf6f0e0, wx, wy - 1, d / 2 + .25);
        Box(1.9, .45, .5, 0x8a4a2a, wx, wy - 1.35, d / 2 + .35);
        for (int k = 0; k < 4; k++) Sph(.2, BLOOM[k], wx - .7 + k * .47, wy - 1.05, d / 2 + .4);
        Box(.2, 1.95, 2.15, 0xf6f0e0, sx * (w / 2 + .02), wy, 0);
    }
    CylR(.22, .22, (ridgeX ? w : d) + over * 2, 0x7a2a1a, 0, h + rh + .05, 0, 12, ridgeX ? 0 : PID / 2, 0, ridgeX ? PID / 2 : 0);
    Box(w + .3, .5, d + .3, 0xb8b0a0, 0, .25, 0);
}

static void Tower(double x, double z, double r, double h, Hex roofC) {
    int was = ObjNew();                                        /* each tower fades by itself */
    Cyl(r, r * 1.04, h, STONE, x, h / 2, z, 16);
    for (int i = 0; i < 10; i++) {
        double a = i / 10.0 * PID * 2;
        Box(1, 1.4, 1, STONE, x + cos(a) * r * .92, h + .7, z + sin(a) * r * .92);
    }
    if (roofC) Cone(r * 1.15, r * 1.9, roofC, x, h + 1.4 + r * .95, z, 16);
    Box(1, 2.4, .3, WIN, x, h * .7, z + r + .05);
    curObj = was;
    SolidCircle(CASTLE_X + x, CASTLE_Z + z, r + .2);
}
static void BuildCastle(void) {
    Site(CASTLE_X, CASTLE_Z, 0);
    Box(36, 12, 3, STONE, 0, 6, 8); Box(6.2, 8.4, .5, 0x2a1a10, 0, 4.2, 9.6); Door(B_CASTLE, 0, 3.7, 10.0, 5, 7.4, 0x8a5420, 0, 0, 2);
    Box(2.6, 3, .4, 0xc02020, 0, 10, 9.8); Box(1.2, 1.2, .45, 0xfcfc54, 0, 10, 9.9);
    for (double x = -17; x <= 17.1; x += 2.4) Box(1.2, 1.4, 3.2, STONE, x, 12.7, 8);
    Tower(-6.6, 9, 3.6, 16, 0); Tower(6.6, 9, 3.6, 16, 0); Tower(-20, 6, 5, 22, ROOFBLUE); Tower(20, 6, 5, 22, ROOFBLUE);
    int gate = ObjNew();                                       /* the keep is its own object, apart from the gatehouse */
    Box(26, 20, 14, STONE2, 0, 10, -6);
    int keep = curObj;
    curObj = 0;                                                /* what stands on the roof never fades: the player walks among it */
    /* the roof of the keep can be walked on: a parapet all round, a hatch above each staircase of the
       hall, and a place for an object looking out over the gate */
    {
        const double hw = ROOF_HW, z0 = ROOF_Z0, z1 = ROOF_Z1, t = ROOF_WALL, zm = (z0 + z1) / 2;
        Box(hw * 2, 1.3, t, STONE2, 0, ROOF_H + .65, z1 - t / 2); Box(hw * 2, 1.3, t, STONE2, 0, ROOF_H + .65, z0 + t / 2);
        for (int s = -1; s <= 1; s += 2) Box(t, 1.3, z1 - z0, STONE2, s * (hw - t / 2), ROOF_H + .65, zm);
        for (double x = -hw + .6; x <= hw - .5; x += 2.48) { Box(1.2, .9, t, STONE2, x, ROOF_H + 1.75, z1 - t / 2); Box(1.2, .9, t, STONE2, x, ROOF_H + 1.75, z0 + t / 2); }
        for (double z = z0 + 2.2; z <= z1 - 2; z += 2.4)
            for (int s = -1; s <= 1; s += 2) Box(t, .9, 1.2, STONE2, s * (hw - t / 2), ROOF_H + 1.75, z);
        Box(hw * 2 - t * 2, .1, z1 - z0 - t * 2, 0xa9a9b8, 0, ROOF_H + .05, zm);                  /* paving */
        Cyl(1.6, 1.6, .08, 0xe8c860, ROOF_SPOT_X, ROOF_H + .14, ROOF_SPOT_Z, 24);               /* the place for an object */
        Cyl(1.25, 1.25, .1, 0xf6e6a8, ROOF_SPOT_X, ROOF_H + .15, ROOF_SPOT_Z, 24);
        for (int s = -1; s <= 1; s += 2) {
            double x = s * HATCH_X, z = HATCH_Z;
            Box(3.2, .3, 3.8, 0x6a3e1e, x, ROOF_H + .15, z); Box(2.5, .32, 3.1, 0x1a1410, x, ROOF_H + .16, z);      /* frame and the dark way down */
            for (int k = 0; k < 3; k++) Box(2.5, .08, .5, 0x8c8c9c, x, ROOF_H + .3 - k * .02, z + 1.2 - k * .8);     /* the top steps */
            BoxR(2.9, 3.4, .16, 0x8a5a34, x, ROOF_H + 1.85, z - 2.3, -.28, 0, 0);                                  /* the lid, propped open */
            Box(.2, .2, 3.4, 0x3a2414, x, ROOF_H + 1.9, z - 2.25);
        }
    }
    static const double WX[4] = { -8, -3, 3, 8 };
    curObj = keep;
    for (int i = 0; i < 4; i++) Box(1.2, 2.6, .3, WIN, WX[i], 15, 1.1);
    curObj = gate;
    Tower(-12, -12, 2.8, 26, ROOFBLUE); Tower(12, -12, 2.8, 26, ROOFBLUE); Tower(0, -8, 4, 29, ROOFBLUE);
    curObj = 0;
    Box(.15, 4, .15, 0xffffff, 0, 39.5, -8);                   /* flagpole; the flag itself is drawn each frame */
    curObj = gate;
    Pop();
    SolidBox(CASTLE_X, CASTLE_Z + 3.5, 18, 6, 0, .2);           /* gatehouse wall and the yard behind it */
    SolidBox(CASTLE_X, CASTLE_Z - 6, 13, 7, 0, .2);             /* keep */
}

static void BuildBigTree(void) {                               /* thick trunk forking into two big branches */
    static const double BR[2][3] = { { .62, 10, .15 }, { -.55, 9, -.2 } };
    const Hex bark = 0x7a4a26;
    Site(BIGTREE_X, BIGTREE_Z, 0);
    Cyl(1.2, 1.9, 9, bark, 0, 4.5, 0, 10);
    for (int i = 0; i < 2; i++) {
        double rz = BR[i][0], len = BR[i][1];
        At(0, 8.2, 0, 0, BR[i][2], rz);
        Cyl(.6, 1.1, len, bark, 0, len / 2, 0, 9);
        double L[5][4] = { { 0, len + 1.5, 0, 4.6 }, { 2.6, len, 1.6, 3.4 }, { -2.4, len + .4, -1.4, 3.4 }, { .6, len + 3.4, -.8, 3 }, { -1, len - .4, 2.6, 3 } };
        for (int k = 0; k < 5; k++) {
            Begin(0x44b03c); At(L[k][0], L[k][1], L[k][2], 0, 0, -rz); Scale(L[k][3], L[k][3] * .82, L[k][3]); uIco(1, false); Pop(); End();
        }
        Pop();
    }
    for (int i = 0; i < 5; i++) {                              /* roots */
        double a = i * 1.26 + .3;
        BoxR(.7, .7, 3.6, 0x6a3e1e, sin(a) * 1.9, .25, cos(a) * 1.9, .12, a, 0);
    }
    Pop();
    SolidCircle(BIGTREE_X, BIGTREE_Z, 2.4);
}

static void BuildPumpkinHouse(void) {
    Site(PUMPKIN_X, PUMPKIN_Z, 0);
    for (int i = 0; i < 10; i++) {
        double a = i / 10.0 * PID * 2;
        SphS(4.7, i % 2 ? 0xe8681c : 0xf27a22, cos(a) * 4.8, 5.6, sin(a) * 4.8, 1, 1.22, 1);
    }
    Sph(6.2, 0xe8681c, 0, 6, 0);
    CylR(.8, 1.2, 3.4, 0x3a7a20, 0, 12.3, 0, 7, 0, 0, .2);
    Box(3.2, 4.1, 1.2, 0x6a3a14, 0, 2.05, 8.8);                 /* porch block; the door hangs in front of it */
    Door(B_PUMPKIN, 0, 1.9, 9.55, 2.6, 3.8, 0x8a4a1c, 0, 0, 1);
    for (int s = -1; s <= 1; s += 2) BoxR(1.6, 1.6, .5, WIN, s * 4.6, 6.4, 8.1, 0, s * .5, 0);
    for (int i = 0; i < 6; i++) {
        double a = i * 1.05 + .3;
        SphS(2.2, 0x2f9a2a, cos(a) * 9.5, .4, sin(a) * 9.5, 1, .25, 1);
    }
    Pop();
    for (int i = 0; i < 7; i++) {                              /* small pumpkins by the door */
        double a = R(-.8, .8) + PID / 2;
        double r = R(12, 16);
        double x = PUMPKIN_X + cos(a) * r * 1.3, z = PUMPKIN_Z + sin(a) * r * .6 + 3;
        AddI(K_SPH, x, H(x, z) + .8, z, 1.3, .9, 1.3, 0, 0xf07a22, 0, 0);
        AddI(K_CYL, x, H(x, z) + 1.8, z, .15, .5, .15, 0, 0x3a7a20, 0, 0);
    }
    SolidCircle(PUMPKIN_X, PUMPKIN_Z, 9.4);
}

static void BuildSchool(void) {
    Site(SCHOOL_X, SCHOOL_Z, 0);
    Box(12, 7, 16, 0xb4281c, 0, 3.5, 0);
    Roof(12, 16, 5, 0x6e1a14, 7, .8, false, 0, 0, 0);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) Box(.5, 7.1, .5, 0xf4f4f4, sx * 6, 3.55, sz * 8);
    Box(3.2, 4.2, .3, 0xf4f4f4, 0, 2.1, 8.1); Door(B_SCHOOL, 0, 1.9, 8.42, 2.6, 3.6, 0x8a1a14, 0, 0, 1);
    for (int s = -1; s <= 1; s += 2) {
        Box(1.8, 1.8, .3, WIN, s * 3.8, 4.4, 8.1);
        for (int z = -4; z <= 4; z += 4) Box(.3, 1.8, 1.8, WIN, s * 6.1, 4, z);
    }
    Box(3, 3.4, 3, 0xb4281c, 0, 12.4, 5.5);                    /* bell tower */
    ConeR(2.6, 3.2, 0x6e1a14, 0, 15.7, 5.5, 4, 0, PID / 4, 0);
    Sph(.6, 0xfcd030, 0, 12.6, 7.1);
    Cyl(.15, .15, 16, 0xf4f4f4, -11, 8, 7, 6);                 /* flagpole */
    Box(5, .5, 4, 0xe8d090, 10, .25, 11);
    Pop();
    SolidBox(SCHOOL_X, SCHOOL_Z, 6, 8, 0, .3);
    SolidCircle(SCHOOL_X - 11, SCHOOL_Z + 7, .4);
}

static void BuildCrookedHouse(void) {
    const double cx = CROOKED_X, cz = CROOKED_Z;
    Site(cx, cz, PID / 2);                                     /* door faces east */
    At(0, 0, 0, -.05, 0, .13);
    Box(10, 7, 8, 0x8a5a36, 0, 3.5, 0);
    for (double y = 1; y < 7; y += 1.2) Box(10.1, .12, 8.1, 0x6a3e22, 0, y, 0);
    Roof(8, 10, 4.5, 0xc83a2a, 7, 1, true, 0, 0, -.08);
    BoxR(1.3, 4, 1.3, 0x7a4a3a, 2.5, 10.5, -1, 0, 0, .3);
    Door(B_CROOKED, -1.5, 1.6, 4.2, 1.8, 3.2, 0x4a2a12, PID / 2, -.12, 1);
    BoxR(1.7, 1.5, .3, WIN, 2.6, 4.6, 4.1, 0, 0, .2);
    Pop();
    Pop();
    ExclAdd(cx, cz, 17);
    P2 f[6] = { { cx + 12, cz + 3.3 }, { cx + 12, cz + 11 }, { cx - 12, cz + 11 }, { cx - 12, cz - 11 }, { cx + 12, cz - 11 }, { cx + 12, cz - .3 } };
    Fence(f, 6, 0x9a4a2a, 1.6, .25);
    Site(cx + 12, cz + 1.5, 0);
    for (int s = -1; s <= 1; s += 2) BoxR(.5, 2.2, .5, 0x7a3a1e, 0, 1.1, s * 1.8, s * .08, 0, 0);
    Pop();
    SolidBox(cx, cz, 4.2, 5.2, 0, .3);
}

/* Banbury Cross: a hexagonal three-tier Gothic cross on a roundabout */
#define ST  0xd2c6a2u
#define ST2 0xbcae88u
#define DK  0x2e2a3au
#define GILT 0xe0b440u
static void Hexagon(double r, double h, double y, Hex col) { Cyl(r, r, h, col, 0, y, 0, 6); }
static void Pinnacle(double x, double z, double y0, double y1, double r) {
    double ry = atan2(x, z);
    BoxR(r, y1 - y0, r, ST, x, (y0 + y1) / 2, z, 0, ry, 0);
    ConeR(r * .75, r * 3.2, ST, x, y1 + r * 1.6, z, 4, 0, PID / 4 + ry, 0);
    Sph(r * .22, GILT, x, y1 + r * 3.3, z);
}
/* one tier: hexagonal core, an arched niche and gable on each face, a pinnacle on each corner */
static void Stage(double r, double y0, double h, double archW, double archH, double gH) {
    Hexagon(r, h, y0 + h / 2, ST); Hexagon(r + .28, .35, y0 + h + .17, ST2); Hexagon(r + .2, .3, y0 + .15, ST2);
    double a = r * cos(PID / 6);
    for (int k = 0; k < 6; k++) {
        double ny = y0 + h * .42;
        At(0, 0, 0, 0, PID / 6 + k * PID / 3, 0);
        Box(archW, archH, .22, DK, 0, ny, a + .02);
        HalfDisc(archW / 2, DK, 0, ny + archH / 2, a + .14);
        Torus(archW / 2 + .08, .09, 6, 18, PID, ST2, 0, ny + archH / 2, a + .16, 0, 0, 0);
        Box(.14, archH, .2, ST2, 0, ny, a + .12);
        Begin(ST); At(0, y0 + h - .1, a + .05, 0, 0, 0); uPrism(r * .95 / 2, gH, .3); Pop(); End();
        Sph(.16, GILT, 0, y0 + h - .1 + gH + .1, a + .05);
        Pop();
        double ca = k * PID / 3;
        Pinnacle(sin(ca) * (r + .15), cos(ca) * (r + .15), y0, y0 + h + .4, .42 * r / 3.2 + .12);
    }
}
static void BuildCross(void) {
    static const Hex PEB[6] = { 0xd8d2c4, 0xa8a49c, 0xc4b89c, 0x8c8a86, 0xe4e0d8, 0xb09c80 };
    static const double RING[4][2] = { { 19, 0 }, { 24, .28 }, { 24, -.28 }, { 29, 0 } };
    const double mx = CROSS_X, mz = CROSS_Z;
    Site(mx, mz, 0);
    Hexagon(6.4, .6, .3, ST2); Hexagon(5.6, .6, .9, ST); Hexagon(4.8, .6, 1.5, ST2);
    Stage(3.3, 1.8, 6.4, 1.7, 3.6, 1.6);
    Stage(2.45, 8.6, 4.6, 1.25, 2.4, 1.2);
    Stage(1.7, 13.6, 3.2, .85, 1.6, .9);
    Cone(1.55, 6.2, ST, 0, 20.1, 0, 6);                        /* spire with crockets, then the gilded cross */
    for (int k = 0; k < 6; k++) {
        double ca = k * PID / 3;
        for (double t = .15; t < .9; t += .22) {
            double r = 1.55 * (1 - t), y = 17 + t * 6.2;
            ConeR(.16, .45, ST2, sin(ca) * (r + .1), y, cos(ca) * (r + .1), 4, .5 * sin(ca), 0, -.5 * cos(ca));
        }
    }
    Sph(.35, GILT, 0, 23.3, 0); Box(.32, 2.6, .32, GILT, 0, 24.8, 0); Box(1.6, .32, .32, GILT, 0, 25.3, 0);
    Begin(0xbdb6a4); At(0, .07, 0, 0, 0, 0); uRing(7.9, 13.1, 96); Pop(); End();      /* bed of the pebble road */
    Pop();
    double ry = H(mx, mz);
    for (int i = 0; i < 1100; i++) {
        double a = R(0, PID * 2);
        double r = sqrt(R(8.1 * 8.1, 12.9 * 12.9));
        double x = mx + cos(a) * r, z = mz + sin(a) * r;
        double s = R(.18, .42);
        double sx = s * R(.8, 1.3);
        double sz = s * R(.8, 1.3);
        double rot = R(0, 3);
        AddI(K_SPH, x, ry + .1, z, sx, s * .45, sz, rot, PEB[i % 6], 0, 0);
    }
    static const double KERB[2] = { 7.8, 13.2 };
    for (int q = 0; q < 2; q++) {
        double rr = KERB[q];
        int n = (int)floor(rr * 5.5 + .5);
        for (int k = 0; k < n; k++) {
            double a = (double)k / n * PID * 2;
            Hex c = Jit(0x9a968e, .05);
            AddI(K_BOX, mx + cos(a) * rr, ry + .15, mz + sin(a) * rr, .45, .3, rr * 2 * PID / n * .92, a, c, 0, 0);
        }
    }
    for (int k = 0; k < 4; k++)                                 /* trees around the plaza, clear of the four roads */
        for (int q = 0; q < 4; q++) {
            double a = PID / 4 + k * PID / 2 + RING[q][1];
            double s = R(1, 1.35);
            Round(mx + cos(a) * RING[q][0], mz + sin(a) * RING[q][0], s, 0x4cb83c);
        }
    SolidCircle(mx, mz, 6.5);
}

/* The shoe house is a lofted boot: rounded cross-sections swept from the toe (west) to the back of
   the tall shaft (east), on a sole, with laces, a roof, windows and a door. */
#define SHOE_SH 17.0
#define SHOE_X0 (-14.6)
#define SHOE_X1 11.9
static double Sq(double v) { return sqrt(fmax(0, 1 - v * v)); }
static double ShoeTop(double x) {
    double vamp = 5 + 3.6 * SStep(-11, -1, x), y = vamp + (SHOE_SH - vamp) * SStep(-1.4, 1.4, x);
    if (x < -11) y *= Sq((x + 11) / 3.62) * .75 + .25;
    return y;
}
static double ShoeWid(double x) {
    double w = 5.6;
    if (x < -8) w *= Sq((x + 8) / 6.65);
    if (x > 8) w *= 1 - .12 * SStep(8, 11, x);
    if (x > 10.9) w *= Sq((x - 10.9) / 1.05);
    return w;
}
static double ShoeFront(double y) {
    for (double x = -1.8; x < 2; x += .02) if (ShoeTop(x) >= y) return x;
    return 1;
}
static void ShoeRing(int i, int j, int n, int m, double p[3]) {
    double t = (double)i / n, x = SHOE_X0 + (SHOE_X1 - SHOE_X0) * (1 - cos(t * PID)) / 2;
    double w = fmax(.02, ShoeWid(x)), top = fmax(.4, ShoeTop(x)), cap = x > 10.9 ? Sq((x - 10.9) / 1.05) : 1;
    double ry = top / 2 * fmax(.04, cap), a = (double)(j % m) / m * PID * 2, c = cos(a), s = sin(a);
    p[0] = x;
    p[1] = top / 2 + ry * (s < 0 ? -1 : 1) * pow(fabs(s), 2 / 3.0);
    p[2] = w * (c < 0 ? -1 : 1) * pow(fabs(c), 2 / 3.0);
}
static void ShoeNormal(int i, int j, int n, int m, double nn[3]) {
    double a[3], b[3], c[3], d[3];
    ShoeRing(i > 0 ? i - 1 : i, j, n, m, a); ShoeRing(i < n ? i + 1 : i, j, n, m, b);
    ShoeRing(i, j + m - 1, n, m, c); ShoeRing(i, j + 1, n, m, d);
    double u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, v[3] = { d[0] - c[0], d[1] - c[1], d[2] - c[2] };
    nn[0] = u[1] * v[2] - u[2] * v[1]; nn[1] = u[2] * v[0] - u[0] * v[2]; nn[2] = u[0] * v[1] - u[1] * v[0];
}
/* sole and welt: the boot's outline seen from above, grown by pad, between two heights */
static void ShoeSlab(double pad, double y0, double y1, Hex col) {
    const int n = 80;
    Begin(col);
    for (int k = -1; k <= n; k++) {
        double x0 = SHOE_X0 + (SHOE_X1 - SHOE_X0) * k / n, x1 = SHOE_X0 + (SHOE_X1 - SHOE_X0) * (k + 1) / n;
        double w0 = ShoeWid(x0) + pad, w1 = ShoeWid(x1) + pad;
        if (k < 0) { x0 = SHOE_X0 - pad; w0 = 0; }
        if (k == n) { x1 = SHOE_X1 + pad; w1 = 0; }
        V(x0, y1, -w0, 0, 1, 0); V(x0, y1, w0, 0, 1, 0); V(x1, y1, w1, 0, 1, 0);
        V(x0, y1, -w0, 0, 1, 0); V(x1, y1, w1, 0, 1, 0); V(x1, y1, -w1, 0, 1, 0);
        for (int s = -1; s <= 1; s += 2) {
            double nx = -(w1 - w0), nz = (x1 - x0);
            V(x0, y0, s * w0, nx, 0, s * nz); V(x1, y0, s * w1, nx, 0, s * nz); V(x1, y1, s * w1, nx, 0, s * nz);
            V(x0, y0, s * w0, nx, 0, s * nz); V(x1, y1, s * w1, nx, 0, s * nz); V(x0, y1, s * w0, nx, 0, s * nz);
        }
    }
    End();
}
static void ShoeWindow(double x, double y, int side, double wW, double wH) {
    double z = side * (ShoeWid(x) + .06);
    Box(wW + .4, wH + .4, .2, 0xf4ecd8, x, y, z);
    Box(wW, wH, .22, WIN, x, y, z + side * .03);
    for (int s = -1; s <= 1; s += 2) Box(.7, wH + .2, .18, 0x2f7a3a, x + s * (wW / 2 + .6), y, z + side * .02);
    Box(.12, wH, .24, 0xf4ecd8, x, y, z + side * .05);
}
static void BuildShoeHouse(void) {
    const int N = 96, M = 56;
    const Hex lace = 0xf4f0e4, eye = 0xd8b040, cream = 0xf4ecd8;
    Site(SHOE_X, SHOE_Z, 0);
    Begin(0xb87434);                                           /* leather body */
    At(0, 1.5, 0, 0, 0, 0);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < M; j++) {
            static const int Q[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
            for (int k = 0; k < 6; k++) {
                double p[3], nn[3];
                ShoeRing(i + Q[k][0], j + Q[k][1], N, M, p);
                ShoeNormal(i + Q[k][0], j + Q[k][1], N, M, nn);
                V(p[0], p[1], p[2], nn[0], nn[1], nn[2]);
            }
        }
    for (int j = 0; j < M; j++) {                               /* close the toe and the back of the shaft */
        double a[3], b[3];
        ShoeRing(0, j, N, M, a); ShoeRing(0, j + 1, N, M, b);
        V(SHOE_X0 - .05, ShoeTop(SHOE_X0) / 2, 0, -1, 0, 0); V(a[0], a[1], a[2], -1, 0, 0); V(b[0], b[1], b[2], -1, 0, 0);
        ShoeRing(N, j, N, M, a); ShoeRing(N, j + 1, N, M, b);
        V(SHOE_X1 + .05, 8, 0, 1, 0, 0); V(a[0], a[1], a[2], 1, 0, 0); V(b[0], b[1], b[2], 1, 0, 0);
    }
    Pop();
    End();
    ShoeSlab(.55, 0, 1.1, 0x2e1c10);
    ShoeSlab(.35, 1.25, 1.6, 0x5a3418);
    Box(5.2, 1.4, 9.6, 0x2e1c10, 8.6, -.4, 0);                 /* heel */
    /* laces up the front of the shaft */
    double ex[6], ey[6];
    for (int k = 0; k < 6; k++) {
        double y = 9.4 + k * 1.35, x = ShoeFront(y) - .25;
        for (int s = -1; s <= 1; s += 2) Torus(.26, .08, 8, 16, 2 * PID, eye, x, y + 1.5, s * 1.9, 0, PID / 2, 0);
        ex[k] = x - .12; ey[k] = y + 1.5;
    }
    for (int k = 0; k < 5; k++)
        for (int s = -1; s <= 1; s += 2) Rod(ex[k], ey[k], s * 1.9, ex[k + 1], ey[k + 1], -s * 1.9, .1, lace);
    for (int s = -1; s <= 1; s += 2) {                         /* the bow */
        Torus(.8, .1, 8, 20, 2 * PID, lace, ex[5] - .2, ey[5] + .4, s * .9, 0, PID / 2, s * .5);
        Rod(ex[5], ey[5], 0, ex[5] - .3, ey[5] - 1.6, s * .7, .1, lace);
    }
    Begin(0xc8884a);                                           /* tongue peeking above the roof line */
    At(ShoeFront(SHOE_SH) + .2, SHOE_SH + 2.4, 0, 0, 0, 0); Scale(1.5 * .35, 1.5, 1.5); uSphere(12, 16, .6); Pop();
    End();
    Roof(11.6, 10.4, 4.6, 0xc43a22, SHOE_SH + 1.1, .9, true, 6.2, 0, 0);
    Cyl(.7, .8, 3.6, 0x8a4a3a, 8.8, SHOE_SH + 4.6, -2.2, 12); Cyl(.85, .85, .4, 0x6a3a2a, 8.8, SHOE_SH + 6.5, -2.2, 12);
    for (int side = -1; side <= 1; side += 2) {
        ShoeWindow(3.6, 11.4, side, 1.7, 1.9); ShoeWindow(8.6, 11.4, side, 1.7, 1.9); ShoeWindow(6.1, 15, side, 1.5, 1.6);
        ShoeWindow(-6, 4.6, side, 1.8, 1.5); ShoeWindow(-1.2, 5.6, side, 1.5, 1.5);
    }
    double z = ShoeWid(5.4) + .08;                              /* arched door with two steps, on the south side */
    Door(B_SHOE, 5.4, 3.2, z + .2, 2.4, 3.4, 0x5a2a10, 0, 0, 1);
    HalfDisc(1.2, 0x5a2a10, 5.4, 4.88, z + .16);
    Torus(1.25, .12, 8, 24, PID, cream, 5.4, 4.88, z + .18, 0, 0, 0);
    Sph(.13, eye, 6.2, 3.1, z + .2);
    Box(3.6, .5, 2, 0x8a8a96, 5.4, .25, z + 1); Box(3, .5, 1.2, 0x9a9aa6, 5.4, .75, z + .6);
    for (double x = -12.5; x < 9; x += .9)                      /* stitching along the vamp */
        for (int s = -1; s <= 1; s += 2) Sph(.09, 0x6a3a18, x, 2.45, s * (ShoeWid(x) + .03));
    Pop();
    SolidBox(SHOE_X - 1.4, SHOE_Z, 10.6, 3.2, 0, 2.4);

    /* swing frame in the yard; the two seats are drawn each frame */
    Site(SHOE_X - 27, SHOE_Z + 9, .15);
    for (int s = -1; s <= 1; s += 2)
        for (int t = -1; t <= 1; t += 2) BoxR(.3, 5.4, .3, 0xd02020, s * 3.4, 2.5, t * .9, -t * .2, 0, 0);
    CylR(.18, .18, 7.4, 0xf4f4f4, 0, 5, 0, 6, 0, 0, PID / 2);
    Pop();
    ExclAdd(SHOE_X - 27, SHOE_Z + 9, 6);
    SolidBox(SHOE_X - 27, SHOE_Z + 9, 3.6, 1.2, .15, .3);

    /* brick yard wall, gate to the south in front of the door */
    const Hex BRK = 0xb4583a, BCAP = 0x86382a;
    double gx = SHOE_X + 5.4, x1 = SHOE_X - 30, x2 = SHOE_X + 22, z1 = SHOE_Z - 13, z2 = SHOE_Z + 21;
    P2 w[6] = { { gx - 3.8, z2 }, { x1, z2 }, { x1, z1 }, { x2, z1 }, { x2, z2 }, { gx + 3.8, z2 } };
    Wall(w, 6, 2.6, BRK, 1.2, BCAP);
    for (int s = -1; s <= 1; s += 2) {
        Site(gx + s * 3.8, z2, 0);
        Box(1.8, 3.8, 1.8, 0xa04a30, 0, 1.9, 0); Box(2.2, .4, 2.2, BCAP, 0, 4, 0); Sph(.55, BCAP, 0, 4.6, 0);
        Pop();
        SolidCircle(gx + s * 3.8, z2, 1.1);
    }
    for (double x = x1 + 4; x < x2 - 2; x += 6)
        for (double zz = z1 + 4; zz < z2 - 2; zz += 6) ExclAdd(x, zz, 4.5);
}

/* the four walled homes inside the estate: NW (C1-C2), NE (E1-E2), SW (C3-C4), SE (E3-E4) */
static void BuildHomes(void) {
    static const Hex F3[3] = { 0xff4040, 0xfcfc54, 0xff80c0 }, F4[4] = { 0xff4040, 0xfcfc54, 0xffffff, 0xff80c0 };
    static const Hex F4B[4] = { 0xff5050, 0xffd040, 0xc070ff, 0xffffff }, F2[2] = { 0xff4040, 0xfcfc54 };
    HomeWalls(-57, -110, -36, ST_WHITE); HomeWalls(57, -110, -36, ST_RAIL);
    SideGateHome(-57, -14, 76, 50, ST_HEDGE); SideGateHome(57, -14, 76, 50, ST_GREY);
    /* NW: back garden with a shed (C1) and front yard (C2) */
    Site(-73, -100, PID / 2);
    House(B_SHED, PID / 2, 6, 5, 3.4, 0xf4f4f4, ROOFBLUE, 2.4, true, 0x7a3b1a, false, .9, false);
    Pop();
    SolidBox(-73, -100, 3, 2.5, PID / 2, .3);
    VegRows(-50, -104, 4, false); Birdbath(-49, -50); Round(-74, -48, .85, 0x4cb83c);
    for (int i = 0; i < 12; i++) Flower(-68 + i * 1.1, -58, F3[i % 3], .42);
    /* NE: back garden (E1) */
    VegRows(66, -104, 4, true); Round(40, -100, .8, 0x4cb83c);
    /* SW: back garden (C3) and front yard (C4) */
    Birdbath(-57, 4);
    for (int i = 0; i < 28; i++) {
        double a = i / 28.0 * PID * 2;
        Flower(-57 + cos(a) * 5, 4 + sin(a) * 5, F4[i % 4], .42);
    }
    for (int s = -1; s <= 1; s += 2) FlowerRows(-57 + s * 15, 6, 4, 4, 1.4, 2.2, F4B, 4, true);
    Arbor(-44, 59, 0); FlowerRows(-70, 46, 6, 1, 1.4, 1, F2, 2, false); Round(-74, 58, .8, 0x4cb83c);
    /* SE: back garden (E3) and front yard (E4) */
    VegRows(50, -4, 5, true); Arbor(74, 6, PID / 2);
    for (int s = -1; s <= 1; s += 2) FlowerRows(57 + s * 12, 60, 4, 3, 1.5, 2, F3, 3, true);
    Round(76, 58, .8, 0x4cb83c);
}

static void HedgeRow(double x, double z, double ang, double sl) {
    Hex c = Jit(0x2c962c, .04);
    AddI(K_BOX, x, H(x, z) + .8, z, 1.8, 1.6, sl - .2, ang, c, 0, 0);
    ExclAdd(x, z, 2);
}

static void BuildLandmarks(void) {
    static const Hex F3[3] = { 0xff4040, 0xfcfc54, 0xff80c0 };
    /* A1 well on the hilltop */
    Site(WELL_X, WELL_Z, .3);
    Cyl(2, 2.1, 1.8, STONE2, 0, .9, 0, 14); Cyl(1.6, 1.6, .1, 0x10183a, 0, 1.82, 0, 24);
    for (int s = -1; s <= 1; s += 2) Box(.35, 3.8, .35, 0x6a4022, s * 1.9, 2.6, 0);
    Roof(3, 4.6, 1.7, 0xb03a26, 4.4, .4, true, 0, 0, 0);
    CylR(.15, .15, 3.8, 0x5a3a1a, 0, 3.4, 0, 6, 0, 0, PID / 2);
    Cyl(.5, .4, .7, 0x8a5a2a, .5, 2.4, 0, 8);
    Pop();
    SolidCircle(WELL_X, WELL_Z, 2.5);

    BuildCastle();
    BuildHomes();
    ExclAdd(50, -110, 3);                                      /* where Humpty Dumpty sits on the NE home's back fence */

    for (int s = -1; s <= 1; s += 2) {                         /* D2 hedges along the castle avenue */
        P2 h[2] = { { s * 6, -84 }, { s * 6, -46 } };
        Along(h, 2, 2.2, HedgeRow);
        Block(h, 2, .9);
    }
    /* C2 yellow cottage with its side room */
    Site(YELLOW_X, YELLOW_Z, 0);
    House(B_YELLOW, 0, 20, 14, 7.5, 0xf0d050, 0xb4472a, 5.5, true, 0x7a3b1a, true, .9, true);
    Box(10, 5.4, 10, 0xd08040, 15, 2.7, -1);
    Roof(10, 10, 3.6, 0x9a3a20, 5.4, .6, true, 15, -1, 0);
    Box(1.6, 1.5, .3, WIN, 12.6, 3, 4.1); Box(1.6, 1.5, .3, WIN, 17.4, 3, 4.1);
    Pop();
    SolidBox(YELLOW_X, YELLOW_Z, 10, 7, 0, .3);
    SolidBox(YELLOW_X + 15, YELLOW_Z - 1, 5, 5, 0, .3);

    BuildBigTree();
    BuildPumpkinHouse();
    BuildSchool();
    BuildCrookedHouse();
    BuildCross();
    BuildShoeHouse();

    /* row 4: estate gate arch, and the front houses of the SW and SE homes with doors facing the middle */
    Site(0, 76, 0);
    for (int s = -1; s <= 1; s += 2) { Box(1.9, 6.2, 1.9, STONE, s * 4.3, 3.1, 0); Cone(1.3, 1.4, STONE2, s * 4.3, 6.9, 0, 4); }
    Torus(4.3, .7, 6, 16, PID, STONE, 0, 6.2, 0, 0, 0, 0);
    Pop();
    SolidCircle(-4.6, 76, 1.2); SolidCircle(4.6, 76, 1.2);
    Site(C4_X, C4_Z, PID / 2);                                 /* teal cottage */
    House(B_TEAL, PID / 2, 20, 18, 7, 0x3c9c9c, 0xa8461e, 6, true, 0x7a3b1a, true, .9, true);
    Pop();
    SolidBox(C4_X, C4_Z, 10, 9, PID / 2, .3);
    Site(E4_X, E4_Z, -PID / 2);                                /* timbered house with a round turret */
    House(B_TIMBER, -PID / 2, 20, 18, 8, 0xeadcb4, 0xc43a22, 6, true, 0x7a3b1a, true, .9, true);
    for (int x = -9; x <= 9; x += 3) if (abs(x) > 1) Box(.4, 8, .2, 0x4a2a14, x, 4, 9.1);
    Box(20, .4, .2, 0x4a2a14, 0, 4.6, 9.12); Box(20, .4, .2, 0x4a2a14, 0, 7.8, 9.12);
    Cyl(2.2, 2.2, 13, 0xe8e8ec, 12.4, 6.5, -4, 12); Cone(2.7, 3.4, 0xc43a22, 12.4, 14.7, -4, 12);
    Pop();
    SolidBox(E4_X, E4_Z, 10, 9, -PID / 2, .3);
    SolidCircle(E4_X + 4, E4_Z + 12.4, 2.4);
    for (int s = -1; s <= 1; s += 2) FlowerRows(s * 13, 56, 4, 3, 1.5, 2, F3, 3, true);
    Round(-16, 40, .9, 0x4cb83c); Round(16, 40, .9, 0x4cb83c);

    /* grey stone wall around the estate (C1 to E4), with gates for the roads */
    {
        const Hex BR = 0xa9a9b6, CAP = 0x8a8a98;
        P2 n[4] = { { -88, -142 }, { -88, -147 }, { 88, -147 }, { 88, -142 } };
        Wall(n, 4, 3.2, BR, 1.3, CAP);
        for (int s = -1; s <= 1; s += 2) {
            P2 a[2] = { { s * 88, -134 }, { s * 88, -30 } };
            Wall(a, 2, 3.2, BR, 1.3, CAP);
            P2 b[3] = { { s * 88, -20 }, { s * 88, 76 }, { s * 4, 76 } };
            Wall(b, 3, 3.2, BR, 1.3, CAP);
        }
        static const double G[8][2] = { { -88, -142 }, { -88, -134 }, { 88, -142 }, { 88, -134 }, { -88, -30 }, { -88, -20 }, { 88, -30 }, { 88, -20 } };
        for (int i = 0; i < 8; i++) {
            Site(G[i][0], G[i][1], 0);
            Box(2.2, 4.6, 2.2, STONE2, 0, 2.3, 0); ConeR(1.7, 1.6, CAP, 0, 5.4, 0, 4, 0, PID / 4, 0);
            Pop();
            SolidCircle(G[i][0], G[i][1], 1.3);
        }
    }
    /* C5 flower rows with six little figures */
    {
        static const Hex ROW[5] = { 0xff4040, 0xfcfc54, 0xff80c0, 0xffffff, 0x8080ff };
        static const Hex FIG[6] = { 0x2860d0, 0xd02040, 0xf0c030, 0x40a040, 0xa050d0, 0xf08040 };
        for (int j = 0; j < 5; j++) {
            double z = C5_Z - 8 + j * 3.2;
            AddI(K_BOX, C5_X, H(C5_X, z) + .1, z, 22, .3, 1.6, 0, 0x6a3a1a, 0, 0);
            for (int i = 0; i < 12; i++) Flower(C5_X - 10 + i * 1.8, z, ROW[j], j == 3 ? .3 : .45);
        }
        for (int i = 0; i < 6; i++) {
            double x = C5_X - 10 + i * 4, z = C5_Z + 10;
            Site(x, z, 0);
            Cone(1, 2.6, FIG[i], 0, 1.3, 0, 10); Sph(.5, 0xf0c8a0, 0, 2.9, 0); Box(1, .4, 1, 0x6a3a14, 0, 3.3, -.1);
            Pop();
            SolidCircle(x, z, 1.0);
        }
    }
    /* D5 thatched cottage */
    Site(D5_X, D5_Z, 0);
    House(B_THATCH, 0, 11, 8, 4.4, 0xf2ecd0, 0xd8b850, 5, true, 0x2840b0, false, 1.6, false);
    Box(1.2, 2, 1.2, 0xc8c0b0, -3.4, 8.4, 0);
    Pop();
    SolidBox(D5_X, D5_Z, 5.5, 4, 0, .3);
    FlowerRows(D5_X - 2, D5_Z + 7, 7, 1, 1.2, 1, F3, 3, false);
    /* G1 cow on the moonlit hill */
    {
        const Hex wh = 0xf4f4f4, bk = 0x1a1a1a;
        Site(COW_X, COW_Z, .25);
        Box(3.4, 1.8, 1.6, wh, 0, 2.1, 0); Box(1.2, 1, 1.64, bk, -.6, 2.4, 0); Box(.8, .8, 1.64, bk, .9, 1.8, 0);
        Box(1.1, 1.1, 1, wh, 2.1, 2.7, 0); Box(.5, .6, .9, 0xf0b0b0, 2.75, 2.45, 0);
        for (int s = -1; s <= 1; s += 2) {
            Box(.15, .5, .15, 0xe8e0c0, 2.2, 3.4, s * .4);
            for (int t = -1; t <= 1; t += 2) Box(.4, 1.3, .4, wh, s * 1.2, .65, t * .55);
        }
        Pop();
        SolidCircle(COW_X, COW_Z, 2.2);
    }
    /* boulders in the night woods and at the ford, stones along the river */
    {
        P2 f = WorldCell(5, 1, 14, -6), g5 = WorldCell(6, 5, 10, -2);
        for (int i = 0; i < 7; i++) {
            double x = f.x + R(-6, 6);
            double z = f.z + R(-4, 4);
            double s = R(1.5, 4.5);
            Rock(x, z, s, 0x8c8c9a);
        }
        for (int i = 0; i < 9; i++) {
            double x = g5.x + R(-10, 12);
            double z = g5.z + R(-8, 6);
            double s = R(1.5, 5);
            Rock(x, z, s, 0x8c8c9a);
        }
        static const double BANK[2][2] = { { -260, -100 }, { 70, 260 } };
        for (int q = 0; q < 2; q++)
            for (int i = 0; i < 26; i++) {
                double x = R(BANK[q][0], BANK[q][1]);
                double side = Rnd() < .5 ? -1 : 1;
                double z = WorldRiverZ(x) + side * R(8, 12);
                double s = R(.8, 2.4);
                Rock(x, z, s, 0x9a9aa6);
            }
    }
}

/* Boulders in the rivers and at the water's edge, in clumps. They lie beyond the banks the player
   can reach, and are made last so that nothing else moves. */
static void RiverRock(double x, double z, double s) {
    double sx = s * R(.9, 1.4), sy = s * R(.6, 1), sz = s * R(.9, 1.3), ry = R(0, 3), rx = R(-.3, .3);
    Hex c = Jit(Rnd() < .5 ? 0x9a9aa6 : 0x8c8c9a, .06);
    AddI(K_ROCK, x, fmax(H(x, z) + s * .3, WATER_Y - s * .12), z, sx, sy, sz, ry, c, rx, 0);
}
static void BuildRiverRocks(void) {
    B = &SCENE.scenery;
    for (int river = 0; river < 2; river++)
        for (int i = 0; i < (river ? 44 : 72); i++) {
            double u = river ? R(-228, 128) : R(-320, 330);    /* along the river */
            double v = R(-10.5, 10.5);                         /* across it */
            int n = 1 + (int)floor(R(0, 3.99));
            for (int k = 0; k < n; k++) {
                double uu = u + R(-2.5, 2.5) * k, vv = v + R(-2, 2) * k;
                if (fabs(vv) > 10.8) continue;
                double s = fabs(vv) > 8 ? R(.5, 1.5) : R(.6, 1.9);
                if (river) RiverRock(WorldEastX(uu) + vv, uu, s);
                else RiverRock(uu, WorldRiverZ(uu) + vv, s);
            }
        }
}

/* ---- trees and ground cover ---- */

static bool Free(double x, double z, double pad) {
    for (int i = 0; i < NUM_EXCL; i++)
        if (hypot(x - EXCL[i].x, z - EXCL[i].z) < EXCL[i].r + pad) return false;
    if (WorldPathDist(x, z) < 3) return false;
    if (fabs(z - WorldRiverZ(x)) < 12) return false;
    return true;
}

/* buckets of the cleared ground, so the tens of thousands of small plants can be placed quickly */
#define EC 8.0
#define EG 256
static int *egHead, *egNext, *egItem, egCount;
static void BuildExclGrid(void) {
    int total = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {
            egHead = malloc(EG * EG * sizeof(int));
            egNext = malloc((size_t)total * sizeof(int));
            egItem = malloc((size_t)total * sizeof(int));
            for (int i = 0; i < EG * EG; i++) egHead[i] = -1;
        }
        for (int i = 0; i < NUM_EXCL; i++) {
            const Excl *e = &EXCL[i];
            for (int gx = (int)floor((e->x - e->r) / EC); gx <= (int)floor((e->x + e->r) / EC); gx++)
                for (int gz = (int)floor((e->z - e->r) / EC); gz <= (int)floor((e->z + e->r) / EC); gz++) {
                    if (gx < -EG / 2 || gx >= EG / 2 || gz < -EG / 2 || gz >= EG / 2) continue;
                    if (!pass) { total++; continue; }
                    int cell = (gz + EG / 2) * EG + gx + EG / 2;
                    egItem[egCount] = i; egNext[egCount] = egHead[cell]; egHead[cell] = egCount++;
                }
        }
    }
}
static bool FreeQ(double x, double z) {
    int gx = (int)floor(x / EC), gz = (int)floor(z / EC);
    if (gx < -EG / 2 || gx >= EG / 2 || gz < -EG / 2 || gz >= EG / 2) return true;
    for (int k = egHead[(gz + EG / 2) * EG + gx + EG / 2]; k >= 0; k = egNext[k]) {
        const Excl *e = &EXCL[egItem[k]];
        if (hypot(x - e->x, z - e->z) < e->r) return false;
    }
    return true;
}
static bool OkSpot(double x, double z, double pd) {
    return FreeQ(x, z) && WorldPathLook(x, z) > pd && WorldWater(x, z) > 11.5 && H(x, z) < 30 && !OnBank(x, z);
}

/* What lies on the paths: gravel, a few flat stones trodden into the ground, and grass creeping in
   from the edges. Made last, so that nothing else moves. */
static void BuildPathDetail(void) {
    static const Hex GRAVEL[5] = { 0xb4ac9c, 0xc8b890, 0x9c9488, 0xd8c8a0, 0xa89878 };
    static const Hex TUFT[3] = { 0x5cc43c, 0x7ad048, 0x3fae34 };
    B = &SCENE.scenery;
    for (int i = 0; i < NUM_WPATHS; i++) {
        const WPath *p = &WPATHS[i];
        for (int k = 0; k < p->n - 1; k++) {
            P2 a = p->p[k], b = p->p[k + 1];
            double dx = b.x - a.x, dz = b.z - a.z, L = hypot(dx, dz);
            if (L < 1e-6) continue;
            int n = (int)(L * p->w * 1.1);
            for (int q = 0; q < n; q++) {
                double t = R(0, 1), v = R(-1, 1), kind = Rnd();
                bool tuft = kind < .28;
                double off = tuft ? (v < 0 ? -1 : 1) * p->w * R(.72, 1.12) : v * p->w * .92;
                double x = a.x + dx * t - dz / L * off, z = a.z + dz * t + dx / L * off;
                WorldPathShift(p->w, &x, &z);
                double sx = R(.1, .3), sy = R(.05, .11), sz = R(.1, .3), ry = R(0, 3), h = R(.35, .8), lean = R(-.35, .35);
                Hex c = Jit(tuft ? TUFT[q % 3] : GRAVEL[q % 5], .06);
                if (WorldWater(x, z) < 11 || !FreeQ(x, z)) continue;
                double y = H(x, z);
                if (tuft) {
                    if (WorldPathLook(x, z) > .4) continue;    /* only where it shows against the path */
                    for (int m = 0; m < 3; m++)
                        AddI(K_BLADE, x + (m - 1) * .16 * cos(ry * 2), y + h / 2 - .05, z + (m - 1) * .16 * sin(ry * 2), .08 + sx * .2, h * (1 - .15 * m), .1, ry + m, c, lean, -lean * .6);
                } else if (kind > .93) {                       /* a flat stone, worn level with the ground */
                    AddI(K_ROCK, x, y + .02, z, sx * 2.6, .07, sz * 2.6, ry, c, 0, 0);
                } else if (WorldPathLook(x, z) < -.2) {
                    AddI(K_ROCK, x, y + .03, z, sx, sy, sz, ry, c, 0, 0);
                }
            }
        }
    }
}

static void BuildPlants(void) {
    /* how many pines and round trees each screen gets, rows 1-5 by columns A-G */
    static const int PINES[5][7] = { { 14, 10, 0, 0, 0, 22, 8 }, { 14, 6, 0, 2, 0, 6, 22 }, { 8, 8, 0, 0, 0, 12, 10 }, { 22, 6, 0, 0, 0, 14, 18 }, { 18, 4, 0, 0, 2, 10, 16 } };
    static const int ROUND[5][7] = { { 1, 3, 0, 1, 0, 0, 0 }, { 0, 1, 0, 2, 0, 1, 0 }, { 1, 2, 0, 10, 0, 2, 1 }, { 2, 3, 0, 2, 0, 6, 2 }, { 2, 6, 3, 5, 9, 4, 2 } };
    /* Every third tree of a screen is left out, to leave room to walk between them. It is still
       worked out, and holds its ground until the forest is done, so everything else keeps its place. */
    int thinAt[220], thinN = 0;
    for (int r = 0; r < 5; r++)
        for (int c = 0; c < 7; c++) {
            P2 p = WorldCell(c, r + 1, 0, 0);
            for (int kind = 0; kind < 2; kind++) {
                int n = kind ? ROUND[r][c] : PINES[r][c];
                for (int k = 0; k < n; k++)
                    for (int t = 0; t < 25; t++) {
                        double x = p.x + R(-28, 28);
                        double z = p.z + R(-28, 28);
                        if (!Free(x, z, 1.5)) continue;
                        thinned = k % 3 == 2;
                        if (thinned && thinN < 220) thinAt[thinN++] = NUM_EXCL;
                        if (kind) { double s = R(.8, 1.25); Round(x, z, s, c == 4 && r == 4 ? 0x58b838 : 0x3caa38); }
                        else { double s = R(.8, 1.5); Pine(x, z, s); }
                        ExclAdd(x, z, 1.6);
                        thinned = false;
                        break;
                    }
            }
        }
    /* the forest on the slopes around the valley */
    for (int i = 0; i < 1100; i++) {
        double x = R(-W / 2 - 300, W / 2 + 300);
        double z = R(-D / 2 - 200, D / 2 + 180);
        if (fabs(x) < W / 2 + 4 && fabs(z) < D / 2 + 4) continue;
        if (H(x, z) > 40 || !Free(x, z, 0)) continue;
        if (Rnd() < .8) { double s = R(1, 1.8); Pine(x, z, s); }
        else { double s = R(1, 1.4); Round(x, z, s, 0x4cb83c); }
    }
    for (int i = 0; i < thinN; i++) EXCL[thinAt[i]].r = 0;       /* grass may grow where a tree was left out */

    BuildExclGrid();
    /* grass tufts: three thin blades each */
    static const Hex GRN[4] = { 0x3fae34, 0x5cc43c, 0x7ad048, 0x2f9a30 };
    for (int i = 0; i < 16000; i++) {
        double x = R(-W / 2 - 60, W / 2 + 60);
        double z = R(-D / 2 - 40, D / 2 + 40);
        if (!OkSpot(x, z, .6)) continue;
        double y = H(x, z);
        for (int k = 0; k < 3; k++) {
            double h = R(.6, 1.3);
            double bx = x + R(-.35, .35);
            double bz = z + R(-.35, .35);
            double sx = R(.1, .16);
            double sz = R(.1, .16);
            double ry = R(0, 3);
            Hex c = Jit(GRN[i % 4], .06);
            double rx = R(-.3, .3);
            double rz = R(-.3, .3);
            AddI(K_BLADE, bx, y + h / 2 - .05, bz, sx, h, sz, ry, c, rx, rz);
        }
    }
    /* wild flowers in the meadow screens */
    static const int MEADOW[14][2] = { { 1, 1 }, { 1, 3 }, { 1, 4 }, { 1, 5 }, { 2, 5 }, { 3, 4 }, { 3, 5 }, { 4, 5 }, { 5, 3 }, { 5, 5 }, { 0, 5 }, { 6, 1 }, { 3, 2 }, { 3, 3 } };
    static const Hex WILD[5] = { 0xff5a7a, 0xffe050, 0xffffff, 0xb070ff, 0xff8a3a };
    for (int m = 0; m < 14; m++) {
        P2 p = WorldCell(MEADOW[m][0], MEADOW[m][1], 0, 0);
        for (int i = 0; i < 70; i++) {
            double x = p.x + R(-29, 29);
            double z = p.z + R(-29, 29);
            if (!OkSpot(x, z, 1)) continue;
            double s = R(.22, .34);
            Flower(x, z, WILD[i % 5], s);
        }
    }
    /* bushes, every third one with berries or blossom */
    for (int i = 0; i < 520; i++) {
        double x = R(-W / 2 - 20, W / 2 + 20);
        double z = R(-D / 2 - 10, D / 2 + 20);
        if (!OkSpot(x, z, 2)) continue;
        double y = H(x, z);
        double s = R(.7, 1.3);
        Hex c = Jit(0x3a9e34, .06);
        for (int k = 0; k < 3; k++) {
            double bx = x + R(-.9, .9) * s;
            double by = y + R(.6, 1) * s;
            double bz = z + R(-.9, .9) * s;
            double sx = R(.9, 1.3) * s;
            double sy = R(.75, 1) * s;
            double sz = R(.9, 1.3) * s;
            double ry = R(0, 3);
            Hex cc = Jit(c, .04);
            AddI(K_ICO, bx, by, bz, sx, sy, sz, ry, cc, 0, 0);
        }
        if (i % 3 == 0)
            for (int k = 0; k < 4; k++) {
                double bx = x + R(-1.2, 1.2) * s;
                double by = y + R(1, 1.7) * s;
                double bz = z + R(-1.2, 1.2) * s;
                AddI(K_SPH, bx, by, bz, .18, .18, .18, 0, i % 2 ? 0xff4a6a : 0xffffff, 0, 0);
            }
    }
    /* toadstools in the wooded screens */
    static const int WOODS[7][2] = { { 0, 4 }, { 5, 1 }, { 6, 2 }, { 5, 4 }, { 0, 2 }, { 6, 4 }, { 0, 1 } };
    for (int m = 0; m < 7; m++) {
        P2 p = WorldCell(WOODS[m][0], WOODS[m][1], 0, 0);
        for (int i = 0; i < 26; i++) {
            double x = p.x + R(-28, 28);
            double z = p.z + R(-28, 28);
            if (!OkSpot(x, z, 1)) continue;
            double y = H(x, z);
            double s = R(.5, 1);
            AddI(K_CYL, x, y + .35 * s, z, .16 * s, .7 * s, .16 * s, 0, 0xf4ecdc, 0, 0);
            AddI(K_SPH, x, y + .75 * s, z, .45 * s, .3 * s, .45 * s, 0, i % 4 ? 0xe03a2a : 0xd8a060, 0, 0);
        }
    }
    /* pebbles along the edges of the paths */
    for (int i = 0; i < 1600; i++) {
        const WPath *p = &WPATHS[(int)floor(R(0, NUM_WPATHS))];
        int k = (int)floor(R(0, p->n - 1));
        P2 a = p->p[k], b = p->p[k + 1];
        double t = R(0, 1);
        double dx = b.x - a.x, dz = b.z - a.z, L = hypot(dx, dz);
        if (L == 0) L = 1;
        double side = Rnd() < .5 ? -1 : 1;
        double off = p->w + R(-.2, .5);
        double x = a.x + dx * t - dz / L * off * side, z = a.z + dz * t + dx / L * off * side;
        WorldPathShift(p->w, &x, &z);
        if (WorldWater(x, z) < 11 || !FreeQ(x, z)) continue;
        double sx = R(.15, .35);
        double sy = R(.08, .16);
        double sz = R(.15, .35);
        double ry = R(0, 3);
        Hex c = Jit(0xb4ac9c, .08);
        AddI(K_ROCK, x, H(x, z) + .05, z, sx, sy, sz, ry, c, 0, 0);
    }
}

/* ---- interiors: one room per building, each in its own space, door in the south wall ---- */

static Building *RB;
static void RBox(double x, double z, double hw, double hd, double rot) {
    if (RB->nsolids < 32) RB->solids[RB->nsolids++] = (Solid){ (float)x, (float)z, (float)hw, (float)hd, (float)cos(rot), (float)sin(rot), .15f };
}
static void RCircle(double x, double z, double r) {
    if (RB->nsolids < 32) RB->solids[RB->nsolids++] = (Solid){ (float)x, (float)z, 0, 0, 1, 0, (float)r };
}
/* a wall seen from inside: one-sided, facing the middle of the room */
static void WallQuad(double x1, double z1, double x2, double z2, double h, Hex c) {
    double nx = z2 - z1, nz = -(x2 - x1);
    if (nx * (x1 + x2) + nz * (z1 + z2) > 0) { nx = -nx; nz = -nz; }
    SetCol(c);
    V(x1, 0, z1, nx, 0, nz); V(x2, 0, z2, nx, 0, nz); V(x2, h, z2, nx, 0, nz);
    V(x1, 0, z1, nx, 0, nz); V(x2, h, z2, nx, 0, nz); V(x1, h, z1, nx, 0, nz);
}
/* floor, walls, the way out, and the mat that marks the place for an object */
static void Shell(double w, double d, double h, bool round, Hex wall, Hex floor, double sx, double sz) {
    double zs = d / 2;
    RB->rw = (float)w; RB->rd = (float)d; RB->round = round; RB->spotX = (float)sx; RB->spotZ = (float)sz;
    if (round) {
        const int n = 20;
        double r = w / 2;
        zs = r * cos(PID / n);
        for (int k = 0; k < n; k++) {
            double a0 = (k - .5) * 2 * PID / n, a1 = (k + .5) * 2 * PID / n;
            WallQuad(sin(a0) * r, cos(a0) * r, sin(a1) * r, cos(a1) * r, h, k % 2 ? wall : Shade0(wall));
            SetCol(floor);
            V(0, 0, 0, 0, 1, 0); V(sin(a0) * r, 0, cos(a0) * r, 0, 1, 0); V(sin(a1) * r, 0, cos(a1) * r, 0, 1, 0);
        }
    } else {
        double x = w / 2, z = d / 2;
        SetCol(floor);
        V(-x, 0, -z, 0, 1, 0); V(x, 0, -z, 0, 1, 0); V(x, 0, z, 0, 1, 0);
        V(-x, 0, -z, 0, 1, 0); V(x, 0, z, 0, 1, 0); V(-x, 0, z, 0, 1, 0);
        WallQuad(-x, -z, x, -z, h, wall); WallQuad(x, -z, x, z, h, Shade0(wall));
        WallQuad(x, z, -x, z, h, wall); WallQuad(-x, z, -x, -z, h, Shade0(wall));
        Box(w, .5, .16, 0x5a3c22, 0, .25, -z + .08); Box(.16, .5, d, 0x5a3c22, -x + .08, .25, 0); Box(.16, .5, d, 0x5a3c22, x - .08, .25, 0);
    }
    /* the way out: a frame with daylight in it, painted on the wall so that, like the wall, it is
       only seen from inside and never stands between the camera and the player */
    static const double DOORWAY[2][3] = { { 1.7, 4.8, .02 }, { 1.35, 4.3, .04 } };
    for (int k = 0; k < 2; k++) {
        double hw = DOORWAY[k][0], top = DOORWAY[k][1], z = zs - DOORWAY[k][2];
        SetCol(k ? 0xd4ecff : 0x5a3c22);
        V(-hw, 0, z, 0, 0, -1); V(hw, 0, z, 0, 0, -1); V(hw, top, z, 0, 0, -1);
        V(-hw, 0, z, 0, 0, -1); V(hw, top, z, 0, 0, -1); V(-hw, top, z, 0, 0, -1);
    }
    Cyl(1.6, 1.6, .08, 0xe8c860, sx, .04, sz, 24);             /* the place for an object */
    Cyl(1.25, 1.25, .1, 0xf6e6a8, sx, .05, sz, 24);
}
static void Table(double x, double z, double w, double d, double ry, double rz, Hex c) {
    At(x, 0, z, 0, ry, rz);
    Box(w, .25, d, c, 0, 1.9, 0);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) Box(.25, 1.8, .25, c, sx * (w / 2 - .3), .9, sz * (d / 2 - .3));
    Pop();
    RBox(x, z, w / 2, d / 2, ry);
}
static void Chair(double x, double z, double ry, Hex c) {
    At(x, 0, z, 0, ry, 0);
    Box(1.1, .2, 1.1, c, 0, 1.1, 0); Box(1.1, 1.5, .18, c, 0, 1.95, -.46);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) Box(.16, 1, .16, c, sx * .45, .5, sz * .45);
    Pop();
    RBox(x, z, .5, .5, ry);
}
/* head towards -z; s scales it (children's beds) */
static void Bed(double x, double z, double ry, double s, Hex blanket) {
    At(x, 0, z, 0, ry, 0);
    Scale(s, s, s);
    Box(2.8, .9, 5.4, 0x7a4a26, 0, .45, 0); Box(2.6, .4, 5.2, 0xf4f0e4, 0, 1.1, 0); Box(2.64, .44, 3.4, blanket, 0, 1.12, .9);
    Box(1.8, .35, 1, 0xffffff, 0, 1.45, -1.9); Box(2.8, 2.2, .25, 0x6a3e1e, 0, 1.1, -2.7);
    Pop();
    RBox(x, z, 1.4 * s, 2.75 * s, ry);
}
static void Fireplace(double x, double z, double ry, double h) {
    At(x, 0, z, 0, ry, 0);
    Box(4.4, 4.4, 1.4, 0x9e9eb0, 0, 2.2, 0); Box(3, h - 4.4, 1.1, 0xb8b8c6, 0, 4.4 + (h - 4.4) / 2, -.1);
    Box(2.4, 2.4, .3, 0x1a1410, 0, 1.2, .6); Box(1.6, .9, .2, 0xff8a2a, 0, .5, .72); Box(.9, .6, .22, 0xffd040, 0, .4, .74);
    Box(5, .35, 1.8, 0x6a3e1e, 0, 4.55, 0);
    Pop();
    RBox(x, z, 2.3, .9, ry);
}
/* cupboard with three shelves; full puts things on them */
static void Shelf(double x, double z, double ry, double w, bool full) {
    static const Hex THING[5] = { 0xd04040, 0x3a7ad0, 0xe8c040, 0x4aa85a, 0xf4f0e4 };
    At(x, 0, z, 0, ry, 0);
    Box(w, 4.8, 1.1, 0x7a4a26, 0, 2.4, 0);
    for (int i = 0; i < 3; i++) {
        Box(w - .4, 1.1, .2, 0x3a2414, 0, 1.0 + 1.4 * i, .48);
        for (int k = 0; full && k < (int)(w - .6); k++) Box(.5, .5 + .2 * ((i + k) % 2), .3, THING[(i * 3 + k) % 5], -w / 2 + .8 + k, .75 + 1.4 * i + .1 * ((i + k) % 2), .5);
    }
    Pop();
    RBox(x, z, w / 2, .55, ry);
}
static void Barrel(double x, double z) {
    Cyl(.85, .85, 1.9, 0x8a5a2a, x, .95, z, 12); Cyl(.9, .9, .15, 0x3a3a3a, x, .5, z, 12); Cyl(.9, .9, .15, 0x3a3a3a, x, 1.45, z, 12);
    RCircle(x, z, .9);
}
static void Rug(double x, double z, double w, double d, Hex c, Hex edge) {
    Box(w, .05, d, edge, x, .025, z); Box(w - .8, .07, d - .8, c, x, .035, z);
}
static void Window(double x, double y, double z, double ry) {
    At(x, y, z, 0, ry, 0);
    Box(3.2, 2.8, .12, 0xf6f0e0, 0, 0, 0); Box(2.7, 2.3, .16, 0xbfe4ff, 0, 0, 0); Box(.14, 2.3, .2, 0xf6f0e0, 0, 0, 0); Box(2.7, .14, .2, 0xf6f0e0, 0, 0, 0);
    Pop();
}

static void BuildRooms(void) {
    const Hex wood = 0x8a5a34, dark = 0x6a3e1e;
    for (int b = 0; b < NUM_BUILDINGS; b++) {
        RB = &BUILDINGS[b];
        RB->nsolids = 0;
        B = &SCENE.room[b];
        Identity();
        switch (b) {
        case B_CASTLE:                                         /* great hall: thrones, pillars, banners, a long table */
            Shell(40, 28, 13, false, 0xb8b8c6, 0x8c8c9c, 14, 2);
            Rug(0, 1, 5, 24, 0xb02030, 0xe0b440);
            Box(16, .5, 5, 0x9e9eb0, 0, .25, -11.4);
            for (int s = -1; s <= 1; s += 2) {
                Box(2.4, 1.6, 2.2, 0xb02030, s * 3, 1.3, -11.8); Box(2.8, 5.4, .5, 0xe0b440, s * 3, 3.2, -12.9); Sph(.5, 0xe0b440, s * 3, 6.2, -12.9);
                for (int k = 0; k < 2; k++) { Cyl(1, 1.1, 13, 0x9e9eb0, s * 9, 6.5, -3 + k * 10, 16); RCircle(s * 9, -3 + k * 10, 1.1); }
                Box(2.6, 6, .12, s < 0 ? 0x783c8c : 0xcd233c, s * 13, 7.5, -13.9); Box(1, 1, .16, 0xfcfc54, s * 13, 8, -13.86);
                Window(s * 19.9, 6, 2, PID / 2);
            }
            RBox(0, -11.6, 8, 2.6, 0);
            Table(-14.5, 4, 4, 12, 0, 0, dark);
            for (int k = 0; k < 3; k++) Chair(-11.6, 0 + k * 4, -PID / 2, dark);
            /* a staircase up each side wall to a landing, where a door leads out onto the roof */
            for (int s = -1; s <= 1; s += 2) {
                const double x0 = STAIR_X, w = 20 - x0, xm = s * (x0 + w / 2), run = STAIR_FOOT_Z - STAIR_TOP_Z;
                const int steps = 22;
                for (int k = 0; k < steps; k++) {
                    double hgt = STAIR_H * (k + 1) / steps, z = STAIR_FOOT_Z - (k + .5) * run / steps;
                    Box(w, hgt, run / steps, k % 2 ? 0x9e9eb0 : 0xacacbc, xm, hgt / 2, z);
                    Box(w - .9, .06, run / steps, 0xb02030, xm, hgt + .03, z);                    /* a runner up the middle */
                    if (k % 3 == 1) { Box(.3, 1.9, .3, 0x6a3e1e, s * (x0 + .15), hgt + .95, z); Sph(.26, 0xe0b440, s * (x0 + .15), hgt + 2.0, z); }
                }
                Box(w, STAIR_H, 14 + STAIR_TOP_Z, 0x9e9eb0, xm, STAIR_H / 2, (STAIR_TOP_Z - 14) / 2);        /* the landing */
                Box(.3, 1.9, 14 + STAIR_TOP_Z, 0x6a3e1e, s * (x0 + .15), STAIR_H + .95, (STAIR_TOP_Z - 14) / 2);
                BoxR(.22, .22, hypot(run, STAIR_H), 0x6a3e1e, s * (x0 + .15), STAIR_H / 2 + 1.9, (STAIR_FOOT_Z + STAIR_TOP_Z) / 2, atan2(STAIR_H, run), 0, 0);   /* handrail */
                static const double DOOR[2][3] = { { 1.5, 4.15, .02 }, { 1.2, 3.8, .04 } };      /* frame, then daylight, painted on the north wall */
                for (int k = 0; k < 2; k++) {
                    double hw = DOOR[k][0], y0 = STAIR_H, y1 = STAIR_H + DOOR[k][1], z = -14 + DOOR[k][2];
                    SetCol(k ? 0xd4ecff : 0x5a3c22);
                    V(xm - hw, y0, z, 0, 0, 1); V(xm + hw, y0, z, 0, 0, 1); V(xm + hw, y1, z, 0, 0, 1);
                    V(xm - hw, y0, z, 0, 0, 1); V(xm + hw, y1, z, 0, 0, 1); V(xm - hw, y1, z, 0, 0, 1);
                }
            }
            break;
        case B_YELLOW:                                         /* Mother Hubbard's kitchen, cupboard bare */
            Shell(24, 16, 7, false, 0xf3e2a8, 0xb07840, 6.5, 3.5);
            Fireplace(0, -7.3, 0, 7);
            Rug(0, -1.5, 8, 5, 0xc85a4a, 0xf0e0c0);
            Table(-6.5, 1.5, 5, 3, 0, 0, wood); Chair(-6.5, -.9, 0, wood); Chair(-6.5, 3.9, PID, wood);
            Shelf(11.4, -3, -PID / 2, 5, false);
            Bed(-10.2, -4.6, 0, 1, 0x5a8ad0);
            Window(-11.95, 4, 3, PID / 2); Window(7, 4, -7.95, 0);
            break;
        case B_SHED:                                           /* workbench, barrels, crates */
            Shell(12, 10, 5.5, false, 0xc9b48a, 0x8a6a48, 2.8, 1.6);
            Table(-2.6, -4, 5.6, 1.6, 0, 0, dark);
            Box(1.6, .3, .5, 0x9a9aa6, -3.6, 2.2, -4); Box(.3, .3, 1.2, 0xd04040, -1.4, 2.2, -4);
            Barrel(4.6, -3.8); Barrel(4.7, -1.8);
            Box(1.8, 1.8, 1.8, 0xb08a54, -4.8, .9, 1.2); Box(1.4, 1.4, 1.4, 0xa07a48, -4.8, 2.5, 1.2); RBox(-4.8, 1.2, .9, .9, 0);
            Window(5.95, 3.2, 1.5, PID / 2);
            break;
        case B_PUMPKIN:                                        /* one round room inside the pumpkin */
            Shell(20, 20, 8, true, 0xf2a040, 0xd8b070, 4.8, 3.6);
            Rug(0, -1, 7, 7, 0x5aa04a, 0xf0e0a0);
            Cyl(2, 2, .25, wood, 0, 1.9, -3.6, 20); Cyl(.4, .6, 1.8, wood, 0, .9, -3.6, 12); RCircle(0, -3.6, 2);
            Chair(-2.9, -3.6, PID / 2, wood); Chair(2.9, -3.6, -PID / 2, wood);
            Sph(.7, 0xf07a22, 0, 2.5, -3.6);
            Bed(-5.6, .5, 0, 1, 0x4aa85a);
            Box(2.2, 2.4, 1.6, 0x3a3a3a, 5.6, 1.2, -3.2); Cyl(.6, .6, .7, 0x6a6a72, 5.6, 2.75, -3.2, 12); RBox(5.6, -3.2, 1.1, .8, 0);
            break;
        case B_SCHOOL:                                         /* blackboard, teacher's desk, two rows of desks */
            Shell(20, 26, 8, false, 0xf0ead8, 0xa87848, 7.4, 9.6);
            Box(9.4, 3.8, .12, 0x6a3e1e, 0, 4.4, -12.94); Box(9, 3.4, .16, 0x23402e, 0, 4.4, -12.92);
            Box(3, .1, .2, 0xf4f4f4, -1.5, 5.2, -12.82); Box(2, .1, .2, 0xf4f4f4, 1, 4.2, -12.82);
            Table(0, -9.4, 4.4, 1.8, 0, 0, dark); Sph(.6, 0x3a7ad0, 1.4, 2.7, -9.4); Box(.9, .2, .7, 0xd04040, -1.2, 2.1, -9.4);
            for (int s = -1; s <= 1; s += 2)
                for (int k = 0; k < 3; k++) {
                    Table(s * 5, -4.5 + k * 4.2, 3, 1.3, 0, 0, wood);
                    Box(2.6, .2, .7, wood, s * 5, 1.0, -3.2 + k * 4.2); Box(.2, 1, .7, wood, s * 5 - 1.1, .5, -3.2 + k * 4.2); Box(.2, 1, .7, wood, s * 5 + 1.1, .5, -3.2 + k * 4.2);
                    RBox(s * 5, -3.2 + k * 4.2, 1.3, .35, 0);
                }
            for (int k = 0; k < 2; k++) { Window(-9.95, 4.6, -5 + k * 9, PID / 2); Window(9.95, 4.6, -5 + k * 9, PID / 2); }
            break;
        case B_CROOKED:                                        /* nothing in here stands straight */
            Shell(16, 12, 7, false, 0xa87a54, 0x6e4a2c, 4.8, 2.6);
            Table(-3, -2, 4.2, 2.6, .3, .12, dark); Chair(-3.6, .6, PID + .5, dark); Chair(-.2, -2.6, -1.2, dark);
            Bed(5.6, -3, .22, .95, 0x7a5aa0);
            Shelf(-7.4, 1.5, PID / 2 + .12, 3.6, true);
            BoxR(2.2, 1.6, .12, 0xe0b440, -1, 4.6, -5.94, 0, 0, .25); BoxR(1.8, 1.2, .14, 0x4a7ab0, -1, 4.6, -5.92, 0, 0, .25);
            BoxR(1.4, 1.8, .12, 0xe0b440, 3, 4.2, -5.94, 0, 0, -.3); BoxR(1, 1.4, .14, 0xb04a4a, 3, 4.2, -5.92, 0, 0, -.3);
            At(-7.95, 4, -3, 0, PID / 2, 0); RotZ(.18); Box(3.2, 2.8, .12, 0xf6f0e0, 0, 0, 0); Box(2.7, 2.3, .16, 0xbfe4ff, 0, 0, 0); Pop();
            break;
        case B_SHOE:                                           /* a row of little beds and a big pot of soup */
            Shell(30, 12, 7, false, 0xe8c9a0, 0x9a6a3c, 9, 2.8);
            for (int k = 0; k < 6; k++) Bed(-12.6 + k * 3.4, -3.9, 0, .62, k % 2 ? 0xd05a6a : 0x5a8ad0);
            Box(2.6, 2.6, 2, 0x3a3a3a, 13.2, 1.3, -3.8); Cyl(1, .8, 1.2, 0x2a2a30, 13.2, 3.2, -3.8, 14); Cyl(.85, .85, .1, 0xe09a3c, 13.2, 3.75, -3.8, 14);
            RBox(13.2, -3.8, 1.3, 1, 0);
            Table(-8, 3, 7, 2.2, 0, 0, wood);
            for (int k = 0; k < 3; k++) Chair(-10.4 + k * 2.4, 1.2, 0, wood);
            Rug(3, 1.5, 6, 4, 0xc8884a, 0xf0e0c0);
            Window(-14.95, 4, 1, PID / 2); Window(14.95, 4, 1.5, PID / 2);
            break;
        case B_TEAL:                                           /* bed, hearth, table, a full cupboard */
            Shell(24, 18, 7, false, 0x9fd0cc, 0xb58a5a, 5.6, 4.4);
            Fireplace(-4, -8.3, 0, 7);
            Bed(9.6, -5.6, 0, 1, 0xe0b440);
            Rug(-2, 0, 9, 6, 0x3c9c9c, 0xf0e0c0);
            Table(-7.4, 3.4, 4.6, 2.8, 0, 0, wood); Chair(-7.4, 1.2, 0, wood); Chair(-7.4, 5.6, PID, wood);
            Shelf(-11.4, -3, PID / 2, 4.6, true);
            Window(11.95, 4, 3, PID / 2); Window(4, 4, -8.95, 0);
            break;
        case B_TIMBER:                                         /* an inn: counter, barrels, round tables */
            Shell(24, 18, 8, false, 0xeadcb4, 0x8a5a34, 8.4, 3.4);
            for (int k = -2; k <= 2; k++) Box(.5, 8, .14, 0x4a2a14, k * 5, 4, -8.93);
            Box(24, .5, .14, 0x4a2a14, 0, 5.2, -8.92);
            Box(13, 2.4, 1.6, dark, -3.5, 1.2, -4.6); Box(13.4, .25, 2, wood, -3.5, 2.5, -4.6); RBox(-3.5, -4.6, 6.6, .9, 0);
            Barrel(-9, -7.6); Barrel(-6.8, -7.6); Barrel(-4.6, -7.6);
            Shelf(2, -8.4, 0, 5, true);
            for (int s = 0; s < 2; s++) {
                double x = s ? 9.2 : -8.4, z = s ? -2.4 : 3.2;
                Cyl(1.6, 1.6, .22, wood, x, 1.8, z, 16); Cyl(.3, .5, 1.7, wood, x, .85, z, 10); RCircle(x, z, 1.6);
                Cyl(.5, .5, 1.1, dark, x + (s ? -2.3 : 2.3), .55, z, 10); RCircle(x + (s ? -2.3 : 2.3), z, .5);
                Cyl(.5, .5, 1.1, dark, x, .55, z + 2.3, 10); RCircle(x, z + 2.3, .5);
            }
            Window(-11.95, 4.4, 2, PID / 2); Window(11.95, 4.4, 4, PID / 2);
            break;
        case B_THATCH:                                         /* one small room: bed, table and a candle */
            Shell(15, 11, 5.5, false, 0xf2ecd0, 0xa07a4a, 3.6, 2.2);
            Bed(-5.4, -2.4, 0, .9, 0xd04040);
            Table(4.2, -3.6, 3.4, 2, 0, 0, wood);
            Cyl(.35, .45, .15, 0xe0b440, 4.2, 2.1, -3.6, 12); Cyl(.14, .14, .9, 0xf4f0e4, 4.2, 2.6, -3.6, 8); SphS(.16, 0xff9a2a, 4.2, 3.2, -3.6, 1, 1.6, 1);
            Rug(0, .5, 5, 3.4, 0x2840b0, 0xf0e0c0);
            Shelf(-.5, -4.9, 0, 3, true);
            Window(7.45, 3.2, 1, PID / 2);
            break;
        }
    }
    Identity();
    B = &SCENE.scenery;
}

/* ---- sky ---- */

static void BuildSky(void) {
    B = &SCENE.stars;
    SetCol(0xffffff);
    for (int i = 0; i < 2400; i++) {
        double th = R(0, PID * 2);
        double y = R(.04, 1);
        double r = sqrt(1 - y * y), d[3] = { cos(th) * r, y, sin(th) * r };
        double u[3] = { -sin(th), 0, cos(th) }, v[3] = { d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0] };
        static const int Q[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
        for (int k = 0; k < 6; k++)
            V(d[0] * 1800 + (u[0] * Q[k][0] + v[0] * Q[k][1]) * 2.4, d[1] * 1800 + (u[1] * Q[k][0] + v[1] * Q[k][1]) * 2.4,
              d[2] * 1800 + (u[2] * Q[k][0] + v[2] * Q[k][1]) * 2.4, 0, 1, 0);
    }
    for (int i = 0; i < NUM_CLOUDS; i++) {                     /* puffy clouds: a row of overlapping balls */
        double puff[12][6];
        int n = 6 + (int)floor(R(0, 6));
        double sc = R(10, 18);
        for (int k = 0; k < n; k++) {
            double t = (double)k / (n - 1) - .5;
            double r = sc * R(.55, 1) * (1 - fabs(t) * .7);
            puff[k][0] = t * sc * 4.2 + R(-3, 3);
            puff[k][1] = fmax(0, r * .35 + R(-2, 3));
            puff[k][2] = R(-sc * .5, sc * .5);
            puff[k][3] = r * 1.15; puff[k][4] = r * .82; puff[k][5] = r;
        }
        SCENE.cloudX[i] = (float)R(-1200, 1200);
        SCENE.cloudY[i] = (float)R(190, 320);
        SCENE.cloudZ[i] = (float)R(-1250, -480);
        SCENE.cloudV[i] = (float)R(3, 7);
        double rot = R(-.3, .3);
        B = &SCENE.cloud[i];
        Identity();
        RotY(rot);
        for (int k = 0; k < n; k++) {
            At(puff[k][0], puff[k][1], puff[k][2], 0, 0, 0); Scale(puff[k][3], puff[k][4], puff[k][5]); uSphere(8, 12, 0); Pop();
        }
    }
    Identity();
    B = &SCENE.scenery;
}

/* ---- terrain ---- */

typedef struct { float h, n[3]; unsigned char c[3]; } TV;
static double COL[10][3];
enum { C_GRASSA, C_GRASSB, C_DARK, C_WARM, C_ROCK, C_SNOW, C_SAND, C_BED, C_PATH, C_CLIFF };
static void Lerp(double *c, const double *to, double t) { for (int i = 0; i < 3; i++) c[i] += (to[i] - c[i]) * t; }

static void TerrainColor(double x, double z, double h, double hx, double hz, double c[3]) {
    double n = .5 + .5 * sin(x * .13 + cos(z * .11) * 2) * cos(z * .07 - x * .02);
    for (int i = 0; i < 3; i++) c[i] = COL[C_GRASSA][i] + (COL[C_GRASSB][i] - COL[C_GRASSA][i]) * n * .8;
    Lerp(c, COL[C_WARM], SStep(.55, 1, .5 + .5 * sin(x * .031 + 2) * sin(z * .027 - 1)) * .35);
    double slope = fmin(1, fabs(hx - h) + fabs(hz - h)) * .5;
    Lerp(c, COL[C_DARK], slope * .6);
    double out = fmax(fmax(fabs(x) - W / 2, -D / 2 - z), 0);
    Lerp(c, COL[C_ROCK], SStep(22, 40, h) * SStep(-5, 40, out));
    Lerp(c, COL[C_SNOW], SStep(54, 64, h));
    /* bare stone on the face of the bank: its foot and its lip are one grid row apart */
    Lerp(c, COL[C_CLIFF], 1 - SStep(.6, 1.4, fabs(WorldBankN(x, z) - .5)));
    double dz = WorldWater(x, z);
    Lerp(c, COL[C_SAND], SStep(12, 9, dz));
    Lerp(c, COL[C_BED], SStep(6, 4, dz));
    if (fabs(x) < W / 2 + 10 && z > -D / 2 - 10 && z < D / 2 + 20) {
        double pd = WorldPathLook(x, z);
        if (pd < 1.2) {                                        /* trodden earth at the edges, pale and worn down the middle */
            static const double EARTH[3] = { .42, .27, .12 }, PALE[3] = { .88, .74, .50 };
            double p[3] = { COL[C_PATH][0], COL[C_PATH][1], COL[C_PATH][2] };
            Lerp(p, EARTH, .55 * SStep(-1.3, -.1, pd));
            Lerp(p, PALE, .5 * SStep(-1.4, -2.6, pd));
            double mot = sin(x * 12.9898 + z * 78.233) * 43758.5453;                /* patchy, grain by grain */
            mot -= floor(mot);
            for (int i = 0; i < 3; i++) p[i] *= .9 + .2 * mot;
            Lerp(c, p, SStep(.7, -.5, pd));
        }
    }
}
static TV TerrainVertex(double x, double z) {
    double h = H(x, z), hx = H(x + 2, z), hz = H(x, z + 2), c[3];
    TerrainColor(x, z, h, hx, hz, c);
    TV v;
    double nx = -(hx - h) / 2, nz = -(hz - h) / 2, l = sqrt(nx * nx + 1 + nz * nz);
    v.h = (float)h;
    v.n[0] = (float)(nx / l); v.n[1] = (float)(1 / l); v.n[2] = (float)(nz / l);
    for (int i = 0; i < 3; i++) v.c[i] = (unsigned char)floor(Clamp01(L2S(c[i])) * 255 + .5);
    return v;
}
static TV MixTV(TV a, TV b, double t) {
    TV v;
    v.h = (float)(a.h + (b.h - a.h) * t);
    for (int i = 0; i < 3; i++) {
        v.n[i] = (float)(a.n[i] + (b.n[i] - a.n[i]) * t);
        v.c[i] = (unsigned char)(a.c[i] + (b.c[i] - a.c[i]) * t + .5);
    }
    return v;
}
static void EmitTV(double x, double z, TV v) {
    cur[0] = v.c[0]; cur[1] = v.c[1]; cur[2] = v.c[2]; cur[3] = 255;
    V(x, v.h, z, v.n[0], v.n[1], v.n[2]);
}
/* a 1-unit grid where the player walks, a 6-unit grid out to the mountains; the fine grid's rim
   follows the coarse grid's straight edges so the two meet without gaps */
#define FX0 (-216.0)
#define FX1 216.0
#define FZ0 (-156.0)
#define FZ1 168.0
#define COARSE 6.0
#define FAR_STEP 3                        /* must divide COARSE, and the fine grid into whole chunks (see RenderLoadScene) */
static void BuildGrid(double x0, double x1, double z0, double z1, double step, bool fine) {
    int nx = (int)((x1 - x0) / step + .5), nz = (int)((z1 - z0) / step + .5), w = nx + 1;
    TV *tv = malloc((size_t)w * (nz + 1) * sizeof(TV));
    for (int j = 0; j <= nz; j++)
        for (int i = 0; i <= nx; i++) {
            double x = x0 + i * step, z = z0 + j * step;
            if (!fine && x > FX0 && x < FX1 && z > FZ0 && z < FZ1) continue;        /* covered by the fine grid */
            if (fine && (i == 0 || i == nx)) {
                double zc = floor((z - z0) / COARSE) * COARSE + z0;
                tv[j * w + i] = MixTV(TerrainVertex(x, zc), TerrainVertex(x, zc + COARSE), (z - zc) / COARSE);
            } else if (fine && (j == 0 || j == nz)) {
                double xc = floor((x - x0) / COARSE) * COARSE + x0;
                tv[j * w + i] = MixTV(TerrainVertex(xc, z), TerrainVertex(xc + COARSE, z), (x - xc) / COARSE);
            } else tv[j * w + i] = TerrainVertex(x, z);
        }
    /* the fine grid twice: as it is, and for far off with every FAR_STEP-th point only (the coarse
       grid is the same in both) */
    for (int far = 0; far < (fine ? 2 : 1); far++) {
        int q = far ? FAR_STEP : 1;
        lodEmit = fine ? 1 << far : 3;
        for (int j = 0; j < nz; j += q)
            for (int i = 0; i < nx; i += q) {
                double xa = x0 + i * step, za = z0 + j * step, xb = xa + q * step, zb = za + q * step;
                if (!fine && xa > FX0 - .01 && xb < FX1 + .01 && za > FZ0 - .01 && zb < FZ1 + .01) continue;
                TV a = tv[j * w + i], b = tv[j * w + i + q], c = tv[(j + q) * w + i], d = tv[(j + q) * w + i + q];
                if ((i / q + j / q) & 1) {
                    EmitTV(xa, za, a); EmitTV(xa, zb, c); EmitTV(xb, zb, d);
                    EmitTV(xa, za, a); EmitTV(xb, zb, d); EmitTV(xb, za, b);
                } else {
                    EmitTV(xa, za, a); EmitTV(xa, zb, c); EmitTV(xb, za, b);
                    EmitTV(xb, za, b); EmitTV(xa, zb, c); EmitTV(xb, zb, d);
                }
            }
    }
    lodEmit = 3;
    free(tv);
}
static void BuildTerrain(const char *dumpDir) {
    static const Hex HEX[10] = { 0x3fa832, 0x8ed449, 0x2a7d2c, 0xb6d44a, 0x8892c8, 0xf6f8ff, 0xe2cc94, 0x3a6a96, 0xe4c88c, 0x9a8f86 };
    for (int i = 0; i < 10; i++) {
        COL[i][0] = S2L(((HEX[i] >> 16) & 255) / 255.0); COL[i][1] = S2L(((HEX[i] >> 8) & 255) / 255.0); COL[i][2] = S2L((HEX[i] & 255) / 255.0);
    }
    B = &SCENE.terrain;
    BuildGrid(FX0, FX1, FZ0, FZ1, 1.0, true);
    BuildGrid(-684, 684, -672, 492, COARSE, false);
    /* the river: a ribbon of water following the channel */
    B = &SCENE.water;
    cur[0] = 0x3f; cur[1] = 0x9c; cur[2] = 0xf0; cur[3] = 219;
    for (int i = 0; i < 240; i++) {
        double xa = -680 + 1360.0 * i / 240, xb = -680 + 1360.0 * (i + 1) / 240, za = WorldRiverZ(xa), zb = WorldRiverZ(xb);
        V(xa, WATER_Y, za - 10, 0, 1, 0); V(xa, WATER_Y, za + 10, 0, 1, 0); V(xb, WATER_Y, zb + 10, 0, 1, 0);
        V(xa, WATER_Y, za - 10, 0, 1, 0); V(xb, WATER_Y, zb + 10, 0, 1, 0); V(xb, WATER_Y, zb - 10, 0, 1, 0);
    }
    for (int i = 0; i < 100; i++) {                            /* the east river, from its gorge down to the join */
        double za = -256 + 4.0 * i, zb = za + 4, xa = WorldEastX(za), xb = WorldEastX(zb);
        double wa = fmin(10, 10 - (-230 - za) * .4), wb = fmin(10, 10 - (-230 - zb) * .4);
        if (za > WorldRiverZ(xa)) break;
        V(xa - wa, WATER_Y, za, 0, 1, 0); V(xb - wb, WATER_Y, zb, 0, 1, 0); V(xb + wb, WATER_Y, zb, 0, 1, 0);
        V(xa - wa, WATER_Y, za, 0, 1, 0); V(xb + wb, WATER_Y, zb, 0, 1, 0); V(xa + wa, WATER_Y, za, 0, 1, 0);
    }
    B = &SCENE.scenery;
    if (dumpDir) {                                             /* heights and colours at the reference page's own grid points */
        char path[512];
        snprintf(path, sizeof(path), "%s/terrain.txt", dumpDir);
        FILE *f = fopen(path, "w");
        for (int i = 0; f && i < 421 * 371; i += 37) {
            double x = -680 + 1360.0 * (i % 421) / 420, z = -670 + 1160.0 * (i / 421) / 370, h = H(x, z), c[3];
            TerrainColor(x, z, h, H(x + 2, z), H(x, z + 2), c);
            fprintf(f, "%.4f %.4f %.4f %.5f %.5f %.5f\n", x, z, h, c[0], c[1], c[2]);
        }
        if (f) fclose(f);
    }
}

void SceneGenerate(const char *dumpDir) {
    static bool done = false;
    if (done) return;
    done = true;
    WorldInit();
    if (dumpDir) {
        char path[512];
        snprintf(path, sizeof(path), "%s/instances.txt", dumpDir); dumpI = fopen(path, "w");
        snprintf(path, sizeof(path), "%s/meshes.txt", dumpDir); dumpM = fopen(path, "w");
    }
    seed = 1337;
    Identity();
    BuildIco();
    BuildSky();
    BuildTerrain(dumpDir);
    BuildLandmarks();
    BuildPlants();
    BuildRooms();
    BuildRiverRocks();
    BuildPathDetail();
    SCENE.smoke[0] = (Vector3){ (float)(YELLOW_X + 5.6), (float)(H(YELLOW_X, YELLOW_Z) + 12.6), (float)(YELLOW_Z - 2.1) };
    SCENE.smoke[1] = (Vector3){ (float)(SHOE_X + 8.8), (float)(H(SHOE_X, SHOE_Z) + 24.2), (float)(SHOE_Z - 2.2) };
    SCENE.smoke[2] = (Vector3){ (float)(D5_X - 3.4), (float)(H(D5_X, D5_Z) + 9.6), (float)D5_Z };
    if (dumpI) fclose(dumpI);
    if (dumpM) fclose(dumpM);
    dumpI = dumpM = NULL;
}
