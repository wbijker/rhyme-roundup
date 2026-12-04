#include "game.h"
#include <math.h>
#include <string.h>

Game G;
int SEAT = 0;
unsigned GAMES = 0;

const char *ITEM_NAMES[NUM_QUESTS] = {
    "bowl", "tart", "ladder", "pail", "soup pot", "pumpkin",
    "watering can", "sheep", "horn", "bone", "spoon", "pie",
    "coin", "candlestick", "fiddle", "bread", "lantern", "fishing rod"
};

#define C(r, g, b) { r, g, b, 255 }

static const Npc NPC_TABLE[NUM_QUESTS] = {
    /* name                      x        z      yOff body            accent          hat           dress  scale kind */
    { "Old King Cole",           -7.0f,  -96.0f, 0, C(120,40,140),  C(240,240,240), HAT_CROWN,    true,  1.15f, KIND_PERSON },   /* castle gate */
    { "Queen of Hearts",          7.0f,  -96.0f, 0, C(205,35,60),   C(60,30,30),    HAT_CROWN,    true,  1.10f, KIND_PERSON },
    { "Humpty Dumpty",           50.0f, -110.0f, 2, C(245,236,215), C(200,40,40),   HAT_NONE,     false, 1.10f, KIND_EGG },      /* on the back fence */
    { "Jack and Jill",         -179.0f, -121.0f, 0, C(60,110,200),  C(235,120,160), HAT_NONE,     false, 0.85f, KIND_PAIR },     /* hilltop well */
    { "Old Woman of the Shoe",  181.0f,   11.0f, 0, C(130,110,150), C(245,245,245), HAT_BONNET,   true,  1.00f, KIND_PERSON },   /* shoe yard */
    { "Peter",                   64.0f,  -50.0f, 0, C(70,140,70),   C(90,60,40),    HAT_STRAW,    false, 1.05f, KIND_PERSON },   /* pumpkin house */
    { "Mary",                   -45.0f,  110.0f, 0, C(240,140,170), C(250,240,200), HAT_BONNET,   true,  0.95f, KIND_PERSON },   /* flower rows */
    { "Bo Peep",               -122.0f,   60.0f, 0, C(120,180,235), C(255,255,255), HAT_BONNET,   true,  0.95f, KIND_PERSON },   /* open meadow */
    { "Little Boy Blue",       -122.0f, -116.0f, 0, C(40,80,200),   C(30,50,140),   HAT_CAP,      false, 0.85f, KIND_PERSON },   /* rolling meadow */
    { "Mother Hubbard",         -50.0f,  -56.0f, 0, C(140,90,60),   C(240,235,220), HAT_BONNET,   true,  1.00f, KIND_PERSON },   /* yellow cottage */
    { "Miss Muffet",           -119.0f,  -57.0f, 0, C(245,210,80),  C(110,70,40),   HAT_NONE,     true,  0.85f, KIND_PERSON },   /* big tree */
    { "Jack Horner",            -43.0f,   24.0f, 0, C(235,130,50),  C(70,45,30),    HAT_NONE,     false, 0.80f, KIND_PERSON },   /* teal cottage */
    { "The Crooked Man",       -156.0f,   -5.0f, 0, C(40,90,70),    C(35,35,40),    HAT_TOP,      false, 1.10f, KIND_PERSON },   /* crooked house gate */
    { "Jack Be Nimble",           7.0f,  127.0f, 0, C(200,50,50),   C(220,180,90),  HAT_NONE,     false, 0.90f, KIND_PERSON },   /* thatched cottage */
    { "The Fiddling Cat",       175.0f, -119.0f, 0, C(235,150,60),  C(250,240,225), HAT_NONE,     false, 1.00f, KIND_CAT },      /* by the cow on moon hill */
    { "Tommy Tucker",            43.0f,   36.0f, 0, C(40,150,150),  C(120,70,40),   HAT_CAP,      false, 0.85f, KIND_PERSON },   /* timbered house */
    { "Wee Willie Winkie",        5.0f,   -2.0f, 0, C(240,240,250), C(90,120,220),  HAT_NIGHTCAP, true,  0.90f, KIND_PERSON },   /* Banbury Cross */
    { "Simple Simon",           100.0f,  130.0f, 0, C(200,170,110), C(110,80,50),   HAT_STRAW,    false, 1.00f, KIND_PERSON },   /* river bank */
};

