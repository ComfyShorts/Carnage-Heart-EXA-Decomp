/* See team_members.h. Moved from team_menu.c when the Test Program came to share it;
 * the functions named are the game's. */
#include "team_members.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "gamedata.h"
#include "key_guide.h"
#include "mouse.h"
#include "oke_card.h"
#include "oke_parts.h"
#include "pad.h"
#include "psp_shim.h"
#include "picture.h"
#include "savedata.h"
#include "sound.h"
#include "team_card.h"
#include "team_rules.h"
#include "ui.h"

#define SPOT_ORDER 0x0043A228u /* the free-spot order (0x08c3e228, FUN_08ac8eec) */
#define SPOTS 9
#define YES_NO 0x00466D50u     /* CBattleTestString: 0x1F Yes, 0x20 No */

static struct {
    int mode;
    int team;
    bool battle;
    const TeamMembersText *text;
    int slot;              /* the slot 0-2 */
    OkeCardGrid grid;      /* TM_CARDS: COkeCardSelectMngr (+0x64 + 0x90) */
    int spot;              /* TM_FORMATION: the slot's spot being moved */
    UiAsk ask;
    const char *message;
    char message_text[0x101]; /* the weight message, filled in (FUN_08ac64f4's 0x101) */
    bool notice;              /* TM_CARDS: Register Member's error in a dialog (mode 0x14) */
    char notice_text[0x101];  /* ... its text */
    /* Network Play's Test Program (team_members_set_net): the grid's cards and their
     * owners instead of the save's. */
    int net_cards[64], net_count;
    int (*owner)(int card);
} g;

static const char *str(int id)
{
    return g.text && g.text->str ? g.text->str(id) : NULL;
}

