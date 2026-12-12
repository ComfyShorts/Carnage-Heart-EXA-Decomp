/* See netplay_member_room.h. Hand-written from CNetPlayRecruitMemberParentMngr / ChildMngr
 * and their windows; the messages are the port's own (the host keeps the slots and
 * checks every request, as the game's host does with its CNetPlayRecruitMember notes).
 * Places marked "guess" aren't settled by the code and wait for a PPSSPP screenshot. */
#include "netplay_member_room.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "battle_pause.h"
#include "netplay_lobby.h"
#include "oke_card.h"
#include "oke_parts.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "sound.h"
#include "team_rules.h"
#include "team_trade.h"
#include "ui.h"

#define S(id) netplay_string(id)

enum {
    S_REGISTER = 0x6E, S_ENTER = 0x6F,
    S_TEAM_A = 0x70, S_TEAM_B = 0x71,
    S_ASK_CANCEL_HOST = 0x72, S_ASK_ENTER_HOST = 0x73, S_ASK_UNENTER_HOST = 0x74, S_ASK_REMOVE_HOST = 0x75,
    S_ASK_CANCEL_CLIENT = 0x76, S_ASK_ENTER_CLIENT = 0x77, S_ASK_UNENTER_CLIENT = 0x78, S_ASK_REMOVE_CLIENT = 0x79,
    S_START_FAILED = 0x87,
    S_REFUSE_OTHER = 0x88, S_REFUSE_BLANK = 0x8A, S_REFUSE_WEIGHT = 0x8B, S_REFUSE_MANUAL = 0x8C,
    S_REFUSE_HEAVY = 0x8D, S_REFUSE_CANT = 0x8E, S_REFUSE_FAILED = 0x8F,
    S_GUIDE_SELECT = 0x90, S_GUIDE_OWN = 0x91, S_GUIDE_FORMATION = 0x92, /* client 0x93.. */
    S_GUIDE_WAIT = 0x96,
    S_HELP_HOST = 0x97,     /* items 0x97 / 0x98, then 0x99.. (client 0xA0 / 0xA1, 0xA2..) */
    S_HELP_EDIT = 0x99,     /* - the client's ids are these + 9 */
    S_HELP_EDIT_OWN = 0x9A,
    S_HELP_FORMATION = 0x9B,
    S_HELP_CARDS = 0x9C,
    S_WAIT_OTHERS = 0x9E,
    S_HELP_NO_PLAYERS = 0xA8,
    S_HELP_NO_OKE = 0xAB,   /* client 0xAE */
    /* the host's waiting reuses the team room's 0x5E / 0x60 (FUN_089b6a1c) */
    S_WAIT_ANYONE = 0x5E, S_PREPARING = 0x60, S_PREPARING_CLIENT = 0xA7,
};

#define TEAMS 2           /* the code's team 0 = Team B, 1 = Team A */
#define SLOTS TEAM_MEMBERS
#define EDIT_X 0xC6       /* CNetPlayRecruitMemberEditParent */
#define EDIT_Y 0x1E
#define SLOT_SIZE 0x30    /* FUN_089acf50 */
/* bf_tra_playket / playsel are 96 x 64 pictures whose 54-pixel frame starts 12 pixels
 * in: drawn this far up-left the frame sits 3 pixels round the slot (measured from the
 * pictures; the game's own offset is not traced) */
#define FRAME_DX 15
#define FRAME_DY 3
#define SLOT_X0 0x44      /* + 0x46 * slot */
#define SLOT_PITCH 0x46
#define GRID_X 6          /* the formation grids (FUN_089a7f7c) */
#define PLATES_Y 0xA3     /* the players' window (FUN_089b7f04) */
#define PLATE_W 0x9D      /* FUN_089b93b0 / FUN_089b93b8 */
#define PLATE_H 0x17
#define START_TIMEOUT 10.0f

enum { PART_GRID = 0xE7, PART_GRID_FACE = 0xE8, PART_MARKS = 0x38, PART_CAP = 0x2B4, PART_CAP_ENTERED = 0x2BA,
       PART_KET = 0x2C0, PART_SEL = 0x2C6, PART_LAMP_A = 0x2CC, PART_LAMP_B = 0x2CD };

/* The row of a team (FUN_089a0364: team 0 at y 0x42, else 5) and its grid (0x49 / 0xC). */
static int slot_y(int team) { return EDIT_Y + (team == 0 ? 0x42 : 5); }
static int grid_y(int team) { return EDIT_Y + (team == 0 ? 0x49 : 0xC); }
static int slot_x(int m) { return EDIT_X + SLOT_X0 + SLOT_PITCH * m; }

