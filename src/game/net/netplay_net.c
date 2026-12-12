/* The game's network layer on the port's transport: see netplay_net.h. Port code: the
 * ideas follow the PSP's NET:: library and room objects (docs/network-play.md), the
 * byte layouts are the port's own (PCs running this port only talk to each other). */
#include "netplay_net.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "chexa_build_id.h" /* CHEXA_BUILD_ID, made by CMake */
#include "settings.h"

/* ---- small helpers ---------------------------------------------------------------- */

typedef struct Writer {
    uint8_t *p;
    size_t size, len;
    bool ok;
} Writer;

static void w_bytes(Writer *w, const void *d, size_t n)
{
    if (!w->ok || w->len + n > w->size) {
        w->ok = false;
        return;
    }
    memcpy(w->p + w->len, d, n);
    w->len += n;
}
static void w_u8(Writer *w, unsigned v)
{
    uint8_t b = (uint8_t)v;
    w_bytes(w, &b, 1);
}
static void w_u16(Writer *w, unsigned v)
{
    uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
    w_bytes(w, b, 2);
}
static void w_u32(Writer *w, uint32_t v)
{
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    w_bytes(w, b, 4);
}
static void w_str(Writer *w, const char *s, size_t max)
{
    size_t n = strnlen(s, max - 1);
    w_u8(w, (unsigned)n);
    w_bytes(w, s, n);
}

typedef struct Reader {
    const uint8_t *p;
    size_t size, pos;
    bool ok;
} Reader;

static bool r_bytes(Reader *r, void *d, size_t n)
{
    if (!r->ok || r->pos + n > r->size) {
        r->ok = false;
        if (d)
            memset(d, 0, n);
        return false;
    }
    if (d)
        memcpy(d, r->p + r->pos, n);
    r->pos += n;
    return true;
}
static unsigned r_u8(Reader *r)
{
    uint8_t b = 0;
    r_bytes(r, &b, 1);
    return b;
}
static unsigned r_u16(Reader *r)
{
    uint8_t b[2] = {0};
    r_bytes(r, b, 2);
    return b[0] | (unsigned)b[1] << 8;
}
static uint32_t r_u32(Reader *r)
{
    uint8_t b[4] = {0};
    r_bytes(r, b, 4);
    return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}
static void r_str(Reader *r, char *out, size_t max)
{
    size_t n = r_u8(r);
    if (n >= max) {
        r->ok = false;
        n = 0;
    }
    r_bytes(r, out, n);
    out[r->ok ? n : 0] = 0;
}

static void w_user(Writer *w, const NetUser *u)
{
    w_bytes(w, u->id, NET_ID_SIZE);
    w_str(w, u->name, NET_NAME_MAX);
    w_u8(w, u->battle_save);
}
static void r_user(Reader *r, NetUser *u)
{
    r_bytes(r, u->id, NET_ID_SIZE);
    r_str(r, u->name, NET_NAME_MAX);
    u->battle_save = r_u8(r) ? 1 : 0;
}

static uint32_t fnv32(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; s++)
        h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

/* ---- rooms ------------------------------------------------------------------------ */

int netplay_room_capacity(int kind) { return kind == NET_ROOM_TEAM ? 2 : kind == NET_ROOM_MEMBER ? 6 : 1; }

const char *netplay_build_id(void) { return CHEXA_BUILD_ID; }

const char *netplay_refuse_text(int reason)
{
    switch (reason) {
    case NET_REFUSE_FULL: return "the room is full";
    case NET_REFUSE_CLOSED: return "the room isn't taking players";
    case NET_REFUSE_SPEED: return "Normal and High Speed rooms don't mix";
    case NET_REFUSE_BUILD: return "the host runs another version of the port";
    case NET_REFUSE_ROOM: return "that room is gone";
    default: return "no reason given";
    }
}

/* A room note: "CHXR", version 1, kind, speed, state, user count, number, build hash,
 * then each user's slot, id and name. */
#define ROOM_MAGIC "CHXR"

