/* Network battles: input lockstep. See netplay_lockstep.h. */
#include "netplay_lockstep.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "netplay_net.h"

#define RING 128 /* frames kept per port (more than any delay window) */
#define HASHES 16

typedef struct Pad {
    uint32_t frame; /* the frame stored here (valid when have) */
    bool have;
    uint16_t buttons;
    uint8_t lx, ly;
    uint8_t flags; /* NETLOCK_FLAG_* */
} Pad;

static struct {
    bool active;
    int me, delay;
    uint32_t live;          /* ports still in the battle */
    Pad pad[NETLOCK_PORTS][RING];
    uint32_t sent_upto;     /* our newest stored frame */
    NetlockSend send;
    void *user;
    struct {
        uint32_t frame;
        uint64_t hash;
        bool have;
    } mine[HASHES], theirs[NETLOCK_PORTS][HASHES];
    bool desync;
    uint32_t desync_frame;
} g;

int netlock_delay(int ports, bool high_speed)
{
    if (high_speed || ports <= 2)
        return 3;
    return ports <= 4 ? 4 : 5;
}

static Pad *slot_of(int port, uint32_t frame)
{
    return &g.pad[port][frame % RING];
}

static void store(int port, uint32_t frame, uint16_t buttons, uint8_t lx, uint8_t ly, uint8_t flags)
{
    Pad *p = slot_of(port, frame);
    p->frame = frame;
    p->have = true;
    p->buttons = buttons;
    p->lx = lx;
    p->ly = ly;
    p->flags = flags;
}

void netlock_begin(int me, uint32_t ports, int delay, NetlockSend send, void *user)
{
    memset(&g, 0, sizeof g);
    g.active = true;
    g.me = me;
    g.delay = SDL_clamp(delay, 1, (NET_PAD_HISTORY - 1) / 2);
    g.live = ports & ((1u << NETLOCK_PORTS) - 1);
    g.send = send;
    g.user = user;
    for (int p = 0; p < NETLOCK_PORTS; p++)
        for (int f = 0; f < g.delay; f++)
            store(p, (uint32_t)f, 0, 0x80, 0x80, 0);
    g.sent_upto = (uint32_t)g.delay - 1;
    SDL_Log("[netplay] battle lockstep: port %d, ports mask 0x%02X, delay %d", me, (unsigned)g.live, g.delay);
}

void netlock_end(void)
{
    g.active = false;
}

bool netlock_active(void)
{
    return g.active;
}

static void send_latest(void)
{
    if (!g.send)
        return;
    NetPadPacket pk;
    memset(&pk, 0, sizeof pk);
    int count = SDL_min(2 * g.delay + 1, NET_PAD_HISTORY);
    if ((uint32_t)count > g.sent_upto + 1)
        count = (int)g.sent_upto + 1;
    pk.frame = g.sent_upto;
    pk.port = (uint8_t)g.me;
    pk.count = (uint8_t)count;
    pk.alive = (uint8_t)g.live;
    for (int i = 0; i < count; i++) {
        const Pad *p = slot_of(g.me, g.sent_upto - (uint32_t)(count - 1 - i));
        pk.entries[i].buttons = p->buttons;
        pk.entries[i].stick_x = (int8_t)(p->lx - 0x80);
        pk.entries[i].stick_y = (int8_t)(p->ly - 0x80);
        pk.entries[i].flags = p->flags;
    }
    uint8_t buf[NET_PAD_PACKET_SIZE + 8];
    size_t n = netplay_pad_pack(&pk, buf, sizeof buf);
    if (n)
        g.send(buf, n, g.user);
}

void netlock_local(uint32_t frame, uint32_t buttons, uint8_t lx, uint8_t ly, uint8_t flags)
{
    if (!g.active)
        return;
    uint32_t f = frame + (uint32_t)g.delay;
    if (f > g.sent_upto) {
        /* frames skipped (shouldn't happen): fill them with this pad */
        for (uint32_t k = g.sent_upto + 1; k <= f; k++)
            store(g.me, k, (uint16_t)buttons, lx, ly, (uint8_t)(flags & NETLOCK_FLAGS));
        g.sent_upto = f;
    }
    send_latest();
}

bool netlock_ready(uint32_t frame)
{
    if (!g.active)
        return false;
    for (int p = 0; p < NETLOCK_PORTS; p++) {
        if (!(g.live & (1u << p)))
            continue;
        const Pad *s = slot_of(p, frame);
        if (!s->have || s->frame != frame)
            return false;
    }
    return true;
}