typedef enum {
    M_MENU,     /* mode 5 */
    M_EDIT,     /* mode 6: Register Member, the cursor on the slots */
    M_FORM,     /* mode 7: triangle held, the OKE moves on the grid */
    M_CARDS,    /* mode 8: the OKE card list */
    M_SENDING,  /* the port: a client waits for the host's answer */
    M_ASK,      /* modes 0xC-0xF */
    M_NOTICE,   /* modes 0x10-0x12 */
    M_WAIT,     /* mode 9 */
    M_START,    /* modes 10 / 0xB */
} MemberState;

enum { ASK_CANCEL, ASK_ENTER, ASK_UNENTER, ASK_REMOVE };
enum { ITEM_REGISTER = 0, ITEM_ENTER = 1 };

static struct {
    bool running, host;
    SaveKind kind;
    MemberState state, after_notice;
    UiMenu menu;           /* +0x16c */
    UiAsk ask;             /* +0x17c / +0x180 */
    int ask_kind;
    int title;
    OkeCardGrid grid;      /* +0x178 */
    int team, slot;        /* my cursor */
    int8_t owner[TEAMS][SLOTS]; /* the player slot that registered it, -1 none */
    int8_t spot[TEAMS][SLOTS];
    bool entered[NET_MAX_USERS];
    int8_t cur_team[NET_MAX_USERS], cur_slot[NET_MAX_USERS]; /* -1: not on the slots */
    bool ready;
    float start_t, t;
    int help_id;
    bool first_frame;
} g;

static int me(void) { return netplay_my_slot() < 0 ? 0 : netplay_my_slot(); }
static int sid(int host_id) { return g.host ? host_id : host_id + 9; } /* the client's strings */

static const OkeDataBase *slot_card(int t, int m)
{
    return g.owner[t][m] >= 0 ? savedata_card(NET_CARD(t, m)) : NULL;
}

static int my_okes(void)
{
    int n = 0;
    for (int t = 0; t < TEAMS; t++)
        for (int m = 0; m < SLOTS; m++)
            n += g.owner[t][m] == me();
    return n;
}

static int others(void)
{
    const NetRoom *r = netplay_room();
    return r ? r->user_count - 1 : 0;
}

/* The team cards in NET_TEAM(0) (Team B) and NET_TEAM(1) (Team A), named as the game
 * names them (FUN_089a2xxx: 0x70 for team 1, 0x71 for team 0). The members' cards
 * are already in NET_CARD(team, m). */
static void rebuild_teams(void)
{
    static OkeDataBase keep[TEAMS][SLOTS];
    for (int t = 0; t < TEAMS; t++) {
        for (int m = 0; m < SLOTS; m++)
            memcpy(&keep[t][m], savedata_card(NET_CARD(t, m)), sizeof(OkeDataBase));
        savedata_net_team_make(t, S(t == 1 ? S_TEAM_A : S_TEAM_B));
        for (int m = 0; m < SLOTS; m++)
            savedata_net_team_set_member(t, m, g.owner[t][m] >= 0 ? &keep[t][m] : NULL, g.spot[t][m]);
    }
}

static int card_weight(const OkeDataBase *c) { return c ? team_rules_body_weight(hw_get(c, HW_BODY)) : 0; }

int member_room_check(int player, int team, int m, const OkeDataBase *card)
{
    if (team < 0 || team >= TEAMS || m < 0 || m >= SLOTS || !card)
        return 10;
    if (player >= 0 && player < NET_MAX_USERS && g.entered[player])
        return 9;
    int owner = g.owner[team][m];
    if (owner >= 0 && owner != player)
        return 0;
    uint32_t status;
    memcpy(&status, card->header, 4);
    if (status == 0) /* FUN_089eea28 */
        return 4;
    if (oke_weight_state(card) > 2) /* FUN_089edf40: 130% or more */
        return 7;
    /* FUN_089f3f30 + FUN_089f3e90: the team's spots with this OKE (the slot's old one
     * out) must stay within 3 */
    int w = card_weight(card);
    for (int k = 0; k < SLOTS; k++)
        if (k != m)
            w += card_weight(slot_card(team, k));
    if (w > 3)
        return 5;
    /* FUN_089ee26c / FUN_089a2114: a second manual OKE of the player's in the team
     * (which manual OKEs it counts is a guess: the player's own, the slot's out) */
    if (team_trade_manual(card))
        for (int k = 0; k < SLOTS; k++)
            if (k != m && g.owner[team][k] == player && team_trade_manual(slot_card(team, k)))
                return 6;
    return -1;
}

/* A new OKE takes the team's first free spot (as Register Member does, FUN_08ac8eec:
 * guess for this screen); a replaced one keeps its own. */
