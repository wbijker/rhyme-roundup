#include "game.h"
#include "rlgl.h"
#include <math.h>

#define RGB(r, g, b) ((Color){ r, g, b, 255 })

static const Color SKIN   = { 250, 205, 170, 255 };
static const Color WOOD   = { 130, 90, 55, 255 };
static const Color WOOD2  = { 95, 65, 40, 255 };
static const Color METAL  = { 190, 195, 205, 255 };
static const Color GOLDC  = { 240, 195, 60, 255 };
static const Color CRUST  = { 215, 165, 95, 255 };
static const Color DARKC  = { 45, 42, 48, 255 };
static const Color LEAF2  = { 45, 110, 60, 255 };

/* ---------- primitive helpers ---------- */

static void Box(float x, float y, float z, float w, float h, float d, Color c) {
    DrawCube((Vector3){ x, y, z }, w, h, d, c);
}
static void Cyl(float x, float y, float z, float rTop, float rBot, float h, Color c) {
    DrawCylinder((Vector3){ x, y, z }, rTop, rBot, h, 14, c);
}
static void Ball(float x, float y, float z, float r, Color c) {
    DrawSphereEx((Vector3){ x, y, z }, r, 8, 12, c);
}
static void Ell(float x, float y, float z, float rx, float ry, float rz, Color c) {
    rlPushMatrix();
    rlTranslatef(x, y, z);
    rlScalef(rx, ry, rz);
    DrawSphereEx((Vector3){ 0, 0, 0 }, 1.0f, 8, 14, c);
    rlPopMatrix();
}
static void Rod(float x1, float y1, float z1, float x2, float y2, float z2, float r1, float r2, Color c) {
    DrawCylinderEx((Vector3){ x1, y1, z1 }, (Vector3){ x2, y2, z2 }, r1, r2, 10, c);
}

/* ---------- lost items: about one unit big, standing on the origin ---------- */

