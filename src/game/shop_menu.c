/* See shop_menu.h and docs/screens.md. Hand-written from:
 *   CShopMngr: Initialize FUN_08a73798 (the title "Shop" on banner 5, the windows),
 *     the update FUN_08a74058 (the mode switch on +0x28, the money window refreshed
 *     every frame), the top menu FUN_08a73d78 (categories 0-7 but 6, Program Chip,
 *     shown when FUN_08918e1c finds something for sale and the menu limit word
 *     0x5F + category is on; CDesignString 0xB0 + category; help 0x118 + id), a
 *     category chosen FUN_08a74510 / FUN_08a72be8, the per-category modes
 *     FUN_08a72a8c..FUN_08a73208 (the help text: CHardString id + 0xB bodies, + 0x30
 *     CPUs, + 0x96 additional armour, + 0x4D weapons, + 0x8A options; the Other
 *     items' own descriptions), buying FUN_08a733ac and the message closed
 *     FUN_08a7287c;
 *   CShopSelectWnd: the lists FUN_08a75b14 with their fillers FUN_08a75360..
 *     FUN_08a75760 (stock 1, for sale; bodies by class) and price tables, the input
 *     FUN_08a75ca4 (8 rows, circle buys, cross leaves), the draw FUN_08a7604c;
 *   the Other items (0x08c8a570, 16 bytes each: name, description, type, value) and
 *     their effects FUN_08a721a8.
 * The game's shop only buys; nothing in it sells (FUN_0889d338, the only place money
 * goes down, is called from FUN_08a733ac alone). */
#include "shop_menu.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "lesson_guide.h"
#include "numeric.h"
#include "oke_menu.h"
#include "oke_parts.h"
#include "part_view.h"
#include "pad.h"
#include "sound.h"
#include "psp_shim.h"
#include "savedata.h"
#include "battle_menu.h"
#include "ui.h"

#define PART_BF_MENB5 0x0E
#define PART_BF_MENL5 0x0F
#define PART_BF_SWND5 0x9C
#define PART_VIEW_FRAME 0xD4 /* parts 0xD4-0xD8: the viewer's and the map window's frame */

/* splat addresses (Ghidra - 0x08804000) */
#define S_SHOP 0x004286D4u         /* "Shop" */
#define S_PURCHASED 0x004285D4u    /* bought notice (with %s for the name) */
#define S_NO_MONEY 0x004285E4u     /* not-enough-points message */
#define T_OTHER 0x00486570u        /* the Other items, 0x1F x 16 bytes */
#define T_BODY_CLASS 0x00410D80u   /* the body table's +0 word: the class 0-4 (FUN_089ee008) */
#define T_STAGE_NAMES 0x004812F8u  /* CPresetStage names, 0xAF */
#define T_STAGE_PART 0x00434FC4u   /* stage -> preview part (FUN_08aaf62c) */
#define LIMIT_SHOP 0x5F            /* CMenuLimitDataBase +0x17C (FUN_0895e7ac) */

#define CATEGORIES 8
#define CAT_CHIP 6  /* Program Chip: never offered */
#define CAT_OTHER 7
#define LIST_MAX 0x3D
#define ROWS 8
#define ROW_PITCH 16
#define SLIDE_TIME (1.0f / 12.0f) /* 0x3daaaaab in FUN_08a75ca4; the bar's +0x158; DAT_08bc60e0 */
#define LIST_X 2      /* CShopSelectWnd (FUN_08a75148 from FUN_08a73798): (2, the title's */
#define LIST_Y 0x18   /* bottom), 0xE0 x 0x8D (FUN_08a751fc) */
#define LIST_W 0xE0
#define LIST_H 0x8D
#define MAP_WND 0x8B  /* the map window (FUN_0882f920 / FUN_0882f940): 0x8B x 0x8B */
#define MAP_AREA 0x88 /* its picture is centred in 0x88 x 0x88 (FUN_0882fa04) */

/* The price tables FUN_08a75b14 picks, a word per item, by stock group. */
static const uint32_t k_price[CATEGORIES] = {
    0x00486760u, 0x004867F4u, 0x00486814u, 0x00486844u, 0x00486864u, 0x00486954u, 0, 0x00486980u,
};
/* The ids each list starts from (FUN_08a75440: CPUs from 0; additional armour,
 * weapons and options from 1, past "none"). */