static int free_spot(int team, int m)
{
    for (int s = 0; s < 9; s++) {
        bool used = false;
        for (int k = 0; k < SLOTS; k++)
            used |= k != m && g.owner[team][k] >= 0 && g.spot[team][k] == s;
        if (!used)
            return s;
    }
    return 0;
}

/* ---- the host's slots and the state message ---- */

#define STATE_HEAD (TEAMS * SLOTS * 2 + NET_MAX_USERS)

static void send_state(int to)
{
    static uint8_t buf[STATE_HEAD + TEAMS * SLOTS * sizeof(OkeDataBase)];
    size_t n = 0;
    for (int t = 0; t < TEAMS; t++)
        for (int m = 0; m < SLOTS; m++) {
            buf[n++] = (uint8_t)g.owner[t][m];
            buf[n++] = (uint8_t)g.spot[t][m];
        }
    for (int u = 0; u < NET_MAX_USERS; u++)
        buf[n++] = g.entered[u];
    for (int t = 0; t < TEAMS; t++)
        for (int m = 0; m < SLOTS; m++)
            if (g.owner[t][m] >= 0) {
                memcpy(buf + n, savedata_card(NET_CARD(t, m)), sizeof(OkeDataBase));
                n += sizeof(OkeDataBase);
            }
    netplay_send(to, MEMBER_MSG_STATE, buf, n, true);
}

static void read_state(const uint8_t *d, size_t size)
{
    if (size < STATE_HEAD)
        return;
    size_t n = 0;
    for (int t = 0; t < TEAMS; t++)
        for (int m = 0; m < SLOTS; m++) {
            g.owner[t][m] = (int8_t)d[n++];
            g.spot[t][m] = (int8_t)d[n++];
        }
    for (int u = 0; u < NET_MAX_USERS; u++)
        g.entered[u] = d[n++] != 0;
    for (int t = 0; t < TEAMS; t++)
        for (int m = 0; m < SLOTS; m++) {
            if (g.owner[t][m] < 0)
                continue;
            if (n + sizeof(OkeDataBase) > size) { /* cut: drop what's missing */
                g.owner[t][m] = -1;
                continue;
            }
            savedata_net_team_set_member(t, m, (const OkeDataBase *)(d + n), g.spot[t][m]);
            n += sizeof(OkeDataBase);
        }
    rebuild_teams();
}

static int host_set(int player, int t, int m, const OkeDataBase *card)
{
    int code = member_room_check(player, t, m, card);
    if (code != -1)
        return code;
    if (g.owner[t][m] < 0)
        g.spot[t][m] = (int8_t)free_spot(t, m);
    g.owner[t][m] = (int8_t)player;
    savedata_net_team_set_member(t, m, card, g.spot[t][m]);
    rebuild_teams();
    send_state(NET_TO_ALL);
    SDL_Log("[netplay] member room: player slot %d put an OKE in team %c slot %d", player, t ? 'A' : 'B', m + 1);
    return -1;
}

void member_room_reset(void)
{
    memset(g.owner, -1, sizeof g.owner);
    memset(g.spot, 0, sizeof g.spot);
    memset(g.entered, 0, sizeof g.entered);
    for (int s = 0; s < NET_TEAMS; s++)
        savedata_net_team_clear(s);
    rebuild_teams();
}

int member_room_register(int player, int team, int m, const OkeDataBase *card)
{
    return host_set(player, team, m, card);
}

/* FUN_089aeb9c: only the player's own OKE comes out, and not after entering. */
static int host_clear(int player, int t, int m)
{
    if (t < 0 || t >= TEAMS || m < 0 || m >= SLOTS)
        return 6;
    if (player >= 0 && player < NET_MAX_USERS && g.entered[player])
        return 5;
    if (g.owner[t][m] < 0)
        return 0;
    if (g.owner[t][m] != player)
        return 2;
    g.owner[t][m] = -1;
    savedata_net_team_set_member(t, m, NULL, -1);
    rebuild_teams();
    send_state(NET_TO_ALL);
    return -1;
}

static void host_spot(int player, int t, int m, int spot)
{
    if (t < 0 || t >= TEAMS || m < 0 || m >= SLOTS || spot < 0 || spot > 8 || g.owner[t][m] != player)
        return;
    for (int k = 0; k < SLOTS; k++)
        if (k != m && g.owner[t][k] >= 0 && g.spot[t][k] == spot)
            return;
    g.spot[t][m] = (int8_t)spot;
    rebuild_teams();
    send_state(NET_TO_ALL);
}