void DrawItemModel(int id) {
    switch (id) {
    case ITEM_BOWL:
        Cyl(0, 0, 0, 0.18f, 0.24f, 0.08f, GOLDC);
        Cyl(0, 0.08f, 0, 0.5f, 0.2f, 0.34f, GOLDC);
        Cyl(0, 0.40f, 0, 0.44f, 0.44f, 0.03f, RGB(150, 70, 40));
        Cyl(0, 0.28f, 0, 0.47f, 0.42f, 0.05f, RGB(200, 50, 60));
        break;
    case ITEM_TART:
        Cyl(0, 0, 0, 0.46f, 0.34f, 0.2f, CRUST);
        Cyl(0, 0.2f, 0, 0.38f, 0.38f, 0.04f, RGB(210, 30, 50));
        Ball(-0.1f, 0.25f, 0.02f, 0.12f, RGB(235, 60, 80));
        Ball(0.1f, 0.25f, 0.02f, 0.12f, RGB(235, 60, 80));
        Cyl(0, 0.08f, -0.02f, 0.2f, 0.0f, 0.18f, RGB(235, 60, 80));
        break;
    case ITEM_LADDER:
        Box(-0.24f, 0.55f, 0, 0.08f, 1.1f, 0.08f, WOOD);
        Box(0.24f, 0.55f, 0, 0.08f, 1.1f, 0.08f, WOOD);
        for (int i = 0; i < 4; i++) Box(0, 0.18f + 0.25f * i, 0, 0.5f, 0.06f, 0.06f, RGB(170, 125, 80));
        break;
    case ITEM_PAIL:
        Cyl(0, 0, 0, 0.38f, 0.27f, 0.55f, METAL);
        Cyl(0, 0.5f, 0, 0.34f, 0.34f, 0.06f, RGB(90, 150, 220));
        Box(-0.38f, 0.7f, 0, 0.04f, 0.35f, 0.04f, DARKC);
        Box(0.38f, 0.7f, 0, 0.04f, 0.35f, 0.04f, DARKC);
        Box(0, 0.88f, 0, 0.8f, 0.04f, 0.04f, DARKC);
        break;
    case ITEM_POT:
        Ell(0, 0.36f, 0, 0.46f, 0.36f, 0.46f, DARKC);
        Cyl(0, 0.6f, 0, 0.42f, 0.42f, 0.08f, RGB(70, 66, 74));
        Cyl(0, 0.66f, 0, 0.36f, 0.36f, 0.04f, RGB(225, 150, 60));
        Box(-0.52f, 0.55f, 0, 0.16f, 0.06f, 0.2f, RGB(70, 66, 74));
        Box(0.52f, 0.55f, 0, 0.16f, 0.06f, 0.2f, RGB(70, 66, 74));
        break;
    case ITEM_PUMPKIN:
        Ell(-0.14f, 0.36f, 0, 0.36f, 0.36f, 0.42f, RGB(240, 130, 30));
        Ell(0.14f, 0.36f, 0, 0.36f, 0.36f, 0.42f, RGB(240, 130, 30));
        Ell(0, 0.36f, 0, 0.3f, 0.38f, 0.46f, RGB(225, 115, 25));
        Rod(0, 0.68f, 0, 0.06f, 0.9f, 0, 0.06f, 0.04f, LEAF2);
        break;
    case ITEM_WATERCAN:
        Cyl(0, 0, 0, 0.3f, 0.3f, 0.55f, RGB(70, 170, 150));
        Rod(0.25f, 0.2f, 0, 0.7f, 0.65f, 0, 0.07f, 0.05f, RGB(70, 170, 150));
        Rod(0.68f, 0.63f, 0, 0.78f, 0.73f, 0, 0.06f, 0.14f, RGB(60, 140, 125));
        Box(-0.42f, 0.5f, 0, 0.28f, 0.05f, 0.08f, RGB(60, 140, 125));
        Box(-0.54f, 0.32f, 0, 0.05f, 0.4f, 0.08f, RGB(60, 140, 125));
        Box(-0.42f, 0.14f, 0, 0.28f, 0.05f, 0.08f, RGB(60, 140, 125));
        break;
    case ITEM_SHEEP:
        Ell(0, 0.5f, 0, 0.36f, 0.32f, 0.5f, RAYWHITE);
        Ball(0, 0.62f, -0.4f, 0.14f, RAYWHITE);
        Ell(0, 0.62f, 0.52f, 0.17f, 0.19f, 0.2f, DARKC);
        Ball(0, 0.78f, 0.4f, 0.17f, RAYWHITE);
        Box(-0.2f, 0.6f, 0.52f, 0.14f, 0.05f, 0.06f, DARKC);
        Box(0.2f, 0.6f, 0.52f, 0.14f, 0.05f, 0.06f, DARKC);
        for (int i = 0; i < 4; i++)
            Box((i & 1) ? 0.18f : -0.18f, 0.13f, (i & 2) ? 0.28f : -0.28f, 0.09f, 0.26f, 0.09f, DARKC);
        break;
    case ITEM_HORN:
        Rod(-0.45f, 0.25f, 0, 0.3f, 0.45f, 0, 0.04f, 0.14f, GOLDC);
        Rod(0.3f, 0.45f, 0, 0.5f, 0.52f, 0, 0.14f, 0.3f, GOLDC);
        Ball(-0.47f, 0.25f, 0, 0.07f, RGB(200, 150, 40));
        Box(-0.05f, 0.33f, 0, 0.1f, 0.2f, 0.2f, RGB(200, 60, 60));
        break;
    case ITEM_BONE:
        Rod(-0.35f, 0.2f, 0, 0.35f, 0.2f, 0, 0.08f, 0.08f, RAYWHITE);
        Ball(-0.4f, 0.28f, 0.0f, 0.13f, RAYWHITE); Ball(-0.4f, 0.12f, 0.0f, 0.13f, RAYWHITE);
        Ball(0.4f, 0.28f, 0.0f, 0.13f, RAYWHITE);  Ball(0.4f, 0.12f, 0.0f, 0.13f, RAYWHITE);
        break;
    case ITEM_SPOON:
        Rod(-0.5f, 0.12f, 0, 0.15f, 0.3f, 0, 0.04f, 0.05f, METAL);
        Ell(0.35f, 0.34f, 0, 0.24f, 0.08f, 0.17f, METAL);
        Ell(0.35f, 0.38f, 0, 0.18f, 0.04f, 0.12f, RGB(150, 155, 170));
        break;
    case ITEM_PIE:
        Cyl(0, 0, 0, 0.5f, 0.36f, 0.2f, METAL);
        Ell(0, 0.2f, 0, 0.46f, 0.26f, 0.46f, CRUST);
        Cyl(0, 0.18f, 0, 0.5f, 0.5f, 0.05f, RGB(190, 140, 75));
        Box(0, 0.45f, 0, 0.22f, 0.03f, 0.05f, RGB(120, 60, 100));
        Box(0, 0.45f, 0, 0.05f, 0.03f, 0.22f, RGB(120, 60, 100));
        break;
    case ITEM_COIN:
        rlPushMatrix();
        rlTranslatef(0, 0.45f, 0);
        rlRotatef(90, 1, 0, 0);
        Cyl(0, -0.04f, 0, 0.4f, 0.4f, 0.08f, RGB(225, 228, 235));
        Cyl(0, -0.05f, 0, 0.3f, 0.3f, 0.1f, RGB(170, 175, 190));
        rlPopMatrix();
        break;
    case ITEM_CANDLE:
        Cyl(0, 0, 0, 0.2f, 0.34f, 0.08f, GOLDC);
        Cyl(0, 0.08f, 0, 0.07f, 0.07f, 0.2f, GOLDC);
        Cyl(0, 0.28f, 0, 0.26f, 0.12f, 0.06f, GOLDC);
        Cyl(0, 0.34f, 0, 0.08f, 0.08f, 0.5f, RAYWHITE);
        Ell(0, 0.95f, 0, 0.07f, 0.13f, 0.07f, RGB(255, 150, 30));
        break;
    case ITEM_FIDDLE:
        rlPushMatrix();
        rlTranslatef(0, 0.5f, 0);
        rlRotatef(-25, 0, 0, 1);
        Ell(0, -0.2f, 0, 0.27f, 0.27f, 0.09f, RGB(165, 85, 40));
        Ell(0, 0.12f, 0, 0.21f, 0.21f, 0.09f, RGB(165, 85, 40));
        Box(0, 0.5f, 0.06f, 0.08f, 0.6f, 0.05f, DARKC);
        Box(0, 0.83f, 0.04f, 0.14f, 0.1f, 0.08f, RGB(120, 60, 30));
        Box(0, -0.18f, 0.1f, 0.14f, 0.04f, 0.04f, CRUST);
        rlPopMatrix();
        break;
    case ITEM_BREAD:
        Ell(0, 0.24f, 0, 0.5f, 0.24f, 0.26f, RGB(205, 150, 80));
        for (int i = -1; i <= 1; i++) Box(i * 0.24f, 0.44f, 0, 0.05f, 0.05f, 0.3f, RGB(240, 215, 160));
        break;
    case ITEM_LANTERN:
        Cyl(0, 0, 0, 0.26f, 0.3f, 0.08f, DARKC);
        Box(0, 0.36f, 0, 0.36f, 0.56f, 0.36f, RGB(255, 225, 110));
        for (int i = 0; i < 4; i++)
            Box((i & 1) ? 0.2f : -0.2f, 0.36f, (i & 2) ? 0.2f : -0.2f, 0.06f, 0.6f, 0.06f, DARKC);
        DrawCylinder((Vector3){ 0, 0.64f, 0 }, 0.05f, 0.36f, 0.2f, 4, DARKC);
        Box(0, 0.94f, 0, 0.24f, 0.04f, 0.04f, DARKC);
        Box(-0.12f, 0.88f, 0, 0.04f, 0.12f, 0.04f, DARKC);
        Box(0.12f, 0.88f, 0, 0.04f, 0.12f, 0.04f, DARKC);
        break;
    case ITEM_ROD:
        Rod(-0.45f, 0.08f, 0, 0.45f, 1.05f, 0, 0.045f, 0.02f, WOOD);
        Rod(-0.45f, 0.08f, 0, -0.25f, 0.3f, 0, 0.06f, 0.06f, WOOD2);
        Box(0.45f, 0.72f, 0, 0.015f, 0.66f, 0.015f, RAYWHITE);
        Ball(0.45f, 0.36f, 0, 0.09f, RGB(225, 45, 45));
        Ball(0.45f, 0.42f, 0, 0.07f, RAYWHITE);
        break;
    }
}

