/* See netplay_lobby.h. Hand-written from CNetPlayLobbyMngr and CNetPlayRecruitLobbyWnd;
 * the network underneath is the port's own (netplay_net.c), not the PSP's ad hoc
 * calls. Places marked "guess" aren't settled by the code and wait for a PPSSPP
 * screenshot of the real screens. */
#include "netplay_lobby.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_pause.h"
#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "menu_title.h"
#include "netplay_net.h"
#include "netplay_member_room.h"
#include "netplay_team_room.h"
#include "pad.h"
#include "psp_shim.h"
#include "render.h"
#include "settings.h"
#include "sound.h"
#include "team_trade.h"
#include "ui.h"

/* ---- texts (CNetPlayString) ---- */

#define T_NETPLAY_STRINGS 0x0047F578u /* 0x08c83578: char *[0xB9] */
#define NETPLAY_STRING_COUNT 0xB9

enum {
    S_TITLE = 0x02,          /* "Network Play" */
    S_TITLE_TEAM = 0x03,     /* the rooms' titles */
    S_TITLE_MEMBER = 0x04,
    S_EMPTY_NAME = 0x22,     /* an empty seat on a plate */
    S_MENU = 0x13,           /* Enter Room / Recruit Team / Recruit Member */
    S_MENU_HELP = 0x23,
    S_NORMAL_ROOM = 0x16,    /* and 0x17 High Speed Room */
    S_END_ASK = 0x18,
    S_JOIN_TEAM_ASK = 0x19,
    S_JOIN_MEMBER_ASK = 0x1A,
    S_NO_TEAM = 0x1C,        /* the start-up notices */
    S_NO_PROGRESS = 0x1D,
    S_FINISHED = 0x1E,       /* the join refusals */
    S_FULL = 0x1F,
    S_TEAM_NEEDED = 0x20,
    S_LIST_HELP = 0x26,      /* + 2 * kind + speed */
    S_CREATE_HELP = 0x2A,    /* + kind + 2 * speed */
    S_NO_ROOMS = 0x2E,
    S_NO_TEAM_ITEM = 0x36,
    S_STORY_TEAM_ITEM = 0x37,
    S_STORY_MEMBER_ITEM = 0x38,
    S_UNAVAILABLE = 0x39,
    S_TEAM_CANCEL_HOST = 0x43,
    S_TEAM_CANCEL_CLIENT = 0x46,
    S_TEAM_DISBANDED = 0x4E,
    S_TEAM_WAIT_HOST = 0x5E,
    S_TEAM_WAIT_CLIENT = 0x5F,
    S_MEMBER_CANCEL_HOST = 0x72,
    S_MEMBER_CANCEL_CLIENT = 0x76,
    S_MEMBER_DISBANDED = 0x7F,
    S_MEMBER_WAIT_HOST = 0x9D,
    S_MEMBER_WAIT_CLIENT = 0x9E,
};

