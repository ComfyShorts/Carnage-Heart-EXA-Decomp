/* See netplay_team_room.h. Hand-written from CNetPlayRecruitTeamParentMngr and
 * CNetPlayRecruitTeamChildMngr; the messages between the PCs are the port's own
 * (the PSP's travel as NET:: notes over its ad hoc links). Places marked "guess" aren't
 * settled by the code and wait for a PPSSPP screenshot of the real screen. */
#include "netplay_team_room.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "battle_pause.h"
#include "netplay_lobby.h"
#include "pad.h"
#include "psp_shim.h"
#include "sound.h"
#include "team_card.h"
#include "team_rules.h"
#include "team_trade.h"
#include "ui.h"

#define S(id) netplay_string(id)

enum {
    S_REGISTER_TEAM = 0x41,   /* the menu's items, and the titles of their screens */
    S_ENTER = 0x42,
    S_ASK_CANCEL_HOST = 0x43, /* the cancel-recruitment question */
    S_ASK_ENTER_HOST = 0x44,
    S_ASK_UNENTER_HOST = 0x45,
    S_ASK_CANCEL_CLIENT = 0x46,
    S_ASK_ENTER_CLIENT = 0x47,
    S_ASK_UNENTER_CLIENT = 0x48,
    S_START_FAILED = 0x55,
    S_UNEDITED = 0x56,        /* the team list's refusals */
    S_UNAVAILABLE = 0x57,
    S_CANT_SELECT = 0x58,
    S_GUIDE_HOST = 0x59,      /* the cancel-registration guide */
    S_GUIDE_CLIENT = 0x5A,
    S_HELP_HOST = 0x5B,       /* the host's item help 0x5B / 0x5C, then 0x5D.. */
    S_HELP_LIST_HOST = 0x5D,
    S_WAIT_ANYONE = 0x5E,
    S_WAIT_OTHERS = 0x5F,
    S_PREPARING_HOST = 0x60,
    S_HELP_CLIENT = 0x61,     /* the client's 0x61 / 0x62, then 0x63.. */
    S_HELP_LIST_CLIENT = 0x63,
    S_WAIT_CLIENT = 0x64,
    S_PREPARING_CLIENT = 0x65,
    S_NO_TEAM_HOST = 0x67,    /* Enter Registration greyed */
    S_NO_TEAM_CLIENT = 0x6B,
};

#define CARD_X 0xBE   /* CTeamDataWnd type 5 (FUN_08ad25f0) */
#define CARD_HOST_Y 0x10
#define CARD_CLIENT_Y 0x79
#define START_TIMEOUT 10.0f /* the port's: the client must answer the start */

typedef enum {
    R_MENU,   /* host mode 5 */
    R_TEAMS,  /* mode 6 (client 8) */
    R_ASK,    /* modes 10 / 0xB / 0xC */
    R_NOTICE, /* mode 0xF and the failures */
    R_WAIT,   /* mode 7 (client 9) */
    R_START,  /* modes 8 / 9 (client 10) */
} RoomState;

enum { ASK_CANCEL, ASK_ENTER, ASK_UNENTER };
enum { ITEM_REGISTER = 0, ITEM_ENTER = 1 };

static struct {
    bool running, host, leave;
    bool go; /* everybody entered: on to the Battle screen */
    SaveKind kind;
    RoomState state, after_notice;
    UiMenu menu;          /* +0xa4 */
    UiAsk ask;            /* +0xb4 / +0xb8 */
    int ask_kind;
    int title;            /* the third title's id, 0 none */
    int team_cursor, team_scroll;
    int my_team;          /* the save's team registered, -1 none */
    bool has_team[NET_MAX_USERS], entered[NET_MAX_USERS];
    bool ready;           /* host: the client answered the start */
    float start_t, t;
    int help_id;          /* the help kept under a question (FUN_089c99a4 keeps it) */
    uint8_t file[TEAM_FILE_SIZE];
} g;

static int my_slot(void) { return netplay_my_slot() < 0 ? 0 : netplay_my_slot(); }