/* ---------- characters (standing on the origin, facing +z) ---------- */

static void DrawHat(Hat hat, Color accent) {
    switch (hat) {
    case HAT_NONE:
        Ell(0, 1.6f, -0.05f, 0.32f, 0.25f, 0.32f, accent);
        break;
    case HAT_CROWN:
        Ell(0, 1.58f, -0.06f, 0.31f, 0.24f, 0.31f, accent);
        Cyl(0, 1.74f, 0, 0.28f, 0.23f, 0.2f, GOLDC);
        for (int i = 0; i < 5; i++) {
            float a = i * 2 * PI / 5;
            Ball(sinf(a) * 0.26f, 1.97f, cosf(a) * 0.26f, 0.06f, RGB(220, 50, 60));
        }
        break;
    case HAT_BONNET:
        Ell(0, 1.58f, -0.1f, 0.37f, 0.35f, 0.34f, accent);
        Cyl(0, 1.36f, 0, 0.22f, 0.22f, 0.04f, accent);
        break;
    case HAT_CAP:
        Ell(0, 1.68f, 0, 0.32f, 0.17f, 0.32f, accent);
        Box(0, 1.66f, 0.32f, 0.4f, 0.05f, 0.24f, accent);
        break;
    case HAT_NIGHTCAP:
        Cyl(0, 1.66f, 0, 0.0f, 0.3f, 0.65f, accent);
        Ball(0, 2.3f, 0, 0.09f, RAYWHITE);
        break;
    case HAT_STRAW:
        Cyl(0, 1.72f, 0, 0.56f, 0.56f, 0.04f, RGB(230, 200, 110));
        Cyl(0, 1.74f, 0, 0.24f, 0.28f, 0.2f, RGB(230, 200, 110));
        Cyl(0, 1.76f, 0, 0.285f, 0.285f, 0.05f, accent);
        break;
    case HAT_TOP:
        Cyl(0, 1.72f, 0, 0.44f, 0.44f, 0.04f, accent);
        Cyl(0, 1.74f, 0, 0.27f, 0.25f, 0.5f, accent);
        break;
    }
}

