/* See matchmake.h and docs/matchmaking.md. Hand-written from:
 *   CMatchMakeMngr: ctor FUN_089510a0, Initialize FUN_089516cc, the mode switch
 *     FUN_0894bdec with its begin functions FUN_0894c10c..FUN_0894d738, the menus
 *     FUN_08951b5c (top), FUN_08951f70 (Rules), FUN_08952384 (Limited), FUN_08952798
 *     (Map), FUN_08953bb0 (Transfer), the popups FUN_08952bac, the per-frame greying
 *     FUN_08955d78, the inputs FUN_08955aac (top), FUN_0894d88c (Select Match Card),
 *     FUN_0894db40 / FUN_0894dc74 (delete), FUN_0894dd3c (Rules), FUN_0894df5c
 *     (Limited), FUN_0894e11c.. (the limit lists), FUN_0894ec80 (Map), FUN_0894edf8
 *     (Select Map), FUN_0894f618 (Select Team), FUN_0894fbf8 / FUN_0894fd58 (chart),
 *     FUN_0894fe6c (Transfer); createMatch FUN_08950890, deleteMatch FUN_08950954;
 *   CMatchMakeDataBase (0x394 bytes, FUN_08945aac, new card FUN_089467cc) and its
 *     rules, CRegulationDataBase (FUN_08a40d10) over a CBattleParam (FUN_0887e120);
 *   CMatchCardWnd (draw FUN_0894412c: FUN_089442d8 small, FUN_08944688 large);
 *   the info window FUN_0894a310 (kinds FUN_0894ac70, places 0x08c00240..);
 *   the emblem window FUN_08946d90 (draw FUN_0894727c / FUN_0894748c);
 *   CDamageSettingWnd (Create FUN_088b53d4, input FUN_088b56a4, draw FUN_088b59cc).
 * What is a guess is marked here and listed in docs/matchmaking.md. */
#include "matchmake.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_menu.h"
#include "damage_wnd.h"
#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "lesson_guide.h"
#include "match_export.h"
#include "match_progress.h"
#include "menu_title.h"
#include "numeric.h"
#include "mouse.h"
#include "netplay_net.h"
#include "osk.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "save_files.h"
#include "savedata.h"
#include "sound.h"
#include "team_card.h"
#include "team_rules.h"
#include "ui.h"

/* ---- data in the EBOOT (Ghidra - 0x08804000) ---- */

#define T_STRINGS 0x0047DD10u    /* CMatchMakeString (FUN_0895af20), 0xCA pointers */
#define T_CARD_NAMES 0x0047DCC0u /* "Match 01".. (createMatch, 0x08c81cc0) */
#define T_MATCH_FMT 0x0047DBF0u  /* PTR_s_MATCH_02d_08c81bf0: "MATCH%02d" */
#define T_BODY_ORDER 0x003E4A80u /* OKE Limit's rows: body ids (FUN_088d9590) */
#define T_BODY_NAME 0x00480DACu  /* COkeName (FUN_089f354c), 2 words a body */
#define T_WEAPON_NAME 0x0047744Cu /* FUN_088d8c0c, 0x3C */
#define T_OPTION_NAME 0x0047753Cu /* FUN_088d8c68, 0xB */
#define T_CPU_NAME 0x004775C8u    /* FUN_088d8d7c, 8 */
#define T_CHIP_NAME 0x00481100u   /* PGCHIP::GetCommandName (FUN_089fd570) */
#define T_POPUP_W 0x003FC410u     /* the nine popups' widths (0x08c00410) */
#define STR_COUNT 0xCA

/* ---- the Match Cards (Battle Mode block + 0x8F0, 0x394 each) ---- */

#define CARDS 16
#define CARD_SIZE 0x394
#define CARD_BASE 0x8F0
#define CARD_SELECTED 0x4230
#define TEAM_MAX 16
/* card offsets */
#define C_STATUS 0x000
#define C_NAME 0x004
#define C_NAME_MAX 12 /* help 0x85: the 12-character limit help */
#define C_ENTRIES 0x020
#define C_ENTRY 0x024  /* 16 x 0x1C: +0 team, +0x14, +0x18 progress (-1) */
#define C_ORDER 0x1E4  /* 16 words */
#define C_STYLE 0x224
#define C_REG 0x228
#define C_STAGES 0x310 /* 25 words */
#define C_FIXED 0x374
#define C_SEED 0x378
#define C_PROGRESS 0x38C
#define C_RESULTS 0x390
/* the rules (CRegulationDataBase) from C_REG: a CBattleParam, then the flags */
#define R_COND 0x00
#define R_SIZE 0x04
#define R_TIME 0x08
#define R_OFFMAP 0x0C
#define R_BARRICADE 0x10
#define R_DAMAGE 0x18
#define R_OKE 0x34    /* 0x25 bodies */
#define R_WEAPON 0x59 /* 0x3C weapons (0 none) */
#define R_OPTION 0x95 /* 0xB options (0 none) */
#define R_CPU 0xA0    /* 8 */
#define R_CHIP 0xA8   /* 0x36 chips (0 none) */
#define R_TEAM 0xE0   /* OKEs a team: 1-3 */
#define STAGES 25

static uint8_t *card(int i)
{
    return g_save.battle + CARD_BASE + CARD_SIZE * i;
}

