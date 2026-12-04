#include "game.h"
#include "net.h"
#include "rlgl.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __APPLE__
#include <objc/message.h>
#include <objc/runtime.h>
#endif

static RenderTexture2D icons[NUM_QUESTS];

/* Fullscreen is a borderless window the size of the screen. On a Mac that alone leaves the menu
   bar strip (beside the camera notch) on top of the picture, so the menu bar and Dock are hidden
   and the window is lifted above them for as long as the game fills the screen. */
static void ToggleFull(void) {
    ToggleBorderlessWindowed();
#ifdef __APPLE__
    bool full = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
    id app = ((id (*)(Class, SEL))objc_msgSend)(objc_getClass("NSApplication"), sel_registerName("sharedApplication"));
    /* NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar */
    ((void (*)(id, SEL, unsigned long))objc_msgSend)(app, sel_registerName("setPresentationOptions:"), full ? (1UL << 1) | (1UL << 3) : 0UL);
    id win = (id)GetWindowHandle();
    if (win) ((void (*)(id, SEL, long))objc_msgSend)(win, sel_registerName("setLevel:"), full ? 25 : 0);   /* just above the menu bar */
#endif
}
/* Arrow keys or WASD walk and turn, and the mouse turns as well; walking up to something uses it.
   The camera stays behind the player's back; while standing still the mouse also tilts it up and down. */
#define CAM_ELEV 0.40f
static float camElev = CAM_ELEV, camDist = 16.0f;
static float lookYaw = 0.0f;                    /* how far the view is swung away from behind the player (--bench turns it) */
static bool showMap = false, showList = false, confirmRestart = false;
/* The rhyme card: shown when a character gets their thing back, while their tune plays.
   The game waits while it is up; any key or a click puts it away. */
static int card = -1;                           /* whose rhyme is showing, or -1 */
static float cardTime = 0;                      /* how long it has been up */
static Sound tunes[NUM_QUESTS];                 /* made the first time each one is needed */
static bool tuneMade[NUM_QUESTS];
/* The HUD is laid out for a 720-pixel-high window and scaled with the window, so it stays the
   same size relative to the picture in fullscreen. */
static float UiScale(void) { return GetScreenHeight() / 720.0f; }
static int UiW(void) { return (int)(GetScreenWidth() / UiScale()); }
static int UiH(void) { return 720; }

static Target autoLast = { TARGET_NONE, -1 };   /* what was last acted on, so each approach acts once */

/* Before a game comes the title: play alone, create a game for a friend to join from another
   machine, or join a friend's. Behind it the goose hangs in the air, about to fly in. */
typedef enum { AT_TITLE, AT_JOIN, AT_PLAY } Screen;
static Screen at = AT_PLAY;
static int menuPick = 0, joinPick = 0;
static char joinText[40] = "";                  /* an address typed in on the join screen */
static char joinTo[48] = "";                    /* the host being reached for just now, or "" */
static char note[120] = "";                     /* said on the title or join screen when something did not work */
static char myAddress[48] = "";                 /* hosting: where friends can find this machine */
static char toast[120] = "";                    /* a line of news at the top of the picture */
static float toastTime = 0;
static bool otherWas = false;                   /* the other player was here last frame */
static Sound honk;
#define MENU_ITEMS 3
static const char *MENU[MENU_ITEMS] = { "Play alone", "Create a game for two", "Join a friend's game" };

static void Toast(const char *text) { snprintf(toast, sizeof(toast), "%s", text); toastTime = 4.5f; }
static Vector2 UiMouse(void) { Vector2 m = GetMousePosition(); return (Vector2){ m.x / UiScale(), m.y / UiScale() }; }
static Rectangle MenuRect(int i) { return (Rectangle){ UiW() / 2.0f - 210, 300.0f + i * 66, 420, 54 }; }
static Rectangle JoinRect(int i) { return (Rectangle){ UiW() / 2.0f - 250, 268.0f + i * 40, 500, 36 }; }

/* Render every item once into a small texture: these are the "pictures" characters show. */
static void BuildIcons(void) {
    Camera3D cam = { { 1.7f, 1.5f, 2.2f }, { 0, 0.5f, 0 }, { 0, 1, 0 }, 30.0f, CAMERA_PERSPECTIVE };
    for (int i = 0; i < NUM_QUESTS; i++) {
        icons[i] = LoadRenderTexture(192, 192);
        SetTextureFilter(icons[i].texture, TEXTURE_FILTER_BILINEAR);
        BeginTextureMode(icons[i]);
        ClearBackground(BLANK);
        BeginMode3D(cam);
        RenderLit(cam.position, false);
        RenderBeginLit();
        rlDisableBackfaceCulling();
        DrawItemModel(i);
        RenderEndLit();
        EndMode3D();
        rlEnableBackfaceCulling();
        EndTextureMode();
    }
}

static void DrawIcon(int item, float x, float y, float size) {
    Texture2D tx = icons[item].texture;
    DrawTexturePro(tx, (Rectangle){ 0, 0, (float)tx.width, -(float)tx.height },
                   (Rectangle){ x, y, size, size }, (Vector2){ 0, 0 }, 0, WHITE);
}

static void DrawTick(float x, float y, float s, Color c) {
    DrawLineEx((Vector2){ x, y + s * 0.5f }, (Vector2){ x + s * 0.35f, y + s * 0.85f }, s * 0.16f, c);
    DrawLineEx((Vector2){ x + s * 0.35f, y + s * 0.85f }, (Vector2){ x + s, y + s * 0.1f }, s * 0.16f, c);
}

static void DrawBubble(const Npc *n, int index, Camera3D cam) {
    Vector3 head = { n->x, GroundHeight(n->x, n->z) + n->yOff + 2.3f * n->scale * ACTOR_SCALE, n->z };
    Vector3 toHead = { head.x - cam.position.x, head.y - cam.position.y, head.z - cam.position.z };
    Vector3 fwd = { cam.target.x - cam.position.x, cam.target.y - cam.position.y, cam.target.z - cam.position.z };
    if (toHead.x * fwd.x + toHead.y * fwd.y + toHead.z * fwd.z <= 0) return;      /* behind the camera */
    Vector2 s = GetWorldToScreen(head, cam);
    s.x /= UiScale(); s.y /= UiScale();
    const float W = 132;
    float x = s.x - W / 2, y = s.y - W - 18;
    if (x < 8) x = 8;
    if (x > UiW() - W - 8) x = UiW() - W - 8;
    if (y < 8) y = 8;
    float pop = n->bubbleTimer > 3.8f ? (4.0f - n->bubbleTimer) / 0.2f : 1.0f;
    unsigned char a = (unsigned char)(255 * (n->bubbleTimer < 0.4f ? n->bubbleTimer / 0.4f : pop));
    Color border = n->bubble == BUBBLE_THANKS ? (Color){ 60, 170, 80, a }
                 : n->bubble == BUBBLE_NO     ? (Color){ 215, 60, 60, a }
                                              : (Color){ 70, 70, 90, a };
    Rectangle r = { x, y, W, W };
    DrawTriangle((Vector2){ s.x - 12, y + W - 2 }, (Vector2){ s.x, y + W + 16 }, (Vector2){ s.x + 12, y + W - 2 }, border);
    DrawRectangleRounded(r, 0.28f, 10, (Color){ 255, 255, 255, a });
    DrawRectangleRoundedLinesEx(r, 0.28f, 10, 4, border);
    DrawTexturePro(icons[index].texture, (Rectangle){ 0, 0, 192, -192 }, (Rectangle){ x + 10, y + 10, W - 20, W - 20 },
                   (Vector2){ 0, 0 }, 0, (Color){ 255, 255, 255, a });
    if (n->bubble == BUBBLE_THANKS) DrawTick(x + W - 44, y + W - 44, 34, (Color){ 40, 170, 70, a });
    if (n->bubble == BUBBLE_WANT || n->bubble == BUBBLE_NO)
        DrawText("?", (int)(x + W - 30), (int)(y + 8), 34, border);
}

