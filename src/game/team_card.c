/* The team card as the game draws it: CTeamCardDrawer::Draw (FUN_08acd908) with the
 * layout CTeamDataWnd hands it (FUN_08ad2c84). See team_card.h. */
#include "team_card.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_menu.h"
#include "font.h"
#include "gamedata.h"
#include "oke_card.h"
#include "mouse.h"
#include "picture.h"
#include "psp_shim.h"
#include "savedata.h"
#include "ui.h"

/* Parts (CDesignPicture indices). */
#define PART_BG_WIDE 0x33   /* bm_cat00: types 2 / 3 (FUN_08aca50c) */
#define PART_BG_SHORT 0x34  /* bm_can00: type 4 (FUN_08aca850) */
#define PART_FONT 0x35      /* bm_fnt: the labels' pictures */
#define PART_FONT2 0x36     /* bm_fnt2: the units after the numbers */
#define PART_MEMBER_NUM 0x37 /* bf_cnnum: 1 2 3 on the member pictures */
#define PART_MARKS 0x38     /* bm_cnm01..: the members' marks on the grid, 3 more selected */
#define PART_INSTALLED 0x70 /* bf_thanyu */
#define PART_DIGITS 0xDF    /* bf_num_l: the team's number */
#define PART_NETICON 0x2B3  /* bf_neticon: a network team's mark */
#define PART_GRID 0xE7      /* bf_fmfr */
#define PART_GRID_FACE 0xE8 /* bf_fmfr_muki */

/* FUN_08ad2c84's layout: the places the drawer adds to the card's corner. */
enum {
    L_NAME_X = 0x28, L_NAME_Y = 0x10,
    L_OWNER_X = 0x4F, L_OWNER_Y = 0x20,
    L_MEMBERS_X = 0x7D, L_MEMBERS_Y = 0x2E,
    L_GRID_X = 0xE9, L_GRID_Y = 6,
    L_EMBLEM_X = 6, L_EMBLEM_Y = 6,
    L_PICTURES_X = 6, L_PICTURES_Y = 0x30,
    L_NUMBER_X = 0x28, L_NUMBER_Y = 3,
    L_INSTALLED_X = 0x68, L_INSTALLED_Y = 0xF,
    L_BATTLES_X = 0x5A, L_BATTLES_Y = 0x55,
    L_RATING_X = 0xC8, L_RATING_Y = 0x55,
};

#define WHITE 0xFFFFFFFFu
#define DARK 0xFF404040u /* the drawer's text colour: alpha kept, 0x404040 */

static void rect(int part, int x, int y, int u, int v, int w, int h)
{
    Picture *p = ui_part(part);
    if (p)
        picture_draw_rect(p, x, y, 0, u, v, w, h, BLEND_ALPHA, WHITE, 0, 0);
}

static void whole(int part, int x, int y, int blend)
{
    Picture *p = ui_part(part);
    if (p)
        picture_draw(p, x, y, 0, blend, WHITE, 0, 0);
}

/* The card's text style (FUN_08acd5a0: font 0, 6, 12 x 12, white). */
static TextStyle style(uint32_t color)
{
    return text_style(0, 6, 12, 12, 0, 0, color, 0);
}

int team_card_height(int type)
{
    Picture *p = ui_part(type == TEAM_CARD_MEMBERS ? PART_BG_SHORT : PART_BG_WIDE);
    return p ? picture_height(p) : 0x60;
}

/* The emblem (FUN_08ad2b54 makes a 32 x 32 index4 texture of +0x10). */
void team_card_draw_emblem(int team, int x, int y)
{
    team_card_draw_emblem_size(team, x, y, 32);
}

void team_card_draw_emblem_size(int team, int x, int y, int size)
{
    static Picture *pics[SAVE_TEAMS + NET_TEAMS];
    const uint8_t *e = savedata_team_emblem(team);
    if (team >= NET_TEAM(0) && team < NET_TEAM(NET_TEAMS)) /* Network Play's after the saved */
        team = SAVE_TEAMS + team - NET_TEAM(0);
    else if (team < 0 || team >= SAVE_TEAMS)
        return;
    if (!e)
        return;
    if (!pics[team])
        pics[team] = picture_from_pixels("team emblem", 4, 32, 32, e, e + 0x200);
    else
        picture_set_pixels(pics[team], e, e + 0x200);
    if (pics[team])
        picture_draw_ex(pics[team], x, y, 0, size, size, 0, 0, 32, 32, BLEND_ALPHA, WHITE, 0, 0, 0, 0);
}

/* FUN_08acc45c: the number in bf_num_l's digits, 10 x 11 each, right to left from
 * (+10); two digits. */