const char *netplay_string(int id)
{
    /* FUN_089d3574: an id out of range is string 1 ("<<Error>>"). */
    if (id < 0 || id >= NETPLAY_STRING_COUNT)
        id = 1;
    uint32_t p = gamedata_word(T_NETPLAY_STRINGS + 4u * (uint32_t)id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    const char *s = p ? gamedata_string(p) : NULL;
    return s ? s : "";
}

#define S(id) netplay_string(id)

/* ---- the room plate (CNetPlayRecruitLobbyPlate, FUN_0898e654) ---- */

#define PLATE_W 0xAE        /* FUN_0898dfe8 */
#define PLATE_TOP 0x1D      /* the header picture's height: the body starts here */
#define PLATE_BOTTOM_H 0x0C
#define PLATE_LINE 12       /* the names' style (0x08c83518): font 0, 6 / 12 / 12, gap 3 */
#define LIST_X 0x84         /* CNetPlayRecruitLobbyWnd's first plate (FUN_089907cc) */
#define LIST_Y 0x1A
#define LIST_COL 0xAE
#define LIST_ROW 0x43
#define LIST_ROWS 3         /* rows that fit above the help window (port) */

enum { PART_LC_CUR = 0xB6, PART_PLATE_BODY = 0xCD, PART_PLATE_BOTTOM = 0xCE, PART_ROOM_A = 0x2CE };

/* FUN_0898e4f8: the name rows' height for `others` seats besides the host. */
static int rows_height(int others)
{
    int v = (PLATE_LINE * (others + 1) + others + 1) / 2;
    return (v & 1) == 0 ? v * 2 + 2 : v * 2;
}

int netplay_plate_height(int kind)
{
    return rows_height(netplay_room_capacity(kind) - 1) + 0x2C;
}

/* FUN_0898e554: bf_tra_room a / b (Team Recruitment) or c / d (Member), "2" for a
 * High Speed room; b / d when the host loaded Battle Data (its record +0x40): the
 * pictures say "Story Mode" / "Battle Mode". */
static int plate_part(const NetRoom *r)
{
    int base = r->kind == NET_ROOM_TEAM ? 0 : 4; /* a, c */
    if (r->user_count > 0 && r->users[0].battle_save)
        base += 2; /* b, d */
    return PART_ROOM_A + base + (r->speed == NET_SPEED_HIGH ? 1 : 0);
}

static TextStyle name_style(float alpha)
{
    /* FUN_0898e90c, colour the game's colour 0xB (FUN_0898e07c). */
    return text_style(0, 6, 12, 12, 0, 3, ui_game_color(0xB, (int)(alpha * 255.0f)), 0);
}

static void plate_draw(const NetRoom *r, int x, int y, float alpha)
{
    int others = netplay_room_capacity(r->kind) - 1;
    int rows = rows_height(others);
    Picture *head = ui_part(plate_part(r));
    if (head)
        picture_draw(head, x, y, 0, BLEND_ALPHA, (uint32_t)(alpha * 255.0f) << 24 | 0xFFFFFF, 0, 0);
    /* FUN_08ae3c3c (left 3, right 6) and FUN_08ae3a50 (left 5, right 8). */
    ui_frame4(ui_part(PART_PLATE_BODY), x, y + PLATE_TOP, PLATE_W, rows, 3, 0, 6, 0);
    ui_frame4(ui_part(PART_PLATE_BOTTOM), x, y + PLATE_TOP + rows, PLATE_W, PLATE_BOTTOM_H, 5, 0, 8, 0);
    TextStyle st = name_style(alpha);
    /* The host at +0x20 (FUN_0898e07c), the seats under it 13 apart (FUN_0898e204);
     * an empty seat draws string 0x22, which is only line breaks. */
    const char *host = r->user_count > 0 ? r->users[0].name : S(S_EMPTY_NAME);
    ui_text(host, &st, x + 4, y + 0x20, 1.0f);
    int ty = y + PLATE_LINE + 0x21;
    for (int i = 1; i <= others; i++, ty += PLATE_LINE + 1)
        if (i < r->user_count)
            ui_text(r->users[i].name, &st, x + 4, ty, 1.0f);
}

/* ---- the lobby ---- */

static void lobby_draw(void *ctx);

typedef enum {
    L_NOTICE,      /* a one-button notice (modes 0xC / 0xE) */
    L_MENU,        /* mode 6 */
    L_SPEED,       /* modes 8 / 9: Normal Room / High Speed Room */
    L_LIST,        /* mode 7 */
    L_ASK,         /* modes 10 / 0xB: End wireless play? / Join ...? */
    L_JOINING,     /* the port: connecting to a host */
    L_ROOM,        /* in a room (the rooms' screens are PR 5b / 5c) */
    L_ROOM_ASK,    /* leave the room? */
} LobbyState;

enum { ASK_END, ASK_JOIN, ASK_LEAVE };
enum { MENU_ENTER = 0, MENU_TEAM = 1, MENU_MEMBER = 2 };

#define MAX_ROOMS 16

static struct {
    bool running, drawn;
    LobbyState state, after_notice;
    SaveKind save_kind;
    int teams;            /* +0x58: teams with members */
    bool story_locked;    /* +0x60 */
    UiMenu menu;          /* +0x70 */
    UiPopup speed;        /* +0x74 */
    UiAsk ask;            /* +0x7C / +0x80 */
    int ask_kind;
    int notice_chain;     /* the start-up notices still to show (FUN_089841e4) */
    const char *notice_text;
    char text_buf[256];   /* a port text with a value in it */
    NetRoom rooms[MAX_ROOMS];
    int room_count;
    int team_rooms[MAX_ROOMS], member_rooms[MAX_ROOMS];
    int team_count, member_count;
    int col, row, top;    /* the list's cursor (+0xCC / +0xD0) and first row shown */
    NetRoom join;         /* the room asked about */
    int create_kind;
    bool lobby_open;
    bool team_room;       /* L_ROOM is the Team Recruitment room's screen */
    bool member_room;     /* L_ROOM is the Member Recruitment room's screen */
    bool game;            /* the room started the game: netplay_battle.c goes on */
    float t;
} g;

static void lobby_listen(bool on)
{
    if (on && !g.lobby_open)
        g.lobby_open = netplay_lobby_open((uint16_t)g_settings.net_lan_port);
    else if (!on && g.lobby_open) {
        netplay_lobby_close();
        g.lobby_open = false;
    }
}

static void notice(const char *text, LobbyState after)
{
    g.notice_text = text;
    g.after_notice = after;
    g.state = L_NOTICE;
    ui_ask_open(&g.ask, text, battle_yes_no(true), NULL, 0);
}

static void ask(int kind, const char *text)
{
    g.ask_kind = kind;
    ui_ask_open(&g.ask, text, battle_yes_no(true), battle_yes_no(false), 1);
}

/* FUN_08984cd0's counts: teams that are used and have members (+0x58). */
static int count_teams(void)
{
    int n = 0;
    for (int t = 0; t < SAVE_TEAMS; t++) {
        uint32_t status;
        memcpy(&status, g_save.db.team[t], 4);
        if (status != 0 && team_trade_has_members(g_save.db.team[t]))
            n++;
    }
    return n;
}

/* +0x60 for a Story save: the scenario table (CScenarioInfoDataBase, 0x28 bytes a
 * step at 0x08c2a34c) says the step doesn't allow it (two words, FUN_08a698e4 /
 * FUN_08a699e4), or a lesson is being taken. The notice (0x1D) asks for Chapter 14. */
static bool story_locked(void)
{
    int step = savedata_story_step();
    if (step < 0 || step > 0x55)
        return true;
    uint32_t a = gamedata_word(0x0042634Cu + 0x28u * (uint32_t)step, 1);
    uint32_t b = gamedata_word(0x00426354u + 0x28u * (uint32_t)step, 1);
    return a != 0 || b != 0 || savedata_lesson_current() >= 0;
}

/* The items' greying and help (FUN_08984cd0), redone each frame for Enter Room. */
static void grey_items(void)
{
    for (int i = 0; i < g.menu.count; i++) {
        g.menu.item[i].disabled = false;
        g.menu.item[i].help = S_MENU_HELP + i;
    }
    /* Enter Room: greyed with 0x2E until a room is heard (the item starts greyed;
     * the room list's own check is FUN_0898f96c). */
    if (g.room_count == 0) {
        g.menu.item[MENU_ENTER].disabled = true;
        g.menu.item[MENU_ENTER].help = S_NO_ROOMS;
    }
    if (g.teams < 1) {
        g.menu.item[MENU_TEAM].disabled = true;
        g.menu.item[MENU_TEAM].help = S_NO_TEAM_ITEM;
    }
    if (g.story_locked) {
        g.menu.item[MENU_TEAM].disabled = true;
        g.menu.item[MENU_TEAM].help = S_STORY_TEAM_ITEM;
        g.menu.item[MENU_MEMBER].disabled = true;
        g.menu.item[MENU_MEMBER].help = S_STORY_MEMBER_ITEM;
    }
}

static void build_menu(void)
{
    /* CTopMenuWnd at (0, title + 4) with bf_menb2 / bf_menl2 (parts 8 / 9), as the
     * lobby builds it (FUN_08984cd0): the text and the help from 0x13 / 0x23 on. */
    int cursor = g.menu.count ? g.menu.cursor : 0;
    ui_menu_init(&g.menu, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int i = 0; i < 3; i++)
        ui_menu_add(&g.menu, S(S_MENU + i), i, S_MENU_HELP + i, 8, 9);
    grey_items();
    g.menu.cursor = cursor;
}

static void open_menu(void)
{
    g.team_room = false;
    g.member_room = false;
    lobby_listen(true);
    g.state = L_MENU;
    if (g.menu.count == 0) { /* made once; the list and questions open over it */
        build_menu();
        ui_menu_open(&g.menu);
    }
    g.menu.active = true;
}

/* FUN_089841e4: the start-up notices one after another, then the menu. */
static void next_start_notice(void)
{
    while (g.notice_chain) {
        int id = g.notice_chain == 2 ? S_NO_TEAM : S_NO_PROGRESS;
        g.notice_chain--;
        if ((id == S_NO_TEAM && g.teams < 1) || (id == S_NO_PROGRESS && g.story_locked)) {
            notice(S(id), L_MENU);
            return;
        }
    }
    open_menu();
}

static void refresh_rooms(void)
{
    g.room_count = g.lobby_open ? netplay_lobby_rooms(g.rooms, MAX_ROOMS, -1) : 0;
    g.team_count = g.member_count = 0;
    for (int i = 0; i < g.room_count; i++) {
        if (g.rooms[i].kind == NET_ROOM_TEAM)
            g.team_rooms[g.team_count++] = i;
        else
            g.member_rooms[g.member_count++] = i;
    }
}

/* The plate under the list's cursor: column 0 the team rooms, column 1 the member
 * rooms (guess: two lists, +0xA8 and +0xB8, drawn side by side). */
static const NetRoom *list_room(void)
{
    if (g.col == 0)
        return g.row < g.team_count ? &g.rooms[g.team_rooms[g.row]] : NULL;
    return g.row < g.member_count ? &g.rooms[g.member_rooms[g.row]] : NULL;
}

static int column_count(int col) { return col == 0 ? g.team_count : g.member_count; }

static void list_clamp(void)
{
    if (column_count(g.col) == 0)
        g.col = !g.col;
    int n = column_count(g.col);
    if (g.row >= n)
        g.row = n > 0 ? n - 1 : 0;
    int shown = g.col == 0 ? LIST_ROWS : 1;
    if (g.row < g.top)
        g.top = g.row;
    if (g.row >= g.top + shown)
        g.top = g.row - shown + 1;
}

static void start_room(void)
{
    g.state = L_ROOM;
    const NetRoom *r = netplay_room();
    bool team = r && r->kind == NET_ROOM_TEAM;
    SDL_Log("[netplay] in %s room %u as slot %d (%s)", team ? "a Team Recruitment" : "a Member Recruitment",
            r ? (unsigned)r->number : 0, netplay_my_slot(), netplay_is_host() ? "host" : "client");
    g.team_room = team;
    g.member_room = r && !team;
    if (g.team_room)
        team_room_start(g.save_kind);
    else if (g.member_room)
        member_room_start(g.save_kind);
}

static void local_user(NetUser *me)
{
    netplay_local_user(me);
    me->battle_save = g.save_kind == SAVE_BATTLE;
}

static void create_room(int speed)
{
    NetUser me;
    local_user(&me);
    lobby_listen(false);
    if (!netplay_host(&me, g.create_kind, speed, (uint16_t)g_settings.net_port, (uint16_t)g_settings.net_lan_port)) {
        SDL_snprintf(g.text_buf, sizeof g.text_buf, "Can't open UDP port %d: %s", g_settings.net_port, pcnet_error());
        notice(g.text_buf, L_MENU); /* port text: the PSP has no such failure */
        return;
    }
    start_room();
}

static void join_room(const NetRoom *r, const char *address, uint16_t port)
{
    NetUser me;
    local_user(&me);
    lobby_listen(false);
    if (!netplay_join(&me, address, port, r ? r->number : 0, NET_SPEED_ANY)) {
        notice(S(S_UNAVAILABLE), L_MENU);
        return;
    }
    g.state = L_JOINING;
}

/* The refusal notices (FUN_08983b34 / FUN_08983fa8's 0x1E / 0x1F, and the port's
 * own for another build). */
static const char *refusal_text(int reason)
{
    switch (reason) {
    case NET_REFUSE_FULL: return S(S_FULL);
    case NET_REFUSE_CLOSED: return S(S_FINISHED);
    case NET_REFUSE_BUILD:
        return "This room was made by another build of the PC port.\n"
               "Both PCs need the same build to play together.";
    default: return S(S_UNAVAILABLE);
    }
}

void netplay_lobby_start(SaveKind kind)
{
    memset(&g, 0, sizeof g);
    g.running = true;
    g.save_kind = kind;
    g.teams = count_teams();
    g.story_locked = kind == SAVE_STORY && story_locked();
    menu_title_reset();
    render_add_node(render_instance(), 2, lobby_draw, &g);
    g.drawn = true;
    SDL_Log("[netplay] lobby: %s save, %d team(s) with members, %s", kind == SAVE_STORY ? "Story" : "Battle",
            g.teams, g.story_locked ? "Story step doesn't allow rooms" : "rooms allowed");
    lobby_listen(true);
    /* FUN_08984cd0: a PSP-1000 is told 0x1B first; a PC never is. */
    g.notice_chain = 2;
    next_start_notice();
}

static void close_lobby(void)
{
    lobby_listen(false);
    if (g.drawn)
        render_remove_node(render_instance(), &g);
    g.drawn = false;
    g.running = false;
    menu_title_reset();
}

static void end_lobby(void)
{
    netplay_leave();
    close_lobby();
}

static void update_menu(void)
{
    grey_items();
    if (ui_menu_input(&g.menu))
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CROSS)) { /* mode 10, string 0x18 */
        sound_se(SE_CANCEL, 1.0f);
        g.state = L_ASK;
        ask(ASK_END, S(S_END_ASK));
        return;
    }
    if (pad_pressed(PSP_CTRL_TRIANGLE)) { /* the port's Connect by Address */
        const char *addr = g_settings.net_last_address;
        if (!addr[0]) {
            sound_se(SE_ERROR, 1.0f);
            notice("No address to connect to.\nType one on the F1 menu's Network page first.", L_MENU);
            return;
        }
        sound_se(SE_DECIDE, 1.0f);
        SDL_Log("[netplay] Connect by Address: %s port %d", addr, g_settings.net_port);
        join_room(NULL, addr, (uint16_t)g_settings.net_port);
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
    if (it->id == MENU_ENTER) {
        g.col = g.team_count ? 0 : 1;
        g.row = g.top = 0;
        g.state = L_LIST;
        return;
    }
    /* FUN_08985404 / FUN_0898566c: the list beside the item, 0x78 wide. */
    g.create_kind = it->id == MENU_TEAM ? NET_ROOM_TEAM : NET_ROOM_MEMBER;
    int y = g.menu.y + g.menu.pitch * g.menu.cursor;
    ui_popup_init(&g.speed, 0x78 - 1, y - 2, 0x78);
    g.speed.frame_part = 0x99;
    g.speed.text_dx = 5;
    ui_popup_add(&g.speed, S(S_NORMAL_ROOM), S_CREATE_HELP + g.create_kind);
    ui_popup_add(&g.speed, S(S_NORMAL_ROOM + 1), S_CREATE_HELP + g.create_kind + 2);
    g.state = L_SPEED;
}