static void host_drop_player(int player)
{
    for (int t = 0; t < TEAMS; t++)
        for (int m = 0; m < SLOTS; m++)
            if (g.owner[t][m] == player) {
                g.owner[t][m] = -1;
                savedata_net_team_set_member(t, m, NULL, -1);
            }
    if (player >= 0 && player < NET_MAX_USERS) {
        g.entered[player] = false;
        g.cur_team[player] = -1;
    }
    rebuild_teams();
    send_state(NET_TO_ALL);
}

/* ---- the player's side ---- */

static void notice(const char *text, MemberState after)
{
    g.state = M_NOTICE;
    g.after_notice = after;
    ui_ask_open(&g.ask, text, battle_yes_no(true), NULL, 0);
}

static void ask(int kind, int id)
{
    g.ask_kind = kind;
    g.state = M_ASK;
    ui_ask_open(&g.ask, S(id), battle_yes_no(true), battle_yes_no(false), 1);
}

static void send_cursor(bool on)
{
    uint8_t c[3] = {(uint8_t)g.team, (uint8_t)g.slot, on};
    g.cur_team[me()] = on ? (int8_t)g.team : -1;
    g.cur_slot[me()] = (int8_t)g.slot;
    netplay_send(NET_TO_ALL, MEMBER_MSG_CURSOR, c, 3, true);
}

static void send_entry(void)
{
    uint8_t v = g.entered[me()];
    netplay_send(NET_TO_ALL, MEMBER_MSG_ENTRY, &v, 1, true);
    if (g.host)
        send_state(NET_TO_ALL);
}

static void open_menu(void)
{
    g.state = M_MENU;
    g.title = 0;
    g.menu.active = true;
}

static void open_edit(void)
{
    g.state = M_EDIT;
    g.title = S_REGISTER;
    g.menu.active = false;
    send_cursor(true);
}

/* The check's refusals (FUN_089b6230's codes to 0x88-0x8F). */
static int refusal(int code)
{
    switch (code) {
    case 0: return S_REFUSE_OTHER;
    case 1: return S_REFUSE_OTHER + 1;
    case 4: return S_REFUSE_BLANK;
    case 5: return S_REFUSE_WEIGHT;
    case 6: return S_REFUSE_MANUAL;
    case 7: return S_REFUSE_HEAVY;
    case 8: return S_REFUSE_CANT;
    default: return S_REFUSE_FAILED;
    }
}

void member_room_start(SaveKind kind)
{
    memset(&g, 0, sizeof g);
    g.running = true;
    g.kind = kind;
    g.host = netplay_is_host();
    memset(g.owner, -1, sizeof g.owner);
    memset(g.cur_team, -1, sizeof g.cur_team);
    g.team = 1; /* Team A's first slot (guess) */
    for (int s = 0; s < NET_TEAMS; s++)
        savedata_net_team_clear(s);
    rebuild_teams();
    /* FUN_089b5430: items 0x6E / 0x6F, help 0x97 / 0x98 (client 0xA0 / 0xA1);
     * Enter Registration starts greyed with 0xA8 */
    ui_menu_init(&g.menu, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int i = 0; i < 2; i++)
        ui_menu_add(&g.menu, S(S_REGISTER + i), i, (g.host ? S_HELP_HOST : 0xA0) + i, 8, 9);
    g.menu.item[ITEM_ENTER].disabled = true;
    g.menu.item[ITEM_ENTER].help = S_HELP_NO_PLAYERS;
    g.first_frame = true;
    ui_menu_open(&g.menu);
    open_menu();
    g.grid.count = SAVE_CARDS;
    SDL_Log("[netplay] Member Recruitment room: %s, slot %d", g.host ? "host" : "client", me());
}

