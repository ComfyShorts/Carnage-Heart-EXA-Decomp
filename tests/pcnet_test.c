/* The network transport (src/platform/net/pcnet.h) between real processes on this PC.
 *
 *   chexa-pcnet-test [--players N] [--port P] [--lan-port L]
 *
 * Starts one host and N-1 clients (N = 2..6, default 6) as separate processes. The host
 * announces a room by LAN discovery; each client finds it in its list, connects to the
 * address it heard, sends 10 numbered reliable messages and 50 unreliable ones. The host
 * passes every reliable message on to the other clients and echoes unreliable ones to
 * their sender. Each client checks it got every other client's 10 messages, in order,
 * and at least one echo.
 *
 *   chexa-pcnet-test --check
 *
 * The F1 Network page's connection check (net_check.h): a host process and this one
 * find each other on the LAN port, connect and swap names. Exits 77 when this build
 * has no network support. */
#include "net_check.h"
#include "pcnet.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MESSAGES 10
#define UNRELIABLE 50
#define ROOM "pcnet-test room"
#define TIME_LIMIT_MS 20000

static int g_players = 6;
static uint16_t g_port = 47180, g_lan_port = 47181;

static int run_host(void)
{
    PcNet *net = pcnet_host(g_port, g_players - 1);
    PcNetLan *lan = pcnet_lan_open(g_lan_port, false);
    if (!net || !lan) {
        printf("host: %s\n", pcnet_error());
        return 2;
    }
    pcnet_lan_announce(lan, g_port, ROOM, sizeof ROOM);
    int byes = 0, relayed = 0, echoed = 0;
    bool go = false;
    uint64_t start = SDL_GetTicks();
    while (byes < g_players - 1 && SDL_GetTicks() - start < TIME_LIMIT_MS) {
        pcnet_lan_update(lan);
        PcNetEvent ev;
        while (pcnet_poll(net, &ev, 5)) {
            if (ev.type == PCNET_EVENT_CONNECT) {
                char a[PCNET_ADDRESS_MAX];
                printf("host: player from %s joined (%d connected)\n", pcnet_peer_address(net, ev.peer, a, sizeof a),
                       pcnet_peer_count(net));
                if (!go && pcnet_peer_count(net) == g_players - 1) /* everyone's here: start */
                    go = pcnet_send(net, -1, PCNET_RELIABLE, "go", 2);
            } else if (ev.type == PCNET_EVENT_RECEIVE && ev.channel == PCNET_RELIABLE) {
                if (ev.size == 3 && !memcmp(ev.data, "bye", 3)) {
                    byes++;
                    continue;
                }
                /* pass it on to everyone else */
                for (int p = 0; p < PCNET_MAX_PEERS; p++)
                    if (p != ev.peer && pcnet_peer_connected(net, p))
                        relayed += pcnet_send(net, p, PCNET_RELIABLE, ev.data, ev.size);
            } else if (ev.type == PCNET_EVENT_RECEIVE) {
                echoed += pcnet_send(net, ev.peer, PCNET_UNRELIABLE, ev.data, ev.size);
            }
        }
        pcnet_flush(net);
    }
    printf("host: %d of %d players finished, %d messages passed on, %d echoes\n", byes, g_players - 1, relayed, echoed);
    /* Let the last messages leave before saying goodbye. */
    for (int i = 0; i < 20; i++) {
        PcNetEvent ev;
        pcnet_poll(net, &ev, 10);
    }
    pcnet_close(net);
    pcnet_lan_close(lan);
    return byes == g_players - 1 ? 0 : 1;
}

