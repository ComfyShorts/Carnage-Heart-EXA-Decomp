/* The PSP ad hoc stand-in on a home network: see adhoc_lan.h. */
#include "adhoc_lan.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

static char g_error[160] = "";

const char *adhoc_lan_error(void) { return g_error; }

#define FAIL(...) (snprintf(g_error, sizeof g_error, __VA_ARGS__))

#ifndef CHEXA_HAVE_ENET

AdhocLan *adhoc_lan_join(const char *group, uint16_t udp_port)
{
    (void)group;
    (void)udp_port;
    FAIL("this build has no network support");
    return NULL;
}
void adhoc_lan_leave(AdhocLan *a) { (void)a; }
const uint8_t *adhoc_lan_id(const AdhocLan *a) { (void)a; return NULL; }
void adhoc_lan_update(AdhocLan *a) { (void)a; }
int adhoc_lan_peers(AdhocLan *a, uint8_t (*out)[6], int max) { (void)a; (void)out; (void)max; return 0; }
bool adhoc_lan_pdp_bind(AdhocLan *a, uint16_t port) { (void)a; (void)port; return false; }
void adhoc_lan_pdp_unbind(AdhocLan *a, uint16_t port) { (void)a; (void)port; }
bool adhoc_lan_pdp_send(AdhocLan *a, uint16_t from, const uint8_t to[6], uint16_t to_port, const void *data,
                        size_t size)
{
    (void)a; (void)from; (void)to; (void)to_port; (void)data; (void)size;
    return false;
}
bool adhoc_lan_pdp_recv(AdhocLan *a, uint16_t port, uint8_t from[6], uint16_t *from_port, void *buf, size_t *size)
{
    (void)a; (void)port; (void)from; (void)from_port; (void)buf; (void)size;
    return false;
}
void adhoc_lan_hello(AdhocLan *a, uint16_t port, const void *hello, size_t size, uint32_t interval_ms)
{
    (void)a; (void)port; (void)hello; (void)size; (void)interval_ms;
}
void adhoc_lan_hello_listen(AdhocLan *a, uint16_t port) { (void)a; (void)port; }
bool adhoc_lan_hello_recv(AdhocLan *a, uint8_t from[6], void *buf, size_t *size)
{
    (void)a; (void)from; (void)buf; (void)size;
    return false;
}

#else

#include <enet/enet.h>

/* A datagram: "CHXA", version 1, kind, group name (8), sender id (6), sender port (2),
 * receiver id (6), receiver port (2), the sender's message number (4), data size (2),
 * then the data. Numbers little-endian. */
#define MAGIC "CHXA"
#define HEADER 36
enum { KIND_PRESENCE = 1, KIND_PDP = 2, KIND_HELLO = 3 };
#define PRESENCE_MS 1000
#define EXPIRE_MS 3000
#define MAX_BOUND 8
#define SEEN 64

typedef struct Msg {
    uint8_t from[6];
    uint16_t from_port, to_port;
    uint16_t size;
    uint8_t data[ADHOC_LAN_MAX_DATA];
} Msg;

typedef struct Queue {
    Msg m[ADHOC_LAN_QUEUE];
    int head, count;
} Queue;

struct AdhocLan {
    ENetSocket sock;
    uint16_t udp_port;
    char group[8];
    uint8_t id[6];
    uint32_t seq;
    uint64_t last_presence;
    struct {
        uint8_t id[6];
        uint64_t heard;
    } peer[ADHOC_LAN_MAX_PEERS];
    int n_peers;
    struct {
        uint8_t id[6];
        uint32_t seq;
    } seen[SEEN]; /* a datagram can come twice: by broadcast and by 127.0.0.1 */
    int seen_next;
    uint16_t bound[MAX_BOUND];
    Queue pdp[MAX_BOUND];
    uint16_t hello_port;
    uint8_t hello[ADHOC_LAN_MAX_DATA];
    size_t hello_size;
    uint32_t hello_every;
    uint64_t hello_last;
    uint16_t listen_port;
    Queue hellos;
};