static void draw_number(int number, int x, int y)
{
    int dx = x + L_NUMBER_X + 10;
    for (int i = 0; i < 2; i++, number /= 10, dx -= 10)
        rect(PART_DIGITS, dx, y + L_NUMBER_Y, (number % 10) * 10, 0, 10, 0xB);
}

/* FUN_08acbd00 / FUN_08acbad8: the grid and the members' marks on their spots. */
static void draw_grid(int team, int x, int y)
{
    int gx = x + L_GRID_X, gy = y + L_GRID_Y;
    whole(PART_GRID, gx, gy, BLEND_ALPHA);
    whole(PART_GRID_FACE, gx, gy, BLEND_ALPHA);
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int spot = savedata_team_spot(team, m);
        if (savedata_team_member(team, m) < 0 || spot < 0 || spot >= 9)
            continue;
        rect(PART_MARKS + m, gx + 3 + (spot % 3) * 0xB, gy + 3 + (spot / 3) * 0xB, 0, 0, 6, 8);
    }
}

/* FUN_08acbf3c: the three member pictures, 32 x 32 on a dark square (colour 1 at
 * half alpha), 0x22 apart, each with its number (bf_cnnum, 9 x 9) at (+2, +2). */
static void draw_pictures(int team, int x, int y)
{
    int px = x + L_PICTURES_X, py = y + L_PICTURES_Y;
    for (int m = 0; m < TEAM_MEMBERS; m++, px += 0x22) {
        ui_fill(px, py, 0x20, 0x20, ui_game_color(1, 0x7F));
        int card = savedata_team_member(team, m);
        if (card >= 0)
            oke_card_draw_picture(card, px, py, 0x20, 0x20, WHITE);
        rect(PART_MEMBER_NUM, px + 2, py + 2, m * 9, 0, 9, 9);
    }
}

/* FUN_08accac4 / FUN_08acb8d4: "1 2 3" (bm_fnt) and the members' names. */
static void draw_member_names(int team, int x, int y)
{
    TextStyle st = style(DARK);
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int ry = y + L_MEMBERS_Y + m * 0xC;
        rect(PART_FONT, x + L_MEMBERS_X - 0xF, ry + 2, 0x36, m * 0xC + 4, 9, 10);
        int card = savedata_team_member(team, m);
        if (card < 0)
            continue;
        char name[32];
        oke_card_label(card, name, sizeof name);
        ui_text(name, &st, x + L_MEMBERS_X, ry, 1.0f);
    }
}

/* FUN_08acca10 / FUN_08acc628 and FUN_08accb78 / FUN_08accc14: "Battles No." and the
 * count ("%5d", 0 .. 99999), "Rating" and the rating ("%d", up to 99999999) with "P".
 * The numbers end at the label's place + 5 characters. */
static void draw_records(int team, int x, int y)
{
    TextStyle st = style(DARK);
    char n[16];
    bool story = battle_menu_is_story(); /* FUN_0889dc40 1: the battles alone, at (0xD7, 0x55) */
    int bx = x + (story ? 0xD7 : L_BATTLES_X), by = y + L_BATTLES_Y;
    rect(PART_FONT, bx - 0x31, by + 1, 2, 0xF, 0x2A, 0xC);
    int battles = savedata_team_word(team, 0x330);
    snprintf(n, sizeof n, "%5d", battles > 99999 ? 99999 : battles < 0 ? 0 : battles);
    int end = bx + st.half_adv * 5;
    ui_text(n, &st, end - ui_text_width(n, &st), by, 1.0f);
    rect(PART_FONT2, end, by, 0, 0, 0xD, 0xC);
    if (story)
        return;
    int rx = x + L_RATING_X, ry = y + L_RATING_Y;
    rect(PART_FONT, rx - 0x35, ry + 2, 2, 0x1C, 0x30, 0xC);
    int rating = savedata_team_word(team, 0x338);
    snprintf(n, sizeof n, "%d", rating > 99999999 ? 99999999 : rating < 0 ? 0 : rating);
    end = rx + st.half_adv * 5;
    ui_text(n, &st, end - ui_text_width(n, &st), ry, 1.0f);
    rect(PART_FONT2, end, ry, 0xF, 0, 0xE, 0xC);
}