static int rd(const uint8_t *p)
{
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

static void wr(uint8_t *p, int v)
{
    int32_t x = v;
    memcpy(p, &x, 4);
}

static float rdf(const uint8_t *p)
{
    float f;
    memcpy(&f, p, 4);
    return f;
}

static void wrf(uint8_t *p, float f)
{
    memcpy(p, &f, 4);
}

static int card_status(int i) { return i >= 0 && i < CARDS ? rd(card(i) + C_STATUS) : 0; }

/* FUN_08950bb4: the selected card, if it is in use; else -1. */
static int selected(void)
{
    int i = rd(g_save.battle + CARD_SELECTED);
    return i >= 0 && i < CARDS && card_status(i) != 0 ? i : -1;
}

static void set_selected(int i)
{
    wr(g_save.battle + CARD_SELECTED, i);
}

static uint8_t *reg(int i) { return card(i) + C_REG; }
static int entries(int i) { return SDL_clamp(rd(card(i) + C_ENTRIES), 0, TEAM_MAX); }
static int entry_team(int i, int e) { return rd(card(i) + C_ENTRY + 0x1C * e); }

/* CMatchMakeDataBase's ctor (FUN_08945aac with FUN_089459f0, FUN_08a40d10 and
 * FUN_0887e120), then the new card's FUN_089467cc and createMatch's name. The port's
 * save starts the block zeroed, so the ctor's defaults are written here too. */
static void card_create(int i)
{
    uint8_t *c = card(i);
    memset(c, 0, CARD_SIZE);
    for (int e = 0; e < TEAM_MAX; e++) {
        wr(c + C_ENTRY + 0x1C * e, -1);
        wr(c + C_ENTRY + 0x1C * e + 0x18, -1);
        wr(c + C_ORDER + 4 * e, -1);
    }
    uint8_t *r = c + C_REG;
    wrf(r + R_SIZE, 540.0f);
    wrf(r + R_TIME, 30.0f);
    wrf(r + R_OFFMAP, 1.0f);
    wr(r + R_BARRICADE, 1);
    for (int d = 0; d < 4; d++)
        wr(r + R_DAMAGE + 4 * d, 1);
    memset(r + R_OKE, 1, 0x25);
    memset(r + R_WEAPON, 1, 0x3C);
    memset(r + R_OPTION, 1, 0xB);
    memset(r + R_CPU, 1, 8);
    memset(r + R_CHIP, 1, 0x36);
    memset(r + 0xDE, 1, 2);
    wr(r + R_TEAM, 3);
    wr(r + 0xE4, 0x19);
    wr(c + C_PROGRESS, -1);
    /* FUN_089467cc */
    wr(c + C_STATUS, 1);
    wr(c + C_STYLE, 0);
    wr(c + C_STAGES + 4 * 12, 1);
    wrf(r + R_TIME, 120.0f);
    uint32_t p = gamedata_word(T_CARD_NAMES + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    const char *name = p ? gamedata_string(p) : NULL;
    snprintf((char *)c + C_NAME, C_NAME_MAX + 1, "%s", name ? name : "Match");
    SDL_Log("[matchmake] card %d created", i + 1);
}

/* deleteMatch (FUN_08950954, FUN_0889aac0): the slot is unused again. */
static void card_delete(int i)
{
    if (selected() == i)
        set_selected(-1);
    match_export_delete(i); /* an installed card takes its installed teams and OKEs along */
    SDL_Log("[matchmake] card %d deleted", i + 1);
}

/* FUN_08946530: any rule limits something ("Limited: Yes"). */
static bool all_on(const uint8_t *p, int from, int n)
{
    for (int k = from; k < n; k++)
        if (p[k] != 1)
            return false;
    return true;
}

static bool oke_limited(int i) { return !all_on(reg(i) + R_OKE, 0, 0x25); }
static bool weapon_limited(int i) { return !all_on(reg(i) + R_WEAPON, 1, 0x3C) || !all_on(reg(i) + R_OPTION, 1, 0xB); }
static bool cpu_limited(int i) { return !all_on(reg(i) + R_CPU, 0, 8); }
static bool chip_limited(int i) { return !all_on(reg(i) + R_CHIP, 1, 0x36); }
static int team_limit(int i) { return SDL_clamp(rd(reg(i) + R_TEAM), 1, 3); }

static bool limited(int i)
{
    return oke_limited(i) || weapon_limited(i) || team_limit(i) < 3 || cpu_limited(i) || chip_limited(i);
}

static int stage_count(int i)
{
    int n = 0;
    for (int s = 0; s < STAGES; s++)
        n += rd(card(i) + C_STAGES + 4 * s) != 0;
    return n;
}

/* The stage the info window shows: the one map, or RANDOM (0x19) for several. */
static int shown_stage(int i)
{
    if (stage_count(i) != 1)
        return 0x19;
    for (int s = 0; s < STAGES; s++)
        if (rd(card(i) + C_STAGES + 4 * s))
            return s;
    return 0x19;
}

/* SetEntry (FUN_08946860): add a team at the end, or take one out and close the gap. */
static void entry_set(int i, int team, bool on)
{
    uint8_t *c = card(i);
    int n = entries(i), at = -1;
    for (int e = 0; e < n; e++)
        if (entry_team(i, e) == team)
            at = e;
    if (on && at < 0 && n < TEAM_MAX) {
        wr(c + C_ENTRY + 0x1C * n, team);
        wr(c + C_ENTRY + 0x1C * n + 0x18, -1);
        wr(c + C_ORDER + 4 * n, n);
        wr(c + C_ENTRIES, n + 1);
    } else if (!on && at >= 0) {
        memmove(c + C_ENTRY + 0x1C * at, c + C_ENTRY + 0x1C * (at + 1), (size_t)(0x1C * (n - at - 1)));
        wr(c + C_ENTRY + 0x1C * (n - 1), -1);
        wr(c + C_ENTRY + 0x1C * (n - 1) + 0x18, -1);
        /* the order: drop `at`, number the later ones down */
        int out = 0;
        for (int e = 0; e < n; e++) {
            int o = rd(c + C_ORDER + 4 * e);
            if (o == at)
                continue;
            wr(c + C_ORDER + 4 * out++, o > at ? o - 1 : o);
        }
        for (; out < TEAM_MAX; out++)
            wr(c + C_ORDER + 4 * out, -1);
        wr(c + C_ENTRIES, n - 1);
    }
}

/* FUN_08945f2c: shuffle the battle order (Fisher-Yates from the end). */
static void shuffle(int i)
{
    uint8_t *c = card(i);
    for (int k = entries(i) - 1; k > 0; k--) {
        int j = (int)(SDL_rand_bits() % (uint32_t)k);
        int a = rd(c + C_ORDER + 4 * k), b = rd(c + C_ORDER + 4 * j);
        wr(c + C_ORDER + 4 * k, b);
        wr(c + C_ORDER + 4 * j, a);
    }
}

/* ---- strings ---- */

static const char *ptr_string(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static const char *nz(const char *s) { return s ? s : ""; }

/* CMatchMakeString::GetString: out of range gives "<<Error>>" (1). */
static const char *S(int id)
{
    return nz(ptr_string(T_STRINGS, id >= 0 && id < STR_COUNT ? id : 1));
}

/* "%s" filled in, as the game's sprintf (FUN_08b3fa60) does. */
static const char *fmt1(char *out, size_t n, int id, const char *arg)
{
    const char *f = S(id), *p = strstr(f, "%s");
    if (!p)
        snprintf(out, n, "%s", f);
    else
        snprintf(out, n, "%.*s%s%s", (int)(p - f), f, arg, p + 2);
    return out;
}

static const char *body_name(int body) { return nz(ptr_string(T_BODY_NAME, 2 * body)); }

/* ---- screens ---- */

typedef enum {
    MM_TOP,      /* mode 2 */
    MM_CARDS,    /* 3: Select Match Card */
    MM_RULES,    /* 6 */
    MM_LIMIT,    /* 7: Limited */
    MM_LIST,     /* 8-0xD, 0x11, 0x12, 0x15: a popup (which: g.list_kind) */
    MM_NUMBER,   /* 0xE Match Time, 0x13 the off-map time limit */
    MM_FIELD,    /* 0xF: Map */
    MM_STAGES,   /* 0x10: Select Map */
    MM_DAMAGE,   /* 0x14 */
    MM_TEAMS,    /* 0x16: Select Team */
    MM_CHART,    /* 0x17: View Match Chart */
    MM_NAME,     /* 0x19: Change Match Name */
    MM_TRANSFER, /* 0x1A */
    MM_ASK,      /* 4, 5, 0x18, 0x1E */
    MM_MESSAGE,  /* 0x20 */
    MM_FILES,    /* CMatchFileWnd: the MATCH / RATE folder's list */
    MM_FILES_IO, /* CMatchFileWnd states 3-6: the file being saved or loaded */
    /* Start Match: CMatchMakeProgressMngr (ctor FUN_089597cc), its modes 0/1 the chart
     * or table with the next battle, 2 the ranking, 6 battle-stopped notice (4 and 5, the
     * yes / no questions, are MM_ASK). */
    MM_PROGRESS,
    MM_RANKING,
    MM_STOPPED,
} Mode;

enum { POP_OKE, POP_WEAPON, POP_TEAM, POP_CPU, POP_CHIP, POP_MATCH, POP_SIZE, POP_BARRICADE, POP_COND, POPUPS };
enum { ASK_DELETE, ASK_FIX, ASK_START, ASK_STOP, ASK_FINISH };

#define TITLE_H 0x19 /* the title stack's height (FUN_0895ef4c), as the port's popups use it */
#define CARD_SMALL_W 0xD2
#define CARD_SMALL_H 0x53
#define CARD_LARGE_W 0xFD
#define CARD_LARGE_H 0xE0

static struct {
    Mode mode, back; /* back: where a message or question returns */
    UiMenu top, rules, limit, field, transfer;
    UiPopup pop;
    int list_kind;
    int number, number_min, number_max; /* the number box's value */
    bool number_offmap;
    DamageWnd damage;
    int card_cursor, card_scroll;
    int team_cursor, team_scroll, team_list[TEAM_MAX], team_count;
    int pending[TEAM_MAX], pending_count; /* Select Team's choice before circle */
    int stage_list[STAGES], stage_n, stage_cursor, stage_scroll;
    int lg_row, lg_col, lg_rtop, lg_ctop; /* the league table's cursor cell and scroll */
    bool stage_mark[STAGES];
    UiAsk ask;
    int ask_kind, ask_card;
    const char *message;
    char message_buf[160];
    bool message_ok; /* a "saved" / "loaded" notice, not an error */
    bool naming, done;
    /* Transfer Match Data (CMatchFileWnd): 0 Import, 1 Export, 2 Export Results */
    SaveFiles files;
    int xfer_op;
    char preview_file[SAVE_FILE_MAX]; /* Import: the file under the cursor read (FUN_088ee1e8) */
    bool preview_busy, preview_read, preview_ok;
    int preview_teams, preview_okes;
    /* Start Match */
    float wait;        /* the countdown's seconds so far (progress +0x14) */
    int display;       /* the league table's display mode, 0-3 (square) */
    int rank_top, rank_shown; /* the ranking's first row shown, rows that fit */
    bool battle_now;   /* matchmake_update returns 2 */
} g;

/* Network Play (see matchmake_net_begin) */
#define NET_KEEP_START CARD_BASE
#define NET_KEEP_SIZE (CARD_SELECTED + 4 - CARD_BASE)
#define NET_TEXT_MAX 160
static struct {
    bool on, host, have;
    uint8_t kept[NET_KEEP_SIZE];
    char question[NET_TEXT_MAX];
} s_net;

/* ---- menus ---- */

static void sub_menu(UiMenu *m)
{
    ui_menu_init(m, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
}

/* setupTopMenu & co.: an item is listed when its menu word (0x35 + id, FUN_0895e6e4)
 * is 1, or 2 with the "new" mark. */
static void build(UiMenu *m, int word, int count, int text, int help)
{
    sub_menu(m);
    for (int id = 0; id < count; id++) {
        int state = savedata_menu_limit(word + id);
        if (state != 1 && state != 2)
            continue;
        UiMenuItem *it = ui_menu_add(m, S(text + id), id, help + id, PART_BF_MENB4, PART_BF_MENL4);
        if (it) {
            it->is_new = state == 2;
            it->guide = word + id + 1; /* the lesson guide (FUN_0893c16c(5, ..)) */
        }
    }
}

static UiMenuItem *item_of(UiMenu *m, int id)
{
    for (int i = 0; i < m->count; i++)
        if (m->item[i].id == id)
            return &m->item[i];
    return NULL;
}

static void grey(UiMenu *m, int id, bool off, int help)
{
    UiMenuItem *it = item_of(m, id);
    if (it) {
        it->disabled = off;
        it->help = help;
    }
}

static bool card_entries_ok(int i);

/* FUN_08955d78: each frame, which items are greyed and their help; the entered teams
 * are checked against the card's rules (check_entries). */
static void refresh_items(void)
{
    int i = selected();
    bool has = i >= 0, installed = has && card_status(i) == 3, two = has && entries(i) > 1;
    for (int id = 0; id < 7; id++)
        grey(&g.top, id, false, 0x81 + id);
    if (!has)
        for (int id = 1; id < 7; id++)
            if (id != 5)
                grey(&g.top, id, true, 0xB9);
    if (has) {
        if (installed)
            grey(&g.top, 1, false, 0xB2);
        if (!two) {
            grey(&g.top, 3, true, 0xBD);
            grey(&g.top, 6, true, 0xBD);
        } else if (!card_entries_ok(i)) {
            grey(&g.top, 3, true, 0xBF);
            grey(&g.top, 6, true, 0xC0);
        }
        if (installed)
            grey(&g.top, 4, true, 0xC3);
    }
    if (s_net.on) { /* not-in-wireless-play message (0xC2) */
        grey(&g.top, 4, true, 0xC2);
        grey(&g.top, 5, true, 0xC2);
    }
    for (int id = 0; id < 6; id++)
        grey(&g.rules, id, installed && id != 0, installed ? (id == 0 ? 0xB3 : 0xC3) : 0x88 + id);
    for (int id = 0; id < 5; id++)
        grey(&g.limit, id, false, installed ? 0xB4 + id : 0x8E + id);
    /* Transfer: Import needs room (0xC5 no card, 0xC6 no team, 0xC7 no OKE card: only
     * the first is checked); Export a card of the player's with two teams; Export
     * Results a finished match (progress 1). */
    bool room = false;
    for (int c = 0; c < CARDS; c++)
        room |= card_status(c) == 0;
    grey(&g.transfer, 0, !room, room ? 0x99 : 0xC5);
    grey(&g.transfer, 1, !has || installed || !two, !has ? 0xBA : installed ? 0xC4 : !two ? 0xBE : 0x9A);
    bool done = has && rd(card(i) + C_PROGRESS) == 1 && rd(card(i) + C_RESULTS) != 0;
    grey(&g.transfer, 2, !done, !has ? 0xBA : rd(card(i) + C_PROGRESS) != 1 ? 0xBB : !done ? 0xC9 : 0x9B);
}

/* ---- popups (FUN_08952bac): x 0x8C, the width from 0x08c00410, at most 0xC6 high ---- */

static const int k_pop_y[POPUPS] = {2, 2, 0x28, 0x3B, 2, 0x15, 0x15, 0x28, 0x61}; /* + the title height */

static void open_list(int kind)
{
    int i = selected();
    UiPopup *p = &g.pop;
    ui_popup_init(p, 0x8C, TITLE_H + k_pop_y[kind], (int)gamedata_word(T_POPUP_W + 4u * (uint32_t)kind, 0x8C));
    p->max_h = 0xC6;
    const uint8_t *r = reg(i);
    switch (kind) {
    case POP_OKE: /* FUN_088d9590's order; marked = banned (FUN_0894e11c saves !mark) */
        for (int row = 0; row < 0x25; row++) {
            int body = (int)gamedata_word(T_BODY_ORDER + 4u * (uint32_t)row, (uint32_t)row);
            ui_popup_add(p, body_name(body), 0x8E);
            p->mark[row] = r[R_OKE + SDL_clamp(body, 0, 0x24)] == 0;
        }
        break;
    case POP_WEAPON: /* weapons 1-0x3B, then options 1-10 */
        for (int w = 1; w < 0x3C; w++) {
            ui_popup_add(p, nz(ptr_string(T_WEAPON_NAME, w)), 0x8F);
            p->mark[p->count - 1] = r[R_WEAPON + w] == 0;
        }
        for (int o = 1; o < 0xB; o++) {
            ui_popup_add(p, nz(ptr_string(T_OPTION_NAME, o)), 0x8F);
            p->mark[p->count - 1] = r[R_OPTION + o] == 0;
        }
        break;
    case POP_TEAM: /* "Up to 3 OKEs" (3), "Up to 2 OKEs" (2), "1 OKE" (1) */
        for (int k = 0; k < 3; k++)
            ui_popup_add(p, S(0x1F + k), 0x90);
        p->cursor = 3 - team_limit(i);
        break;
    case POP_CPU:
        for (int c = 0; c < 8; c++) {
            ui_popup_add(p, nz(ptr_string(T_CPU_NAME, c)), 0x91);
            p->mark[c] = r[R_CPU + c] == 0;
        }
        break;
    case POP_CHIP:
        for (int c = 1; c < 0x36; c++) {
            ui_popup_add(p, nz(ptr_string(T_CHIP_NAME, c)), 0x92);
            p->mark[c - 1] = r[R_CHIP + c] == 0;
        }
        break;
    case POP_MATCH:
        for (int k = 0; k < 3; k++)
            ui_popup_add(p, S(0x22 + k), 0x93 + k);
        p->cursor = SDL_clamp(rd(card(i) + C_STYLE), 0, 2);
        break;
    case POP_SIZE:
        for (int k = 0; k < 3; k++)
            ui_popup_add(p, S(0x25 + k), 0x97);
        p->cursor = SDL_clamp((int)rdf(r + R_SIZE) / 180 - 1, 0, 2);
        break;
    case POP_BARRICADE:
        for (int k = 0; k < 3; k++)
            ui_popup_add(p, S(0x28 + k), 0x98);
        p->cursor = SDL_clamp(rd(r + R_BARRICADE), 0, 2);
        break;
    case POP_COND:
        for (int k = 0; k < 4; k++)
            ui_popup_add(p, S(0x32 + k), 0xA0 + k);
        p->cursor = SDL_clamp(rd(r + R_COND), 0, 3);
        break;
    }
    if (kind == POP_TEAM || kind == POP_MATCH || kind == POP_SIZE || kind == POP_BARRICADE || kind == POP_COND)
        p->mark[p->cursor] = true; /* the current value, lit as PPSSPP shows it */
    p->top = 0;
    if (p->cursor >= ui_popup_rows(p))
        p->top = p->cursor - ui_popup_rows(p) + 1;
    g.list_kind = kind;
    g.mode = MM_LIST;
}

static bool multi_list(int kind)
{
    return kind == POP_OKE || kind == POP_WEAPON || kind == POP_CPU || kind == POP_CHIP;
}

static void close_list_to_menu(void)
{
    int k = g.list_kind;
    g.mode = k == POP_SIZE || k == POP_BARRICADE ? MM_FIELD : k == POP_MATCH || k == POP_COND ? MM_RULES : MM_LIMIT;
}

static void open_number(bool offmap)
{
    int i = selected();
    g.number_offmap = offmap;
    if (offmap) { /* +0x74 under the barricade popup: 1-10 s (FUN_0887e338) */
        g.number = (int)rdf(reg(i) + R_OFFMAP);
        g.number_min = 1;
        g.number_max = 10;
    } else { /* +0x70: 30-300 s (FUN_0887e2f8) */
        g.number = (int)rdf(reg(i) + R_TIME);
        g.number_min = 30;
        g.number_max = 300;
    }
    g.number = SDL_clamp(g.number, g.number_min, g.number_max);
    g.mode = MM_NUMBER;
}

static void message(const char *text, Mode back)
{
    snprintf(g.message_buf, sizeof g.message_buf, "%s", nz(text));
    g.message = g.message_buf;
    g.message_ok = false;
    g.back = back;
    g.mode = MM_MESSAGE;
}

static void ask(int kind, const char *question, Mode back)
{
    g.ask_kind = kind;
    g.back = back;
    ui_ask_open(&g.ask, question, S(0x4D), S(0x4E), 1); /* FUN_088c10b4(1): on No */
    g.mode = MM_ASK;
}

/* ---- Select Map (CStageSelectWnd +0x7C, several marked) ---- */

static void open_stages(void)
{
    int i = selected();
    g.stage_n = 0;
    for (int place = 0; place < STAGES + 1 && g.stage_n < STAGES; place++)
        for (int s = 0; s < STAGES; s++)
            if (battle_menu_stage_place(s) == place && savedata_stage_available(s))
                g.stage_list[g.stage_n++] = s;
    /* beginModeRegulationFieldSelect (FUN_0894caa8): one map is the cursor's; several
     * are marked, the cursor on the first in list order. */
    int count = stage_count(i);
    g.stage_cursor = 0;
    for (int k = 0; k < g.stage_n; k++) {
        bool on = rd(card(i) + C_STAGES + 4 * g.stage_list[k]) != 0;
        g.stage_mark[k] = on && count > 1;
        if (on && (count == 1 || !g.stage_mark[g.stage_cursor]))
            g.stage_cursor = k;
    }
    g.stage_scroll = SDL_max(0, g.stage_cursor - 2); /* as battle_menu.c opens the row */
    g.mode = MM_STAGES;
}

/* ---- Select Team (+0x68: the player's teams in use) ---- */

static void open_teams(void)
{
    int i = selected();
    g.team_count = 0;
    if (s_net.on) { /* Network Play: the room's two teams (port choice, as the Battle Arena's) */
        for (int t = 0; t < 2; t++)
            if (savedata_team_status(NET_TEAM(t)) != 0)
                g.team_list[g.team_count++] = NET_TEAM(t);
    } else {
        for (int t = 0; t < SAVE_TEAMS; t++)
            if (savedata_team_status(t) != 0)
                g.team_list[g.team_count++] = t;
    }
    g.pending_count = 0;
    for (int e = 0; e < entries(i); e++)
        g.pending[g.pending_count++] = entry_team(i, e);
    g.team_cursor = SDL_clamp(g.team_cursor, 0, SDL_max(0, g.team_count - 1));
    g.mode = MM_TEAMS;
}

static int pending_index(int team)
{
    for (int k = 0; k < g.pending_count; k++)
        if (g.pending[k] == team)
            return k;
    return -1;
}

/* ---- the entry check (CMatchMakeMngr's, FUN_08b88c20) ----
 * Each entered team is checked against the card's own rules (team_rules.c), then: a
 * manual OKE when the entered teams hold more than one (offline every manual OKE is
 * the one pad's) breaks the rule (0x6C), and with Destroy Leader (victory 3) the first
 * slot must hold a member (0x6E). A breach greys Start Match / Proceed (0xBF / 0xC0)
 * and Select Team shows why under the cursor (FUN_08956408). */

typedef struct EntryCheck {
    int team;        /* -1 none */
    bool breach;
    char text[0x81]; /* the message (FUN_08b89294, 0x81 bytes) */
} EntryCheck;
static EntryCheck g_check[TEAM_MAX];

static const char *fmt2(char *out, size_t n, int id, const char *a, const char *b)
{
    char tmp[0x100];
    fmt1(tmp, sizeof tmp, id, a);
    const char *p = strstr(tmp, "%s");
    if (!p)
        SDL_strlcpy(out, tmp, n);
    else
        snprintf(out, n, "%.*s%s%s", (int)(p - tmp), tmp, b, p + 2);
    return out;
}

/* FUN_08b89294: the first breach, as text. */
static void breach_text(char *out, size_t n, const TeamBreach *r)
{
    char num[8];
    out[0] = 0;
    if (r->team[BREACH_UNUSED]) {
        snprintf(out, n, "%s", S(0x62));
        return;
    }
    if (r->team[BREACH_COUNT]) {
        snprintf(num, sizeof num, "%d", r->okes);
        fmt1(out, n, 0x63, num);
        return;
    }
    if (r->team[BREACH_WEIGHT] || r->team[BREACH_MANUAL]) {
        snprintf(out, n, "%s", S(r->team[BREACH_WEIGHT] ? 0x64 : 0x65));
        return;
    }
    for (int m = 0; m < 3; m++) {
        snprintf(num, sizeof num, "%d", m + 1); /* "OKE 1".."OKE 3" (FUN_089e3b24) */
        const int *o = r->oke[m];
        if (o[BREACH_BODY] >= 0) {
            fmt2(out, n, 0x66, num, body_name(o[BREACH_BODY]));
            return;
        }
        if (o[BREACH_WEAPON] >= 0) {
            fmt2(out, n, 0x67, num, nz(ptr_string(T_WEAPON_NAME, o[BREACH_WEAPON])));
            return;
        }
        if (o[BREACH_OPTION] >= 0) {
            fmt2(out, n, 0x68, num, nz(ptr_string(T_OPTION_NAME, o[BREACH_OPTION])));
            return;
        }
        if (o[BREACH_CPU] >= 0) {
            fmt2(out, n, 0x69, num, nz(ptr_string(T_CPU_NAME, o[BREACH_CPU])));
            return;
        }
        if (o[BREACH_CHIP] >= 0) {
            fmt2(out, n, 0x6A, num, nz(ptr_string(T_CHIP_NAME, o[BREACH_CHIP])));
            return;
        }
        if (o[BREACH_LOAD] >= 0) {
            fmt1(out, n, 0x6B, num);
            return;
        }
        /* a kind breach (program / manual) has no message in the game */
    }
}

static bool manual_member(int team, int m)
{
    int c = savedata_team_member(team, m);
    return c >= 0 && team_rules_card_status(c) != 0 && team_rules_manual(c);
}

/* FUN_08b88c20 on card i with `teams` entered. Manual OKEs are counted per controller
 * port (offline all on port 0; in Network Play each player's own, FUN_08980cb0) and
 * per card: two manual OKEs on one port, or one manual card entered twice, break the
 * rule (0x6C offline, 0x6D in Network Play). */
static void check_entries(int i, const int *teams, int n)
{
    const uint8_t *rules = reg(i);
    int per_port[NET_MAX_USERS] = {0};
    static int per_card[NET_CARD_END];
    memset(per_card, 0, sizeof per_card);
    for (int e = 0; e < n; e++)
        for (int m = 0; m < 3; m++)
            if (teams[e] >= 0 && manual_member(teams[e], m)) {
                int c = savedata_team_member(teams[e], m);
                int port = team_rules_card_port(c);
                if (port >= 0 && port < NET_MAX_USERS)
                    per_port[port]++;
                if (c < NET_CARD_END)
                    per_card[c]++;
            }
    int victory = rd(rules + R_COND); /* CBattleParam +0 (FUN_0887e210) */
    for (int e = 0; e < TEAM_MAX; e++) {
        EntryCheck *c = &g_check[e];
        memset(c, 0, sizeof *c);
        c->team = e < n ? teams[e] : -1;
        if (c->team < 0)
            continue;
        TeamBreach r;
        if (!team_rules_check_team(&r, c->team, rules)) {
            c->breach = true;
            breach_text(c->text, sizeof c->text, &r);
            continue;
        }
        bool clash = false;
        for (int m = 0; m < 3; m++) {
            if (!manual_member(c->team, m))
                continue;
            int card = savedata_team_member(c->team, m);
            int port = team_rules_card_port(card);
            clash |= port >= 0 && port < NET_MAX_USERS && per_port[port] >= 2;
            clash |= card < NET_CARD_END && per_card[card] >= 2;
        }
        if (clash) {
            c->breach = true;
            snprintf(c->text, sizeof c->text, "%s", S(team_rules_net() ? 0x6D : 0x6C));
        } else if (victory == 3 && savedata_team_member(c->team, 0) < 0) {
            c->breach = true;
            snprintf(c->text, sizeof c->text, "%s", S(0x6E));
        }
    }
}

/* The entered teams of card i all keep the rules (FUN_08955d78's bVar5). */
static bool card_entries_ok(int i)
{
    int teams[TEAM_MAX] = {0}, n = entries(i);
    for (int e = 0; e < n; e++)
        teams[e] = entry_team(i, e);
    check_entries(i, teams, n);
    for (int e = 0; e < n; e++)
        if (g_check[e].breach)
            return false;
    return true;
}

/* Select Team's help: why the team under the cursor breaks the rules, if it's
 * entered (FUN_08956408), else NULL. */
static const char *team_breach_help(void)
{
    int i = selected();
    if (i < 0 || g.team_count <= 0)
        return NULL;
    int team = g.team_list[g.team_cursor];
    check_entries(i, g.pending, g.pending_count);
    for (int e = 0; e < g.pending_count; e++)
        if (g_check[e].team == team && g_check[e].breach && g_check[e].text[0])
            return g_check[e].text;
    return NULL;
}

/* ---- open ---- */

void matchmake_open(void)
{
    memset(&g, 0, sizeof g);
    build(&g.top, 0x47, 7, 7, 0x81);
    build(&g.rules, 0x4E, 6, 0xE, 0x88);
    build(&g.limit, 0x54, 5, 0x14, 0x8E);
    build(&g.field, 0x59, 3, 0x19, 0x96);
    build(&g.transfer, 0x5C, 3, 0x1C, 0x99);
    refresh_items();
    ui_menu_open(&g.top);
    g.mode = MM_TOP;
    int s = selected();
    g.card_cursor = s >= 0 ? s : 0;
    SDL_Log("[matchmake] open, card %d selected", s + 1);
}

/* ---- update ---- */

static bool installed(void)
{
    return selected() >= 0 && card_status(selected()) == 3;
}

static void update_top(void)
{
    UiMenu *m = &g.top;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.done = true;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || m->count == 0)
        return;
    UiMenuItem *it = &m->item[m->cursor];
    if (it->disabled) {
        sound_se(SE_ERROR, 1.0f);
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    if (it->is_new) { /* FUN_0893be88 / FUN_08ad79a8 */
        savedata_set_menu_limit(0x47 + it->id, 1);
        it->is_new = false;
    }
    switch (it->id) {
    case 0:
        g.card_cursor = selected() >= 0 ? selected() : g.card_cursor;
        g.mode = MM_CARDS;
        break;
    case 1:
        g.mode = MM_RULES;
        ui_menu_open(&g.rules);
        break;
    case 2:
        open_teams();
        break;
    case 3:
        g.mode = MM_CHART;
        g.lg_row = g.lg_col = g.lg_rtop = g.lg_ctop = 0;
        break;
    case 4: {
        char name[C_NAME_MAX + 1];
        snprintf(name, sizeof name, "%s", (const char *)card(selected()) + C_NAME);
        osk_open(S(0xB), name, C_NAME_MAX);
        g.naming = true;
        g.mode = MM_NAME;
        break;
    }
    case 5:
        g.mode = MM_TRANSFER;
        ui_menu_open(&g.transfer);
        break;
    case 6:
        ask(ASK_START, S(0x59), MM_TOP);
        break;
    }
}

static void update_cards(void)
{
    int old = g.card_cursor, hit;
    if ((mouse_click(&g.card_cursor, &hit) || mouse_hover(&g.card_cursor, &hit)) && hit < CARDS)
        g.card_cursor = hit; /* port: mouse */
    else if (pad_repeat(PSP_CTRL_UP))
        g.card_cursor = g.card_cursor > 0 ? g.card_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? CARDS - 1 : 0;
    else if (pad_repeat(PSP_CTRL_DOWN))
        g.card_cursor = g.card_cursor < CARDS - 1 ? g.card_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.card_cursor;
    if (g.card_cursor != old)
        sound_se(SE_CURSOR, 1.0f);
    if (g.card_cursor < g.card_scroll)
        g.card_scroll = g.card_cursor;
    if (g.card_cursor >= g.card_scroll + 2)
        g.card_scroll = g.card_cursor - 1;
    int c = g.card_cursor;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (card_status(c) == 0)
            card_create(c);
        set_selected(c); /* setSelectMatch (FUN_08950ac8) */
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
    } else if (pad_pressed(PSP_CTRL_SQUARE) && card_status(c) != 0) {
        g.ask_card = c; /* mode 4 (0x5C), or 5 (0x5D) for an installed card */
        ask(ASK_DELETE, S(card_status(c) == 3 ? 0x5D : 0x5C), MM_CARDS);
    }
}

static void update_rules(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || g.rules.count == 0)
        return;
    UiMenuItem *it = &g.rules.item[g.rules.cursor];
    if (it->disabled) {
        sound_se(SE_ERROR, 1.0f);
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    switch (it->id) {
    case 0: g.mode = MM_LIMIT; ui_menu_open(&g.limit); break;
    case 1: open_list(POP_MATCH); break;
    case 2: open_number(false); break;
    case 3: g.mode = MM_FIELD; ui_menu_open(&g.field); break;
    case 4: { /* CDamageSettingWnd: the four switches of the card's CBattleParam */
        bool on[DAMAGE_ROWS];
        for (int d = 0; d < DAMAGE_ROWS; d++)
            on[d] = rd(reg(selected()) + R_DAMAGE + 4 * d) != 0;
        damage_wnd_open(&g.damage, 0x8C, TITLE_H + 0x4E, on);
        g.mode = MM_DAMAGE;
        break;
    }
    case 5: open_list(POP_COND); break;
    }
}

static void update_limit(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_RULES;
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE) && g.limit.count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        static const int k_kind[5] = {POP_OKE, POP_WEAPON, POP_TEAM, POP_CPU, POP_CHIP};
        open_list(k_kind[ui_menu_id(&g.limit)]);
    }
}

static void update_field(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_RULES;
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE) && g.field.count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        switch (ui_menu_id(&g.field)) {
        case 0: open_stages(); break;
        case 1: open_list(POP_SIZE); break;
        case 2: open_list(POP_BARRICADE); break;
        }
    }
}