/* hiding places for lost items, spread over the screens */
const float SPOTS[NUM_OUT_SPOTS][2] = {
    {-150,-130}, {-140, -96}, {-110, -40}, {-196,  36}, {-150,  30}, {-190, 100}, {-130, 110},
    {-100,  84}, { -24, 100}, {  30, 112}, {  70, 104}, { 150, 112}, { 196,  92}, { 150,  60},
    { 196,  50}, { 140,  14}, { 109,  -8}, { 150, -40}, { 150,-100}, { 104,-124}, { 200, -96},
    { -20, -60}, {  26,   6}, { -70,-128}, { -29,  66}, {  76, -46}, {-196, -90},
};

#define START_X 0.0f
#define START_Z ((float)WorldRiverZ(0) - 13)

/* ---- small deterministic RNG ---- */
static unsigned rngState = 1;
static unsigned Rnd(void) {
    rngState = rngState * 1664525u + 1013904223u;
    return rngState >> 8;
}
static float RndF(float lo, float hi) { return lo + (hi - lo) * (float)(Rnd() % 100000) / 100000.0f; }

/* signed distance from a point to a solid, and the direction straight out of it */
static float SolidDist(const Solid *o, float x, float z, float *nx, float *nz) {
    float dx = x - o->x, dz = z - o->z;
    float lx = dx * o->c - dz * o->s, lz = dx * o->s + dz * o->c;      /* into the box's own axes */
    float qx = fabsf(lx) - o->hw, qz = fabsf(lz) - o->hd, ox, oz, d;
    if (qx > 0 || qz > 0) {                                            /* outside the core rectangle */
        ox = qx > 0 ? (lx < 0 ? -qx : qx) : 0;
        oz = qz > 0 ? (lz < 0 ? -qz : qz) : 0;
        d = sqrtf(ox * ox + oz * oz);
        ox /= d; oz /= d;
    } else if (qx > qz) { ox = lx < 0 ? -1 : 1; oz = 0; d = qx; }
    else { ox = 0; oz = lz < 0 ? -1 : 1; d = qz; }
    if (o->hw == 0 && o->hd == 0 && d < 1e-5f) { ox = 1; oz = 0; }
    *nx = ox * o->c + oz * o->s;
    *nz = -ox * o->s + oz * o->c;
    return d - o->r;
}

int GamePlace(void) { return G.inside >= 0 ? G.inside : G.roof ? WHERE_ROOF : -1; }
float GameStartX(void) { return START_X + SEAT * 3.0f; }
float GameOtherY(void) {
    const Other *o = &G.other;
    if (o->place == WHERE_ROOF) return WorldRoofY();
    return o->place >= 0 ? WorldRoomFloor(o->place, o->x, o->z) : (float)WorldH(o->x, o->z);
}
/* indoors only whoever shares the room is seen; from outdoors, someone up on the castle roof is part of the view */
bool GameSeesOther(void) {
    if (!G.other.here) return false;
    return G.inside >= 0 ? G.other.place == G.inside : G.other.place < 0 || G.other.place == WHERE_ROOF;
}

/* on the castle roof: the three towers that stand on it, and the parapet around it */
static const Solid ROOF_SOLIDS[3] = {
    { (float)CASTLE_X, (float)CASTLE_Z - 8, 0, 0, 1, 0, 4.25f },
    { (float)CASTLE_X - 12, (float)CASTLE_Z - 12, 0, 0, 1, 0, 3.0f },
    { (float)CASTLE_X + 12, (float)CASTLE_Z - 12, 0, 0, 1, 0, 3.0f },
};
static bool RoofHolds(float x, float z, float pad) {
    float in = ROOF_WALL + pad;
    return fabsf(x - (float)CASTLE_X) <= ROOF_HW - in && z - (float)CASTLE_Z >= ROOF_Z0 + in && z - (float)CASTLE_Z <= ROOF_Z1 - in;
}