size_t netplay_room_encode(const NetRoom *room, uint8_t *out, size_t size)
{
    Writer w = {out, size, 0, true};
    w_bytes(&w, ROOM_MAGIC, 4);
    w_u8(&w, 1);
    w_u8(&w, (unsigned)room->kind);
    w_u8(&w, (unsigned)room->speed);
    w_u8(&w, (unsigned)room->state);
    w_u8(&w, (unsigned)room->user_count);
    w_u32(&w, room->number);
    w_u32(&w, fnv32(CHEXA_BUILD_ID));
    for (int i = 0; i < room->user_count; i++) {
        w_u8(&w, room->slot[i]);
        w_user(&w, &room->users[i]);
    }
    return w.ok ? w.len : 0;
}

bool netplay_room_decode(const uint8_t *in, size_t size, NetRoom *room)
{
    Reader r = {in, size, 0, true};
    char magic[4];
    SDL_zerop(room);
    if (!r_bytes(&r, magic, 4) || memcmp(magic, ROOM_MAGIC, 4) || r_u8(&r) != 1)
        return false;
    room->kind = (int)r_u8(&r);
    room->speed = (int)r_u8(&r);
    room->state = (int)r_u8(&r);
    room->user_count = (int)r_u8(&r);
    room->number = r_u32(&r);
    room->same_build = r_u32(&r) == fnv32(CHEXA_BUILD_ID);
    if (room->user_count < 1 || room->user_count > NET_MAX_USERS)
        return false;
    for (int i = 0; i < room->user_count; i++) {
        room->slot[i] = (uint8_t)r_u8(&r);
        r_user(&r, &room->users[i]);
        if (room->slot[i] >= NET_MAX_USERS)
            r.ok = false;
    }
    return r.ok && room->kind >= NET_ROOM_TEAM && room->kind <= NET_ROOM_MEMBER;
}

/* ---- the session ------------------------------------------------------------------ */

/* Control messages on the reliable channel; game messages ('M') on either. */
enum { MSG_JOIN = 'J', MSG_ACCEPT = 'A', MSG_REFUSE = 'R', MSG_ROOM = 'U', MSG_LEFT = 'L', MSG_GAME = 'M' };
#define GAME_HEADER 5 /* 'M', from, to, type (2) */

static struct {
    PcNet *net;
    PcNetLan *announce;
    bool host;
    int my_slot;
    int speed;            /* client: ours, sent with the join */
    uint32_t want_room;
    NetUser me;
    NetRoom room;
    bool slot_used[NET_MAX_USERS];
    NetUser slot_user[NET_MAX_USERS];
    int slot_peer[NET_MAX_USERS];  /* host: the transport peer of each slot */
    int peer_slot[PCNET_MAX_CONNECTIONS]; /* host: the slot of each peer, 0 = not joined */
    uint16_t lan_port, game_port;
    uint8_t buf[NET_MESSAGE_MAX + 64];
    NetEvent pending[16];          /* events made while handling one transport event */
    int pending_count, pending_next;
} g;

static PcNetLan *g_lobby;

bool netplay_active(void) { return g.net != NULL; }
bool netplay_is_host(void) { return g.net && g.host; }
int netplay_my_slot(void) { return g.net ? g.my_slot : -1; }
const NetRoom *netplay_room(void) { return &g.room; }

static void push(NetEvent ev)
{
    if (g.pending_count < (int)(sizeof g.pending / sizeof *g.pending))
        g.pending[g.pending_count++] = ev;
}

/* The room's user list from the slot table, in slot order. */
static void rebuild_room(void)
{
    g.room.user_count = 0;
    for (int s = 0; s < NET_MAX_USERS; s++)
        if (g.slot_used[s]) {
            g.room.slot[g.room.user_count] = (uint8_t)s;
            g.room.users[g.room.user_count++] = g.slot_user[s];
        }
}

static void announce(void)
{
    if (!g.announce)
        return;
    uint8_t note[PCNET_LAN_PAYLOAD];
    size_t n = netplay_room_encode(&g.room, note, sizeof note);
    if (n)
        pcnet_lan_announce(g.announce, g.game_port, note, n);
}

/* Host: tell everyone the room as it is now. */
static void send_room(void)
{
    Writer w = {g.buf, sizeof g.buf, 0, true};
    w_u8(&w, MSG_ROOM);
    w.len += netplay_room_encode(&g.room, g.buf + 1, sizeof g.buf - 1);
    if (g.room.user_count > 1)
        pcnet_send(g.net, -1, PCNET_RELIABLE, g.buf, w.len);
    announce();
}

