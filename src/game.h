#ifndef GAME_H
#define GAME_H

#include "raylib.h"
#include "note.h"
#include <stdbool.h>

#define NUM_QUESTS    18
#define NUM_BUILDINGS 10                            /* buildings you can walk into */
#define NUM_OUT_SPOTS 27                            /* hiding places outdoors */
#define NUM_SPOTS     (NUM_OUT_SPOTS + NUM_BUILDINGS + 1)   /* plus one inside every building, and one on the castle roof */
#define WHERE_ROOF    NUM_BUILDINGS                 /* an item's "where" when it lies on the castle roof */

/* The valley is a 7 x 5 grid of 60-unit "screens" (A-G west to east, 1-5 north to south),
   centred on the origin. People are about 3.4 units tall. */
#define CELL          60.0f
#define WORLD_W       420.0f
#define WORLD_D       300.0f
#define ACTOR_SCALE   2.0f          /* characters and items are modelled 1.7 units tall */
#define PLAYER_R      1.2f
#define ITEM_REACH    5.2f
#define NPC_REACH     8.4f
#define ITEM_MIN_DIST 40.0f         /* a lost item never starts closer than this to its owner */

typedef enum {
    ITEM_BOWL, ITEM_TART, ITEM_LADDER, ITEM_PAIL, ITEM_POT, ITEM_PUMPKIN,
    ITEM_WATERCAN, ITEM_SHEEP, ITEM_HORN, ITEM_BONE, ITEM_SPOON, ITEM_PIE,
    ITEM_COIN, ITEM_CANDLE, ITEM_FIDDLE, ITEM_BREAD, ITEM_LANTERN, ITEM_ROD
} ItemId;

typedef enum { KIND_PERSON, KIND_EGG, KIND_CAT, KIND_PAIR } NpcKind;
typedef enum { HAT_NONE, HAT_CROWN, HAT_BONNET, HAT_CAP, HAT_NIGHTCAP, HAT_STRAW, HAT_TOP } Hat;
typedef enum { BUBBLE_NONE, BUBBLE_WANT, BUBBLE_NO, BUBBLE_THANKS } Bubble;
typedef enum { ITEM_GROUND, ITEM_HELD, ITEM_DELIVERED } ItemState;
typedef enum { TARGET_NONE, TARGET_ITEM, TARGET_NPC } TargetType;

typedef struct {
    const char *name;
    float x, z;
    float yOff;          /* height above the ground (Humpty sits on the fence) */
    Color body, accent;
    Hat hat;
    bool dress;
    float scale;
    NpcKind kind;
    /* runtime */
    bool done;
    int by;              /* who brought their thing back: that player's seat + 1, or 0 while it is still lost */
    Bubble bubble;
    float bubbleTimer;
} Npc;

typedef struct { float x, z; ItemState state; int where; } Item;   /* where: -1 outdoors, WHERE_ROOF, else the building it lies in */
typedef struct { float x, z, facing, tx, tz, wait, phase, cool; } Goose;
typedef struct { TargetType type; int index; } Target;

typedef struct {
    float x, z;
    float facing;        /* radians, 0 = +z */
    float walkPhase;
    bool moving;
    int held;            /* item index or -1 */
} Player;

/* The second player, on another machine (multi.c). Where they are drawn eases towards where they
   were last heard to be. */
typedef struct {
    bool here;
    float x, z, facing, walkPhase;
    float nx, nz, nfacing;              /* as last heard */
    bool moving;
    int held;                           /* item index or -1 */
    int place;                          /* as an item's "where": -1 outdoors, WHERE_ROOF, else the building they are in */
} Other;

typedef struct {
    Npc npcs[NUM_QUESTS];      /* npc i wants item i */
    Item items[NUM_QUESTS];
    Player player;
    Other other;
    int score;                          /* things returned, by both players together ... */
    int scores[2];                      /* ... and by each: [0] whoever hosts (or plays alone), [1] whoever joined */
    bool won;
    float time;
    int inside;                         /* building the player is in, or -1 outdoors; indoors x, z are room coordinates */
    bool roof;                          /* outdoors, but up on the castle roof */
    float doorOpen[NUM_BUILDINGS];      /* 0 shut .. 1 wide open */
    Goose goose;                        /* wanders the southern meadow */
    float intro;                        /* the opening flight: 0 at take-off .. 1 once it is over */
    bool honk;                          /* set when the player bumps into the goose; whoever plays the sound clears it */
    int rhyme;                          /* set to a character on giving them back their thing (else -1); whoever shows the rhyme clears it */
    int heard;                          /* the same when it was the other player who did; whoever tells of it clears it */
    int honks;                          /* how often the goose has been bumped into, so the other machine hears it too */
    bool fresh;                         /* set when the host's game replaces this one (on joining, or a new shuffle); whoever resets the view clears it */
} Game;

