/* The port's network transport on top of ENet: see pcnet.h. */
#include "pcnet.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

static char g_error[256] = "";

const char *pcnet_error(void) { return g_error; }

#define FAIL(...) (snprintf(g_error, sizeof g_error, __VA_ARGS__))

#ifndef CHEXA_HAVE_ENET

/* A build without ENet (offline configure, or -DCHEXA_NETWORK=OFF). */
bool pcnet_available(void) { return false; }
PcNet *pcnet_host(uint16_t port, int max_peers) { FAIL("this build has no network support"); return NULL; }
PcNet *pcnet_connect(const char *address, uint16_t port) { FAIL("this build has no network support"); return NULL; }
void pcnet_close(PcNet *net) {}
bool pcnet_is_host(const PcNet *net) { return false; }
bool pcnet_poll(PcNet *net, PcNetEvent *ev, uint32_t timeout_ms) { return false; }
bool pcnet_send(PcNet *net, int peer, int channel, const void *data, size_t size) { return false; }
void pcnet_flush(PcNet *net) {}
void pcnet_drop(PcNet *net, int peer) {}
void pcnet_drop_later(PcNet *net, int peer) {}
bool pcnet_peer_connected(const PcNet *net, int peer) { return false; }
int pcnet_peer_count(const PcNet *net) { return 0; }
const char *pcnet_peer_address(const PcNet *net, int peer, char *buf, size_t size)
{
    if (size)
        buf[0] = 0;
    return buf;
}
uint32_t pcnet_peer_ping(const PcNet *net, int peer) { return 0; }
PcNetLan *pcnet_lan_open(uint16_t lan_port, bool listen) { FAIL("this build has no network support"); return NULL; }
void pcnet_lan_close(PcNetLan *lan) {}
void pcnet_lan_announce(PcNetLan *lan, uint16_t game_port, const void *payload, size_t size) {}
void pcnet_lan_update(PcNetLan *lan) {}
int pcnet_lan_hosts(PcNetLan *lan, PcNetLanHost *out, int max) { return 0; }
const char *pcnet_local_address(char *buf, size_t size)
{
    if (size)
        buf[0] = 0;
    return buf;
}

#else

#include <enet/enet.h>

/* The number a client sends with its connection request: a host refuses any other, so
 * a stray program (or an incompatible port version) can't join. 'CHX' + version 1. */
#define PCNET_MAGIC 0x43485801u

struct PcNet {
    ENetHost *host;
    bool is_host;
    ENetPacket *last; /* the packet the last RECEIVE event points into */
};

static bool g_init;

static bool init_enet(void)
{
    if (g_init)
        return true;
    if (enet_initialize() != 0) {
        FAIL("the network library couldn't start");
        return false;
    }
    g_init = true; /* enet_deinitialize is left to the OS at exit */
    return true;
}

bool pcnet_available(void) { return true; }

static PcNet *wrap(ENetHost *host, bool is_host)
{
    PcNet *net = SDL_calloc(1, sizeof *net);
    if (!net) {
        enet_host_destroy(host);
        FAIL("out of memory");
        return NULL;
    }
    net->host = host;
    net->is_host = is_host;
    return net;
}

PcNet *pcnet_host(uint16_t port, int max_peers)
{
    if (!init_enet())
        return NULL;
    if (max_peers < 1 || max_peers > PCNET_MAX_CONNECTIONS)
        max_peers = PCNET_MAX_CONNECTIONS;
    ENetAddress addr = {0};
    addr.host = ENET_HOST_ANY;
    addr.port = port;
    ENetHost *host = enet_host_create(&addr, (size_t)max_peers, PCNET_CHANNELS, 0, 0);
    if (!host) {
        FAIL("UDP port %u is in use (another program, or another copy of the game)", (unsigned)port);
        return NULL;
    }
    SDL_Log("[net] hosting on UDP port %u for up to %d connections", (unsigned)port, max_peers);
    return wrap(host, true);
}

PcNet *pcnet_connect(const char *address, uint16_t port)
{
    if (!init_enet())
        return NULL;
    ENetAddress addr = {0};
    if (!address || !*address || enet_address_set_host(&addr, address) != 0) {
        FAIL("can't find the address \"%s\"", address ? address : "");
        return NULL;
    }
    addr.port = port;
    ENetHost *host = enet_host_create(NULL, 1, PCNET_CHANNELS, 0, 0);
    if (!host) {
        FAIL("couldn't open a UDP socket");
        return NULL;
    }
    if (!enet_host_connect(host, &addr, PCNET_CHANNELS, PCNET_MAGIC)) {
        enet_host_destroy(host);
        FAIL("couldn't start connecting");
        return NULL;
    }
    SDL_Log("[net] connecting to %s port %u", address, (unsigned)port);
    return wrap(host, false);
}