/* The lists: up / down, circle keeps, cross drops. In the four limit lists triangle
 * marks a row (Select Item / Cancel Item), refused on an installed card (0xC3). */
static void update_list(void)
{
    int k = g.list_kind, i = selected();
    if (multi_list(k) && pad_pressed(PSP_CTRL_TRIANGLE)) {
        if (installed()) {
            message(S(0xC3), MM_LIST);
            return;
        }
        g.pop.mark[g.pop.cursor] = !g.pop.mark[g.pop.cursor];
        sound_se(SE_DECIDE, 1.0f);
        return;
    }
    int r = ui_popup_update(&g.pop);
    if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        close_list_to_menu();
        return;
    }
    if (r < 0)
        return;
    sound_se(SE_DECIDE, 1.0f);
    uint8_t *rg = reg(i);
    switch (k) {
    case POP_OKE:
        if (!installed())
            for (int row = 0; row < 0x25; row++) {
                int body = (int)gamedata_word(T_BODY_ORDER + 4u * (uint32_t)row, (uint32_t)row);
                rg[R_OKE + SDL_clamp(body, 0, 0x24)] = !g.pop.mark[row];
            }
        break;
    case POP_WEAPON:
        if (!installed()) {
            for (int w = 1; w < 0x3C; w++)
                rg[R_WEAPON + w] = !g.pop.mark[w - 1];
            for (int o = 1; o < 0xB; o++)
                rg[R_OPTION + o] = !g.pop.mark[0x3B + o - 1];
        }
        break;
    case POP_TEAM: wr(rg + R_TEAM, 3 - r); break;
    case POP_CPU:
        if (!installed())
            for (int c = 0; c < 8; c++)
                rg[R_CPU + c] = !g.pop.mark[c];
        break;
    case POP_CHIP:
        if (!installed())
            for (int c = 1; c < 0x36; c++)
                rg[R_CHIP + c] = !g.pop.mark[c - 1];
        break;
    case POP_MATCH: wr(card(i) + C_STYLE, r); break;
    case POP_SIZE: wrf(rg + R_SIZE, 180.0f * (float)(r + 1)); break;
    case POP_BARRICADE: /* mode 0x12 -> 0x13: without a barricade, then the off-map time limit */
        wr(rg + R_BARRICADE, r);
        if (r != 0)
            break;
        memset(g.pop.mark, 0, sizeof g.pop.mark); /* the popup stays, the choice lit */
        g.pop.mark[r] = true;
        open_number(true);
        return;
    case POP_COND: wr(rg + R_COND, r); break;
    }
    close_list_to_menu();
}

/* CNumberInput (FUN_089e10e0): the port steps the value with up / down (1) and left /
 * right (10), circle keeps it, cross drops it (the game's digit-by-digit editing isn't
 * traced: guess). */
static void update_number(void)
{
    int old = g.number, hit;
    if (mouse_take(&g.number, &hit)) /* port: the arrows (hit 0 up, 1 down) */
        g.number += hit == 0 ? 1 : -1;
    else if (pad_repeat(PSP_CTRL_UP))
        g.number++;
    else if (pad_repeat(PSP_CTRL_DOWN))
        g.number--;
    else if (pad_repeat(PSP_CTRL_RIGHT))
        g.number += 10;
    else if (pad_repeat(PSP_CTRL_LEFT))
        g.number -= 10;
    g.number = SDL_clamp(g.number, g.number_min, g.number_max);
    if (g.number != old)
        sound_se(SE_CURSOR, 1.0f);
    Mode back = g.number_offmap ? MM_FIELD : MM_RULES;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        wrf(reg(selected()) + (g.number_offmap ? R_OFFMAP : R_TIME), (float)g.number);
        g.mode = back;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = back;
    }
}

/* CDamageSettingWnd (damage_wnd.c): circle keeps the switches, cross drops them. */
static void update_damage(float dt)
{
    int r = damage_wnd_update(&g.damage, dt);
    if (r == 1) {
        sound_se(SE_DECIDE, 1.0f);
        for (int d = 0; d < DAMAGE_ROWS; d++)
            wr(reg(selected()) + R_DAMAGE + 4 * d, g.damage.on[d]);
        g.mode = MM_RULES;
    } else if (r == 0) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_RULES;
    }
}

/* FUN_0894edf8: left / right move, triangle marks a map for the random choice, circle
 * keeps the marked maps (or the cursor's alone when none is marked). */
static void update_stages(void)
{
    int old = g.stage_cursor, hit;
    bool mark_click = false;
    /* port: click a picture to move to it; click the cursor's picture to mark it (triangle) */
    if (mouse_take(&g.stage_cursor, &hit) && hit < g.stage_n) {
        if (hit == g.stage_cursor)
            mark_click = true;
        else
            g.stage_cursor = hit;
    } else if (pad_repeat(PSP_CTRL_LEFT) && g.stage_cursor > 0)
        g.stage_cursor--;
    else if (pad_repeat(PSP_CTRL_RIGHT) && g.stage_cursor < g.stage_n - 1)
        g.stage_cursor++;
    if (old != g.stage_cursor)
        sound_se(SE_CURSOR, 1.0f);
    if (g.stage_cursor < g.stage_scroll)
        g.stage_scroll = g.stage_cursor;
    if (g.stage_cursor > g.stage_scroll + 2)
        g.stage_scroll = g.stage_cursor - 2;
    if ((pad_pressed(PSP_CTRL_TRIANGLE) || mark_click) && g.stage_n > 0) {
        g.stage_mark[g.stage_cursor] = !g.stage_mark[g.stage_cursor];
        sound_se(SE_DECIDE, 1.0f);
    } else if (pad_pressed(PSP_CTRL_CIRCLE) && g.stage_n > 0) {
        sound_se(SE_DECIDE, 1.0f);
        uint8_t *c = card(selected());
        int marked = 0;
        for (int s = 0; s < STAGES; s++)
            wr(c + C_STAGES + 4 * s, 0);
        for (int k = 0; k < g.stage_n; k++)
            if (g.stage_mark[k]) {
                wr(c + C_STAGES + 4 * g.stage_list[k], 1);
                marked++;
            }
        if (marked == 0)
            wr(c + C_STAGES + 4 * g.stage_list[g.stage_cursor], 1);
        g.mode = MM_FIELD;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_FIELD;
    }
}

/* FUN_0894f618: triangle enters / unregisters the team under the cursor (16 at most,
 * 0x5E), circle keeps the choice, cross drops it. */
static void update_teams(void)
{
    int old = g.team_cursor, hit;
    bool clicked = false;
    /* port: point at a team to move to it, click it to enter / unregister it (triangle) */
    if (mouse_take(&g.team_cursor, &hit) && hit < g.team_count) {
        g.team_cursor = hit;
        clicked = true;
    } else if (mouse_hover(&g.team_cursor, &hit) && hit < g.team_count)
        g.team_cursor = hit;
    else if (pad_repeat(PSP_CTRL_UP))
        g.team_cursor = g.team_cursor > 0 ? g.team_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? SDL_max(0, g.team_count - 1) : 0;
    else if (pad_repeat(PSP_CTRL_DOWN))
        g.team_cursor = g.team_cursor < g.team_count - 1 ? g.team_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.team_cursor;
    if (g.team_cursor != old)
        sound_se(SE_CURSOR, 1.0f);
    if (g.team_cursor < g.team_scroll)
        g.team_scroll = g.team_cursor;
    if (g.team_cursor >= g.team_scroll + 2)
        g.team_scroll = g.team_cursor - 1;
    int i = selected();
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        for (int e = entries(i) - 1; e >= 0; e--)
            if (pending_index(entry_team(i, e)) < 0)
                entry_set(i, entry_team(i, e), false);
        for (int k = 0; k < g.pending_count; k++)
            entry_set(i, g.pending[k], true);
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
    } else if ((pad_pressed(PSP_CTRL_TRIANGLE) || clicked) && g.team_count > 0) {
        int team = g.team_list[g.team_cursor], at = pending_index(team);
        if (at >= 0) {
            memmove(g.pending + at, g.pending + at + 1, sizeof g.pending[0] * (size_t)(g.pending_count - at - 1));
            g.pending_count--;
            sound_se(SE_CANCEL, 1.0f);
        } else if (g.pending_count >= TEAM_MAX) {
            message(S(0x5E), MM_TEAMS);
        } else {
            g.pending[g.pending_count++] = team;
            sound_se(SE_DECIDE, 1.0f);
        }
    }
}

/* FUN_0894fbf8: triangle shuffles (a fixed card gets a new seed), square asks to fix
 * or free the random number, circle or cross leave. */
static void update_chart(void)
{
    int i = selected();
    if (pad_pressed(PSP_CTRL_CROSS) || pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
    } else if (pad_pressed(PSP_CTRL_TRIANGLE) && i >= 0) {
        shuffle(i);
        if (rd(card(i) + C_FIXED))
            wr(card(i) + C_SEED, (int)SDL_rand_bits());
        sound_se(SE_DECIDE, 1.0f);
    } else if (pad_pressed(PSP_CTRL_SQUARE) && i >= 0) {
        ask(ASK_FIX, S(rd(card(i) + C_FIXED) ? 0x60 : 0x5F), MM_CHART);
    } else if (i >= 0 && rd(card(i) + C_STYLE) != 0) { /* a league: the cursor cell */
        int n = entries(i), r = g.lg_row, c = g.lg_col;
        if (pad_repeat(PSP_CTRL_UP)) r--;
        if (pad_repeat(PSP_CTRL_DOWN)) r++;
        if (pad_repeat(PSP_CTRL_LEFT)) c--;
        if (pad_repeat(PSP_CTRL_RIGHT)) c++;
        r = SDL_clamp(r, 0, SDL_max(0, n - 1));
        c = SDL_clamp(c, 0, SDL_max(0, n - 1));
        if (r != g.lg_row || c != g.lg_col)
            sound_se(SE_CURSOR, 1.0f);
        g.lg_row = r, g.lg_col = c;
    }
}