static const uint8_t k_first[CATEGORIES] = {0, 0, 0, 1, 1, 1, 0, 0};
/* The category's hardware item (HwItem) for the viewer and the specs window: the
 * Shop passes the specs window 0, 1, 2, 3, 4 and 7 (FUN_08a74510 -> FUN_088dca40),
 * the modes FUN_088dce10 draws as bodies .. weapons and options; the Other items
 * get 9, which it draws nothing for, and the window is hidden. */
static const int8_t k_item[CATEGORIES] = {HWI_BODY, HWI_CPU, HWI_ARMOR, HWI_ADD_ARMOR, HWI_WEAPON1, HWI_OPTION1, -1, -1};
static const uint8_t k_count[CATEGORIES] = {OKE_BODIES, OKE_CPUS, OKE_ARMORS, OKE_ADD_ARMORS,
                                            OKE_WEAPONS, OKE_OPTIONS, 0x36, 0x1F};

typedef enum {
    MODE_TOP,     /* +0x28 == 0: the categories */
    MODE_LIST,    /* 1-8: a category's items */
    MODE_MESSAGE, /* +0x24 1 / 2: "Purchased ..." or not enough points */
} Mode;

static struct {
    Mode mode;
    UiMenu top;
    int cat; /* the category open, 0-7 */
    int ids[LIST_MAX], count, cursor, scroll;
    /* FUN_08a75ca4: the rows' slide after a scroll (+0x664, from +-16 to 0) and the
     * cursor bar's slide between rows (+0x29C, FUN_088b3f40), both over 1/12 s. */
    Tween list_slide, cursor_slide;
    /* The windows beside the list slide in from the right while fading in, over 1/12 s
     * (DAT_08bc60e0): the viewer from half its width when a part category opens
     * (FUN_08a74510 -> FUN_088de768), the map window from 0x45 each time it appears
     * (FUN_08a73208 -> FUN_0882f950). */
    Tween view_slide, view_fade, map_slide, map_fade;
    bool map_shown;
    float moved_t; /* +0x67C: seconds since the cursor last moved (0.25 s timer) */
    bool bought; /* the message is a purchase's (the list is rebuilt on closing it) */
    char message[100];
    bool done;
} g;