static void update_list(void)
{
    if (g.room_count == 0) { /* FUN_08983b34: no rooms left, back to the menu */
        sound_se(SE_CANCEL, 1.0f);
        open_menu();
        return;
    }
    list_clamp();
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        open_menu();
        return;
    }
    int n = column_count(g.col);
    if (pad_repeat(PSP_CTRL_DOWN) && g.row + 1 < n) {
        g.row++;
        sound_se(SE_CURSOR, 1.0f);
    } else if (pad_repeat(PSP_CTRL_UP) && g.row > 0) {
        g.row--;
        sound_se(SE_CURSOR, 1.0f);
    } else if ((pad_pressed(PSP_CTRL_RIGHT) && g.col == 0 && g.member_count) ||
               (pad_pressed(PSP_CTRL_LEFT) && g.col == 1 && g.team_count)) {
        g.col = !g.col;
        g.row = 0;
        sound_se(SE_CURSOR, 1.0f);
    }
    list_clamp();
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    const NetRoom *r = list_room();
    if (!r)
        return;
    const char *why = NULL;
    if (r->state != NET_STATE_OPEN)
        why = S(S_FINISHED);
    else if (r->user_count >= netplay_room_capacity(r->kind))
        why = S(S_FULL);
    else if (r->kind == NET_ROOM_TEAM && g.teams < 1)
        why = S(S_TEAM_NEEDED);
    else if (!r->same_build)
        why = refusal_text(NET_REFUSE_BUILD);
    if (why) {
        sound_se(SE_ERROR, 1.0f);
        notice(why, L_LIST);
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    g.join = *r;
    g.state = L_ASK;
    ask(ASK_JOIN, S(r->kind == NET_ROOM_TEAM ? S_JOIN_TEAM_ASK : S_JOIN_MEMBER_ASK));
}