extern Game G;
extern int SEAT;                        /* 0 playing alone or hosting, 1 joined to someone else's game (which then makes the rules) */
extern unsigned GAMES;                  /* counts GameInit calls: a host's guest starts afresh when it changes */
extern const char *ITEM_NAMES[NUM_QUESTS];

/* ---------- rhymes.c: each character's verse and tune, and the music box that plays it ---------- */
#define TUNE_RATE 22050
extern const char *RHYMES[NUM_QUESTS];     /* lines split by \n, verses by a blank line */
extern const Note *TUNES[NUM_QUESTS];      /* the tune written out note by note (see note.h), or NULL */
bool TuneValid(const Note *tune);
int TuneRender(const Note *tune, short **pcm);   /* mono 16-bit at TUNE_RATE: returns the sample count, or -1 */
extern const float SPOTS[NUM_OUT_SPOTS][2];

/* ---------- world.c: the lie of the land (pure maths, no drawing) ---------- */

/* key sites (x, z) */
#define WELL_X     (-186.0)
#define WELL_Z     (-128.0)
#define CASTLE_X   0.0
#define CASTLE_Z   (-114.0)
#define YELLOW_X   (-57.0)
#define YELLOW_Z   (-70.0)
#define PUMPKIN_X  57.0
#define PUMPKIN_Z  (-70.0)
#define C4_X       (-57.0)
#define C4_Z       30.0
#define E4_X       57.0
#define E4_Z       30.0
#define SCHOOL_X   120.0
#define SCHOOL_Z   (-64.0)
#define CROOKED_X  (-178.0)
#define CROOKED_Z  (-2.0)
#define CROSS_X    0.0
#define CROSS_Z    (-25.0)
#define SHOE_X     184.0
#define SHOE_Z     (-2.0)
#define C5_X       (-60.0)
#define C5_Z       114.0
#define D5_X       (-6.0)
#define D5_Z       114.0
#define COW_X      182.0
#define COW_Z      (-126.0)
#define BIGTREE_X  (-126.0)
#define BIGTREE_Z  (-64.0)
#define WATER_Y    (-0.9)

/* The castle hall has a staircase along each side wall, up to a door on a landing; the door leads
   out of a hatch on the roof of the keep, which is a real place above the valley. */
#define STAIR_X      16.5f          /* hall: the stairs lie between this and the side wall (both sides) */
#define STAIR_FOOT_Z 11.0f
#define STAIR_TOP_Z  (-11.0f)       /* north of here is the landing */
#define STAIR_H      8.8f
#define ROOF_H       20.0f          /* roof above the castle's ground */
#define ROOF_HW      13.0f          /* the roof reaches this far either side of the castle's middle ... */
#define ROOF_Z0      (-13.0f)       /* ... and from here to ROOF_Z1 in z, measured from CASTLE_Z */
#define ROOF_Z1      1.0f
#define ROOF_WALL    0.8f           /* thickness of the parapet */
#define HATCH_X      8.0f           /* the two hatches, left and right */
#define HATCH_Z      (-7.0f)
#define ROOF_SPOT_X  0.0f           /* the place for an object up there */
#define ROOF_SPOT_Z  (-2.0f)

typedef struct { double x, z; } P2;
typedef struct { double w; int n; P2 p[44]; } WPath;           /* w: half width */
typedef struct { double x, z, r; } Excl;                       /* ground kept clear of plants */
typedef struct { float x, z, hw, hd, c, s, r; } Solid;         /* rounded box; a circle has hw = hd = 0 */
typedef struct { float x, z, size; } TreeDot;

#define MAX_SOLIDS 2400
#define MAX_TREES  700
extern WPath   WPATHS[];
extern int     NUM_WPATHS;
extern Excl   *EXCL;
extern int     NUM_EXCL;
extern Solid   SOLIDS[MAX_SOLIDS];
extern int     NUM_SOLIDS;
extern TreeDot TREES[MAX_TREES];                               /* trees inside the map, for the Tab map */
extern int     NUM_TREES;