static int run_client(int index)
{
    PcNetLan *lan = pcnet_lan_open(g_lan_port, true);
    if (!lan) {
        printf("client %d: %s\n", index, pcnet_error());
        return 2;
    }
    /* find the room */
    PcNetLanHost hosts[PCNET_LAN_MAX_HOSTS], room = {0};
    bool found = false;
    uint64_t start = SDL_GetTicks();
    while (!found && SDL_GetTicks() - start < 8000) {
        pcnet_lan_update(lan);
        int n = pcnet_lan_hosts(lan, hosts, PCNET_LAN_MAX_HOSTS);
        for (int i = 0; i < n; i++)
            if (hosts[i].payload_size == sizeof ROOM && !memcmp(hosts[i].payload, ROOM, sizeof ROOM)) {
                room = hosts[i];
                found = true;
            }
        SDL_Delay(20);
    }
    pcnet_lan_close(lan);
    if (!found) {
        printf("client %d: no room heard on the LAN port\n", index);
        return 3;
    }
    PcNet *net = pcnet_connect(room.address, room.port);
    if (!net) {
        printf("client %d: %s\n", index, pcnet_error());
        return 2;
    }
    int next[8] = {0}; /* the next message number expected from each other client */
    int got = 0, echoes = 0, want = MESSAGES * (g_players - 2), sent_u = 0;
    bool go = false, order_ok = true, sent_r = false;
    start = SDL_GetTicks();
    while (SDL_GetTicks() - start < TIME_LIMIT_MS && (got < want || echoes == 0 || sent_u < UNRELIABLE)) {
        PcNetEvent ev;
        while (pcnet_poll(net, &ev, 5)) {
            if (ev.type == PCNET_EVENT_DISCONNECT) {
                printf("client %d: lost the host\n", index);
                pcnet_close(net);
                return 4;
            } else if (ev.type == PCNET_EVENT_RECEIVE && ev.channel == PCNET_RELIABLE) {
                int from, k;
                if (ev.size == 2 && !memcmp(ev.data, "go", 2))
                    go = true;
                if (sscanf((const char *)ev.data, "R%d:%d", &from, &k) == 2 && from >= 0 && from < 8) {
                    order_ok &= k == next[from];
                    next[from] = k + 1;
                    got++;
                }
            } else if (ev.type == PCNET_EVENT_RECEIVE) {
                int from;
                if (sscanf((const char *)ev.data, "U%d", &from) == 1 && from == index)
                    echoes++;
            }
        }
        if (go && !sent_r) {
            for (int k = 0; k < MESSAGES; k++) {
                char m[32];
                int len = snprintf(m, sizeof m, "R%d:%d", index, k) + 1;
                pcnet_send(net, 0, PCNET_RELIABLE, m, (size_t)len);
            }
            sent_r = true;
        }
        if (go && sent_u < UNRELIABLE) {
            char m[32];
            int len = snprintf(m, sizeof m, "U%d:%d", index, sent_u++) + 1;
            pcnet_send(net, 0, PCNET_UNRELIABLE, m, (size_t)len);
        }
        pcnet_flush(net);
    }
    uint32_t ping = pcnet_peer_ping(net, 0);
    pcnet_send(net, 0, PCNET_RELIABLE, "bye", 3);
    for (int i = 0; i < 30; i++) { /* let "bye" arrive */
        PcNetEvent ev;
        pcnet_poll(net, &ev, 10);
    }
    pcnet_close(net);
    bool ok = go && got == want && order_ok && echoes > 0;
    printf("client %d: room at %s:%u, %d of %d messages from the others%s, %d of %d echoes, ping %u ms: %s\n", index,
           room.address, (unsigned)room.port, got, want, order_ok ? " in order" : " OUT OF ORDER", echoes, UNRELIABLE,
           (unsigned)ping, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}


/* The connection check: wait until the status lists `name`. */
static bool check_sees(const char *name, int ms)
{
    char status[1024];
    uint64_t start = SDL_GetTicks();
    while (SDL_GetTicks() - start < (uint64_t)ms) {
        net_check_update();
        net_check_status(status, sizeof status);
        if (strstr(status, name))
            return true;
        if (net_check_state() == NET_CHECK_OFF)
            return false;
        SDL_Delay(10);
    }
    return false;
}

static int run_check_host(void)
{
    if (!net_check_host(g_port, g_lan_port, "Check Host"))
        return 2;
    bool ok = check_sees("Check Guest, ", 15000);
    /* stay a little so the guest sees our name too */
    for (int i = 0; i < 100; i++) {
        net_check_update();
        SDL_Delay(10);
    }
    char status[1024];
    net_check_status(status, sizeof status);
    printf("check host: %s\n", status);
    net_check_stop();
    return ok ? 0 : 1;
}

static int run_check(const char *self);

static SDL_Process *spawn(const char *self, const char *role, int index)
{
    char players[16], port[16], lan[16], idx[16];
    snprintf(players, sizeof players, "%d", g_players);
    snprintf(port, sizeof port, "%u", (unsigned)g_port);
    snprintf(lan, sizeof lan, "%u", (unsigned)g_lan_port);
    snprintf(idx, sizeof idx, "%d", index);
    const char *args[] = {self, "--role", role, "--index", idx, "--players", players,
                          "--port", port, "--lan-port", lan, NULL};
    SDL_Process *p = SDL_CreateProcess(args, false);
    if (!p)
        printf("FAIL  couldn't start the %s process: %s\n", role, SDL_GetError());
    return p;
}

int main(int argc, char **argv)
{
    const char *role = NULL;
    int index = 0;
    bool check = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--players") && i + 1 < argc)
            g_players = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--port") && i + 1 < argc)
            g_port = (uint16_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--lan-port") && i + 1 < argc)
            g_lan_port = (uint16_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--role") && i + 1 < argc)
            role = argv[++i];
        else if (!strcmp(argv[i], "--index") && i + 1 < argc)
            index = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--check"))
            check = true;
    }
    if (g_players < 2 || g_players > PCNET_MAX_PEERS + 1)
        g_players = 6;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!pcnet_available()) {
        printf("skip  this build has no network support (ENet)\n");
        return 77;
    }
    if (role && !strcmp(role, "host"))
        return run_host();
    if (role && !strcmp(role, "client"))
        return run_client(index);
    if (role && !strcmp(role, "check-host"))
        return run_check_host();
    if (check)
        return run_check(argv[0]);

    printf("      %d players: 1 host + %d clients, UDP ports %u (game) and %u (LAN)\n", g_players, g_players - 1,
           (unsigned)g_port, (unsigned)g_lan_port);
    SDL_Process *procs[PCNET_MAX_PEERS + 1] = {0};
    procs[0] = spawn(argv[0], "host", 0);
    SDL_Delay(200);
    for (int i = 1; i < g_players; i++)
        procs[i] = spawn(argv[0], "client", i);
    int fails = 0;
    uint64_t start = SDL_GetTicks();
    for (int i = 0; i < g_players; i++) {
        int code = -1;
        if (!procs[i]) {
            fails++;
            continue;
        }
        while (!SDL_WaitProcess(procs[i], false, &code)) {
            if (SDL_GetTicks() - start > TIME_LIMIT_MS + 15000) {
                SDL_KillProcess(procs[i], true);
                SDL_WaitProcess(procs[i], true, &code);
                code = -2;
                break;
            }
            SDL_Delay(20);
        }
        SDL_DestroyProcess(procs[i]);
        printf("%s  %s %d exited with %d\n", code == 0 ? "ok   " : "FAIL ", i ? "client" : "host", i, code);
        fails += code != 0;
    }
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}

static int run_check(const char *self)
{
    SDL_Process *host = spawn(self, "check-host", 0);
    if (!host)
        return 1;
    int fails = 0;
    PcNetLanHost rooms[8];
    int n = 0;
    if (net_check_find(g_lan_port)) {
        uint64_t start = SDL_GetTicks();
        while ((n = net_check_rooms(rooms, 8)) == 0 && SDL_GetTicks() - start < 8000) {
            net_check_update();
            SDL_Delay(20);
        }
    }
    bool heard = n > 0 && rooms[0].payload_size > 12 && !memcmp(rooms[0].payload + 12, "Check Host", 10);
    printf("%s  the check's room was heard on the LAN port\n", heard ? "ok   " : "FAIL ");
    fails += !heard;
    bool named = heard && net_check_connect(rooms[0].address, rooms[0].port, "Check Guest") &&
                 check_sees("Check Host, ", 8000);
    char status[1024];
    net_check_status(status, sizeof status);
    printf("%s  connected and got the host's name: %s\n", named ? "ok   " : "FAIL ", status);
    fails += !named;
    /* keep answering until the host has seen our name and left */
    int code = -1;
    uint64_t start = SDL_GetTicks();
    while (!SDL_WaitProcess(host, false, &code)) {
        net_check_update();
        if (SDL_GetTicks() - start > 20000) {
            SDL_KillProcess(host, true);
            SDL_WaitProcess(host, true, &code);
            break;
        }
        SDL_Delay(10);
    }
    SDL_DestroyProcess(host);
    printf("%s  the host saw this player's name (exit %d)\n", code == 0 ? "ok   " : "FAIL ", code);
    fails += code != 0;
    net_check_stop();
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