static void reset(void)
{
    if (g.net)
        pcnet_close(g.net);
    if (g.announce)
        pcnet_lan_close(g.announce);
    memset(&g, 0, sizeof g);
    g.my_slot = -1;
}

void netplay_leave(void)
{
    if (g.net)
        SDL_Log("[netplay] leaving the session");
    reset();
}

bool netplay_host(const NetUser *me, int kind, int speed, uint16_t port, uint16_t lan_port)
{
    reset();
    /* Two connections more than the room takes, so a player too many hears "full". */
    g.net = pcnet_host(port, netplay_room_capacity(kind) + 1);
    if (!g.net)
        return false;
    g.host = true;
    g.me = *me;
    g.my_slot = 0;
    g.game_port = port;
    g.lan_port = lan_port;
    g.room.kind = kind;
    g.room.speed = speed;
    g.room.state = NET_STATE_OPEN;
    g.room.same_build = true;
    do
        g.room.number = SDL_rand_bits();
    while (g.room.number == 0);
    g.slot_used[0] = true;
    g.slot_user[0] = *me;
    rebuild_room();
    g.announce = pcnet_lan_open(lan_port, false);
    announce();
    SDL_Log("[netplay] hosting a %s room (%s), number %08x, build %s",
            kind == NET_ROOM_TEAM ? "Team Recruitment" : "Member Recruitment",
            speed == NET_SPEED_HIGH ? "High Speed" : "Normal", (unsigned)g.room.number, CHEXA_BUILD_ID);
    return true;
}

bool netplay_join(const NetUser *me, const char *address, uint16_t port, uint32_t room_number, int speed)
{
    reset();
    g.net = pcnet_connect(address, port);
    if (!g.net)
        return false;
    g.me = *me;
    g.speed = speed;
    g.want_room = room_number;
    g.game_port = port;
    return true;
}

void netplay_set_room_state(int state)
{
    if (!g.host || g.room.state == state)
        return;
    g.room.state = state;
    send_room();
}

void netplay_kick(int slot)
{
    if (!g.host || slot <= 0 || slot >= NET_MAX_USERS || !g.slot_used[slot])
        return;
    pcnet_drop(g.net, g.slot_peer[slot]);
    g.peer_slot[g.slot_peer[slot]] = 0;
    g.slot_used[slot] = false;
    rebuild_room();
    uint8_t m[2] = {MSG_LEFT, (uint8_t)slot};
    pcnet_send(g.net, -1, PCNET_RELIABLE, m, 2);
    send_room();
    push((NetEvent){.type = NET_EVENT_LEFT, .slot = slot});
}

/* Host: a client asked to join. */
static void host_join(int peer, const uint8_t *d, size_t n)
{
    Reader r = {d, n, 1, true};
    uint32_t want = r_u32(&r);
    int speed = (int)r_u8(&r);
    char build[NET_BUILD_MAX];
    NetUser u = {0};
    r_str(&r, build, sizeof build);
    r_user(&r, &u);
    int reason = NET_REFUSE_NONE, slot = -1;
    if (!r.ok || strcmp(build, CHEXA_BUILD_ID))
        reason = NET_REFUSE_BUILD;
    else if (want && want != g.room.number)
        reason = NET_REFUSE_ROOM;
    else if (speed != NET_SPEED_ANY && speed != g.room.speed)
        reason = NET_REFUSE_SPEED;
    else if (g.room.state != NET_STATE_OPEN)
        reason = NET_REFUSE_CLOSED;
    else {
        for (int s = 1; s < netplay_room_capacity(g.room.kind) && slot < 0; s++)
            if (!g.slot_used[s])
                slot = s;
        if (slot < 0)
            reason = NET_REFUSE_FULL;
    }
    if (reason) {
        uint8_t m[2] = {MSG_REFUSE, (uint8_t)reason};
        pcnet_send(g.net, peer, PCNET_RELIABLE, m, 2);
        pcnet_drop_later(g.net, peer);
        SDL_Log("[netplay] refused \"%s\": %s", u.name, netplay_refuse_text(reason));
        return;
    }
    g.slot_used[slot] = true;
    g.slot_user[slot] = u;
    g.slot_peer[slot] = peer;
    g.peer_slot[peer] = slot;
    rebuild_room();
    /* The newcomer first gets its slot and the room, then everyone the new room. */
    Writer w = {g.buf, sizeof g.buf, 0, true};
    w_u8(&w, MSG_ACCEPT);
    w_u8(&w, (unsigned)slot);
    w.len += netplay_room_encode(&g.room, g.buf + w.len, sizeof g.buf - w.len);
    pcnet_send(g.net, peer, PCNET_RELIABLE, g.buf, w.len);
    send_room();
    SDL_Log("[netplay] \"%s\" joined as player %d", u.name, slot + 1);
    push((NetEvent){.type = NET_EVENT_JOINED, .slot = slot});
}