/* The Tab map: the 7 x 5 screens with paths, river, estate wall, trees, characters and you. */
static void DrawMap(void) {
    int sw = UiW(), sh = UiH();
    float k = fminf(sw * 0.86f / WORLD_W, sh * 0.78f / WORLD_D), w = WORLD_W * k, h = WORLD_D * k;
    float ox = (sw - w) / 2, oy = (sh - h) / 2 - 8;
#define MX(wx) (ox + w / 2 + (wx) * k)
#define MY(wz) (oy + h / 2 + (wz) * k)
    DrawRectangleRounded((Rectangle){ ox - 22, oy - 22, w + 30, h + 30 }, 0.04f, 6, (Color){ 244, 232, 200, 240 });
    DrawRectangle((int)ox, (int)oy, (int)w, (int)h, (Color){ 150, 200, 130, 255 });
    BeginScissorMode((int)(ox * UiScale()), (int)(oy * UiScale()), (int)(w * UiScale()), (int)(h * UiScale()));
    for (int c = 0; c < 7; c++)
        for (int r = 0; r < 5; r++)
            if (WorldNight((c + 0.5f) * CELL - WORLD_W / 2, (r + 0.5f) * CELL - WORLD_D / 2))
                DrawRectangle((int)(ox + c * CELL * k), (int)(oy + r * CELL * k), (int)(CELL * k) + 1, (int)(CELL * k) + 1, (Color){ 70, 110, 120, 255 });
    for (float x = -WORLD_W / 2; x < WORLD_W / 2; x += 6)
        DrawLineEx((Vector2){ MX(x), MY((float)WorldRiverZ(x)) }, (Vector2){ MX(x + 6), MY((float)WorldRiverZ(x + 6)) }, 16 * k, (Color){ 90, 155, 220, 255 });
    for (float z = -WORLD_D / 2; z < WORLD_D / 2 - 12; z += 6) {       /* the east river, drawn just inside the edge */
        float xa = (float)WorldEastX(z) - 15, xb = (float)WorldEastX(z + 6) - 15;
        DrawLineEx((Vector2){ MX(xa), MY(z) }, (Vector2){ MX(xb), MY(z + 6) }, 12 * k, (Color){ 90, 155, 220, 255 });
    }
    DrawRectangle((int)ox, (int)oy, (int)(3 * k) + 1, (int)h, (Color){ 140, 130, 120, 255 });       /* the bank west and north */
    DrawRectangle((int)ox, (int)oy, (int)w, (int)(3 * k) + 1, (Color){ 140, 130, 120, 255 });
    for (int i = 0; i < NUM_WPATHS; i++)
        for (int j = 0; j < WPATHS[i].n - 1; j++)
            DrawLineEx((Vector2){ MX((float)WPATHS[i].p[j].x), MY((float)WPATHS[i].p[j].z) },
                       (Vector2){ MX((float)WPATHS[i].p[j + 1].x), MY((float)WPATHS[i].p[j + 1].z) }, 2 * (float)WPATHS[i].w * k + 1, (Color){ 222, 200, 150, 255 });
    for (int i = 0; i < NUM_TREES; i++)
        DrawCircleV((Vector2){ MX(TREES[i].x), MY(TREES[i].z) }, 2.2f * TREES[i].size * k, (Color){ 70, 140, 75, 255 });
    DrawRectangleLinesEx((Rectangle){ MX(-88), MY(-147), 176 * k, 223 * k }, 2, (Color){ 130, 130, 145, 255 });      /* estate wall */
    EndScissorMode();
    for (int c = 0; c <= 7; c++) DrawLineEx((Vector2){ ox + c * CELL * k, oy }, (Vector2){ ox + c * CELL * k, oy + h }, 1, (Color){ 255, 255, 255, 110 });
    for (int r = 0; r <= 5; r++) DrawLineEx((Vector2){ ox, oy + r * CELL * k }, (Vector2){ ox + w, oy + r * CELL * k }, 1, (Color){ 255, 255, 255, 110 });
    for (int c = 0; c < 7; c++) DrawText(TextFormat("%c", 'A' + c), (int)(ox + (c + 0.5f) * CELL * k) - 4, (int)oy - 18, 16, (Color){ 90, 80, 60, 255 });
    for (int r = 0; r < 5; r++) DrawText(TextFormat("%d", r + 1), (int)ox - 16, (int)(oy + (r + 0.5f) * CELL * k) - 8, 16, (Color){ 90, 80, 60, 255 });
    for (int i = 0; i < NUM_QUESTS; i++) {
        const Npc *n = &G.npcs[i];
        Vector2 p = { MX(n->x), MY(n->z) };
        DrawCircleV(p, 6, n->done ? (Color){ 50, 160, 70, 255 } : (Color){ 220, 80, 60, 255 });
        DrawCircleLinesV(p, 6, DARKGRAY);
        int tw = MeasureText(n->name, 10);
        DrawText(n->name, (int)(p.x - tw / 2), (int)p.y + ((i & 1) ? -18 : 8), 10, (Color){ 40, 40, 50, 255 });
    }
    if (G.other.here) {                             /* the other player: indoors, shown at the door */
        Vector2 op = { MX(G.other.x), MY(G.other.z) };
        if (G.other.place >= 0 && G.other.place < NUM_BUILDINGS) op = (Vector2){ MX(BUILDINGS[G.other.place].doorX), MY(BUILDINGS[G.other.place].doorZ) };
        DrawCircleV(op, 8, (Color){ 255, 255, 255, 220 });
        DrawCircleV(op, 5.5f, (Color){ 240, 140, 30, 255 });
    }
    /* player arrow points where the camera looks */
    Vector2 pp = { MX(G.player.x), MY(G.player.z) };
    if (G.inside >= 0) pp = (Vector2){ MX(BUILDINGS[G.inside].doorX), MY(BUILDINGS[G.inside].doorZ) };   /* indoors: shown at the door */
    float yaw = PI - G.player.facing + lookYaw;
    Vector2 f = { sinf(yaw), -cosf(yaw) };
    DrawCircleV(pp, 9, (Color){ 255, 255, 255, 200 });
    DrawCircleLinesV(pp, 9, (Color){ 30, 60, 200, 255 });
    /* vertex order matters: raylib culls clockwise 2D triangles */
    DrawTriangle((Vector2){ pp.x + f.x * 15, pp.y + f.y * 15 },
                 (Vector2){ pp.x - f.x * 6 + f.y * 5, pp.y - f.y * 6 - f.x * 5 },
                 (Vector2){ pp.x - f.x * 6 - f.y * 5, pp.y - f.y * 6 + f.x * 5 }, (Color){ 30, 60, 200, 255 });
#undef MX
#undef MY
    DrawText(G.other.here ? "MAP  -  red: still waiting   green: happy   blue: you   orange: your friend"
                          : "MAP  -  red: still waiting   green: happy   blue: you", (int)ox, (int)(oy + h + 16), 16, RAYWHITE);
}

static void DrawChecklist(void) {
    int sw = UiW();
    const float cell = 76;
    float w = cell * 6 + 20, x0 = (sw - w) / 2, y0 = 70;
    DrawRectangleRounded((Rectangle){ x0, y0, w, cell * 3 + 20 }, 0.08f, 6, (Color){ 255, 255, 255, 225 });
    for (int i = 0; i < NUM_QUESTS; i++) {
        float x = x0 + 10 + (i % 6) * cell, y = y0 + 10 + (i / 6) * cell;
        DrawIcon(i, x + 4, y + 4, cell - 8);
        if (G.items[i].state == ITEM_DELIVERED) DrawTick(x + cell - 30, y + cell - 30, 22, (Color){ 40, 170, 70, 255 });
    }
}

/* a little bobbing eighth note, beside the title while the tune plays */
static void DrawNote(float x, float y, float s, Color c) {
    DrawEllipse((int)x, (int)y, s * 0.42f, s * 0.3f, c);
    DrawLineEx((Vector2){ x + s * 0.36f, y }, (Vector2){ x + s * 0.36f, y - s * 1.3f }, s * 0.13f, c);
    DrawLineEx((Vector2){ x + s * 0.36f, y - s * 1.3f }, (Vector2){ x + s * 0.85f, y - s * 0.8f }, s * 0.13f, c);
}

/* The rhyme card: who it is and what they got back at the top, then their verse. */
static void DrawCard(void) {
    int sw = UiW(), sh = UiH();
    const int FONT = 22, LINE = 30, GAP = 14;
    const char *text = RHYMES[card];
    char line[160];
    float textW = 0, textH = 0;
    for (const char *p = text; ; ) {                    /* measure the verse */
        const char *e = strchr(p, '\n');
        int len = e ? (int)(e - p) : (int)strlen(p);
        if (len >= (int)sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len); line[len] = 0;
        textW = fmaxf(textW, (float)MeasureText(line, FONT));
        textH += len ? LINE : GAP;
        if (!e) break;
        p = e + 1;
    }
    const char *name = G.npcs[card].name;
    float head = 96, w = fmaxf(textW, MeasureText(name, 34) + 110.0f) + 80, h = head + textH + 64;
    float x = (sw - w) / 2, y = (sh - h) / 2;
    float pop = fminf(1, cardTime / 0.25f);
    pop = 1 - (1 - pop) * (1 - pop);
    unsigned char a = (unsigned char)(255 * pop);
    y += (1 - pop) * 30;

    DrawRectangle(0, 0, sw, sh, (Color){ 20, 30, 60, (unsigned char)(120 * pop) });
    Rectangle box = { x, y, w, h };
    DrawRectangleRounded(box, 0.06f, 10, (Color){ 252, 245, 226, a });
    DrawRectangleRoundedLinesEx(box, 0.06f, 10, 4, (Color){ 150, 110, 70, a });
    DrawIcon(card, x + 24, y + 12, 80);
    DrawText(name, (int)(x + 116), (int)(y + 32), 34, (Color){ 70, 45, 30, a });
    if (tuneMade[card] && IsSoundPlaying(tunes[card])) {
        float t = cardTime * 4, nx = x + 116 + MeasureText(name, 34) + 22;
        DrawNote(nx, y + 58 + sinf(t) * 4, 16, (Color){ 200, 80, 90, a });
        DrawNote(nx + 26, y + 48 + sinf(t + 1.6f) * 4, 13, (Color){ 70, 110, 200, a });
    }
    DrawLineEx((Vector2){ x + 24, y + head }, (Vector2){ x + w - 24, y + head }, 2, (Color){ 210, 190, 150, a });

    float ty = y + head + 18;
    for (const char *p = text; ; ) {                    /* the verse, line by line */
        const char *e = strchr(p, '\n');
        int len = e ? (int)(e - p) : (int)strlen(p);
        if (len >= (int)sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len); line[len] = 0;
        if (len) DrawText(line, (int)(x + 40), (int)ty, FONT, (Color){ 50, 40, 40, a });
        ty += len ? LINE : GAP;
        if (!e) break;
        p = e + 1;
    }
    if (cardTime > 0.8f) {
        const char *k = "Press any key to carry on";
        DrawText(k, (int)(x + w - 24 - MeasureText(k, 16)), (int)(y + h - 30), 16, (Color){ 140, 120, 100, a });
    }
}