/* indoors the room's furniture is in the way; outdoors, the valley's scenery */
static const Solid *Solids(int *n) {
    if (G.inside >= 0) { *n = BUILDINGS[G.inside].nsolids; return BUILDINGS[G.inside].solids; }
    if (G.roof) { *n = 3; return ROOF_SOLIDS; }
    *n = NUM_SOLIDS;
    return SOLIDS;
}
float GameRoomSouth(const Building *b) { return b->round ? b->rw / 2 * 0.9877f : b->rd / 2; }
static bool RoomHolds(const Building *b, float x, float z, float pad) {
    if (b->round) return hypotf(x, z) <= GameRoomSouth(b) - pad;
    return fabsf(x) <= b->rw / 2 - pad && fabsf(z) <= b->rd / 2 - pad;
}

bool GameBlocked(float x, float z, float radius) {
    if (G.inside >= 0 ? !RoomHolds(&BUILDINGS[G.inside], x, z, radius) : G.roof ? !RoofHolds(x, z, radius) : !WorldInside(x, z)) return true;
    int n;
    const Solid *sol = Solids(&n);
    float nx, nz;
    for (int i = 0; i < n; i++)
        if (SolidDist(&sol[i], x, z, &nx, &nz) < radius) return true;
    return false;
}

/* hiding spot s: where it is, which building it is in (-1 outdoors), and where that is on the map */
static void Spot(int s, float *x, float *z, int *where, float *mx, float *mz) {
    if (s < NUM_OUT_SPOTS) { *x = *mx = SPOTS[s][0]; *z = *mz = SPOTS[s][1]; *where = -1; return; }
    if (s == NUM_OUT_SPOTS + NUM_BUILDINGS) {              /* the castle roof */
        *x = *mx = (float)CASTLE_X + ROOF_SPOT_X; *z = *mz = (float)CASTLE_Z + ROOF_SPOT_Z; *where = WHERE_ROOF;
        return;
    }
    const Building *b = &BUILDINGS[s - NUM_OUT_SPOTS];
    *x = b->spotX; *z = b->spotZ; *where = s - NUM_OUT_SPOTS;
    *mx = b->doorX; *mz = b->doorZ;
}
void GameItemPlace(int i, float *x, float *z) {
    if (G.items[i].where < 0 || G.items[i].where == WHERE_ROOF) { *x = G.items[i].x; *z = G.items[i].z; }
    else { *x = BUILDINGS[G.items[i].where].doorX; *z = BUILDINGS[G.items[i].where].doorZ; }
}

float GameItemY(int i) {
    const Item *it = &G.items[i];
    if (it->where == WHERE_ROOF) return WorldRoofY();
    return it->where >= 0 ? WorldRoomFloor(it->where, it->x, it->z) : (float)WorldH(it->x, it->z);
}

static void GooseTarget(void) {
    for (int tries = 0; tries < 30; tries++) {             /* somewhere free in the southern middle screen */
        float x = RndF(-27, 27), z = RndF(93, 146);
        if (GameBlocked(x, z, GOOSE_SIZE)) continue;
        G.goose.tx = x; G.goose.tz = z;
        return;
    }
}