static const char *ptr_string(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static const char *nz(const char *s)
{
    return s ? s : "";
}

static const char *other_name(int i) { return ptr_string(T_OTHER + 16u * (uint32_t)i, 0); }   /* FUN_08a72150 */
static const char *other_text(int i) { return ptr_string(T_OTHER + 16u * (uint32_t)i, 1); }   /* FUN_08a7217c */
static int other_type(int i) { return (int)gamedata_word(T_OTHER + 16u * (uint32_t)i + 8u, 0xFFFFFFFFu); }
static int other_value(int i) { return (int)gamedata_word(T_OTHER + 16u * (uint32_t)i + 12u, 0); }

static int price(int cat, int id)
{
    return k_price[cat] ? (int)gamedata_word(k_price[cat] + 4u * (uint32_t)id, 0) : 0;
}

static const char *item_name(int cat, int id)
{
    switch (cat) {
    case 0: return oke_body_name(id);
    case 1: return oke_cpu_name(id);
    case 2: return oke_armor_name(id);
    case 3: return oke_add_armor_name(id);
    case 4: return oke_weapon_name(id);
    case 5: return oke_option_name(id);
    case CAT_OTHER: return other_name(id);
    default: return NULL;
    }
}

/* ---- the top menu ---- */

/* FUN_08918e1c: something in the group is for sale (stock 1). */
static bool on_sale(int cat)
{
    for (int id = 0; id < k_count[cat]; id++)
        if (savedata_stock(cat, id) == 1)
            return true;
    return false;
}

static bool category_shown(int cat)
{
    return cat != CAT_CHIP && on_sale(cat) && savedata_menu_limit(LIMIT_SHOP + cat) == 1;
}

/* FUN_08a73d78: the CTopMenuWnd on parts 0xE / 0xF / 0x85, below the title. Returns
 * the number of categories. */
static int build_top_menu(void)
{
    int keep = g.top.cursor;
    ui_menu_init(&g.top, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int cat = 0; cat < CATEGORIES; cat++)
        if (category_shown(cat)) {
            UiMenuItem *it =
                ui_menu_add(&g.top, design_string(0xB0 + cat, 1), cat + 1, 0x118 + cat + 1, PART_BF_MENB5, PART_BF_MENL5);
            if (it) /* FUN_0893b4a4: the lesson guide by FUN_0893c16c(6, cat) */
                it->guide = LIMIT_SHOP + cat + 1;
        }
    g.top.cursor = keep < g.top.count ? keep : g.top.count - 1;
    if (g.top.cursor < 0)
        g.top.cursor = 0;
    return g.top.count;
}

void shop_menu_open(void)
{
    memset(&g, 0, sizeof g);
    g.mode = MODE_TOP;
    if (build_top_menu() == 0) {
        SDL_Log("[shop] nothing for sale: the Shop closes");
        g.done = true;
        return;
    }
    ui_menu_open(&g.top);
    SDL_Log("[shop] Shop (CShopMngr): %d categories, %d Victory Points", g.top.count, savedata_money());
}

/* ---- a category's list ---- */

/* FUN_08a75b14 and its fillers: the items for sale; bodies class by class
 * (FUN_08a75360). */
static void build_list(void)
{
    g.count = 0;
    if (g.cat == 0) {
        for (int cls = 0; cls < 5; cls++)
            for (int b = 0; b < OKE_BODIES; b++)
                if ((int)gamedata_word(T_BODY_CLASS + 0x68u * (uint32_t)b, 0) == cls && savedata_stock(0, b) == 1)
                    g.ids[g.count++] = b;
        return;
    }
    for (int id = k_first[g.cat]; id < k_count[g.cat] && g.count < LIST_MAX; id++)
        if (savedata_stock(g.cat, id) == 1)
            g.ids[g.count++] = id;
}

static void open_list(int cat)
{
    g.cat = cat;
    g.cursor = g.scroll = 0;
    g.list_slide = g.cursor_slide = (Tween){0};
    g.map_shown = false;
    g.moved_t = 1.0f;
    build_list();
    if (k_item[cat] >= 0) {
        tween_start(&g.view_slide, (float)(PART_VIEW_SIZE / 2), 0.0f, SLIDE_TIME);
        tween_start(&g.view_fade, 0.0f, 1.0f, SLIDE_TIME);
    }
    g.mode = MODE_LIST;
    g.top.active = false;
    SDL_Log("[shop] %s: %d item(s) for sale", nz(design_string(0xB0 + cat, 1)), g.count);
}

/* FUN_08a73698: back to the categories, rebuilt. */
static void back_to_top(void)
{
    part_view_release(); /* FUN_08a72b44: the viewer cleared (FUN_088de8e0 0, FUN_088de6ec) */
    g.mode = MODE_TOP;
    if (build_top_menu() == 0) {
        g.done = true;
        return;
    }
    ui_menu_open(&g.top);
}

/* FUN_08a721a8: what an Other item does. */
void shop_apply_other(int id)
{
    int type = other_type(id), value = other_value(id);
    switch (type) {
    case 2: /* a map: CBattleFieldStateDataBase (FUN_0882f578) */
        savedata_set_map_state(value, 1);
        SDL_Log("[shop] map %d (%s) can now be chosen", value, nz(ptr_string(T_STAGE_NAMES, value)));
        break;
    case 3: /* a menu item switched on */
        if ((value >> 16) == 1) { /* OKE Configuration's (FUN_0895e424) */
            savedata_set_menu_limit(LIMIT_DESIGN + (value & 0xFFFF), 1);
        } else if ((value >> 16) == 7 && (value & 0xFFFF) != 7) { /* the System Menu's (FUN_0895e8d4) */
            savedata_set_menu_limit(LIMIT_SYSTEM + (value & 0xFFFF), 1);
        }
        SDL_Log("[shop] menu item 0x%X switched on", value);
        break;
    case 0: /* more OKE cards for Story Mode (+0x2B74, FUN_0889d640) */
        savedata_set_story_max_cards(savedata_story_max_cards() + value);
        SDL_Log("[shop] Story Mode OKE cards: %d", savedata_story_max_cards());
        break;
    case 1: /* more teams for Story Mode (+0x2B78, FUN_0889d6a8) */
        savedata_set_story_max_teams(savedata_story_max_teams() + value);
        SDL_Log("[shop] Story Mode teams: %d", savedata_story_max_teams());
        break;
    default:
        break;
    }
}

/* FUN_08a733ac */
static void buy(void)
{
    int id = g.ids[g.cursor], cost = price(g.cat, id);
    if (savedata_money() < cost) {
        snprintf(g.message, sizeof g.message, "%s", nz(gamedata_string(S_NO_MONEY)));
        g.bought = false;
        sound_se(SE_ERROR, 1.0f); /* not enough Victory Points: 0xF */
        SDL_Log("[shop] %s: %d needed, %d held", nz(item_name(g.cat, id)), cost, savedata_money());
    } else {
        savedata_spend_money(cost);
        savedata_set_stock(g.cat, id, 2);
        if (g.cat == CAT_OTHER)
            shop_apply_other(id);
        /* bought notice (with %s for the name): the name put in place of the %s. */
        const char *fmt = nz(gamedata_string(S_PURCHASED)), *at = strstr(fmt, "%s");
        if (at)
            snprintf(g.message, sizeof g.message, "%.*s%s%s", (int)(at - fmt), fmt, nz(item_name(g.cat, id)), at + 2);
        else
            snprintf(g.message, sizeof g.message, "%s", nz(item_name(g.cat, id)));
        g.bought = true;
        sound_se(SE_OK, 1.0f); /* purchased: 0xD */
        SDL_Log("[shop] bought %s for %d, %d left", nz(item_name(g.cat, id)), cost, savedata_money());
    }
    g.mode = MODE_MESSAGE;
}

/* The cursor bar's y in the window: where it is sliding, or its row's place. */
static float cursor_bar_y(void)
{
    if (g.cursor_slide.active)
        return tween_value(&g.cursor_slide);
    return (float)((g.cursor - g.scroll) * ROW_PITCH + 8);
}

static void update_list(void)
{
    if (g.count <= 0) {
        back_to_top();
        return;
    }
    /* FUN_08a75ca4: up and down with repeat, wrapping on a fresh press. A step past
     * the shown rows scrolls the list one row and slides the rows in from 16 px
     * away; a wrap places everything at once. */
    int old_cursor = g.cursor, old_scroll = g.scroll;
    float old_bar = cursor_bar_y();
    bool wrapped = false;
    if (pad_repeat(PSP_CTRL_UP)) {
        wrapped = g.cursor == 0 && pad_trigger(PSP_CTRL_UP);
        g.cursor = g.cursor > 0 ? g.cursor - 1 : wrapped ? g.count - 1 : 0;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        wrapped = g.cursor == g.count - 1 && pad_trigger(PSP_CTRL_DOWN);
        g.cursor = g.cursor < g.count - 1 ? g.cursor + 1 : wrapped ? 0 : g.cursor;
    }
    if (g.cursor != old_cursor) {
        sound_se(SE_CURSOR, 1.0f);
        g.moved_t = 0.0f;
    }
    if (g.cursor < g.scroll)
        g.scroll = g.cursor;
    if (g.cursor >= g.scroll + ROWS)
        g.scroll = g.cursor - ROWS + 1;
    if (wrapped) {
        g.list_slide = g.cursor_slide = (Tween){0};
    } else {
        if (g.scroll != old_scroll)
            tween_start(&g.list_slide, g.scroll > old_scroll ? 16.0f : -16.0f, 0.0f, SLIDE_TIME);
        if (g.cursor != old_cursor)
            tween_start(&g.cursor_slide, old_bar, (float)((g.cursor - g.scroll) * ROW_PITCH + 8), SLIDE_TIME);
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        buy();
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        back_to_top();
    }
}

/* FUN_08a7287c: circle or cross closes the message; after a purchase the list is
 * rebuilt, and an empty one goes back to the categories. */
static void update_message(void)
{
    if (!pad_pressed(PSP_CTRL_CIRCLE) && !pad_pressed(PSP_CTRL_CROSS))
        return;
    sound_se(SE_CANCEL, 1.0f);
    g.mode = MODE_LIST;
    if (!g.bought)
        return;
    build_list();
    if (g.count <= 0) {
        back_to_top();
        return;
    }
    if (g.cursor >= g.count)
        g.cursor = g.count - 1;
    if (g.scroll > 0 && g.scroll + ROWS > g.count)
        g.scroll = SDL_max(0, g.count - ROWS);
    g.list_slide = g.cursor_slide = (Tween){0};
}

static void update_top(void)
{
    if (!g.top.count)
        return;
    ui_menu_input(&g.top);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        open_list(ui_menu_id(&g.top) - 1);
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.done = true;
    }
}