static void update_session(void)
{
    NetEvent ev;
    while (netplay_poll(&ev)) {
        switch (ev.type) {
        case NET_EVENT_JOINED:
            if (g.state == L_JOINING)
                start_room();
            else
                SDL_Log("[netplay] slot %d joined the room", ev.slot);
            break;
        case NET_EVENT_REFUSED:
            netplay_leave();
            notice(refusal_text(ev.reason), L_MENU);
            break;
        case NET_EVENT_FAILED:
            netplay_leave();
            notice(S(S_UNAVAILABLE), L_MENU);
            break;
        case NET_EVENT_LEFT:
            if (!netplay_is_host() && ev.slot == 0) { /* the host closed the room */
                bool team = g.join.kind == NET_ROOM_TEAM || (netplay_room() && netplay_room()->kind == NET_ROOM_TEAM);
                netplay_leave();
                notice(S(team ? S_TEAM_DISBANDED : S_MEMBER_DISBANDED), L_MENU);
            } else {
                SDL_Log("[netplay] slot %d left the room", ev.slot);
            }
            break;
        default:
            break;
        }
        if (g.team_room && g.state == L_ROOM && netplay_active())
            team_room_event(&ev);
        else if (g.member_room && g.state == L_ROOM && netplay_active())
            member_room_event(&ev);
    }
}