void GameInit(unsigned seed) {
    static bool worldBuilt = false;
    if (!worldBuilt) {                    /* the valley and what blocks the way are the same every game */
        worldBuilt = true;
        SceneGenerate(NULL);
        for (int i = 0; i < NUM_QUESTS; i++)
            if (NPC_TABLE[i].yOff == 0) SolidCircle(NPC_TABLE[i].x, NPC_TABLE[i].z, 1.6);
    }
    memset(&G, 0, sizeof(G));
    memcpy(G.npcs, NPC_TABLE, sizeof(NPC_TABLE));
    G.inside = -1;
    G.rhyme = G.heard = -1;
    G.other.held = -1;
    G.other.place = -1;
    GAMES++;

    /* shuffle items over the hiding spots (outdoors, one in every building, one on the castle roof), each away from its owner */
    rngState = seed ? seed : 1;
    int order[NUM_SPOTS], where;
    float x, z, mx, mz;
    for (int tries = 0; tries < 500; tries++) {
        for (int i = 0; i < NUM_SPOTS; i++) order[i] = i;
        for (int i = NUM_SPOTS - 1; i > 0; i--) {
            int j = (int)(Rnd() % (unsigned)(i + 1));
            int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
        }
        bool ok = true;
        for (int i = 0; i < NUM_QUESTS && ok; i++) {
            Spot(order[i], &x, &z, &where, &mx, &mz);
            ok = hypotf(mx - G.npcs[i].x, mz - G.npcs[i].z) >= ITEM_MIN_DIST;
        }
        if (ok) break;
    }
    for (int i = 0; i < NUM_QUESTS; i++) {
        Spot(order[i], &x, &z, &where, &mx, &mz);
        G.items[i] = (Item){ x, z, ITEM_GROUND, where };
    }

    /* start in the middle of the southern edge, by the river, looking north up the valley */
    G.player = (Player){ .x = GameStartX(), .z = START_Z, .facing = PI, .held = -1 };
    G.goose = (Goose){ .x = 14, .z = 128, .tx = 14, .tz = 128, .wait = 1 };
    G.intro = 1;                          /* no opening flight unless whoever runs the game asks for one */
}

/* The opening flight: on the goose's back from beyond the western edge, east across the valley,
   curving south and gliding down to land beside the starting place. */
void GameIntroPose(float u, Vector3 *pos, float *heading) {
    float x[2], z[2], y = 0;
    for (int k = 0; k < 2; k++) {
        float v = fminf(1.0f, fmaxf(0.0f, u + k * 0.004f)), p = 1 - (1 - v) * (1 - v), s = v < 0.2f ? 0 : (v - 0.2f) / 0.8f;
        s = s * s * (3 - 2 * s);
        x[k] = -250 + (START_X + 5 + 250) * p;
        z[k] = -34 + (START_Z - 2 + 34) * s;
        if (k == 0) {
            float d = v < 0.5f ? 0 : fminf(1.0f, (v - 0.5f) / 0.45f);
            d = d * d * (3 - 2 * d);
            y = (float)WorldH(x[0], z[0]) + 46 * (1 - d) + (1 - d) * 1.5f * sinf(v * 40);
        }
    }
    *pos = (Vector3){ x[0], y, z[0] };
    *heading = atan2f(x[1] - x[0], z[1] - z[0]);
    if (u >= 0.996f) *heading = PI / 2;
}
void GameEndIntro(void) {
    Vector3 p;
    float h;
    GameIntroPose(1, &p, &h);
    G.intro = 1;
    G.player.x = GameStartX(); G.player.z = START_Z; G.player.facing = PI;
    G.goose = (Goose){ .x = p.x, .z = p.z, .tx = p.x, .tz = p.z, .facing = h, .wait = 2.5f };
}