static void DrawPerson(Color body, Color accent, Hat hat, bool dress, float scale, float walk, bool holding) {
    rlPushMatrix();
    rlScalef(scale, scale, scale);
    float swing = sinf(walk) * 0.22f;
    if (dress) {
        Cyl(0, 0.05f, 0, 0.2f, 0.56f, 1.2f, body);
        Box(-0.15f, 0.05f, 0.08f + swing * 0.5f, 0.16f, 0.1f, 0.28f, DARKC);
        Box(0.15f, 0.05f, 0.08f - swing * 0.5f, 0.16f, 0.1f, 0.28f, DARKC);
    } else {
        Color legs = { (unsigned char)(accent.r * 0.7f), (unsigned char)(accent.g * 0.7f), (unsigned char)(accent.b * 0.7f), 255 };
        Rod(-0.15f, 0.65f, 0, -0.15f, 0.05f, swing, 0.11f, 0.1f, legs);
        Rod(0.15f, 0.65f, 0, 0.15f, 0.05f, -swing, 0.11f, 0.1f, legs);
        Box(-0.15f, 0.05f, 0.06f + swing, 0.18f, 0.1f, 0.3f, DARKC);
        Box(0.15f, 0.05f, 0.06f - swing, 0.18f, 0.1f, 0.3f, DARKC);
        Box(0, 0.93f, 0, 0.58f, 0.62f, 0.34f, body);
    }
    /* arms */
    if (holding) {
        Rod(-0.34f, 1.18f, 0, -0.26f, 0.95f, 0.42f, 0.085f, 0.075f, body);
        Rod(0.34f, 1.18f, 0, 0.26f, 0.95f, 0.42f, 0.085f, 0.075f, body);
        Ball(-0.26f, 0.95f, 0.45f, 0.09f, SKIN);
        Ball(0.26f, 0.95f, 0.45f, 0.09f, SKIN);
    } else {
        Rod(-0.34f, 1.18f, 0, -0.46f, 0.72f, -swing, 0.085f, 0.075f, body);
        Rod(0.34f, 1.18f, 0, 0.46f, 0.72f, swing, 0.085f, 0.075f, body);
        Ball(-0.46f, 0.7f, -swing, 0.09f, SKIN);
        Ball(0.46f, 0.7f, swing, 0.09f, SKIN);
    }
    /* head */
    Ball(0, 1.5f, 0, 0.3f, SKIN);
    Ball(-0.11f, 1.54f, 0.27f, 0.04f, DARKC);
    Ball(0.11f, 1.54f, 0.27f, 0.04f, DARKC);
    Box(0, 1.41f, 0.285f, 0.12f, 0.025f, 0.03f, RGB(180, 80, 80));
    DrawHat(hat, accent);
    rlPopMatrix();
}