static const uint8_t k_all[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static void send_raw(AdhocLan *a, int kind, uint16_t from_port, const uint8_t to[6], uint16_t to_port,
                     const void *data, size_t size)
{
    uint8_t buf[HEADER + ADHOC_LAN_MAX_DATA];
    if (size > ADHOC_LAN_MAX_DATA)
        return;
    memcpy(buf, MAGIC, 4);
    buf[4] = 1;
    buf[5] = (uint8_t)kind;
    memcpy(buf + 6, a->group, 8);
    memcpy(buf + 14, a->id, 6);
    put16(buf + 20, from_port);
    memcpy(buf + 22, to, 6);
    put16(buf + 28, to_port);
    a->seq++;
    put16(buf + 30, a->seq & 0xFFFF);
    put16(buf + 32, a->seq >> 16);
    put16(buf + 34, (uint32_t)size);
    if (size)
        memcpy(buf + HEADER, data, size);
    ENetBuffer b = {0};
    b.data = buf;
    b.dataLength = HEADER + size;
    ENetAddress addr = {0};
    addr.host = ENET_HOST_BROADCAST; /* every PC on the local network */
    addr.port = a->udp_port;
    enet_socket_send(a->sock, &addr, &b, 1);
    enet_address_set_host_ip(&addr, "127.0.0.1"); /* this PC, when broadcasts don't loop back */
    addr.port = a->udp_port;
    enet_socket_send(a->sock, &addr, &b, 1);
}

AdhocLan *adhoc_lan_join(const char *group, uint16_t udp_port)
{
    static bool init;
    if (!init) {
        if (enet_initialize() != 0) {
            FAIL("the network library couldn't start");
            return NULL;
        }
        init = true; /* enet_deinitialize is left to the OS at exit */
    }
    ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL) {
        FAIL("couldn't open a UDP socket");
        return NULL;
    }
    enet_socket_set_option(s, ENET_SOCKOPT_NONBLOCK, 1);
    enet_socket_set_option(s, ENET_SOCKOPT_BROADCAST, 1);
    enet_socket_set_option(s, ENET_SOCKOPT_REUSEADDR, 1); /* several copies on one PC */
    ENetAddress addr = {0};
    addr.host = ENET_HOST_ANY;
    addr.port = udp_port;
    if (enet_socket_bind(s, &addr) != 0) {
        enet_socket_destroy(s);
        FAIL("UDP port %u can't be used", (unsigned)udp_port);
        return NULL;
    }
    AdhocLan *a = SDL_calloc(1, sizeof *a);
    if (!a) {
        enet_socket_destroy(s);
        FAIL("out of memory");
        return NULL;
    }
    a->sock = s;
    a->udp_port = udp_port;
    strncpy(a->group, group ? group : "", sizeof a->group);
    for (int i = 0; i < 6; i++)
        a->id[i] = (uint8_t)SDL_rand_bits();
    a->id[0] = (uint8_t)((a->id[0] & 0xFC) | 0x02); /* a locally made address, never a real one */
    return a;
}

void adhoc_lan_leave(AdhocLan *a)
{
    if (!a)
        return;
    enet_socket_destroy(a->sock);
    SDL_free(a);
}

const uint8_t *adhoc_lan_id(const AdhocLan *a) { return a ? a->id : NULL; }

static void push(Queue *q, const uint8_t from[6], uint16_t from_port, uint16_t to_port, const uint8_t *data,
                 size_t size)
{
    if (q->count == ADHOC_LAN_QUEUE) { /* full: the oldest goes */
        q->head = (q->head + 1) % ADHOC_LAN_QUEUE;
        q->count--;
    }
    Msg *m = &q->m[(q->head + q->count++) % ADHOC_LAN_QUEUE];
    memcpy(m->from, from, 6);
    m->from_port = from_port;
    m->to_port = to_port;
    m->size = (uint16_t)size;
    memcpy(m->data, data, size);
}

static bool pop(Queue *q, uint8_t from[6], uint16_t *from_port, void *buf, size_t *size)
{
    if (!q->count)
        return false;
    const Msg *m = &q->m[q->head];
    q->head = (q->head + 1) % ADHOC_LAN_QUEUE;
    q->count--;
    if (from)
        memcpy(from, m->from, 6);
    if (from_port)
        *from_port = m->from_port;
    size_t n = m->size < *size ? m->size : *size;
    memcpy(buf, m->data, n);
    *size = n;
    return true;
}

static int bound_slot(const AdhocLan *a, uint16_t port)
{
    for (int i = 0; i < MAX_BOUND; i++)
        if (a->bound[i] == port && port != 0)
            return i;
    return -1;
}

static void heard(AdhocLan *a, const uint8_t *p, size_t n)
{
    if (n < HEADER || memcmp(p, MAGIC, 4) != 0 || p[4] != 1 || memcmp(p + 6, a->group, 8) != 0)
        return;
    const uint8_t *from = p + 14;
    if (!memcmp(from, a->id, 6))
        return; /* our own */
    size_t size = get16(p + 34);
    if (size > ADHOC_LAN_MAX_DATA || HEADER + size > n)
        return;
    uint32_t seq = get16(p + 30) | (uint32_t)get16(p + 32) << 16;
    for (int i = 0; i < SEEN; i++)
        if (a->seen[i].seq == seq && !memcmp(a->seen[i].id, from, 6))
            return;
    memcpy(a->seen[a->seen_next].id, from, 6);
    a->seen[a->seen_next].seq = seq;
    a->seen_next = (a->seen_next + 1) % SEEN;
    uint64_t now = SDL_GetTicks();
    int k = -1;
    for (int i = 0; i < a->n_peers; i++)
        if (!memcmp(a->peer[i].id, from, 6))
            k = i;
    if (k < 0 && a->n_peers < ADHOC_LAN_MAX_PEERS) {
        k = a->n_peers++;
        memcpy(a->peer[k].id, from, 6);
    }
    if (k >= 0)
        a->peer[k].heard = now;
    const uint8_t *to = p + 22;
    uint16_t from_port = get16(p + 20), to_port = get16(p + 28);
    if (p[5] == KIND_PDP && (!memcmp(to, k_all, 6) || !memcmp(to, a->id, 6))) {
        int b = bound_slot(a, to_port);
        if (b >= 0)
            push(&a->pdp[b], from, from_port, to_port, p + HEADER, size);
    } else if (p[5] == KIND_HELLO && a->listen_port && to_port == a->listen_port) {
        push(&a->hellos, from, from_port, to_port, p + HEADER, size);
    }
}