/* The other player's slot: the host sees the room's second user, a client the host. */
static int other_slot(void)
{
    if (!g.host)
        return 0;
    const NetRoom *r = netplay_room();
    return r && r->user_count > 1 ? r->slot[1] : -1;
}

/* The lower card is the client's (+0xac): on the host's screen it shows once a client
 * is in (FUN_089cbc6c), on the client's always. */
static int client_slot(void) { return g.host ? other_slot() : my_slot(); }

static void send_team(int to)
{
    int me = my_slot();
    netplay_send(to, TEAM_MSG_TEAM, g.has_team[me] ? g.file : NULL, g.has_team[me] ? TEAM_FILE_SIZE : 0, true);
}

static void send_entry(int to)
{
    uint8_t v = g.entered[my_slot()];
    netplay_send(to, TEAM_MSG_ENTRY, &v, 1, true);
}

static void clear_slot(int slot)
{
    if (slot < 0 || slot >= NET_MAX_USERS)
        return;
    g.has_team[slot] = g.entered[slot] = false;
    savedata_net_team_clear(slot);
}

static void notice(const char *text, RoomState after)
{
    g.state = R_NOTICE;
    g.after_notice = after;
    ui_ask_open(&g.ask, text, battle_yes_no(true), NULL, 0);
}

static void ask(int kind, int id)
{
    g.ask_kind = kind;
    g.state = R_ASK;
    ui_ask_open(&g.ask, S(id), battle_yes_no(true), battle_yes_no(false), 1);
}

static void open_menu(void)
{
    g.state = R_MENU;
    g.title = 0;
    g.menu.active = true;
}

/* FUN_089c96dc (host) / the client's: Enter Registration needs the player's own card
 * filled, else it is greyed with the no-opponent message (0x67 / 0x6B, the
 * game's text for this case). The client's other greyings wait on its transfer object
 * (0x6C / 0x6D); the port's teams travel as messages, so they don't happen. */
static void grey_items(void)
{
    int base = g.host ? S_HELP_HOST : S_HELP_CLIENT;
    for (int i = 0; i < g.menu.count; i++) {
        g.menu.item[i].disabled = false;
        g.menu.item[i].help = base + i;
    }
    if (g.menu.count > ITEM_ENTER && !g.has_team[my_slot()]) {
        g.menu.item[ITEM_ENTER].disabled = true;
        g.menu.item[ITEM_ENTER].help = g.host ? S_NO_TEAM_HOST : S_NO_TEAM_CLIENT;
    }
}

void team_room_start(SaveKind kind)
{
    memset(&g, 0, sizeof g);
    g.running = true;
    g.kind = kind;
    g.host = netplay_is_host();
    g.my_team = -1;
    for (int s = 0; s < NET_TEAMS; s++)
        savedata_net_team_clear(s);
    /* FUN_089caf2c: CTopMenuWnd at the lobby menu's place, items 0x41 / 0x42 with the
     * help from 0x5B (client 0x61) */
    ui_menu_init(&g.menu, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int i = 0; i < 2; i++)
        ui_menu_add(&g.menu, S(S_REGISTER_TEAM + i), i, (g.host ? S_HELP_HOST : S_HELP_CLIENT) + i, 8, 9);
    grey_items();
    ui_menu_open(&g.menu);
    open_menu();
    SDL_Log("[netplay] Team Recruitment room: %s, slot %d", g.host ? "host" : "client", my_slot());
}