static void DrawEgg(const Npc *n, float t) {
    float wob = sinf(t * 1.5f) * 3.0f;
    rlPushMatrix();
    rlScalef(n->scale, n->scale, n->scale);
    rlRotatef(wob, 0, 0, 1);
    Ell(0, 0.78f, 0, 0.6f, 0.8f, 0.6f, n->body);
    Ball(-0.18f, 1.05f, 0.5f, 0.06f, DARKC);
    Ball(0.18f, 1.05f, 0.5f, 0.06f, DARKC);
    Box(0, 0.82f, 0.59f, 0.24f, 0.04f, 0.04f, RGB(170, 70, 70));
    Cyl(0, 0.38f, 0, 0.53f, 0.44f, 0.2f, RGB(60, 90, 170));          /* trousers band */
    Box(-0.1f, 0.66f, 0.6f, 0.14f, 0.1f, 0.06f, n->accent);             /* bow tie */
    Box(0.1f, 0.66f, 0.6f, 0.14f, 0.1f, 0.06f, n->accent);
    Rod(-0.22f, 0.2f, 0.3f, -0.22f, -0.35f, 0.6f, 0.08f, 0.07f, RGB(60, 90, 170));
    Rod(0.22f, 0.2f, 0.3f, 0.22f, -0.35f, 0.6f, 0.08f, 0.07f, RGB(60, 90, 170));
    Box(-0.22f, -0.38f, 0.68f, 0.16f, 0.1f, 0.26f, DARKC);
    Box(0.22f, -0.38f, 0.68f, 0.16f, 0.1f, 0.26f, DARKC);
    Rod(-0.55f, 0.85f, 0, -0.75f, 0.45f, 0.15f, 0.07f, 0.06f, n->body);
    Rod(0.55f, 0.85f, 0, 0.75f, 0.45f, 0.15f, 0.07f, 0.06f, n->body);
    rlPopMatrix();
}

static void DrawCat(const Npc *n, float t) {
    Color c = n->body, belly = n->accent;
    Ell(0, 0.48f, 0, 0.34f, 0.46f, 0.38f, c);
    Ell(0, 0.42f, 0.2f, 0.22f, 0.32f, 0.22f, belly);
    Ball(0, 1.08f, 0.1f, 0.3f, c);
    Cyl(-0.17f, 1.28f, 0.1f, 0.0f, 0.11f, 0.24f, c);
    Cyl(0.17f, 1.28f, 0.1f, 0.0f, 0.11f, 0.24f, c);
    Ball(-0.11f, 1.13f, 0.36f, 0.05f, RGB(60, 150, 70));
    Ball(0.11f, 1.13f, 0.36f, 0.05f, RGB(60, 150, 70));
    Ball(0, 1.03f, 0.39f, 0.04f, RGB(235, 130, 150));
    Rod(-0.16f, 0.3f, 0.3f, -0.16f, 0.0f, 0.36f, 0.08f, 0.09f, belly);
    Rod(0.16f, 0.3f, 0.3f, 0.16f, 0.0f, 0.36f, 0.08f, 0.09f, belly);
    float sway = sinf(t * 2.0f) * 0.25f;
    Rod(0, 0.15f, -0.32f, sway * 0.5f, 0.55f, -0.62f, 0.07f, 0.06f, c);
    Rod(sway * 0.5f, 0.55f, -0.62f, sway, 0.95f, -0.52f, 0.06f, 0.05f, c);
}