void pcnet_close(PcNet *net)
{
    if (!net)
        return;
    if (net->last)
        enet_packet_destroy(net->last);
    /* A polite goodbye to everyone, pushed out at once; peers that don't hear it time
     * out on their own. */
    for (size_t i = 0; i < net->host->peerCount; i++)
        if (net->host->peers[i].state == ENET_PEER_STATE_CONNECTED)
            enet_peer_disconnect_now(&net->host->peers[i], 0);
    enet_host_flush(net->host);
    enet_host_destroy(net->host);
    SDL_free(net);
}

bool pcnet_is_host(const PcNet *net) { return net && net->is_host; }

static int peer_index(const PcNet *net, const ENetPeer *p) { return (int)(p - net->host->peers); }

static ENetPeer *peer_at(const PcNet *net, int peer)
{
    if (!net || peer < 0 || (size_t)peer >= net->host->peerCount)
        return NULL;
    return &net->host->peers[peer];
}

bool pcnet_poll(PcNet *net, PcNetEvent *ev, uint32_t timeout_ms)
{
    SDL_zerop(ev);
    if (!net)
        return false;
    if (net->last) {
        enet_packet_destroy(net->last);
        net->last = NULL;
    }
    for (;;) {
        ENetEvent e;
        int r = enet_host_service(net->host, &e, timeout_ms);
        if (r <= 0)
            return false;
        timeout_ms = 0;
        switch (e.type) {
        case ENET_EVENT_TYPE_CONNECT:
            if (net->is_host && e.data != PCNET_MAGIC) {
                SDL_Log("[net] refused a connection that isn't from this port (code %08x)", (unsigned)e.data);
                enet_peer_disconnect_now(e.peer, 0);
                continue;
            }
            e.peer->data = (void *)1; /* reported as connected */
            ev->type = PCNET_EVENT_CONNECT;
            ev->peer = peer_index(net, e.peer);
            return true;
        case ENET_EVENT_TYPE_DISCONNECT:
            /* A refused peer never got a CONNECT: no DISCONNECT for it either, except
             * on a client, where it means the connection failed. */
            if (net->is_host && !e.peer->data)
                continue;
            e.peer->data = NULL;
            ev->type = PCNET_EVENT_DISCONNECT;
            ev->peer = peer_index(net, e.peer);
            return true;
        case ENET_EVENT_TYPE_RECEIVE:
            if (!e.peer->data) { /* from a refused peer */
                enet_packet_destroy(e.packet);
                continue;
            }
            net->last = e.packet;
            ev->type = PCNET_EVENT_RECEIVE;
            ev->peer = peer_index(net, e.peer);
            ev->channel = e.channelID;
            ev->data = e.packet->data;
            ev->size = e.packet->dataLength;
            return true;
        default:
            continue;
        }
    }
}

bool pcnet_send(PcNet *net, int peer, int channel, const void *data, size_t size)
{
    if (!net || channel < 0 || channel >= PCNET_CHANNELS || size > PCNET_MAX_MESSAGE)
        return false;
    enet_uint32 flags = channel == PCNET_RELIABLE ? ENET_PACKET_FLAG_RELIABLE : 0;
    if (peer < 0) {
        if (pcnet_peer_count(net) == 0)
            return false;
        ENetPacket *p = enet_packet_create(data, size, flags);
        if (!p)
            return false;
        bool sent = false;
        for (size_t i = 0; i < net->host->peerCount; i++) {
            ENetPeer *pe = &net->host->peers[i];
            if (pe->state == ENET_PEER_STATE_CONNECTED && pe->data)
                sent |= enet_peer_send(pe, (enet_uint8)channel, p) == 0;
        }
        if (p->referenceCount == 0)
            enet_packet_destroy(p);
        return sent;
    }
    ENetPeer *pe = peer_at(net, peer);
    if (!pe || pe->state != ENET_PEER_STATE_CONNECTED || !pe->data)
        return false;
    ENetPacket *p = enet_packet_create(data, size, flags);
    if (!p)
        return false;
    if (enet_peer_send(pe, (enet_uint8)channel, p) != 0) {
        enet_packet_destroy(p);
        return false;
    }
    return true;
}

void pcnet_flush(PcNet *net)
{
    if (net)
        enet_host_flush(net->host);
}