void adhoc_lan_update(AdhocLan *a)
{
    if (!a)
        return;
    uint64_t now = SDL_GetTicks();
    if (a->last_presence == 0 || now - a->last_presence >= PRESENCE_MS) {
        send_raw(a, KIND_PRESENCE, 0, k_all, 0, NULL, 0);
        a->last_presence = now ? now : 1;
    }
    if (a->hello_size && (a->hello_last == 0 || now - a->hello_last >= a->hello_every)) {
        send_raw(a, KIND_HELLO, a->hello_port, k_all, a->hello_port, a->hello, a->hello_size);
        a->hello_last = now ? now : 1;
    }
    uint8_t buf[HEADER + ADHOC_LAN_MAX_DATA + 16];
    for (int guard = 0; guard < 128; guard++) {
        ENetAddress from;
        ENetBuffer b = {0};
        b.data = buf;
        b.dataLength = sizeof buf;
        int n = enet_socket_receive(a->sock, &from, &b, 1);
        if (n <= 0)
            break;
        heard(a, buf, (size_t)n);
    }
}

int adhoc_lan_peers(AdhocLan *a, uint8_t (*out)[6], int max)
{
    if (!a)
        return 0;
    uint64_t now = SDL_GetTicks();
    int k = 0;
    for (int i = 0; i < a->n_peers; i++)
        if (now - a->peer[i].heard <= EXPIRE_MS)
            a->peer[k++] = a->peer[i];
    a->n_peers = k;
    int n = 0;
    for (int i = 0; i < k && n < max; i++)
        if (out)
            memcpy(out[n++], a->peer[i].id, 6);
        else
            n++;
    return n;
}

bool adhoc_lan_pdp_bind(AdhocLan *a, uint16_t port)
{
    if (!a || port == 0 || bound_slot(a, port) >= 0)
        return false;
    for (int i = 0; i < MAX_BOUND; i++)
        if (a->bound[i] == 0) {
            a->bound[i] = port;
            a->pdp[i].head = a->pdp[i].count = 0;
            return true;
        }
    return false;
}

void adhoc_lan_pdp_unbind(AdhocLan *a, uint16_t port)
{
    int b = a ? bound_slot(a, port) : -1;
    if (b >= 0)
        a->bound[b] = 0;
}

bool adhoc_lan_pdp_send(AdhocLan *a, uint16_t from, const uint8_t to[6], uint16_t to_port, const void *data,
                        size_t size)
{
    if (!a || bound_slot(a, from) < 0 || size > ADHOC_LAN_MAX_DATA)
        return false;
    send_raw(a, KIND_PDP, from, to, to_port, data, size);
    return true;
}

bool adhoc_lan_pdp_recv(AdhocLan *a, uint16_t port, uint8_t from[6], uint16_t *from_port, void *buf, size_t *size)
{
    int b = a ? bound_slot(a, port) : -1;
    return b >= 0 && pop(&a->pdp[b], from, from_port, buf, size);
}

void adhoc_lan_hello(AdhocLan *a, uint16_t port, const void *hello, size_t size, uint32_t interval_ms)
{
    if (!a)
        return;
    if (!hello || size == 0 || size > ADHOC_LAN_MAX_DATA) {
        a->hello_size = 0;
        return;
    }
    a->hello_port = port;
    memcpy(a->hello, hello, size);
    a->hello_size = size;
    a->hello_every = interval_ms ? interval_ms : 1000;
    a->hello_last = 0; /* at once */
}

void adhoc_lan_hello_listen(AdhocLan *a, uint16_t port)
{
    if (!a)
        return;
    a->listen_port = port;
    a->hellos.head = a->hellos.count = 0;
}

bool adhoc_lan_hello_recv(AdhocLan *a, uint8_t from[6], void *buf, size_t *size)
{
    return a && pop(&a->hellos, from, NULL, buf, size);
}

#endif