/* A building with a door and a room. The room has its own coordinates: floor at y = 0, centred on
   the origin, door in the middle of the south wall. */
enum { B_CASTLE, B_YELLOW, B_SHED, B_PUMPKIN, B_SCHOOL, B_CROOKED, B_SHOE, B_TEAL, B_TIMBER, B_THATCH };
typedef struct {
    float doorX, doorY, doorZ;          /* outdoors: middle of the doorway at its foot */
    float face;                         /* the way the door looks out (radians, 0 = +z) */
    float doorW, doorH;
    Color doorCol;
    int leaves;                         /* 1, or 2 for a double door */
    float rw, rd;                       /* room size; a round room has rw as its diameter */
    bool round;
    float spotX, spotZ;                 /* the place for an object */
    Solid solids[32];                   /* furniture */
    int nsolids;
} Building;
extern Building BUILDINGS[NUM_BUILDINGS];

void   WorldInit(void);                                        /* idempotent */
P2     WorldCell(int col, int row, double dx, double dz);      /* centre of a screen plus an offset; row is 1-5 */
double WorldBaseH(double x, double z);
double WorldH(double x, double z);
double WorldRiverZ(double x);
double WorldEastX(double z);                                   /* middle of the river along the east edge */
double WorldWater(double x, double z);                         /* distance to the middle of the nearest river */
double WorldWestX(double z);                                   /* foot of the bank along the west edge */
double WorldBankN(double x, double z);                         /* distance past the foot of the northern bank */
double WorldBankW(double x, double z);                         /* distance past the foot of the western bank */
double WorldPathDist(double x, double z);                      /* distance to the nearest path edge, negative on a path */
double WorldPathLook(double x, double z);                      /* the same for the path as drawn, which wanders */
void   WorldPathShift(double w, double *x, double *z);         /* straight-path position -> where the path is drawn */
bool   WorldNight(float x, float z);                           /* the three screens where it is always night */
bool   WorldInside(float x, float z);                          /* where the player may walk */
void   ExclAdd(double x, double z, double r);
void   SolidCircle(double x, double z, double r);
void   SolidBox(double x, double z, double hw, double hd, double rot, double r);
void   SolidLine(double x1, double z1, double x2, double z2, double r);
void   TreeAdd(double x, double z, double size);
float  GroundHeight(float x, float z);
float  WorldRoomFloor(int building, float x, float z);         /* height of a room's floor: flat, but for the castle stairs */
float  WorldRoofY(void);                                       /* height of the castle roof */
bool   WorldOverRoof(float x, float z);                        /* is this point above the castle roof? */

/* ---------- game.c: rules ---------- */
void   GameInit(unsigned seed);
#define INTRO_SECONDS 17.0f
#define GOOSE_SIZE    1.5f          /* the goose is big enough to ride: the one you fly in on is the one that stays */
void   GameIntroPose(float u, Vector3 *pos, float *heading);  /* where the goose is at point u (0..1) of the opening flight */
void   GameEndIntro(void);
void   GameItemPlace(int i, float *x, float *z);              /* where an item is on the map (the door, if it is indoors) */
int    GamePlace(void);                                       /* where the player is, as an item's "where" */
float  GameItemY(int i);                                      /* height of the floor an item lies on */
float  GameRoomSouth(const Building *b);                      /* z of a room's south wall, where its door is */
void   GameMovePlayer(float dx, float dz);
Target GameFindTarget(void);
float  GameStartX(void);                                      /* the two players start side by side */
float  GameOtherY(void);                                      /* height of the floor the other player stands on */
bool   GameSeesOther(void);                                   /* is the other player in the same place as this one? */
void   GameAction(void);
void   GameDrop(void);
void   GameActAs(bool other, Target t);                       /* the same, for either player and a given target */
void   GameDropAs(bool other);
void   GameOtherGone(void);                                   /* the other player has left: what they carried stays behind */
void   GameUpdate(float dt);
bool   GameBlocked(float x, float z, float radius);