static void host_left(int peer)
{
    int slot = g.peer_slot[peer];
    g.peer_slot[peer] = 0;
    if (slot <= 0 || !g.slot_used[slot])
        return; /* never joined (refused) */
    g.slot_used[slot] = false;
    rebuild_room();
    uint8_t m[2] = {MSG_LEFT, (uint8_t)slot};
    pcnet_send(g.net, -1, PCNET_RELIABLE, m, 2);
    send_room();
    SDL_Log("[netplay] player %d left", slot + 1);
    push((NetEvent){.type = NET_EVENT_LEFT, .slot = slot});
}

/* A game message arrived (on either side); the host passes it on when it's for others. */
static void game_message(int peer, const uint8_t *d, size_t n, bool reliable, NetEvent *out, bool *have)
{
    if (n < GAME_HEADER)
        return;
    int from = d[1], to = d[2];
    if (g.host) {
        from = g.peer_slot[peer]; /* a client can't pretend to be someone else */
        if (from <= 0)
            return;
        if (to != 0) { /* for others: pass it on with the true sender */
            uint8_t *copy = SDL_malloc(n);
            if (copy) {
                memcpy(copy, d, n);
                copy[1] = (uint8_t)from;
                int ch = reliable ? PCNET_RELIABLE : PCNET_UNRELIABLE;
                if (to == NET_TO_ALL) {
                    for (int s = 1; s < NET_MAX_USERS; s++)
                        if (g.slot_used[s] && s != from)
                            pcnet_send(g.net, g.slot_peer[s], ch, copy, n);
                } else if (to < NET_MAX_USERS && g.slot_used[to]) {
                    pcnet_send(g.net, g.slot_peer[to], ch, copy, n);
                }
                SDL_free(copy);
            }
            if (to != NET_TO_ALL)
                return;
        }
    } else if (to != NET_TO_ALL && to != g.my_slot) {
        return;
    }
    out->type = NET_EVENT_MESSAGE;
    out->slot = from;
    out->msg_type = (uint16_t)(d[3] | d[4] << 8);
    out->reliable = reliable;
    out->data = d + GAME_HEADER;
    out->size = n - GAME_HEADER;
    *have = true;
}

static void client_control(const uint8_t *d, size_t n)
{
    switch (d[0]) {
    case MSG_ACCEPT:
        if (n >= 2 && netplay_room_decode(d + 2, n - 2, &g.room)) {
            g.my_slot = d[1];
            SDL_Log("[netplay] joined as player %d", g.my_slot + 1);
            push((NetEvent){.type = NET_EVENT_JOINED, .slot = g.my_slot});
        }
        break;
    case MSG_REFUSE: {
        int reason = n >= 2 ? d[1] : NET_REFUSE_NONE;
        SDL_Log("[netplay] the host refused: %s", netplay_refuse_text(reason));
        push((NetEvent){.type = NET_EVENT_REFUSED, .reason = reason});
        break;
    }
    case MSG_ROOM:
        if (g.my_slot >= 0 && netplay_room_decode(d + 1, n - 1, &g.room))
            push((NetEvent){.type = NET_EVENT_ROOM});
        break;
    case MSG_LEFT:
        if (n >= 2 && g.my_slot >= 0)
            push((NetEvent){.type = NET_EVENT_LEFT, .slot = d[1]});
        break;
    default:
        break;
    }
}