int team_card_draw(int team, int number, int type, int x, int y, bool lit)
{
    /* FUN_08acb328: the background, palette 0 on a lit card (FUN_08b579a0) */
    Picture *bg = ui_part(type == TEAM_CARD_MEMBERS ? PART_BG_SHORT : PART_BG_WIDE);
    if (bg) {
        picture_set_palette(bg, lit ? 0 : 1);
        picture_draw(bg, x, y, 0, BLEND_ALPHA, WHITE, 0, 0);
        picture_set_palette(bg, -1);
    }
    if (number > 0) /* the arena's card with no team chosen has none (guess, FUN_08ad25cc) */
        draw_number(number, x, y);
    /* FUN_08acc45c: the two numbers after the player's teams (16, or Story Mode's
     * count) are the network teams': bf_neticon at (+0x28 + 0x16, +3 - 2) */
    if (number > savedata_teams_shown() && number <= savedata_teams_shown() + 2)
        whole(PART_NETICON, x + L_NUMBER_X + 0x16, y + L_NUMBER_Y - 2, BLEND_ALPHA);
    int h = team_card_height(type);
    if (team < 0 || savedata_team_status(team) == 0) /* the adapter's "empty" (0x64) */
        return h;
    int status = savedata_team_status(team);
    if (type != TEAM_CARD_MEMBERS) {
        if (status == 2 || status == 3) /* FUN_08acc82c: installed from another player */
            whole(PART_INSTALLED, x + L_INSTALLED_X, y + L_INSTALLED_Y, BLEND_ALPHA);
        draw_grid(team, x, y);
    }
    /* FUN_08acb724: the name, white */
    TextStyle white = style(WHITE), dark = style(DARK);
    char text[40];
    savedata_team_name(team, text, sizeof text);
    ui_text(text, &white, x + L_NAME_X, y + L_NAME_Y, 1.0f);
    /* FUN_08acc974 / FUN_08acb7fc: "OWNER" and the owner's name */
    rect(PART_FONT, x + L_OWNER_X - 0x26, y + L_OWNER_Y + 1, 1, 1, 0x21, 0xD);
    savedata_team_owner(team, text, sizeof text);
    ui_text(text, &dark, x + L_OWNER_X, y + L_OWNER_Y, 1.0f);
    draw_member_names(team, x, y);
    team_card_draw_emblem(team, x + L_EMBLEM_X, y + L_EMBLEM_Y);
    draw_pictures(team, x, y);
    if (type != TEAM_CARD_MEMBERS)
        draw_records(team, x, y);
    return h;
}

/* Type 8 (FUN_08acacb8, the Test Program's CBattleInfoWnd): bm_can00 in palette 1 for
 * the Enemy (side 0) and palette 0 for the Friend, the header bm_enemy (0x2EF) or
 * bm_friend (0x2EE) as a 0x60 x 0xD rect at the layout's (0x24, 2) (FUN_08acc8d0),
 * the grid with the marks, "1 2 3" and the names, and the pictures; no number, name,
 * owner, emblem or records. */
int team_card_draw_battle(int side, int x, int y)
{
    int team = BATTLE_TEAM(side);
    Picture *bg = ui_part(PART_BG_SHORT);
    if (bg) {
        picture_set_palette(bg, side == 0 ? 1 : 0);
        picture_draw(bg, x, y, 0, BLEND_ALPHA, WHITE, 0, 0);
        picture_set_palette(bg, -1);
    }
    rect(side == 0 ? 0x2EF : 0x2EE, x + 0x24, y + 2, 0, 0, 0x60, 0xD);
    draw_grid(team, x, y);
    draw_member_names(team, x, y);
    draw_pictures(team, x, y);
    return bg ? picture_height(bg) : 0x60;
}

void team_card_draw_replay(bool friend_side, const char *team, const char *const names[TEAM_CARD_REPLAY_MEMBERS],
                           const int spot[TEAM_CARD_REPLAY_MEMBERS], int x, int y)
{
    /* bm_can00 cut to 0xCC wide (its left part and its last 16 columns), as the PPSSPP
     * shot measures the panel; how the drawer narrows it isn't traced */
    Picture *bg = ui_part(PART_BG_SHORT);
    if (bg) {
        int pw = picture_width(bg), ph = picture_height(bg), w = TEAM_CARD_REPLAY_W;
        picture_set_palette(bg, friend_side ? 0 : 1);
        picture_draw_ex(bg, x, y, 0, w - 16, ph, 0, 0, w - 16, ph, BLEND_ALPHA, WHITE, 0, 0, 0, 0);
        picture_draw_ex(bg, x + w - 16, y, 0, 16, ph, pw - 16, 0, 16, ph, BLEND_ALPHA, WHITE, 0, 0, 0, 0);
        picture_set_palette(bg, -1);
    }
    TextStyle white = style(WHITE), dark = style(DARK);
    if (team && team[0])
        ui_text(team, &white, x + 0x2C, y + 0x11, 1.0f);
    int gx = x + 8, gy = y + 0x2F;
    whole(PART_GRID, gx, gy, BLEND_ALPHA);
    whole(PART_GRID_FACE, gx, gy, BLEND_ALPHA);
    for (int m = 0; m < TEAM_CARD_REPLAY_MEMBERS; m++) {
        int ry = y + 0x2D + m * 0xC;
        rect(PART_FONT, x + 0x38 - 0xF, ry + 2, 0x36, m * 0xC + 4, 9, 10);
        if (names[m] && names[m][0])
            ui_text(names[m], &dark, x + 0x38, ry, 1.0f);
        if (spot[m] >= 0 && spot[m] < 9)
            rect(PART_MARKS + m, gx + 3 + (spot[m] % 3) * 0xB, gy + 3 + (spot[m] / 3) * 0xB, 0, 0, 6, 8);
    }
}