static void update_name(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    if (r == OSK_OK) {
        char *name = (char *)card(selected()) + C_NAME;
        memset(name, 0, C_NAME_MAX + 1);
        snprintf(name, C_NAME_MAX + 1, "%s", osk_text());
        SDL_Log("[matchmake] card %d named \"%s\"", selected() + 1, name);
    }
    g.naming = false;
    g.mode = MM_TOP;
    ui_menu_open(&g.top);
}

/* ---- Transfer Match Data: CMatchFileWnd (ctor FUN_0895afd0, update FUN_0895c394) ----
 * Import (mode 0, save type 7), Export (mode 1, type 7) and Export Results (mode 1,
 * type 8) run CSaveMngr's file list (save_files.c) over the MATCH / RATE folder:
 * check (exec 6), then save (exec 1) or load (exec 2). On Import the file under the
 * cursor is read and its counts shown in the count window (FUN_088ee1e8,
 * FUN_089453f8 rows 1 / teams / OKEs; the CMatchCardWnd preview beside it isn't
 * ported). The save manager's messages are shown on the help line (the game shows
 * them in its dialog box). */

static uint8_t *g_xfer; /* MATCH_FILE_SIZE bytes: the file built or read; kept across opens */

static const char *xfer_message(SaveKind kind, int id, const char *fallback, bool ok)
{
    message(save_files_message(kind, id, fallback), MM_TRANSFER);
    g.message_ok = ok;
    return g.message;
}

static bool xfer_buffer(void)
{
    if (!g_xfer)
        g_xfer = SDL_malloc(MATCH_FILE_SIZE);
    return g_xfer != NULL;
}

static void open_files(int op)
{
    if (!xfer_buffer()) {
        message("Out of memory.", MM_TRANSFER);
        return;
    }
    int i = selected();
    SaveKind kind = op == 2 ? SAVE_RATE : SAVE_MATCH;
    if (op == 1 && !match_export_build(i, g_xfer)) { /* FUN_088edd0c refused the card */
        sound_se(SE_ERROR, 1.0f);
        xfer_message(kind, 6, "Couldn't write the file.", false);
        return;
    }
    if (op == 2 && !match_export_rating(i, g_xfer)) { /* FUN_088eef54 refused it */
        sound_se(SE_ERROR, 1.0f);
        xfer_message(kind, 6, "Couldn't write the file.", false);
        return;
    }
    g.xfer_op = op;
    g.preview_file[0] = 0;
    g.preview_busy = g.preview_read = g.preview_ok = false;
    save_files_open(&g.files, kind, op != 0);
    g.mode = MM_FILES;
}

/* FUN_0894fe6c: Import / Export / Export Results. */
static void update_transfer(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || g.transfer.count == 0)
        return;
    UiMenuItem *it = &g.transfer.item[g.transfer.cursor];
    if (it->disabled) {
        sound_se(SE_ERROR, 1.0f);
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    open_files(it->id);
}

/* Import: read the file under the cursor for the count window, one at a time. */
static void update_preview(void)
{
    if (g.preview_busy) {
        if (savedata_io_update())
            return;
        g.preview_busy = false;
        g.preview_read = savedata_result() == 0;
        g.preview_ok = g.preview_read &&
                       match_export_header_ok(savedata_transfer_file(), MATCH_FILE_SIZE, &g.preview_teams,
                                              &g.preview_okes);
        if (g.preview_read)
            memcpy(g_xfer, savedata_transfer_file(), MATCH_FILE_SIZE);
        return;
    }
    if (g.xfer_op != 0 || !save_files_choosing(&g.files))
        return;
    const char *f = save_files_cursor_file(&g.files);
    if (!f) {
        g.preview_file[0] = 0;
        g.preview_ok = g.preview_read = false;
        return;
    }
    if (!strcmp(f, g.preview_file))
        return;
    snprintf(g.preview_file, sizeof g.preview_file, "%s", f);
    g.preview_ok = g.preview_read = false;
    savedata_load_start(SAVE_MATCH, f);
    g.preview_busy = true;
}

static void update_files(float dt)
{
    if (g.preview_busy) { /* finish the preview's read before the list moves on */
        update_preview();
        return;
    }
    int r = save_files_update(&g.files, dt);
    if (r == SAVE_FILES_CANCEL) {
        g.mode = MM_TRANSFER;
        return;
    }
    if (r == SAVE_FILES_RUNNING) {
        update_preview();
        return;
    }
    SaveKind kind = g.files.kind;
    if (g.xfer_op != 0) {
        savedata_transfer_file_set(kind, g_xfer);
        savedata_save_start(kind, g.files.chosen);
    } else if (g.preview_read && !strcmp(g.preview_file, g.files.chosen)) {
        g.mode = MM_FILES_IO; /* already read: install it next frame */
        return;
    } else {
        savedata_load_start(kind, g.files.chosen);
        g.preview_busy = false;
    }
    g.preview_file[0] = 0;
    g.preview_read = false;
    g.mode = MM_FILES_IO;
}

static void update_files_io(void)
{
    SaveKind kind = g.files.kind;
    bool read_before = g.xfer_op == 0 && g.preview_read;
    if (!read_before && savedata_io_update())
        return;
    if (g.xfer_op != 0) {
        bool ok = savedata_result() == 0;
        sound_se(ok ? SE_DECIDE : SE_ERROR, 1.0f);
        if (ok)
            xfer_message(kind, 4, "Saved.", true);
        else
            xfer_message(kind, 6, "Couldn't write the file.", false);
        return;
    }
    if (!read_before) {
        if (savedata_result() != 0) {
            sound_se(SE_ERROR, 1.0f);
            xfer_message(kind, 5, "Couldn't read the file.", false);
            return;
        }
        memcpy(g_xfer, savedata_transfer_file(), MATCH_FILE_SIZE);
    }
    g.preview_read = false;
    int room = match_export_room(g_xfer);
    if (room >= 0) { /* FUN_0895bbd8: the save manager's help 0x22-0x24 */
        sound_se(SE_ERROR, 1.0f);
        uint32_t p = gamedata_word(0x00484C18u + 4u * (uint32_t)room, 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u;
        const char *t = p ? gamedata_string(p) : NULL;
        message(t ? t : "There's no room for this Match Card.", MM_TRANSFER);
        return;
    }
    int c = match_export_import(g_xfer, MATCH_FILE_SIZE);
    if (c < 0) {
        sound_se(SE_ERROR, 1.0f);
        xfer_message(kind, 19, "The file is damaged.", false);
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    xfer_message(kind, 3, "Loaded.", true);
}

static void progress_begin(void);
static void progress_end(bool keep);

static void update_ask(float dt)
{
    int r = ui_ask_update(&g.ask, dt);
    if (r < 0)
        return;
    g.mode = g.back;
    int i = selected();
    switch (g.ask_kind) {
    case ASK_DELETE:
        if (r == 1)
            card_delete(g.ask_card);
        break;
    case ASK_FIX: /* FUN_0894fd58 */
        if (r == 1 && i >= 0) {
            bool fix = !rd(card(i) + C_FIXED);
            wr(card(i) + C_FIXED, fix);
            if (fix)
                wr(card(i) + C_SEED, (int)SDL_rand_bits());
        }
        break;
    case ASK_START: /* CMatchMakeFlow: the manager's result 3 -> mode 6 (FUN_08947ffc) */
        if (r == 1 && i >= 0 && match_progress_start(i)) {
            progress_begin();
            return;
        }
        ui_menu_open(&g.top);
        break;
    case ASK_STOP: /* progress mode 4: yes -> result 2 (flow mode 0xA, FUN_089484b8) */
        if (r == 1)
            progress_end(false);
        else
            g.wait = 0;
        break;
    case ASK_FINISH: /* progress mode 5: yes -> result 3 (flow mode 0xB, FUN_08948538) */
        if (r == 1)
            progress_end(true);
        break;
    }
}

/* ---- Start Match: CMatchMakeProgressMngr ---- */

/* FUN_0895a1f0's begin(0) / begin(1): the chart or table with the next battle, the
 * countdown from 0. */
static void progress_begin(void)
{
    g.mode = MM_PROGRESS;
    g.wait = 0;
    g.battle_now = false;
    g.lg_rtop = g.lg_ctop = 0;
    const MatchSchedule *s = match_progress_schedule();
    if (s && s->type != SCHED_TOURNAMENT)
        sched_current_cell(s, &g.lg_row, &g.lg_col);
}

static void progress_end(bool keep)
{
    SDL_Log("[matchmake] match %s", keep ? "finished: records kept" : "stopped: records dropped");
    match_progress_end(keep);
    g.mode = MM_TOP;
    ui_menu_open(&g.top);
}

void matchmake_battle_over(bool completed)
{
    g.battle_now = false;
    if (!match_progress_running()) {
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
        return;
    }
    if (completed) { /* flow mode 7: begin(1) */
        progress_begin();
        return;
    }
    g.mode = MM_STOPPED; /* begin(2): mode 6, battle-stopped notice */
}

/* Change Battle Card (FUN_08929d34): triangle held, the D-pad moves the next battle to
 * the nearest cell that direction that can be played next. Which cells it steps over
 * is a guess. */
static void progress_pick(const MatchSchedule *s)
{
    int dr = 0, dc = 0;
    if (pad_repeat(PSP_CTRL_UP)) dr = -1;
    else if (pad_repeat(PSP_CTRL_DOWN)) dr = 1;
    else if (pad_repeat(PSP_CTRL_LEFT)) dc = -1;
    else if (pad_repeat(PSP_CTRL_RIGHT)) dc = 1;
    if (!dr && !dc)
        return;
    int r, c;
    sched_current_cell(s, &r, &c);
    for (r += dr, c += dc; r >= 0 && c >= 0 && r < s->teams && c < s->teams; r += dr, c += dc)
        if (sched_cell_pickable(s, r, c) && match_progress_pick(r, c)) {
            sound_se(SE_CURSOR, 1.0f);
            sched_current_cell(s, &g.lg_row, &g.lg_col);
            g.wait = 0;
            return;
        }
    sound_se(SE_ERROR, 1.0f);
}

/* The countdown (FUN_0895a5c0 / FUN_0895a9c8): 20 seconds, 5 at Fast battle speed;
 * any button held starts it again. */
static float progress_limit(void) { return savedata_display_setting(11) == 0 ? 5.0f : 20.0f; }
static int progress_remaining(void) { return (int)(progress_limit() - g.wait + 1.0f); }

static void update_progress(float dt)
{
    const MatchSchedule *s = match_progress_schedule();
    if (!s) {
        g.mode = MM_TOP;
        ui_menu_open(&g.top);
        return;
    }
    bool league = s->type != SCHED_TOURNAMENT;
    if (league && pad_pressed(PSP_CTRL_SQUARE)) { /* Switch Display */
        g.display = (g.display + 1) % 4;
        sound_se(0x11, 1.0f);
        return;
    }
    if (sched_finished(s)) {
        if (pad_pressed(PSP_CTRL_CIRCLE)) {
            sound_se(0xC, 1.0f);
            g.mode = MM_RANKING;
            g.rank_top = 0;
        }
        return;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(10, 1.0f);
        ask(ASK_STOP, S(0x5A), MM_PROGRESS);
        return;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(0xD, 1.0f);
        g.battle_now = true;
        return;
    }
    if (league && pad_held(PSP_CTRL_TRIANGLE))
        progress_pick(s);
    if (pad_held(0xFFFF))
        g.wait = 0;
    else
        g.wait += dt;
    if (progress_remaining() <= 0) {
        SDL_Log("[matchmake] countdown over: the next battle starts");
        g.battle_now = true;
    }
}

static void update_ranking(void)
{
    const MatchSchedule *s = match_progress_schedule();
    int n = s ? s->teams : 0;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        ask(ASK_FINISH, S(0x5B), MM_RANKING);
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MM_PROGRESS;
        g.wait = 0;
    } else if (n > g.rank_shown) { /* FUN_08a3ff28: a row at a time; a press at an end wraps */
        if (pad_repeat(PSP_CTRL_UP)) {
            if (g.rank_top > 0)
                g.rank_top--, sound_se(SE_CURSOR, 1.0f);
            else if (pad_pressed(PSP_CTRL_UP))
                g.rank_top = n - g.rank_shown, sound_se(SE_CURSOR, 1.0f);
        } else if (pad_repeat(PSP_CTRL_DOWN)) {
            if (g.rank_top + g.rank_shown < n)
                g.rank_top++, sound_se(SE_CURSOR, 1.0f);
            else if (pad_pressed(PSP_CTRL_DOWN))
                g.rank_top = 0, sound_se(SE_CURSOR, 1.0f);
        }
    }
}

int matchmake_update(float dt)
{
    refresh_items();
    UiMenu *menus[] = {&g.top, &g.rules, &g.limit, &g.field, &g.transfer};
    Mode owner[] = {MM_TOP, MM_RULES, MM_LIMIT, MM_FIELD, MM_TRANSFER};
    for (int k = 0; k < 5; k++) {
        ui_menu_update(menus[k], dt);
        menus[k]->active = g.mode == owner[k];
        if (g.mode == owner[k])
            ui_menu_input(menus[k]);
    }
    switch (g.mode) {
    case MM_TOP: update_top(); break;
    case MM_CARDS: update_cards(); break;
    case MM_RULES: update_rules(); break;
    case MM_LIMIT: update_limit(); break;
    case MM_LIST: update_list(); break;
    case MM_NUMBER: update_number(); break;
    case MM_FIELD: update_field(); break;
    case MM_STAGES: update_stages(); break;
    case MM_DAMAGE: update_damage(dt); break;
    case MM_TEAMS: update_teams(); break;
    case MM_CHART: update_chart(); break;
    case MM_NAME: update_name(); break;
    case MM_TRANSFER: update_transfer(); break;
    case MM_FILES: update_files(dt); break;
    case MM_FILES_IO: update_files_io(); break;
    case MM_ASK: update_ask(dt); break;
    case MM_PROGRESS: update_progress(dt); break;
    case MM_RANKING: update_ranking(); break;
    case MM_STOPPED: /* progress mode 6: circle or cross -> result 2 */
        if (pad_pressed(PSP_CTRL_CIRCLE) || pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_DECIDE, 1.0f);
            progress_end(false);
        }
        break;
    case MM_MESSAGE: /* CDlgMsgWnd: any of circle / cross closes it */
        if (pad_pressed(PSP_CTRL_CIRCLE) || pad_pressed(PSP_CTRL_CROSS)) {
            g.mode = g.back;
            g.message = NULL;
            if (g.mode == MM_TOP)
                ui_menu_open(&g.top);
        }
        break;
    }
    if (g.done) {
        SDL_Log("[matchmake] back to the Battle screen");
        return 0;
    }
    if (g.battle_now && g.mode == MM_PROGRESS) {
        g.battle_now = false;
        return 2;
    }
    return 1;
}

/* ---- Network Play (S3: the host runs Matchmaking, the other PCs follow) ----
 * CMatchMakeFlow makes a UI synchroniser at +0x12b4 (FUN_08947a4c: parent on the
 * host, child on a client, as the other Battle screens). The port's synchroniser
 * sends the host's whole card block and its screen state (MatchNetUi); a client
 * writes the cards into its own save block, which is kept aside while Network Play
 * lasts, and opens the host's screen. Port choice (the owner's, as the Battle Arena
 * in Network Play): only the room's two teams can be entered, so every PC has the
 * teams; the host's cards are kept aside too and used with their entries cleared. */

#define NET_UI_VERSION 1

typedef struct MatchNetUi {
    uint8_t version, mode, back, list_kind;
    int8_t ask_kind, ask_cursor, number_offmap, message_ok;
    int8_t cur_top, cur_rules, cur_limit, cur_field, cur_transfer;
    int8_t pop_cursor, pop_top, damage_row;
    uint8_t pop_mark[UI_POPUP_MAX];
    uint8_t damage_on[DAMAGE_ROWS];
    int16_t number;
    int8_t card_cursor, card_scroll, team_cursor, team_scroll, pending_count;
    int8_t pending[TEAM_MAX];
    int8_t stage_cursor, stage_scroll;
    uint8_t stage_mark[STAGES];
    int8_t lg_row, lg_col, lg_rtop, lg_ctop;
    int8_t display, rank_top, cur_row, cur_col;
    float wait;
    char question[NET_TEXT_MAX];
    char message[NET_TEXT_MAX];
} MatchNetUi;