static const char *yes_no(int id)
{
    uint32_t p = gamedata_word(YES_NO + 4u * (uint32_t)id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

/* The grid's cells: the 32 saved cards, then for a battle team the simulation OKEs. */
static int cell_card(int cell)
{
    if (g.net_count > 0)
        return cell >= 0 && cell < g.net_count ? g.net_cards[cell] : -1;
    int own = savedata_cards_shown(); /* Story Mode: its own cards (FUN_089e9618) */
    return cell >= own ? SIM_CARD_FIRST + cell - own : cell;
}

static int card_cell(int card)
{
    if (g.net_count > 0) {
        for (int i = 0; i < g.net_count; i++)
            if (g.net_cards[i] == card)
                return i;
        return 0;
    }
    return card >= SIM_CARD_FIRST ? savedata_cards_shown() + card - SIM_CARD_FIRST : card;
}

static bool card_in_use(int card)
{
    if (g.net_count > 0) {
        for (int i = 0; i < g.net_count; i++)
            if (g.net_cards[i] == card)
                return team_rules_card_status(card) != 0;
        return false;
    }
    if (card >= SIM_CARD_FIRST)
        return g.battle && card < SIM_CARD_FIRST + SIM_CARDS;
    return savedata_card_used(card);
}

/* The member's card when it's in use (beginModeMember FUN_08829970 shows nothing for
 * a blank one), else -1. */
static int member(int m)
{
    int card = savedata_team_member(g.team, m);
    return card >= 0 && card_in_use(card) ? card : -1;
}

/* FUN_08ac8eec: the first spot, in the order at 0x08c3e228, that no other member of
 * the team stands on. */
static int free_spot(int except)
{
    static const int k_order[SPOTS] = {4, 3, 5, 1, 0, 2, 7, 6, 8};
    for (int k = 0; k < SPOTS; k++) {
        int spot = (int)gamedata_word(SPOT_ORDER + 4u * (uint32_t)k, (uint32_t)k_order[k]);
        bool taken = false;
        for (int m = 0; m < TEAM_MEMBERS; m++)
            if (m != except && savedata_team_member(g.team, m) >= 0 && savedata_team_spot(g.team, m) == spot)
                taken = true;
        if (!taken)
            return spot;
    }
    return 0;
}

/* FUN_08ac7f7c: a team that breaks the rules is trimmed when its members open
 * (Team Formation and the Test Program use the default rule set). */
static void repair(void)
{
    if (!team_rules_repair(g.team, NULL))
        SDL_Log("[team] team %d broke the rules and was trimmed", g.team + 1);
}

void team_members_open(int team, bool battle, const TeamMembersText *text)
{
    g.team = team;
    repair();
    g.battle = battle;
    g.text = text;
    g.slot = 0;
    g.mode = TM_MEMBERS;
    g.message = NULL;
    g.notice = false;
}

void team_members_set_team(int team)
{
    g.team = team;
    repair();
    g.message = NULL;
}

int team_members_mode(void)
{
    return g.mode;
}

void team_members_set_net(const int *cards, int count, int (*owner)(int card))
{
    g.net_count = cards ? SDL_min(count, (int)SDL_arraysize(g.net_cards)) : 0;
    for (int i = 0; i < g.net_count; i++)
        g.net_cards[i] = cards[i];
    g.owner = cards ? owner : NULL;
}

void team_members_get_sync(TeamMembersSync *out)
{
    memset(out, 0, sizeof *out);
    out->mode = (int8_t)g.mode;
    out->slot = (int8_t)g.slot;
    out->spot = (int8_t)g.spot;
    out->ask_cursor = (int8_t)g.ask.cursor;
    out->notice = g.notice;
    out->grid_count = (int16_t)g.grid.count;
    out->grid_cursor = (int16_t)g.grid.cursor;
    out->grid_top = (int16_t)g.grid.top;
}

const char *team_members_notice_text(void)
{
    return g.notice ? g.ask.question : NULL;
}

void team_members_set_sync(const TeamMembersSync *in, const char *notice_text)
{
    if (in->mode == TM_UNREGISTER && g.mode != TM_UNREGISTER)
        ui_ask_open(&g.ask, str(g.text->ask_unregister), yes_no(0x1F), yes_no(0x20), in->ask_cursor);
    if (in->notice && notice_text && (!g.notice || SDL_strcmp(g.notice_text, notice_text) != 0)) {
        SDL_strlcpy(g.notice_text, notice_text, sizeof g.notice_text);
        ui_ask_open(&g.ask, g.notice_text, "Close", NULL, 0);
    }
    g.notice = in->notice;
    if (!g.notice && in->mode != TM_UNREGISTER)
        g.ask.open = false;
    g.mode = in->mode;
    g.slot = in->slot;
    g.spot = in->spot;
    g.ask.cursor = in->ask_cursor;
    g.grid.count = in->grid_count;
    g.grid.cursor = in->grid_cursor;
    g.grid.top = in->grid_top;
}

void team_members_tick(float dt)
{
    if (g.ask.open) { /* its fade; a client's buttons read as released */
        tween_step(&g.ask.fade, dt);
        g.ask.pulse_t += dt;
    }
}

static int update_members(void)
{
    /* CTeamMemberCardListWnd (FUN_08ac9828): left and right move between the three
     * slots, a fresh press past either end wraps */
    int old_cursor = g.slot;
    int hit;
    if (mouse_click(&g.slot, &hit) || mouse_hover(&g.slot, &hit)) { /* port: the mouse */
        if (hit != g.slot)
            g.message = NULL;
        g.slot = hit;
    } else if (pad_repeat(PSP_CTRL_LEFT)) {
        if (g.slot > 0)
            g.slot--;
        else if (pad_trigger(PSP_CTRL_LEFT))
            g.slot = TEAM_MEMBERS - 1;
        g.message = NULL;
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        if (g.slot < TEAM_MEMBERS - 1)
            g.slot++;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            g.slot = 0;
        g.message = NULL;
    }
    if (g.slot != old_cursor)
        sound_se(SE_CURSOR, 1.0f);
    int card = member(g.slot);
    if (g.battle && pad_pressed(PSP_CTRL_UP | PSP_CTRL_DOWN)) {
        sound_se(SE_CURSOR, 1.0f);
        return 2; /* "#k#g Change Team" (CBattleTestString 0x2F / 0x30) */
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) { /* -> the card grid */
        sound_se(SE_DECIDE, 1.0f);
        int cursor = card >= 0 ? card : 0;
        if (g.net_count > 0) {
            if (card < 0)
                cursor = g.net_cards[0];
            g.grid.count = g.net_count;
        } else {
            if (card < 0)
                for (int i = 0; i < savedata_cards_shown(); i++)
                    if (savedata_card_used(i)) {
                        cursor = i;
                        break;
                    }
            g.grid.count = savedata_cards_shown() + (g.battle ? SIM_CARDS : 0);
        }
        oke_card_grid_set(&g.grid, card_cell(cursor));
        g.mode = TM_CARDS;
        g.message = NULL;
    } else if (pad_pressed(PSP_CTRL_SQUARE) && card >= 0) { /* -> unregister */
        ui_ask_open(&g.ask, str(g.text->ask_unregister), yes_no(0x1F), yes_no(0x20), 1);
        g.mode = TM_UNREGISTER;
    } else if (pad_pressed(PSP_CTRL_TRIANGLE) && card >= 0) { /* -> formation */
        g.spot = savedata_team_spot(g.team, g.slot);
        if (g.spot < 0)
            g.spot = free_spot(g.slot);
        g.mode = TM_FORMATION;
        g.message = NULL;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.message = NULL;
        return 0;
    }
    return 1;
}

/* A number from the screen's table of "0".."3" (0x08c8ba48 / 0x08c6ad38). */
static const char *number(int n, char *buf, size_t size)
{
    uint32_t p = n >= 0 && n <= 3 && g.text->numbers ? gamedata_word(g.text->numbers + 4u * (uint32_t)n, 0) : 0;
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    const char *s = p ? gamedata_string(p) : NULL;
    if (s)
        return s;
    snprintf(buf, size, "%d", n);
    return buf;
}

/* The game's sprintf (FUN_08b3fa60) on a format with only %s. */
static void fill(char *out, size_t size, const char *fmt, const char *const *args, int count)
{
    size_t o = 0;
    int a = 0;
    for (const char *f = fmt; *f && o + 1 < size; f++) {
        if (f[0] == '%' && f[1] == 's') {
            const char *v = a < count ? args[a++] : "";
            for (; *v && o + 1 < size; v++)
                out[o++] = *v;
            f++;
        } else
            out[o++] = *f;
    }
    out[o] = 0;
}

/* FUN_08ac64f4 / FUN_0882a784 on the weight error: the new OKE's body name, the
 * spots it takes, the spots the slot has. Both screens pass them in that order. */
static const char *weight_message(int card)
{
    const char *fmt = str(g.text->too_heavy);
    if (!fmt)
        return NULL;
    int body = hw_get(savedata_card(card), HW_BODY);
    char b1[8], b2[8];
    const char *args[3] = {oke_body_name(body), number(team_rules_body_weight(body), b1, sizeof b1),
                           number(team_rules_spots_left(g.team, g.slot), b2, sizeof b2)};
    if (!args[0])
        args[0] = "";
    fill(g.message_text, sizeof g.message_text, fmt, args, 3);
    return g.message_text;
}

/* The Test Program's check before regist (FUN_0882ae04): a manual OKE can't go in
 * when the other battle team already has one (offline: one pad). */
static bool enemy_has_manual(int card)
{
    if (!g.battle || g.text->enemy_manual < 0 || !team_rules_manual(card))
        return false;
    int other = g.team == BATTLE_TEAM(0) ? BATTLE_TEAM(1) : BATTLE_TEAM(0);
    int who = g.owner ? g.owner(card) : -1;
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int c = savedata_team_member(other, m);
        /* Network Play: only the same player's manual OKE (FUN_08980cb0 compared) */
        if (c >= 0 && team_rules_card_status(c) != 0 && team_rules_manual(c) && (!g.owner || g.owner(c) == who))
            return true;
    }
    return false;
}

/* Mode 0x14 (FUN_08ac64f4 / FUN_0882a784): the error in a dialog with one button and
 * the error sound (0xF). The button's label isn't traced: "Close" as Replay's notice. */
static void notice(const char *text)
{
    sound_se(SE_ERROR, 1.0f);
    if (!text)
        return;
    SDL_strlcpy(g.notice_text, text, sizeof g.notice_text);
    ui_ask_open(&g.ask, g.notice_text, "Close", NULL, 0);
    g.notice = true;
}

static void update_cards(float dt)
{
    /* COkeCardSelectMngr's movement (FUN_089eaa08), as OKE Configuration's */
    if (g.notice) { /* the error's dialog (CDialogWnd, FUN_088c0ed0) until it's closed */
        if (ui_ask_update(&g.ask, dt) >= 0)
            g.notice = false;
        return;
    }
    if (oke_card_grid_move(&g.grid))
        g.message = NULL;
    int card = cell_card(g.grid.cursor);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        if (enemy_has_manual(card)) {
            notice(str(g.text->enemy_manual));
            SDL_Log("[team] card %d refused: a manual OKE is on the other team", card + 1);
            return;
        }
        /* CTeamMemberCardListWnd::regist (FUN_08ac8144) and the screen's messages
         * (FUN_08ac2dcc / FUN_0882ae04) */
        int code = team_rules_register(g.team, g.slot, card, NULL);
        if (code != 0) {
            switch (code) {
            case 6: notice(weight_message(card)); break;
            case 7: notice(str(g.text->manual)); break;
            case 8: notice(str(g.text->overloaded)); break;
            case 9: notice(str(g.text->blank_card)); break;
            case 10: notice(str(g.text->not_allowed)); break;
            default: notice(str(g.text->failed)); break;
            }
            SDL_Log("[team] card %d refused for team %d member %d: code %d", card + 1, g.team + 1, g.slot + 1, code);
            return;
        }
        sound_se(SE_DECIDE, 1.0f);
        /* A new member takes the first free spot (FUN_08ac8eec); a replaced one
         * keeps its own. */
        int spot = member(g.slot) >= 0 ? savedata_team_spot(g.team, g.slot) : -1;
        if (spot < 0)
            spot = free_spot(g.slot);
        savedata_team_set_member(g.team, g.slot, card, spot);
        SDL_Log("[team] team %d member %d: card %d on spot %d", g.team + 1, g.slot + 1, card + 1, spot);
        g.mode = TM_MEMBERS;
        g.message = NULL;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = TM_MEMBERS;
        g.message = NULL;
    }
}