static float FaceAngle(float x, float z) {
    return atan2f(G.player.x - x, G.player.z - z) * RAD2DEG;
}

/* a soft dark patch on the ground under someone (the baked sun shadows only know the scenery) */
static void GroundShadow(float x, float z, float r) {
    Cyl(x, GroundHeight(x, z) + 0.08f, z, r, r, 0.02f, (Color){ 20, 40, 20, 70 });
}

/* the goose: white, long-necked, orange beak and feet, waddling as it goes */
/* fly 0: on the ground, waddling by step. fly 1: wings out and beating by flap, neck stretched, feet tucked. */
static void GooseBody(float step, float fly, float flap) {
    const Color white = RGB(246, 246, 240), grey = RGB(226, 226, 220), orange = RGB(240, 150, 40);
    Ell(0, 1.15f, 0, 0.7f, 0.62f, 1.05f, white);
    Ell(0, 1.35f, -0.95f, 0.3f, 0.22f, 0.45f, white);                           /* tail */
    for (int s = -1; s <= 1; s += 2) {                                          /* wings */
        if (fly < 0.05f) { Ell(s * 0.62f, 1.2f, -0.05f, 0.14f, 0.4f, 0.75f, grey); continue; }
        rlPushMatrix();
        rlTranslatef(s * 0.55f, 1.35f, 0);
        rlRotatef(s * flap * 34.0f * fly, 0, 0, 1);
        Ell(s * 1.25f * fly, 0, -0.05f, 0.14f + 1.2f * fly, 0.09f, 0.72f, grey);
        Ell(s * 2.3f * fly, 0, -0.2f, 0.5f * fly, 0.06f, 0.5f, white);
        rlPopMatrix();
    }
    float ny = 2.45f - 0.75f * fly, nz = 1.0f + 0.75f * fly;                    /* the neck reaches forward in flight */
    Rod(0, 1.35f, 0.7f, 0, ny, nz, 0.24f, 0.17f, white);
    Ball(0, ny + 0.1f, nz + 0.05f, 0.27f, white);
    Rod(0, ny + 0.05f, nz + 0.2f, 0, ny - 0.03f, nz + 0.75f, 0.14f, 0.06f, orange);          /* beak */
    Ball(-0.2f, ny + 0.19f, nz + 0.18f, 0.05f, DARKC);
    Ball(0.2f, ny + 0.19f, nz + 0.18f, 0.05f, DARKC);
    for (int s = -1; s <= 1; s += 2) {
        if (fly > 0.5f) { Rod(s * 0.3f, 0.75f, -0.1f, s * 0.3f, 0.6f, -0.8f, 0.07f, 0.06f, orange); continue; }
        float f = s * step * 0.3f;
        Rod(s * 0.3f, 0.7f, 0.05f, s * 0.3f, 0.08f, 0.05f + f, 0.07f, 0.06f, orange);
        Box(s * 0.3f, 0.05f, 0.25f + f, 0.34f, 0.08f, 0.5f, orange);
    }
}

static void DrawGoose(const Goose *g) {
    float step = g->wait > 0 ? 0.0f : sinf(g->phase);
    GroundShadow(g->x, g->z, GOOSE_SIZE);
    rlPushMatrix();
    rlTranslatef(g->x, GroundHeight(g->x, g->z), g->z);
    rlRotatef(g->facing * RAD2DEG, 0, 1, 0);
    rlRotatef(step * 7.0f, 0, 0, 1);
    rlScalef(GOOSE_SIZE, GOOSE_SIZE, GOOSE_SIZE);
    GooseBody(step, 0, 0);
    rlPopMatrix();
}

static void DrawPlayerBody(int seat, bool holding, float walk);

