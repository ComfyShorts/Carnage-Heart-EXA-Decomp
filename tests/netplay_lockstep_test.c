/* The network battle's input lockstep (src/game/net/netplay_lockstep.c): this PC is
 * port 0 and a second PC, port 1, is played by hand-made packets. Checks the delay
 * table, the released frames at the start, that a frame waits for the other port's
 * pad, the packet's history window, a dropped port, a disagreeing history and the
 * desync check, and the pause / menu flags each frame carries. No network and no game files. */
#include <stdio.h>
#include <string.h>

#include "netplay_lockstep.h"
#include "netplay_net.h"

static int failures;
#define CHECK(cond, ...)                   \
    do {                                   \
        bool ok_ = (cond);                 \
        printf(ok_ ? "ok    " : "FAIL  "); \
        if (!ok_)                          \
            failures++;                    \
        printf(__VA_ARGS__);               \
        printf("\n");                      \
    } while (0)

static NetPadPacket g_last;
static int g_sent;

static void on_send(const void *data, size_t size, void *user)
{
    (void)user;
    g_sent++;
    netplay_pad_unpack(data, size, &g_last);
}

/* Port 1's packet with frames first..last, buttons = frame number * 16. */
static size_t make(uint8_t *buf, uint32_t first, uint32_t last)
{
    NetPadPacket p;
    memset(&p, 0, sizeof p);
    p.port = 1;
    p.frame = last;
    p.count = (uint8_t)(last - first + 1);
    for (int i = 0; i < p.count; i++)
        p.entries[i].buttons = (uint16_t)((first + (uint32_t)i) * 16);
    return netplay_pad_pack(&p, buf, NET_PAD_PACKET_SIZE + 8);
}

int main(void)
{
    CHECK(netlock_delay(2, false) == 3 && netlock_delay(4, false) == 4 && netlock_delay(6, false) == 5 &&
              netlock_delay(6, true) == 3,
          "delay 3 / 4 / 5 by players, 3 in a High Speed room");
    netlock_begin(0, 0x3, 3, on_send, NULL);
    CHECK(netlock_ready(0) && netlock_ready(2) && !netlock_ready(3), "frames 0-2 are there at the start, 3 isn't");
    uint32_t b;
    uint8_t lx, ly;
    netlock_pad(1, 0, &b, &lx, &ly);
    CHECK(b == 0 && lx == 0x80 && ly == 0x80, "the first frames read as released");
    for (uint32_t f = 0; f < 10; f++)
        netlock_local(f, 0x2000 + f, 0x80, 0x90, f == 9 ? NETLOCK_FLAG_PAUSE : 0);
    CHECK(g_sent == 10 && g_last.frame == 12 && g_last.count == 7 && g_last.port == 0,
          "each frame's pad goes out for frame + 3, with the last 7 frames (sent %d, frame %u, count %u)", g_sent,
          (unsigned)g_last.frame, g_last.count);
    netlock_pad(0, 12, &b, &lx, &ly);
    CHECK(b == 0x2009 && ly == 0x90, "our pad for frame 12 is the one given at frame 9");
    CHECK(netlock_flags(0, 12) == NETLOCK_FLAG_PAUSE && netlock_flags(0, 11) == 0 &&
              g_last.entries[g_last.count - 1].flags == NETLOCK_FLAG_PAUSE,
          "START's pause flag given at frame 9 is frame 12's, and goes out with it");
    CHECK(!netlock_ready(3), "frame 3 waits for port 1");
    uint8_t buf[NET_PAD_PACKET_SIZE + 8];
    size_t n = make(buf, 3, 8);
    CHECK(netlock_receive(buf, n), "port 1's frames 3-8 are taken");
    CHECK(netlock_ready(3) && netlock_ready(8) && !netlock_ready(9), "frames 3-8 are ready, 9 isn't");
    netlock_pad(1, 5, &b, &lx, &ly);
    CHECK(b == 5 * 16, "port 1's pad for frame 5 (%u)", (unsigned)b);
    CHECK(netlock_flags_others(5) == 0 && netlock_flags_others(12) == 0,
          "our own flag isn't among the others' (FUN_088aff44)");
    n = make(buf, 6, 10);
    CHECK(netlock_receive(buf, n) && netlock_ready(10), "an overlapping packet that agrees adds frames 9-10");
    {
        NetPadPacket menu;
        memset(&menu, 0, sizeof menu);
        menu.port = 1;
        menu.frame = 11;
        menu.count = 1;
        menu.entries[0].buttons = 11 * 16;
        menu.entries[0].flags = NETLOCK_FLAG_MENU;
        uint8_t mb[NET_PAD_PACKET_SIZE + 8];
        size_t mn = netplay_pad_pack(&menu, mb, sizeof mb);
        CHECK(netlock_receive(mb, mn) && netlock_flags_others(11) == NETLOCK_FLAG_MENU && netlock_flags(1, 10) == 0,
              "port 1's menu flag at frame 11 reads as the others' flag");
    }
    NetPadPacket bad;
    netplay_pad_unpack(buf, n, &bad);
    bad.entries[0].buttons ^= 1;
    n = netplay_pad_pack(&bad, buf, sizeof buf);
    CHECK(!netlock_receive(buf, n), "a history that disagrees is reported");
    CHECK(!netlock_ready(13), "frame 13 waits for port 1");
    netlock_drop(1);
    CHECK(netlock_live() == 0x1, "port 1 dropped");
    netlock_pad(1, 4, &b, &lx, &ly);
    CHECK(b == 0, "a dropped port's pad reads as released");
    CHECK(netlock_ready(12) && !netlock_ready(13), "frames step on our pads alone (12 ready, 13 not yet)");
    netlock_end();

    netlock_begin(0, 0x3, 3, NULL, NULL);
    uint32_t at = 0;
    netlock_hash_local(30, 0x1111);
    netlock_hash_other(1, 30, 0x1111);
    netlock_hash_other(1, 60, 0x2222);
    CHECK(!netlock_desync(&at), "equal hashes: no desync");
    netlock_hash_local(60, 0x2223);
    CHECK(netlock_desync(&at) && at == 60, "different hashes at frame 60: desync (%u)", (unsigned)at);
    netlock_end();

    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
