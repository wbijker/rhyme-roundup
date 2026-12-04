#ifndef NET_H
#define NET_H

/* net.c: the wire between two machines. One side hosts (listens on NET_PORT and announces itself
   on the local network), the other joins it by address. Messages are small typed packets that
   arrive whole and in order (TCP). Nothing here knows about the game, and nothing blocks. */

#include <stdbool.h>

#define NET_PORT    27182           /* TCP for the game, UDP for the announcements */
#define NET_MAX_MSG 2048            /* longest message body */
#define NET_FOUND   6               /* hosts remembered from their announcements */

typedef enum {
    NET_OFF,
    NET_HOSTING,                    /* listening, nobody has joined (yet, or any more) */
    NET_JOINING,                    /* reaching for a host */
    NET_LINKED,                     /* the two machines are talking */
    NET_FAILED                      /* a join that did not get through, or a host that went away */
} NetState;

bool        NetHost(void);                          /* false: the port could not be opened */
bool        NetJoin(const char *address);           /* a number like 192.168.1.20, or a machine's name */
void        NetClose(void);
void        NetPoll(double now);                    /* once a frame; now in seconds */
NetState    NetStatus(void);
bool        NetHosting(void);                       /* this side is the host, whether or not anyone has joined */
bool        NetSend(int type, const void *body, int len);
int         NetRecv(int *type, void *body, int cap);    /* the next message's length, or -1 when none is waiting */
const char *NetAddress(void);                       /* this machine's address on the network, "" if it has none */
void        NetNap(int ms);                         /* sleep; only the headless test has need of it */

/* looking for hosts on the local network (while not hosting) */
void        NetLook(bool on);
int         NetFound(void);
const char *NetFoundName(int i);
const char *NetFoundAddress(int i);

#endif