int netplay_lobby_update(float dt)
{
    if (!g.running)
        return 0;
    g.t += dt;
    if (g.lobby_open)
        refresh_rooms();
    if (netplay_active())
        update_session();
    ui_menu_update(&g.menu, dt);
    g.menu.active = g.state == L_MENU; /* a window over it takes the keys */
    switch (g.state) {
    case L_NOTICE:
        if (ui_ask_update(&g.ask, dt) >= 0) {
            sound_se(SE_CANCEL, 1.0f);
            if (g.notice_chain && g.after_notice == L_MENU && !netplay_active() && g.menu.count == 0)
                next_start_notice();
            else if (g.after_notice == L_LIST && g.room_count)
                g.state = L_LIST;
            else if (netplay_active())
                g.state = L_ROOM;
            else
                open_menu();
        }
        break;
    case L_MENU:
        update_menu();
        break;
    case L_SPEED: {
        int r = ui_popup_update(&g.speed);
        if (r == -2) {
            sound_se(SE_CANCEL, 1.0f);
            g.state = L_MENU;
        } else if (r >= 0) {
            sound_se(SE_DECIDE, 1.0f);
            create_room(r == 0 ? NET_SPEED_NORMAL : NET_SPEED_HIGH);
        }
        break;
    }
    case L_LIST:
        update_list();
        break;
    case L_ASK: {
        int a = ui_ask_update(&g.ask, dt);
        if (a < 0)
            break;
        sound_se(a ? SE_OK : SE_CANCEL, 1.0f);
        if (g.ask_kind == ASK_END) {
            if (a) {
                SDL_Log("[netplay] End Wireless Play");
                end_lobby();
                return 0;
            }
            open_menu();
        } else if (a) {
            join_room(&g.join, g.join.address, g.join.port);
        } else {
            g.state = L_LIST;
        }
        break;
    }
    case L_JOINING:
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            netplay_leave();
            open_menu();
        }
        break;
    case L_ROOM:
        if (!netplay_active()) {
            open_menu();
            break;
        }
        if (g.team_room || g.member_room) {
            int rr = g.team_room ? team_room_update(dt) : member_room_update(dt);
            if (rr == 0) {
                SDL_Log("[netplay] left the room");
                netplay_leave();
                open_menu();
            } else if (rr == 2) { /* CNetPlayFlow mode 8: CNetPlayGameFlow takes over */
                SDL_Log("[netplay] everybody entered: on to the Battle screen");
                close_lobby(); /* the session stays: the room is the game's now */
                g.game = true;
            }
            break;
        }
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            const NetRoom *r = netplay_room();
            bool team = r && r->kind == NET_ROOM_TEAM;
            int id = netplay_is_host() ? (team ? S_TEAM_CANCEL_HOST : S_MEMBER_CANCEL_HOST)
                                       : (team ? S_TEAM_CANCEL_CLIENT : S_MEMBER_CANCEL_CLIENT);
            g.state = L_ROOM_ASK;
            ask(ASK_LEAVE, S(id));
        }
        break;
    case L_ROOM_ASK: {
        int a = ui_ask_update(&g.ask, dt);
        if (a < 0)
            break;
        sound_se(a ? SE_OK : SE_CANCEL, 1.0f);
        if (a) {
            SDL_Log("[netplay] left the room");
            netplay_leave();
            open_menu();
        } else {
            g.state = L_ROOM;
        }
        break;
    }
    }
    return g.running ? 1 : g.game ? 2 : 0;
}