bool netplay_send(int to_slot, uint16_t msg_type, const void *data, size_t size, bool reliable)
{
    if (!g.net || g.my_slot < 0 || size > NET_MESSAGE_MAX || to_slot == g.my_slot)
        return false;
    g.buf[0] = MSG_GAME;
    g.buf[1] = (uint8_t)g.my_slot;
    g.buf[2] = (uint8_t)to_slot;
    g.buf[3] = (uint8_t)msg_type;
    g.buf[4] = (uint8_t)(msg_type >> 8);
    if (size)
        memcpy(g.buf + GAME_HEADER, data, size);
    int ch = reliable ? PCNET_RELIABLE : PCNET_UNRELIABLE;
    if (!g.host)
        return pcnet_send(g.net, 0, ch, g.buf, GAME_HEADER + size);
    if (to_slot == NET_TO_ALL)
        return pcnet_send(g.net, -1, ch, g.buf, GAME_HEADER + size);
    if (to_slot <= 0 || to_slot >= NET_MAX_USERS || !g.slot_used[to_slot])
        return false;
    return pcnet_send(g.net, g.slot_peer[to_slot], ch, g.buf, GAME_HEADER + size);
}

bool netplay_poll(NetEvent *ev)
{
    SDL_zerop(ev);
    if (g.pending_next < g.pending_count) {
        *ev = g.pending[g.pending_next++];
        return true;
    }
    g.pending_count = g.pending_next = 0;
    if (g.announce)
        pcnet_lan_update(g.announce);
    if (!g.net)
        return false;
    PcNetEvent pe;
    while (pcnet_poll(g.net, &pe, 0)) {
        bool have = false;
        if (g.host) {
            if (pe.peer < 0 || pe.peer >= PCNET_MAX_CONNECTIONS)
                continue;
            if (pe.type == PCNET_EVENT_DISCONNECT)
                host_left(pe.peer);
            else if (pe.type == PCNET_EVENT_RECEIVE && pe.size > 0) {
                if (pe.data[0] == MSG_JOIN && pe.channel == PCNET_RELIABLE && !g.peer_slot[pe.peer])
                    host_join(pe.peer, pe.data, pe.size);
                else if (pe.data[0] == MSG_GAME)
                    game_message(pe.peer, pe.data, pe.size, pe.channel == PCNET_RELIABLE, ev, &have);
            }
        } else {
            if (pe.type == PCNET_EVENT_CONNECT) {
                Writer w = {g.buf, sizeof g.buf, 0, true};
                w_u8(&w, MSG_JOIN);
                w_u32(&w, g.want_room);
                w_u8(&w, (unsigned)g.speed);
                w_str(&w, CHEXA_BUILD_ID, NET_BUILD_MAX);
                w_user(&w, &g.me);
                pcnet_send(g.net, 0, PCNET_RELIABLE, g.buf, w.len);
            } else if (pe.type == PCNET_EVENT_DISCONNECT) {
                bool joined = g.my_slot >= 0, refused = false;
                for (int i = 0; i < g.pending_count; i++)
                    refused |= g.pending[i].type == NET_EVENT_REFUSED;
                if (!refused)
                    push((NetEvent){.type = joined ? NET_EVENT_LEFT : NET_EVENT_FAILED, .slot = 0});
                pcnet_close(g.net);
                g.net = NULL;
                g.my_slot = -1;
                break;
            } else if (pe.type == PCNET_EVENT_RECEIVE && pe.size > 0) {
                if (pe.data[0] == MSG_GAME) {
                    if (g.my_slot >= 0)
                        game_message(pe.peer, pe.data, pe.size, pe.channel == PCNET_RELIABLE, ev, &have);
                } else if (pe.channel == PCNET_RELIABLE) {
                    client_control(pe.data, pe.size);
                    if (pe.data[0] == MSG_REFUSE) {
                        pcnet_close(g.net);
                        g.net = NULL;
                        break;
                    }
                }
            }
        }
        if (have) {
            /* The message points into the transport's packet, valid until the next
             * pcnet_poll: hand it out now, the queued events after it. */
            return true;
        }
        if (g.pending_count)
            break;
    }
    if (g.pending_next < g.pending_count) {
        *ev = g.pending[g.pending_next++];
        return true;
    }
    if (g.net)
        pcnet_flush(g.net);
    return false;
}