int shop_menu_update(float dt)
{
    ui_menu_update(&g.top, dt);
    tween_step(&g.list_slide, dt);
    tween_step(&g.cursor_slide, dt);
    tween_step(&g.view_slide, dt);
    tween_step(&g.view_fade, dt);
    tween_step(&g.map_slide, dt);
    tween_step(&g.map_fade, dt);
    g.moved_t += dt;
    if (!g.done) {
        g.top.active = g.mode == MODE_TOP;
        switch (g.mode) {
        case MODE_TOP: update_top(); break;
        case MODE_LIST: update_list(); break;
        case MODE_MESSAGE: update_message(); break;
        }
    }
    /* The viewer follows the cursor (FUN_08a72cb4 .. FUN_08a73124: FUN_088de8e0 with
     * the category's kind and the item under the cursor). */
    if (!g.done && g.mode != MODE_TOP && g.count > 0 && k_item[g.cat] >= 0) {
        part_view_set(k_item[g.cat], g.ids[g.cursor], NULL);
        part_view_update(dt);
    }
    /* FUN_08a73208: the map window shows for a map and slides in whenever it was hidden. */
    bool map = !g.done && g.mode != MODE_TOP && g.count > 0 && g.cat == CAT_OTHER && other_type(g.ids[g.cursor]) == 2;
    if (map && !g.map_shown) {
        tween_start(&g.map_slide, 69.0f, 0.0f, SLIDE_TIME); /* 0x45 */
        tween_start(&g.map_fade, 0.0f, 1.0f, SLIDE_TIME);
    }
    g.map_shown = map;
    if (g.done) {
        part_view_release();
        SDL_Log("[shop] back to the Battle Mode menu, %d Victory Points", savedata_money());
        return 0;
    }
    return 1;
}