void matchmake_net_begin(bool host)
{
    memset(&s_net, 0, sizeof s_net);
    memcpy(s_net.kept, g_save.battle + NET_KEEP_START, NET_KEEP_SIZE);
    s_net.have = true;
    s_net.on = true;
    s_net.host = host;
    for (int i = 0; i < CARDS; i++) { /* the host's own teams aren't on the other PCs */
        uint8_t *c = card(i);
        for (int e = 0; e < TEAM_MAX; e++) {
            wr(c + C_ENTRY + 0x1C * e, -1);
            wr(c + C_ENTRY + 0x1C * e + 0x18, -1);
            wr(c + C_ORDER + 4 * e, -1);
        }
        wr(c + C_ENTRIES, 0);
    }
    SDL_Log("[matchmake] Network Play: the cards are kept aside (%s)", host ? "host" : "client");
}

void matchmake_net_end(void)
{
    if (match_progress_running())
        match_progress_end(false);
    if (s_net.have)
        memcpy(g_save.battle + NET_KEEP_START, s_net.kept, NET_KEEP_SIZE);
    memset(&s_net, 0, sizeof s_net);
}

bool matchmake_net_on(void) { return s_net.on; }

static bool progress_mode(Mode m, Mode back)
{
    return m == MM_PROGRESS || m == MM_RANKING || m == MM_STOPPED ||
           (m == MM_ASK && (back == MM_PROGRESS || back == MM_RANKING));
}

size_t matchmake_net_fill_cards(void *out, size_t max)
{
    if (max < NET_KEEP_SIZE)
        return 0;
    memcpy(out, g_save.battle + NET_KEEP_START, NET_KEEP_SIZE);
    return NET_KEEP_SIZE;
}

void matchmake_net_apply_cards(const void *data, size_t size)
{
    if (size == NET_KEEP_SIZE)
        memcpy(g_save.battle + NET_KEEP_START, data, NET_KEEP_SIZE);
}

size_t matchmake_net_fill(void *out, size_t max)
{
    size_t need = sizeof(MatchNetUi);
    if (max < need)
        return 0;
    MatchNetUi u;
    memset(&u, 0, sizeof u);
    u.version = NET_UI_VERSION;
    u.mode = (uint8_t)g.mode;
    u.back = (uint8_t)g.back;
    u.list_kind = (uint8_t)g.list_kind;
    u.ask_kind = (int8_t)g.ask_kind;
    u.ask_cursor = (int8_t)g.ask.cursor;
    u.number_offmap = g.number_offmap;
    u.message_ok = g.message_ok;
    u.cur_top = (int8_t)g.top.cursor;
    u.cur_rules = (int8_t)g.rules.cursor;
    u.cur_limit = (int8_t)g.limit.cursor;
    u.cur_field = (int8_t)g.field.cursor;
    u.cur_transfer = (int8_t)g.transfer.cursor;
    u.pop_cursor = (int8_t)g.pop.cursor;
    u.pop_top = (int8_t)g.pop.top;
    for (int k = 0; k < UI_POPUP_MAX; k++)
        u.pop_mark[k] = g.pop.mark[k];
    u.damage_row = (int8_t)g.damage.row;
    for (int d = 0; d < DAMAGE_ROWS; d++)
        u.damage_on[d] = g.damage.on[d];
    u.number = (int16_t)g.number;
    u.card_cursor = (int8_t)g.card_cursor;
    u.card_scroll = (int8_t)g.card_scroll;
    u.team_cursor = (int8_t)g.team_cursor;
    u.team_scroll = (int8_t)g.team_scroll;
    u.pending_count = (int8_t)g.pending_count;
    for (int k = 0; k < TEAM_MAX; k++)
        u.pending[k] = (int8_t)(k < g.pending_count ? g.pending[k] : -1);
    u.stage_cursor = (int8_t)g.stage_cursor;
    u.stage_scroll = (int8_t)g.stage_scroll;
    for (int k = 0; k < STAGES; k++)
        u.stage_mark[k] = g.stage_mark[k];
    u.lg_row = (int8_t)g.lg_row, u.lg_col = (int8_t)g.lg_col;
    u.lg_rtop = (int8_t)g.lg_rtop, u.lg_ctop = (int8_t)g.lg_ctop;
    u.display = (int8_t)g.display;
    u.rank_top = (int8_t)g.rank_top;
    u.cur_row = u.cur_col = -1;
    const MatchSchedule *ms = match_progress_schedule();
    if (ms && ms->type != SCHED_TOURNAMENT && !sched_finished(ms)) {
        int r, c;
        sched_current_cell(ms, &r, &c);
        u.cur_row = (int8_t)r, u.cur_col = (int8_t)c;
    }
    /* the countdown in whole seconds, so the block changes once a second, not every
     * frame (progress_remaining gives the same number from it) */
    u.wait = SDL_ceilf(g.wait);
    if (g.mode == MM_ASK && g.ask.question)
        SDL_strlcpy(u.question, g.ask.question, sizeof u.question);
    if (g.message)
        SDL_strlcpy(u.message, g.message, sizeof u.message);
    memcpy(out, &u, sizeof u);
    return need;
}

/* A client: the host's cards and screen. Opens the screen the way the host's input
 * did, then takes the host's cursors. */
void matchmake_net_apply(const void *data, size_t size)
{
    if (size < sizeof(MatchNetUi))
        return;
    MatchNetUi u;
    memcpy(&u, data, sizeof u);
    if (u.version != NET_UI_VERSION)
        return;
    Mode m = (Mode)u.mode, back = (Mode)u.back;
    if (m > MM_STOPPED || back > MM_STOPPED)
        return;
    /* the match: the same schedule as the host's, moved by the same battle results */
    if (progress_mode(m, back)) {
        if (!match_progress_running() && selected() >= 0)
            match_progress_start(selected());
        const MatchSchedule *ms = match_progress_schedule();
        if (ms && u.cur_row >= 0 && !sched_finished(ms)) {
            int r, c;
            sched_current_cell(ms, &r, &c);
            if (r != u.cur_row || c != u.cur_col)
                match_progress_pick(u.cur_row, u.cur_col);
        }
    } else if (match_progress_running()) {
        match_progress_end(false); /* the host finished or stopped: its cards come over */
    }
    bool enter = m != g.mode || (m == MM_LIST && u.list_kind != g.list_kind) ||
                 (m == MM_ASK && SDL_strcmp(u.question, s_net.question) != 0) ||
                 (m == MM_MESSAGE && (!g.message || SDL_strcmp(u.message, g.message) != 0));
    bool deeper = m != MM_TOP && !(m == MM_RULES && (g.mode == MM_LIMIT || g.mode == MM_FIELD));
    if (enter) {
        switch (m) {
        case MM_TOP: ui_menu_open(&g.top); break;
        case MM_RULES: if (g.mode == MM_TOP) ui_menu_open(&g.rules); break;
        case MM_LIMIT: if (g.mode == MM_RULES) ui_menu_open(&g.limit); break;
        case MM_FIELD: if (g.mode == MM_RULES) ui_menu_open(&g.field); break;
        case MM_LIST: if (selected() >= 0) open_list(u.list_kind); break;
        case MM_NUMBER: if (selected() >= 0) open_number(u.number_offmap != 0); break;
        case MM_STAGES: if (selected() >= 0) open_stages(); break;
        case MM_TEAMS: if (selected() >= 0) open_teams(); break;
        case MM_DAMAGE: {
            bool on[DAMAGE_ROWS] = {false};
            damage_wnd_open(&g.damage, 0x8C, TITLE_H + 0x4E, on);
            break;
        }
        case MM_ASK:
            SDL_strlcpy(s_net.question, u.question, sizeof s_net.question);
            ui_ask_open(&g.ask, s_net.question, S(0x4D), S(0x4E), u.ask_cursor);
            break;
        case MM_MESSAGE: message(u.message, back); break;
        case MM_PROGRESS: g.wait = 0; break;
        default: break;
        }
        if (m != MM_ASK && g.ask.open)
            g.ask.open = false;
        sound_se(deeper ? SE_DECIDE : SE_CANCEL, 1.0f);
    }
    int old[6] = {g.top.cursor, g.rules.cursor, g.limit.cursor, g.field.cursor, g.pop.cursor, g.ask.cursor};
    g.mode = m;
    g.back = back;
    g.list_kind = u.list_kind;
    g.ask_kind = u.ask_kind;
    g.ask.cursor = u.ask_cursor;
    g.number_offmap = u.number_offmap != 0;
    g.message_ok = u.message_ok != 0;
    if (u.cur_top >= 0 && u.cur_top < g.top.count) g.top.cursor = u.cur_top;
    if (u.cur_rules >= 0 && u.cur_rules < g.rules.count) g.rules.cursor = u.cur_rules;
    if (u.cur_limit >= 0 && u.cur_limit < g.limit.count) g.limit.cursor = u.cur_limit;
    if (u.cur_field >= 0 && u.cur_field < g.field.count) g.field.cursor = u.cur_field;
    if (u.cur_transfer >= 0 && u.cur_transfer < g.transfer.count) g.transfer.cursor = u.cur_transfer;
    if (m == MM_LIST) {
        g.pop.cursor = SDL_clamp(u.pop_cursor, 0, SDL_max(0, g.pop.count - 1));
        g.pop.top = SDL_max(0, u.pop_top);
        for (int k = 0; k < UI_POPUP_MAX; k++)
            g.pop.mark[k] = u.pop_mark[k] != 0;
    }
    g.damage.row = u.damage_row;
    for (int d = 0; d < DAMAGE_ROWS; d++)
        g.damage.on[d] = u.damage_on[d] != 0;
    g.number = u.number;
    g.card_cursor = u.card_cursor;
    g.card_scroll = u.card_scroll;
    g.team_cursor = u.team_cursor;
    g.team_scroll = u.team_scroll;
    g.pending_count = SDL_clamp(u.pending_count, 0, TEAM_MAX);
    for (int k = 0; k < g.pending_count; k++)
        g.pending[k] = u.pending[k];
    g.stage_cursor = u.stage_cursor;
    g.stage_scroll = u.stage_scroll;
    for (int k = 0; k < STAGES; k++)
        g.stage_mark[k] = u.stage_mark[k] != 0;
    g.lg_row = u.lg_row, g.lg_col = u.lg_col, g.lg_rtop = u.lg_rtop, g.lg_ctop = u.lg_ctop;
    g.display = u.display;
    g.rank_top = u.rank_top;
    g.wait = u.wait;
    int now[6] = {g.top.cursor, g.rules.cursor, g.limit.cursor, g.field.cursor, g.pop.cursor, g.ask.cursor};
    if (!enter && memcmp(old, now, sizeof old) != 0)
        sound_se(SE_CURSOR, 1.0f);
}

/* A client's frame: the menus fade and the question pulses; the host's input drives. */
void matchmake_net_tick(float dt)
{
    refresh_items();
    UiMenu *menus[] = {&g.top, &g.rules, &g.limit, &g.field, &g.transfer};
    Mode owner[] = {MM_TOP, MM_RULES, MM_LIMIT, MM_FIELD, MM_TRANSFER};
    for (int k = 0; k < 5; k++) {
        ui_menu_update(menus[k], dt);
        menus[k]->active = g.mode == owner[k];
    }
    if (g.ask.open) {
        tween_step(&g.ask.fade, dt);
        g.ask.pulse_t += dt;
    }
}

/* ---- drawing ---- */