/* Formation: the slot's member moves over the 3 x 3 grid (spot = row x 3 + column;
 * row 0 is the front, column 0 the left as the team faces the enemy: the grid's
 * x = +60 at 0x08bd7d10, which battle_sim.c mirrors for your side). A spot
 * another member stands on is swapped. */
static void update_formation(void)
{
    int row = g.spot / 3, col = g.spot % 3;
    int hit;
    if (mouse_click(&g.spot, &hit) || mouse_hover(&g.spot, &hit)) { /* port: the mouse */
        row = hit / 3;
        col = hit % 3;
    } else if (pad_repeat(PSP_CTRL_UP) && row > 0)
        row--;
    else if (pad_repeat(PSP_CTRL_DOWN) && row < 2)
        row++;
    else if (pad_repeat(PSP_CTRL_LEFT) && col > 0)
        col--;
    else if (pad_repeat(PSP_CTRL_RIGHT) && col < 2)
        col++;
    if (row * 3 + col != g.spot)
        sound_se(SE_CURSOR, 1.0f);
    g.spot = row * 3 + col;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        int old = savedata_team_spot(g.team, g.slot);
        for (int m = 0; m < TEAM_MEMBERS; m++)
            if (m != g.slot && savedata_team_member(g.team, m) >= 0 && savedata_team_spot(g.team, m) == g.spot)
                savedata_team_set_member(g.team, m, savedata_team_member(g.team, m), old >= 0 ? old : free_spot(m));
        savedata_team_set_member(g.team, g.slot, savedata_team_member(g.team, g.slot), g.spot);
        g.mode = TM_MEMBERS;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = TM_MEMBERS;
    }
}