/* ---- drawing ---- */

static const TextStyle *dark(void)
{
    static TextStyle st;
    st = text_style(0, 6, 12, 12, 0, 4, 0xFF303030, 0);
    return &st;
}

/* CShopSelectWnd (FUN_08a74dc4, Create FUN_08a75148, draw FUN_08a7604c), a
 * CItemSelectList (FUN_08918900):
 *  - the frame bf_swnd5 (part 0x9C) with borders 0x1F, 0x12, 8, 8 (FUN_08ae2b28);
 *  - the cursor (+0x29C, FUN_088b3d78 with no picture, FUN_088b3cc0) a 0xD4 x 0xC bar
 *    at (8, 8 + 16 r), drawn into the stencil: the game's colour 8, dark grey;
 *  - each row's name in (0, 6, 12, 12) colour 8 outside the bar (+0x94) and colour 0,
 *    white, inside it (+0xB4); the price (+0x404, CDrawNumeric with 4 cells,
 *    FUN_088c3e6c) at (+0xA4, +8 + 16 r) with the unit P, the dark (blue) digits
 *    outside the bar and the white ones inside;
 *  - the scroll bar (+0xD4, FUN_088b28d0 at +0xE0, 0x8D high), from 9 rows.
 * The name's x: the code puts it 0x1E past a getter of the window this reading didn't
 * pin down; PPSSPP (the owner's shots, Body and Other) shows it 0xB past the window's
 * left edge, as on OKE Configuration's lists, so the port uses 0xB. Nothing in the
 * draw greys the items the player can't afford (PPSSPP at 0 P draws them all alike).
 * The list's scroll and the cursor's move slide over 1/12 s as in the game. */