void member_room_event(const NetEvent *ev)
{
    if (!g.running)
        return;
    switch (ev->type) {
    case NET_EVENT_JOINED:
        if (g.host && ev->slot > 0)
            send_state(ev->slot);
        break;
    case NET_EVENT_LEFT:
        if (g.host) {
            host_drop_player(ev->slot);
            if (g.state == M_START) {
                netplay_set_room_state(NET_STATE_OPEN);
                notice(S(S_START_FAILED), M_MENU);
            }
        } else if (ev->slot >= 0 && ev->slot < NET_MAX_USERS) {
            g.cur_team[ev->slot] = -1;
            g.entered[ev->slot] = false;
        }
        break;
    case NET_EVENT_MESSAGE: {
        int from = ev->slot;
        if (from < 0 || from >= NET_MAX_USERS)
            break;
        const uint8_t *d = ev->data;
        switch (ev->msg_type) {
        case MEMBER_MSG_SET:
            if (g.host && ev->size == 2 + sizeof(OkeDataBase)) {
                static OkeDataBase c;
                memcpy(&c, d + 2, sizeof c);
                int8_t code = (int8_t)host_set(from, d[0], d[1], &c);
                netplay_send(from, MEMBER_MSG_RESULT, &code, 1, true);
            }
            break;
        case MEMBER_MSG_CLEAR:
            if (g.host && ev->size == 2) {
                int8_t code = (int8_t)host_clear(from, d[0], d[1]);
                netplay_send(from, MEMBER_MSG_RESULT, &code, 1, true);
            }
            break;
        case MEMBER_MSG_SPOT:
            if (g.host && ev->size == 3)
                host_spot(from, d[0], d[1], d[2]);
            break;
        case MEMBER_MSG_RESULT:
            if (!g.host && ev->size == 1 && g.state == M_SENDING) {
                int code = (int8_t)d[0];
                if (code == -1) {
                    sound_se(SE_OK, 1.0f);
                    open_edit();
                } else {
                    sound_se(SE_ERROR, 1.0f);
                    notice(S(refusal(code)), M_CARDS);
                }
            }
            break;
        case MEMBER_MSG_STATE:
            if (!g.host)
                read_state(d, ev->size);
            break;
        case MEMBER_MSG_CURSOR:
            if (ev->size == 3) {
                g.cur_team[from] = d[2] ? (int8_t)d[0] : -1;
                g.cur_slot[from] = (int8_t)d[1];
            }
            break;
        case MEMBER_MSG_ENTRY:
            if (ev->size == 1) {
                g.entered[from] = d[0] != 0;
                SDL_Log("[netplay] slot %d %s", from, d[0] ? "entered registration" : "is not in registration");
                if (g.host)
                    send_state(NET_TO_ALL);
            }
            break;
        case MEMBER_MSG_START:
            if (!g.host) {
                g.state = M_START;
                g.title = S_ENTER;
                g.start_t = 0;
                netplay_send(0, MEMBER_MSG_READY, NULL, 0, true);
            }
            break;
        case MEMBER_MSG_READY:
            if (g.host)
                g.ready = true; /* the port waits for any one answer (guess: all) */
            break;
        default:
            break;
        }
        break;
    }
    default:
        break;
    }
}

/* FUN_089b37c8: Enter Registration stays usable; its help is 0x98 with an OKE of the
 * player's in a slot, 0xAB without ("You can also use unregistered OKEs"). */
static void grey_items(void)
{
    if (g.first_frame)
        return;
    g.menu.item[ITEM_REGISTER].help = g.host ? S_HELP_HOST : 0xA0;
    g.menu.item[ITEM_ENTER].disabled = false;
    g.menu.item[ITEM_ENTER].help = my_okes() > 0 ? (g.host ? S_HELP_HOST + 1 : 0xA1) : (g.host ? S_HELP_NO_OKE : 0xAE);
}

static void update_menu(float dt)
{
    grey_items();
    g.first_frame = false;
    ui_menu_update(&g.menu, dt);
    if (ui_menu_input(&g.menu))
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CROSS)) {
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
    if (it->id == ITEM_REGISTER)
        open_edit();
    else
        ask(ASK_ENTER, g.host ? S_ASK_ENTER_HOST : S_ASK_ENTER_CLIENT);
}

static bool own_slot(void) { return g.owner[g.team][g.slot] == me(); }
static bool free_or_own(void) { return g.owner[g.team][g.slot] < 0 || own_slot(); }

/* Mode 6 (FUN_089b27b4): the cursor moves over the six slots; circle on a free slot
 * or one's own opens the card list, square on one's own asks "Unregister member?",
 * triangle on one's own starts moving it on the grid, cross goes back. */
static void update_edit(void)
{
    int ot = g.team, os = g.slot;
    if (pad_repeat(PSP_CTRL_LEFT) && g.slot > 0)
        g.slot--;
    else if (pad_repeat(PSP_CTRL_RIGHT) && g.slot < SLOTS - 1)
        g.slot++;
    else if (pad_repeat(PSP_CTRL_UP) && g.team == 0)
        g.team = 1;
    else if (pad_repeat(PSP_CTRL_DOWN) && g.team == 1)
        g.team = 0;
    if (g.team != ot || g.slot != os) {
        sound_se(SE_CURSOR, 1.0f);
        send_cursor(true);
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        send_cursor(false);
        open_menu();
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        if (!free_or_own() || g.entered[me()]) {
            sound_se(SE_ERROR, 1.0f);
            return;
        }
        sound_se(SE_DECIDE, 1.0f);
        g.state = M_CARDS;
        g.title = S_REGISTER;
    } else if (pad_pressed(PSP_CTRL_SQUARE) && own_slot()) {
        sound_se(SE_CANCEL, 1.0f);
        ask(ASK_REMOVE, g.host ? S_ASK_REMOVE_HOST : S_ASK_REMOVE_CLIENT);
    } else if (pad_pressed(PSP_CTRL_TRIANGLE) && own_slot()) {
        g.state = M_FORM;
    }
}

