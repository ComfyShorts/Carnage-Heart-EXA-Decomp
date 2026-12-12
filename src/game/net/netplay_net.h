/* The game's network layer for Network Play between PCs: rooms, players, messages.
 *
 * The PSP game does this with its NET:: library over ad hoc wireless (matching hello
 * notes, select / cancel target, one PTP link per client, PDP for pads): see
 * docs/network-play.md sections 2-4. This is a hand-written replacement with the same
 * ideas on the port's transport (src/platform/net/pcnet.h):
 *
 * - A room (CNetPlayRecruitRoom) has a kind (Team Recruitment: 2 players; Member
 *   Recruitment: up to 6), a speed (Normal / High Speed rooms never meet), a state
 *   (being made, recruiting, closed), the host, the members and a room number. The
 *   host announces it on the local network; clients list what they hear.
 * - A player is a NetUser: a 6-byte id made once per install (the PSP uses its MAC)
 *   and a name. Slot 0 is the host, 1..5 the others in joining order.
 * - Joining: the client sends its user and build id; the host answers with a slot and
 *   the room, or refuses with a reason (full, closed, other speed, other build).
 * - Messages are typed, reliable or not, to one slot or to all; the host passes on
 *   what one client sends another (a star, like the PSP's PTP links).
 *
 * The pad packet of the battle lockstep (controller4net.cpp) is at the end. */
#ifndef GAME_NETPLAY_NET_H
#define GAME_NETPLAY_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pcnet.h"

#define NET_MAX_USERS 6     /* the host + 5, the PSP's ad hoc group */
#define NET_NAME_MAX 33     /* 32 bytes of UTF-8 + the end */
#define NET_ID_SIZE 6
#define NET_BUILD_MAX 48
#define NET_MESSAGE_MAX (200 * 1024)
#define NET_TO_ALL 0xFF

typedef struct NetUser {
    uint8_t id[NET_ID_SIZE];
    char name[NET_NAME_MAX];
    /* The user record's +0x40 (FUN_089d0728): 1 when the player loaded Battle Data, 0
     * Story Data. The room plate shows it (bf_tra_room a / c or b / d). */
    uint8_t battle_save;
} NetUser;

enum { NET_ROOM_TEAM = 0, NET_ROOM_MEMBER = 1 };            /* room +0x18 */
enum { NET_SPEED_NORMAL = 0, NET_SPEED_HIGH = 1 };          /* room +0x1C */
/* A joining player who can enter either kind: the PSP only keeps a PSP-1000 out of
 * High Speed rooms (FUN_0898fb2c), and a PC is never one. */
#define NET_SPEED_ANY 0xFF
enum { NET_STATE_MAKING = 0, NET_STATE_OPEN = 1, NET_STATE_CLOSED = 2 }; /* room +0x34 */

typedef struct NetRoom {
    int kind, speed, state;
    uint32_t number;                 /* room +0x48: tells two rooms of one host apart */
    int user_count;                  /* the host is users[0] */
    NetUser users[NET_MAX_USERS];
    uint8_t slot[NET_MAX_USERS];     /* users[i]'s slot (they stay put when one leaves) */
    bool same_build;                 /* announced by this same port build */
    char address[PCNET_ADDRESS_MAX]; /* where to connect (LAN list) */
    uint16_t port;
} NetRoom;

/* How many players a room kind takes, the host included (FUN_089ba8a4 + 1). */
int netplay_room_capacity(int kind);

/* Why a host refused a player (the reason the PSP puts in CancelTargetWithOpt). */
enum {
    NET_REFUSE_NONE = 0,
    NET_REFUSE_FULL,       /* no free slot */
    NET_REFUSE_CLOSED,     /* the room isn't recruiting (made, or started) */
    NET_REFUSE_SPEED,      /* Normal and High Speed rooms don't mix */
    NET_REFUSE_BUILD,      /* another port build: battles would desync */
    NET_REFUSE_ROOM,       /* the room asked for isn't this host's room any more */
};
const char *netplay_refuse_text(int reason); /* for logs (the screens use the game's) */

