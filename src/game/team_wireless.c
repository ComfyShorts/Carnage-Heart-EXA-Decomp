/* See team_wireless.h. Hand-written from CNetModeMngr; the network under it is the
 * port's (net/team_swap.c). Places marked "guess" wait for a PPSSPP screenshot. */
#include "team_wireless.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "key_guide.h"
#include "netplay_net.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "savedata.h"
#include "settings.h"
#include "sound.h"
#include "team_card.h"
#include "team_rules.h"
#include "team_swap.h"
#include "team_trade.h"
#include "ui.h"

/* CNetModeMngr's texts: 35 pointers at 0x08c83c28, and the labels of the string table
 * at 0x08c7a6b0 (FUN_088af824) ids 0x3B-0x3E. */
#define TEXTS 0x0047FC28u
#define LABELS 0x004766B0u

enum {
    T_CONNECTING = 0,      /* "Connecting... Please wait." */
    T_CHECKING = 1,        /* "Checking data sent to %s..." */
    T_RECEIVE = 2,         /* "Receive %s's data?" */
    T_DECLINED = 3,
    T_COMMUNICATING = 4,
    T_REQUEST_CANCELED = 5,
    T_NOT_WAITING = 6,
    T_PREPARING = 7,
    T_NOT_REGISTERED = 8,
    T_SEND_TEAM = 9,       /* "Send the selected team?" */
    T_SENT = 10,           /* "Finished sending." */
    T_INSTALL_ASK = 11,    /* "Finished receiving.\nInstall the received data?" */
    T_INSTALL_FAILED = 12, /* "...There's not enough space." */
    T_INSTALLED = 13,      /* "Data installed." */
    T_SENDER_LEFT = 15,    /* "Sender disconnected." */
    T_ERROR = 18,          /* "Communication error occurred." */
    T_ERROR_CONNECT = 19,  /* "...Unable to connect to other player." */
    T_DISCONNECTED = 20,   /* then the check's failures 1-3 (FUN_089d6f0c) */
    T_PICK_PLAYER = 25,    /* "Select a player to send data to." */
    T_NOBODY = 26,         /* "Other players aren't connected to the matching room." */
    T_PICK_TEAM = 27,      /* "Select a Team Card to send." */
    T_RECEIVER_INSTALLING = 29,
    T_SENDER_PICKING = 30, /* "Sender selecting a team..." */
    T_INSTALL_HELP = 31,   /* "Install received team." */
    T_CANCEL_GUIDE = 32,   /* "#oCancel" */
    T_RETURN_GUIDE = 34,   /* "#oReturn to Matching Room" */
};
enum { L_SENDER = 0x3B, L_RECEIVER = 0x3C, L_PLAYERS = 0x3D, L_SLASH = 0x3E };

/* The pictures (CNetModeMngr +0x44's file set). */
enum { PART_WIND = 4, PART_PLAYER = 0x2DE, PART_OTHER = 0x2E2, PART_PLATE_DOWN = 0x2E4, PART_CURSOR = 0xB6 };

static const char *text(int i) { return gamedata_string(gamedata_word(TEXTS + 4u * (uint32_t)i, 0)); }

static const char *label(int id)
{
    const char *s = gamedata_string(gamedata_word(LABELS + 4u * (uint32_t)id, 0));
    return s ? s : "";
}

typedef enum { M_ROOM = 0, M_EXCHANGE = 1 } Mode;

/* The exchange's steps (CNetModeMngr's sub-mode, FUN_089d5fd8). */
typedef enum {
    X_PICK = 0,      /* sender: the team list */
    X_ASK = 1,       /* sender: "Send the selected team?" */
    X_SENT = 4,      /* sender: waiting for the receiver to finish */
    X_WAIT = 5,      /* receiver: waiting for a team */
    X_INSTALL_ASK = 7,
    X_NOTICE = 9,    /* receiver: the install's result, a failed check */
    X_LEFT = 11,     /* receiver: "Sender disconnected." */
} Step;

