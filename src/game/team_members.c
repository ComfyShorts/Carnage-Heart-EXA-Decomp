/* See team_members.h. Moved from team_menu.c when the Test Program came to share it;
 * the functions named are the game's. */
#include "team_members.h"

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "key_guide.h"
#include "mouse.h"
#include "oke_card.h"
#include "pad.h"
#include "psp_shim.h"
#include "picture.h"
#include "savedata.h"
#include "sound.h"
#include "team_card.h"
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
    return cell >= SAVE_CARDS ? SIM_CARD_FIRST + cell - SAVE_CARDS : cell;
}

static int card_cell(int card)
{
    return card >= SIM_CARD_FIRST ? SAVE_CARDS + card - SIM_CARD_FIRST : card;
}

static bool card_in_use(int card)
{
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

void team_members_open(int team, bool battle, const TeamMembersText *text)
{
    g.team = team;
    g.battle = battle;
    g.text = text;
    g.slot = 0;
    g.mode = TM_MEMBERS;
    g.message = NULL;
}

void team_members_set_team(int team)
{
    g.team = team;
    g.message = NULL;
}

int team_members_mode(void)
{
    return g.mode;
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
        if (card < 0)
            for (int i = 0; i < SAVE_CARDS; i++)
                if (savedata_card_used(i)) {
                    cursor = i;
                    break;
                }
        g.grid.count = SAVE_CARDS + (g.battle ? SIM_CARDS : 0);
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

static void update_cards(void)
{
    /* COkeCardSelectMngr's movement (FUN_089eaa08), as OKE Configuration's */
    if (oke_card_grid_move(&g.grid))
        g.message = NULL;
    int card = cell_card(g.grid.cursor);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        /* FUN_08ac8144: a blank card returns 9. The weight, manual-OKE and team-count
         * rules it also checks (FUN_08891fc8) aren't ported. */
        if (!card_in_use(card)) {
            g.message = str(g.text->blank_card);
            return;
        }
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
    case TM_CARDS: update_cards(); break;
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