/* CTeamFormationWnd (FUN_08abdb94, draw FUN_08abe480 / FUN_08abe5c8): the grid, its
 * frame (bf_fmlt at (-7, -7)), the members' marks (0x38 + m, 0x3B + m for the one
 * being set up, over bf_fmcur1 added). */
void team_formation_draw(int team, int slot, int moving_spot, int x, int y)
{
    whole(PART_GRID, x, y, BLEND_ALPHA);
    whole(PART_GRID_FACE, x, y, BLEND_ALPHA);
    whole(0xE9, x - 7, y - 7, BLEND_ALPHA);
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int spot = m == slot && moving_spot >= 0 ? moving_spot : savedata_team_spot(team, m);
        if (savedata_team_member(team, m) < 0 || spot < 0 || spot >= 9)
            continue;
        int sx = x + (spot % 3) * 0xB, sy = y + (spot / 3) * 0xB;
        if (m == slot)
            whole(0xEB, sx, sy, BLEND_ADD);
        whole(PART_MARKS + (m == slot ? 3 : 0) + m, sx + 3, sy + 3, BLEND_ALPHA);
    }
}

/* Select Team's list (FUN_08acfde8: x 0xBE, y 0x10, 0xE2 high), used by Team
 * Formation and the Battle Arena (CBattleArenaMngr builds it with the same call):
 * one column of team cards (type 2), the cursor (lc_cur, part 0xB6) on the one under
 * it, the scroll bar at the screen's right. */
static int g_list_owner; /* the port's mouse: the list's targets */

bool team_card_list_mouse_n(int *cursor, int count)
{
    int hit;
    if ((mouse_click(&g_list_owner, &hit) || mouse_hover(&g_list_owner, &hit)) && hit >= 0 && hit < count &&
        hit != *cursor) {
        *cursor = hit;
        return true;
    }
    return false;
}

bool team_card_list_mouse(int *cursor)
{
    return team_card_list_mouse_n(cursor, savedata_teams_shown()); /* Story Mode: its own */
}

void team_card_list_draw_teams(const int *teams, int count, int first_number, int cursor, int scroll, bool keys)
{
    /* the teams out of view (FUN_08aceeb4, list mode 2: picture 0x33, camera
     * (-0.85, -0.95, 0.65), viewport at x + 0x61E, FUN_08ad1948) */
    static const UiCardStack stack = {0x33, TEAM_LIST_X, 0xE2, TEAM_LIST_PITCH, TEAM_LIST_ROWS, -0.85f, -0.95f, 0.65f,
                                      0x61E};
    ui_card_stack_draw(&stack, count, scroll);
    for (int r = 0; r <= TEAM_LIST_ROWS; r++) {
        int t = scroll + r;
        if (t >= count)
            break;
        team_card_draw(teams ? teams[t] : t, first_number + t, TEAM_CARD_TOP, TEAM_LIST_X,
                       TEAM_LIST_Y + r * TEAM_LIST_PITCH, true);
        if (r < TEAM_LIST_ROWS) /* the port's mouse: the cards in view */
            mouse_target(&g_list_owner, t, TEAM_LIST_X - 1, TEAM_LIST_Y + r * TEAM_LIST_PITCH - 2, TEAM_CARD_W - 1,
                         TEAM_LIST_PITCH);
    }
    /* the cursor (FUN_088b3d78: the row's width - 1 at x - 1); its height is the row
     * pitch, 2 px above the card, as the owner's PPSSPP shot measures it (the card
     * picture is 0x70 high, taller than the row, so its height overlapped the next card) */
    ui_cursor_frame(&g_list_owner, keys, ui_part(0xB6), TEAM_LIST_X - 1,
                    TEAM_LIST_Y + (cursor - scroll) * TEAM_LIST_PITCH - 2, TEAM_CARD_W - 1, TEAM_LIST_PITCH, 6);
    ui_scroll_bar(0x1E0 - ui_scroll_bar_width(), 2, 0xE0, count, TEAM_LIST_ROWS, scroll);
}

void team_card_list_draw(int cursor, int scroll, bool keys)
{
    team_card_list_draw_teams(NULL, savedata_teams_shown(), 1, cursor, scroll, keys); /* FUN_08ac536c +0x850 */
}
