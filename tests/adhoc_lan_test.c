/* The PSP ad hoc stand-in on a home network (src/platform/net/adhoc_lan.h), for the
 * debug menu's SYSTEM > ADHOC: three members in this process on a test port, two in
 * the group "TEST00" and one in "OTHER". Checks that members of a group see each other
 * (and not the other group), that a PDP datagram to everyone reaches the bound port of
 * the others once (not the sender, not an unbound port, not the other group), that one
 * sent to one member reaches only it, that a read takes at most the size asked for,
 * and that a matching host's hello reaches a listening client and stops when the host
 * stops. Exits 77 when this build has no network support. */
#include "adhoc_lan.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#define PORT 47193

static int g_fail;

static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok   " : "FAIL ", what);
    if (!ok)
        g_fail = 1;
}

static void pump(AdhocLan *const *m, int n, int ms)
{
    uint64_t end = SDL_GetTicks() + (uint64_t)ms;
    while (SDL_GetTicks() < end) {
        for (int i = 0; i < n; i++)
            adhoc_lan_update(m[i]);
        SDL_Delay(5);
    }
}

int main(void)
{
    AdhocLan *a = adhoc_lan_join("TEST00", PORT);
    if (!a) {
        printf("skip  %s\n", adhoc_lan_error());
        return 77;
    }
    AdhocLan *b = adhoc_lan_join("TEST00", PORT);
    AdhocLan *c = adhoc_lan_join("OTHER", PORT);
    check(b && c, "three members join on one port (shared)");
    if (!b || !c)
        return 1;
    AdhocLan *all[3] = {a, b, c};
    check(memcmp(adhoc_lan_id(a), adhoc_lan_id(b), 6) != 0 && (adhoc_lan_id(a)[0] & 3) == 2,
          "each member has its own id, a locally made address");
    pump(all, 3, 1300);
    uint8_t ids[4][6];
    int na = adhoc_lan_peers(a, ids, 4);
    check(na == 1 && !memcmp(ids[0], adhoc_lan_id(b), 6), "a sees b only (c is in another group)");
    check(adhoc_lan_peers(c, NULL, 4) == 0, "c sees nobody");

    check(adhoc_lan_pdp_bind(a, 0x10) && adhoc_lan_pdp_bind(b, 0x10) && adhoc_lan_pdp_bind(c, 0x10),
          "PDP port 0x10 bound on all three");
    check(!adhoc_lan_pdp_send(a, 0x11, (const uint8_t[6]){0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, 0x10, "x", 1),
          "no send from an unbound port");
    static const uint8_t all_ids[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    check(adhoc_lan_pdp_send(a, 0x10, all_ids, 0x10, "0123456789", 10), "a sends to everyone on 0x10");
    pump(all, 3, 300);
    uint8_t buf[16] = {0}, from[6];
    uint16_t port = 0;
    size_t n = 5;
    check(adhoc_lan_pdp_recv(b, 0x10, from, &port, buf, &n) && n == 5 && !memcmp(buf, "01234", 5) &&
              !memcmp(from, adhoc_lan_id(a), 6) && port == 0x10,
          "b reads it, 5 bytes as asked, from a's id and port");
    n = sizeof buf;
    check(!adhoc_lan_pdp_recv(b, 0x10, from, &port, buf, &n), "b gets it once (broadcast and 127.0.0.1 both arrive)");
    n = sizeof buf;
    check(!adhoc_lan_pdp_recv(a, 0x10, from, &port, buf, &n), "a doesn't get its own");
    n = sizeof buf;
    check(!adhoc_lan_pdp_recv(c, 0x10, from, &port, buf, &n), "c (other group) doesn't get it");
    adhoc_lan_pdp_unbind(b, 0x10);
    check(adhoc_lan_pdp_send(a, 0x10, all_ids, 0x10, "again", 5), "a sends again");
    pump(all, 3, 300);
    adhoc_lan_pdp_bind(b, 0x10);
    n = sizeof buf;
    check(!adhoc_lan_pdp_recv(b, 0x10, from, &port, buf, &n), "an unbound port drops what came meanwhile");
    check(adhoc_lan_pdp_send(b, 0x10, adhoc_lan_id(a), 0x10, "to a", 4), "b sends to a alone");
    pump(all, 3, 300);
    n = sizeof buf;
    check(adhoc_lan_pdp_recv(a, 0x10, from, &port, buf, &n) && n == 4 && !memcmp(buf, "to a", 4), "a reads it");

    adhoc_lan_hello_listen(b, 1);
    adhoc_lan_hello(a, 1, "Hellow World", 13, 200);
    pump(all, 3, 700);
    int hellos = 0;
    n = sizeof buf;
    while (adhoc_lan_hello_recv(b, from, buf, &n)) {
        hellos += n == 13 && !strcmp((char *)buf, "Hellow World") && !memcmp(from, adhoc_lan_id(a), 6);
        n = sizeof buf;
    }
    check(hellos >= 3 && hellos <= 5, "the host's hello every 200 ms reaches the listening client (3-5 in 0.7 s)");
    adhoc_lan_hello(a, 1, NULL, 0, 0);
    pump(all, 3, 500);
    n = sizeof buf;
    check(!adhoc_lan_hello_recv(b, from, buf, &n), "no hellos after the host stops");

    adhoc_lan_leave(c);
    adhoc_lan_leave(b);
    pump(all, 1, 3300);
    check(adhoc_lan_peers(a, NULL, 4) == 0, "a member that left is forgotten after 3 s");
    adhoc_lan_leave(a);
    printf("%s\n", g_fail ? "FAILED" : "all passed");
    return g_fail;
}
