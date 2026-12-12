/* See team_swap.h. The port's own messages; what each state answers follows
 * CNetModeMngr's use of CNet (FUN_089d7f8c) and CNetPTP (FUN_089ddd38..). */
#include "team_swap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "pcnet.h"

#define LAN_MAGIC "CHXW"
#define LAN_VERSION 1
#define SESSION 8
#define QUEUE 8

enum { M_REQUEST = 1, M_REFUSE = 2, M_ANSWER = 3, M_CANCEL = 4, M_PACKET = 5 };

typedef struct Peer {
    char name[SWAP_NAME_MAX];
    char address[PCNET_ADDRESS_MAX];
    uint16_t port;
    uint8_t session[SESSION];
} Peer;

typedef struct Packet {
    int type;
    uint8_t *data;
    size_t size;
} Packet;

struct TeamSwap {
    PcNet *host;     /* the others' requests come in here */
    PcNet *out;      /* the sender's connection to the receiver */
    PcNet *closing;  /* a finished `out`, kept until what was sent on it has arrived */
    Uint64 closing_until;
    PcNetLan *lan;
    uint16_t port;
    uint8_t session[SESSION];
    char name[SWAP_NAME_MAX];
    SwapState state;
    SwapRefusal refusal;
    bool sender;
    bool partner_left; /* the exchange's other side said goodbye (packet 2) */
    char partner[SWAP_NAME_MAX];
    uint8_t partner_session[SESSION];
    int link_peer;     /* the receiver's peer on `host`; the sender's is `out` peer 0 */
    float timer;
    Peer peers[SWAP_MAX_PEERS];
    int peer_count;
    Packet queue[QUEUE];
    int q_head, q_count;
    Packet taken;      /* handed out by swap_receive, freed at the next update */
};

static char g_error[160];

static void close_now(TeamSwap *s);

const char *swap_error(void) { return g_error; }

static void announce(TeamSwap *s)
{
    uint8_t p[PCNET_LAN_PAYLOAD];
    size_t n = 0;
    memcpy(p, LAN_MAGIC, 4);
    n = 4;
    p[n++] = LAN_VERSION;
    p[n++] = s->state != SWAP_ROOM; /* busy */
    memcpy(p + n, s->session, SESSION);
    n += SESSION;
    size_t len = strlen(s->name) + 1;
    memcpy(p + n, s->name, len);
    n += len;
    pcnet_lan_announce(s->lan, s->port, p, n);
}

TeamSwap *swap_open(const char *name, uint16_t game_port, uint16_t lan_port)
{
    g_error[0] = 0;
    if (!pcnet_available()) {
        snprintf(g_error, sizeof g_error, "this build has no network support");
        return NULL;
    }
    TeamSwap *s = SDL_calloc(1, sizeof *s);
    if (!s)
        return NULL;
    snprintf(s->name, sizeof s->name, "%s", name && name[0] ? name : "Player");
    for (int i = 0; i < SESSION; i++)
        s->session[i] = (uint8_t)SDL_rand_bits();
    /* The next free port, so that several copies on one PC can all be in the room. */
    for (int k = 0; k < SWAP_PORT_TRIES && !s->host; k++) {
        s->port = (uint16_t)(game_port + k);
        if (s->port == lan_port)
            continue; /* the LAN port is shared by everyone listening on it */
        s->host = pcnet_host(s->port, PCNET_MAX_CONNECTIONS);
    }
    if (!s->host) {
        snprintf(g_error, sizeof g_error, "no free UDP port from %u (%s)", (unsigned)game_port, pcnet_error());
        SDL_free(s);
        return NULL;
    }
    s->lan = pcnet_lan_open(lan_port, true);
    if (!s->lan) {
        snprintf(g_error, sizeof g_error, "%s", pcnet_error());
        pcnet_close(s->host);
        SDL_free(s);
        return NULL;
    }
    s->state = SWAP_ROOM;
    s->link_peer = -1;
    announce(s);
    SDL_Log("[wireless] in the matching room as \"%s\" (port %u, LAN port %u)", s->name, (unsigned)s->port,
            (unsigned)lan_port);
    return s;
}

static void queue_clear(TeamSwap *s)
{
    while (s->q_count) {
        SDL_free(s->queue[s->q_head].data);
        s->q_head = (s->q_head + 1) % QUEUE;
        s->q_count--;
    }
    SDL_free(s->taken.data);
    s->taken = (Packet){0};
}