/* ---------- multi.c: a second player on another machine ---------- */
typedef enum {
    MULTI_ALONE,
    MULTI_HOSTING,                  /* this machine makes the rules; G.other.here says whether anyone has joined */
    MULTI_JOINING,                  /* reaching for a host, or waiting for it to say how its game stands */
    MULTI_JOINED,
    MULTI_LOST                      /* the host could not be reached, or has gone */
} MultiState;
typedef enum { ASK_USE, ASK_DROP, ASK_SKIP } Ask;
bool        MultiCreate(void);                                /* host a game; false if the port is taken */
void        MultiJoin(const char *address);
void        MultiLeave(void);
MultiState  MultiStatus(void);
void        MultiUpdate(float dt, double now);                /* once a frame: hear the other machine, tell it how things stand */
void        MultiAsk(Ask what, Target t);                     /* joined: ask the host to do something for this player */
bool        MultiBusy(void);                                  /* joined: something asked has not been answered yet */

/* ---------- draw.c: characters and items ---------- */
void DrawItemModel(int id);
void DrawActors(float t);
void DrawPlayer(void);                                         /* just the player and what they carry */

/* ---------- scene.c: builds the valley's geometry in memory (no drawing, so it also runs headless) ---------- */
/* t, three numbers to a vertex: its object's number (scenery), and where the shape it belongs to
   stands (x, z), or NO_ANCHOR */
typedef struct { float *v, *n, *t; unsigned char *c; int count, cap; } MeshBuf;
#define NO_ANCHOR 1e30f
/* A building, a tower or a tree: something that fades out as a whole when it gets between the
   camera and the player. Scenery vertices carry its number; 0 is everything that never fades. */
#define MAX_OBJ 8192
typedef struct { float lo[3], hi[3]; bool round; } SceneObj;   /* its box; round: an upright cylinder in that box (trees) */
#define NUM_CLOUDS 22
typedef struct {
    MeshBuf terrainFar, sceneryFar, grassFar;                  /* the same again with fewer triangles, for far off */
    MeshBuf terrain, scenery, grass, water, stars, cloud[NUM_CLOUDS], room[NUM_BUILDINGS];
    float cloudX[NUM_CLOUDS], cloudY[NUM_CLOUDS], cloudZ[NUM_CLOUDS], cloudV[NUM_CLOUDS];
    Vector3 smoke[3];
    SceneObj obj[MAX_OBJ];
    int numObj;                                                /* objects are numbered 1 .. numObj */
} SceneData;
extern SceneData SCENE;
void SceneGenerate(const char *dumpDir);                       /* idempotent; dumpDir (or NULL) gets check files */

/* ---------- render.c: shaders, sky, shadows and the per-frame drawing of the valley ---------- */
void  RenderInit(void);                                        /* shaders only: enough to draw items for the icons */
void  RenderLoadScene(void);                                   /* uploads the generated valley and bakes its shadows */
void  RenderUnload(void);
void  RenderLit(Vector3 viewPos, bool world);                  /* set up the lit shader; world adds fog, shadows, night */
void  RenderBeginLit(void);                                    /* immediate-mode drawing goes through the lit shader */
void  RenderEndLit(void);
void  RenderSky(Camera3D cam, float dt);                      /* dt < 0 jumps straight to day or night */
void  RenderRoom(int building);                               /* the inside of a building, and nothing else */
void  RenderWorld(float t);                                   /* baked meshes and clouds */
void  RenderProps(float t);                                   /* moving parts; call between RenderBeginLit / RenderEndLit */
bool  RenderBakeBegin(int slot);                              /* true: draw the shape now, to be recorded as a mesh */
void  RenderBakeEnd(void);
bool  RenderBaked(int slot);                                  /* draws a recorded shape; false if there is none */
void  RenderStats(int *chunks, int *of, int *tris);            /* how much of the valley the last frame drew */
int   RenderFading(void);                                    /* how many objects are faded just now */
void  RenderSetView(Camera3D cam);                            /* the camera this frame is drawn from */
bool  RenderSees(float x, float y, float z, float r);         /* could a ball of radius r there be on screen? */
void  RenderFade(Vector3 eye, float dt);                      /* works out which objects hide the player; dt < 0 fades at once */
void  RenderFaded(void);                                      /* draws those objects, see-through; after the actors */
void  RenderSilhouette(bool on);                              /* while on, what is drawn shows only where it is hidden, as a flat outline */
void  RenderViewBegin(void);                                /* around BeginMode3D .. EndMode3D: on a very large screen the 3D picture is drawn smaller and stretched */
void  RenderViewEnd(void);
void  RenderViewSize(int *w, int *h);                         /* the size the 3D picture was last drawn at */
void  RenderTranslucent(float t);                             /* smoke and the river, after everything solid */

#endif