int team_members_update(float dt)
{
    switch (g.mode) {
    case TM_MEMBERS: return update_members();
    case TM_CARDS: update_cards(dt); break;
    case TM_FORMATION: update_formation(); break;
    case TM_UNREGISTER: {
        int r = ui_ask_update(&g.ask, dt);
        if (r == 1) /* FUN_08ac854c */
            savedata_team_set_member(g.team, g.slot, -1, -1);
        if (r >= 0)
            g.mode = TM_MEMBERS;
        break;
    }
    }
    return 1;
}

const char *team_members_help(void)
{
    if (g.message)
        return g.message;
    switch (g.mode) {
    case TM_MEMBERS: return str(g.text->help_members);
    case TM_CARDS: return str(g.text->help_cards);
    case TM_FORMATION: return str(g.text->help_formation);
    default: return NULL;
    }
}

/* The three slots (CTeamMemberCardListWnd at (1, 0x66), FUN_08ac86f0: windows 0xA0
 * apart): the header (bm_cwind0) with "First / Second / Third OKE" (Team Formation's
 * strings 0x16-0x18 at (+0x3C, +2), FUN_08ac9ee0), below it at (+0, +0x11) the
 * member's card with its number (FUN_089e69f4) or the slot's ENTRY picture
 * (bf_cao0a-c, FUN_08ac9fd4); the cursor (lc_cur) at (-1, +0x10), 0xA0 x 0x59. */