void swap_close(TeamSwap *s)
{
    if (!s)
        return;
    queue_clear(s);
    if (s->out)
        pcnet_close(s->out);
    close_now(s);
    pcnet_close(s->host);
    pcnet_lan_close(s->lan);
    SDL_free(s);
}

SwapState swap_state(const TeamSwap *s) { return s ? s->state : SWAP_OFF; }
SwapRefusal swap_refusal(const TeamSwap *s) { return s->refusal; }
bool swap_is_sender(const TeamSwap *s) { return s->sender; }
const char *swap_partner(const TeamSwap *s) { return s->partner; }
uint16_t swap_port(const TeamSwap *s) { return s->port; }
int swap_peer_count(const TeamSwap *s) { return s ? s->peer_count : 0; }

const char *swap_peer_name(const TeamSwap *s, int i)
{
    return s && i >= 0 && i < s->peer_count ? s->peers[i].name : "";
}

static void set_state(TeamSwap *s, SwapState st)
{
    if (s->state == st)
        return;
    s->state = st;
    announce(s);
}

/* The matching room: who announced themselves lately, this PC's own copy left out. */
static void read_room(TeamSwap *s)
{
    PcNetLanHost hosts[PCNET_LAN_MAX_HOSTS];
    int n = pcnet_lan_hosts(s->lan, hosts, PCNET_LAN_MAX_HOSTS);
    s->peer_count = 0;
    for (int i = 0; i < n && s->peer_count < SWAP_MAX_PEERS; i++) {
        const uint8_t *p = hosts[i].payload;
        size_t size = hosts[i].payload_size;
        if (size < 6 + SESSION + 1 || memcmp(p, LAN_MAGIC, 4) != 0 || p[4] != LAN_VERSION)
            continue;
        if (!memcmp(p + 6, s->session, SESSION))
            continue; /* ourselves */
        Peer *pe = &s->peers[s->peer_count++];
        size_t len = size - 6 - SESSION;
        if (len >= sizeof pe->name)
            len = sizeof pe->name - 1;
        memcpy(pe->name, p + 6 + SESSION, len);
        pe->name[len] = 0;
        memcpy(pe->session, p + 6, SESSION);
        snprintf(pe->address, sizeof pe->address, "%s", hosts[i].address);
        pe->port = hosts[i].port;
    }
}

static bool in_room(const TeamSwap *s, const uint8_t *session)
{
    for (int i = 0; i < s->peer_count; i++)
        if (!memcmp(s->peers[i].session, session, SESSION))
            return true;
    return false;
}

static void send_msg(PcNet *net, int peer, const uint8_t *m, size_t n)
{
    pcnet_send(net, peer, PCNET_RELIABLE, m, n);
    pcnet_flush(net);
}

static void refuse(TeamSwap *s, int peer, SwapRefusal why)
{
    uint8_t m[2] = {M_REFUSE, (uint8_t)why};
    send_msg(s->host, peer, m, 2);
    pcnet_drop_later(s->host, peer);
}

static void close_now(TeamSwap *s)
{
    if (s->closing)
        pcnet_close(s->closing);
    s->closing = NULL;
}

static void drop_link(TeamSwap *s)
{
    if (s->out) {
        /* Gently: the goodbye (packet 2) or the cancel still has to get there. */
        close_now(s);
        pcnet_drop_later(s->out, 0);
        s->closing = s->out;
        s->closing_until = SDL_GetTicks() + 2000;
        s->out = NULL;
    }
    if (s->link_peer >= 0) {
        pcnet_drop_later(s->host, s->link_peer);
        s->link_peer = -1;
    }
    queue_clear(s);
    s->partner_left = false;
}

static void got_packet(TeamSwap *s, const uint8_t *d, size_t n)
{
    if (n < 2 || s->state != SWAP_EXCHANGE)
        return;
    if (d[1] == SWAP_PACKET_LEAVE)
        s->partner_left = true;
    if (s->q_count == QUEUE) {
        SDL_Log("[wireless] packet queue full: one dropped");
        return;
    }
    Packet *p = &s->queue[(s->q_head + s->q_count++) % QUEUE];
    p->type = d[1];
    p->size = n - 2;
    p->data = SDL_malloc(p->size ? p->size : 1);
    if (p->data && p->size)
        memcpy(p->data, d + 2, p->size);
}