/* ---- drawing ---- */

static const char *help_text(void)
{
    switch (g.state) {
    case L_MENU:
        return g.menu.count ? S(g.menu.item[g.menu.cursor].help) : NULL;
    case L_SPEED:
        return S(g.speed.help[g.speed.cursor]);
    case L_LIST: {
        const NetRoom *r = list_room();
        return r ? S(S_LIST_HELP + 2 * r->kind + (r->speed == NET_SPEED_HIGH)) : NULL;
    }
    case L_JOINING:
        return "Connecting...";
    case L_ROOM:
    case L_ROOM_ASK: {
        if (g.team_room)
            return team_room_help(NULL);
        if (g.member_room)
            return member_room_help(NULL);
        const NetRoom *r = netplay_room();
        bool team = r && r->kind == NET_ROOM_TEAM;
        if (netplay_is_host())
            return S(team ? S_TEAM_WAIT_HOST : S_MEMBER_WAIT_HOST);
        return S(team ? S_TEAM_WAIT_CLIENT : S_MEMBER_WAIT_CLIENT);
    }
    default:
        return NULL;
    }
}

static void draw_list(void)
{
    /* Column 0 the team rooms at 0x43 a row, column 1 the member rooms (two rows
     * each: guess). The cursor is lc_cur around the plate (FUN_088b3d78). */
    for (int i = g.top; i < g.team_count && i < g.top + LIST_ROWS; i++)
        plate_draw(&g.rooms[g.team_rooms[i]], LIST_X, LIST_Y + LIST_ROW * (i - g.top), 1.0f);
    int my = LIST_Y;
    int first = g.col == 1 ? g.top : 0;
    for (int i = first; i < g.member_count && my < UI_HELP_Y; i++) {
        plate_draw(&g.rooms[g.member_rooms[i]], LIST_X + LIST_COL, my, 1.0f);
        my += netplay_plate_height(NET_ROOM_MEMBER) + 1;
    }
    if (g.state != L_LIST && !(g.state == L_ASK && g.ask_kind == ASK_JOIN) && g.state != L_NOTICE)
        return;
    const NetRoom *r = list_room();
    if (!r)
        return;
    int x = LIST_X + LIST_COL * g.col;
    int y = g.col == 0 ? LIST_Y + LIST_ROW * (g.row - g.top)
                       : LIST_Y + (netplay_plate_height(NET_ROOM_MEMBER) + 1) * (g.row - first);
    ui_cursor_frame(&g.row, g.state == L_LIST, ui_part(PART_LC_CUR), x + 1 - 2, y - 2, PLATE_W + 4,
                    netplay_plate_height(r->kind) + 2, 4); /* steady without the keys (FUN_089907cc) */
}