/* ---- the lobby -------------------------------------------------------------------- */

bool netplay_lobby_open(uint16_t lan_port)
{
    netplay_lobby_close();
    g_lobby = pcnet_lan_open(lan_port, true);
    return g_lobby != NULL;
}

void netplay_lobby_close(void)
{
    if (g_lobby)
        pcnet_lan_close(g_lobby);
    g_lobby = NULL;
}

int netplay_lobby_rooms(NetRoom *out, int max, int speed)
{
    if (!g_lobby)
        return 0;
    pcnet_lan_update(g_lobby);
    PcNetLanHost hosts[PCNET_LAN_MAX_HOSTS];
    int n = pcnet_lan_hosts(g_lobby, hosts, PCNET_LAN_MAX_HOSTS), k = 0;
    for (int i = 0; i < n && k < max; i++) {
        NetRoom r;
        if (!netplay_room_decode(hosts[i].payload, hosts[i].payload_size, &r))
            continue;
        if (speed >= 0 && r.speed != speed)
            continue; /* Normal and High Speed rooms never see each other */
        SDL_strlcpy(r.address, hosts[i].address, sizeof r.address);
        r.port = hosts[i].port;
        out[k++] = r;
    }
    return k;
}

/* ---- this install's player -------------------------------------------------------- */

static int hexval(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

void netplay_local_user(NetUser *out)
{
    SDL_zerop(out);
    snprintf(out->name, sizeof out->name, "%s", g_settings.net_name[0] ? g_settings.net_name : "Player");
    bool ok = strlen(g_settings.net_id) == 2 * NET_ID_SIZE;
    for (int i = 0; ok && i < NET_ID_SIZE; i++) {
        int hi = hexval(g_settings.net_id[2 * i]), lo = hexval(g_settings.net_id[2 * i + 1]);
        ok = hi >= 0 && lo >= 0;
        out->id[i] = (uint8_t)(hi << 4 | lo);
    }
    if (!ok) { /* first time: a random id, kept from now on */
        for (int i = 0; i < NET_ID_SIZE; i++)
            out->id[i] = (uint8_t)SDL_rand_bits();
        for (int i = 0; i < NET_ID_SIZE; i++)
            snprintf(g_settings.net_id + 2 * i, 3, "%02x", out->id[i]);
        settings_save();
    }
}

/* ---- the pad packet --------------------------------------------------------------- */

size_t netplay_pad_pack(const NetPadPacket *p, uint8_t *out, size_t size)
{
    if (p->count < 1 || p->count > NET_PAD_HISTORY)
        return 0;
    Writer w = {out, size, 0, true};
    w_u32(&w, p->frame);
    w_u8(&w, p->port);
    w_u8(&w, p->count);
    w_u8(&w, p->alive);
    for (int i = 0; i < p->count; i++) {
        w_u16(&w, p->entries[i].buttons);
        w_u8(&w, (uint8_t)p->entries[i].stick_x);
        w_u8(&w, (uint8_t)p->entries[i].stick_y);
        w_u8(&w, p->entries[i].flags);
    }
    return w.ok ? w.len : 0;
}

bool netplay_pad_unpack(const uint8_t *in, size_t size, NetPadPacket *p)
{
    Reader r = {in, size, 0, true};
    SDL_zerop(p);
    p->frame = r_u32(&r);
    p->port = (uint8_t)r_u8(&r);
    p->count = (uint8_t)r_u8(&r);
    p->alive = (uint8_t)r_u8(&r);
    if (!r.ok || p->count < 1 || p->count > NET_PAD_HISTORY || p->port >= NET_MAX_USERS)
        return false;
    for (int i = 0; i < p->count; i++) {
        p->entries[i].buttons = (uint16_t)r_u16(&r);
        p->entries[i].stick_x = (int8_t)r_u8(&r);
        p->entries[i].stick_y = (int8_t)r_u8(&r);
        p->entries[i].flags = (uint8_t)r_u8(&r);
    }
    return r.ok && r.pos == size;
}