static void draw_list(void)
{
    const int x = LIST_X, y = LIST_Y;
    ui_frame4(ui_part(PART_BF_SWND5), x, y, LIST_W, LIST_H, 0x1F, 0x12, 8, 8);
    TextStyle dark = text_style(0, 6, 12, 12, 0, 4, ui_game_color(8, 0xFF), 0);
    TextStyle white = text_style(0, 6, 12, 12, 0, 4, ui_game_color(0, 0xFF), 0);
    NumericStyle num = numeric_style(4, 0);
    /* The game draws rows -1 .. 8 moved by the scroll slide, the names and prices
     * dark, then again white through the stencil of the (sliding) cursor bar. The
     * port clips the rows to the rows' area (a guess: the game's clip rectangle
     * wasn't read) and uses a scissor on the bar for the stencil. */
    int shift = (int)lroundf(tween_value(&g.list_slide));
    int bar = (int)lroundf(cursor_bar_y());
    bool show_bar = g.mode != MODE_TOP;
    int clip_y0 = y + 8, clip_y1 = y + 8 + ROWS * ROW_PITCH - 4;
    sceGuScissor(x, clip_y0, LIST_W, clip_y1 - clip_y0);
    sceGuEnable(GU_SCISSOR_TEST);
    if (show_bar)
        ui_fill(x + 8, y + bar, 0xD4, 0xC, /* steady under a message (FUN_08a75800) */
                ui_cursor_bar(&g.cursor, g.mode == MODE_LIST, ui_game_color(8, 0xFF)));
    for (int pass = 0; pass < (show_bar ? 2 : 1); pass++) {
        if (pass == 1) {
            int y0 = SDL_max(y + bar, clip_y0), y1 = SDL_min(y + bar + 0xC, clip_y1);
            if (y1 <= y0)
                break;
            sceGuScissor(x + 8, y0, 0xD4, y1 - y0);
        }
        num.selected = pass == 1;
        for (int r = -1; r <= ROWS && g.scroll + r < g.count; r++) {
            int i = g.scroll + r;
            if (i < 0)
                continue;
            int id = g.ids[i], ry = y + 8 + r * ROW_PITCH + shift;
            ui_text(nz(item_name(g.cat, id)), pass ? &white : &dark, x + 0xB, ry, 1.0f);
            numeric_draw(&num, (float)price(g.cat, id), 0, NUM_UNIT_P, x + 0xA4, ry, 1.0f);
        }
    }
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    if (g.count > ROWS)
        ui_scroll_bar(x + LIST_W, y, LIST_H, g.count, ROWS, g.scroll);
}

/* FUN_089ed150 then FUN_089ed208: the blank card with only the body set that the
 * specs window reads a body's numbers from (FUN_088dceec): energy and output 100 %,
 * so the weight is the body's plus its full energy's (Hades: 11400 + 560 = 11960). */
static void blank_card(OkeDataBase *card, int body)
{
    memset(card, 0, sizeof *card);
    hw_set(card, HW_BODY, body);
    hw_set(card, 0x248, -1);
    hw_set(card, 0x24C, -1);
    hw_set(card, 0x288, 1);
    hw_set(card, HW_ENERGY, 100);
    hw_set(card, HW_OUTPUT, 100);
}

int shop_menu_body_weight(int body)
{
    OkeDataBase card;
    blank_card(&card, body);
    return body_weight(body) + oke_energy_weight(&card); /* as FUN_088dceec's cell 0x32 */
}

/* The windows beside the list (CShopMngr's Initialize FUN_08a73798):
 *  - a part: the viewer (+0xA30, CEquipmentViewerWnd at (0x1E0 - 0x80, 0x23), the
 *    part turning or the body, set per category FUN_08a72cb4 .. FUN_08a73124) and the
 *    specs window (+0x82C, FUN_088dcb90 at (-10, title + 0x8D) 500 x 0x3E, the same
 *    cells as OKE Configuration's lists, with no card: FUN_088dca40(0, mode));
 *  - a map (Other items 7 .. 0x1C, FUN_08a73208): the map window (+0xAB68,
 *    FUN_0882f79c: frame parts 0xD4-0xD8, 0x8B x 0x8B at (0x1E0 - 0x8B, 0x23)) with
 *    the map's picture (the table at 0x08bcf360, the same parts as the stage table
 *    0x08c38fc4) at its own size, centred in 0x88 x 0x88 (FUN_0882fa04). No name. */
