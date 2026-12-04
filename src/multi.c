/* Two players, each at their own machine, in the same valley.

   One machine hosts and makes the rules: where every lost thing is, who carries what, who has
   their thing back, the clock and the goose. The other joins it. Each machine walks its own player
   about and tells the other where they are, thirty times a second. The joined machine does not
   pick things up or hand them over itself: it asks the host, and sees the answer in the next
   picture of the world the host sends. So two players reaching for one thing can never both get it.

   The host's picture of the world is complete, so a player can join a game that is already under
   way, and leave it again, without the host's game stopping. */
#include "game.h"
#include "net.h"
#include <math.h>
#include <string.h>

enum { MSG_POSE = 1, MSG_ASK, MSG_WORLD };
#define WORLD_MAGIC 0x52520001u     /* changes whenever the messages do: two different versions do not mix */
#define SEND_EVERY  (1.0 / 30)

/* Every field is four bytes wide, so the structs have no gaps and are laid out alike on every
   machine the game runs on (all of them little-endian). */
typedef struct { float x, z, facing, walk; int moving, place; } PoseMsg;
typedef struct { unsigned seq; int what, type, index; PoseMsg pose; } AskMsg;
typedef struct {
    unsigned magic, game, answered;         /* game: the host's GAMES; answered: the last thing asked that is in this picture */
    PoseMsg host;
    int held[2];                            /* by seat */
    struct { float x, z; int state, where; } item[NUM_QUESTS];
    struct { int done, by, bubble; float timer; } npc[NUM_QUESTS];
    int score, scores[2], won, honks;
    float time, intro;
    float gooseX, gooseZ, gooseFacing, goosePhase, gooseWait;
} WorldMsg;

static bool hosting = false, guest = false;
static bool wasLinked = false;              /* host: someone was joined last frame */
static bool gotWorld = false;               /* guest: the host has said how its game stands */
static unsigned hostGame = 0;               /* guest: the host's game number, to notice a new shuffle */
static unsigned asked = 0, answered = 0;    /* guest: things asked of the host, and how far it has answered */
static unsigned hostAnswered = 0;           /* host: the last thing the guest asked that has been done */
static double lastSend = 0;
static float gooseX, gooseZ, gooseFacing;   /* guest: the goose as last heard; the one drawn eases towards it */

static float Turn(float from, float to, float k) {
    float d = to - from;
    while (d > PI) d -= 2 * PI;
    while (d < -PI) d += 2 * PI;
    return from + d * k;
}
static int Held(int h) { return h >= 0 && h < NUM_QUESTS ? h : -1; }
static int Place(int p) { return p >= 0 && p <= NUM_BUILDINGS ? p : -1; }

static PoseMsg MyPose(void) {
    const Player *p = &G.player;
    return (PoseMsg){ p->x, p->z, p->facing, p->walkPhase, p->moving, GamePlace() };
}

static void HearPose(const PoseMsg *m) {
    Other *o = &G.other;
    if (!isfinite(m->x) || !isfinite(m->z) || !isfinite(m->facing)) return;
    int place = Place(m->place);
    bool jump = !o->here || place != o->place || hypotf(m->x - o->x, m->z - o->z) > 12;    /* through a door: no gliding across */
    o->nx = m->x; o->nz = m->z; o->nfacing = m->facing;
    o->walkPhase = m->walk;
    o->moving = m->moving != 0;
    o->place = place;
    o->here = true;
    if (jump) { o->x = o->nx; o->z = o->nz; o->facing = o->nfacing; }
}

/* ---- the host ---- */

static void SendWorld(void) {
    WorldMsg m;
    memset(&m, 0, sizeof(m));
    m.magic = WORLD_MAGIC; m.game = GAMES; m.answered = hostAnswered;
    m.host = MyPose();
    m.held[0] = G.player.held; m.held[1] = G.other.held;
    for (int i = 0; i < NUM_QUESTS; i++) {
        m.item[i].x = G.items[i].x; m.item[i].z = G.items[i].z;
        m.item[i].state = G.items[i].state; m.item[i].where = G.items[i].where;
        m.npc[i].done = G.npcs[i].done; m.npc[i].by = G.npcs[i].by;
        m.npc[i].bubble = G.npcs[i].bubble; m.npc[i].timer = G.npcs[i].bubbleTimer;
    }
    m.score = G.score; m.scores[0] = G.scores[0]; m.scores[1] = G.scores[1];
    m.won = G.won; m.honks = G.honks;
    m.time = G.time; m.intro = G.intro;
    m.gooseX = G.goose.x; m.gooseZ = G.goose.z; m.gooseFacing = G.goose.facing;
    m.goosePhase = G.goose.phase; m.gooseWait = G.goose.wait;
    NetSend(MSG_WORLD, &m, sizeof(m));
}