static bool showFps = false;               /* F3 */

static void DrawHud(Camera3D cam) {
    int sw = UiW(), sh = UiH();
    if (G.intro < 1) {                     /* during the opening flight: just the title, then a hint */
        float a = fminf(1.0f, (0.42f - G.intro) / 0.08f);      /* it is already up, from the title screen */
        if (a > 0) {
            const char *title = "Rhyme Roundup";
            int tw = MeasureText(title, 72);
            DrawText(title, sw / 2 - tw / 2 + 3, 113, 72, (Color){ 20, 30, 60, (unsigned char)(a * 150) });
            DrawText(title, sw / 2 - tw / 2, 110, 72, (Color){ 255, 236, 140, (unsigned char)(a * 255) });
        }
        const char *skip = "Space: skip";
        DrawText(skip, sw - MeasureText(skip, 16) - 20, sh - 30, 16, (Color){ 255, 255, 255, 170 });
        return;
    }
    for (int i = 0; i < NUM_QUESTS && G.inside < 0; i++)
        if (G.npcs[i].bubble != BUBBLE_NONE) DrawBubble(&G.npcs[i], i, cam);

    /* score */
    DrawRectangleRounded((Rectangle){ 14, 14, 210, 44 }, 0.4f, 8, (Color){ 0, 0, 0, 110 });
    DrawText(TextFormat("Returned  %d / %d", G.score, NUM_QUESTS), 28, 25, 22, RAYWHITE);
    int secs = (int)G.time;
    DrawText(TextFormat("%d:%02d", secs / 60, secs % 60), 28, 64, 18, (Color){ 255, 255, 255, 200 });
    if (MultiStatus() != MULTI_ALONE) {    /* two players: who has returned how many, or where a friend can join */
        const char *two = G.other.here || G.scores[1 - SEAT] ? TextFormat("You %d    Friend %d", G.scores[SEAT], G.scores[1 - SEAT])
                        : myAddress[0] ? TextFormat("A friend can join at %s", myAddress) : "Waiting for a friend to join";
        DrawRectangleRounded((Rectangle){ 14, 90, MeasureText(two, 18) + 28.0f, 30 }, 0.4f, 8, (Color){ 0, 0, 0, 110 });
        DrawText(two, 28, 96, 18, RAYWHITE);
    }
    if (toastTime > 0) {
        unsigned char a = (unsigned char)(255 * fminf(1.0f, toastTime / 0.5f));
        int tw = MeasureText(toast, 20);
        DrawRectangleRounded((Rectangle){ sw / 2.0f - tw / 2.0f - 18, 16, tw + 36.0f, 38 }, 0.5f, 8, (Color){ 20, 30, 60, (unsigned char)(a * 0.7f) });
        DrawText(toast, sw / 2 - tw / 2, 25, 20, (Color){ 255, 236, 140, a });
    }

    /* what the player carries */
    Rectangle slot = { sw - 136.0f, sh - 136.0f, 120, 120 };
    DrawRectangleRounded(slot, 0.2f, 8, (Color){ 255, 255, 255, 200 });
    DrawRectangleRoundedLinesEx(slot, 0.2f, 8, 3, (Color){ 70, 70, 90, 255 });
    if (G.player.held >= 0) {
        DrawIcon(G.player.held, slot.x + 8, slot.y + 4, 104);
        int tw = MeasureText(ITEM_NAMES[G.player.held], 16);
        DrawText(ITEM_NAMES[G.player.held], (int)(slot.x + 60 - tw / 2), (int)(slot.y + 100), 16, DARKGRAY);
    } else {
        DrawText("empty", (int)slot.x + 36, (int)slot.y + 52, 18, GRAY);
    }

    /* the controls, on a dark strip so they read against grass and sky; two lines when one will not fit */
    static bool played = false;            /* the controls are only shown until the player first walks */
    if (G.intro >= 1 && G.player.moving) played = true;
    if (!showMap && !played) {             /* the map has its own caption down here */
        const char *help1 = "Arrows / WASD walk and turn   Mouse turn   Walk up to things to use them";
        const char *help2 = "Shift run   Q drop   Tab map   I items   F fullscreen   R restart";
        const char *both = TextFormat("%s   %s", help1, help2);
        bool oneLine = MeasureText(both, 16) <= sw - 180;
        int lines = oneLine ? 1 : 2, top = sh - 20 - lines * 22;
        DrawRectangleRounded((Rectangle){ 10, top - 6.0f, (oneLine ? MeasureText(both, 16) : MeasureText(help1, 16)) + 24.0f, lines * 22 + 8.0f }, 0.3f, 6, (Color){ 0, 0, 0, 120 });
        DrawText(oneLine ? both : help1, 22, top, 16, RAYWHITE);
        if (!oneLine) DrawText(help2, 22, top + 22, 16, RAYWHITE);
    }

    if (showList) DrawChecklist();
    if (showMap) DrawMap();

    if (confirmRestart) {
        DrawRectangle(0, 0, sw, sh, (Color){ 20, 30, 60, 150 });
        Rectangle box = { sw / 2.0f - 290, sh / 2.0f - 90, 580, 180 };
        DrawRectangleRounded(box, 0.15f, 10, (Color){ 255, 255, 255, 240 });
        DrawRectangleRoundedLinesEx(box, 0.15f, 10, 4, (Color){ 70, 70, 90, 255 });
        bool joined = SEAT == 1;           /* the game is the host's: all a guest can do is leave it */
        const char *q = joined ? "Leave this game?" : "Start a new game?";
        const char *d = joined ? "Your friend carries on without you."
                      : G.other.here ? TextFormat("Both of you start again, and lose the %d of %d returned.", G.score, NUM_QUESTS)
                                     : TextFormat("You will lose your %d of %d returned.", G.score, NUM_QUESTS);
        const char *k = joined ? "Y / Enter: leave        N: keep playing" : "Y / Enter: restart     T: title screen     N: keep playing";
        DrawText(q, sw / 2 - MeasureText(q, 34) / 2, (int)box.y + 26, 34, (Color){ 40, 40, 60, 255 });
        DrawText(d, sw / 2 - MeasureText(d, 20) / 2, (int)box.y + 78, 20, DARKGRAY);
        DrawText(k, sw / 2 - MeasureText(k, 20) / 2, (int)box.y + 126, 20, (Color){ 30, 60, 200, 255 });
    }
    if (card >= 0) DrawCard();             /* the last rhyme comes before the cheering */
    else if (G.won) {
        DrawRectangle(0, 0, sw, sh, (Color){ 20, 30, 60, 150 });
        const char *a = "Everything is back where it belongs!";
        const char *b = SEAT == 1 ? TextFormat("All %d returned in %d:%02d  -  your friend can start a new game", NUM_QUESTS, secs / 60, secs % 60)
                                  : TextFormat("All %d returned in %d:%02d  -  press R to play again", NUM_QUESTS, secs / 60, secs % 60);
        DrawText(a, sw / 2 - MeasureText(a, 44) / 2, sh / 2 - 60, 44, (Color){ 255, 230, 120, 255 });
        DrawText(b, sw / 2 - MeasureText(b, 22) / 2, sh / 2 + 10, 22, RAYWHITE);
    }
}