static void draw_detail(void)
{
    if (g.count <= 0)
        return;
    int id = g.ids[g.cursor];
    if (g.cat == CAT_OTHER) {
        if (other_type(id) != 2)
            return;
        int x = 0x1E0 - MAP_WND + (int)lroundf(tween_value(&g.map_slide)), y = 0x23;
        float a = tween_value(&g.map_fade);
        if (!g.map_fade.active)
            a = 1.0f;
        ui_five_piece_alpha(PART_VIEW_FRAME, x, y, MAP_WND, MAP_WND, a);
        Picture *pv = ui_part((int)gamedata_word(T_STAGE_PART + 4u * (uint32_t)other_value(id), 0));
        if (pv)
            picture_draw(pv, x + (MAP_AREA - picture_width(pv)) / 2, y + (MAP_AREA - picture_height(pv)) / 2, 0,
                         BLEND_ALPHA, (uint32_t)(a * 255.0f) << 24 | 0xFFFFFF, 0, 0);
        return;
    }
    if (k_item[g.cat] < 0)
        return;
    /* The viewer's slide moves the frame and the model; the fade is drawn on the frame
     * only (whether the game's alpha reaches the 3D model wasn't read). */
    int vx = PART_VIEW_X + (int)lroundf(tween_value(&g.view_slide));
    float va = g.view_fade.active ? tween_value(&g.view_fade) : 1.0f;
    ui_five_piece_alpha(PART_VIEW_FRAME, vx, PART_VIEW_Y, PART_VIEW_SIZE, PART_VIEW_SIZE, va);
    OkeDataBase card;
    if (g.cat == 0) {
        /* FUN_08a75008: the body isn't drawn while the list is moving (up or down held
         * with room to move, or within 0.25 s of the last move, +0x67C / +0x688). */
        bool moving = g.mode == MODE_LIST &&
                      ((pad_held(PSP_CTRL_UP) && g.cursor > 0) ||
                       (pad_held(PSP_CTRL_DOWN) && g.cursor < g.count - 1));
        bool hide = moving || g.moved_t < 0.25f;
        /* The Shop's viewer is the design viewer's mode 5 (FUN_088de344(1) ->
         * FUN_088de5fc -> FUN_088fcab8(5)): framed as mode 4, but its card is a new
         * design of the body (FUN_088fcc14 -> FUN_089f3dd4), so the body shows the
         * default colours (dark and light grey), not the current card's. */
        memset(&card, 0, sizeof card);
        hw_new_design(&card, id);
        if (!hide)
            part_view_draw(vx, PART_VIEW_Y, &card);
    } else {
        part_view_draw(vx, PART_VIEW_Y, NULL);
    }
    sceGuEnable(GU_BLEND);
    blank_card(&card, g.cat == 0 ? id : 0);
    oke_parts_draw_specs(k_item[g.cat], id, &card, false, -1);
}

static void draw_message(void)
{
    const int w = 300, h = 44, x = (480 - w) / 2, y = 100;
    ui_frame(ui_part(PART_BF_SWND4), x, y, w, h, 8, 1.0f);
    ui_text(g.message, dark(), x + (w - ui_text_width(g.message, dark())) / 2, y + 16, 1.0f);
}

static const char *help_text(void)
{
    if (g.mode == MODE_TOP)
        return g.top.count ? design_string(g.top.item[g.top.cursor].help, 1) : NULL;
    if (g.count <= 0)
        return NULL;
    int id = g.ids[g.cursor];
    switch (g.cat) {
    case 0: return hard_string(0x0B + id);
    case 1: return hard_string(0x30 + id);
    case 3: return hard_string(0x96 + id);
    case 4: return hard_string(0x4D + id);
    case 5: return hard_string(0x8A + id);
    case CAT_OTHER: return other_text(id);
    default: return NULL; /* armour: FUN_08a72eac sets none */
    }
}

void shop_menu_draw(void)
{
    sceGuEnable(GU_BLEND);
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    else
        ui_fill(0, 0, 480, 272, 0xFF404040);
    /* The title bands (menu_title.c): Battle Mode's, then "Shop" (CShopMngr
     * FUN_08a73798) and, in a category, the category's menu text (FUN_08a74510), both
     * with colour 5, MTW_BG_COLOR_SHOP (bf_ttl5). */
    MenuTitle tt[MENU_TITLE_MAX];
    int tn = battle_menu_titles(tt, MENU_TITLE_MAX - 2);
    tt[tn++] = (MenuTitle){nz(gamedata_string(S_SHOP)), MTW_COLOR_SHOP};
    if (g.mode != MODE_TOP && g.top.count > 0)
        tt[tn++] = (MenuTitle){g.top.item[g.top.cursor].text, MTW_COLOR_SHOP};
    menu_title_guide(GUIDE_SCREEN_SHOP, 0); /* FUN_08a74058 */
    menu_title_draw(tt, tn);
    battle_menu_draw_vp(); /* CShopMngr +0x6E4, refreshed every frame (FUN_08a74058) */
    if (g.mode == MODE_TOP) {
        ui_menu_draw(&g.top);
    } else {
        draw_list();
        draw_detail();
        if (g.mode == MODE_MESSAGE)
            draw_message();
    }
    ui_help_draw(g.mode == MODE_MESSAGE ? NULL : help_text());
    sceGuEnable(GU_TEXTURE_2D);
}