static struct {
    bool running;
    TeamSwap *swap;
    Mode mode;
    Step step;
    SwapState seen;  /* +0x2C: the state the dialogs were opened for */
    int cursor;      /* +0x3C */
    int sendable;    /* +0x40: the player's own teams */
    UiAsk dlg;       /* +0x54 */
    const char *help;  /* +0x4C */
    const char *guide; /* +0x50 */
    char buf[256];
    int team_cursor, team_scroll;
    uint8_t file[TEAM_FILE_SIZE];
    bool finish_after; /* the notice's close sends "finished" */
    float t;
} g;

static int count_sendable(void)
{
    int n = 0;
    for (int t = 0; t < SAVE_TEAMS; t++)
        n += savedata_team_status(t) == 1;
    return n;
}

static void dialog(const char *s, int buttons) /* CDialogWnd types: 0 yes/no, 1 OK, 2 none */
{
    if (buttons == 0)
        ui_ask_open(&g.dlg, s, "Yes", "No", 0);
    else
        ui_ask_open(&g.dlg, s, buttons == 1 ? "OK" : NULL, NULL, 0);
}

static void close_dialog(void) { g.dlg.open = false; }

static const char *with_name(int id, const char *name)
{
    snprintf(g.buf, sizeof g.buf, text(id) ? text(id) : "%s", name);
    return g.buf;
}

void team_wireless_open(void)
{
    memset(&g, 0, sizeof g);
    g.running = true;
    g.seen = SWAP_ROOM;
    g.sendable = count_sendable();
    NetUser me;
    netplay_local_user(&me);
    g.swap = swap_open(me.name, (uint16_t)g_settings.net_port, (uint16_t)g_settings.net_lan_port);
    g.help = text(T_PICK_PLAYER);
    g.guide = NULL;
    if (!g.swap) {
        SDL_Log("[wireless] can't open the matching room: %s", swap_error());
        g.seen = SWAP_ERROR;
        dialog(text(T_ERROR), 1);
    }
    SDL_Log("[wireless] Wireless Connection (CNetModeMngr), %d team(s) to send", g.sendable);
}

static void leave(void)
{
    swap_leave(g.swap);
    swap_close(g.swap);
    g.swap = NULL;
    g.running = false;
}

/* The first unused team card (where the receiver's list waits, FUN_089da3a0). */
static int first_free_team(void)
{
    for (int t = 0; t < SAVE_TEAMS; t++)
        if (savedata_team_status(t) == 0)
            return t;
    return 0;
}

static void scroll_to_cursor(void)
{
    if (g.team_cursor < g.team_scroll)
        g.team_scroll = g.team_cursor;
    if (g.team_cursor >= g.team_scroll + TEAM_LIST_ROWS)
        g.team_scroll = g.team_cursor - TEAM_LIST_ROWS + 1;
}

/* FUN_089da3a0 mode 0: the exchange's start for either side. */
static void begin_exchange(void)
{
    g.mode = M_EXCHANGE;
    close_dialog();
    if (swap_is_sender(g.swap)) {
        g.step = X_PICK;
        g.team_cursor = 0;
        g.help = text(T_PICK_TEAM);
        g.guide = text(T_RETURN_GUIDE);
    } else {
        g.step = X_WAIT;
        g.team_cursor = first_free_team();
        g.help = text(T_SENDER_PICKING);
        g.guide = text(T_RETURN_GUIDE);
    }
    g.team_scroll = 0;
    scroll_to_cursor();
}

static void back_to_room(void)
{
    swap_back(g.swap);
    g.mode = M_ROOM;
    g.seen = SWAP_ROOM;
    close_dialog();
    g.guide = NULL;
    g.sendable = count_sendable();
}