/* the title screen, and the screen for joining a friend's game */
static void DrawMenu(void) {
    int sw = UiW(), sh = UiH();
    const char *title = "Rhyme Roundup";
    int tw = MeasureText(title, 72);
    DrawText(title, sw / 2 - tw / 2 + 3, 113, 72, (Color){ 20, 30, 60, 150 });
    DrawText(title, sw / 2 - tw / 2, 110, 72, (Color){ 255, 236, 140, 255 });
    const Color ink = { 40, 40, 60, 255 }, soft = { 110, 110, 125, 255 }, blue = { 30, 60, 200, 255 };
    if (at == AT_TITLE) {
        for (int i = 0; i < MENU_ITEMS; i++) {
            Rectangle r = MenuRect(i);
            bool on = i == menuPick;
            DrawRectangleRounded(r, 0.4f, 8, on ? (Color){ 255, 255, 255, 240 } : (Color){ 255, 255, 255, 170 });
            if (on) DrawRectangleRoundedLinesEx(r, 0.4f, 8, 4, blue);
            DrawText(MENU[i], (int)(r.x + r.width / 2) - MeasureText(MENU[i], 26) / 2, (int)r.y + 14, 26, on ? blue : ink);
        }
        const char *k = "Up / Down and Enter, or click";
        DrawText(k, sw / 2 - MeasureText(k, 16) / 2, (int)MenuRect(MENU_ITEMS).y + 6, 16, (Color){ 255, 255, 255, 200 });
    } else {
        Rectangle box = { sw / 2.0f - 290, 210, 580, 400 };
        DrawRectangleRounded(box, 0.08f, 10, (Color){ 255, 255, 255, 235 });
        DrawRectangleRoundedLinesEx(box, 0.08f, 10, 4, (Color){ 70, 70, 90, 255 });
        if (joinTo[0]) {                   /* reaching for a host */
            const char *j = TextFormat("Joining %s ...", joinTo), *k = "Esc: give up";
            DrawText(j, sw / 2 - MeasureText(j, 28) / 2, 370, 28, ink);
            DrawText(k, sw / 2 - MeasureText(k, 18) / 2, 570, 18, blue);
        } else {
            DrawText("Games on this network", (int)box.x + 40, 232, 22, ink);
            if (NetFound() == 0) DrawText(TextFormat("Looking%.*s", 1 + (int)(GetTime() * 2) % 3, "..."), (int)box.x + 40, 276, 20, soft);
            for (int i = 0; i < NetFound(); i++) {
                Rectangle r = JoinRect(i);
                bool on = i == joinPick && !joinText[0];
                DrawRectangleRounded(r, 0.4f, 6, on ? (Color){ 225, 232, 255, 255 } : (Color){ 240, 240, 244, 255 });
                if (on) DrawRectangleRoundedLinesEx(r, 0.4f, 6, 3, blue);
                DrawText(NetFoundName(i), (int)r.x + 16, (int)r.y + 8, 20, ink);
                const char *a = NetFoundAddress(i);
                DrawText(a, (int)(r.x + r.width) - MeasureText(a, 18) - 16, (int)r.y + 9, 18, soft);
            }
            DrawText("Or type the address your friend's game shows", (int)box.x + 40, 440, 20, ink);
            Rectangle field = { box.x + 40, 472, 500, 40 };
            DrawRectangleRounded(field, 0.3f, 6, (Color){ 240, 240, 244, 255 });
            if (joinText[0]) DrawRectangleRoundedLinesEx(field, 0.3f, 6, 3, blue);
            DrawText(TextFormat("%s%s", joinText, (int)(GetTime() * 2) % 2 ? "|" : ""), (int)field.x + 14, (int)field.y + 9, 22, ink);
            const char *k = "Enter: join        Esc: back";
            DrawText(k, sw / 2 - MeasureText(k, 18) / 2, 570, 18, blue);
        }
    }
    if (note[0]) {
        int nw = MeasureText(note, 20), y = at == AT_TITLE ? 540 : 530;
        if (at == AT_TITLE) DrawRectangleRounded((Rectangle){ sw / 2.0f - nw / 2.0f - 16, y - 8.0f, nw + 32.0f, 36 }, 0.5f, 8, (Color){ 255, 255, 255, 230 });
        DrawText(note, sw / 2 - nw / 2, y, 20, (Color){ 200, 50, 50, 255 });
    }
    (void)sh;
}

static Camera3D MakeCamera(void);

/* the opening flight is filmed from behind and above the goose; over the landing the camera swings
   round to where the game's own camera will be */
static Camera3D IntroCamera(void) {
    Vector3 p;
    float h, u = G.intro, k = u < 0.86f ? 0 : fminf(1.0f, (u - 0.86f) / 0.14f);
    GameIntroPose(u, &p, &h);
    k = k * k * (3 - 2 * k);
    Vector3 pos = { p.x - sinf(h) * 30 + cosf(h) * 9, p.y + 12, p.z - cosf(h) * 30 - sinf(h) * 9 };
    Vector3 target = { p.x + sinf(h) * 5, p.y + 3, p.z + cosf(h) * 5 };
    float keep = G.intro;
    G.intro = 1;                                   /* ask for the camera as it will be once the player stands at the start */
    Player was = G.player;
    Vector3 e;
    GameIntroPose(1, &e, &h);
    G.player.x = GameStartX(); G.player.z = e.z + 2; G.player.facing = PI;
    Camera3D end = MakeCamera();
    G.player = was;
    G.intro = keep;
    pos = (Vector3){ pos.x + (end.position.x - pos.x) * k, pos.y + (end.position.y - pos.y) * k, pos.z + (end.position.z - pos.z) * k };
    target = (Vector3){ target.x + (end.target.x - target.x) * k, target.y + (end.target.y - target.y) * k, target.z + (end.target.z - target.z) * k };
    float floorY = GroundHeight(pos.x, pos.z) + 2.0f;
    if (pos.y < floorY) pos.y = floorY;
    return (Camera3D){ pos, target, { 0, 1, 0 }, 55.0f, CAMERA_PERSPECTIVE };
}

static Camera3D MakeCamera(void) {
    if (G.intro < 1) return IntroCamera();
    Vector3 target = { G.player.x, GroundHeight(G.player.x, G.player.z) + 1.7f * ACTOR_SCALE, G.player.z };
    float yaw = PI - G.player.facing + lookYaw, elev = camElev, dist = camDist;
    if (G.inside >= 0) { elev = fminf(elev + 0.22f, 1.35f); dist *= 0.85f; }     /* indoors: a little higher and closer */
    Vector3 f = { sinf(yaw), 0, -cosf(yaw) };
    Vector3 pos = { target.x - f.x * dist * cosf(elev), target.y + dist * sinf(elev),
                    target.z - f.z * dist * cosf(elev) };
    float floorY = fmaxf(GroundHeight(pos.x, pos.z), (float)WATER_Y) + 1.2f;
    if (pos.y < floorY) pos.y = floorY;
    return (Camera3D){ pos, target, { 0, 1, 0 }, 55.0f, CAMERA_PERSPECTIVE };
}

static void CloseCard(void);

/* a new game starts with the view behind the player and nothing left over on screen */
static void ResetView(void) {
    CloseCard();
    lookYaw = 0;
    camElev = CAM_ELEV;
    autoLast = (Target){ TARGET_NONE, -1 };
}

static unsigned NewSeed(void) { return (unsigned)time(NULL) ^ (unsigned)(GetTime() * 1000); }

/* A new shuffle. Hosting, the friend who has joined stays, and starts again too. */
static void Restart(void) {
    Other friend = G.other;
    GameInit(NewSeed());
    if (MultiStatus() == MULTI_HOSTING) { G.other = friend; G.other.held = -1; }
    confirmRestart = false;
    ResetView();
}

/* back to the title screen, leaving any game shared with another machine */
static void ToTitle(const char *why) {
    MultiLeave();
    NetLook(false);
    GameInit(NewSeed());
    G.intro = 0;                           /* the goose hangs in the air behind the title */
    at = AT_TITLE;
    confirmRestart = showMap = showList = false;
    joinTo[0] = 0;
    toastTime = 0;
    otherWas = false;
    snprintf(note, sizeof(note), "%s", why);
    ResetView();
    EnableCursor();
}

/* from the menus into the valley; the game itself is already set up */
static void EnterPlay(void) {
    at = AT_PLAY;
    note[0] = joinTo[0] = 0;
    otherWas = G.other.here;
    NetLook(false);
    ResetView();
    DisableCursor();
    if (G.intro < 1 && IsAudioDeviceReady()) PlaySound(honk);
}

static void Join(const char *address) {
    if (!address[0]) return;
    snprintf(joinTo, sizeof(joinTo), "%s", address);
    note[0] = 0;
    MultiJoin(address);
}

static void MenuChoose(int i) {
    note[0] = 0;
    if (i == 2) { at = AT_JOIN; joinPick = 0; joinText[0] = 0; NetLook(true); return; }
    MultiLeave();
    if (i == 1) {
        if (!MultiCreate()) { snprintf(note, sizeof(note), "A game is already being hosted on this computer."); return; }
        snprintf(myAddress, sizeof(myAddress), "%s", NetAddress());
    }
    GameInit(NewSeed());
    G.intro = 0;                           /* arrive by goose */
    EnterPlay();
}

static void MenuInput(void) {
    if (IsKeyPressed(KEY_F3)) showFps = !showFps;
    if (IsKeyPressed(KEY_F11) || (at == AT_TITLE && IsKeyPressed(KEY_F))) ToggleFull();
    Vector2 m = UiMouse();
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT), moved = GetMouseDelta().x != 0 || GetMouseDelta().y != 0;
    if (at == AT_TITLE) {
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) menuPick = (menuPick + 1) % MENU_ITEMS;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) menuPick = (menuPick + MENU_ITEMS - 1) % MENU_ITEMS;
        for (int i = 0; i < MENU_ITEMS; i++)
            if (CheckCollisionPointRec(m, MenuRect(i))) {
                if (moved || click) menuPick = i;
                if (click) { MenuChoose(i); return; }
            }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) MenuChoose(menuPick);
        return;
    }
    if (joinTo[0]) {                       /* reaching for a host: all there is to do is give up */
        while (GetCharPressed()) { }
        if (IsKeyPressed(KEY_ESCAPE)) { MultiLeave(); joinTo[0] = 0; }
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE)) { NetLook(false); note[0] = 0; at = AT_TITLE; return; }
    for (int c; (c = GetCharPressed()) != 0; ) {
        int n = (int)strlen(joinText);
        if (c > 32 && c < 127 && n < (int)sizeof(joinText) - 1) { joinText[n] = (char)c; joinText[n + 1] = 0; }
    }
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && joinText[0]) joinText[strlen(joinText) - 1] = 0;
    int found = NetFound();
    if (joinPick >= found) joinPick = found > 0 ? found - 1 : 0;
    if (IsKeyPressed(KEY_DOWN) && found) joinPick = (joinPick + 1) % found;
    if (IsKeyPressed(KEY_UP) && found) joinPick = (joinPick + found - 1) % found;
    for (int i = 0; i < found; i++)
        if (CheckCollisionPointRec(m, JoinRect(i))) {
            if (moved || click) joinPick = i;
            if (click) { Join(NetFoundAddress(i)); return; }
        }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) Join(joinText[0] ? joinText : NetFoundAddress(joinPick));
}