typedef enum NetEventType {
    NET_EVENT_NONE,
    NET_EVENT_JOINED,   /* client: we're in (my_slot set); host: `slot` joined */
    NET_EVENT_REFUSED,  /* client: the host said no (`reason`), the link is closed */
    NET_EVENT_LEFT,     /* `slot` left (host or client view); client: slot 0 = host gone */
    NET_EVENT_ROOM,     /* the room changed (members, state): netplay_room() */
    NET_EVENT_MESSAGE,  /* `type` from `slot`: data / size */
    NET_EVENT_FAILED,   /* client: couldn't connect, or the link broke before joining */
} NetEventType;

typedef struct NetEvent {
    NetEventType type;
    int slot;            /* the player it is about (or the message's sender) */
    int reason;          /* NET_REFUSE_* */
    uint16_t msg_type;   /* the game's message type */
    bool reliable;
    const uint8_t *data; /* valid until the next netplay_poll */
    size_t size;
} NetEvent;

/* The build id rooms and joins compare: the git commit and the platform. */
const char *netplay_build_id(void);

/* Starts a session as host: listens on `port`, announces on `lan_port`. The room is
 * made in state NET_STATE_OPEN. False if the port is taken (pcnet_error()). */
bool netplay_host(const NetUser *me, int kind, int speed, uint16_t port, uint16_t lan_port);
/* Starts a session as client: connects and asks to join. `room_number` 0 = whatever
 * room the host has (Connect by IP address); `speed` is ours (checked by the host;
 * NET_SPEED_ANY enters either kind). */
bool netplay_join(const NetUser *me, const char *address, uint16_t port, uint32_t room_number, int speed);
/* Ends the session (tells the others). Safe to call when none is running. */
void netplay_leave(void);
bool netplay_active(void);
bool netplay_is_host(void);
int netplay_my_slot(void); /* -1 until joined */
const NetRoom *netplay_room(void);
/* Host: change the room's state (closing it stops new players; announced). */
void netplay_set_room_state(int state);
/* Host: drop a player (the PSP's DisconnectChildPort). */
void netplay_kick(int slot);

/* Reliable (in order, resent) or not; to one slot or NET_TO_ALL (everyone but us). */
bool netplay_send(int to_slot, uint16_t msg_type, const void *data, size_t size, bool reliable);
/* Runs the session: call every frame. Returns the next event, false when none. */
bool netplay_poll(NetEvent *ev);

/* The lobby: rooms heard on the local network (`lan_port`). */
bool netplay_lobby_open(uint16_t lan_port);
void netplay_lobby_close(void);
/* Rooms heard in the last 3 s, of one speed (-1 = both). Call every frame. */
int netplay_lobby_rooms(NetRoom *out, int max, int speed);

/* This install's player: the [network] name and id from settings.ini (the id is made
 * and saved the first time). battle_save is left 0: the caller sets it. */
void netplay_local_user(NetUser *out);

/* Room note encoding (the LAN announcement's payload), exposed for the test. */
size_t netplay_room_encode(const NetRoom *room, uint8_t *out, size_t size);
bool netplay_room_decode(const uint8_t *in, size_t size, NetRoom *room);

/* ---- the battle pad packet (controller4net.cpp FUN_088b19a4 / FUN_088b1908) ---- */

#define NET_PAD_HISTORY 11 /* 2 x delay + 1 with the longest delay, 5 */

typedef struct NetPadEntry {
    uint16_t buttons; /* the PSP's buttons packed as in the game: 6 + 2 + 2 bits */
    int8_t stick_x, stick_y;
    uint8_t flags;    /* the game's bits 2-3 */
} NetPadEntry;

typedef struct NetPadPacket {
    uint32_t frame;   /* the newest entry's frame; entry i is frame - (count - 1 - i) */
    uint8_t port;     /* the sender's controller port (0..5) */
    uint8_t count;    /* 1..NET_PAD_HISTORY */
    uint8_t alive;    /* the host's mask of live ports */
    NetPadEntry entries[NET_PAD_HISTORY];
} NetPadPacket;

#define NET_PAD_PACKET_SIZE (4 + 3 + NET_PAD_HISTORY * 5)
size_t netplay_pad_pack(const NetPadPacket *p, uint8_t *out, size_t size);
bool netplay_pad_unpack(const uint8_t *in, size_t size, NetPadPacket *p);

#endif