/* Mode 7: while triangle is held the direction pad moves the OKE a spot on its team's
 * grid (to a spot no other member stands on); letting go ends it (FUN_089b2964). */
static void update_form(void)
{
    if (!pad_held(PSP_CTRL_TRIANGLE)) {
        g.state = M_EDIT;
        return;
    }
    int s = g.spot[g.team][g.slot], x = s % 3, y = s / 3;
    if (pad_repeat(PSP_CTRL_LEFT) && x > 0) x--;
    else if (pad_repeat(PSP_CTRL_RIGHT) && x < 2) x++;
    else if (pad_repeat(PSP_CTRL_UP) && y > 0) y--;
    else if (pad_repeat(PSP_CTRL_DOWN) && y < 2) y++;
    int ns = y * 3 + x;
    if (ns == s)
        return;
    for (int k = 0; k < SLOTS; k++)
        if (k != g.slot && g.owner[g.team][k] >= 0 && g.spot[g.team][k] == ns)
            return;
    sound_se(SE_CURSOR, 1.0f);
    if (g.host) {
        host_spot(me(), g.team, g.slot, ns);
    } else {
        g.spot[g.team][g.slot] = (int8_t)ns; /* shown at once; the host's state follows */
        uint8_t m[3] = {(uint8_t)g.team, (uint8_t)g.slot, (uint8_t)ns};
        netplay_send(0, MEMBER_MSG_SPOT, m, 3, true);
    }
}

/* Mode 8 (FUN_089b6230): circle registers the card under the cursor (the host checks
 * it, FUN_089ae70c); a refusal is a notice 0x88-0x8F, cross goes back. */
static void update_cards(void)
{
    if (oke_card_grid_move(&g.grid))
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        open_edit();
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    const OkeDataBase *card = savedata_card(g.grid.cursor);
    if (g.host) {
        int code = host_set(me(), g.team, g.slot, card);
        if (code == -1) {
            sound_se(SE_OK, 1.0f);
            open_edit();
        } else {
            sound_se(SE_ERROR, 1.0f);
            notice(S(refusal(code)), M_CARDS);
        }
        return;
    }
    int code = member_room_check(me(), g.team, g.slot, card); /* the same check first */
    if (code != -1) {
        sound_se(SE_ERROR, 1.0f);
        notice(S(refusal(code)), M_CARDS);
        return;
    }
    static uint8_t m[2 + sizeof(OkeDataBase)];
    m[0] = (uint8_t)g.team;
    m[1] = (uint8_t)g.slot;
    memcpy(m + 2, card, sizeof(OkeDataBase));
    netplay_send(0, MEMBER_MSG_SET, m, sizeof m, true);
    g.state = M_SENDING;
}

static void started(void)
{
    SDL_Log("[netplay] member room: everybody entered, the game would start now (PR 6)");
    for (int u = 0; u < NET_MAX_USERS; u++)
        g.entered[u] = false;
    if (g.host) {
        netplay_set_room_state(NET_STATE_OPEN);
        send_state(NET_TO_ALL);
    }
    notice("Everybody has entered registration.\n"
           "Starting the game (the host's\n"
           "battle menu) isn't in the PC port\n"
           "yet: back to the room.",
           M_MENU);
}

/* FUN_089ba8dc: everybody else has entered too. */
static bool all_entered(void)
{
    const NetRoom *r = netplay_room();
    if (!r || r->user_count < 2)
        return false;
    for (int i = 0; i < r->user_count; i++)
        if (!g.entered[r->slot[i]])
            return false;
    return true;
}