void pcnet_drop(PcNet *net, int peer)
{
    ENetPeer *pe = peer_at(net, peer);
    if (pe && pe->state != ENET_PEER_STATE_DISCONNECTED) {
        enet_peer_disconnect_now(pe, 0);
        pe->data = NULL;
    }
}

void pcnet_drop_later(PcNet *net, int peer)
{
    ENetPeer *pe = peer_at(net, peer);
    if (pe && pe->state == ENET_PEER_STATE_CONNECTED)
        enet_peer_disconnect_later(pe, 0);
}

bool pcnet_peer_connected(const PcNet *net, int peer)
{
    const ENetPeer *pe = peer_at(net, peer);
    return pe && pe->state == ENET_PEER_STATE_CONNECTED && pe->data;
}

int pcnet_peer_count(const PcNet *net)
{
    int n = 0;
    if (net)
        for (size_t i = 0; i < net->host->peerCount; i++)
            n += pcnet_peer_connected(net, (int)i);
    return n;
}

const char *pcnet_peer_address(const PcNet *net, int peer, char *buf, size_t size)
{
    const ENetPeer *pe = peer_at(net, peer);
    if (!size)
        return buf;
    buf[0] = 0;
    if (!pe || pe->state == ENET_PEER_STATE_DISCONNECTED)
        return buf;
    char ip[PCNET_ADDRESS_MAX];
    if (enet_address_get_host_ip(&pe->address, ip, sizeof ip) != 0)
        snprintf(ip, sizeof ip, "?");
    snprintf(buf, size, "%s:%u", ip, (unsigned)pe->address.port);
    return buf;
}

uint32_t pcnet_peer_ping(const PcNet *net, int peer)
{
    const ENetPeer *pe = peer_at(net, peer);
    return pe ? pe->roundTripTime : 0;
}

/* ---- LAN discovery ---------------------------------------------------------------- */

/* An announcement: "CHXL", version 1, 0, game port (2, little end first), the
 * announcer's id (8), payload size (2), payload. */
#define LAN_MAGIC "CHXL"
#define LAN_HEADER 18
#define LAN_EXPIRE_MS 3000
#define LAN_EVERY_MS 1000

struct PcNetLan {
    ENetSocket sock;
    uint16_t lan_port;
    bool listening;
    bool announcing;
    uint8_t packet[LAN_HEADER + PCNET_LAN_PAYLOAD];
    size_t packet_size;
    uint64_t last_sent;
    PcNetLanHost hosts[PCNET_LAN_MAX_HOSTS];
    int host_count;
};

PcNetLan *pcnet_lan_open(uint16_t lan_port, bool listen)
{
    if (!init_enet())
        return NULL;
    ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL) {
        FAIL("couldn't open a UDP socket");
        return NULL;
    }
    enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1);
    enet_socket_set_option(s, ENET_SOCKOPT_BROADCAST, 1);
    ENetAddress addr = {0};
    addr.host = ENET_HOST_ANY;
    addr.port = 0;
    if (listen) {
        /* Shared: several copies of the game on one PC can all listen. */
        enet_socket_set_option(s, ENET_SOCKOPT_REUSEADDR, 1);
        addr.port = lan_port;
    }
    if (enet_socket_bind(s, &addr) != 0) {
        enet_socket_destroy(s);
        FAIL("UDP port %u can't be used for finding games", (unsigned)lan_port);
        return NULL;
    }
    PcNetLan *lan = SDL_calloc(1, sizeof *lan);
    if (!lan) {
        enet_socket_destroy(s);
        FAIL("out of memory");
        return NULL;
    }
    lan->sock = s;
    lan->lan_port = lan_port;
    lan->listening = listen;
    return lan;
}

void pcnet_lan_close(PcNetLan *lan)
{
    if (!lan)
        return;
    enet_socket_destroy(lan->sock);
    SDL_free(lan);
}

void pcnet_lan_announce(PcNetLan *lan, uint16_t game_port, const void *payload, size_t size)
{
    if (!lan)
        return;
    if (!payload || size == 0) {
        lan->announcing = false;
        return;
    }
    if (size > PCNET_LAN_PAYLOAD)
        size = PCNET_LAN_PAYLOAD;
    uint8_t *p = lan->packet;
    bool fresh = !lan->announcing;
    memcpy(p, LAN_MAGIC, 4);
    p[4] = 1;
    p[5] = 0;
    p[6] = (uint8_t)game_port;
    p[7] = (uint8_t)(game_port >> 8);
    if (fresh) /* a new id for each announcement, so a listener can tell copies apart */
        for (int i = 0; i < 8; i++)
            p[8 + i] = (uint8_t)SDL_rand_bits();
    p[16] = (uint8_t)size;
    p[17] = (uint8_t)(size >> 8);
    memcpy(p + LAN_HEADER, payload, size);
    lan->packet_size = LAN_HEADER + size;
    lan->announcing = true;
    if (fresh)
        lan->last_sent = 0; /* at once */
}