static void lobby_draw(void *ctx)
{
    (void)ctx;
    if (!g.running)
        return;
    sceGuEnable(GU_BLEND);
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    else
        ui_fill(0, 0, 480, 272, 0xFF404040);
    MenuTitle tt[3] = {{S(S_TITLE), MTW_COLOR_BATTLE}, {NULL, MTW_COLOR_BATTLE}, {NULL, MTW_COLOR_BATTLE}};
    int nt = 1;
    bool in_room = g.state == L_ROOM || g.state == L_ROOM_ASK;
    if (in_room) {
        const NetRoom *r = netplay_room();
        tt[1].text = S(r && r->kind == NET_ROOM_TEAM ? S_TITLE_TEAM : S_TITLE_MEMBER);
        nt = 2;
        if (g.team_room && (tt[2].text = team_room_title()) != NULL)
            nt = 3;
        else if (g.member_room && (tt[2].text = member_room_title()) != NULL)
            nt = 3;
    }
    if (in_room && g.team_room) {
        team_room_draw();
    } else if (in_room && g.member_room) {
        member_room_draw();
    } else if (in_room) {
        const NetRoom *r = netplay_room();
        if (r)
            plate_draw(r, LIST_X, LIST_Y, 1.0f);
    } else if (g.menu.count) {
        ui_menu_draw(&g.menu);
        if (g.state == L_LIST || (g.state == L_ASK && g.ask_kind == ASK_JOIN) ||
            (g.state == L_NOTICE && g.after_notice == L_LIST))
            draw_list();
        if (g.state == L_SPEED)
            ui_popup_draw(&g.speed);
    }
    if (g.state == L_NOTICE || g.state == L_ASK || g.state == L_ROOM_ASK)
        ui_ask_draw(&g.ask);
    menu_title_draw(tt, nt);
    /* The port's own guides (the game's lobby has none known): Connect by Address on
     * the menu, a way out while a connection is tried. */
    const char *guide = g.state == L_MENU ? "#tConnect by Address" : g.state == L_JOINING ? "#xCancel" : NULL;
    if (in_room && g.team_room)
        guide = team_room_guide();
    else if (in_room && g.member_room)
        guide = member_room_guide();
    if (guide) {
        TextStyle kst = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
        key_guide_draw(guide, ui_part(0xE0), &kst, 1, 0xCE, 1.0f);
    }
    int help_kind = UI_HELP_NORMAL;
    const char *help = in_room && g.team_room     ? team_room_help(&help_kind)
                       : in_room && g.member_room ? member_room_help(&help_kind)
                                                  : help_text();
    if (help && help[0])
        ui_help_draw_kind(help, help_kind);
    sceGuEnable(GU_TEXTURE_2D);
}