#define SLOTS_X 1
#define SLOTS_Y 0x66
#define SLOT_DX 0xA0
#define STR_TEAM 0x00487A60u /* CTeamFormationString (0x08c8ba60) */

static const char *slot_title(int m)
{
    uint32_t p = gamedata_word(STR_TEAM + 4u * (uint32_t)(0x16 + m), 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static void draw_slots(void)
{
    TextStyle st = text_style(0, 7, 13, 13, -1, 2, ui_game_color(0, 0xFF), 0); /* FUN_08aca33c */
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int x = SLOTS_X + m * SLOT_DX, y = SLOTS_Y;
        Picture *head = ui_part(4);
        if (head)
            picture_draw(head, x, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        ui_text(slot_title(m), &st, x + 0x3C, y + 2, 1.0f);
        int card = member(m);
        if (card >= 0) {
            oke_card_draw_numbered(card, x, y + 0x11, false);
        } else {
            Picture *entry = ui_part(1 + m);
            if (entry)
                picture_draw(entry, x, y + 0x11, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        }
    }
    /* port: the mouse picks a slot (its card or ENTRY picture) */
    if (g.mode == TM_MEMBERS)
        for (int m = 0; m < TEAM_MEMBERS; m++)
            mouse_target(&g.slot, m, SLOTS_X + m * SLOT_DX - 1, SLOTS_Y, 0xA0, 0x69);
    if (g.mode == TM_MEMBERS)
        ui_frame(ui_part(0xB6), SLOTS_X + g.slot * SLOT_DX - 1, SLOTS_Y + 0x10, 0xA0, 0x59, 6,
                 ui_pulse(SDL_GetTicks() / 1000.0f));
}

/* The button guide (CKeyGuideWnd at (1, 0xCE)). */
static void draw_guide(void)
{
    if (g.mode != TM_MEMBERS)
        return;
    const char *s = str(member(g.slot) >= 0 ? g.text->guide_filled : g.text->guide_empty);
    if (!s || !*s)
        return;
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(s, ui_part(0xE0), &st, 1, 0xCE, 1.0f);
}

void team_members_draw(void (*card)(int team))
{
    if (g.mode == TM_CARDS) {
        oke_card_grid_draw(&g.grid, cell_card);
        if (g.notice)
            ui_ask_draw(&g.ask);
        return;
    }
    /* FUN_08ac5edc: the team's card at (0xCD, 0xC), the formation window at
     * (0x1B6, 0x12), the slots */
    if (card)
        card(g.team);
    team_formation_draw(g.team, g.slot, g.mode == TM_FORMATION ? g.spot : -1, 0x1B6, 0x12);
    draw_slots();
    /* port: in formation the mouse picks a spot of the 3 x 3 grid (0xB apart) */
    if (g.mode == TM_FORMATION)
        for (int spot = 0; spot < 9; spot++)
            mouse_target(&g.spot, spot, 0x1B6 + (spot % 3) * 0xB, 0x12 + (spot / 3) * 0xB, 0xB, 0xB);
    draw_guide();
    if (g.mode == TM_UNREGISTER)
        ui_ask_draw(&g.ask);
}
