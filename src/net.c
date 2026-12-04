/* The wire between two machines (see net.h). This file does not include raylib: on Windows the
   socket headers and raylib's names collide. */
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include "net.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
typedef int socklen_t_;
#define NO_SOCK INVALID_SOCKET
#define CloseSock closesocket
static bool WouldBlock(void) { int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY; }
static void NoBlock(Sock s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
typedef socklen_t socklen_t_;
#define NO_SOCK (-1)
#define CloseSock close
static bool WouldBlock(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR; }
static void NoBlock(Sock s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#endif

#define BEACON      "RHYME-ROUNDUP 1 "      /* then the host's name */
#define JOIN_WAIT   6.0                     /* seconds before a join gives up */
#define FOUND_KEEPS 3.5                     /* seconds a host stays listed after its last announcement */

static NetState state = NET_OFF;
static bool hosting = false;
static Sock listener = NO_SOCK, link_ = NO_SOCK, radio = NO_SOCK;   /* radio: announces (host) or listens for them */
static bool looking = false;
static double clockNow = 0, joinSince = 0, lastBeacon = -10;
static unsigned char in[8192], out[65536];
static int inLen = 0, outLen = 0;
static struct { char name[48], address[48]; double seen; } found[NET_FOUND];
static int numFound = 0;

static void Start(void) {
    static bool started = false;
    if (started) return;
    started = true;
#ifdef _WIN32
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
#else
    signal(SIGPIPE, SIG_IGN);               /* writing to a host that has gone must not end the program */
#endif
}

static void Shut(Sock *s) {
    if (*s != NO_SOCK) CloseSock(*s);
    *s = NO_SOCK;
}

static void Option(Sock s, int level, int name) {
    int on = 1;
    setsockopt(s, level, name, (const char *)&on, sizeof(on));
}

/* the two machines have just been joined up */
static void Linked(void) {
    Option(link_, IPPROTO_TCP, TCP_NODELAY);        /* small packets, sent at once */
    inLen = outLen = 0;
    state = NET_LINKED;
}

/* the other side has gone: a host goes back to waiting, a guest has nowhere left to be */
static void Dropped(void) {
    Shut(&link_);
    inLen = outLen = 0;
    state = hosting ? NET_HOSTING : NET_FAILED;
}

void NetClose(void) {
    Shut(&listener); Shut(&link_);
    if (hosting) Shut(&radio);
    hosting = false;
    inLen = outLen = 0;
    state = NET_OFF;
    NetLook(looking);                       /* a host's radio was announcing; go back to listening if asked to */
}

bool NetHost(void) {
    Start();
    NetClose();
    Shut(&radio);
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(NET_PORT);
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener == NO_SOCK) return false;
#ifndef _WIN32
    Option(listener, SOL_SOCKET, SO_REUSEADDR);     /* so a game can be hosted again straight after the last one */
#endif
    if (bind(listener, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(listener, 2) != 0) { Shut(&listener); NetLook(looking); return false; }
    NoBlock(listener);
    radio = socket(AF_INET, SOCK_DGRAM, 0);         /* no radio is no disaster: the address can still be typed in */
    if (radio != NO_SOCK) { Option(radio, SOL_SOCKET, SO_BROADCAST); NoBlock(radio); }
    hosting = true;
    lastBeacon = -10;
    state = NET_HOSTING;
    return true;
}

bool NetJoin(const char *address) {
    Start();
    NetClose();
    struct addrinfo hints, *res = NULL;
    char port[8];
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    snprintf(port, sizeof(port), "%d", NET_PORT);
    state = NET_FAILED;
    if (getaddrinfo(address, port, &hints, &res) != 0 || !res) return false;
    link_ = socket(AF_INET, SOCK_STREAM, 0);
    if (link_ == NO_SOCK) { freeaddrinfo(res); return false; }
    NoBlock(link_);
    int r = connect(link_, res->ai_addr, (socklen_t_)res->ai_addrlen);
    bool wait = r != 0 && WouldBlock();
    freeaddrinfo(res);
    if (r != 0 && !wait) { Shut(&link_); return false; }
    joinSince = clockNow;
    if (r == 0) Linked(); else state = NET_JOINING;
    return true;
}

void NetNap(int ms) {
#ifdef _WIN32
    Sleep(ms);
#else
    struct timeval t = { ms / 1000, (ms % 1000) * 1000 };
    select(0, NULL, NULL, NULL, &t);
#endif
}

NetState NetStatus(void) { return state; }
bool NetHosting(void) { return hosting; }

/* This machine's address as others on the network see it: the one a packet to the outside world
   would leave from. Nothing is sent; the socket is only asked which way it would go. */
const char *NetAddress(void) {
    static char text[48];
    Start();
    text[0] = 0;
    Sock s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == NO_SOCK) return text;
    struct sockaddr_in a;
    socklen_t_ n = sizeof(a);
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(9);
    static const char *TOWARDS[2] = { "192.0.2.1", "10.255.255.255" };     /* out to the world, or failing that, around the house */
    for (int k = 0; k < 2 && !text[0]; k++) {
        inet_pton(AF_INET, TOWARDS[k], &a.sin_addr);
        struct sockaddr_in me;
        if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0 && getsockname(s, (struct sockaddr *)&me, &n) == 0 && me.sin_addr.s_addr != 0)
            inet_ntop(AF_INET, &me.sin_addr, text, sizeof(text));
    }
    CloseSock(s);
    return text;
}

/* ---- finding hosts on the local network ---- */