/* Mode 1's first switch: the dialogs that follow CNet's state (FUN_089d7f8c). */
static void state_changed(SwapState st)
{
    g.seen = st;
    g.guide = NULL;
    switch (st) {
    case SWAP_CONNECTING: dialog(text(T_CONNECTING), 2); break;
    case SWAP_CHECKING:
        dialog(with_name(T_CHECKING, swap_partner(g.swap)), 2);
        g.guide = text(T_CANCEL_GUIDE);
        break;
    case SWAP_ASKED: dialog(with_name(T_RECEIVE, swap_partner(g.swap)), 0); break;
    case SWAP_REFUSED: {
        static const int k_refusal[] = {T_DECLINED, T_COMMUNICATING, T_NOT_WAITING, T_ERROR_CONNECT, T_NOT_REGISTERED};
        dialog(text(k_refusal[swap_refusal(g.swap)]), 1);
        break;
    }
    case SWAP_CANCELED: dialog(text(T_REQUEST_CANCELED), 1); break;
    case SWAP_ERROR: dialog(text(T_ERROR_CONNECT), 1); break;
    case SWAP_EXCHANGE: begin_exchange(); break;
    default: close_dialog(); break;
    }
}

static void update_room(float dt)
{
    SwapState st = swap_state(g.swap);
    if (st != g.seen)
        state_changed(st);
    if (g.mode != M_ROOM)
        return;
    int r = ui_ask_update(&g.dlg, dt);
    switch (st) {
    case SWAP_ROOM: {
        int n = swap_peer_count(g.swap);
        g.help = text(n < 1 ? T_NOBODY : T_PICK_PLAYER);
        if (g.cursor >= n)
            g.cursor = n > 0 ? n - 1 : 0;
        if (n > 0 && pad_repeat(PSP_CTRL_UP) && g.cursor > 0) {
            g.cursor--;
            sound_se(SE_CURSOR, 1.0f);
        } else if (n > 0 && pad_repeat(PSP_CTRL_DOWN) && g.cursor < n - 1) {
            g.cursor++;
            sound_se(SE_CURSOR, 1.0f);
        }
        if (pad_pressed(PSP_CTRL_CIRCLE) && n > 0) {
            if (g.sendable < 1) {
                sound_se(SE_ERROR, 1.0f); /* nothing of the player's own to send */
            } else {
                sound_se(SE_DECIDE, 1.0f);
                swap_request(g.swap, g.cursor);
            }
        } else if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            leave();
        }
        break;
    }
    case SWAP_CHECKING:
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            swap_cancel(g.swap);
        }
        break;
    case SWAP_ASKED:
        if (r >= 0)
            swap_answer(g.swap, r == 1);
        break;
    case SWAP_REFUSED:
    case SWAP_CANCELED:
    case SWAP_ERROR:
        if (r >= 0 || !g.dlg.open) {
            if (!g.swap) { /* the room never opened */
                g.running = false;
                return;
            }
            back_to_room();
        }
        break;
    default:
        break;
    }
}

static int check_file(const uint8_t *data, size_t size)
{
    return size != TEAM_FILE_SIZE ? 3 : team_trade_file_check(data);
}

static void send_finish(void)
{
    uint32_t v = SWAP_PACKET_FINISH;
    swap_send(g.swap, SWAP_PACKET_FINISH, &v, 4);
}

