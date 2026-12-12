/* The port's network transport for Network Play between PCs (docs/network-play.md
 * section 7, docs/mod-features/network-play-pc.md).
 *
 * It knows nothing about Carnage Heart: it moves bytes between PCs over UDP with ENet
 * (MIT, fetched by cmake/enet.cmake). The game's own network layer (PR 4) sits on top.
 *
 * What it offers:
 * - A host that listens on a UDP port (default 47100) for up to PCNET_MAX_PEERS others,
 *   or a client that connects to one by IP address or host name.
 * - Two channels: PCNET_RELIABLE (in order, resent until it arrives: what the PSP sends
 *   over PTP) and PCNET_UNRELIABLE (may be lost or late: what it sends over PDP, the
 *   battle pads).
 * - LAN discovery: a host announces itself by UDP broadcast on another port (default
 *   47101) once a second with a short game-defined payload; anyone listening there
 *   collects the announcements into a list of hosts.
 *
 * Nothing goes anywhere except to the address the player types, or to the local
 * network's broadcast address (and 127.0.0.1) for discovery. No server, no accounts.
 *
 * Without ENet (an offline build), every call fails and pcnet_available() is false. */
#ifndef PLATFORM_PCNET_H
#define PLATFORM_PCNET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PCNET_DEFAULT_PORT 47100
#define PCNET_DEFAULT_LAN_PORT 47101
/* The PSP's ad hoc group holds 6 players: the host and 5 others. */
#define PCNET_MAX_PEERS 5
/* Connections a host can hold at once: the players, plus room to answer a few more
 * with "the room is full" instead of silence. Peer numbers go up to this. */
#define PCNET_MAX_CONNECTIONS 8
/* Payload limits: a reliable message is split by ENet when needed; an unreliable one
 * should fit one UDP datagram. */
#define PCNET_MAX_MESSAGE (256 * 1024)
#define PCNET_MAX_UNRELIABLE 1200
#define PCNET_LAN_PAYLOAD 480
#define PCNET_LAN_MAX_HOSTS 16
#define PCNET_ADDRESS_MAX 64

enum { PCNET_RELIABLE = 0, PCNET_UNRELIABLE = 1, PCNET_CHANNELS = 2 };

typedef enum PcNetEventType {
    PCNET_EVENT_NONE,
    PCNET_EVENT_CONNECT,    /* `peer` connected (on a client: the host accepted us) */
    PCNET_EVENT_DISCONNECT, /* `peer` left, timed out, or (client) the connection failed */
    PCNET_EVENT_RECEIVE,    /* `data`/`size` arrived from `peer` on `channel` */
} PcNetEventType;

typedef struct PcNetEvent {
    PcNetEventType type;
    int peer;            /* 0..PCNET_MAX_CONNECTIONS-1 (a client's host is peer 0) */
    int channel;         /* PCNET_RELIABLE or PCNET_UNRELIABLE */
    const uint8_t *data; /* valid until the next pcnet_poll / pcnet_close */
    size_t size;
} PcNetEvent;

typedef struct PcNet PcNet;

/* True when this build has the transport (ENet). */
bool pcnet_available(void);
/* Why the last call failed, for the log and the F1 page. */
const char *pcnet_error(void);

/* A host listening on `port` (all network cards) for up to max_peers connections
 * (1..PCNET_MAX_CONNECTIONS). NULL if the port is taken. */
PcNet *pcnet_host(uint16_t port, int max_peers);
/* A client (no listening port) that starts connecting to `address`:`port`. The
 * connection is made in pcnet_poll: a CONNECT event when it works, a DISCONNECT when it
 * doesn't (about 5 s). NULL when the address can't be resolved. */
PcNet *pcnet_connect(const char *address, uint16_t port);
void pcnet_close(PcNet *net); /* tells the peers first (best effort) */

bool pcnet_is_host(const PcNet *net);
/* Waits up to timeout_ms (0 = just look) for the next event. False when there is none. */
bool pcnet_poll(PcNet *net, PcNetEvent *ev, uint32_t timeout_ms);
/* Sends to one peer, or to every connected peer with peer = -1. */
bool pcnet_send(PcNet *net, int peer, int channel, const void *data, size_t size);
/* Pushes queued packets out now (pcnet_poll also does). */
void pcnet_flush(PcNet *net);
void pcnet_drop(PcNet *net, int peer); /* disconnects one peer at once */
/* Disconnects one peer once what was sent to it has arrived (a refusal, a goodbye). */
void pcnet_drop_later(PcNet *net, int peer);
bool pcnet_peer_connected(const PcNet *net, int peer);
int pcnet_peer_count(const PcNet *net);
/* "a.b.c.d:port" of a peer; "" when the slot is empty. */
const char *pcnet_peer_address(const PcNet *net, int peer, char *buf, size_t size);
/* Round-trip time to a peer in milliseconds, as ENet measures it. */
uint32_t pcnet_peer_ping(const PcNet *net, int peer);

/* LAN discovery. The announcer sends `payload` once a second while
 * pcnet_lan_update runs; the listener collects what it hears. */
typedef struct PcNetLanHost {
    char address[PCNET_ADDRESS_MAX]; /* the sender's IP, without the port */
    uint16_t port;                   /* the game port it announced */
    uint8_t id[8];                   /* the announcer's own random id (one per announce) */
    uint8_t payload[PCNET_LAN_PAYLOAD];
    size_t payload_size;
    uint64_t last_heard_ms;          /* SDL_GetTicks() */
} PcNetLanHost;

typedef struct PcNetLan PcNetLan;

/* Listens on lan_port (shared with other programs on this PC) and/or announces. */
PcNetLan *pcnet_lan_open(uint16_t lan_port, bool listen);
void pcnet_lan_close(PcNetLan *lan);
/* Starts (or changes) announcing game_port with this payload; size 0 stops. */
void pcnet_lan_announce(PcNetLan *lan, uint16_t game_port, const void *payload, size_t size);
/* Sends the announcement when a second has passed and reads what arrived. Call often. */
void pcnet_lan_update(PcNetLan *lan);
/* The hosts heard in the last 3 seconds (forgets older ones). Returns the count. */
int pcnet_lan_hosts(PcNetLan *lan, PcNetLanHost *out, int max);

/* "a.b.c.d" of this PC's address on the local network, or "" if none was found:
 * what to tell a friend to type (on the same LAN or virtual LAN). */
const char *pcnet_local_address(char *buf, size_t size);

#endif