int member_room_update(float dt)
{
    if (!g.running)
        return 0;
    g.t += dt;
    switch (g.state) {
    case M_MENU:
        update_menu(dt);
        break;
    case M_EDIT:
        update_edit();
        break;
    case M_FORM:
        update_form();
        break;
    case M_CARDS:
        update_cards();
        break;
    case M_SENDING:
        break;
    case M_ASK: {
        int a = ui_ask_update(&g.ask, dt);
        if (a < 0)
            break;
        sound_se(a ? SE_OK : SE_CANCEL, 1.0f);
        switch (g.ask_kind) {
        case ASK_CANCEL:
            if (a) {
                g.running = false;
                return 0;
            }
            open_menu();
            break;
        case ASK_ENTER: /* FUN_089b2e54: the state 3 (client 6), told to the room */
            if (a) {
                g.entered[me()] = true;
                send_entry();
                g.state = M_WAIT;
                g.title = S_ENTER;
                g.menu.active = false;
            } else {
                open_menu();
            }
            break;
        case ASK_UNENTER:
            if (a) {
                g.entered[me()] = false;
                send_entry();
                open_menu();
            } else {
                g.state = M_WAIT;
            }
            break;
        case ASK_REMOVE:
            if (a) {
                if (g.host) {
                    host_clear(me(), g.team, g.slot);
                } else {
                    uint8_t m[2] = {(uint8_t)g.team, (uint8_t)g.slot};
                    netplay_send(0, MEMBER_MSG_CLEAR, m, 2, true);
                }
            }
            g.state = M_EDIT;
            break;
        }
        break;
    }
    case M_NOTICE:
        if (ui_ask_update(&g.ask, dt) >= 0) {
            sound_se(SE_CANCEL, 1.0f);
            if (g.after_notice == M_CARDS)
                g.state = M_CARDS;
            else
                open_menu();
        }
        break;
    case M_WAIT:
        /* FUN_089b29b4: the host starts when everybody has entered */
        if (g.host && all_entered()) {
            g.state = M_START;
            g.ready = false;
            g.start_t = 0;
            netplay_set_room_state(NET_STATE_CLOSED);
            netplay_send(NET_TO_ALL, MEMBER_MSG_START, NULL, 0, true);
            break;
        }
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            ask(ASK_UNENTER, g.host ? S_ASK_UNENTER_HOST : S_ASK_UNENTER_CLIENT);
        }
        break;
    case M_START:
        g.start_t += dt;
        if (g.host) {
            if (g.ready && g.start_t > 0.5f) {
                started();
            } else if (g.start_t > START_TIMEOUT) {
                netplay_set_room_state(NET_STATE_OPEN);
                g.entered[me()] = false;
                send_entry();
                notice(S(S_START_FAILED), M_MENU);
            }
        } else if (g.start_t > 0.5f) {
            started();
        }
        break;
    }
    return g.running ? 1 : 0;
}

/* ---- drawing ---- */

static void part_at(int part, int x, int y, uint32_t color)
{
    Picture *p = ui_part(part);
    if (p)
        picture_draw(p, x, y, 0, BLEND_ALPHA, color, 0, 0);
}

/* A slot (CNetPlayRecruitMemberOkeParentWnd): the OKE's picture on a dark square, the
 * owner's colour tag bf_tra_playket* (guess: where and when it is drawn). */
static void draw_slot(int t, int m)
{
    int x = slot_x(m), y = slot_y(t);
    ui_fill(x, y, SLOT_SIZE, SLOT_SIZE, ui_game_color(1, 0x7F));
    int owner = g.owner[t][m];
    if (owner < 0)
        return;
    oke_card_draw_picture(NET_CARD(t, m), x, y, SLOT_SIZE, SLOT_SIZE, 0xFFFFFFFF);
    part_at(PART_KET + owner % 6, x - FRAME_DX, y - FRAME_DY, 0xFFFFFFFF);
}

/* The team's formation grid (CNetPlayRecruitMemberOkeChildWnd; drawn here with the
 * team card's grid pictures, guess) and the members' marks on their spots. */
static void draw_grid(int t)
{
    int gx = EDIT_X + GRID_X, gy = grid_y(t);
    part_at(PART_GRID, gx, gy, 0xFFFFFFFF);
    part_at(PART_GRID_FACE, gx, gy, 0xFFFFFFFF);
    for (int m = 0; m < SLOTS; m++) {
        int s = g.spot[t][m];
        if (g.owner[t][m] < 0 || s < 0 || s > 8)
            continue;
        Picture *p = ui_part(PART_MARKS + m);
        if (p)
            picture_draw_rect(p, gx + 3 + (s % 3) * 0xB, gy + 3 + (s / 3) * 0xB, 0, 0, 0, 6, 8, BLEND_ALPHA,
                              0xFFFFFFFF, 0, 0);
    }
}

/* The players' plates (FUN_089b81bc / FUN_089b93c0): three a row from y 0xA3, in the
 * room's order; bf_tra_cap + colour (the "d" picture once entered, FUN_089b9ce0),
 * the name at (+0x16, +4) in the game's colour 9 (0 once entered), and the team lamps
 * caplamp_r (Team A) / caplamp_b (Team B) lit for a team the player has an OKE in. */