static void update_sender(float dt)
{
    int r = ui_ask_update(&g.dlg, dt);
    int type;
    const uint8_t *data;
    size_t size;
    while (swap_receive(g.swap, &type, &data, &size))
        if (type == SWAP_PACKET_FINISH && g.step == X_SENT) { /* back to the list */
            close_dialog();
            g.step = X_PICK;
            g.help = text(T_PICK_TEAM);
            g.guide = text(T_RETURN_GUIDE);
        }
    switch (g.step) {
    case X_PICK: {
        int old = g.team_cursor;
        if (team_card_list_mouse(&g.team_cursor)) {
        } else if (pad_repeat(PSP_CTRL_UP) && g.team_cursor > 0) {
            g.team_cursor--;
        } else if (pad_repeat(PSP_CTRL_DOWN) && g.team_cursor < SAVE_TEAMS - 1) {
            g.team_cursor++;
        }
        if (old != g.team_cursor)
            sound_se(SE_CURSOR, 1.0f);
        scroll_to_cursor();
        if (pad_pressed(PSP_CTRL_CIRCLE)) {
            if (savedata_team_status(g.team_cursor) != 1 || !team_trade_export(g.team_cursor, g.file)) {
                sound_se(SE_ERROR, 1.0f); /* empty, or a team the player didn't make */
            } else {
                sound_se(SE_DECIDE, 1.0f);
                ui_ask_open(&g.dlg, text(T_SEND_TEAM), "Yes", "No", 1); /* FUN_088c10b4(1) */
                g.step = X_ASK;
            }
        } else if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            uint32_t v = SWAP_PACKET_LEAVE;
            swap_send(g.swap, SWAP_PACKET_LEAVE, &v, 4);
            back_to_room();
        }
        break;
    }
    case X_ASK:
        if (r == 1) {
            uint32_t v = SWAP_PACKET_START;
            bool ok = swap_send(g.swap, SWAP_PACKET_START, &v, 4) &&
                      swap_send(g.swap, SWAP_PACKET_DATA, g.file, TEAM_FILE_SIZE);
            SDL_Log("[wireless] team %d sent to \"%s\": %s", g.team_cursor + 1, swap_partner(g.swap),
                    ok ? "ok" : "failed");
            dialog(text(T_SENT), 1);
            g.step = X_SENT;
            g.help = text(T_RECEIVER_INSTALLING);
            g.guide = NULL;
        } else if (r == 0) {
            g.step = X_PICK;
        }
        break;
    default: /* X_SENT: the notice closes on its own button; the list waits */
        break;
    }
}

static void update_receiver(float dt)
{
    int r = ui_ask_update(&g.dlg, dt);
    int type;
    const uint8_t *data;
    size_t size;
    while (g.step == X_WAIT && swap_receive(g.swap, &type, &data, &size)) {
        if (type == SWAP_PACKET_LEAVE) {
            dialog(text(T_SENDER_LEFT), 1);
            g.step = X_LEFT;
            g.guide = NULL;
        } else if (type == SWAP_PACKET_DATA) {
            int bad = check_file(data, size);
            if (bad) {
                SDL_Log("[wireless] the team can't be installed (check %d)", bad);
                dialog(text(T_DISCONNECTED + bad), 1);
                g.step = X_NOTICE;
                g.finish_after = true;
            } else {
                memcpy(g.file, data, TEAM_FILE_SIZE);
                ui_ask_open(&g.dlg, text(T_INSTALL_ASK), "Yes", "No", 0);
                g.step = X_INSTALL_ASK;
                g.help = text(T_INSTALL_HELP);
            }
            g.guide = NULL;
        }
    }
    switch (g.step) {
    case X_WAIT:
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            back_to_room();
        }
        break;
    case X_INSTALL_ASK:
        if (r == 1) { /* FUN_089d6910 */
            int t = team_trade_import(g.file);
            if (t >= 0) {
                team_rules_repair(t, NULL);
                SDL_Log("[wireless] team from \"%s\" installed as team %d", swap_partner(g.swap), t + 1);
                dialog(text(T_INSTALLED), 1);
                g.team_cursor = t;
            } else {
                dialog(text(T_INSTALL_FAILED), 1);
            }
            scroll_to_cursor();
            g.step = X_NOTICE;
            g.finish_after = true;
        } else if (r == 0) {
            send_finish();
            g.step = X_WAIT;
            g.help = text(T_SENDER_PICKING);
            g.guide = text(T_RETURN_GUIDE);
        }
        break;
    case X_NOTICE:
        if (r >= 0) {
            if (g.finish_after)
                send_finish();
            g.finish_after = false;
            g.team_cursor = first_free_team();
            scroll_to_cursor();
            g.step = X_WAIT;
            g.help = text(T_SENDER_PICKING);
            g.guide = text(T_RETURN_GUIDE);
        }
        break;
    case X_LEFT:
        if (r >= 0)
            back_to_room();
        break;
    default:
        break;
    }
}