void netlock_pad(int port, uint32_t frame, uint32_t *buttons, uint8_t *lx, uint8_t *ly)
{
    *buttons = 0;
    *lx = *ly = 0x80;
    if (port < 0 || port >= NETLOCK_PORTS || !(g.live & (1u << port)))
        return;
    const Pad *s = slot_of(port, frame);
    if (!s->have || s->frame != frame)
        return;
    *buttons = s->buttons;
    *lx = s->lx;
    *ly = s->ly;
}

uint8_t netlock_flags(int port, uint32_t frame)
{
    if (port < 0 || port >= NETLOCK_PORTS || !(g.live & (1u << port)))
        return 0;
    const Pad *s = slot_of(port, frame);
    return s->have && s->frame == frame ? s->flags : 0;
}

uint8_t netlock_flags_others(uint32_t frame)
{
    uint8_t f = 0;
    for (int p = 0; p < NETLOCK_PORTS; p++)
        if (p != g.me)
            f |= netlock_flags(p, frame);
    return f;
}

bool netlock_receive(const void *data, size_t size)
{
    NetPadPacket pk;
    if (!g.active || !netplay_pad_unpack(data, size, &pk) || pk.port >= NETLOCK_PORTS || pk.port == g.me)
        return false;
    bool ok = true;
    for (int i = 0; i < pk.count; i++) {
        uint32_t f = pk.frame - (uint32_t)(pk.count - 1 - i);
        if (pk.frame < (uint32_t)(pk.count - 1 - i))
            continue;
        uint8_t lx = (uint8_t)(pk.entries[i].stick_x + 0x80), ly = (uint8_t)(pk.entries[i].stick_y + 0x80);
        Pad *s = slot_of(pk.port, f);
        if (s->have && s->frame == f) {
            if (s->buttons != pk.entries[i].buttons || s->lx != lx || s->ly != ly ||
                s->flags != (pk.entries[i].flags & NETLOCK_FLAGS))
                ok = false; /* FUN_088b1808: the history must agree */
            continue;
        }
        store(pk.port, f, pk.entries[i].buttons, lx, ly, (uint8_t)(pk.entries[i].flags & NETLOCK_FLAGS));
    }
    if (!ok)
        SDL_Log("[netplay] port %d sent a pad history that disagrees with its last", pk.port);
    return ok;
}

void netlock_drop(int port)
{
    if (port >= 0 && port < NETLOCK_PORTS && (g.live & (1u << port))) {
        g.live &= ~(1u << port);
        SDL_Log("[netplay] battle: port %d dropped (its pad reads as released)", port);
    }
}

uint32_t netlock_live(void)
{
    return g.live;
}

static void compare_hash(int port, uint32_t frame)
{
    int i = (int)((frame / NETLOCK_HASH_EVERY) % HASHES);
    if (!g.mine[i].have || g.mine[i].frame != frame || !g.theirs[port][i].have || g.theirs[port][i].frame != frame)
        return;
    if (g.mine[i].hash != g.theirs[port][i].hash && !g.desync) {
        g.desync = true;
        g.desync_frame = frame;
        SDL_Log("[netplay] DESYNC at battle frame %u: ours %016llx, port %d's %016llx", (unsigned)frame,
                (unsigned long long)g.mine[i].hash, port, (unsigned long long)g.theirs[port][i].hash);
    }
}

void netlock_hash_local(uint32_t frame, uint64_t hash)
{
    int i = (int)((frame / NETLOCK_HASH_EVERY) % HASHES);
    g.mine[i].frame = frame;
    g.mine[i].hash = hash;
    g.mine[i].have = true;
    for (int p = 0; p < NETLOCK_PORTS; p++)
        if (p != g.me)
            compare_hash(p, frame);
}

void netlock_hash_other(int port, uint32_t frame, uint64_t hash)
{
    if (port < 0 || port >= NETLOCK_PORTS || port == g.me)
        return;
    int i = (int)((frame / NETLOCK_HASH_EVERY) % HASHES);
    g.theirs[port][i].frame = frame;
    g.theirs[port][i].hash = hash;
    g.theirs[port][i].have = true;
    compare_hash(port, frame);
}

bool netlock_desync(uint32_t *frame)
{
    if (frame)
        *frame = g.desync_frame;
    return g.desync;
}