void GameMovePlayer(float dx, float dz) {
    float x = G.player.x + dx, z = G.player.z + dz, nx, nz;
    int n;
    const Solid *sol = Solids(&n);
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < n; i++) {
            float d = SolidDist(&sol[i], x, z, &nx, &nz);
            if (d < PLAYER_R) { x += nx * (PLAYER_R - d); z += nz * (PLAYER_R - d); }
        }
    if (G.inside >= 0) {                                   /* the room's walls */
        const Building *b = &BUILDINGS[G.inside];
        if (b->round) {
            float r = hypotf(x, z), lim = GameRoomSouth(b) - PLAYER_R;
            if (r > lim) { x *= lim / r; z *= lim / r; }
        } else {
            float lx = b->rw / 2 - PLAYER_R, lz = b->rd / 2 - PLAYER_R;
            x = x < -lx ? -lx : x > lx ? lx : x;
            z = z < -lz ? -lz : z > lz ? lz : z;
        }
        /* a floor that jumps is a wall: stairs are climbed from their foot, not stepped onto or off sideways */
        float h = WorldRoomFloor(G.inside, G.player.x, G.player.z);
        #define STEP_OK(X, Z) (fabsf(WorldRoomFloor(G.inside, X, Z) - h) <= 0.7f)
        if (!STEP_OK(x, z)) {
            if (STEP_OK(G.player.x, z)) x = G.player.x;
            else if (STEP_OK(x, G.player.z)) z = G.player.z;
            else { x = G.player.x; z = G.player.z; }
        }
        #undef STEP_OK
    } else if (G.roof) {                                   /* the parapet */
        float in = ROOF_WALL + PLAYER_R, lx = ROOF_HW - in;
        x -= (float)CASTLE_X; z -= (float)CASTLE_Z;
        x = x < -lx ? -lx : x > lx ? lx : x;
        z = z < ROOF_Z0 + in ? ROOF_Z0 + in : z > ROOF_Z1 - in ? ROOF_Z1 - in : z;
        x += (float)CASTLE_X; z += (float)CASTLE_Z;
    } else {                                               /* the edges of the valley */
        float west = (float)WorldWestX(z) + 1;             /* a bank west and north, rivers east and south */
        if (x < west) x = west;
        if (z < -WORLD_D / 2 + 3) z = -WORLD_D / 2 + 3;
        float east = (float)WorldEastX(z) - 11;
        if (x > east) x = east;
        float south = (float)WorldRiverZ(x) - 11;
        if (z > south) z = south;
    }
    G.player.x = x;
    G.player.z = z;
}

Target GameFindTarget(void) {
    Target best = { TARGET_NONE, -1 };
    float bestScore = 1.0f;       /* distance as a fraction of reach; must be < 1 */
    bool out = GamePlace() < 0;   /* every character lives outdoors, on the ground */
    /* carrying exactly what a character in reach wants always beats nearby clutter */
    int h = G.player.held;
    if (out && h >= 0 && !G.npcs[h].done &&
        hypotf(G.npcs[h].x - G.player.x, G.npcs[h].z - G.player.z) < NPC_REACH)
        return (Target){ TARGET_NPC, h };
    for (int i = 0; i < NUM_QUESTS; i++) {
        if (G.items[i].state == ITEM_GROUND && G.items[i].where == GamePlace()) {
            float s = hypotf(G.items[i].x - G.player.x, G.items[i].z - G.player.z) / ITEM_REACH;
            if (s < bestScore) { bestScore = s; best = (Target){ TARGET_ITEM, i }; }
        }
        if (!out) continue;
        float s = hypotf(G.npcs[i].x - G.player.x, G.npcs[i].z - G.player.z) / NPC_REACH;
        if (s < bestScore) { bestScore = s; best = (Target){ TARGET_NPC, i }; }
    }
    return best;
}

/* What a player does on reaching a target. The player at this machine, or (other) the one playing
   along from another machine, whose target that machine worked out. */