void team_room_event(const NetEvent *ev)
{
    if (!g.running)
        return;
    switch (ev->type) {
    case NET_EVENT_JOINED:
        if (g.host && ev->slot > 0) { /* FUN_089cbc6c: the newcomer gets the host's card */
            clear_slot(ev->slot);
            send_team(ev->slot);
            send_entry(ev->slot);
        }
        break;
    case NET_EVENT_LEFT:
        /* FUN_089c9fcc: the other player's card is emptied */
        clear_slot(ev->slot);
        if (g.host && g.state == R_START) {
            netplay_set_room_state(NET_STATE_OPEN);
            g.entered[my_slot()] = false;
            notice(S(S_START_FAILED), R_MENU);
        }
        break;
    case NET_EVENT_MESSAGE:
        if (ev->slot < 0 || ev->slot >= NET_MAX_USERS)
            break;
        switch (ev->msg_type) {
        case TEAM_MSG_TEAM:
            if (ev->size == TEAM_FILE_SIZE && team_trade_net_install(ev->slot, ev->data)) {
                g.has_team[ev->slot] = true;
                char name[40];
                savedata_team_name(NET_TEAM(ev->slot), name, sizeof name);
                SDL_Log("[netplay] slot %d registered team \"%s\"", ev->slot, name);
            } else {
                if (ev->size)
                    SDL_Log("[netplay] slot %d sent a team that doesn't check out", ev->slot);
                bool entered = g.entered[ev->slot];
                clear_slot(ev->slot);
                g.entered[ev->slot] = entered;
            }
            break;
        case TEAM_MSG_ENTRY:
            if (ev->size >= 1) {
                g.entered[ev->slot] = ev->data[0] != 0;
                SDL_Log("[netplay] slot %d %s", ev->slot, ev->data[0] ? "entered registration" : "is not in registration");
            }
            break;
        case TEAM_MSG_START:
            if (!g.host) { /* the client's mode 10 */
                g.state = R_START;
                g.title = S_ENTER;
                g.start_t = 0;
                netplay_send(0, TEAM_MSG_READY, NULL, 0, true);
            }
            break;
        case TEAM_MSG_READY:
            if (g.host)
                g.ready = true;
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }
}

/* The team list (FUN_089c87e8 / FUN_089c24a8): circle checks the team against the
 * room's rules (FUN_08891fc8 with the rule set at +0x70; the port's rooms have no rule
 * set of their own, so the default: everything allowed, 3 OKEs). A team that fails
 * is refused with 0x56 when unused, else 0x57; a good one goes to the player's card
 * (FUN_089be06c) and the menu comes back. */
static void update_teams(void)
{
    int old = g.team_cursor;
    if (team_card_list_mouse(&g.team_cursor)) {
    } else if (pad_repeat(PSP_CTRL_UP)) {
        g.team_cursor = g.team_cursor > 0 ? g.team_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? SAVE_TEAMS - 1 : 0;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        g.team_cursor = g.team_cursor < SAVE_TEAMS - 1 ? g.team_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.team_cursor;
    }
    if (g.team_cursor != old)
        sound_se(SE_CURSOR, 1.0f);
    if (g.team_cursor < g.team_scroll)
        g.team_scroll = g.team_cursor;
    if (g.team_cursor >= g.team_scroll + TEAM_LIST_ROWS)
        g.team_scroll = g.team_cursor - TEAM_LIST_ROWS + 1;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        open_menu();
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    int t = g.team_cursor;
    if (t < 0 || t >= SAVE_TEAMS) {
        sound_se(SE_ERROR, 1.0f);
        notice(S(S_CANT_SELECT), R_TEAMS);
        return;
    }
    TeamBreach br;
    if (!team_rules_check_team(&br, t, NULL)) {
        sound_se(SE_ERROR, 1.0f);
        notice(S(savedata_team_status(t) == 0 ? S_UNEDITED : S_UNAVAILABLE), R_TEAMS);
        return;
    }
    int me = my_slot();
    if (!team_trade_pack(t, g.file) || !team_trade_net_install(me, g.file)) {
        sound_se(SE_ERROR, 1.0f);
        notice(S(S_CANT_SELECT), R_TEAMS);
        return;
    }
    sound_se(SE_OK, 1.0f);
    g.my_team = t;
    g.has_team[me] = true;
    send_team(NET_TO_ALL);
    char name[40];
    savedata_team_name(t, name, sizeof name);
    SDL_Log("[netplay] registered team %d \"%s\"", t + 1, name);
    open_menu();
}

static void update_menu(void)
{
    grey_items();
    if (ui_menu_input(&g.menu))
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CROSS)) { /* mode 10: the cancel-recruitment question */
        sound_se(SE_CANCEL, 1.0f);
        ask(ASK_CANCEL, g.host ? S_ASK_CANCEL_HOST : S_ASK_CANCEL_CLIENT);
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    const UiMenuItem *it = &g.menu.item[g.menu.cursor];
    if (it->disabled) {
        sound_se(SE_ERROR, 1.0f);
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    if (it->id == ITEM_REGISTER) { /* mode 6: the list over the cards */
        g.state = R_TEAMS;
        g.title = S_REGISTER_TEAM;
        g.menu.active = false;
        if (g.my_team >= 0)
            g.team_cursor = g.my_team;
        if (g.team_cursor < g.team_scroll || g.team_cursor >= g.team_scroll + TEAM_LIST_ROWS)
            g.team_scroll = g.team_cursor > SAVE_TEAMS - TEAM_LIST_ROWS ? SAVE_TEAMS - TEAM_LIST_ROWS : g.team_cursor;
    } else { /* mode 0xB */
        ask(ASK_ENTER, g.host ? S_ASK_ENTER_HOST : S_ASK_ENTER_CLIENT);
    }
}

static void enter_wait(void)
{
    g.state = R_WAIT;
    g.title = S_ENTER;
    g.menu.active = false;
}

/* After the start: CNetPlayGameFlow opens the Battle screen (netplay_battle.c); the
 * room's update reports 2 and the lobby hands over. */
static void started(void)
{
    SDL_Log("[netplay] team room: both teams registered, the game starts");
    /* each team's OKEs are its player's (the user record's card list) */
    for (int slot = 0; slot < NET_TEAMS; slot++)
        for (int k = 0; k < TEAM_MEMBERS; k++)
            savedata_net_card_set_owner(slot, k, slot < NET_MAX_USERS && g.has_team[slot] ? slot : -1);
    g.go = true;
}

int team_room_update(float dt)
{
    if (!g.running)
        return 0;
    g.t += dt;
    int me = my_slot();
    ui_menu_update(&g.menu, dt);
    g.menu.active = g.state == R_MENU; /* a window over it takes the keys */
    switch (g.state) {
    case R_MENU:
        update_menu();
        break;
    case R_TEAMS:
        update_teams();
        break;
    case R_ASK: {
        int a = ui_ask_update(&g.ask, dt);
        if (a < 0)
            break;
        sound_se(a ? SE_OK : SE_CANCEL, 1.0f);
        if (g.ask_kind == ASK_CANCEL) {
            if (a) { /* mode 1: the room ends (host) or is left (client) */
                g.running = false;
                return 0;
            }
            open_menu();
        } else if (g.ask_kind == ASK_ENTER) {
            if (a) { /* FUN_089c8e8c: the user's state 3 (client 6), told to the room */
                g.entered[me] = true;
                send_entry(NET_TO_ALL);
                enter_wait();
            } else {
                open_menu();
            }
        } else {
            if (a) {
                g.entered[me] = false;
                send_entry(NET_TO_ALL);
                open_menu();
            } else {
                enter_wait();
            }
        }
        break;
    }
    case R_NOTICE:
        if (ui_ask_update(&g.ask, dt) >= 0) {
            sound_se(SE_CANCEL, 1.0f);
            if (g.after_notice == R_TEAMS)
                g.state = R_TEAMS;
            else
                open_menu();
        }
        break;
    case R_WAIT: {
        /* FUN_089c8a08: the host starts when the client has entered (its state 6) */
        int other = other_slot();
        if (g.host && other >= 0 && g.entered[other] && g.has_team[other]) {
            g.state = R_START;
            g.ready = false;
            g.start_t = 0;
            netplay_set_room_state(NET_STATE_CLOSED);
            netplay_send(other, TEAM_MSG_START, NULL, 0, true);
            break;
        }
        if (pad_pressed(PSP_CTRL_CROSS)) { /* mode 0xC: the cancel-registering question */
            sound_se(SE_CANCEL, 1.0f);
            ask(ASK_UNENTER, g.host ? S_ASK_UNENTER_HOST : S_ASK_UNENTER_CLIENT);
            g.title = S_ENTER;
        }
        break;
    }
    case R_START:
        g.start_t += dt;
        if (g.host) {
            if (g.ready && g.start_t > 0.5f) {
                started();
            } else if (g.start_t > START_TIMEOUT) { /* FUN_089c8b4c's time-out: 0x55 */
                netplay_set_room_state(NET_STATE_OPEN);
                g.entered[me] = false;
                send_entry(NET_TO_ALL);
                notice(S(S_START_FAILED), R_MENU);
            }
        } else if (g.start_t > 0.5f) {
            started();
        }
        break;
    }
    return !g.running ? 0 : g.go ? 2 : 1;
}

/* ---- drawing ---- */

void team_room_draw(void)
{
    if (!g.running)
        return;
    ui_menu_draw(&g.menu);
    if (g.state == R_TEAMS || (g.state == R_NOTICE && g.after_notice == R_TEAMS)) {
        team_card_list_draw(g.team_cursor, g.team_scroll, g.state == R_TEAMS); /* +0xb0 (FUN_08acdc38) */
    } else {
        /* +0xa8 the host's card, +0xac the client's (type 5, sub-type 1: lit, no
         * number) */
        team_card_draw(g.has_team[0] ? NET_TEAM(0) : -1, 0, TEAM_CARD_TOP, CARD_X, CARD_HOST_Y, true);
        int c = client_slot();
        if (c > 0)
            team_card_draw(g.has_team[c] ? NET_TEAM(c) : -1, 0, TEAM_CARD_TOP, CARD_X, CARD_CLIENT_Y, true);
    }
    if (g.state == R_ASK || g.state == R_NOTICE)
        ui_ask_draw(&g.ask);
}

const char *team_room_title(void)
{
    return g.running && g.title ? S(g.title) : NULL;
}

/* FUN_089c99a4 (host) / the client's: the item's help on the menu, 0x5D / 0x63 on the
 * list, and the waiting texts; under a question the help stays as it was. The ids
 * 0x66-0x6D are drawn in the help window's red (FUN_088ffe94(.., 1)). */
const char *team_room_help(int *kind)
{
    if (!g.running)
        return NULL;
    int id = g.help_id;
    switch (g.state) {
    case R_MENU:
        id = g.menu.count ? g.menu.item[g.menu.cursor].help : -1;
        break;
    case R_TEAMS:
        id = g.host ? S_HELP_LIST_HOST : S_HELP_LIST_CLIENT;
        break;
    case R_WAIT: {
        int other = other_slot();
        if (g.host)
            id = other < 0 ? S_WAIT_ANYONE : g.entered[other] ? S_PREPARING_HOST : S_WAIT_OTHERS;
        else
            id = g.entered[0] ? S_PREPARING_CLIENT : S_WAIT_CLIENT;
        break;
    }
    case R_START:
        id = g.host ? S_PREPARING_HOST : S_PREPARING_CLIENT;
        break;
    default:
        break;
    }
    g.help_id = id;
    if (kind)
        *kind = id >= 0x66 && id <= 0x6D ? UI_HELP_ERROR : UI_HELP_NORMAL;
    return id > 0 ? S(id) : NULL;
}

/* FUN_089cbc6c: while waiting, the cancel-registration guide until the other
 * player has entered (the cancel itself is on the PSP's cancel button, 0x4000, as the
 * code reads it). */
const char *team_room_guide(void)
{
    if (!g.running || g.state != R_WAIT)
        return NULL;
    if (g.host) {
        int other = other_slot();
        return other >= 0 && g.entered[other] ? NULL : S(S_GUIDE_HOST);
    }
    return S(S_GUIDE_CLIENT);
}