/* What the receiver's side (the host) hears. */
static void host_event(TeamSwap *s, const PcNetEvent *ev)
{
    if (ev->type == PCNET_EVENT_DISCONNECT) {
        if (ev->peer != s->link_peer)
            return;
        s->link_peer = -1;
        if (s->state == SWAP_ASKED)
            set_state(s, SWAP_CANCELED); /* the sender went away while we were asked */
        else if (s->state == SWAP_EXCHANGE && !s->partner_left)
            set_state(s, SWAP_ERROR);
        return;
    }
    if (ev->type != PCNET_EVENT_RECEIVE || ev->size < 1)
        return;
    const uint8_t *d = ev->data;
    if (d[0] == M_REQUEST) {
        if (ev->size < 2 + SESSION + 1)
            return;
        if (s->state != SWAP_ROOM) {
            refuse(s, ev->peer, s->state == SWAP_EXCHANGE || s->state == SWAP_ASKED ? SWAP_REFUSE_BUSY
                                                                                    : SWAP_REFUSE_NOT_WAITING);
            return;
        }
        if (!in_room(s, d + 2)) {
            refuse(s, ev->peer, SWAP_REFUSE_NOT_REGISTERED);
            return;
        }
        size_t len = ev->size - 2 - SESSION;
        if (len >= sizeof s->partner)
            len = sizeof s->partner - 1;
        memcpy(s->partner, d + 2 + SESSION, len);
        s->partner[len] = 0;
        memcpy(s->partner_session, d + 2, SESSION);
        s->link_peer = ev->peer;
        s->sender = false;
        s->timer = SWAP_ASK_SECONDS;
        set_state(s, SWAP_ASKED);
        SDL_Log("[wireless] \"%s\" asks to send a team", s->partner);
        return;
    }
    if (ev->peer != s->link_peer)
        return;
    if (d[0] == M_CANCEL && s->state == SWAP_ASKED) {
        set_state(s, SWAP_CANCELED);
        pcnet_drop_later(s->host, s->link_peer);
        s->link_peer = -1;
    } else if (d[0] == M_PACKET) {
        got_packet(s, d, ev->size);
    }
}

/* What the sender's connection hears. */
static void out_event(TeamSwap *s, const PcNetEvent *ev)
{
    if (ev->type == PCNET_EVENT_CONNECT && s->state == SWAP_CONNECTING) {
        uint8_t m[2 + SESSION + SWAP_NAME_MAX];
        size_t len = strlen(s->name);
        m[0] = M_REQUEST;
        m[1] = LAN_VERSION;
        memcpy(m + 2, s->session, SESSION);
        memcpy(m + 2 + SESSION, s->name, len);
        send_msg(s->out, 0, m, 2 + SESSION + len);
        s->timer = SWAP_ASK_SECONDS;
        set_state(s, SWAP_CHECKING);
        return;
    }
    if (ev->type == PCNET_EVENT_DISCONNECT) {
        pcnet_close(s->out);
        s->out = NULL;
        if (s->state == SWAP_CONNECTING || s->state == SWAP_CHECKING) {
            s->refusal = SWAP_REFUSE_ERROR;
            set_state(s, SWAP_REFUSED);
        } else if (s->state == SWAP_EXCHANGE && !s->partner_left) {
            set_state(s, SWAP_ERROR);
        }
        return;
    }
    if (ev->type != PCNET_EVENT_RECEIVE || ev->size < 1)
        return;
    const uint8_t *d = ev->data;
    if (d[0] == M_REFUSE && ev->size >= 2 && s->state == SWAP_CHECKING) {
        s->refusal = d[1] <= SWAP_REFUSE_NOT_REGISTERED ? (SwapRefusal)d[1] : SWAP_REFUSE_ERROR;
        set_state(s, SWAP_REFUSED);
    } else if (d[0] == M_ANSWER && ev->size >= 2 && s->state == SWAP_CHECKING) {
        if (d[1]) {
            set_state(s, SWAP_EXCHANGE);
            SDL_Log("[wireless] \"%s\" said yes", s->partner);
        } else {
            s->refusal = SWAP_REFUSE_DECLINED;
            set_state(s, SWAP_REFUSED);
        }
    } else if (d[0] == M_PACKET) {
        got_packet(s, d, ev->size);
    }
}