/* FUN_08ae3a50: a part stretched to w x h, its l / r edge columns kept. */
static void hslice(int part, int x, int y, int w, int h, int l, int r)
{
    Picture *p = ui_part(part);
    if (!p)
        return;
    int pw = picture_width(p), ph = picture_height(p);
    picture_draw_ex(p, x, y, 0, l, h, 0, 0, l, ph, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_ex(p, x + l, y, 0, w - l - r, h, l, 0, pw - l - r, ph, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_ex(p, x + w - r, y, 0, r, h, pw - r, 0, r, ph, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

/* FUN_08ae3c3c(..., 2, 0): the middle part repeated down h pixels. */
static void vtile(int part, int x, int y, int w, int h, int l, int r)
{
    Picture *p = ui_part(part);
    int ph = p ? picture_height(p) : 0;
    if (ph <= 0)
        return;
    for (int dy = 0; dy < h; dy += ph)
        hslice(part, x, y + dy, w, SDL_min(ph, h - dy), l, r);
}

/* The 3-piece windows: top (th high), stripes, bottom (bh high). */
static void frame3(int top, int mid, int bottom, int x, int y, int w, int h, int th, int bh)
{
    hslice(top, x, y, w, th, 0xC, 0xC);
    vtile(mid, x, y + th, w, h - th - bh, 0xC, 0xC);
    hslice(bottom, x, y + h - bh, w, bh, 0xC, 0xC);
}

static TextStyle st_white(void) { return text_style(0, 6, 12, 12, 0, 2, ui_game_color(0, 0xFF), 0); }
static TextStyle st_label(void) { return text_style(0, 6, 12, 12, 0, 2, ui_game_color(8, 0xFF), 0); }
static TextStyle st_value(void) { return text_style(0, 6, 12, 12, 0, 2, 0xFFB2916Bu, 0); }

/* CMatchCardWnd (FUN_0894412c) for card `i` at (x, y): the small one (part 0x2F1) or
 * the large one (parts 0x32 / 0xCD / 0xCE, 0xFD x 0xE0), "MATCH%02d" at (8, 2), the
 * name at (8, 0x11), then the rows (labels at +6 / +8, values at +0x4B / +0x64, from
 * +0x21 / +0x23, 14 apart). An unused slot shows its frame and number only. */
static void draw_card(int i, int x, int y, bool large)
{
    if (large)
        frame3(0x32, 0xCD, 0xCE, x, y, CARD_LARGE_W, CARD_LARGE_H, 0x1E, 0xC);
    else
        ui_pic(ui_part(0x2F1), x, y, 1.0f, false);
    TextStyle w = st_white(), l = st_label(), v = st_value();
    char buf[64];
    const char *fmt = ptr_string(T_MATCH_FMT, 0);
    snprintf(buf, sizeof buf, fmt ? fmt : "MATCH%02d", i + 1);
    ui_text(buf, &w, x + 8, y + 2, 1.0f);
    if (card_status(i) == 0)
        return;
    ui_text((const char *)card(i) + C_NAME, &w, x + 8, y + 0x11, 1.0f);
    int lx = x + (large ? 8 : 6), vx = x + (large ? 0x64 : 0x4B), ry = y + (large ? 0x23 : 0x21), step = 0xE;
    const uint8_t *r = reg(i);
    const char *style = S(0x22 + SDL_clamp(rd(card(i) + C_STYLE), 0, 2));
    const char *cond = S(0x32 + SDL_clamp(rd(r + R_COND), 0, 3));
    if (!large) { /* FUN_089442d8 */
        ui_text(S(0xE), &l, lx, ry, 1.0f);
        ui_text(S(limited(i) ? 0x4D : 0x4E), &v, vx, ry, 1.0f);
        ui_text(S(0xF), &l, lx, ry + step, 1.0f);
        ui_text(style, &v, vx, ry + step, 1.0f);
        ui_text(S(0x13), &l, lx, ry + 2 * step, 1.0f);
        ui_text(cond, &v, vx, ry + 2 * step, 1.0f);
        return;
    }
    /* FUN_08944688 */
    const char *rows[5][2] = {
        {S(0x14), S(oke_limited(i) ? 0x4D : 0x4E)},
        {S(0x15), S(weapon_limited(i) ? 0x4D : 0x4E)},
        {S(0x16), S(0x1F + 3 - team_limit(i))},
        {S(0x17), S(cpu_limited(i) ? 0x4D : 0x4E)},
        {S(0x18), S(chip_limited(i) ? 0x4D : 0x4E)},
    };
    for (int k = 0; k < 5; k++, ry += step) {
        ui_text(rows[k][0], &l, lx, ry, 1.0f);
        ui_text(rows[k][1], &v, vx, ry, 1.0f);
    }
    ui_text(S(0xF), &l, lx, ry, 1.0f);
    ui_text(style, &v, vx, ry, 1.0f);
    ry += step;
    char n[16];
    snprintf(n, sizeof n, "%d", entries(i));
    ui_text(S(0x4A), &l, lx, ry, 1.0f);
    ui_text(fmt1(buf, sizeof buf, 0x4B, n), &v, vx, ry, 1.0f);
    ry += step;
    snprintf(n, sizeof n, "%d", (int)rdf(r + R_TIME));
    ui_text(S(0x10), &l, lx, ry, 1.0f);
    ui_text(fmt1(buf, sizeof buf, 0x45, n), &v, vx, ry, 1.0f);
    ry += step;
    ui_text(S(0x12), &l, lx, ry, 1.0f);
    for (int d = 0; d < 4; d++) {
        if (d > 0)
            ry += step;
        ui_text(S(0x2C + d), &v, vx, ry, 1.0f);
        ui_text(S(rd(r + R_DAMAGE + 4 * d) ? 0x30 : 0x31), &v, x + 0xAF, ry, 1.0f);
    }
    ry += step;
    ui_text(S(0x13), &l, lx, ry, 1.0f);
    ui_text(cond, &v, vx, ry, 1.0f);
}

/* The emblem window (FUN_08946d90): parts 0xCF / 0xD2 / 0xD3, the entered teams'
 * emblems in 0x20 squares 0x21 apart from (+5, +5), 8 a row (0x114 x 0x4F) or 4
 * (0x90 x 0x8F); an empty square is colour 1 at 30 %. */
static void draw_emblems(int i, int x, int y, bool wide)
{
    int w = wide ? 0x114 : 0x90, h = wide ? 0x4F : 0x8F, per = wide ? 8 : 4;
    frame3(0xCF, 0xD2, 0xD3, x, y, w, h, 9, 0xC);
    int n = i >= 0 ? entries(i) : 0;
    for (int k = 0; k < TEAM_MAX; k++) {
        int ex = x + (k % per) * 0x21 + 5, ey = y + (k / per) * 0x21 + 5;
        ui_fill(ex, ey, 0x20, 0x20, ui_game_color(1, 0x4C));
        if (k < n)
            team_card_draw_emblem(entry_team(i, k), ex, ey);
    }
}

static void draw_stage(int i, int x, int y, bool mode1)
{
    const uint8_t *r = reg(i);
    battle_menu_draw_stage_info(x, y, shown_stage(i), mode1, (int)rdf(r + R_SIZE), rd(r + R_BARRICADE));
}

/* The info window's kinds (FUN_0894ac70) with the places from 0x08c00240.. */
static void draw_info(int kind)
{
    int i = selected();
    switch (kind) {
    case 0:
        if (i >= 0)
            draw_card(i, 0xEA, 0x22, false);
        draw_emblems(i, 0xC8, 0x78, true);
        break;
    case 1:
        draw_emblems(i, 0x1C, 0x32, false);
        break;
    case 2:
        if (i >= 0) {
            draw_card(i, 0xE2, 5, true);
            draw_stage(i, 2, 0x92, false); /* no FIELD / name top, as PPSSPP shows */
        }
        break;
    case 3:
        if (i >= 0)
            draw_card(i, 0xE2, 5, true);
        break;
    case 4:
        if (i >= 0)
            draw_stage(i, 0xD2, 0x50, true);
        break;
    case 5: /* "Fixed Random Number Mode" at (0x16E, 7), shadow first (FUN_0894a810) */
        if (i >= 0 && rd(card(i) + C_FIXED)) {
            TextStyle sh = text_style(0, 6, 12, 12, 0, 0, ui_game_color(1, 0xFF), 0);
            TextStyle fg = text_style(0, 6, 12, 12, 0, 0, 0xFFAFCFEF, 0);
            ui_text(S(0x4F), &sh, 0x16E, 7, 1.0f);
            ui_text(S(0x4F), &fg, 0x16D, 6, 1.0f);
        }
        break;
    }
}

/* Select Match Card (+0x64, Create FUN_08941bb0 at x 0xFC, two cards shown, the last
 * ending at 0xE2): the cards 0x53 apart, the cursor frame on the chosen one. */
static void draw_card_list(void)
{
    int bottom = 0xE2, y0 = bottom - 2 * CARD_SMALL_H;
    /* the cards out of view (FUN_08940eb4: picture 0x2F1, camera (-1.07, -0.77, 1.0)
     * and the viewport at x + 0x624, FUN_08943358) */
    static const UiCardStack stack = {0x2F1, 0xFC, 0xE2, CARD_SMALL_H, 2, -1.07f, -0.77f, 1.0f, 0x624};
    ui_card_stack_draw(&stack, CARDS, g.card_scroll);
    for (int r = 0; r < 3; r++) { /* the third row shows under the key guide */
        int c = g.card_scroll + r;
        if (c < CARDS)
            draw_card(c, 0xFC, y0 + r * CARD_SMALL_H, false);
        if (c < CARDS && r < 2) /* port: mouse */
            mouse_target(&g.card_cursor, c, 0xFC, y0 + r * CARD_SMALL_H, CARD_SMALL_W, CARD_SMALL_H);
    }
    ui_frame(ui_part(0xB6), 0xFC - 1, y0 + (g.card_cursor - g.card_scroll) * CARD_SMALL_H - 1, CARD_SMALL_W + 2,
             CARD_SMALL_H + 2, 6, ui_pulse(SDL_GetTicks() / 1000.0f));
    Picture *bar = ui_part(0x42);
    int bw = bar ? picture_width(bar) : 0x10;
    ui_scroll_bar(0x1E0 - bw, y0, 2 * CARD_SMALL_H, CARDS, 2, g.card_scroll);
}

/* Select Team's list (FUN_08acfde8 at x 0xBE, y 0x10): the team cards as Team
 * Formation's Select Team draws them. An entered team (FUN_08acd6a4): the card
 * darkened (0x66000000 at +2, w - 7 x h - 7), the lc_cur frame (0xB6) at -1 and
 * bm_entry (0x6F) at (+0x55, +0x29) (the layout of FUN_08ad2c84). */
#define TEAM_X 0xBE
#define TEAM_Y 0x10
#define TEAM_PITCH 0x68
static void draw_teams(void)
{
    /* the teams out of view (FUN_08aceeb4, list mode 0xB: picture 0x34, camera
     * (-0.9, -0.95, 0.7), viewport at x + 0x624, FUN_08ad1948) */
    static const UiCardStack stack = {0x34, TEAM_X, 0xE2, TEAM_PITCH, 2, -0.9f, -0.95f, 0.7f, 0x624};
    ui_card_stack_draw(&stack, g.team_count, g.team_scroll);
    for (int r = 0; r <= 2; r++) {
        int k = g.team_scroll + r;
        if (k >= g.team_count)
            break;
        int t = g.team_list[k], y = TEAM_Y + r * TEAM_PITCH;
        bool entered = pending_index(t) >= 0;
        team_card_draw(t, t + 1, TEAM_CARD_TOP, TEAM_X, y, false);
        if (entered) {
            ui_fill(TEAM_X + 2, y + 2, TEAM_CARD_W - 7, TEAM_PITCH - 9, 0x66000000);
            ui_frame(ui_part(0xB6), TEAM_X - 1, y - 2, TEAM_CARD_W - 1, TEAM_PITCH - 1, 6, 1.0f);
            ui_pic(ui_part(0x6F), TEAM_X + 0x55, y + 0x29, 1.0f, false);
        }
        if (r < 2) /* port: mouse */
            mouse_target(&g.team_cursor, k, TEAM_X - 1, y - 2, TEAM_CARD_W - 1, TEAM_PITCH);
    }
    if (g.team_count > 0)
        ui_frame(ui_part(0xB6), TEAM_X - 1, TEAM_Y + (g.team_cursor - g.team_scroll) * TEAM_PITCH - 2, TEAM_CARD_W - 1,
                 TEAM_PITCH, 6, ui_pulse(SDL_GetTicks() / 1000.0f)); /* as team_card_list_draw */
    /* the list's scroll bar (+0xB0, as team_card_list_draw places it) */
    ui_scroll_bar(0x1E0 - ui_scroll_bar_width(), 2, 0xE0, g.team_count, 2, g.team_scroll);
}

/* View Match Chart, a tournament (the tree window +0x84, Create FUN_08addaf4, lines
 * FUN_08adc888 / FUN_08adce90, places FUN_08adc718): node (rank r, index p) of the
 * bracket is a box 0x10 wide, on the left half at x 0xD6 - 0x10 r, on the right at
 * 0xFA + 0x10 r; rank 1 at y 0x48, 0x5A high; rank 2 at 0x32 + 0x58 q, 0x2E high; rank
 * 3 at 0x27 + 0x2C q, 0x18 high; the final (rank 0) is the line (0xD6, 0x74) 0x34 long.
 * A node draws 2-pixel lines along its top and bottom (out to the team boxes' edge
 * 0xA6 / 0x13A when that side is a team) and down its inner edge; the final's line
 * runs from the left team / bracket to the right one, 8 px stubs where a bracket
 * meets it. The team boxes (ts_hyo_fr_l, 0x67) and VICTORY (bm_champ, 0x6A) are placed as the owner's
 * PPSSPP shot shows them (guess: the box drawing, the way byes are split and the
 * line colour aren't traced). A league shows the teams in order (guess: the table
 * window +0x80 isn't ported). */
#define CHART_LINE 0xFF606060u
typedef struct ChartNode {
    int rank, index;
} ChartNode;

static void chart_rect(int rank, int p, int *x, int *y, int *w, int *h, bool *left)
{
    if (rank == 0) {
        *x = 0xD6, *y = 0x74, *w = 0x34, *h = 2, *left = true;
        return;
    }
    int half = (1 << rank) / 2;
    *left = p < half;
    if (!*left)
        p -= half;
    *x = *left ? 0xD6 - 0x10 * rank : 0xFA + 0x10 * rank;
    *w = 0x10;
    if (rank == 3)
        *y = 0x27 + p * 0x2C, *h = 0x18;
    else if (rank == 2)
        *y = 0x32 + p * 0x58, *h = 0x2E;
    else
        *y = 0x48, *h = 0x5A;
}

/* The tree's lines (FUN_08adc888): each one twice, from two CLineStock lists, a shadow
 * 0x23000000 moved 2 px right and down (vtable 0x08ca2e70) and the line 0xFF606060
 * (0x08ca2dc8). Two more stocks, a red one (0xFF4040FF) and a pulsing one, mark the
 * winners' paths once matches are played (FUN_08adce90, not traced): the port draws a
 * winner's line red and the next battle's two lines pulsing red, which is a guess. */
static void chart_line_c(int x, int y, int w, int h, uint32_t color)
{
    ui_fill(x + 2, y + 2, w, h, 0x23000000u);
    ui_fill(x, y, w, h, color);
}

static void chart_line(int x, int y, int w, int h) { chart_line_c(x, y, w, h, CHART_LINE); }

/* The schedule shown on the chart / table while a match runs on the selected card. */
static const MatchSchedule *shown_schedule(void)
{
    int i = selected();
    return i >= 0 && match_progress_card() == i ? match_progress_schedule() : NULL;
}

/* Side c's line of tree node nd: red once that side won, pulsing for the next battle. */
static uint32_t node_color(const MatchSchedule *ms, int nd, int c)
{
    if (!ms || nd < 0)
        return CHART_LINE;
    const SchedNode *d = &ms->node[nd];
    if (d->result == SCHED_HOME || d->result == SCHED_AWAY)
        return (d->result == SCHED_HOME) == (c == 0) ? 0xFF4040FFu : CHART_LINE;
    if (!sched_finished(ms) && ms->order[ms->current] == nd) {
        float a = 0.5f - 0.5f * SDL_cosf(SDL_GetTicks() / 1000.0f * 3.1415927f * 2.0f);
        int g8 = 0x60 - (int)(a * 0x20), r8 = 0x60 + (int)(a * 0x9F);
        return 0xFF000000u | (uint32_t)g8 << 16 | (uint32_t)g8 << 8 | (uint32_t)r8;
    }
    return CHART_LINE;
}

static void chart_team(int team, bool left, int line_y)
{
    int bx = left ? 2 : 0x13A, by = line_y - 9; /* FUN_08adc21c */
    ui_pic(ui_part(0x67), bx - 2, by - 2, 1.0f, false); /* ts_hyo_fr_l, 168 x 24 */
    ui_frame(ui_part(0x64), bx, by, 0xA3, 0x13, 6, 1.0f); /* ts_hyo_kakoi round it (guess) */
    char name[32] = "";
    if (team >= 0)
        savedata_team_name(team, name, sizeof name);
    TextStyle d = text_style(0, 6, 12, 12, 0, 0, 0xFF404040, 0);
    ui_text(name, &d, bx + 0x12, by + 4, 1.0f);
}

/* Teams order[lo .. lo + n - 1] under node (rank, p); a single team is a leaf. nd is
 * the schedule's node there (its tree splits the teams the same way, odd one to the
 * first side), -1 when no match runs. */
static void chart_node(const MatchSchedule *ms, int nd, const int *teams, int lo, int n, int rank, int p)
{
    int x, y, w, h;
    bool left;
    chart_rect(rank, p, &x, &y, &w, &h, &left);
    int na = (n + 1) / 2, nb = n - na;
    int part[2][2] = {{lo, na}, {lo + na, nb}};
    int child[2] = {-1, -1};
    if (ms && nd >= 0)
        child[0] = ms->node[nd].child[0], child[1] = ms->node[nd].child[1];
    if (rank == 0) {
        for (int c = 0; c < 2; c++) {
            bool leaf = part[c][1] == 1;
            uint32_t col = node_color(ms, nd, c);
            if (c == 0)
                chart_line_c(leaf ? 0xA6 : x, y, leaf ? x + 8 - 0xA6 : 8, h, col);
            else
                chart_line_c(x + w - 8, y, leaf ? 0x13A - (x + w - 8) : 8, h, col);
            if (leaf)
                chart_team(teams[part[c][0]], c == 0, y);
            else
                chart_node(ms, child[c], teams, part[c][0], part[c][1], 1, c);
        }
        ui_pic(ui_part(0x6A), 240 - 32, 0x74 + 1 - 36, 1.0f, false); /* bm_champ, 64 x 72 */
        return;
    }
    for (int c = 0; c < 2; c++) {
        bool leaf = part[c][1] == 1;
        int ly = c == 0 ? y : y + h - 2;
        int lx = x, lw = w;
        if (leaf && left)
            lx = 0xA6, lw = x + w - 0xA6;
        else if (leaf)
            lw = 0x13A - x;
        chart_line_c(lx, ly, lw, 2, node_color(ms, nd, c));
        if (leaf)
            chart_team(teams[part[c][0]], left, ly);
        else if (part[c][1] > 1 && rank < 3)
            chart_node(ms, child[c], teams, part[c][0], part[c][1], rank + 1, 2 * p + c);
    }
    chart_line(left ? x + w - 2 : x, y + 2, 2, h - 4);
}

/* View Match Chart, a league (CLeagueWnd +0x80, Create FUN_0892fa48 at (6, title + 6),
 * 0x1DA wide, down to above the key guide): the corner 0xBD x 0x13 stays empty; the
 * row list (CHomeList FUN_089304d8, items FUN_0892b3d0) down the left, a row 0x13 high
 * of a 0x17 box (ts_hyo_fr_s 0x65) with the number centred at +3 and a 0xA6 box
 * (ts_hyo_fr_l 0x67) with the emblem 16 x 16 at (+0x18, +1) and the team name at
 * (+0x28, +3) (FUN_0892c054, FUN_0892b6c0, FUN_0892b8f4, FUN_0892b7e4); the column
 * list (FUN_08930ac8) across the top, a column 0x35 wide (ts_hyo_fr_m 0x66) with the
 * number centred in 0x1C and the emblem at (+0x1D, +1) (FUN_0892d30c, FUN_0892cb3c);
 * the cells (FUN_089316a8) 0x35 x 0x13 of ts_hyo_fr_m (FUN_0892e320), a team against
 * itself crossed out by a black line and a white one under it from w/5 to 4w/5 at
 * h/2 (FUN_0892e504), the cursor cell lit by bf_mpil (0x57) at 0.3 of a pulse
 * (FUN_0892e810). Text (0, 6, 12 x 12) in colour 0x3F3F3F (FUN_0892f70c state 0).
 *
 * While a match runs (CResultTableWnd, FUN_08931054 / FUN_0892f70c): a played cell
 * shows the row team's battle against the column team by the display mode (square):
 * 0 both durabilities "%3d%%", 1 both OKEs left, 2 the loser's leader time "%3.2f"
 * right-aligned ("---.--" for a draw), 3 bm_lwin / bm_llose / bm_ldrow (0x61-0x63);
 * the row team's value in colour 1 (0x0080FF), the other's in colour 2 (0xFF3399).
 * The corner names the display mode (0x08c80ed0). The cursor cell is the next
 * battle. Where in the cell each value sits is a guess. */
#define LG_C1 0xFFFF8000u /* 0x0080FF as ABGR */
#define LG_C2 0xFF9933FFu /* 0xFF3399 */
#define LG_C3 0xFF3591C6u /* 0xC69135 */

static void draw_cell(const MatchSchedule *ms, int row, int col, int cx, int cy)
{
    if (!sched_cell_shown(ms, row, col))
        return;
    SchedRecord me, th;
    int res = sched_cell_result(ms, row, col, &me, &th);
    if (res < 0)
        return;
    TextStyle c1 = text_style(0, 6, 12, 12, 0, 0, LG_C1, 0), c2 = text_style(0, 6, 12, 12, 0, 0, LG_C2, 0);
    char a[16], b[16];
    switch (g.display) {
    case 0:
        snprintf(a, sizeof a, "%3d%%", (int)me.durability);
        snprintf(b, sizeof b, "%3d%%", (int)th.durability);
        ui_text(a, &c1, cx + 2, cy + 3, 1.0f);
        ui_text(b, &c2, cx + 0x35 - 2 - (int)strlen(b) * 6, cy + 3, 1.0f);
        break;
    case 1:
        snprintf(a, sizeof a, "%d", (int)me.value1);
        snprintf(b, sizeof b, "%d", (int)th.value1);
        ui_text(a, &c1, cx + 0xC, cy + 3, 1.0f);
        ui_text(b, &c2, cx + 0x35 - 0xC - (int)strlen(b) * 6, cy + 3, 1.0f);
        break;
    case 2: {
        const SchedRecord *loser = res == SCHED_HOME ? &th : &me;
        if (res == SCHED_DRAW || loser->value2 < 0)
            snprintf(a, sizeof a, "---.--");
        else
            snprintf(a, sizeof a, "%3.2f", loser->value2);
        ui_text(a, res == SCHED_HOME ? &c2 : &c1, cx + 0x35 - (int)strlen(a) * 6 - 0xB, cy + 3, 1.0f);
        break;
    }
    default: {
        Picture *pic = ui_part(res == SCHED_HOME ? 0x61 : res == SCHED_AWAY ? 0x62 : 0x63);
        if (pic)
            ui_pic(pic, cx + (0x35 - picture_width(pic)) / 2, cy + (0x13 - picture_height(pic)) / 2, 1.0f, false);
        break;
    }
    }
}

static void draw_league(const int *teams, int n)
{
    const MatchSchedule *ms = shown_schedule();
    int x0 = 6, y0 = TITLE_H + 6, w = 0x1DA, h = 0xCE - 2 - y0;
    int rows = SDL_max(1, (h - 0x13) / 0x13), cols = SDL_max(1, (w - 0xBD) / 0x35);
    if (g.lg_row < g.lg_rtop) g.lg_rtop = g.lg_row;
    if (g.lg_row >= g.lg_rtop + rows) g.lg_rtop = g.lg_row - rows + 1;
    if (g.lg_col < g.lg_ctop) g.lg_ctop = g.lg_col;
    if (g.lg_col >= g.lg_ctop + cols) g.lg_ctop = g.lg_col - cols + 1;
    g.lg_rtop = SDL_clamp(g.lg_rtop, 0, SDL_max(0, n - rows));
    g.lg_ctop = SDL_clamp(g.lg_ctop, 0, SDL_max(0, n - cols));
    Picture *fs = ui_part(0x65), *fm = ui_part(0x66), *fl = ui_part(0x67);
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF3F3F3F, 0);
    char num[12], name[32];
    if (ms) { /* the corner: the display mode */
        const char *label = ptr_string(0x0047CED0u, g.display);
        TextStyle cs = text_style(0, 6, 12, 12, 0, 0, LG_C3, 0);
        if (label)
            ui_text(label, &cs, x0 + 4, y0 + 3, 1.0f);
    }
    for (int r = 0; r < rows && g.lg_rtop + r < n; r++) { /* the rows */
        int k = g.lg_rtop + r, ry = y0 + 0x13 + r * 0x13;
        if (fs)
            picture_draw_ex(fs, x0, ry, 0, 0x17, 0x13, 0, 0, 0x17, 0x13, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        if (fl)
            picture_draw_ex(fl, x0 + 0x17, ry, 0, 0xA6, 0x13, 0, 0, 0xA6, 0x13, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        snprintf(num, sizeof num, "%d", k + 1);
        ui_text(num, &st, x0 + (0x17 - (k + 1 < 10 ? 6 : 12)) / 2, ry + 3, 1.0f);
        if (teams[k] >= 0) {
            team_card_draw_emblem_size(teams[k], x0 + 0x18, ry + 1, 16);
            savedata_team_name(teams[k], name, sizeof name);
            ui_text(name, &st, x0 + 0x28, ry + 3, 1.0f);
        }
    }
    for (int c = 0; c < cols && g.lg_ctop + c < n; c++) { /* the columns */
        int k = g.lg_ctop + c, cx = x0 + 0xBD + c * 0x35;
        if (fm)
            picture_draw_ex(fm, cx, y0, 0, 0x35, 0x13, 0, 0, 0x35, 0x13, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        snprintf(num, sizeof num, "%d", k + 1);
        ui_text(num, &st, cx + (0x1C - (k + 1 < 10 ? 6 : 12)) / 2, y0 + 3, 1.0f);
        if (teams[k] >= 0)
            team_card_draw_emblem_size(teams[k], cx + 0x1D, y0 + 1, 16);
    }
    for (int r = 0; r < rows && g.lg_rtop + r < n; r++) /* the cells */
        for (int c = 0; c < cols && g.lg_ctop + c < n; c++) {
            int cx = x0 + 0xBD + c * 0x35, cy = y0 + 0x13 + r * 0x13;
            if (fm)
                picture_draw_ex(fm, cx, cy, 0, 0x35, 0x13, 0, 0, 0x35, 0x13, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
            if (g.lg_rtop + r == g.lg_ctop + c) {
                int lx = cx + 0x35 / 5, lw = 0x35 * 3 / 5, ly = cy + 0x13 / 2;
                ui_fill(lx, ly, lw, 1, 0xFF000000);
                ui_fill(lx + 1, ly + 1, lw, 1, 0xFFFFFFFF);
            }
            if (ms)
                draw_cell(ms, g.lg_rtop + r, g.lg_ctop + c, cx, cy);
            if (g.lg_rtop + r == g.lg_row && g.lg_ctop + c == g.lg_col && !(ms && sched_finished(ms))) {
                float a = 0.3f * (0.5f - 0.5f * SDL_cosf(SDL_GetTicks() / 1000.0f * 3.1415927f));
                Picture *lit = ui_part(0x57);
                if (lit)
                    picture_draw_ex(lit, cx, cy, 0, 0x35 - 1, 0x13 - 1, 0, 0, picture_width(lit), picture_height(lit),
                                    BLEND_ALPHA, (uint32_t)(a * 255.0f) << 24 | 0xFFFFFF, 0, 0, 0, 0);
            }
        }
}

static void draw_chart(void)
{
    int i = selected();
    if (i < 0)
        return;
    int n = entries(i);
    int teams[TEAM_MAX];
    for (int k = 0; k < n && k < TEAM_MAX; k++) {
        int o = rd(card(i) + C_ORDER + 4 * k);
        teams[k] = o >= 0 && o < n ? entry_team(i, o) : -1;
    }
    if (rd(card(i) + C_STYLE) == 0 && n >= 2) {
        chart_node(shown_schedule(), shown_schedule() ? 0 : -1, teams, 0, SDL_min(n, TEAM_MAX), 0, 0);
        return;
    }
    if (n >= 2)
        draw_league(teams, SDL_min(n, TEAM_MAX));
}

/* CDamageSettingWnd (damage_wnd.c) at (0x8C, title + 0x4E): the labels are this
 * table's 0x2C + row, "On" 0x30, "Off" 0x31. */
static void draw_damage(void)
{
    const char *labels[DAMAGE_ROWS] = {S(0x2C), S(0x2D), S(0x2E), S(0x2F)};
    damage_wnd_draw(&g.damage, labels, S(0x30), S(0x31));
}

/* Transfer Match Data's count window (draw FUN_089456d0, background FUN_08945598):
 * part 0x2DC as a frame (FUN_08ae4308 with 0x32 / 0xC kept), then three rows 0x12
 * apart from +7: the label (0x50 + row) at +10, the count in 2 white number cells with
 * leading zeros at (+0x6E, -1) (red 0xFF5F5FFF over the limit), "/" (0x56) at +0x84,
 * the limit at +0x8C and the unit (0x53 + row) at +0xA0. Counts: used Match Cards
 * (16), teams (16) and OKE cards (32) (FUN_0889d888 / FUN_0889ccd0 / FUN_0889cc70).
 * The window's place and size are measured from the owner's PPSSPP shot (guess: its
 * Create call isn't traced). */
static void frame_xy(Picture *p, int x, int y, int w, int h, int bx, int by, int blend)
{
    if (!p)
        return;
    int pw = picture_width(p), ph = picture_height(p);
    bx = SDL_min(bx, pw / 2), by = SDL_min(by, ph / 2);
    int sx[3] = {0, bx, pw - bx}, sw[3] = {bx, pw - 2 * bx, bx};
    int sy[3] = {0, by, ph - by}, sh[3] = {by, ph - 2 * by, by};
    int dx[3] = {x, x + bx, x + w - bx}, dw[3] = {bx, w - 2 * bx, bx};
    int dy[3] = {y, y + by, y + h - by}, dh[3] = {by, h - 2 * by, by};
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            if (dw[c] > 0 && dh[r] > 0 && sw[c] > 0 && sh[r] > 0)
                picture_draw_ex(p, dx[c], dy[r], 0, dw[c], dh[r], sx[c], sy[r], sw[c], sh[r], blend,
                                0xFFFFFFFF, 0, 0, 0, 0);
}

static void draw_counts(void)
{
    int x = 2, y = 0x8F, w = 0xF1, h = 0x42; /* the part is 160 x 48 with clear edges: sized so its drawn part fills (2, 0x8F)-(0xDA, 0xCA) as in PPSSPP */
    frame_xy(ui_part(0x2DC), x, y, w, h, 0x32, 0xC, BLEND_ALPHA);
    int count[3] = {0, 0, 0}, limit[3] = {CARDS, 16, 32};
    /* Import: the file under the cursor's cards are counted in (FUN_089453f8 rows 1,
     * teams, OKEs; shown added to what is in use, red past the limit: the port's
     * reading of that window) */
    if (g.mode == MM_FILES && g.xfer_op == 0 && g.preview_ok) {
        count[0] = 1;
        count[1] = g.preview_teams;
        count[2] = g.preview_okes;
    }
    for (int c = 0; c < CARDS; c++)
        count[0] += rd(card(c) + C_STATUS) != 0;
    for (int t = 0; t < 16; t++)
        count[1] += savedata_team_status(t) != 0;
    for (int c = 0; c < 32; c++)
        count[2] += savedata_card_used(c);
    TextStyle st = st_white();
    for (int row = 0; row < 3; row++) {
        int ry = y + 7 + 0x12 * row;
        ui_text(S(0x50 + row), &st, x + 10, ry, 1.0f);
        NumericStyle ns = numeric_style(2, 0);
        ns.zeros = true;
        ns.selected = true;
        ns.color = count[row] > limit[row] ? 0xFF5F5FFFu : 0xFFFFFFFFu;
        numeric_draw(&ns, (float)count[row], 0, 0, x + 0x6E, ry - 1, 1.0f);
        ui_text(S(0x56), &st, x + 0x84, ry, 1.0f);
        ns.color = 0xFFFFFFFFu;
        numeric_draw(&ns, (float)limit[row], 0, 0, x + 0x8C, ry - 1, 1.0f);
        ui_text(S(0x53 + row), &st, x + 0xA0, ry, 1.0f);
    }
}

/* The number boxes: CNumListWnd (Create FUN_089e10e0 from the rules flow) with the
 * popup frame 0x9B, sd_num1 digits (0x5C), the sd_wind4 strip (0x53), bf_cnt_u / bf_cnt_d
 * (0xA3 / 0xA4) and unit 0xB of sd_tani0 ("s", FUN_089e14e0): Match Time at
 * (0x8C, title + 0x28) with no label, the off-map time under the barricade popup
 * (popup bottom + 0xC) with "Off-Map Time Limit" (0x2B). The digit strip is drawn as
 * Ammo Amount's (oke_menu.c); the label / strip places and the window's height are
 * measured from the owner's PPSSPP shots (guess: the layout function isn't traced). */
static void draw_number(void)
{
    int x = 0x8C, y = TITLE_H + 0x28;
    const char *label = NULL;
    if (g.number_offmap) {
        y = g.pop.y + (14 + 1) * g.pop.count - 1 + 10 + 0xC;
        label = S(0x2B);
    }
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF404040, 0);
    int lw = label ? ui_text_width(label, &st) : 0;
    int digits = 1;
    for (int v = g.number_max; v >= 10; v /= 10)
        digits++;
    int nw = digits * 10 + 0xC, nh = 0x12, nx = label ? lw + 0x20 : 0x18, ny = 0xB;
    int uu = 0x1C, uv = 0xC, uw = 0xC, uh = 0xB;
    if (gamedata_available()) {
        uint32_t r = gamedata_word(0x0043CC60u + 4u * 0xBu, 0); /* 0x08c40c60 */
        uu = (int)(r & 0xFF), uv = (int)(r >> 8 & 0xFF), uw = (int)(r >> 16 & 0xFF), uh = (int)(r >> 24);
    }
    int w = nx + nw - 1 + uw + 0x10, h = 0x28;
    ui_popup_frame(x, y, w, h);
    if (label)
        ui_text(label, &st, x + 0x1C, y + ny + (nh - st.height) / 2, 1.0f);
    int bx = x + nx, by = y + ny;
    Picture *bg = ui_part(0x53);
    if (bg) {
        picture_draw_ex(bg, bx, by, 0, 4, nh, 0, 0, 4, nh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        picture_draw_ex(bg, bx + 4, by, 0, nw - 8, nh, 4, 0, nw - 8 < 0x2B ? nw - 8 : 0x23, nh, BLEND_ALPHA,
                        0xFFFFFFFF, 0, 0, 0, 0);
        picture_draw_ex(bg, bx + nw - 4, by, 0, 4, nh, 0x27, 0, 4, nh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    } else {
        ui_fill(bx, by, nw, nh, 0xFF606060);
    }
    Picture *num = ui_part(0x5C);
    int dx = bx + 6, dy = by + (nh - 0xB) / 2, p = 1;
    for (int k = 1; k < digits; k++)
        p *= 10;
    bool started = false;
    for (; p > 0; p /= 10, dx += 10) {
        int d = g.number / p % 10;
        if (started || d > 0 || p == 1) {
            if (num)
                picture_draw_rect(num, dx, dy, 0, d * 10, 0, 10, 0xB, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
            started = true;
        }
    }
    Picture *unit = ui_part(0x55);
    if (unit && uw > 0)
        picture_draw_rect(unit, bx + nw - 1, by + (nh - uh) / 2, 0, uu, uv, uw, uh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    int ax = bx + (nw - 0xB) / 2;
    if (g.number < g.number_max) {
        ui_pic(ui_part(0xA3), ax, by - 8, 1.0f, false);
        mouse_target(&g.number, 0, ax - 4, by - 10, 0xB + 8, 10); /* port: mouse */
    }
    if (g.number > g.number_min) {
        ui_pic(ui_part(0xA4), ax, by + nh, 1.0f, false);
        mouse_target(&g.number, 1, ax - 4, by + nh, 0xB + 8, 10);
    }
}

/* Select Map (CStageSelectWnd at (0, 0x50)): the available maps' pictures in a row,
 * the marked ones framed, the name across the screen under them. */
static void draw_stages(void)
{
    if (g.stage_n == 0)
        return;
    Picture *first = ui_part(battle_menu_stage_part(0x19));
    int pw = first ? picture_width(first) : 128, ph = first ? picture_height(first) : 72;
    int x0 = (0x1D0 - 3 * pw) / 2, y = 0x50;
    for (int k = -1; k <= 3; k++) {
        int idx = g.stage_scroll + k, x = x0 + (pw + 8) * k;
        if (idx < 0 || idx >= g.stage_n)
            continue;
        ui_fill(x + 4, y + 4, pw, ph, 0x5A000000);
        ui_pic(ui_part(battle_menu_stage_part(g.stage_list[idx])), x, y, 1.0f, false);
        if (g.stage_mark[idx]) /* the random choice's mark (guess: look) */
            ui_frame(ui_part(PART_BF_CUR0), x - 2, y - 2, pw + 4, ph + 4, 6, 1.0f);
        mouse_target(&g.stage_cursor, idx, x, y, pw, ph); /* port: mouse */
    }
    int cx = x0 + (pw + 8) * (g.stage_cursor - g.stage_scroll);
    /* the cursor frame: bm_selec (0x5A), orange in PPSSPP (guess: drawn as a frame
     * the picture's size and added, as its middle is black; its fade not ported), and
     * the arrows as in battle_menu.c */
    frame_xy(ui_part(0x5A), cx, y, pw, ph, 8, 8, BLEND_ADD);
    battle_menu_draw_stage_arrows(cx, y, pw, ph, g.stage_cursor > 0, g.stage_cursor < g.stage_n - 1);
    Picture *bar = ui_part(PART_BF_MPWIND);
    if (bar)
        picture_draw_ex(bar, 0, 164, 0, 0x1E0, picture_height(bar), 0, 0, picture_width(bar), picture_height(bar),
                        BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    TextStyle white = text_style(0, 8, 16, 16, 0, 0, 0xFFFFFFFF, 0);
    const char *name = battle_menu_stage_name(g.stage_list[g.stage_cursor]);
    if (name)
        ui_text(name, &white, 240 - ui_text_width(name, &white) / 2, 164 + (bar ? picture_height(bar) : 28) / 2 - 8,
                1.0f);
}

/* CRankingWnd (Create FUN_08a3e9a4, rows FUN_08a3ef98, draw FUN_08a3f0d4): at
 * (0xA0, title + 4), 0xC6 wide for a tournament and 300 for a league, a row 0x11 high
 * plus 0xC, no lower than above the key guide (the port's limit), frame parts
 * 0xCF-0xD3; the scroll bar (0x42) when not all rows fit. A row: the place "%d" (none
 * when the same as the row above), the emblem 16 x 16, the team name; a league adds
 * bm_smwin / bm_smlos / bm_smdor (0x6C-0x6E) at +0xC0 / +0xE2 / +0x104, each with two
 * digits of sd_num0 (0x54) at +0xD, 9 apart. */
static void draw_ranking(void)
{
    const MatchSchedule *ms = match_progress_schedule();
    if (!ms)
        return;
    SchedRank rk[SCHED_TEAMS];
    sched_ranking(ms, rk);
    bool league = ms->type != SCHED_TOURNAMENT;
    int n = ms->teams, x = 0xA0, y = TITLE_H + 4, w = league ? 300 : 0xC6;
    int fit = SDL_max(1, (0xCE - 2 - y - 0xC) / 0x11), shown = SDL_min(n, fit);
    g.rank_shown = shown;
    g.rank_top = SDL_clamp(g.rank_top, 0, SDL_max(0, n - shown));
    int h = shown * 0x11 + 0xC;
    ui_five_piece(0xCF, x, y, w, h);
    if (shown < n)
        ui_scroll_bar(x + w - ui_scroll_bar_width() - 2, y + 2, h - 4, n, shown, g.rank_top);
    TextStyle st = text_style(0, 6, 6, 12, 0, 0, 0xFF404040, 0); /* PPSSPP: 0x404040 */
    Picture *digits = ui_part(0x54);
    char buf[32];
    for (int r = 0; r < shown; r++) {
        const SchedRank *e = &rk[g.rank_top + r];
        int ry = y + 6 + r * 0x11;
        if (e->place > 0) {
            snprintf(buf, sizeof buf, "%d", e->place);
            ui_text(buf, &st, x + 5 + (e->place < 10 ? 2 : -3), ry, 1.0f);
        }
        int team = match_progress_team(e->team);
        if (team >= 0) {
            team_card_draw_emblem_size(team, x + 0x1D, ry - 2, 16);
            savedata_team_name(team, buf, sizeof buf);
            ui_text(buf, &st, x + 0x2E, ry, 1.0f);
        }
        if (!league)
            continue;
        int count[3] = {e->wins, e->losses, e->draws};
        for (int k = 0; k < 3; k++) {
            int ix = x + 0xC0 + k * 0x22;
            /* FUN_08a3ef98: the mark at row + 2, the count (FUN_08a3f4cc) at row + 1 in
             * colour 8 (FUN_08b168e0), two places 9 apart with the tens left out when 0 */
            ui_pic(ui_part(0x6C + k), ix, ry, 1.0f, false);
            int v = SDL_clamp(count[k], 0, 99);
            for (int d = 0; d < 2 && digits; d++) {
                int digit = d == 0 ? v / 10 : v % 10;
                if (d == 0 && digit == 0)
                    continue;
                picture_draw_rect(digits, ix + 0xD + d * 9, ry - 1, 0, digit * 10, 0, 10, 10, BLEND_ALPHA,
                                  ui_game_color(8, 255), 0, 0);
            }
        }
    }
}

static const char *key_guide(void)
{
    switch (g.mode) {
    case MM_CARDS: return S(0x70);
    case MM_TEAMS: {
        int t = g.team_count > 0 ? g.team_list[g.team_cursor] : -1;
        return S(t >= 0 && pending_index(t) >= 0 ? 0x73 : 0x72);
    }
    case MM_LIST:
        if (multi_list(g.list_kind))
            return S(g.pop.mark[g.pop.cursor] ? 0x75 : 0x74);
        return NULL;
    case MM_STAGES: return S(g.stage_mark[g.stage_cursor] ? 0x77 : 0x76);
    case MM_CHART: return S(selected() >= 0 && rd(card(selected()) + C_FIXED) ? 0x7A : 0x79);
    case MM_PROGRESS: { /* FUN_0895a1f0: 0x7B-0x7E by style and whether finished */
        const MatchSchedule *ms = match_progress_schedule();
        if (!ms)
            return NULL;
        bool league = ms->type != SCHED_TOURNAMENT;
        return S((sched_finished(ms) ? 0x7D : 0x7B) + league);
    }
    case MM_RANKING: return S(0x7F);
    default: return NULL;
    }
}

static int match_style(void)
{
    const MatchSchedule *ms = match_progress_schedule();
    return ms ? SDL_clamp(ms->type, 0, 2) : 0;
}

/* The progress window's text (FUN_0895a5c0): "%s vs. %s" and what battle it is
 * (0xA4-0xA9: the final, a semifinal, another tournament match; a half league; a
 * full league's first or second half), home team first; the countdown 0xB0 in the
 * last 5 seconds (3 at Fast); "Completed ..." (0xAA-0xAC) once all are played. */
static const char *progress_help(void)
{
    static char buf[256];
    const MatchSchedule *ms = match_progress_schedule();
    if (!ms)
        return NULL;
    if (sched_finished(ms))
        return S(0xAA + match_style());
    int left = progress_remaining();
    if (left <= (savedata_display_setting(11) == 0 ? 3 : 5)) {
        char num[12];
        snprintf(num, sizeof num, "%d", SDL_max(left, 0));
        return fmt1(buf, sizeof buf, 0xB0, num);
    }
    int id;
    if (ms->type == SCHED_TOURNAMENT) {
        int round = sched_round(ms);
        id = round == 0 ? 0xA4 : round == 1 ? 0xA5 : 0xA6;
    } else if (ms->type == SCHED_HALF_LEAGUE) {
        id = 0xA7;
    } else {
        id = sched_half(ms) ? 0xA9 : 0xA8;
    }
    char home[32] = "", away[32] = "";
    int th = match_progress_team(sched_home(ms)), ta = match_progress_team(sched_away(ms));
    if (th >= 0)
        savedata_team_name(th, home, sizeof home);
    if (ta >= 0)
        savedata_team_name(ta, away, sizeof away);
    return fmt2(buf, sizeof buf, id, home, away);
}

static const char *help_text(void)
{
    switch (g.mode) {
    case MM_TOP: return g.top.count ? S(g.top.item[g.top.cursor].help) : NULL;
    case MM_CARDS: return S(0x81);
    case MM_RULES: return g.rules.count ? S(g.rules.item[g.rules.cursor].help) : NULL;
    case MM_LIMIT: return g.limit.count ? S(g.limit.item[g.limit.cursor].help) : NULL;
    case MM_FIELD: return g.field.count ? S(g.field.item[g.field.cursor].help) : NULL;
    case MM_TRANSFER: return g.transfer.count ? S(g.transfer.item[g.transfer.cursor].help) : NULL;
    case MM_LIST: return g.pop.count ? S(g.pop.help[g.pop.cursor]) : NULL;
    case MM_NUMBER: return S(g.number_offmap ? 0x98 : 0x8A);
    case MM_DAMAGE: return S(0x9C + g.damage.row);
    case MM_STAGES: return S(0x96);
    case MM_TEAMS: {
        const char *why = team_breach_help();
        return why ? why : S(0x83);
    }
    case MM_CHART: return S(0x84);
    case MM_PROGRESS: return progress_help();
    case MM_RANKING: return S(0xAD + match_style());
    case MM_STOPPED: return S(0x61);
    case MM_MESSAGE: return g.message;
    default: return NULL;
    }
}

/* The title bands: Battle Mode's, then "Matchmaking" (string 2) and the screen's
 * title (FUN_08950754's ids), colour 4. */
/* The save manager's help while it works: 0xB / 0xC saving / loading notices,
 * 0x12 saving-results notice (0x00484C18). */
static const char *io_help(void)
{
    uint32_t id = g.xfer_op == 2 ? 0x12 : g.xfer_op == 1 ? 0xB : 0xC;
    uint32_t p = gamedata_word(0x00484C18u + 4u * id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    const char *t = p ? gamedata_string(p) : NULL;
    return t ? t : g.xfer_op ? "Saving..." : "Loading...";
}

static int titles(MenuTitle *tt)
{
    int n = battle_menu_titles(tt, MENU_TITLE_MAX - 4);
    tt[n++] = (MenuTitle){S(2), MTW_COLOR_BATTLE};
    int sub[3] = {0, 0, 0}, k = 0;
    switch (g.mode == MM_ASK || g.mode == MM_MESSAGE ? g.back : g.mode) {
    case MM_CARDS: sub[k++] = 7; break;
    case MM_NUMBER:
        sub[k++] = 8;
        if (g.number_offmap)
            sub[k++] = 0x11; /* under the Map menu */
        break;
    case MM_RULES: case MM_DAMAGE: sub[k++] = 8; break;
    case MM_LIMIT: sub[k++] = 8; sub[k++] = 0xE; break;
    case MM_LIST:
        sub[k++] = 8;
        if (g.list_kind <= POP_CHIP)
            sub[k++] = 0xE;
        else if (g.list_kind == POP_SIZE || g.list_kind == POP_BARRICADE)
            sub[k++] = 0x11;
        break;
    case MM_FIELD: sub[k++] = 8; sub[k++] = 0x11; break;
    case MM_STAGES: sub[k++] = 8; sub[k++] = 0x11; sub[k++] = 0x19; break;
    case MM_TEAMS: sub[k++] = 9; break;
    case MM_CHART: sub[k++] = 10; break;
    case MM_NAME: sub[k++] = 0xB; break;
    case MM_TRANSFER: case MM_FILES: case MM_FILES_IO: sub[k++] = 0xC; break;
    case MM_PROGRESS: case MM_STOPPED: sub[k++] = 3 + match_style(); break;
    case MM_RANKING: sub[k++] = 3 + match_style(); sub[k++] = 6; break;
    default: break;
    }
    for (int j = 0; j < k && n < MENU_TITLE_MAX; j++)
        tt[n++] = (MenuTitle){S(sub[j]), MTW_COLOR_BATTLE};
    return n;
}

void matchmake_draw(void)
{
    sceGuEnable(GU_BLEND);
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    else
        ui_fill(0, 0, 480, 272, 0xFF404040);
    Mode m = g.mode == MM_ASK || g.mode == MM_MESSAGE ? g.back : g.mode;
    switch (m) {
    case MM_TOP:
    case MM_NAME:
        ui_menu_draw(&g.top);
        draw_info(0);
        break;
    case MM_CARDS:
        draw_info(1);
        draw_card_list();
        break;
    case MM_RULES:
    case MM_NUMBER:
    case MM_DAMAGE:
        if (m == MM_NUMBER && g.number_offmap) { /* under the Map menu's barricade popup */
            ui_menu_draw(&g.field);
            draw_info(4);
            ui_popup_draw(&g.pop);
            draw_number();
            break;
        }
        ui_menu_draw(&g.rules);
        draw_info(2);
        if (m == MM_DAMAGE)
            draw_damage();
        if (m == MM_NUMBER)
            draw_number();
        break;
    case MM_LIMIT:
        ui_menu_draw(&g.limit);
        draw_info(3);
        break;
    case MM_LIST:
        if (g.list_kind == POP_SIZE || g.list_kind == POP_BARRICADE) {
            ui_menu_draw(&g.field);
            draw_info(4);
        } else if (g.list_kind == POP_MATCH || g.list_kind == POP_COND) {
            ui_menu_draw(&g.rules);
            draw_info(2);
        } else {
            ui_menu_draw(&g.limit);
            draw_info(3);
        }
        ui_popup_draw(&g.pop);
        break;
    case MM_FIELD:
        ui_menu_draw(&g.field);
        draw_info(4);
        break;
    case MM_STAGES:
        draw_stages();
        break;
    case MM_TEAMS:
        draw_teams();
        break;
    case MM_CHART:
        draw_chart();
        draw_info(5);
        break;
    case MM_PROGRESS:
    case MM_STOPPED:
        draw_chart();
        break;
    case MM_RANKING: /* the chart isn't drawn behind (owner's PPSSPP shot) */
        draw_ranking();
        break;
    case MM_TRANSFER:
    case MM_FILES:
    case MM_FILES_IO:
        ui_menu_draw(&g.transfer);
        draw_counts();
        if (m != MM_TRANSFER)
            save_files_draw(&g.files);
        break;
    default:
        break;
    }
    if (g.mode == MM_ASK)
        ui_ask_draw(&g.ask);
    MenuTitle tt[MENU_TITLE_MAX];
    menu_title_guide(GUIDE_SCREEN_MATCHMAKING, 0); /* FUN_0895030c */
    menu_title_draw(tt, titles(tt));
    const char *guide = key_guide();
    if (guide && !g.naming) {
        TextStyle kst = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
        int kx = 1;
        if (g.mode == MM_PROGRESS && match_style() != 0) /* a league's: right-aligned */
            kx = SDL_max(1, 0x1DE - key_guide_width(guide, &kst)); /* port: keyboard prompts can be wider */
        key_guide_draw(guide, ui_part(0xE0), &kst, kx, 0xCE, 1.0f);
    }
    if (g.naming)
        osk_draw();
    else if (g.mode == MM_FILES)
        ; /* the file list draws its own help line */
    else if (g.mode == MM_FILES_IO)
        ui_help_draw(io_help());
    else if (g.mode == MM_MESSAGE)
        ui_help_draw_kind(help_text(), g.message_ok ? UI_HELP_NORMAL : UI_HELP_ERROR);
    else if (g.mode == MM_ASK && (g.back == MM_PROGRESS || g.back == MM_RANKING))
        ui_help_draw(g.back == MM_RANKING ? S(0xAD + match_style()) : progress_help());
    else
        ui_help_draw(help_text());
    sceGuEnable(GU_TEXTURE_2D);
}