/* the opening flight: the same goose, with the player on its back (and the other player behind, if there is one) */
static void DrawIntro(float t) {
    Vector3 p;
    float h, u = G.intro, air = fminf(1.0f, fmaxf(0.0f, (0.965f - u) / 0.03f));
    const float big = GOOSE_SIZE;
    GameIntroPose(u, &p, &h);
    GroundShadow(p.x, p.z, GOOSE_SIZE);
    rlPushMatrix();
    rlTranslatef(p.x, p.y, p.z);
    rlRotatef(h * RAD2DEG, 0, 1, 0);
    rlRotatef(sinf(t * 0.9f) * 5.0f * air, 0, 0, 1);
    rlScalef(big, big, big);
    GooseBody(sinf(t * 9), air, sinf(t * 7.5f));
    rlTranslatef(0, 1.05f, -0.1f);                                              /* the rider, legs tucked into the feathers */
    rlScalef(ACTOR_SCALE / big, ACTOR_SCALE / big, ACTOR_SCALE / big);
    DrawPlayerBody(SEAT, true, 0);
    if (G.other.here) {
        rlTranslatef(0, 0.02f, -0.62f);
        DrawPlayerBody(1 - SEAT, true, 0);
    }
    rlPopMatrix();
}

/* Shapes that never change are recorded once and then drawn as a mesh (render.c): slots 0-17 are
   the characters, 18-35 the items, 36-39 the two players standing still with and without a load. */
static void DrawNpcBody(const Npc *n) {
    if (n->kind == KIND_PAIR) {
        rlPushMatrix(); rlTranslatef(-0.6f, 0, 0);
        DrawPerson(n->body, RGB(90, 60, 40), HAT_CAP, false, n->scale, 0, false);
        rlPopMatrix();
        rlPushMatrix(); rlTranslatef(0.6f, 0, 0);
        DrawPerson(n->accent, RGB(230, 190, 90), HAT_NONE, true, n->scale, 0, false);
        rlPopMatrix();
    } else {
        DrawPerson(n->body, n->accent, n->hat, n->dress, n->scale, 0, false);
    }
}
static void DrawItemCached(int id) {
    if (RenderBakeBegin(NUM_QUESTS + id)) { DrawItemModel(id); RenderBakeEnd(); }
    if (!RenderBaked(NUM_QUESTS + id)) DrawItemModel(id);
}
/* seat 0 (playing alone, or hosting) wears the red cap; whoever joins wears a blue one */
static void DrawPlayerBody(int seat, bool holding, float walk) {
    if (seat == 0) DrawPerson(RGB(250, 250, 250), RGB(200, 45, 45), HAT_CAP, false, 0.95f, walk, holding);
    else DrawPerson(RGB(250, 214, 90), RGB(45, 95, 200), HAT_CAP, false, 0.95f, walk, holding);
    Box(0, 0.86f, -0.2f, 0.4f, 0.45f, 0.16f, seat == 0 ? RGB(60, 120, 90) : RGB(150, 80, 50));       /* backpack */
}

/* either player: standing at the origin of the current matrix, with what they carry */
static void DrawPlayerAs(int seat, int held, bool moving, float walk) {
    rlScalef(ACTOR_SCALE, ACTOR_SCALE, ACTOR_SCALE);
    if (moving) DrawPlayerBody(seat, held >= 0, walk);                /* the legs and arms swing: built afresh */
    else {
        int slot = 2 * NUM_QUESTS + 2 * seat + (held >= 0);
        if (RenderBakeBegin(slot)) { DrawPlayerBody(seat, held >= 0, 0); RenderBakeEnd(); }
        if (!RenderBaked(slot)) DrawPlayerBody(seat, held >= 0, 0);
    }
    if (held >= 0) {
        rlPushMatrix();
        rlTranslatef(0, 0.9f, 0.62f);
        rlScalef(0.8f, 0.8f, 0.8f);
        DrawItemCached(held);
        rlPopMatrix();
    }
}