static void lan_send(PcNetLan *lan)
{
    ENetBuffer b = {0};
    b.data = lan->packet;
    b.dataLength = lan->packet_size;
    ENetAddress to = {0};
    to.port = lan->lan_port;
    to.host = ENET_HOST_BROADCAST; /* every PC on the local network */
    enet_socket_send(lan->sock, &to, &b, 1);
    enet_address_set_host_ip(&to, "127.0.0.1"); /* this PC, when broadcasts don't loop back */
    to.port = lan->lan_port;
    enet_socket_send(lan->sock, &to, &b, 1);
}

static void lan_heard(PcNetLan *lan, const ENetAddress *from, const uint8_t *p, size_t n)
{
    if (n < LAN_HEADER || memcmp(p, LAN_MAGIC, 4) != 0 || p[4] != 1)
        return;
    size_t size = (size_t)p[16] | (size_t)p[17] << 8;
    if (size > PCNET_LAN_PAYLOAD || LAN_HEADER + size > n)
        return;
    uint64_t now = SDL_GetTicks();
    PcNetLanHost *h = NULL;
    for (int i = 0; i < lan->host_count; i++)
        if (!memcmp(lan->hosts[i].id, p + 8, 8))
            h = &lan->hosts[i];
    char ip[PCNET_ADDRESS_MAX];
    if (enet_address_get_host_ip(from, ip, sizeof ip) != 0)
        return;
    if (!h) {
        if (lan->host_count == PCNET_LAN_MAX_HOSTS)
            return;
        h = &lan->hosts[lan->host_count++];
        memcpy(h->id, p + 8, 8);
        snprintf(h->address, sizeof h->address, "%s", ip);
    } else if (!strcmp(h->address, "127.0.0.1") && strcmp(ip, "127.0.0.1")) {
        /* The same host heard on the LAN too: keep the address others can use. */
        snprintf(h->address, sizeof h->address, "%s", ip);
    }
    h->port = (uint16_t)(p[6] | p[7] << 8);
    memcpy(h->payload, p + LAN_HEADER, size);
    h->payload_size = size;
    h->last_heard_ms = now;
}

void pcnet_lan_update(PcNetLan *lan)
{
    if (!lan)
        return;
    uint64_t now = SDL_GetTicks();
    if (lan->announcing && (lan->last_sent == 0 || now - lan->last_sent >= LAN_EVERY_MS)) {
        lan_send(lan);
        lan->last_sent = now ? now : 1;
    }
    if (!lan->listening)
        return;
    uint8_t buf[LAN_HEADER + PCNET_LAN_PAYLOAD + 16];
    for (int guard = 0; guard < 64; guard++) {
        ENetAddress from;
        ENetBuffer b = {0};
        b.data = buf;
        b.dataLength = sizeof buf;
        int n = enet_socket_receive(lan->sock, &from, &b, 1);
        if (n <= 0)
            break;
        lan_heard(lan, &from, buf, (size_t)n);
    }
}

int pcnet_lan_hosts(PcNetLan *lan, PcNetLanHost *out, int max)
{
    if (!lan)
        return 0;
    uint64_t now = SDL_GetTicks();
    int k = 0;
    for (int i = 0; i < lan->host_count; i++)
        if (now - lan->hosts[i].last_heard_ms <= LAN_EXPIRE_MS)
            lan->hosts[k++] = lan->hosts[i];
    lan->host_count = k;
    int n = k < max ? k : max;
    if (out && n > 0)
        memcpy(out, lan->hosts, (size_t)n * sizeof *out);
    return n;
}

const char *pcnet_local_address(char *buf, size_t size)
{
    if (!size)
        return buf;
    buf[0] = 0;
    if (!init_enet())
        return buf;
    /* "Connecting" a UDP socket sends nothing: it only asks the system which of this
     * PC's addresses it would use for that route, which is the LAN address. */
    ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL)
        return buf;
    ENetAddress to = {0}, me = {0};
    enet_address_set_host_ip(&to, "10.254.254.254");
    to.port = 9;
    if (enet_socket_connect(s, &to) == 0 && enet_socket_get_address(s, &me) == 0 && me.host != 0)
        enet_address_get_host_ip(&me, buf, size);
    enet_socket_destroy(s);
    if (!strcmp(buf, "0.0.0.0"))
        buf[0] = 0;
    return buf;
}

#endif