static void HostUpdate(double now) {
    if (NetStatus() != NET_LINKED) {
        if (G.other.here) GameOtherGone();
        wasLinked = false;
        return;
    }
    if (!wasLinked) { wasLinked = true; hostAnswered = 0; lastSend = 0; }
    union { PoseMsg pose; AskMsg ask; unsigned char raw[NET_MAX_MSG]; } in;
    int type, n;
    while ((n = NetRecv(&type, &in, sizeof(in))) >= 0) {
        if (type == MSG_POSE && n == (int)sizeof(PoseMsg)) HearPose(&in.pose);
        else if (type == MSG_ASK && n == (int)sizeof(AskMsg)) {
            HearPose(&in.ask.pose);                         /* where they stood when they asked */
            if (in.ask.what == ASK_USE && (in.ask.type == TARGET_ITEM || in.ask.type == TARGET_NPC))
                GameActAs(true, (Target){ (TargetType)in.ask.type, in.ask.index });
            else if (in.ask.what == ASK_DROP) GameDropAs(true);
            else if (in.ask.what == ASK_SKIP && G.intro < 1) { GameEndIntro(); G.honk = true; }
            hostAnswered = in.ask.seq;
        }
    }
    if (now - lastSend >= SEND_EVERY) { lastSend = now; SendWorld(); }
}

/* ---- the guest ---- */

static void HearWorld(const WorldMsg *m) {
    if (m->magic != WORLD_MAGIC) return;
    bool fresh = !gotWorld || m->game != hostGame;
    if (fresh) {                                            /* just joined, or the host has shuffled a new game */
        GameInit(1);
        G.fresh = true;
        gotWorld = true;
        hostGame = m->game;
        asked = answered = m->answered;
        if (m->intro < 1) G.intro = m->intro;               /* the host is still flying in: ride along */
        G.goose.x = m->gooseX; G.goose.z = m->gooseZ; G.goose.facing = m->gooseFacing;
    } else if (G.intro < 1 && m->intro >= 1) { GameEndIntro(); G.honk = true; }     /* the flight was cut short */
    answered = m->answered;
    HearPose(&m->host);
    G.other.held = Held(m->held[0]);
    G.player.held = Held(m->held[1]);
    for (int i = 0; i < NUM_QUESTS; i++) {
        int state = m->item[i].state;
        G.items[i] = (Item){ m->item[i].x, m->item[i].z, state == ITEM_HELD || state == ITEM_DELIVERED ? (ItemState)state : ITEM_GROUND, Place(m->item[i].where) };
        Npc *n = &G.npcs[i];
        bool done = m->npc[i].done != 0;
        n->by = m->npc[i].by;
        if (done && !n->done && !fresh) {                   /* someone has just had their thing back */
            if (n->by == SEAT + 1) G.rhyme = i; else G.heard = i;
        }
        n->done = done;
        n->bubble = (Bubble)m->npc[i].bubble;
        n->bubbleTimer = m->npc[i].timer;
    }
    G.score = m->score; G.scores[0] = m->scores[0]; G.scores[1] = m->scores[1];
    G.won = m->won != 0;
    if (!fresh && m->honks != G.honks) G.honk = true;
    G.honks = m->honks;
    G.time = m->time;
    gooseX = m->gooseX; gooseZ = m->gooseZ; gooseFacing = m->gooseFacing;
    G.goose.phase = m->goosePhase; G.goose.wait = m->gooseWait;
}

static void GuestUpdate(double now) {
    if (NetStatus() != NET_LINKED) { G.other.here = false; return; }
    union { WorldMsg world; unsigned char raw[NET_MAX_MSG]; } in;
    int type, n;
    while ((n = NetRecv(&type, &in, sizeof(in))) >= 0)
        if (type == MSG_WORLD && n == (int)sizeof(WorldMsg)) HearWorld(&in.world);
    if (gotWorld && now - lastSend >= SEND_EVERY) {
        PoseMsg p = MyPose();
        lastSend = now;
        NetSend(MSG_POSE, &p, sizeof(p));
    }
}

void MultiAsk(Ask what, Target t) {
    if (!guest || !gotWorld || NetStatus() != NET_LINKED) return;
    AskMsg a = { ++asked, what, t.type, t.index, MyPose() };
    NetSend(MSG_ASK, &a, sizeof(a));
}
bool MultiBusy(void) { return guest && asked != answered; }

/* ---- both ---- */

bool MultiCreate(void) {
    MultiLeave();
    if (!NetHost()) return false;
    hosting = true;
    wasLinked = false;
    return true;
}

void MultiJoin(const char *address) {
    MultiLeave();
    guest = true;
    gotWorld = false;
    asked = answered = 0;
    lastSend = 0;
    SEAT = 1;
    NetJoin(address);                       /* if that fails at once, MultiStatus says so */
}

void MultiLeave(void) {
    NetClose();
    hosting = guest = false;
    SEAT = 0;
    G.other.here = false;
}

MultiState MultiStatus(void) {
    if (hosting) return MULTI_HOSTING;
    if (!guest) return MULTI_ALONE;
    NetState s = NetStatus();
    return s == NET_LINKED ? (gotWorld ? MULTI_JOINED : MULTI_JOINING) : s == NET_JOINING ? MULTI_JOINING : MULTI_LOST;
}

void MultiUpdate(float dt, double now) {
    NetPoll(now);
    if (hosting) HostUpdate(now);
    else if (guest) GuestUpdate(now);
    float k = fminf(1.0f, dt * 14.0f);      /* what is heard thirty times a second is drawn gliding */
    Other *o = &G.other;
    if (o->here) {
        o->x += (o->nx - o->x) * k;
        o->z += (o->nz - o->z) * k;
        o->facing = Turn(o->facing, o->nfacing, k);
    }
    if (guest && gotWorld && G.intro >= 1) {
        G.goose.x += (gooseX - G.goose.x) * k;
        G.goose.z += (gooseZ - G.goose.z) * k;
        G.goose.facing = Turn(G.goose.facing, gooseFacing, k);
    }
}