static void draw_plates(void)
{
    const NetRoom *r = netplay_room();
    if (!r)
        return;
    for (int i = 0; i < r->user_count; i++) {
        int s = r->slot[i], colour = s % 6;
        int x = (i % 3) * PLATE_W, y = PLATES_Y + (i / 3) * PLATE_H;
        part_at((g.entered[s] ? PART_CAP_ENTERED : PART_CAP) + colour, x, y, 0xFFFFFFFF);
        bool in[TEAMS] = {false, false};
        for (int t = 0; t < TEAMS; t++)
            for (int m = 0; m < SLOTS; m++)
                in[t] |= g.owner[t][m] == s;
        if (in[1])
            part_at(PART_LAMP_A, x, y, 0xFFFFFFFF);
        if (in[0])
            part_at(PART_LAMP_B, x, y, 0xFFFFFFFF);
        TextStyle st = text_style(0, 6, 12, 12, 0, 0, ui_game_color(g.entered[s] ? 0 : 9, 255), 0);
        ui_text(r->users[i].name, &st, x + 0x16, y + 4, 1.0f);
    }
}

void member_room_draw(void)
{
    if (!g.running)
        return;
    ui_menu_draw(&g.menu);
    if (g.state == M_CARDS || g.state == M_SENDING || (g.state == M_NOTICE && g.after_notice == M_CARDS)) {
        oke_card_grid_draw(&g.grid, NULL); /* +0x170 and +0x174 hidden (FUN_089b197c) */
    } else {
        for (int t = 0; t < TEAMS; t++) {
            draw_grid(t);
            for (int m = 0; m < SLOTS; m++)
                draw_slot(t, m);
        }
        /* every player's cursor in their colour (bf_tra_playsel*), mine last */
        const NetRoom *r = netplay_room();
        for (int i = 0; r && i < r->user_count; i++) {
            int s = r->slot[i];
            if (s == me() || g.cur_team[s] < 0)
                continue;
            part_at(PART_SEL + s % 6, slot_x(g.cur_slot[s]) - FRAME_DX, slot_y(g.cur_team[s]) - FRAME_DY, 0xFFFFFFFF);
        }
        if (g.state == M_EDIT || g.state == M_FORM || (g.state == M_ASK && g.ask_kind == ASK_REMOVE)) {
            part_at(PART_SEL + me() % 6, slot_x(g.slot) - FRAME_DX, slot_y(g.team) - FRAME_DY,
                    (uint32_t)(ui_pulse(g.t) * 255.0f) << 24 | 0xFFFFFF);
        }
        draw_plates();
    }
    if (g.state == M_ASK || g.state == M_NOTICE)
        ui_ask_draw(&g.ask);
}

const char *member_room_title(void)
{
    return g.running && g.title ? S(g.title) : NULL;
}

/* FUN_089b6a1c (host; the client's are its ids + 9): the item's help on the menu; 0x99
 * on the slots (0x9A once the player has an OKE in one), 0x9B moving, 0x9C on the
 * card list; waiting 0x5E (nobody in), 0x9E, 0x60 when everybody has entered. */
const char *member_room_help(int *kind)
{
    if (!g.running)
        return NULL;
    int id = g.help_id;
    switch (g.state) {
    case M_MENU:
        id = g.menu.item[g.menu.cursor].help;
        break;
    case M_EDIT:
        id = sid(my_okes() > 0 ? S_HELP_EDIT_OWN : S_HELP_EDIT);
        break;
    case M_FORM:
        id = sid(S_HELP_FORMATION);
        break;
    case M_CARDS:
    case M_SENDING:
        id = sid(S_HELP_CARDS);
        break;
    case M_WAIT:
        if (g.host)
            id = others() == 0 ? S_WAIT_ANYONE : all_entered() ? S_PREPARING : S_WAIT_OTHERS;
        else
            id = 0xA6;
        break;
    case M_START:
        id = g.host ? S_PREPARING : S_PREPARING_CLIENT;
        break;
    default:
        break;
    }
    g.help_id = id;
    if (kind)
        *kind = id >= 0xA8 && id <= 0xAE ? UI_HELP_ERROR : UI_HELP_NORMAL;
    return id > 0 ? S(id) : NULL;
}

/* FUN_089b6694: on the slots 0x91 over one's own OKE, 0x90 over a slot one may fill,
 * 0x92 while moving; waiting 0x96. The client's are 0x93-0x95. */
const char *member_room_guide(void)
{
    if (!g.running)
        return NULL;
    int base = g.host ? 0 : 3;
    switch (g.state) {
    case M_EDIT:
        if (own_slot())
            return S(S_GUIDE_OWN + base);
        return free_or_own() ? S(S_GUIDE_SELECT + base) : NULL;
    case M_FORM:
        return S(S_GUIDE_FORMATION + base);
    case M_WAIT:
        return S(S_GUIDE_WAIT);
    default:
        return NULL;
    }
}