void swap_update(TeamSwap *s, float dt)
{
    if (!s)
        return;
    SDL_free(s->taken.data);
    s->taken = (Packet){0};
    pcnet_lan_update(s->lan);
    read_room(s);
    PcNetEvent ev;
    while (s->host && pcnet_poll(s->host, &ev, 0))
        host_event(s, &ev);
    while (s->out && pcnet_poll(s->out, &ev, 0))
        out_event(s, &ev);
    while (s->closing && pcnet_poll(s->closing, &ev, 0))
        if (ev.type == PCNET_EVENT_DISCONNECT)
            close_now(s);
    if (s->closing && SDL_GetTicks() > s->closing_until)
        close_now(s);
    if (s->state == SWAP_CHECKING || s->state == SWAP_ASKED) {
        s->timer -= dt;
        if (s->timer <= 0.0f) {
            if (s->state == SWAP_CHECKING) { /* FUN_08969074: the sender gives up */
                uint8_t m = M_CANCEL;
                if (s->out)
                    send_msg(s->out, 0, &m, 1);
                drop_link(s);
                set_state(s, SWAP_CANCELED);
            } else { /* FUN_08969024: no answer is a no */
                swap_answer(s, false);
            }
        }
    }
}

bool swap_request(TeamSwap *s, int i)
{
    if (!s || s->state != SWAP_ROOM || i < 0 || i >= s->peer_count)
        return false;
    const Peer *p = &s->peers[i];
    s->out = pcnet_connect(p->address, p->port);
    if (!s->out) {
        s->refusal = SWAP_REFUSE_ERROR;
        set_state(s, SWAP_REFUSED);
        return false;
    }
    snprintf(s->partner, sizeof s->partner, "%s", p->name);
    memcpy(s->partner_session, p->session, SESSION);
    s->sender = true;
    s->partner_left = false;
    set_state(s, SWAP_CONNECTING);
    SDL_Log("[wireless] asking \"%s\" (%s:%u)", p->name, p->address, (unsigned)p->port);
    return true;
}

void swap_cancel(TeamSwap *s)
{
    if (!s || (s->state != SWAP_CHECKING && s->state != SWAP_CONNECTING))
        return;
    uint8_t m = M_CANCEL;
    if (s->out && s->state == SWAP_CHECKING)
        send_msg(s->out, 0, &m, 1);
    drop_link(s);
    set_state(s, SWAP_CANCELED); /* "Send request has been canceled." */
}

void swap_answer(TeamSwap *s, bool yes)
{
    if (!s || s->state != SWAP_ASKED || s->link_peer < 0)
        return;
    uint8_t m[2] = {M_ANSWER, (uint8_t)yes};
    send_msg(s->host, s->link_peer, m, 2);
    if (yes) {
        s->partner_left = false;
        set_state(s, SWAP_EXCHANGE);
    } else {
        drop_link(s);
        set_state(s, SWAP_ROOM);
    }
}

void swap_back(TeamSwap *s)
{
    if (!s || s->state == SWAP_OFF)
        return;
    drop_link(s);
    set_state(s, SWAP_ROOM);
}

void swap_leave(TeamSwap *s)
{
    if (!s)
        return;
    drop_link(s);
    s->state = SWAP_OFF;
    pcnet_lan_announce(s->lan, s->port, NULL, 0);
}

bool swap_send(TeamSwap *s, int type, const void *data, size_t size)
{
    if (!s || s->state != SWAP_EXCHANGE || size > PCNET_MAX_MESSAGE - 2)
        return false;
    uint8_t *m = SDL_malloc(size + 2);
    if (!m)
        return false;
    m[0] = M_PACKET;
    m[1] = (uint8_t)type;
    if (size)
        memcpy(m + 2, data, size);
    bool ok = s->sender ? s->out && pcnet_send(s->out, 0, PCNET_RELIABLE, m, size + 2)
                        : s->link_peer >= 0 && pcnet_send(s->host, s->link_peer, PCNET_RELIABLE, m, size + 2);
    if (ok)
        pcnet_flush(s->sender ? s->out : s->host);
    SDL_free(m);
    return ok;
}

bool swap_receive(TeamSwap *s, int *type, const uint8_t **data, size_t *size)
{
    if (!s || !s->q_count)
        return false;
    SDL_free(s->taken.data);
    s->taken = s->queue[s->q_head];
    s->q_head = (s->q_head + 1) % QUEUE;
    s->q_count--;
    *type = s->taken.type;
    *data = s->taken.data;
    *size = s->taken.size;
    return true;
}