void NetLook(bool on) {
    looking = on;
    if (hosting) return;                    /* a host's radio is busy announcing */
    if (!on) { Shut(&radio); numFound = 0; return; }
    if (radio != NO_SOCK) return;
    Start();
    radio = socket(AF_INET, SOCK_DGRAM, 0);
    if (radio == NO_SOCK) return;
    Option(radio, SOL_SOCKET, SO_REUSEADDR);        /* two games on one machine can both listen */
#ifdef SO_REUSEPORT
    Option(radio, SOL_SOCKET, SO_REUSEPORT);
#endif
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(NET_PORT);
    if (bind(radio, (struct sockaddr *)&a, sizeof(a)) != 0) { Shut(&radio); return; }
    NoBlock(radio);
}

int NetFound(void) { return numFound; }
const char *NetFoundName(int i) { return i >= 0 && i < numFound ? found[i].name : ""; }
const char *NetFoundAddress(int i) { return i >= 0 && i < numFound ? found[i].address : ""; }

static void Announce(void) {
    char text[96], name[48] = "";
    gethostname(name, sizeof(name) - 1);
    char *dot = strchr(name, '.');                  /* "anns-mac.local" reads better as "anns-mac" */
    if (dot) *dot = 0;
    int n = snprintf(text, sizeof(text), BEACON "%s", name[0] ? name : "a game");
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    a.sin_port = htons(NET_PORT);
    sendto(radio, text, n, 0, (struct sockaddr *)&a, sizeof(a));
}

static void Listen(void) {
    char text[128];
    struct sockaddr_in from;
    for (int tries = 0; tries < 16; tries++) {
        socklen_t_ fl = sizeof(from);
        int n = (int)recvfrom(radio, text, sizeof(text) - 1, 0, (struct sockaddr *)&from, &fl);
        if (n <= 0) break;
        text[n] = 0;
        if (strncmp(text, BEACON, strlen(BEACON)) != 0) continue;
        char address[48] = "";
        inet_ntop(AF_INET, &from.sin_addr, address, sizeof(address));
        int k = 0;
        while (k < numFound && strcmp(found[k].address, address) != 0) k++;
        if (k == NET_FOUND) continue;
        if (k == numFound) numFound++;
        snprintf(found[k].name, sizeof(found[k].name), "%.47s", text + strlen(BEACON));
        for (char *c = found[k].name; *c; c++) if ((unsigned char)*c < 32 || (unsigned char)*c > 126) *c = '?';   /* it is drawn on screen */
        snprintf(found[k].address, sizeof(found[k].address), "%s", address);
        found[k].seen = clockNow;
    }
    for (int k = 0; k < numFound; k++)              /* hosts that have gone quiet drop off the list */
        if (clockNow - found[k].seen > FOUND_KEEPS) { found[k] = found[--numFound]; k--; }
}

/* ---- messages: two bytes of length, one of type, then the body ---- */

static void Flush(void) {
    while (outLen > 0 && link_ != NO_SOCK) {
        int n = (int)send(link_, (const char *)out, outLen, 0);
        if (n > 0) { memmove(out, out + n, outLen - n); outLen -= n; }
        else { if (!WouldBlock()) Dropped(); break; }
    }
}

bool NetSend(int type, const void *body, int len) {
    if (state != NET_LINKED || len < 0 || len > NET_MAX_MSG) return false;
    if (outLen + len + 3 > (int)sizeof(out)) { Dropped(); return false; }      /* the other side stopped reading long ago */
    out[outLen] = (unsigned char)(len & 255);
    out[outLen + 1] = (unsigned char)(len >> 8);
    out[outLen + 2] = (unsigned char)type;
    if (len) memcpy(out + outLen + 3, body, len);
    outLen += len + 3;
    Flush();
    return state == NET_LINKED;
}

int NetRecv(int *type, void *body, int cap) {
    if (inLen < 3) return -1;
    int len = in[0] | (in[1] << 8);
    if (len > NET_MAX_MSG) { Dropped(); return -1; }                           /* not one of ours */
    if (inLen < len + 3) return -1;
    *type = in[2];
    int n = len < cap ? len : cap;
    if (n) memcpy(body, in + 3, n);
    memmove(in, in + len + 3, inLen - len - 3);
    inLen -= len + 3;
    return n;
}

void NetPoll(double now) {
    clockNow = now;
    if (radio != NO_SOCK) {
        if (!hosting) Listen();
        else if (state == NET_HOSTING && now - lastBeacon > 1.0) { Announce(); lastBeacon = now; }    /* quiet once someone has joined */
    }
    if (listener != NO_SOCK) {
        Sock s = accept(listener, NULL, NULL);
        if (s != NO_SOCK) {
            if (link_ != NO_SOCK) CloseSock(s);                                /* the game is for two */
            else { link_ = s; NoBlock(link_); Linked(); }
        }
    }
    if (state == NET_JOINING) {
        fd_set w, e;
        struct timeval none = { 0, 0 };
        FD_ZERO(&w); FD_ZERO(&e);
        FD_SET(link_, &w); FD_SET(link_, &e);
        if (select((int)link_ + 1, NULL, &w, &e, &none) > 0) {
            int err = 0;
            socklen_t_ n = sizeof(err);
            getsockopt(link_, SOL_SOCKET, SO_ERROR, (char *)&err, &n);
            if (err == 0 && FD_ISSET(link_, &w)) Linked(); else Dropped();
        } else if (now - joinSince > JOIN_WAIT) Dropped();
    }
    if (state == NET_LINKED) {
        Flush();
        while (state == NET_LINKED && inLen < (int)sizeof(in)) {
            int n = (int)recv(link_, (char *)in + inLen, (int)sizeof(in) - inLen, 0);
            if (n > 0) inLen += n;
            else { if (n == 0 || !WouldBlock()) Dropped(); break; }
        }
    }
}