static void OpenCard(int who) {
    card = who;
    cardTime = 0;
    if (!TUNES[who]) return;
    if (!tuneMade[who]) {
        short *pcm;
        int n = TuneRender(TUNES[who], &pcm);
        if (n <= 0) return;
        Wave w = { .frameCount = (unsigned)n, .sampleRate = TUNE_RATE, .sampleSize = 16, .channels = 1, .data = pcm };
        tunes[who] = LoadSoundFromWave(w);
        free(pcm);
        tuneMade[who] = true;
    }
    PlaySound(tunes[who]);
}

static void CloseCard(void) {
    if (card >= 0 && tuneMade[card]) StopSound(tunes[card]);
    card = -1;
}

static void HandleInput(float dt) {
    if (IsKeyPressed(KEY_F3)) showFps = !showFps;      /* works everywhere, the opening flight included */
    if (G.intro < 1) {                     /* the opening flight plays by itself; Space, Enter or a click skips it */
        G.player.moving = false;
        if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (SEAT == 1) MultiAsk(ASK_SKIP, (Target){ TARGET_NONE, -1 });       /* the flight is the host's to cut short */
            else GameEndIntro();
        }
        if (IsKeyPressed(KEY_F) || IsKeyPressed(KEY_F11)) ToggleFull();
        return;
    }
    if (card >= 0) {                       /* the game waits while a rhyme is up */
        G.player.moving = false;
        cardTime += dt;
        bool key = false;
        for (int k; (k = GetKeyPressed()) != 0; ) key = key || k != KEY_F3;
        if (cardTime > 0.8f && (key || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) CloseCard();
        return;
    }
    if (confirmRestart) {                  /* the game is paused while the question is up (alone, that is: a shared game goes on) */
        G.player.moving = false;
        if (IsKeyPressed(KEY_Y) || IsKeyPressed(KEY_ENTER)) { if (SEAT == 1) ToTitle(""); else Restart(); }
        else if (IsKeyPressed(KEY_T) && SEAT == 0) ToTitle("");
        else if (IsKeyPressed(KEY_N) || IsKeyPressed(KEY_R)) confirmRestart = false;
        return;
    }
    float mf = (float)((IsKeyDown(KEY_UP) || IsKeyDown(KEY_W)) - (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)));
    float mr = (float)((IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) - (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)));
    float run = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 30.0f : 18.0f;
    /* left / right turn the player (and the view with them), up / down walk forward / back */
    Vector2 md = GetMouseDelta();          /* moving the mouse sideways turns the player too */
    if (!G.won) G.player.facing -= mr * 2.4f * dt + md.x * 0.0032f;
    G.player.moving = mf != 0 && !G.won;
    if (G.player.moving) {
        float speed = mf > 0 ? run : run * 0.6f;      /* backing up is slower */
        GameMovePlayer(sinf(G.player.facing) * mf * speed * dt, cosf(G.player.facing) * mf * speed * dt);
        G.player.walkPhase += dt * speed * 0.65f;
    }
    /* standing still: the mouse also looks up and down. On the first step or key turn the view comes back level. */
    if (mf == 0 && mr == 0) {
        camElev += md.y * 0.0032f;
        if (camElev < 0.05f) camElev = 0.05f;
        if (camElev > 1.35f) camElev = 1.35f;
    } else {
        camElev += (CAM_ELEV - camElev) * fminf(1.0f, dt * 6.0f);
    }
    /* Act once when something comes into reach. Remembering the target as it is *after* the action
       stops a swapped-out item (left on the same spot) from being swapped straight back. */
    /* Joined to someone else's game, the host does the acting: it is asked, and until its answer is
       in (a frame or two) nothing more is asked; the answer is then what was "last acted on". */
    static bool wasBusy = false;
    bool joined = SEAT == 1, busy = MultiBusy();
    if (wasBusy && !busy) autoLast = GameFindTarget();
    wasBusy = busy;
    if (IsKeyPressed(KEY_Q) && !busy && G.player.held >= 0) {
        if (joined) { MultiAsk(ASK_DROP, (Target){ TARGET_NONE, -1 }); busy = wasBusy = true; }
        else { GameDrop(); autoLast = GameFindTarget(); }
    }
    Target t = GameFindTarget();
    if (t.type != TARGET_NONE && (t.type != autoLast.type || t.index != autoLast.index)) {
        /* With two about, things also come into reach by the other player's doing (they put something
           down beside you). Only walking up to a thing uses it, or two players standing together
           would hand the same things back and forth for ever. */
        if (busy || (G.other.here && !G.player.moving)) t = autoLast;
        else if (joined) { MultiAsk(ASK_USE, t); wasBusy = true; t = autoLast; }
        else { GameAction(); t = GameFindTarget(); }
    }
    autoLast = t;
    if (IsKeyPressed(KEY_TAB)) showMap = !showMap;
    if (IsKeyPressed(KEY_I)) showList = !showList;
    if (IsKeyPressed(KEY_F) || IsKeyPressed(KEY_F11)) ToggleFull();
    if (IsKeyPressed(KEY_R)) {
        if (G.won && SEAT == 0) Restart();     /* nothing to lose once the game is finished */
        else confirmRestart = true;
    }
}

static void RenderFrame(float dt) {
    Camera3D cam = MakeCamera();
    float t = (float)GetTime();
    static int wasInside = -1;
    static float fade = 0;                           /* a short dip to black when going through a door */
    if (GamePlace() != wasInside) { wasInside = GamePlace(); fade = dt < 0 ? 0 : 1; }
    if (fade > 0) fade -= dt * 2.5f;
    BeginDrawing();
    ClearBackground((Color){ 22, 18, 26, 255 });
    rlSetClipPlanes(0.5, 4000.0);                    /* the mountains and clouds are far away */
    RenderViewBegin();
    BeginMode3D(cam);
    RenderSetView(cam);
    rlDisableBackfaceCulling();
    if (G.inside >= 0) {                             /* indoors: just the room, the player and what lies there */
        RenderLit(cam.position, false);
        RenderRoom(G.inside);
        RenderBeginLit();
        DrawActors(t);
        RenderEndLit();
    } else {
        RenderSky(cam, dt);
        RenderLit(cam.position, true);
        RenderFade(cam.position, dt);
        RenderWorld(t);
        RenderBeginLit();
        if (G.intro >= 1) {                          /* where scenery hides the player, their outline shows through it */
            RenderSilhouette(true);
            DrawPlayer();
            RenderSilhouette(false);
        }
        RenderProps(t);
        DrawActors(t);
        RenderEndLit();
        RenderFaded();
        RenderTranslucent(t);
    }
    EndMode3D();
    rlEnableBackfaceCulling();
    RenderViewEnd();
    if (fade > 0) DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){ 0, 0, 0, (unsigned char)(fminf(fade, 1) * 255) });
    BeginMode2D((Camera2D){ .zoom = UiScale() });
    if (at == AT_PLAY) DrawHud(cam);
    else DrawMenu();
    if (showFps) {                                   /* top right, clear of the score and the carried item */
        const char *f = TextFormat("%d FPS", GetFPS());
        int tw = MeasureText(f, 18);
        DrawRectangleRounded((Rectangle){ UiW() - tw - 34.0f, 14, tw + 20.0f, 28 }, 0.4f, 8, (Color){ 0, 0, 0, 110 });
        DrawText(f, UiW() - tw - 24, 19, 18, RAYWHITE);
    }
    EndMode2D();
    EndDrawing();
}

/* ---------- app icon: ./rhyme --icon out.png renders a 1024x1024 PNG ---------- */

static void PlaceItem(int id, float x, float z, float scale, float rot) {
    rlPushMatrix();
    rlTranslatef(x, 0, z);
    rlRotatef(rot, 0, 1, 0);
    rlScalef(scale, scale, scale);
    DrawItemModel(id);
    rlPopMatrix();
}

static void ExportAppIcon(const char *path) {
    const int N = 1024;
    RenderTexture2D rt = LoadRenderTexture(N, N);
    Camera3D cam = { { 0.0f, 2.3f, 6.2f }, { 0, 0.75f, 0 }, { 0, 1, 0 }, 30.0f, CAMERA_PERSPECTIVE };
    Rectangle tile = { 100, 100, 824, 824 };               /* macOS icon grid: 824px tile on a 1024 canvas */
    BeginTextureMode(rt);
    ClearBackground(BLANK);
    DrawRectangleRounded(tile, 0.45f, 32, (Color){ 108, 172, 86, 255 });
    BeginScissorMode(0, 0, N, 600);
    DrawRectangleRounded(tile, 0.45f, 32, (Color){ 150, 200, 242, 255 });
    EndScissorMode();
    DrawCircle(760, 270, 70, (Color){ 255, 236, 150, 255 });
    BeginMode3D(cam);
    RenderLit(cam.position, false);
    RenderBeginLit();
    rlDisableBackfaceCulling();
    PlaceItem(ITEM_LANTERN, -0.95f, -0.3f, 1.0f, 20);
    PlaceItem(ITEM_FIDDLE, 0.95f, -0.4f, 0.95f, -15);
    PlaceItem(ITEM_PUMPKIN, 0.0f, 0.4f, 1.3f, 0);
    RenderEndLit();
    EndMode3D();
    rlEnableBackfaceCulling();
    EndTextureMode();
    Image img = LoadImageFromTexture(rt.texture);
    ImageFlipVertical(&img);
    ExportImage(img, path);
    UnloadImage(img);
    UnloadRenderTexture(rt);
}