void GameActAs(bool other, Target t) {
    if (G.won || t.index < 0 || t.index >= NUM_QUESTS) return;
    int *held = other ? &G.other.held : &G.player.held;
    if (t.type == TARGET_ITEM) {
        Item *it = &G.items[t.index];
        if (it->state != ITEM_GROUND) return;              /* the other player got to it first */
        if (other && it->where != G.other.place) return;
        if (*held >= 0) G.items[*held] = (Item){ it->x, it->z, ITEM_GROUND, it->where };   /* one thing at a time: swap */
        it->state = ITEM_HELD;
        *held = t.index;
    } else if (t.type == TARGET_NPC) {
        Npc *n = &G.npcs[t.index];
        n->bubbleTimer = 4.0f;
        if (n->done) {
            n->bubble = BUBBLE_THANKS;
        } else if (*held == t.index) {
            G.items[*held].state = ITEM_DELIVERED;
            *held = -1;
            n->done = true;
            n->by = (other ? 1 - SEAT : SEAT) + 1;
            n->bubble = BUBBLE_THANKS;
            if (other) G.heard = t.index;
            else G.rhyme = t.index;                    /* and their rhyme is told */
            G.score++;
            G.scores[n->by - 1]++;
            if (G.score == NUM_QUESTS) G.won = true;
        } else {
            n->bubble = (*held >= 0) ? BUBBLE_NO : BUBBLE_WANT;
        }
    }
}
void GameAction(void) { GameActAs(false, GameFindTarget()); }

void GameDropAs(bool other) {
    int *held = other ? &G.other.held : &G.player.held;
    if (*held < 0 || G.won) return;
    if (other) G.items[*held] = (Item){ G.other.nx, G.other.nz, ITEM_GROUND, G.other.place };
    else G.items[*held] = (Item){ G.player.x, G.player.z, ITEM_GROUND, GamePlace() };
    *held = -1;
}
void GameDrop(void) { GameDropAs(false); }

void GameOtherGone(void) {
    Other *o = &G.other;
    if (o->held >= 0 && G.items[o->held].state == ITEM_HELD) G.items[o->held] = (Item){ o->nx, o->nz, ITEM_GROUND, o->place };
    o->held = -1;
    o->here = false;
}

/* Doors swing open as the player comes up to them; walking into an open doorway leads inside, and
   walking back to the room's door leads out again. */
static void UpdateDoors(float dt) {
    Player *p = &G.player;
    if (G.roof) {                                          /* down a hatch: back to the top of that side's stairs */
        for (int s = -1; s <= 1; s += 2) {
            if (hypotf(p->x - ((float)CASTLE_X + s * HATCH_X), p->z - ((float)CASTLE_Z + HATCH_Z)) > 1.1f) continue;
            G.roof = false;
            G.inside = B_CASTLE;
            p->x = s * (STAIR_X + 20) / 2;
            p->z = STAIR_TOP_Z - 0.4f;                     /* on the landing, clear of its door */
            p->facing = 0;                                 /* looking down the stairs */
            return;
        }
        return;
    }
    if (G.inside == B_CASTLE && fabsf(p->x) > STAIR_X && p->z < -12.4f) {     /* the door on a landing: out onto the roof */
        float s = p->x < 0 ? -1 : 1;
        G.inside = -1;
        G.roof = true;
        p->x = (float)CASTLE_X + s * HATCH_X;
        p->z = (float)CASTLE_Z + HATCH_Z + 2.8f;
        p->facing = 0;                                     /* looking out over the gate */
        return;
    }
    if (G.inside >= 0) {
        const Building *b = &BUILDINGS[G.inside];
        if (p->z > GameRoomSouth(b) - PLAYER_R - 0.45f && fabsf(p->x) < 1.5f) {
            p->x = b->doorX + sinf(b->face) * 3.8f;
            p->z = b->doorZ + cosf(b->face) * 3.8f;
            p->facing += b->face;                      /* keep walking the same way: the room's south is the way its door looks out */
            G.doorOpen[G.inside] = 1;
            G.inside = -1;
        }
        return;
    }
    for (int i = 0; i < NUM_BUILDINGS; i++) {
        const Building *b = &BUILDINGS[i];
        float dx = p->x - b->doorX, dz = p->z - b->doorZ;
        float out = dx * sinf(b->face) + dz * cosf(b->face), side = dx * cosf(b->face) - dz * sinf(b->face);
        bool near = out > -1 && out < 9 && fabsf(side) < 6, open = near;
        if (G.other.here && G.other.place < 0) {           /* the other player opens doors too */
            float ox = G.other.x - b->doorX, oz = G.other.z - b->doorZ;
            float oout = ox * sinf(b->face) + oz * cosf(b->face), oside = ox * cosf(b->face) - oz * sinf(b->face);
            open = open || (oout > -1 && oout < 9 && fabsf(oside) < 6);
        }
        G.doorOpen[i] += ((open ? 1.0f : 0.0f) - G.doorOpen[i]) * fminf(1.0f, dt * 5.0f);
        if (near && out < 2.3f && fabsf(side) < fmaxf(b->doorW / 2, 1.3f) && G.doorOpen[i] > 0.55f) {
            G.inside = i;
            p->x = 0;
            p->z = GameRoomSouth(b) - 3.8f;
            p->facing -= b->face;
            return;
        }
    }
}

