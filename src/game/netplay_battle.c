/* Network Play after the room: the session on the Battle screen. See netplay_battle.h
 * and docs/network-play.md section 3.4. */
#include "netplay_battle.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "netplay_lobby.h"
#include "netplay_net.h"

/* CNetPlayString ids (docs/network-play.md 3.1) */
enum {
    S_HOST_ENDED = 0x06,    /* "Wireless play has ended. Return to Title Screen." */
    S_DISCONNECTED = 0x0B,  /* "Communication has been disconnected. ..." */
    S_ALL_GONE = 0x0D,      /* "Disconnected from all players. ..." */
    S_PLAYER_GONE = 0xB1,   /* "Player %s is disconnected." */
};

static struct {
    bool active, host;
    char names[NET_MAX_USERS][NET_NAME_MAX]; /* by slot, for the notice */
    uint8_t sent[NETBATTLE_UI_MAX];
    size_t sent_size;
    bool resend;
    uint8_t got[NETBATTLE_UI_MAX];
    size_t got_size;
    bool got_new;
    char notice[160];
    bool has_notice, notice_ends;
} g;

static void keep_names(void)
{
    const NetRoom *r = netplay_room();
    if (!r)
        return;
    for (int i = 0; i < r->user_count; i++)
        if (r->slot[i] < NET_MAX_USERS)
            SDL_strlcpy(g.names[r->slot[i]], r->users[i].name, NET_NAME_MAX);
}

static void set_notice(int id, const char *name, bool ends)
{
    if (g.notice_ends) /* Network Play is already over: that notice stays */
        return;
    const char *fmt = netplay_string(id);
    if (name && SDL_strstr(fmt, "%s"))
        SDL_snprintf(g.notice, sizeof g.notice, fmt, name);
    else
        SDL_strlcpy(g.notice, fmt, sizeof g.notice);
    g.has_notice = true;
    g.notice_ends = g.notice_ends || ends;
}

void netplay_battle_begin(void)
{
    memset(&g, 0, sizeof g);
    g.active = netplay_active();
    g.host = netplay_is_host();
    keep_names();
    if (g.active && !g.host) /* ask for the host's screen at once */
        netplay_send(0, NETBATTLE_MSG_ASK, NULL, 0, true);
    SDL_Log("[netplay] Battle screen: %s, slot %d", g.host ? "host" : "client", netplay_my_slot());
}

bool netplay_battle_active(void) { return g.active; }
bool netplay_battle_host(void) { return g.active && g.host; }

static int others(void)
{
    const NetRoom *r = netplay_room();
    return r ? r->user_count - 1 : 0;
}

void netplay_battle_update(void)
{
    if (!g.active)
        return;
    NetEvent ev;
    while (netplay_poll(&ev)) {
        switch (ev.type) {
        case NET_EVENT_ROOM:
            keep_names();
            break;
        case NET_EVENT_LEFT:
            if (!g.host && ev.slot == 0) {
                SDL_Log("[netplay] the host is gone");
                set_notice(S_DISCONNECTED, NULL, true);
            } else if (ev.slot >= 0 && ev.slot < NET_MAX_USERS) {
                SDL_Log("[netplay] slot %d (%s) left", ev.slot, g.names[ev.slot]);
                if (g.host && others() <= 0)
                    set_notice(S_ALL_GONE, NULL, true);
                else
                    set_notice(S_PLAYER_GONE, g.names[ev.slot], false);
            }
            break;
        case NET_EVENT_FAILED:
            set_notice(S_DISCONNECTED, NULL, true);
            break;
        case NET_EVENT_MESSAGE:
            if (ev.msg_type == NETBATTLE_MSG_UI && !g.host && ev.slot == 0 && ev.size <= NETBATTLE_UI_MAX) {
                memcpy(g.got, ev.data, ev.size);
                g.got_size = ev.size;
                g.got_new = true;
            } else if (ev.msg_type == NETBATTLE_MSG_END && !g.host && ev.slot == 0) {
                SDL_Log("[netplay] the host ended Network Play");
                set_notice(S_HOST_ENDED, NULL, true);
            } else if (ev.msg_type == NETBATTLE_MSG_ASK && g.host) {
                if (g.sent_size)
                    netplay_send(ev.slot, NETBATTLE_MSG_UI, g.sent, g.sent_size, true);
            }
            break;
        default:
            break;
        }
    }
    if (!netplay_active() && !g.notice_ends)
        set_notice(S_DISCONNECTED, NULL, true);
}

void netplay_battle_send_ui(const void *state, size_t size)
{
    if (!g.active || !g.host || size > NETBATTLE_UI_MAX)
        return;
    if (size == g.sent_size && !memcmp(state, g.sent, size) && !g.resend)
        return;
    memcpy(g.sent, state, size);
    g.sent_size = size;
    g.resend = false;
    netplay_send(NET_TO_ALL, NETBATTLE_MSG_UI, state, size, true);
}

bool netplay_battle_take_ui(void *state, size_t size)
{
    if (!g.got_new)
        return false;
    g.got_new = false;
    memset(state, 0, size);
    memcpy(state, g.got, g.got_size < size ? g.got_size : size);
    return true;
}

const char *netplay_battle_take_notice(bool *ends)
{
    if (!g.has_notice)
        return NULL;
    g.has_notice = false;
    if (ends)
        *ends = g.notice_ends;
    return g.notice;
}

void netplay_battle_end_play(void)
{
    if (g.active && g.host)
        netplay_send(NET_TO_ALL, NETBATTLE_MSG_END, NULL, 0, true);
}

void netplay_battle_close(void)
{
    if (!g.active)
        return;
    /* Let what is queued (the END message) go out before the link closes: the
     * transport sends while it is serviced, and closing drops what is still queued. */
    for (int i = 0; i < 10 && netplay_active(); i++) {
        NetEvent ev;
        while (netplay_poll(&ev))
            ;
        SDL_Delay(20);
    }
    netplay_leave();
    g.active = false;
    SDL_Log("[netplay] Network Play ended");
}