/* the player at the other machine, where they stand in this player's view */
static void DrawOther(void) {
    const Other *o = &G.other;
    float y = GameOtherY();
    if (!RenderSees(o->x, y + 2, o->z, 6)) return;
    Cyl(o->x, y + 0.08f, o->z, 1.05f, 1.05f, 0.02f, (Color){ 20, 40, 20, 70 });
    rlPushMatrix();
    rlTranslatef(o->x, y, o->z);
    rlRotatef(o->facing * RAD2DEG, 0, 1, 0);
    DrawPlayerAs(1 - SEAT, o->held, o->moving, o->walkPhase);
    rlPopMatrix();
}

void DrawActors(float t) {
    /* everyone lives outdoors; in a room there is only the player and whatever lies there */
    for (int i = 0; i < NUM_QUESTS && G.inside < 0; i++) {
        const Npc *n = &G.npcs[i];
        float y = GroundHeight(n->x, n->z) + n->yOff;
        if (!RenderSees(n->x, y + 3, n->z, 8)) continue;     /* out of sight: nothing to draw */
        if (n->yOff == 0) GroundShadow(n->x, n->z, (n->kind == KIND_PAIR ? 1.9f : 1.1f) * n->scale);
        float bob = n->done ? fabsf(sinf(t * 4.0f + i)) * 0.12f : 0.0f;
        rlPushMatrix();
        rlTranslatef(n->x, y + bob * ACTOR_SCALE, n->z);
        rlScalef(ACTOR_SCALE, ACTOR_SCALE, ACTOR_SCALE);
        if (n->kind == KIND_EGG) {
            rlRotatef(187, 0, 1, 0);                         /* sits on the fence looking north */
            DrawEgg(n, t);
        } else {
            rlRotatef(FaceAngle(n->x, n->z), 0, 1, 0);
            if (n->kind == KIND_CAT) DrawCat(n, t);
            else {
                if (RenderBakeBegin(i)) { DrawNpcBody(n); RenderBakeEnd(); }
                if (!RenderBaked(i)) DrawNpcBody(n);
            }
        }
        if (n->done) {                                       /* returned item rests beside them */
            rlPushMatrix();
            rlTranslatef(n->kind == KIND_EGG ? 1.4f : 1.2f, n->kind == KIND_EGG ? 0.0f : -bob, 0.3f);
            DrawItemCached(i);
            rlPopMatrix();
        }
        rlPopMatrix();
    }

    /* lost items on the ground: slow spin and bob over a marker ring */
    for (int i = 0; i < NUM_QUESTS; i++) {
        /* outdoors, what lies on the castle roof is part of the view too */
        if (G.items[i].state != ITEM_GROUND || (G.items[i].where != G.inside && !(G.inside < 0 && G.items[i].where == WHERE_ROOF))) continue;
        float gy = GameItemY(i);
        if (!RenderSees(G.items[i].x, gy + 2, G.items[i].z, 6)) continue;
        Cyl(G.items[i].x, gy + 0.1f, G.items[i].z, 1.5f, 1.5f, 0.08f, RGB(255, 235, 130));
        rlPushMatrix();
        rlTranslatef(G.items[i].x, gy + 0.7f + sinf(t * 2.2f + i) * 0.24f, G.items[i].z);
        rlRotatef(t * 50.0f + i * 40.0f, 0, 1, 0);
        rlScalef(1.25f * ACTOR_SCALE, 1.25f * ACTOR_SCALE, 1.25f * ACTOR_SCALE);
        DrawItemCached(i);
        rlPopMatrix();
    }

    if (G.intro < 1) { DrawIntro(t); return; }
    if (G.inside < 0) DrawGoose(&G.goose);

    if (GameSeesOther()) DrawOther();
    GroundShadow(G.player.x, G.player.z, 1.05f);
    DrawPlayer();
}

/* the player: an original kid in a red cap */
void DrawPlayer(void) {
    const Player *p = &G.player;
    rlPushMatrix();
    rlTranslatef(p->x, GroundHeight(p->x, p->z), p->z);
    rlRotatef(p->facing * RAD2DEG, 0, 1, 0);
    DrawPlayerAs(SEAT, p->held, p->moving, p->walkPhase);
    rlPopMatrix();
}