/* the goose waddles from place to place in its meadow, and honks when the player bumps into it */
static void GooseOutdoors(float dt, bool playerOut) {
    Goose *g = &G.goose;
    if (g->cool > 0) g->cool -= dt;
    for (int who = 0; who < 2; who++) {
        if (who == 0 ? !playerOut : !G.other.here || G.other.place >= 0) continue;           /* indoors or up on the roof */
        float px = (who == 0 ? G.player.x : G.other.nx) - g->x, pz = (who == 0 ? G.player.z : G.other.nz) - g->z;
        if (hypotf(px, pz) >= PLAYER_R + 0.9f * GOOSE_SIZE || g->cool > 0) continue;
        G.honk = true;
        G.honks++;
        g->cool = 1.3f;
        g->wait = 0;
        GooseTarget();
        if ((g->tx - g->x) * px + (g->tz - g->z) * pz > 0) GooseTarget();     /* try once more for a way that leads away */
    }
    if (g->wait > 0) { g->wait -= dt; return; }
    float dx = g->tx - g->x, dz = g->tz - g->z, d = hypotf(dx, dz);
    if (d < 0.6f) { g->wait = RndF(0.4f, 2.6f); GooseTarget(); return; }
    float speed = g->cool > 0 ? 11.0f : 5.5f;                                  /* it scurries off after a bump */
    float nx = g->x + dx / d * speed * dt, nz = g->z + dz / d * speed * dt;
    if (GameBlocked(nx, nz, 0.8f * GOOSE_SIZE)) { GooseTarget(); return; }
    g->x = nx; g->z = nz;
    float diff = atan2f(dx, dz) - g->facing;
    while (diff > PI) diff -= 2 * PI;
    while (diff < -PI) diff += 2 * PI;
    g->facing += diff * fminf(1.0f, dt * 8.0f);
    g->phase += dt * speed * 0.9f;
}

static void UpdateGoose(float dt) {
    int inside = G.inside;
    bool roof = G.roof;
    if (inside >= 0 && !G.other.here) { if (G.goose.cool > 0) G.goose.cool -= dt; return; }     /* nobody is out there to see it */
    G.inside = -1; G.roof = false;                         /* what blocks the goose's way is the valley, wherever the player is */
    GooseOutdoors(dt, inside < 0 && !roof);
    G.inside = inside; G.roof = roof;
}

void GameUpdate(float dt) {
    if (G.intro < 1) {                    /* nothing else happens until the goose has landed */
        Vector3 p;
        float h;
        G.intro += dt / INTRO_SECONDS;
        GameIntroPose(G.intro, &p, &h);
        G.player.x = p.x; G.player.z = p.z;
        if (G.intro >= 1) { GameEndIntro(); G.honk = true; }
        return;
    }
    if (SEAT == 1) { UpdateDoors(dt); return; }            /* joined: the clock, the bubbles and the goose are the host's */
    if (!G.won) G.time += dt;
    for (int i = 0; i < NUM_QUESTS; i++) {
        if (G.npcs[i].bubbleTimer > 0) {
            G.npcs[i].bubbleTimer -= dt;
            if (G.npcs[i].bubbleTimer <= 0) G.npcs[i].bubble = BUBBLE_NONE;
        }
    }
    UpdateDoors(dt);
    UpdateGoose(dt);
}