bool team_wireless_update(float dt)
{
    if (!g.running)
        return false;
    g.t += dt;
    swap_update(g.swap, dt);
    if (g.mode == M_ROOM) {
        update_room(dt);
    } else if (swap_state(g.swap) == SWAP_ERROR && g.step != X_LEFT) {
        /* the other PC went away: "Communication error occurred." (ptp state 4) */
        g.mode = M_ROOM;
        state_changed(SWAP_ERROR);
    } else if (swap_is_sender(g.swap)) {
        update_sender(dt);
    } else {
        update_receiver(dt);
    }
    return g.running;
}

const char *team_wireless_help(void) { return g.running ? g.help : NULL; }

/* ---- drawing ---- */

static TextStyle label_style(void) { return text_style(0, 6, 12, 12, 0, 4, ui_game_color(0, 0xFF), 0); }
static TextStyle name_style(void) { return text_style(0, 6, 12, 12, 0, 4, 0xFF80684Cu, 0); }

static void pic(int part, int x, int y)
{
    Picture *p = ui_part(part);
    if (p)
        picture_draw(p, x, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* drawPlayerCard (FUN_089d6b08): the card, its lower edge 0xF down. */
static void player_card(int part, int x, int y)
{
    pic(part, x, y);
    pic(PART_PLATE_DOWN, x, y + 0xF);
}

/* FUN_089d9d90 (the slide-in offset left out). */
static void draw_room(void)
{
    TextStyle ls = label_style(), ns = name_style();
    pic(PART_WIND, 2, 0x2A);
    ui_text(label(L_SENDER), &ls, 0x42, 0x2C, 1.0f);
    player_card(PART_PLAYER, 2, 0x3E);
    NetUser me;
    netplay_local_user(&me);
    ui_text(me.name, &ns, 0x2A, 0x50, 1.0f);
    pic(PART_WIND, 0xF2, 2);
    ui_text(label(L_RECEIVER), &ls, 0x132, 4, 1.0f);
    int n = swap_peer_count(g.swap);
    for (int i = 0; i < SWAP_MAX_PEERS; i++)
        player_card(PART_OTHER, 0xF2, 0x16 + 0x28 * i);
    for (int i = 0; i < n; i++)
        ui_text(swap_peer_name(g.swap, i), &ns, 0x11A, 0x16 + 0x28 * i + 0x12, 1.0f);
    if (n > 0) /* the cursor window +0x60D0 (lc_cur, 0xD3 x 0x24) */
        ui_frame(ui_part(PART_CURSOR), 0xF2, 0x16 + 0x28 * g.cursor, 0xD3, 0x24, 4, ui_pulse(g.t));
    pic(PART_WIND, 2, 0x86);
    ui_text(label(L_PLAYERS), &ls, 0x20, 0x88, 1.0f);
    char num[16];
    snprintf(num, sizeof num, "%d", n);
    ui_text(num, &ls, 0x5C, 0x88, 1.0f);
    ui_text(label(L_SLASH), &ls, 0x66, 0x88, 1.0f);
    snprintf(num, sizeof num, "%d", SWAP_MAX_PEERS);
    ui_text(num, &ls, 0x72, 0x88, 1.0f);
}

/* FUN_089d5fe0: the team list (CTeamCardListWnd at (0xBE, 0x10)) and the side's title. */
static void draw_exchange(void)
{
    team_card_list_draw(g.team_cursor, g.team_scroll);
    TextStyle ls = label_style();
    pic(PART_WIND, 2, 0x1B);
    ui_text(label(swap_is_sender(g.swap) ? L_SENDER : L_RECEIVER), &ls, 0x42, 0x1D, 1.0f);
}

void team_wireless_draw(void)
{
    if (!g.running)
        return;
    if (g.mode == M_EXCHANGE)
        draw_exchange();
    else if (g.swap)
        draw_room();
    ui_ask_draw(&g.dlg);
    if (g.guide && g.guide[0]) { /* the key guide (FUN_08919ec8 at (2, 0xCE), cm_btn_p) */
        TextStyle kst = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
        key_guide_draw(g.guide, ui_part(0xE0), &kst, 2, 0xCE, 1.0f);
    }
}