/* ---------- headless rules test: ./rhyme --selftest ---------- */

#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL: " __VA_ARGS__); printf("\n"); return 1; } } while (0)

static void GoToItem(int i) {
    G.roof = G.items[i].where == WHERE_ROOF;
    G.inside = G.roof ? -1 : G.items[i].where;
    G.player.x = G.items[i].x; G.player.z = G.items[i].z;
}

static bool StandNear(float x, float z, float reach) {
    G.inside = -1;
    G.roof = false;
    for (float r = 2.4f; r < reach - 0.4f; r += 0.4f)
        for (int a = 0; a < 32; a++) {
            float px = x + cosf(a * PI / 16) * r, pz = z + sinf(a * PI / 16) * r;
            if (!GameBlocked(px, pz, PLAYER_R)) { G.player.x = px; G.player.z = pz; return true; }
        }
    return false;
}

/* flood the walkable ground from the start, so walls, fences and gates can be checked */
#define FW ((int)WORLD_W)
#define FD ((int)WORLD_D + 20)
static unsigned char *reach;
static bool Reached(float x, float z, float within) {
    int n = (int)ceilf(within);
    for (int dz = -n; dz <= n; dz++)
        for (int dx = -n; dx <= n; dx++) {
            int i = (int)floorf(x + WORLD_W / 2) + dx, j = (int)floorf(z + WORLD_D / 2) + dz;
            if (i < 0 || i >= FW || j < 0 || j >= FD || dx * dx + dz * dz > within * within) continue;
            if (reach[j * FW + i]) return true;
        }
    return false;
}
static void Flood(void) {
    int *stack = malloc(sizeof(int) * FW * FD), top = 0;
    reach = calloc(FW * FD, 1);
    stack[top++] = ((int)(G.player.z + WORLD_D / 2)) * FW + (int)(G.player.x + WORLD_W / 2);
    reach[stack[0]] = 1;
    while (top > 0) {
        int c = stack[--top], i = c % FW, j = c / FW;
        static const int N[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (int k = 0; k < 4; k++) {
            int a = i + N[k][0], b = j + N[k][1];
            if (a < 0 || a >= FW || b < 0 || b >= FD || reach[b * FW + a]) continue;
            if (GameBlocked(a + 0.5f - WORLD_W / 2, b + 0.5f - WORLD_D / 2, PLAYER_R)) continue;
            reach[b * FW + a] = 1;
            stack[top++] = b * FW + a;
        }
    }
    free(stack);
}

static int SelfTest(void) {
    GameInit(1);
    for (int i = 0; i < NUM_QUESTS; i++) {
        CHECK(RHYMES[i] && RHYMES[i][0], "%s has no rhyme", G.npcs[i].name);
        int lines = 1;
        for (const char *p = RHYMES[i]; *p; p++) lines += *p == '\n';
        CHECK(lines <= 12, "%s's rhyme is too long for the card (%d lines)", G.npcs[i].name, lines);
        CHECK(!TUNES[i] || TuneValid(TUNES[i]), "%s's tune does not read", G.npcs[i].name);
    }
    for (unsigned seed = 1; seed <= 300; seed++) {
        GameInit(seed);
        CHECK(!GameBlocked(G.player.x, G.player.z, PLAYER_R), "start position blocked");
        if (seed == 1) {
            Flood();
            for (int i = 0; i < NUM_OUT_SPOTS; i++) {
                CHECK(!GameBlocked(SPOTS[i][0], SPOTS[i][1], 1.6f), "hiding spot %d (%g, %g) is inside something", i, SPOTS[i][0], SPOTS[i][1]);
                CHECK(Reached(SPOTS[i][0], SPOTS[i][1], 2), "hiding spot %d (%g, %g) cannot be walked to", i, SPOTS[i][0], SPOTS[i][1]);
            }
            for (int i = 0; i < NUM_QUESTS; i++)
                CHECK(Reached(G.npcs[i].x, G.npcs[i].z, NPC_REACH - 2), "%s cannot be walked to", G.npcs[i].name);
            /* every building: its door can be walked up to, and inside, the object's place and the way out are clear */
            for (int i = 0; i < NUM_BUILDINGS; i++) {
                const Building *b = &BUILDINGS[i];
                CHECK(Reached(b->doorX + sinf(b->face) * 2.2f, b->doorZ + cosf(b->face) * 2.2f, 1.5f), "the door of building %d cannot be walked to", i);
                G.inside = i;
                float south = GameRoomSouth(b);
                bool ok = !GameBlocked(b->spotX, b->spotZ, 1.6f) && !GameBlocked(0, south - 3.8f, PLAYER_R);
                /* walk in from the door towards the spot in a straight L: along z, then x */
                for (float z = south - 3.8f; ok && fabsf(z - b->spotZ) > 0.3f; z += z < b->spotZ ? 0.25f : -0.25f) ok = !GameBlocked(0, z, PLAYER_R);
                for (float x = 0; ok && fabsf(x - b->spotX) > 0.3f; x += x < b->spotX ? 0.25f : -0.25f) ok = !GameBlocked(x, b->spotZ, PLAYER_R);
                for (float z = south - 3.8f; ok && z < south - PLAYER_R - 0.4f; z += 0.25f) ok = !GameBlocked(0, z, PLAYER_R);
                G.inside = -1;
                CHECK(ok, "inside building %d the object's place or the way out is blocked", i);
            }
            /* the castle: up either staircase to the roof, across to the object's place, and down the hatch again */
            for (int side = -1; side <= 1; side += 2) {
                G.inside = B_CASTLE; G.roof = false;
                G.player.x = side * 18.2f; G.player.z = 12.5f;
                CHECK(!GameBlocked(G.player.x, G.player.z, PLAYER_R), "the foot of a castle staircase is blocked");
                for (int k = 0; k < 400 && G.inside == B_CASTLE; k++) { GameMovePlayer(0, -0.1f); GameUpdate(0.01f); }
                CHECK(G.roof && G.inside < 0, "the castle stairs do not lead to the roof (stuck at z = %g)", G.player.z);
                float sx = (float)CASTLE_X + ROOF_SPOT_X, sz = (float)CASTLE_Z + ROOF_SPOT_Z;
                CHECK(!GameBlocked(sx, sz, 1.6f), "the place for an object on the roof is blocked");
                for (int k = 0; k < 400 && hypotf(G.player.x - sx, G.player.z - sz) > 1; k++) {
                    float dx = sx - G.player.x, dz = sz - G.player.z, d = hypotf(dx, dz);
                    GameMovePlayer(dx / d * 0.1f, dz / d * 0.1f); GameUpdate(0.01f);
                }
                CHECK(G.roof && hypotf(G.player.x - sx, G.player.z - sz) <= 1, "the object's place on the roof cannot be walked to");
                GameMovePlayer(-500, 0); GameMovePlayer(0, 500);
                CHECK(G.roof && WorldOverRoof(G.player.x, G.player.z), "the parapet does not hold");
                G.player.x = (float)CASTLE_X + side * HATCH_X; G.player.z = (float)CASTLE_Z + HATCH_Z;
                GameUpdate(0.01f);
                CHECK(!G.roof && G.inside == B_CASTLE && GroundHeight(G.player.x, G.player.z) == STAIR_H, "the hatch does not lead back to the stairs");
                GameMovePlayer(-side * 3.0f, 0);
                CHECK(fabsf(G.player.x) > STAIR_X, "one can step off the side of the landing");
            }
            G.inside = -1; G.roof = false;
            GameInit(seed);
        }
        for (int i = 0; i < NUM_QUESTS; i++) {
            for (int j = 0; j < i; j++)
                CHECK(G.items[i].x != G.items[j].x || G.items[i].z != G.items[j].z || G.items[i].where != G.items[j].where, "seed %u: two items share a spot", seed);
            float ix, iz;
            GameItemPlace(i, &ix, &iz);
            CHECK(hypotf(ix - G.npcs[i].x, iz - G.npcs[i].z) >= ITEM_MIN_DIST, "seed %u: item %d too near owner", seed, i);
        }
        /* a wrong item is refused and scores nothing */
        GoToItem(1);
        GameAction();
        CHECK(G.player.held == 1, "pick up failed");
        CHECK(StandNear(G.npcs[0].x, G.npcs[0].z, NPC_REACH), "cannot stand near npc 0");
        GameAction();
        CHECK(G.score == 0 && G.player.held == 1 && G.npcs[0].bubble == BUBBLE_NO, "wrong item was accepted");
        GameDrop();
        CHECK(G.player.held == -1 && G.items[1].state == ITEM_GROUND, "drop failed");
        /* picking up while carrying swaps: never two items at once */
        GoToItem(2);
        GameAction();
        float ox = G.items[3].x, oz = G.items[3].z;
        int ow = G.items[3].where;
        GoToItem(3);
        GameAction();
        CHECK(G.player.held == 3 && G.items[2].state == ITEM_GROUND && G.items[2].x == ox && G.items[2].z == oz && G.items[2].where == ow, "swap failed");
        GameDrop();
        /* full play-through */
        for (int i = 0; i < NUM_QUESTS; i++) {
            GoToItem(i);
            Target t = GameFindTarget();
            CHECK(t.type == TARGET_ITEM && t.index == i, "seed %u: item %d not targetable", seed, i);
            GameAction();
            CHECK(G.player.held == i, "seed %u: could not pick up %d", seed, i);
            CHECK(StandNear(G.npcs[i].x, G.npcs[i].z, NPC_REACH), "no free ground near %s", G.npcs[i].name);
            t = GameFindTarget();
            CHECK(t.type == TARGET_NPC && t.index == i, "seed %u: %s not targetable", seed, G.npcs[i].name);
            GameAction();
            CHECK(G.score == i + 1 && G.player.held == -1 && G.npcs[i].done && G.rhyme == i, "seed %u: delivery %d failed", seed, i);
            CHECK(G.won == (i == NUM_QUESTS - 1), "win flag wrong after %d", i + 1);
        }
    }
    printf("selftest OK: 300 shuffles, %d solids, %d trees on the map\n", NUM_SOLIDS, NUM_TREES);
    return 0;
}

/* ---------- headless test of two players: ./rhyme --nettest host, and beside it ./rhyme --nettest join ----------
   Two programs on this machine play a short scripted game with each other over the real wire. */

static double testNow = 0;
static void TestStep(void) {
    NetNap(5);
    testNow += 0.005;
    MultiUpdate(0.005f, testNow);
    GameUpdate(0.005f);
}
/* keep the two machines talking until something is so, or ten seconds have gone by */
#define UNTIL(cond, ...) do { double t0_ = testNow; while (!(cond) && testNow - t0_ < 10) TestStep(); CHECK(cond, __VA_ARGS__); } while (0)

static int NetTestHost(void) {
    GameInit(5);
    CHECK(MultiCreate(), "host: could not open the port (is a game being hosted on this machine?)");
    GoToItem(7);
    GameAction();
    CHECK(G.player.held == 7, "host: pick up failed");
    UNTIL(G.other.here, "host: nobody joined");
    UNTIL(G.heard == 4, "host: did not hear of the guest's delivery");
    CHECK(G.npcs[4].done && G.npcs[4].by == 2 && G.scores[1] == 1 && G.score == 1 && G.other.held == -1, "host: the guest's delivery was not scored to them");
    CHECK(G.player.held == 7, "host: the guest took what the host was carrying");
    GoToItem(2);
    GameAction();
    CHECK(G.player.held == 2 && StandNear(G.npcs[2].x, G.npcs[2].z, NPC_REACH), "host: could not carry item 2 to its owner");
    GameAction();
    CHECK(G.rhyme == 2 && G.scores[0] == 1 && G.score == 2, "host: own delivery failed");
    UNTIL(G.other.held == 10, "host: the guest did not pick up item 10");
    UNTIL(!G.other.here, "host: the guest did not leave");
    CHECK(G.items[10].state == ITEM_GROUND && G.other.held == -1, "host: what the guest carried did not stay behind");
    CHECK(G.items[9].state == ITEM_GROUND && G.items[9].where == -1 && hypotf(G.items[9].x - 20, G.items[9].z - 60) < 0.01f, "host: the guest's dropped item is not where they dropped it");
    CHECK(MultiStatus() == MULTI_HOSTING, "host: stopped hosting when the guest left");
    MultiLeave();
    printf("nettest host OK\n");
    return 0;
}

static int NetTestJoin(void) {
    GameInit(1);
    /* the host announces itself on the network; where the network carries that, join by what was heard */
    char address[48] = "127.0.0.1";
    NetLook(true);
    for (int k = 0; k < 500 && NetFound() == 0; k++) { NetNap(5); testNow += 0.005; NetPoll(testNow); }
    if (NetFound() > 0) snprintf(address, sizeof(address), "%s", NetFoundAddress(0));
    printf("nettest join: %s\n", NetFound() > 0 ? TextFormat("heard \"%s\" announce itself at %s", NetFoundName(0), address) : "no announcement heard, joining 127.0.0.1");
    NetLook(false);
    for (int tries = 0; tries < 40 && MultiStatus() != MULTI_JOINED; tries++) {     /* the host may still be starting up */
        MultiJoin(address);
        for (int k = 0; k < 50 && MultiStatus() == MULTI_JOINING; k++) TestStep();
    }
    CHECK(MultiStatus() == MULTI_JOINED && G.fresh && SEAT == 1, "guest: could not join");
    UNTIL(G.other.here && G.other.held == 7 && G.items[7].state == ITEM_HELD, "guest: does not see what the host carries");
    CHECK(G.player.x == GameStartX() && G.player.held == -1 && G.score == 0, "guest: did not start afresh");
    /* asking for what the host already holds gets nothing */
    MultiAsk(ASK_USE, (Target){ TARGET_ITEM, 7 });
    CHECK(MultiBusy(), "guest: asking is not waited for");
    UNTIL(!MultiBusy(), "guest: the host did not answer");
    CHECK(G.player.held == -1 && G.other.held == 7, "guest: was given what the host carries");
    /* fetch item 4 and take it to its owner */
    GoToItem(4);
    Target t = GameFindTarget();
    CHECK(t.type == TARGET_ITEM && t.index == 4, "guest: item 4 not targetable");
    MultiAsk(ASK_USE, t);
    UNTIL(!MultiBusy() && G.player.held == 4, "guest: could not pick up item 4");
    CHECK(G.items[4].state == ITEM_HELD, "guest: item 4 is carried and yet lies about");
    CHECK(StandNear(G.npcs[4].x, G.npcs[4].z, NPC_REACH), "guest: cannot stand near npc 4");
    t = GameFindTarget();
    CHECK(t.type == TARGET_NPC && t.index == 4, "guest: npc 4 not targetable");
    MultiAsk(ASK_USE, t);
    UNTIL(G.rhyme == 4, "guest: delivery did not bring up the rhyme");
    CHECK(G.npcs[4].done && G.scores[1] == 1 && G.player.held == -1 && G.npcs[4].bubble == BUBBLE_THANKS, "guest: delivery not scored");
    UNTIL(G.heard == 2, "guest: did not hear of the host's delivery");
    CHECK(G.scores[0] == 1 && G.score == 2 && G.npcs[2].done && G.items[2].state == ITEM_DELIVERED, "guest: the host's delivery is not in the score");
    /* pick up item 9, carry it off and put it down */
    GoToItem(9);
    MultiAsk(ASK_USE, GameFindTarget());
    UNTIL(G.player.held == 9, "guest: could not pick up item 9");
    G.inside = -1; G.roof = false; G.player.x = 20; G.player.z = 60;
    MultiAsk(ASK_DROP, (Target){ TARGET_NONE, -1 });
    UNTIL(G.player.held == -1 && G.items[9].state == ITEM_GROUND, "guest: could not drop item 9");
    CHECK(G.items[9].where == -1 && hypotf(G.items[9].x - 20, G.items[9].z - 60) < 0.01f, "guest: item 9 was not dropped where the guest stands");
    /* and walk out carrying item 10: the host must find it lying where the guest was */
    GoToItem(10);
    MultiAsk(ASK_USE, GameFindTarget());
    UNTIL(G.player.held == 10, "guest: could not pick up item 10");
    MultiLeave();
    printf("nettest join OK\n");
    return 0;
}

/* make sure the GPU has really finished, by reading a pixel back */
static void glFinishCompat(void) {
    unsigned char *px = rlReadScreenPixels(1, 1);
    RL_FREE(px);
}

/* The goose's honk, made from scratch: a nasal two-note "ho-onk" built from a few harmonics. */
static Sound MakeHonk(void) {
    const int rate = 22050, n = (int)(rate * 0.46f);
    short *pcm = malloc(sizeof(short) * n);
    float phase = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / rate, f, env;
        if (t < 0.15f) { f = 520 - 260 * t; env = fminf(1, t / 0.012f) * (1 - 0.5f * t / 0.15f); }                /* "ho" */
        else { float u = (t - 0.15f) / 0.31f; f = 610 - 230 * u; env = fminf(1, (t - 0.15f) / 0.015f) * (1 - u) * (1 - u * 0.3f); }   /* "onk" */
        phase += 2 * PI * f / rate;
        static const float H[7] = { 0.45f, 1.0f, 0.85f, 0.55f, 0.3f, 0.2f, 0.12f };
        float s = 0;
        for (int k = 0; k < 7; k++) s += H[k] * sinf(phase * (k + 1));
        s *= 1 + 0.25f * sinf(2 * PI * 55 * t);                                                                  /* a rasp */
        pcm[i] = (short)(s / 3.6f * env * 30000);
    }
    Wave w = { .frameCount = (unsigned)n, .sampleRate = (unsigned)rate, .sampleSize = 16, .channels = 1, .data = pcm };
    Sound snd = LoadSoundFromWave(w);
    free(pcm);
    return snd;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--selftest") == 0) return SelfTest();
    if (argc > 2 && strcmp(argv[1], "--nettest") == 0) return strcmp(argv[2], "host") == 0 ? NetTestHost() : NetTestJoin();
    /* --dump dir: write the generated scene's parts to text files, for checking against a reference */
    if (argc > 2 && strcmp(argv[1], "--dump") == 0) { SceneGenerate(argv[2]); return 0; }
    /* --wav who out.wav: play a character's tune (0-17) into a file */
    if (argc > 3 && strcmp(argv[1], "--wav") == 0) {
        char *end;
        long who = strtol(argv[2], &end, 10);
        const Note *tune = *end == 0 && who >= 0 && who < NUM_QUESTS ? TUNES[who] : NULL;
        short *pcm;
        int n = TuneRender(tune, &pcm);
        if (n <= 0) { printf("no such tune\n"); return 1; }
        Wave w = { .frameCount = (unsigned)n, .sampleRate = TUNE_RATE, .sampleSize = 16, .channels = 1, .data = pcm };
        bool ok = ExportWave(w, argv[3]);
        free(pcm);
        return ok ? 0 : 1;
    }

    /* --shot out.png x z yawDeg [elevation] [dist] [map|list|win]: render one frame to a file */
    bool shot = argc > 5 && strcmp(argv[1], "--shot") == 0;
    bool startFull = !(argc > 1 && strcmp(argv[1], "--windowed") == 0);    /* the game fills the screen unless asked not to */
    bool iconMode = argc > 2 && strcmp(argv[1], "--icon") == 0;

    /* --bench [fullscreen]: time a few hundred frames at several places with no frame cap, then quit */
    bool bench = argc > 1 && strcmp(argv[1], "--bench") == 0;
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | (bench ? 0 : FLAG_VSYNC_HINT) | (iconMode ? FLAG_WINDOW_HIDDEN : 0));
    InitWindow(1280, 720, "Rhyme Roundup");
    /* Pacing: VSync alone when the screen runs at an ordinary rate, since raylib's own limiter spins
       the processor for part of every frame and, at a rate that is not 60, fights the screen. Faster
       screens (120 Hz and up) are held to 60. */
    int hz = GetMonitorRefreshRate(GetCurrentMonitor());
    bool vsyncPaces = !bench && hz >= 50 && hz <= 90;
    SetTargetFPS(bench || vsyncPaces ? 0 : 60);
    SetExitKey(KEY_NULL);                  /* Esc does nothing; close the window (or Cmd+Q) to quit */
    RenderInit();
    BuildIcons();
    if (iconMode) { ExportAppIcon(argv[2]); CloseWindow(); return 0; }
    GameInit(shot ? 7u : (unsigned)time(NULL));
    RenderLoadScene();

    if (shot) {
        G.player.x = (float)atof(argv[3]);
        G.player.z = (float)atof(argv[4]);
        G.player.facing = PI - (float)atof(argv[5]) * DEG2RAD;
        if (argc > 6) camElev = (float)atof(argv[6]);
        if (argc > 7) camDist = (float)atof(argv[7]);
        const char *mode = argc > 8 ? argv[8] : "";
        if (strncmp(mode, "fly", 3) == 0) G.intro = atoi(mode + 3) / 100.0f;      /* fly40: 40% of the way through the opening flight */
        if (strcmp(mode, "roof") == 0) G.roof = true;                   /* x and z are a place on the castle roof */
        if (strncmp(mode, "in", 2) == 0) G.inside = atoi(mode + 2);     /* in3: x and z are then room coordinates of building 3 */
        if (strcmp(mode, "title") == 0) { at = AT_TITLE; G.intro = 0; }
        if (strcmp(mode, "join") == 0) { at = AT_JOIN; G.intro = 0; }
        if (strncmp(mode, "two", 3) == 0) {                             /* a friend beside the player; two1: seen from the friend's machine */
            SEAT = atoi(mode + 3);
            G.other = (Other){ .here = true, .x = G.player.x + 3.5f, .z = G.player.z - 2, .facing = G.player.facing + 0.6f, .held = 5, .place = -1 };
            G.items[5].state = ITEM_HELD;
            G.scores[SEAT] = 2; G.scores[1 - SEAT] = 1; G.score = 3;
            Toast("Your friend returned the pumpkin to Peter");
        }
        showMap = strcmp(mode, "map") == 0;
        showList = strcmp(mode, "list") == 0;
        confirmRestart = strcmp(mode, "confirm") == 0;
        if (strcmp(mode, "talk") == 0) GameAction();
        if (strncmp(mode, "rhyme", 5) == 0) { card = atoi(mode + 5); cardTime = 2; }   /* rhyme4: the Old Woman's rhyme card */
        if (strcmp(mode, "carry") == 0) { G.items[14].state = ITEM_HELD; G.player.held = 14; GameAction(); }
        GameUpdate(0.5f);
        if (strcmp(mode, "full") == 0) { ToggleFull(); for (int i = 0; i < 20; i++) RenderFrame(-1); }   /* picture of the fullscreen layout */
        for (int i = 0; i < 4; i++) RenderFrame(-1);
        Image img = LoadImageFromScreen();
        ExportImage(img, argv[2]);
        UnloadImage(img);
        CloseWindow();
        return 0;
    }

    if (bench) {
        static const float AT[5][3] = { { 0, 144, 0 }, { 0, 20, 0 }, { 180, 40, 10 }, { -150, -20, -90 }, { 0, -90, 180 } };
        if (argc > 2) { ToggleFull(); for (int i = 0; i < 20; i++) RenderFrame(-1); }
        int vw, vh;
        RenderFrame(-1);
        RenderViewSize(&vw, &vh);
        printf("window %dx%d, screen %dx%d, 3D drawn at %dx%d\n", GetScreenWidth(), GetScreenHeight(), GetRenderWidth(), GetRenderHeight(), vw, vh);
        for (int k = 0; k < 5; k++) {
            G.player.x = AT[k][0]; G.player.z = AT[k][1]; G.player.facing = PI - AT[k][2] * DEG2RAD;
            for (int i = 0; i < 10; i++) RenderFrame(-1);
            rlDrawRenderBatchActive(); glFinishCompat();
            double t0 = GetTime();
            for (int i = 0; i < 200; i++) RenderFrame(-1);
            glFinishCompat();
            double ms = (GetTime() - t0) * 1000 / 200;
            int chunks, of, tris;
            RenderStats(&chunks, &of, &tris);
            printf("at (%4.0f, %4.0f): %.2f ms per frame, %.0f fps, %d of %d chunks, %d valley triangles\n", AT[k][0], AT[k][1], ms, 1000 / ms, chunks, of, tris);
        }
        /* and the view turning once round the player where the trees stand thickest: scenery fades in and out */
        int thick = 0, most = -1;
        for (int i = 0; i < NUM_TREES; i++) {
            int n = 0;
            for (int j = 0; j < NUM_TREES; j++) n += hypotf(TREES[i].x - TREES[j].x, TREES[i].z - TREES[j].z) < 18;
            if (n > most) { most = n; thick = i; }
        }
        G.player.x = TREES[thick].x + 4; G.player.z = TREES[thick].z; G.player.facing = PI;
        double sum = 0, worst = 0;
        int fadedMost = 0;
        for (int a = 0; a < 72; a++) {
            lookYaw = a * 5 * DEG2RAD;
            for (int i = 0; i < 3; i++) RenderFrame(-1);
            rlDrawRenderBatchActive(); glFinishCompat();
            double t0 = GetTime();
            for (int i = 0; i < 20; i++) RenderFrame(-1);
            glFinishCompat();
            double ms = (GetTime() - t0) * 1000 / 20;
            sum += ms;
            if (ms > worst) worst = ms;
            if (RenderFading() > fadedMost) fadedMost = RenderFading();
        }
        printf("turning among %d trees at (%4.0f, %4.0f): %.2f ms per frame, worst %.2f ms (%.0f fps), up to %d objects fading\n",
               most, G.player.x, G.player.z, sum / 72, worst, 1000 / worst, fadedMost);
        CloseWindow();
        return 0;
    }
    if (startFull) ToggleFull();
    InitAudioDevice();
    honk = MakeHonk();
    ToTitle("");
    int frames = 0;
    double since = GetTime();
    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;
        if (vsyncPaces && ++frames == 240) {       /* VSync switched off by the driver? then limit it ourselves */
            if (frames / (GetTime() - since) > hz * 1.3) { SetTargetFPS(hz); vsyncPaces = false; }
            frames = 0; since = GetTime();
        }
        MultiUpdate(dt, GetTime());                /* hear the other machine first: it may change everything */
        MultiState multi = MultiStatus();
        if (multi == MULTI_LOST) {
            if (at == AT_PLAY) ToTitle("The game you joined has ended.");
            else { snprintf(note, sizeof(note), "Could not reach a game at %s.", joinTo); MultiLeave(); joinTo[0] = 0; }
        } else if (multi == MULTI_JOINED && at != AT_PLAY) EnterPlay();
        if (at != AT_PLAY) { MenuInput(); RenderFrame(dt); continue; }

        if (G.fresh) { G.fresh = false; ResetView(); }     /* the host has dealt a new game */
        if (G.other.here != otherWas) {
            otherWas = G.other.here;
            Toast(otherWas ? "A friend has joined your game" : "Your friend has left the game");
        }
        if (G.heard >= 0) { Toast(TextFormat("Your friend returned the %s to %s", ITEM_NAMES[G.heard], G.npcs[G.heard].name)); G.heard = -1; }
        if (toastTime > 0) toastTime -= dt;
        HandleInput(dt);
        if (at != AT_PLAY) continue;               /* left for the title screen */
        /* alone, the game waits while a rhyme or a question is up; shared, the valley cannot stop for one player */
        if (SEAT == 1 || G.other.here || (!confirmRestart && card < 0)) GameUpdate(dt);
        if (G.honk) { PlaySound(honk); G.honk = false; }
        if (G.rhyme >= 0) { OpenCard(G.rhyme); G.rhyme = -1; }
        RenderFrame(dt);
    }
    MultiLeave();
    for (int i = 0; i < NUM_QUESTS; i++) UnloadRenderTexture(icons[i]);
    for (int i = 0; i < NUM_QUESTS; i++) if (tuneMade[i]) UnloadSound(tunes[i]);
    UnloadSound(honk);
    CloseAudioDevice();
    RenderUnload();
    CloseWindow();
    return 0;
}
