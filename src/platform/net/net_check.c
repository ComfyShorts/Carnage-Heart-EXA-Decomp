/* The F1 Network page's connection check: see net_check.h. */
#include "net_check.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#define ROOM_TAG "CHEXA-CHECK "
#define NAME_TAG "NAME:"

static int g_state;
static PcNet *g_net;
static PcNetLan *g_lan;
static char g_me[40];
static char g_names[PCNET_MAX_PEERS][40];
static char g_last[200];

static void say(const char *fmt, const char *arg)
{
    snprintf(g_last, sizeof g_last, fmt, arg);
    SDL_Log("[net] check: %s", g_last);
}

static void close_all(void)
{
    if (g_net)
        pcnet_close(g_net);
    if (g_lan)
        pcnet_lan_close(g_lan);
    g_net = NULL;
    g_lan = NULL;
    memset(g_names, 0, sizeof g_names);
    g_state = NET_CHECK_OFF;
}

void net_check_stop(void)
{
    if (g_state != NET_CHECK_OFF)
        say("%s", "stopped");
    close_all();
}

bool net_check_host(uint16_t port, uint16_t lan_port, const char *name)
{
    net_check_stop();
    snprintf(g_me, sizeof g_me, "%s", name);
    g_net = pcnet_host(port, PCNET_MAX_PEERS);
    if (!g_net) {
        say("%s", pcnet_error());
        return false;
    }
    g_lan = pcnet_lan_open(lan_port, false);
    if (g_lan) {
        char room[sizeof ROOM_TAG + sizeof g_me];
        int n = snprintf(room, sizeof room, ROOM_TAG "%s", g_me);
        pcnet_lan_announce(g_lan, port, room, (size_t)n);
    }
    g_state = NET_CHECK_HOSTING;
    say("%s", g_lan ? "waiting for players (announced on the local network)"
                    : "waiting for players (can't announce on the local network)");
    return true;
}

bool net_check_find(uint16_t lan_port)
{
    net_check_stop();
    g_lan = pcnet_lan_open(lan_port, true);
    if (!g_lan) {
        say("%s", pcnet_error());
        return false;
    }
    g_state = NET_CHECK_FINDING;
    say("%s", "looking for games on the local network");
    return true;
}

bool net_check_connect(const char *address, uint16_t port, const char *name)
{
    net_check_stop();
    snprintf(g_me, sizeof g_me, "%s", name);
    g_net = pcnet_connect(address, port);
    if (!g_net) {
        say("%s", pcnet_error());
        return false;
    }
    g_state = NET_CHECK_CONNECTING;
    say("connecting to %s...", address);
    return true;
}

int net_check_state(void) { return g_state; }

static void send_name(int peer)
{
    char m[sizeof NAME_TAG + sizeof g_me];
    int n = snprintf(m, sizeof m, NAME_TAG "%s", g_me);
    pcnet_send(g_net, peer, PCNET_RELIABLE, m, (size_t)n);
}

void net_check_update(void)
{
    if (g_lan)
        pcnet_lan_update(g_lan);
    if (!g_net)
        return;
    PcNetEvent ev;
    while (pcnet_poll(g_net, &ev, 0)) {
        if (ev.peer < 0 || ev.peer >= PCNET_MAX_PEERS)
            continue;
        switch (ev.type) {
        case PCNET_EVENT_CONNECT:
            snprintf(g_names[ev.peer], sizeof g_names[ev.peer], "(name not received yet)");
            send_name(ev.peer);
            if (g_state == NET_CHECK_CONNECTING) {
                g_state = NET_CHECK_CONNECTED;
                say("%s", "connected");
            } else
                say("%s", "a player joined");
            break;
        case PCNET_EVENT_DISCONNECT:
            g_names[ev.peer][0] = 0;
            if (g_state == NET_CHECK_CONNECTING) {
                say("%s", "no answer: check the address, the port and the host's firewall");
                close_all();
                return;
            }
            if (g_state == NET_CHECK_CONNECTED) {
                say("%s", "the host left");
                close_all();
                return;
            }
            say("%s", "a player left");
            break;
        case PCNET_EVENT_RECEIVE:
            if (ev.channel == PCNET_RELIABLE && ev.size > sizeof NAME_TAG - 1 &&
                !memcmp(ev.data, NAME_TAG, sizeof NAME_TAG - 1)) {
                size_t n = ev.size - (sizeof NAME_TAG - 1);
                if (n >= sizeof g_names[0])
                    n = sizeof g_names[0] - 1;
                memcpy(g_names[ev.peer], ev.data + sizeof NAME_TAG - 1, n);
                g_names[ev.peer][n] = 0;
            }
            break;
        default:
            break;
        }
    }
    pcnet_flush(g_net);
}

int net_check_rooms(PcNetLanHost *out, int max)
{
    if (g_state != NET_CHECK_FINDING || !g_lan)
        return 0;
    PcNetLanHost all[PCNET_LAN_MAX_HOSTS];
    int n = pcnet_lan_hosts(g_lan, all, PCNET_LAN_MAX_HOSTS), k = 0;
    for (int i = 0; i < n && k < max; i++)
        if (all[i].payload_size >= sizeof ROOM_TAG - 1 && !memcmp(all[i].payload, ROOM_TAG, sizeof ROOM_TAG - 1))
            out[k++] = all[i];
    return k;
}

size_t net_check_status(char *buf, size_t size)
{
    size_t len = 0;
    if (!size)
        return 0;
    buf[0] = 0;
    for (int p = 0; g_net && p < PCNET_MAX_PEERS; p++) {
        if (!pcnet_peer_connected(g_net, p))
            continue;
        char addr[PCNET_ADDRESS_MAX];
        int n = snprintf(buf + len, size - len, "%s, %s, ping %u ms\n", g_names[p][0] ? g_names[p] : "?",
                         pcnet_peer_address(g_net, p, addr, sizeof addr), (unsigned)pcnet_peer_ping(g_net, p));
        if (n < 0 || (size_t)n >= size - len)
            return len;
        len += (size_t)n;
    }
    int n = snprintf(buf + len, size - len, "%s", g_last);
    if (n > 0 && (size_t)n < size - len)
        len += (size_t)n;
    return len;
}
