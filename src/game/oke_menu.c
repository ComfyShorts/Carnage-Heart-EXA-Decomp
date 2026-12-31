/* See oke_menu.h and docs/screens.md. Hand-written from:
 *   CDesignFlow FUN_088b94f0: the top menu's item starts a sub-flow (0 the card
 *     select, 1 CHardDesignFlow FUN_088f26c4, 2 CSoftDesignFlow FUN_08a7868c);
 *   CDesignMngr: constructor FUN_088bd918, setupTopMenu FUN_088b9c28 (items from
 *     DAT_08bfe348, text CDesignString id + 0x18, help id + 0x23, the menu-limit block
 *     FUN_0895e3c4 that Battle Mode fills with FUN_0895de04: Snapshot off; an
 *     installed card leaves only Notes, FUN_089eea58), the OKE Customization
 *     sub-menu FUN_088b9edc;
 *   COkeCard::drawHardware FUN_089e6324 for what the card window lists (oke_card.c);
 *   CHardDesignMngr: the mode switches FUN_088f301c / FUN_088f3248, the category
 *     menu FUN_088f6748 / FUN_088f7b00 built by FUN_088f9694 (CHardString 0xCF + item;
 *     on a blank card everything but Body disabled), the part lists of
 *     CEquipmentSelectWnd (FUN_088da8b8) and the confirms in oke_parts.c;
 *   CSoftDesignMngr: the chip grid, viewed only (chip names from PGCHIP's table at
 *     0x08c85100).
 * OKE Customization (oke_custom.c), Emblems (oke_emblem.c), Name OKE (the stand-in
 * keyboard osk.c), Notes (oke_notes.c) and Privacy Level (CSecretLevelWnd, here);
 * the card itself is COkeCard (oke_card.c); Snapshot (CDesignMngr mode 8, here). */
#include "oke_menu.h"
#include "lesson_guide.h"
#include "music.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_menu.h"
#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "oke_snapshot.h"
#include "numeric.h"
#include "oke_card.h"
#include "oke_custom.h"
#include "oke_emblem.h"
#include "oke_notes.h"
#include "oke_parts.h"
#include "oke_soft.h"
#include "oke_view.h"
#include "part_view.h"
#include "osk.h"
#include "mouse.h"
#include "pad.h"
#include "sound.h"
#include "psp_shim.h"
#include "savedata.h"
#include "ui.h"

#define PART_BF_MENB2 0x08
#define PART_BF_MENL2 0x09
#define PART_BF_SWND2 0x99
#define PART_BF_SWND5 0x9C
#define PART_OC_HDBG 0xC6
#define PART_OP_SVF_L 0x44 /* the gauge */
#define PART_BF_TWND2 0x9E /* the slider and colour windows */
#define PART_BF_CUR7 0xDD  /* the gauge's fill */

#define NAME_MAX_INPUT 12  /* FUN_08b2552c's limit for kind 1, the OKE name */
#define CARD_NAME_SIZE 0x1C /* COkeDataBase + 4 .. + 0x20 */

#define T_CHIP_NAME 0x00481100u /* PGCHIP's chip names, 0x36 pointers (0x08c85100) */
#define T_CHIP_KIND 0x00418BE4u /* PGCHIP's chip kinds, 0x36 bytes (0x08c1cbe4, FUN_089fd528) */

/* The top menu's items (DAT_08bfe348). */
enum {
    ITEM_SELECT_CARD = 0,
    ITEM_HARDWARE = 1,
    ITEM_SOFTWARE = 2,
    ITEM_CUSTOMIZE = 3,
    ITEM_EMBLEMS = 4,
    ITEM_SNAPSHOT = 5,
    ITEM_NAME = 6,
    ITEM_NOTES = 7,
    ITEM_PRIVACY = 8,
    ITEM_COUNT = 9,
};

typedef enum {
    MODE_TOP,
    MODE_CARDS,      /* Select OKE Card */
    MODE_COPY,       /* ... choosing where to copy */
    MODE_ASK,        /* Delete this design? / Copy OKE Card here? */
    MODE_HARDWARE,   /* CHardDesignMngr mode 1: the categories */
    MODE_PARTS,      /* modes 2-0xE: one category's parts */
    MODE_SOFTWARE,   /* CSoftDesignMngr: Software Setup (oke_soft.c) */
    MODE_SLIDER,     /* CHardDesignMngr modes 0x10 / 0x11: Energy Rate, Engine Output */
    MODE_NAME,       /* CDesignMngr mode 9: Name Input, the on-screen keyboard */
    MODE_PRIVACY,    /* mode 0xB: CSecretLevelWnd */
    MODE_NOTES,      /* mode 10: CCommentWnd (oke_notes.c) */
    MODE_CUSTOM,     /* modes 2-6: OKE Customization (oke_custom.c) */
    MODE_EMBLEM,     /* mode 7: CEmblemEditor (oke_emblem.c) */
    MODE_SNAPSHOT,   /* mode 8: the card picture's framing (FUN_088be640 / FUN_088bf2f8) */
} Mode;

typedef enum { ASK_DELETE, ASK_COPY } AskKind;

static struct {
    Mode mode;
    UiMenu top;
    int card_cursor;
    int copy_from;
    AskKind ask_kind;
    UiAsk ask;
    int hw_items[HWI_COUNT], hw_count, hw_cursor; /* the shown page's items */
    UiMenu hw_menu;  /* CTopMenuWndEx's page (FUN_08ad7cd4) */
    /* The info window's open (FUN_089f44e4, each time the Hardware menu, mode 1, is
     * entered): its x from +w/2 to its place and its alpha 0 -> 1 over 1/12 s. */
    Tween hw_info_slide, hw_info_fade;
    /* CEquipmentViewerWnd's open on each parts list (FUN_088f4bc4 -> FUN_088de768): from
     * half its width to the right, fading in, over 1/12 s (DAT_08bc60e0). */
    Tween part_view_slide, part_view_fade;
    /* The parts list's moves (FUN_088db208), each over 1/12 s: the rows from 16 px
     * away when it scrolls a row (+0x8B8), the cursor bar to its row (+0x374,
     * FUN_088b3f40), the scroll bar's thumb to its place (FUN_088b2a00 / FUN_088b2a30
     * -> FUN_088b2b7c -> FUN_088b3f40); a wrap places all of them at once. */
    Tween part_list_slide, part_cursor_slide, part_thumb_slide;
    int hw_page;     /* +0x84: 0 the parts, 1 the energy settings and options */
    int parts[PART_LIST_MAX], part_count, part_cursor, part_scroll;
    int part_state[PART_LIST_MAX]; /* +0x6CC's colours, as weight states */
    /* The Ammo Amount prompt (CEquipmentSelectWnd +0x294 = 1, its CNumListWnd at
     * +0x2A8 holding a CNumSupport): value, the range and the step */
    bool ammo_open;
    int ammo_value, ammo_min, ammo_max, ammo_step;
    int slider_item, slider_value, slider_keep; /* the tuning slider (CTuneWnd's +0xB4 / +0xB8) */
    int privacy;     /* CSecretLevelWnd +0xB0: 0 Public, 1 Private */
    OkeSnapCam snap; /* Snapshot's settings while it is open (+0x6ff4 / +0x7010 hold the menu's) */
    const char *message;
    bool closing;
} g;

static void hw_info_open(void);

static const char *dstr(int id)
{
    return design_string(id, 1);
}

/* The Yes / No of the questions: CBattleTestString 0x1F / 0x20, as Battle Mode's
 * other questions use. */
static const char *yes_no(int id)
{
    uint32_t p = gamedata_word(0x00466D50u + 4u * (uint32_t)id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static const char *nz(const char *s)
{
    return s ? s : "";
}

static int current(void)
{
    return savedata_current_card();
}

#define CARD_PRIVACY 0x20 /* COkeDataBase + 0x20: 0 public, 1 private */

static int32_t card_privacy(int card)
{
    int32_t v;
    memcpy(&v, savedata_card(card)->header + CARD_PRIVACY, 4);
    return v;
}

static bool installed(int card)
{
    int st = savedata_card_status(card);
    return st == 2 || st == 3;
}

/* ---- text styles ---- */

static const TextStyle *dark(void)
{
    static TextStyle st;
    st = text_style(0, 6, 12, 12, 0, 4, 0xFF303030, 0);
    return &st;
}

static const TextStyle *small(void)
{
    static TextStyle st;
    st = text_style(0, 5, 10, 10, 0, 4, 0xFF303030, 0);
    return &st;
}

/* ---- the top menu ---- */

/* setupTopMenu (FUN_088b9c28): the CTopMenuWnd on parts 8 / 9 / 0x85 (bf_menb2,
 * bf_menl2, bf_new00), placed as Team Formation's. Items whose menu-limit word is
 * off are left out: a new Battle Mode game (FUN_0895de04) drops item 5, Snapshot,
 * until the Shop sells it. */
static void build_top_menu(void)
{
    UiMenu old = g.top;
    ui_menu_init(&g.top, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    int card = current();
    for (int id = 0; id < ITEM_COUNT; id++) {
        if (!savedata_menu_limit(LIMIT_DESIGN + id)) /* FUN_0895e3c4 */
            continue;
        UiMenuItem *it = ui_menu_add(&g.top, dstr(id + 0x18), id, id + 0x23, PART_BF_MENB2, PART_BF_MENL2);
        if (it && installed(card) && id != ITEM_NOTES)
            it->disabled = true;
        if (it) /* FUN_0893aaa4: the lesson guide by FUN_0893c16c(1, id) */
            it->guide = LIMIT_DESIGN + id + 1;
        if (it) /* FUN_088bd3c8 */
            it->is_new = savedata_menu_limit(LIMIT_DESIGN + id) == 2;
    }
    ui_menu_keep(&g.top, &old);
}

void oke_menu_open(void)
{
    memset(&g, 0, sizeof g);
    oke_view_reset_turn(); /* not checked: when the game clears +0x18bf4 / +0x18bf8 */
    oke_snapshot_queue_blank(); /* port-only: pictures of cards made before the port took them */
    build_top_menu();
    g.mode = MODE_TOP;
    ui_menu_open(&g.top);
    char name[32];
    savedata_card_name(current(), name, sizeof name);
    SDL_Log("[oke] OKE Configuration (CDesignMngr), card %d \"%s\"", current() + 1, name);
}

/* ---- the hardware menu ---- */

static bool hw_item_enabled(int item)
{
    if (!savedata_card_used(current()))
        return item == HWI_BODY; /* FUN_088f9694: FUN_08ad8944 on the rest */
    return true;
}

/* Whether a category goes on the second page (FUN_088f9694 fills page 1 with Body, CPU,
 * Armor, Add. Armor and the body's weapons, page 2 with Energy, Output and options). */
static bool hw_on_page(int item, int page)
{
    return (item >= HWI_ENERGY) == (page == 1);
}

#define LIMIT_HARDWARE 0x13 /* the menu limits' group 2 (FUN_0893abf8) */

/* FUN_088f9694: a category is listed when its menu word is on and the body has it.
 * Story Mode starts with the CPU only and the lessons add the rest. */
static bool hw_item_listed(const OkeDataBase *card, int item)
{
    return hw_item_shown(card, item) && savedata_menu_limit(LIMIT_HARDWARE + item) != 0;
}

static int hw_page_count(int page)
{
    const OkeDataBase *card = savedata_card(current());
    int n = 0;
    for (int i = 0; i < HWI_COUNT; i++)
        n += hw_item_listed(card, i) && hw_on_page(i, page);
    return n;
}

/* The shown page's CTopMenuWnd, at (0, 0x18 + 4) as the top menu, on bf_menb2 /
 * bf_menl2, buttons the picture's height - 5 apart (FUN_08ad7cd4). */
static void build_hw_items(void)
{
    const OkeDataBase *card = savedata_card(current());
    if (g.hw_page == 1 && hw_page_count(1) == 0)
        g.hw_page = 0;
    g.hw_count = 0;
    for (int i = 0; i < HWI_COUNT; i++)
        if (hw_item_listed(card, i) && hw_on_page(i, g.hw_page))
            g.hw_items[g.hw_count++] = i;
    if (g.hw_cursor >= g.hw_count)
        g.hw_cursor = g.hw_count > 0 ? g.hw_count - 1 : 0;
    Tween fade = g.hw_menu.fade, slide = g.hw_menu.slide;
    bool active = g.hw_menu.active;
    float pulse = g.hw_menu.pulse_t;
    UiBreath breath = g.hw_menu.breath;
    ui_menu_init(&g.hw_menu, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int r = 0; r < g.hw_count; r++) {
        int item = g.hw_items[r];
        UiMenuItem *it = ui_menu_add(&g.hw_menu, hard_string(0xCF + item), item, 0, PART_BF_MENB2, PART_BF_MENL2);
        if (it && !hw_item_enabled(item))
            it->disabled = true;
        if (it) /* FUN_0893abf8: the lesson guide by FUN_0893c16c(2, item) */
            it->guide = LIMIT_HARDWARE + item + 1;
        if (it) /* FUN_088f52b0 */
            it->is_new = savedata_menu_limit(LIMIT_HARDWARE + item) == 2;
    }
    g.hw_menu.cursor = g.hw_cursor;
    g.hw_menu.fade = fade;
    g.hw_menu.slide = slide;
    g.hw_menu.active = active;
    g.hw_menu.pulse_t = pulse;
    g.hw_menu.breath = breath;
}

/* The page's items again, the cursor on the same one. */
static void refresh_hw_items(void)
{
    int item = g.hw_cursor < g.hw_count ? g.hw_items[g.hw_cursor] : -1;
    build_hw_items();
    for (int r = 0; r < g.hw_count; r++)
        if (g.hw_items[r] == item)
            g.hw_menu.cursor = g.hw_cursor = r;
}

/* FUN_088f6748: the Hardware menu, from the top menu or back from a list or a gauge.
 * A lesson's script hidden on it (key 0) plays each time: lesson 49 hides its last part
 * there while the Energy gauge is open. */
static void show_hardware(void)
{
    g.mode = MODE_HARDWARE;
    hw_info_open();
    refresh_hw_items();
    battle_menu_field(0x20, 0);
}

void oke_menu_refresh(void)
{
    build_top_menu();
    if (g.mode == MODE_HARDWARE)
        refresh_hw_items();
    if (g.mode == MODE_SOFTWARE)
        soft_refresh();
}

/* The help line of each category: CHardString 2 Body, 3 CPU, 0xF3 / 0xF4 armour,
 * 4 weapons, 0xED / 0xEE the energy settings, 6 options. */
static const char *hw_item_help(int item)
{
    switch (item) {
    case HWI_BODY: return hard_string(2);
    case HWI_CPU: return hard_string(3);
    case HWI_ARMOR: return hard_string(0xF3);
    case HWI_ADD_ARMOR: return hard_string(0xF4);
    case HWI_ENERGY: return hard_string(0xED);
    case HWI_OUTPUT: return hard_string(0xEE);
    default: return item >= HWI_OPTION1 ? hard_string(6) : hard_string(4);
    }
}

/* Rows shown: 8 fit the list's 0x8D (8 + 8 x 16 + the frame); the scroll bar shows
 * from 9 parts (FUN_088b28d0). PPSSPP shows 8 (the owner's screenshot); the port drew
 * a 9th over the specs window. */
#define PART_ROWS 8

static void open_parts(int item)
{
    const OkeDataBase *card = savedata_card(current());
    g.part_count = part_list(card, item, g.parts);
    bool used = savedata_card_used(current());
    for (int i = 0; i < g.part_count; i++) /* FUN_088dad64, once as the list is built */
        g.part_state[i] = part_weight_state(card, used, item, g.parts[i]);
    g.part_cursor = 0;
    int now = hw_item_part(card, item);
    for (int i = 0; i < g.part_count; i++)
        if (g.parts[i] == now)
            g.part_cursor = i;
    g.part_scroll = 0;
    if (g.part_cursor >= PART_ROWS)
        g.part_scroll = g.part_cursor - PART_ROWS + 1;
    g.part_list_slide = g.part_cursor_slide = g.part_thumb_slide = (Tween){0};
    g.ammo_open = false;
    g.mode = MODE_PARTS;
    tween_start(&g.part_view_slide, (float)(PART_VIEW_SIZE / 2), 0.0f, 1.0f / 12.0f);
    tween_start(&g.part_view_fade, 0.0f, 1.0f, 1.0f / 12.0f);
}

/* COkeCardSelectMngr's grid (oke_card.c, FUN_089eaa08). */
static OkeCardGrid g_grid;

/* ---- per-mode input ---- */

static void enter_item(int id)
{
    int card = current();
    switch (id) {
    case ITEM_SELECT_CARD: /* FUN_089e6ba8 */
        g.mode = MODE_CARDS;
        g.card_cursor = card;
        g_grid.count = savedata_cards_shown(); /* Story Mode: its own (FUN_089e7020) */
        oke_card_grid_set(&g_grid, card < g_grid.count ? card : 0);
        battle_menu_field(0x1F, 0); /* Story Mode: a lesson's script (FUN_089e76a8) */
        break;
    case ITEM_HARDWARE: /* CHardDesignFlow */
        g.hw_cursor = 0;
        g.hw_page = 0;
        build_hw_items();
        ui_menu_open(&g.hw_menu);
        show_hardware();
        break;
    case ITEM_SOFTWARE: /* CSoftDesignFlow; string 0x2E until the hardware is set */
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        soft_open(card);
        g.mode = MODE_SOFTWARE;
        music_design(); /* CSoftDesignFlow FUN_08a789fc: FUN_0888d9d4 */
        battle_menu_field(0x21, 0); /* FUN_08a7d210 */
        break;
    case ITEM_NAME: { /* mode 9, FUN_088bafa8 */
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        /* The keyboard starts from FUN_089eebc0: the card's name, or its body's. */
        char name[32];
        savedata_card_name(card, name, sizeof name);
        const char *start = name[0] ? name : nz(oke_body_name(hw_get(savedata_card(card), HW_BODY)));
        osk_open(gamedata_string(0x003DF1A4u) /* "Name Input", 0x08be31a4 */, start, NAME_MAX_INPUT);
        g.mode = MODE_NAME;
        break;
    }
    case ITEM_CUSTOMIZE: /* mode 2, FUN_088ba534 */
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        custom_open(card);
        g.mode = MODE_CUSTOM;
        battle_menu_field(0x1E, 4); /* FUN_088ba534 */
        break;
    case ITEM_EMBLEMS: /* mode 7, FUN_088bad64 */
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        emblem_open(card);
        g.mode = MODE_EMBLEM;
        battle_menu_field(0x22, 0); /* FUN_088bad64 */
        break;
    case ITEM_NOTES: /* mode 10, FUN_088bb110: view only on an installed card */
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        notes_open(card, installed(card));
        battle_menu_field(0x23, 0); /* FUN_088bb110 */
        g.mode = MODE_NOTES;
        break;
    case ITEM_SNAPSHOT: /* mode 8, FUN_088be640 (from FUN_088be9f0: only on a card in use) */
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        /* the viewer takes the card's own framing (+0x1EA0); the menu's turn is kept
         * apart and comes back on leaving, as +0x6ff4 holds it in the game */
        oke_snapcam_from_card(savedata_card(card), &g.snap);
        g.mode = MODE_SNAPSHOT;
        SDL_Log("[oke] card %d: Snapshot", card + 1);
        break;
    case ITEM_PRIVACY: /* mode 0xB, FUN_088bb318: starts on Private when card+0x20 is 1 */
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        g.privacy = card_privacy(card) == 1;
        g.mode = MODE_PRIVACY;
        break;
    default:
        if (!savedata_card_used(card)) {
            g.message = dstr(0x2E);
            return;
        }
        SDL_Log("[oke] \"%s\" isn't ported", nz(dstr(id + 0x18)));
        g.message = dstr(id + 0x18);
        return;
    }
    g.message = NULL;
}

/* Snapshot (FUN_088bf2f8): circle keeps the framing in the card and takes its picture
 * again (mode 0xC), cross leaves it as it was; square resets, triangle changes the
 * background grey; the stick turns, the d-pad moves, L / R zoom
 * (oke_snapcam_input). */
static void update_snapshot(void)
{
    int card = current();
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        OkeDataBase *rec = savedata_card_edit(card);
        if (rec)
            oke_snapcam_to_card(&g.snap, rec);
        sound_se(8, 1.0f);
        oke_snapshot_queue(card); /* mode 0xC, FUN_088bc698 -> FUN_08a775a0 */
        SDL_Log("[oke] card %d: Snapshot kept (turn %.3f %.3f, zoom %.1f, move %.1f %.1f %.1f, background %d)",
                card + 1, (double)g.snap.pitch, (double)g.snap.yaw, (double)g.snap.zoom, (double)g.snap.move[0],
                (double)g.snap.move[1], (double)g.snap.move[2], g.snap.back);
        g.mode = MODE_TOP;
        return;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MODE_TOP;
        return;
    }
    if (pad_pressed(PSP_CTRL_SQUARE)) { /* FUN_088fb0dc, background 1 */
        oke_snapcam_reset(&g.snap);
        sound_se(0x11, 1.0f);
        return;
    }
    if (pad_pressed(PSP_CTRL_TRIANGLE)) { /* FUN_08a773f4 */
        oke_snapcam_next_back(&g.snap);
        sound_se(0x11, 1.0f);
        return;
    }
    uint8_t lx, ly;
    pad_stick(&lx, &ly);
    uint32_t held = 0;
    static const uint32_t keys[] = {PSP_CTRL_UP, PSP_CTRL_DOWN, PSP_CTRL_LEFT, PSP_CTRL_RIGHT, PSP_CTRL_LTRIGGER,
                                    PSP_CTRL_RTRIGGER};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (pad_held(keys[i]))
            held |= keys[i];
    oke_snapcam_input(&g.snap, lx, ly, held);
    /* port: the mouse (docs/mod-features/mouse-menus.md): left drag turns, right drag
     * moves, the wheel zooms */
    static int last_x, last_y;
    static bool was_held;
    int mx = 0, my = 0, hit;
    bool left = mouse_held(&g.snap, false, &hit), right = !left && mouse_held(&g.snap, true, &hit);
    if ((left || right) && mouse_pos(&mx, &my)) {
        if (was_held) {
            int dx = mx - last_x, dy = my - last_y;
            if (left)
                oke_snapcam_mouse(&g.snap, dx, dy, 0, 0, 0);
            else
                oke_snapcam_mouse(&g.snap, 0, 0, dx, dy, 0);
        }
        last_x = mx;
        last_y = my;
    }
    was_held = left || right;
    int notches = mouse_wheel(&g.snap);
    if (notches)
        oke_snapcam_mouse(&g.snap, 0, 0, 0, 0, notches);
}

/* Snapshot's key guide: the CKeyGuideWnd at +0x58 ((1, 0xCE) on part 0xE0, style (0, 6,
 * 12, 12) white) with CDesignString 0x8A. */
static void draw_snapshot_guide(void)
{
    const char *s = dstr(0x8A);
    if (!s || !*s)
        return;
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(s, ui_part(0xE0), &st, 1, 0xCE, 1.0f);
}

static void update_top(void)
{
    if (ui_menu_input(&g.top))
        g.message = NULL;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        UiMenuItem *it = &g.top.item[g.top.cursor];
        if (it->disabled)
            g.message = dstr(0x6F);
        else {
            savedata_menu_seen(LIMIT_DESIGN + it->id); /* FUN_0893b800 */
            it->is_new = false;
            enter_item(it->id);
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.closing = true;
        part_view_release(); /* the viewer's models (FUN_088de8c4 -> FUN_088fa590) */
    }
}

static void move_card_cursor(void)
{
    g_grid.count = savedata_cards_shown();
    if (oke_card_grid_move(&g_grid))
        g.message = NULL;
    g.card_cursor = g_grid.cursor;
}

/* COkeCardSelectMngr's messages (FUN_088af824, the table at 0x08c7a6b0). */
static const char *card_msg(int id)
{
    uint32_t p = gamedata_word(0x004766B0u + 4u * (uint32_t)id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

/* The key guide (+0x308 at (1, 0xCE) on part 0xE0): in the grid (FUN_089ea1e4) 0x23
 * "Delete / Copy" on a used card, nothing (0x22) on an empty one; copying
 * (FUN_089e7fc8) 0x26 "Paste", nothing on an installed card. */
static void draw_card_guide(void)
{
    const OkeDataBase *card = savedata_card(g.card_cursor);
    int state = card ? (int)card->header[0] : 0, id;
    if (g.mode == MODE_COPY || (g.mode == MODE_ASK && g.ask_kind == ASK_COPY)) /* the question keeps them */
        id = state == 2 || state == 3 ? 0x22 : 0x26;
    else
        id = state ? 0x23 : 0x22;
    const char *s = card_msg(id);
    if (!s || !*s)
        return;
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(s, ui_part(0xE0), &st, 1, 0xCE, 1.0f);
}

/* Select OKE Card: circle makes the card current (an installed one can't be,
 * string 0x6F); square deletes, triangle copies (strings 0x63..0x68). */
static void update_cards(void)
{
    move_card_cursor();
    int c = g.card_cursor;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (installed(c)) {
            g.message = dstr(0x6F);
            return;
        }
        savedata_set_current_card(c);
        build_top_menu();
        g.mode = MODE_TOP;
        g.message = savedata_card_used(c) ? dstr(0x124) : dstr(0x125);
        SDL_Log("[oke] editing card %d", c + 1);
    } else if (pad_pressed(PSP_CTRL_SQUARE) && savedata_card_used(c)) {
        g.ask_kind = ASK_DELETE;
        ui_ask_open(&g.ask, dstr(0x66), yes_no(0x1F), yes_no(0x20), 1);
        g.mode = MODE_ASK;
    } else if (pad_pressed(PSP_CTRL_TRIANGLE) && savedata_card_used(c)) {
        g.copy_from = c;
        g.mode = MODE_COPY;
        g.message = NULL;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MODE_TOP;
        g.message = NULL;
    }
}

static void update_copy(void)
{
    move_card_cursor();
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (g.card_cursor == g.copy_from || installed(g.card_cursor)) {
            g.message = dstr(0x6F);
            return;
        }
        g.ask_kind = ASK_COPY;
        ui_ask_open(&g.ask, dstr(savedata_card_used(g.card_cursor) ? 0x68 : 0x67), yes_no(0x1F), yes_no(0x20), 1);
        g.mode = MODE_ASK;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MODE_CARDS;
        g.message = NULL;
    }
}

static void update_ask(float dt)
{
    int r = ui_ask_update(&g.ask, dt);
    if (r < 0)
        return;
    int c = g.card_cursor;
    if (r == 1 && g.ask_kind == ASK_DELETE) {
        savedata_card_clear(c);
        for (int t = 0; t < SAVE_TEAMS; t++) /* the card leaves the teams it was on */
            for (int m = 0; m < TEAM_MEMBERS; m++)
                if (savedata_team_status(t) && savedata_team_member(t, m) == c)
                    savedata_team_set_member(t, m, -1, -1);
        build_top_menu();
        SDL_Log("[oke] card %d deleted", c + 1);
    } else if (r == 1 && g.ask_kind == ASK_COPY) {
        savedata_card_copy(g.copy_from, c);
        SDL_Log("[oke] card %d copied to %d", g.copy_from + 1, c + 1);
    }
    g.mode = MODE_CARDS;
    g.message = NULL;
}

/* ---- Energy Rate / Engine Output (CHardDesignMngr modes 0x10 / 0x11) ----
 * The slider window (FUN_08adf134; input FUN_08adf454, draw FUN_08adf624) holds a
 * percentage from 50 to 150. Left / right step it by one, holding repeats, and a
 * fresh press past either end wraps. The mode's update (FUN_088f4018 / FUN_088f4170)
 * writes each change into the card at once (+0x29C / +0x2A0), so the weight and the
 * card window follow; circle keeps it, cross puts the value it opened with back. */
#define SLIDER_MIN 50
#define SLIDER_MAX 150

static int slider_field(int item)
{
    return item == HWI_ENERGY ? HW_ENERGY : HW_OUTPUT;
}

/* The port's mouse: where the slider's gauge was drawn (0 to SLIDER_MAX across). */
static int g_gauge_x, g_gauge_w;

static void open_slider(int item)
{
    const OkeDataBase *card = savedata_card(current());
    int v = hw_get(card, slider_field(item));
    if (v < SLIDER_MIN || v > SLIDER_MAX) /* FUN_08adf0f4 / FUN_08adf114 keep 50 then */
        v = SLIDER_MIN;
    g.slider_item = item;
    g.slider_value = g.slider_keep = v;
    g.mode = MODE_SLIDER;
    g.message = NULL;
}

static void update_slider(void)
{
    int old = g.slider_value, hit, mx, my;
    /* port: click or hold the left button on the gauge to set the value there
     * (docs/mod-features/mouse-menus.md) */
    if ((mouse_take(&g.slider_value, &hit) || mouse_held(&g.slider_value, false, &hit)) && mouse_pos(&mx, &my) &&
        g_gauge_w > 0) {
        g.slider_value = SDL_clamp((mx - g_gauge_x) * SLIDER_MAX / g_gauge_w, SLIDER_MIN, SLIDER_MAX);
    } else if (pad_repeat(PSP_CTRL_LEFT)) {
        if (g.slider_value > SLIDER_MIN)
            g.slider_value--;
        else if (pad_trigger(PSP_CTRL_LEFT))
            g.slider_value = SLIDER_MAX;
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        if (g.slider_value < SLIDER_MAX)
            g.slider_value++;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            g.slider_value = SLIDER_MIN;
    }
    if (g.slider_value != old)
        sound_se(0x10, 1.0f);
    bool done = false;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        done = true;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.slider_value = g.slider_keep;
        done = true;
    }
    OkeDataBase *card = savedata_card_edit(current());
    if (hw_get(card, slider_field(g.slider_item)) != g.slider_value)
        hw_set(card, slider_field(g.slider_item), g.slider_value);
    if (done) {
        SDL_Log("[oke] card %d: %s = %d%% (weight %d / %d)", current() + 1, nz(hard_string(0xCF + g.slider_item)),
                g.slider_value, oke_weight(card), oke_payload(card));
        show_hardware();
    }
}

/* Mode 9's update (FUN_088bc378): when the keyboard ends with OK, its text (up to
 * 0x19 bytes) becomes the card's name (COkeDataBase + 4, FUN_089ee9f0); either way
 * back to the top menu. */
static void update_name(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    if (r == OSK_OK) {
        OkeDataBase *card = savedata_card_edit(current());
        memset(card->header + 4, 0, CARD_NAME_SIZE);
        strncpy((char *)card->header + 4, osk_text(), CARD_NAME_SIZE - 1);
        SDL_Log("[oke] card %d named \"%s\"", current() + 1, osk_text());
        build_top_menu();
    }
    g.mode = MODE_TOP;
}

/* Mode 0xB. CSecretLevelWnd's input (FUN_08a6d45c): up / down move between the two
 * rows, held keys stop at the ends and a fresh press wraps; circle accepts, cross
 * leaves. The mode's update (FUN_088bc53c) then writes card+0x20 (FUN_089eeae8 /
 * FUN_089eeaf0): 1 for Private, 0 for Public. */
static void update_privacy(void)
{
    int old = g.privacy, hit;
    if (mouse_click(&g.privacy, &hit) || mouse_hover(&g.privacy, &hit)) { /* port: mouse */
        g.privacy = hit;
    } else if (pad_repeat(PSP_CTRL_UP) || pad_repeat(PSP_CTRL_DOWN)) {
        bool up = pad_repeat(PSP_CTRL_UP);
        int to = g.privacy + (up ? -1 : 1);
        if (to >= 0 && to <= 1)
            g.privacy = to;
        else if (pad_trigger(up ? PSP_CTRL_UP : PSP_CTRL_DOWN))
            g.privacy = to < 0 ? 1 : 0;
    }
    if (g.privacy != old)
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        OkeDataBase *card = savedata_card_edit(current());
        int32_t v = g.privacy != 0;
        memcpy(card->header + CARD_PRIVACY, &v, 4);
        SDL_Log("[oke] card %d: privacy %s", current() + 1, nz(dstr(0x61 + v)));
        g.mode = MODE_TOP;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MODE_TOP;
    }
}

/* CTopMenuWndEx's input: the page's up / down (FUN_08ad75ec), and right or left
 * (FUN_08ad8ad4) turning to the other page when both have buttons, the cursor kept
 * on its row or the new page's last. */
static void update_hardware(void)
{
    if (g.hw_count <= 0)
        build_hw_items();
    if (g.hw_count <= 0)
        return;
    g.hw_menu.cursor = g.hw_cursor;
    if (ui_menu_input(&g.hw_menu)) /* plays sound 9 */
        g.message = NULL;
    g.hw_cursor = g.hw_menu.cursor;
    if ((pad_pressed(PSP_CTRL_RIGHT) || pad_pressed(PSP_CTRL_LEFT)) && hw_page_count(0) > 0 &&
        hw_page_count(1) > 0) {
        g.hw_page ^= 1;
        build_hw_items();
        ui_menu_open(&g.hw_menu); /* FUN_08ad8ad4 opens the new page with FUN_08ad6f98 */
        sound_se(SE_CURSOR, 1.0f);
        g.message = NULL;
    }
    int item = g.hw_items[g.hw_cursor];
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (!hw_item_enabled(item)) {
            g.message = hard_string(0xF6); /* needs-a-body message */
            return;
        }
        savedata_menu_seen(LIMIT_HARDWARE + item); /* FUN_0893b974 */
        g.hw_menu.item[g.hw_cursor].is_new = false;
        if (item == HWI_ENERGY || item == HWI_OUTPUT) {
            open_slider(item);
            /* FUN_088f715c / FUN_088f744c: the tuning gauges' lesson scripts (keys 10 and
             * 11). Lesson 49 hides its next step on each, so it can't end without them. */
            battle_menu_field(0x20, item == HWI_ENERGY ? 10 : 11);
            return;
        }
        open_parts(item);
        g.message = NULL;
        /* FUN_088f6ac0 / FUN_088f6e14 / FUN_088f8c80: the CPU, armour and weapon lists'
         * lesson scripts (keys 2, 3, 4). */
        if (item == HWI_CPU)
            battle_menu_field(0x20, 2);
        else if (item == HWI_ARMOR)
            battle_menu_field(0x20, 3);
        else if (item >= HWI_WEAPON1 && item < HWI_WEAPON1 + 5)
            battle_menu_field(0x20, 4);
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MODE_TOP;
        g.message = NULL;
        /* FUN_088bb668: leaving Hardware on a card in use takes its picture (mode 0xC) */
        if (savedata_card_used(current()))
            oke_snapshot_queue(current());
    }
}


/* The weapon lists' circle (FUN_088db208): a weapon other than "None" opens the Ammo
 * Amount prompt instead of fitting it. Its CNumSupport (FUN_089e306c) runs from 0 to
 * the slot's capacity for the weapon's type (FUN_089eda88) in steps of 5 when the
 * capacity is 100 or more and a multiple of 10, else 1; the ends are moved onto the
 * step's grid from the starting value. */
static void open_ammo(int item, int id)
{
    const OkeDataBase *card = savedata_card(current());
    int slot = item - HWI_WEAPON1, cap = slot_capacity(card, slot, weapon_type(id));
    int v = weapon_prompt_ammo(card, slot, id);
    int step = cap > 99 && cap % 10 == 0 ? 5 : 1;
    if (cap > 0 && v >= 0 && v <= cap && step <= cap) {
        g.ammo_max = v + step * ((cap - v) / step);
        g.ammo_min = v + step * ((0 - v) / step); /* C division truncates, as the game's */
    } else { /* the game keeps its last CNumSupport then; the port clamps */
        step = 1;
        g.ammo_min = 0;
        g.ammo_max = cap > 0 ? cap : 0;
        v = SDL_clamp(v, g.ammo_min, g.ammo_max);
    }
    g.ammo_value = v;
    g.ammo_step = step;
    g.ammo_open = true;
}

/* CNumListWnd's number (CNumWnd input FUN_089e2590): up adds the step, down takes it
 * away (held keys repeat); past an end a held key stops and a fresh press wraps to the
 * other end (AddVal / SubVal FUN_089e33dc / FUN_089e34b0); sound 0x10 on a change.
 * Circle fits the weapon with that ammo (FUN_088f45c4), cross closes the prompt
 * (FUN_088da3c4). */
static void update_ammo(void)
{
    int old = g.ammo_value;
    bool up = pad_repeat(PSP_CTRL_UP), down = pad_repeat(PSP_CTRL_DOWN);
    if (up && !down) {
        g.ammo_value += g.ammo_step;
        if (g.ammo_value > g.ammo_max)
            g.ammo_value = pad_trigger(PSP_CTRL_UP) ? g.ammo_min : g.ammo_max;
    } else if (down && !up) {
        g.ammo_value -= g.ammo_step;
        if (g.ammo_value < g.ammo_min)
            g.ammo_value = pad_trigger(PSP_CTRL_DOWN) ? g.ammo_max : g.ammo_min;
    }
    if (g.ammo_value != old)
        sound_se(0x10, 1.0f);
    int item = g.hw_items[g.hw_cursor], id = g.parts[g.part_cursor];
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        int c = current(), slot = item - HWI_WEAPON1;
        OkeDataBase *card = savedata_card_edit(c);
        hw_equip(card, item, id);
        hw_set(card, HW_AMMO + 4 * slot, g.ammo_value);
        SDL_Log("[oke] card %d: %s = %s, %d rounds (weight %d / %d)", c + 1, nz(hard_string(0xCF + item)),
                nz(part_name(item, id)), g.ammo_value, oke_weight(card), oke_payload(card));
        g.ammo_open = false;
        build_top_menu();
        show_hardware();
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.ammo_open = false;
    }
}

/* The cursor bar's y in the list (from its top): where it is sliding, or its row's. */
static float part_bar_y(void)
{
    if (g.part_cursor_slide.active)
        return tween_value(&g.part_cursor_slide);
    return (float)((g.part_cursor - g.part_scroll) * 16 + 8);
}

static int part_list_h(void)
{
    OkePartsLayout l;
    oke_parts_layout(&l);
    return l.list[3];
}

static float part_thumb_y(void)
{
    if (g.part_thumb_slide.active)
        return tween_value(&g.part_thumb_slide);
    return (float)ui_scroll_thumb_y(part_list_h(), g.part_count, PART_ROWS, g.part_scroll);
}

static void update_parts(void)
{
    if (g.part_count <= 0) {
        show_hardware();
        return;
    }
    if (g.ammo_open) {
        update_ammo();
        return;
    }
    int old_cursor = g.part_cursor, old_scroll = g.part_scroll, hit;
    float old_bar = part_bar_y(), old_thumb = part_thumb_y();
    bool slide = true; /* FUN_088db208's bVar2: false after a wrap (and, port, the mouse) */
    if ((mouse_click(&g.part_cursor, &hit) || mouse_hover(&g.part_cursor, &hit)) && hit < g.part_count) {
        g.part_cursor = hit; /* port: mouse */
        slide = false;
    } else if (pad_repeat(PSP_CTRL_UP)) {
        slide = g.part_cursor > 0;
        g.part_cursor = g.part_cursor > 0 ? g.part_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? g.part_count - 1 : 0;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        slide = g.part_cursor < g.part_count - 1;
        g.part_cursor = g.part_cursor < g.part_count - 1 ? g.part_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.part_cursor;
    }
    if (g.part_cursor != old_cursor)
        sound_se(SE_CURSOR, 1.0f);
    if (g.part_cursor < g.part_scroll)
        g.part_scroll = g.part_cursor;
    if (g.part_cursor >= g.part_scroll + PART_ROWS)
        g.part_scroll = g.part_cursor - PART_ROWS + 1;
    if (!slide) {
        if (g.part_cursor != old_cursor)
            g.part_list_slide = g.part_cursor_slide = g.part_thumb_slide = (Tween){0};
    } else {
        if (g.part_scroll != old_scroll) {
            tween_start(&g.part_list_slide, g.part_scroll > old_scroll ? 16.0f : -16.0f, 0.0f, 1.0f / 12.0f);
            tween_start(&g.part_thumb_slide, old_thumb,
                        (float)ui_scroll_thumb_y(part_list_h(), g.part_count, PART_ROWS, g.part_scroll), 1.0f / 12.0f);
        }
        if (g.part_cursor != old_cursor)
            tween_start(&g.part_cursor_slide, old_bar, (float)((g.part_cursor - g.part_scroll) * 16 + 8), 1.0f / 12.0f);
    }
    int item = g.hw_items[g.hw_cursor], id = g.parts[g.part_cursor];
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        int c = current();
        if (item >= HWI_WEAPON1 && item < HWI_WEAPON1 + OKE_WEAPON_SLOTS && id > 0 && savedata_card_used(c)) {
            open_ammo(item, id);
            return;
        }
        OkeDataBase *card = savedata_card_edit(c);
        if (!savedata_card_used(c)) { /* a new design: the card becomes the player's */
            hw_new_design(card, id);
            card->header[0] = 1;
            SDL_Log("[oke] card %d: new design, body %d", c + 1, id);
        } else {
            hw_equip(card, item, id);
        }
        SDL_Log("[oke] card %d: %s = %s (weight %d / %d)", c + 1, nz(hard_string(0xCF + item)), nz(part_name(item, id)),
                oke_weight(card), oke_payload(card));
        build_top_menu();
        show_hardware();
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        show_hardware();
    }
}

void oke_menu_resume(void)
{
    if (g.mode == MODE_SOFTWARE)
        soft_resume();
}

int oke_menu_update(float dt)
{
    ui_menu_update(&g.top, dt);
    g.top.active = g.mode == MODE_TOP;
    ui_menu_update(&g.hw_menu, dt);
    g.hw_menu.active = g.mode == MODE_HARDWARE;
    tween_step(&g.hw_info_slide, dt);
    tween_step(&g.hw_info_fade, dt);
    tween_step(&g.part_view_slide, dt);
    tween_step(&g.part_view_fade, dt);
    tween_step(&g.part_list_slide, dt);
    tween_step(&g.part_cursor_slide, dt);
    tween_step(&g.part_thumb_slide, dt);
    /* Lesson 3's script tells the player the analog stick turns the camera here: the
     * design viewer's mode-1 update (FUN_088fd20c) turns the view every frame the
     * model is shown, whatever menu has the cursor. */
    if (g.mode != MODE_SOFTWARE && g.mode != MODE_NOTES && g.mode != MODE_EMBLEM && g.mode != MODE_SNAPSHOT)
        oke_view_input();
    int before = g.mode;
    switch (g.mode) {
    case MODE_TOP: update_top(); break;
    case MODE_CARDS: update_cards(); break;
    case MODE_COPY: update_copy(); break;
    case MODE_ASK: update_ask(dt); break;
    case MODE_HARDWARE: update_hardware(); break;
    case MODE_PARTS:
        update_parts();
        /* CEquipmentViewerWnd: the part under the cursor (SetMode FUN_088de8e0, called
         * by each list's cursor code) turns in its window */
        if (g.mode == MODE_PARTS && g.part_count > 0) {
            part_view_set(g.hw_items[g.hw_cursor], g.parts[g.part_cursor],
                          savedata_card_used(current()) ? savedata_card(current()) : NULL);
            part_view_update(dt);
        }
        break;
    case MODE_SOFTWARE: {
        int r = soft_update(dt);
        if (r == SOFT_TEST)
            return 2; /* Start Test Program: battle_menu runs the test, then oke_menu_resume */
        if (!r) {
            g.mode = MODE_TOP;
            build_top_menu();
            music_menu(); /* the flow behind it starts again with FUN_0888d2ac (FUN_088377e8) */
        }
        break;
    }
    case MODE_SLIDER: update_slider(); break;
    case MODE_NAME: update_name(); break;
    case MODE_PRIVACY: update_privacy(); break;
    case MODE_SNAPSHOT: update_snapshot(); break;
    case MODE_EMBLEM:
        if (!emblem_update(dt)) {
            g.mode = MODE_TOP;
            if (savedata_card_used(current())) /* FUN_088bc260: the picture (mode 0xC) */
                oke_snapshot_queue(current());
        }
        break;
    case MODE_CUSTOM:
        if (!custom_update(dt)) {
            g.mode = MODE_TOP;
            if (savedata_card_used(current())) /* FUN_088bf2f8: the picture (mode 0xC) */
                oke_snapshot_queue(current());
        }
        break;
    case MODE_NOTES:
        if (!notes_update(dt))
            g.mode = MODE_TOP;
        break;
    }
    /* FUN_088be348: a lesson's script hidden on this menu plays on coming back to it too
     * (lesson 4 hides one here while Software Setup is open) */
    if (g.mode == MODE_TOP && before != MODE_TOP)
        battle_menu_field(0x1E, 0);
    if (g.closing) {
        SDL_Log("[oke] back to the Battle Mode menu");
        return 0;
    }
    return 1;
}

/* ---- drawing ---- */

static void label_value(const char *label, const char *value, int x, int y, int vx, const TextStyle *vs)
{
    ui_text(nz(label), small(), x, y, 1.0f);
    ui_text(nz(value), vs ? vs : small(), vx, y, 1.0f);
}

/* CDesignMngr's draw (FUN_088bce14) puts the current card, a COkeCardNumber
 * (FUN_089e69f4 -> FUN_089e6a28), at (0x140, 0x6C) on every screen of OKE
 * Configuration: the COkeCard, its number (card + 1, FUN_088c4814) at (+3, +3) and
 * the privacy key (oc_key, card header +0x20) at (+0x5E, +3). The slide it comes in
 * with (+0x7130) isn't ported. */
#define CARD_X 0x140
#define CARD_Y 0x6C
static void draw_card(int number)
{
    int h = oke_card_draw_numbered(number, CARD_X, CARD_Y, false);
    oke_view_mouse_cover(CARD_X, CARD_Y, 0x9E, h); /* port: mouse */
}

/* CSecretLevelWnd's draw (FUN_08a6d6a0) on part 0x99 (bf_swnd2), opened beside the
 * top menu at x 0x8C, at the height of the cursor's row: CDesignString 0x61 / 0x62
 * at (+0xC, +6) a row of 0xC apart; behind them the card's value marked in colour 10
 * and the cursor (+0xB8) a breathing bar in colour 8, both 0x58 x 0xC at (8, 6 + row *
 * 0xC), the text white where the bar is (a stencil; a scissor here). */
static void draw_privacy(void)
{
    int x = 0x8C, y = g.top.y + g.top.cursor * g.top.pitch;
    ui_frame(ui_part(PART_BF_SWND2), x, y, 0x68, 0x24, 8, 1.0f);
    oke_view_mouse_cover(x, y, 0x68, 0x24); /* port: mouse */
    int bar = y + 6 + g.privacy * 0xC;
    ui_fill(x + 8, y + 6 + (card_privacy(current()) == 1) * 0xC, 0x58, 0xC, ui_game_color(10, 0xFF));
    ui_fill(x + 8, bar, 0x58, 0xC, ui_cursor_bar(&g.privacy, true, ui_game_color(8, 0xFF)));
    for (int i = 0; i < 2; i++) {
        ui_text(nz(dstr(0x61 + i)), dark(), x + 0xC, y + 6 + i * 0xC, 1.0f);
        mouse_target(&g.privacy, i, x + 8, y + 6 + i * 0xC, 0x58, 0xC); /* port: mouse */
    }
    TextStyle white = *dark();
    white.color = ui_game_color(0, 0xFF);
    sceGuScissor(x + 8, bar, 0x58, 0xC);
    sceGuEnable(GU_SCISSOR_TEST);
    ui_text(nz(dstr(0x61 + g.privacy)), &white, x + 0xC, bar, 1.0f);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
}

/* The slider (FUN_08adf624): its title, the gauge (op_svf_l's left end and body,
 * bf_cur7 filled to value / 150 of its width) and the value; beside it the numbers
 * the setting changes (FUN_08adff5c for the energy, FUN_08ae07a0 for the output). */
static void draw_slider(int x, int y)
{
    const OkeDataBase *card = savedata_card(current());
    Picture *frame = ui_part(PART_BF_TWND2);
    const int w = 214, h = frame ? picture_height(frame) : 44;
    ui_frame(frame, x, y, w, h, 8, 1.0f);
    oke_view_mouse_cover(x, y, w, h); /* port: mouse */
    /* the window's title is a literal of the class (0x08c40a18 / 0x08c40a24) */
    const char *title = gamedata_string(g.slider_item == HWI_ENERGY ? 0x0043CA18u : 0x0043CA24u);
    ui_text(nz(title), dark(), x + 0xC, y + 4, 1.0f);
    Picture *gauge = ui_part(PART_OP_SVF_L), *fill = ui_part(PART_BF_CUR7);
    if (gauge) {
        int gh = picture_height(gauge) < 0x57 ? picture_height(gauge) : 0x57;
        picture_draw_ex(gauge, x + 0x12, y + 0x17, 0, 0x10, 12, 0, gh > 12 ? 0 : 0, 0x10, gh, BLEND_ALPHA, 0xFFFFFFFF,
                        0, 0, 0, 0);
        picture_draw_ex(gauge, x + 0x22, y + 0x17, 0, 0xA6, 12, 0x10, 0, picture_width(gauge) - 0x10, gh, BLEND_ALPHA,
                        0xFFFFFFFF, 0, 0, 0, 0);
    } else {
        ui_fill(x + 0x12, y + 0x17, 0xB6, 12, 0xFF404040);
    }
    int fw = (fill ? picture_width(fill) : 0xA0) * g.slider_value / SLIDER_MAX;
    g_gauge_x = x + 0x1F; /* port: mouse */
    g_gauge_w = fill ? picture_width(fill) : 0xA0;
    mouse_target(&g.slider_value, 0, x + 0x12, y + 0x15, 0xB6, 16);
    if (fill)
        picture_draw_ex(fill, x + 0x1F, y + 0x19, 0, fw, picture_height(fill), 0, 0, fw, picture_height(fill),
                        BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    else
        ui_fill(x + 0x1F, y + 0x19, fw, 8, 0xFF20A0E0);
    char v[32];
    snprintf(v, sizeof v, "%d%%", g.slider_value);
    ui_text(v, dark(), x + w - 44, y + 4, 1.0f);
    /* the numbers it changes */
    /* the numbers window right under it (FUN_08adfd8c at y + bf_twnd2's height) */
    int ix = x, iy = y + h, lx = ix + 10, vx = ix + 0x46 + 40;
    ui_frame(ui_part(PART_BF_SWND4), ix, iy, w, 0x52, 8, 1.0f);
    oke_view_mouse_cover(ix, iy, w, 0x52); /* port: mouse */
    int body = hw_get(card, HW_BODY);
    if (g.slider_item == HWI_ENERGY) {
        int amount = oke_energy_amount(card);
        snprintf(v, sizeof v, "%d", hw_get(card, HW_ENERGY));
        label_value(hard_string(0xE0), v, lx, iy + 9, vx, NULL);
        snprintf(v, sizeof v, "%d", amount);
        label_value(hard_string(0xE2), v, lx, iy + 0x1B, vx, NULL);
        snprintf(v, sizeof v, "%d", oke_energy_weight(card));
        label_value(hard_string(0xE3), v, lx, iy + 0x2D, vx, NULL);
        snprintf(v, sizeof v, "%d", oke_heat_resist(card));
        label_value(hard_string(0xE1), v, lx, iy + 0x3F, vx, NULL);
    } else {
        snprintf(v, sizeof v, "%d", hw_get(card, HW_OUTPUT));
        label_value(hard_string(0xE4), v, lx, iy + 9, vx, NULL);
        snprintf(v, sizeof v, "%d", oke_payload(card));
        label_value(hard_string(0xE5), v, lx, iy + 0x1B, vx, NULL);
        snprintf(v, sizeof v, "%d", oke_consumption(card));
        label_value(hard_string(0xE6), v, lx, iy + 0x2D, vx, NULL);
    }
    (void)body;
}

/* ---- the parts list (CHardDesignMngr modes 2-0xE) ----
 * The game's three windows, placed as CHardDesignMngr's Initialize does (see
 * docs/DESIGN.md, "the parts list screen"): the list, the weight at the top right
 * and the specs along the bottom. The lessons' highlight boxes (op 0x29) point at them. */

void oke_parts_layout(OkePartsLayout *l)
{
    *l = (OkePartsLayout){
        .list = {2, 0x18, 0xA4, 0x8D},             /* FUN_088d91a0 (2, title band 0x18), FUN_088b28d0 */
        .weight = {0x1E0 - 0xBC, 2, 0xBC, 0x1E},   /* FUN_089f664c, FUN_089f66d4 / FUN_089f66dc */
        .specs = {-10, 0x18 + 0x8D, 500, 0x3E},    /* FUN_088dcd0c: below the list */
    };
}

/* A text cell's anchors in the specs window: the label at (+0x12 + 0x60 c, +4 + 0x1A r),
 * the number at (+0x12 + 0x60 c, +0x12 + 0x1A r) (FUN_088ddd18 / FUN_088de028). */
void oke_parts_cell(int row, int col, int *lx, int *ly, int *vx, int *vy)
{
    OkePartsLayout l;
    oke_parts_layout(&l);
    *lx = l.specs[0] + 0x12 + 0x60 * col;
    *ly = l.specs[1] + 4 + 0x1A * row;
    *vx = *lx;
    *vy = l.specs[1] + 0x12 + 0x1A * row;
}

/* FUN_08b168e0: the game's colour `index` (three bytes at 0x08c480d0) with `alpha`. */
static uint32_t game_color(int index, int alpha)
{
    uint32_t a = 0x004440D0u + 3u * (uint32_t)index;
    uint8_t b[3];
    for (int i = 0; i < 3; i++)
        b[i] = (uint8_t)(gamedata_word((a + (uint32_t)i) & ~3u, 0) >> (8 * ((a + (uint32_t)i) & 3)));
    return (uint32_t)alpha << 24 | (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 | b[0];
}

static const TextStyle *spec_label(void) /* +0x1CC: font 6, 12 x 12, 0xFF3F3F3F */
{
    static TextStyle st;
    st = text_style(0, 6, 12, 12, 0, 4, 0xFF3F3F3F, 0);
    return &st;
}

/* FUN_088ddd18: the label, and 14 px below it the number with its unit in the game's
 * number pictures (CDrawNumeric +0xBC: 5 digits; unit 0xC uses +0x12C: 3 digits and
 * 1 decimal). */
static void spec_number2(int row, int col, int label, int value, int second, int unit)
{
    int lx, ly, vx, vy;
    oke_parts_cell(row, col, &lx, &ly, &vx, &vy);
    ui_text(nz(dstr(label)), spec_label(), lx, ly, 1.0f);
    NumericStyle st = unit == 0xC ? numeric_style(3, 1) : numeric_style(5, 0);
    numeric_draw(&st, (float)value, second, unit, vx, vy, 1.0f);
}

static void spec_number(int row, int col, int label, int value, int unit)
{
    spec_number2(row, col, label, value, 0, unit);
}

/* FUN_088de028: a text value, 0xC further right, in 0xA08160. */
static void spec_text(int row, int col, int label, const char *value)
{
    int lx, ly, vx, vy;
    oke_parts_cell(row, col, &lx, &ly, &vx, &vy);
    TextStyle st = text_style(0, 6, 12, 12, 0, 4, 0xFFA08160, 0);
    ui_text(nz(dstr(label)), spec_label(), lx, ly, 1.0f);
    ui_text(nz(value), &st, vx + 0xC, vy, 1.0f);
}

/* CEquipmentIcon's draw (FUN_088d88a4): the plate (bf part 0x9F), then the part's
 * 16 x 16 cell of the icon sheet (bf part 7) at the same corner, in white. */
static void draw_part_icon_alpha(int item, int id, int x, int y, float alpha)
{
    int u, v;
    Picture *plate = ui_part(PART_ICON_PLATE), *sheet = ui_part(PART_ICON_SHEET);
    if (!part_icon(item, id, &u, &v) || !sheet)
        return;
    uint32_t colour = (uint32_t)(alpha * 255.0f + 0.5f) << 24 | 0xFFFFFF;
    if (plate)
        picture_draw(plate, x, y, 0, BLEND_ALPHA, colour, 0, 0);
    picture_draw_rect(sheet, x, y, 0, u, v, 16, 16, BLEND_ALPHA, colour, 0, 0);
}

static void draw_part_icon(int item, int id, int x, int y)
{
    draw_part_icon_alpha(item, id, x, y, 1.0f);
}

/* The specs window's cells by kind. `preview` is the card with the part on. `ammo` is
 * the Ammo Amount prompt's value while it is open (the window's mode 1, FUN_088dca38),
 * else -1. */
void oke_parts_draw_specs(int item, int id, const OkeDataBase *preview, bool used, int ammo)
{
    OkePartsLayout l;
    oke_parts_layout(&l);
    ui_five_piece(0xCF, l.specs[0], l.specs[1], l.specs[2], l.specs[3]);
    oke_view_mouse_cover(l.specs[0], l.specs[1], l.specs[2], l.specs[3]); /* port: mouse */
    /* the name (+0x1AC: font 7, 14 x 14): bodies and CPUs at +0x12 (FUN_088dd658),
     * the rest after their icon at (+0x12, +4), at +0x24 (FUN_088ddaac). "None"
     * (id 0) of the additional armour, weapons and options shows nothing. */
    if (id <= 0 && item != HWI_BODY && item != HWI_CPU && item != HWI_ARMOR)
        return;
    TextStyle name = text_style(0, 7, 14, 14, 0, 4, 0xFF3F3F3F, 0);
    bool icon = item != HWI_BODY && item != HWI_CPU;
    if (icon)
        draw_part_icon(item, id, l.specs[0] + 0x12, l.specs[1] + 4);
    ui_text(nz(part_name(item, id)), &name, l.specs[0] + (icon ? 0x24 : 0x12), l.specs[1] + 5, 1.0f);
    if (item == HWI_BODY) { /* FUN_088dceec, on a copy with the body on */
        spec_text(0, 2, 0x30, oke_body_type_name(body_type(id)));
        spec_number(0, 3, 0x31, body_durability(id), NUM_UNIT_P);
        spec_number(0, 4, 0x32, body_weight(id) + oke_energy_weight(preview), NUM_UNIT_KG);
        spec_number(1, 0, 0x33, oke_payload(preview), NUM_UNIT_KG);
        spec_number(1, 1, 0x34, body_weapons(id), NUM_UNIT_NONE);
        spec_number(1, 2, 0x35, body_energy(id), NUM_UNIT_GJ);
        /* the body's heat value (+0x10) scaled by FUN_089edfdc's 200 - on-board %:
         * Moonlight at 100 % shows 1700 as in PPSSPP (the owner's screenshot); the
         * scaling away from 100 % is a guess */
        spec_number(1, 3, 0x36, body_heat(id) * oke_heat_resist(preview) / 100, NUM_UNIT_P);
    } else if (item == HWI_CPU) { /* FUN_088dd15c */
        spec_number(1, 0, 0x37, cpu_memory(id), 6);
        spec_number(1, 1, 0x38, cpu_speed(id), 8);
        spec_number(1, 2, 0x39, cpu_weight(id), NUM_UNIT_KG);
    } else if (item == HWI_ARMOR) { /* FUN_088dd2c8: the weight only with a card */
        spec_number(1, 0, 0x42, armor_stat(id, 1), NUM_UNIT_P);
        spec_number(1, 1, 0x43, armor_stat(id, 2), NUM_UNIT_P);
        spec_number(1, 2, 0x44, armor_stat(id, 0), NUM_UNIT_KG);
        if (used)
            spec_number(1, 3, 0x45, armor_weight(preview, id), NUM_UNIT_KG);
    } else if (item == HWI_ADD_ARMOR) { /* FUN_088dd440 */
        if (id <= 0)
            return;
        spec_number(1, 0, 0x46, add_armor_rate(id), NUM_UNIT_KG);
        if (used)
            spec_number(1, 1, 0x47, add_armor_weight(preview, id), NUM_UNIT_KG);
    } else if (item >= HWI_WEAPON1 && item < HWI_WEAPON1 + OKE_WEAPON_SLOTS) { /* FUN_088dd7fc, mode 0 */
        if (id <= 0)
            return;
        int slot = item - HWI_WEAPON1, cap = slot_capacity(preview, slot, weapon_type(id));
        spec_text(0, 2, 0x3A, oke_category_name(weapon_category(id)));
        /* the power, then a mark and the shot count when it isn't 0 (FUN_088dd7fc passes
         * FUN_088561ac's count to FUN_088ddd18) */
        spec_number2(1, 0, 0x3B, weapon_power(id), weapon_shots(id), NUM_UNIT_P);
        spec_number(1, 1, 0x3C, weapon_launch_heat(id), NUM_UNIT_P);
        spec_number(1, 2, 0x3D, weapon_impact_heat(id), NUM_UNIT_P);
        if (used && ammo >= 0) { /* mode 1: Ammo Amount and its Weight */
            spec_number(1, 3, 0x3E, ammo, 10);
            spec_number(1, 4, 0x3F, weapon_weight(id, ammo), NUM_UNIT_KG);
        } else if (used) {
            spec_number(1, 3, 0x40, cap, 10);
            spec_number(1, 4, 0x41, weapon_weight(id, cap), NUM_UNIT_KG);
        }
    } else if (item >= HWI_OPTION1 && item < HWI_OPTION1 + OKE_OPTION_SLOTS) { /* FUN_088dd534 */
        if (id <= 0)
            return;
        spec_number(1, 0, 0x4F, option_stat(id), 0xB);
        spec_number(1, 1, 0x50, option_time(id) / 30, 0xC);
        spec_number(1, 2, 0x51, option_weight(id), NUM_UNIT_KG);
    }
}

/* The weight window (FUN_089f68a8, colours FUN_089f67a8): message 0x27, the weight
 * as it would be with the part, "/", the payload. */
static void draw_weight(const OkeDataBase *preview)
{
    OkePartsLayout l;
    oke_parts_layout(&l);
    int x = l.weight[0], y = l.weight[1];
    ui_five_piece(0xCA, x, y, l.weight[2], l.weight[3]);
    oke_view_mouse_cover(x, y, l.weight[2], l.weight[3]); /* port: mouse */
    uint32_t p = gamedata_word(0x004766B0u + 4u * 0x27u, 0); /* 0x08c7a6b0 (FUN_088af824) */
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    TextStyle st = text_style(0, 6, 12, 12, 0, 4, 0xFF3F3F3F, 0);
    ui_text(p ? nz(gamedata_string(p)) : "", &st, x + 6, y + 9, 1.0f);
    /* the weight (+0xE0, 5 digits at (0x2E, 8)): the white digits tinted green,
     * orange or red by the weight state, the dark ones in state 1 (FUN_089f67a8);
     * "/" at (0x2E + 0x36, 9); the payload (+0x150, at (0x6C, 8)); the unit kg alone
     * (+0x1C0, at (0xA0, 9)) */
    static const uint32_t tint[4] = {0xFF539C56, 0xFFFFFFFF, 0xFF0F84DF, 0xFF1717D4};
    int state = oke_weight_state(preview) & 3;
    NumericStyle w = numeric_style(5, 0);
    w.selected = state != 1;
    w.color = tint[state];
    numeric_draw(&w, (float)oke_weight(preview), 0, NUM_UNIT_NONE, x + 0x2E, y + 8, 1.0f);
    ui_text("/", &st, x + 0x2E + 0x36, y + 9, 1.0f);
    NumericStyle pay = numeric_style(5, 0);
    numeric_draw(&pay, (float)oke_payload(preview), 0, NUM_UNIT_NONE, x + 0x6C, y + 8, 1.0f);
    numeric_draw_unit(NUM_UNIT_KG, false, x + 0xA0, y + 9, 1.0f);
}

/* ---- the hardware menu's windows (CHardDesignMngr mode 1, FUN_088f6748) ---- */

/* CTopMenuWndEx's arrow (draw FUN_08ad8cd4, part 0x86): while the menu takes input,
 * pointing right on page 1 (source (16, 0, 16, 19) at (+0x88, +9)) and left on page 2
 * ((0, 0, 16, 19) at (+0x8C, +9)), at the menu's alpha. */
#define PART_HW_ARROW 0x86
static void draw_hw_arrow(void)
{
    Picture *p = ui_part(PART_HW_ARROW);
    if (!p || g.mode != MODE_HARDWARE || hw_page_count(0) <= 0 || hw_page_count(1) <= 0)
        return;
    uint32_t a = (uint32_t)(tween_value(&g.hw_menu.fade) * 255.0f) & 0xFF;
    int x = g.hw_menu.x, y = g.hw_menu.y;
    if (g.hw_page == 0)
        picture_draw_rect(p, x + 0x88, y + 9, 0, 0x10, 0, 0x10, 0x13, BLEND_ALPHA, a << 24 | 0xFFFFFF, 0, 0);
    else
        picture_draw_rect(p, x + 0x8C, y + 9, 0, 0, 0, 0x10, 0x13, BLEND_ALPHA, a << 24 | 0xFFFFFF, 0, 0);
}

/* The info window (class at 0x08c99fa8: Initialize FUN_089f42f8, Create FUN_089f4474,
 * draw FUN_089f46b4): a CStripeWnd of parts 0xCF-0xD3, 0xB4 wide, at x 300 and 3 px
 * below the weight window; its height by category (FUN_089f5ab0). It shows the part
 * the card has in the menu's category (FUN_089f41a8, only for a card in use) and is
 * hidden for an empty additional armour, weapon or option slot (FUN_089f45c4). */
#define HW_INFO_X 300
#define HW_INFO_W 0xB4
static float s_hw_info_alpha = 1.0f; /* the open's alpha while draw_hw_info runs */

/* FUN_089f44e4 (from the Hardware menu's entry, FUN_088f6748 both ways): the info
 * window slides in from half its width to the right and fades in, over 1/12 s
 * (DAT_08bc60e0) with alpha 0 -> 1 (DAT_08bc60d8 / dc), on the time-value ease. */
static void hw_info_open(void)
{
    tween_start(&g.hw_info_slide, HW_INFO_W / 2, 0.0f, 1.0f / 12.0f);
    tween_start(&g.hw_info_fade, 0.0f, 1.0f, 1.0f / 12.0f);
}
static int hw_info_height(int item)
{
    switch (item) {
    case HWI_BODY: return 0x9A;
    case HWI_CPU: return 0x5A;
    case HWI_ARMOR: return 0x6A;
    case HWI_ADD_ARMOR: return 0x4A;
    case HWI_ENERGY: return 0x6A;
    case HWI_OUTPUT: return 0x5A;
    default: return item >= HWI_OPTION1 ? 0x5A : 0x8A;
    }
}

static const TextStyle *hw_info_label(void) /* +0x1CC */
{
    static TextStyle st;
    st = text_style(0, 6, 12, 12, 0, 4, 0xFF3F3F3F, 0);
    return &st;
}

/* FUN_089f5758 (the title without an icon, at (+6, +10)) and FUN_089f5be8 (the part's
 * icon (FUN_088d88a4) at (+6, +10), the name at (+0x18, +10)); style +0x1AC. */
static void hw_info_title(const char *name, int icon_item, int id, int x, int y)
{
    TextStyle st = text_style(0, 7, 14, 14, 0, 4, 0xFF3F3F3F, 0);
    if (icon_item >= 0) {
        draw_part_icon_alpha(icon_item, id, x + 6, y + 10, s_hw_info_alpha);
        ui_text(nz(name), &st, x + 0x18, y + 10, s_hw_info_alpha);
    } else {
        ui_text(nz(name), &st, x + 6, y + 10, s_hw_info_alpha);
    }
}

/* FUN_089f58fc: row r's label at (+6, +0x22 + 16 r). */
static void hw_info_row_label(int row, int label, int x, int y)
{
    ui_text(nz(dstr(label)), hw_info_label(), x + 6, y + 0x22 + 0x10 * row, s_hw_info_alpha);
}

/* FUN_089f5e54: the label, and the number (FUN_088c4814: +0xBC, or +0x12C with 3
 * digits and a decimal for unit 0xC) at (+w * 11 / 20, +0x22 + 16 r). */
static void hw_info_number2(int row, int label, int value, int second, int unit, int x, int y)
{
    hw_info_row_label(row, label, x, y);
    NumericStyle st = unit == 0xC ? numeric_style(3, 1) : numeric_style(5, 0);
    numeric_draw(&st, (float)value, second, unit, x + HW_INFO_W * 11 / 20, y + 0x22 + 0x10 * row, s_hw_info_alpha);
}

static void hw_info_number(int row, int label, int value, int unit, int x, int y)
{
    hw_info_number2(row, label, value, 0, unit, x, y);
}

/* FUN_089f6050: a text value. With a label, the label and then the text in 0xA08160 at
 * (+w * 11 / 20 + offset); without, the text in the label's style at (+6). The callers
 * pass 0x32 - 6 x the text's length as the offset. */
static void hw_info_text(int row, int label, const char *text, int x, int y)
{
    int ry = y + 0x22 + 0x10 * row;
    if (label < 0) {
        ui_text(nz(text), hw_info_label(), x + 6, ry, s_hw_info_alpha);
        return;
    }
    hw_info_row_label(row, label, x, y);
    TextStyle st = text_style(0, 6, 12, 12, 0, 4, 0xFFA08160, 0);
    int off = 0x32 - 6 * (int)strlen(nz(text));
    ui_text(nz(text), &st, x + HW_INFO_W * 11 / 20 + off, ry, s_hw_info_alpha);
}

static void draw_hw_info(int item)
{
    const OkeDataBase *card = savedata_card(current());
    if (!savedata_card_used(current()))
        return;
    int id = hw_item_part(card, item);
    bool slot = item == HWI_ADD_ARMOR || (item >= HWI_WEAPON1 && item < HWI_WEAPON1 + OKE_WEAPON_SLOTS) ||
                (item >= HWI_OPTION1 && item < HWI_OPTION1 + OKE_OPTION_SLOTS);
    if (slot && id <= 0)
        return;
    OkePartsLayout l;
    oke_parts_layout(&l);
    int x = HW_INFO_X + (int)tween_value(&g.hw_info_slide), y = l.weight[1] + l.weight[3] + 3;
    s_hw_info_alpha = g.hw_info_fade.active ? tween_value(&g.hw_info_fade) : 1.0f;
    ui_five_piece_alpha(0xCF, x, y, HW_INFO_W, hw_info_height(item), s_hw_info_alpha);
    oke_view_mouse_cover(x, y, HW_INFO_W, hw_info_height(item)); /* port: mouse */
    switch (item) {
    case HWI_BODY: /* FUN_089f4850 */
        hw_info_title(oke_body_name(id), -1, id, x, y);
        hw_info_text(0, 0x30, oke_body_type_name(body_type(id)), x, y);
        hw_info_number(1, 0x31, body_durability(id), NUM_UNIT_P, x, y);
        hw_info_number(2, 0x32, body_weight(id) + oke_energy_weight(card), NUM_UNIT_KG, x, y);
        hw_info_number(3, 0x33, oke_payload(card), NUM_UNIT_KG, x, y);
        hw_info_number(4, 0x34, body_weapons(id), NUM_UNIT_NONE, x, y);
        hw_info_number(5, 0x35, body_energy(id), NUM_UNIT_GJ, x, y);
        /* FUN_089ed718; the port's value as the parts list's (draw_specs) */
        hw_info_number(6, 0x36, body_heat(id) * oke_heat_resist(card) / 100, NUM_UNIT_P, x, y);
        break;
    case HWI_CPU: /* FUN_089f4b64 */
        hw_info_title(oke_cpu_name(id), -1, id, x, y);
        hw_info_number(0, 0x37, cpu_memory(id), 6, x, y);
        hw_info_number(1, 0x38, cpu_speed(id), 8, x, y);
        hw_info_number(2, 0x39, cpu_weight(id), NUM_UNIT_KG, x, y);
        break;
    case HWI_ARMOR: /* FUN_089f4ce0 */
        hw_info_title(oke_armor_name(id), HWI_ARMOR, id, x, y);
        hw_info_number(0, 0x42, armor_stat(id, 1), NUM_UNIT_P, x, y);
        hw_info_number(1, 0x43, armor_stat(id, 2), NUM_UNIT_P, x, y);
        hw_info_number(2, 0x44, armor_stat(id, 0), NUM_UNIT_KG, x, y);
        hw_info_number(3, 0x45, armor_weight(card, id), NUM_UNIT_KG, x, y);
        break;
    case HWI_ADD_ARMOR: /* FUN_089f4e60 */
        hw_info_title(oke_add_armor_name(id), HWI_ADD_ARMOR, id, x, y);
        hw_info_number(0, 0x46, add_armor_rate(id), NUM_UNIT_KG, x, y);
        hw_info_number(1, 0x47, add_armor_weight(card, id), NUM_UNIT_KG, x, y);
        break;
    case HWI_ENERGY: /* FUN_089f52d4: the title is a literal of the class, "Energy" */
        hw_info_title(gamedata_string(0x004181FCu), -1, 0, x, y);
        hw_info_number(0, 0x48, hw_get(card, HW_ENERGY), 7, x, y);
        hw_info_number(1, 0x49, oke_energy_amount(card), NUM_UNIT_GJ, x, y);
        hw_info_number(2, 0x4A, oke_energy_weight(card), NUM_UNIT_KG, x, y);
        hw_info_number(3, 0x4B, oke_heat_resist(card), 7, x, y);
        break;
    case HWI_OUTPUT: /* FUN_089f5460: "Engine" */
        hw_info_title(gamedata_string(0x00418204u), -1, 0, x, y);
        hw_info_number(0, 0x4C, hw_get(card, HW_OUTPUT), 7, x, y);
        hw_info_number(1, 0x4D, oke_payload(card), NUM_UNIT_KG, x, y);
        hw_info_number(2, 0x4E, oke_consumption(card), 7, x, y);
        break;
    default:
        if (item >= HWI_OPTION1) { /* FUN_089f5598 */
            hw_info_title(oke_option_name(id), HWI_OPTION1, id, x, y);
            hw_info_number(0, 0x4F, option_stat(id), 0xB, x, y);
            hw_info_number(1, 0x50, option_time(id) / 30, 0xC, x, y);
            hw_info_number(2, 0x51, option_weight(id), NUM_UNIT_KG, x, y);
        } else { /* FUN_089f4fc8: a weapon slot */
            int slot_no = item - HWI_WEAPON1, ammo = hw_get(card, HW_AMMO + 4 * slot_no);
            hw_info_title(oke_weapon_name(id), HWI_WEAPON1, id, x, y);
            hw_info_text(0, -1, oke_category_name(weapon_category(id)), x, y);
            hw_info_number2(1, 0x3B, weapon_power(id), weapon_shots(id), NUM_UNIT_P, x, y);
            hw_info_number(2, 0x3C, weapon_launch_heat(id), NUM_UNIT_P, x, y);
            hw_info_number(3, 0x3D, weapon_impact_heat(id), NUM_UNIT_P, x, y);
            hw_info_number(4, 0x3E, ammo, 10, x, y);
            hw_info_number(5, 0x3F, weapon_weight(id, ammo), NUM_UNIT_KG, x, y);
        }
        break;
    }
}

/* CHardDesignMngr's key guide (+0x64, a CKeyGuideWnd at (1, 0xCE) on cm_btn_p of the
 * hard pictures, style (0, 6, 12, 12) white): the draw (FUN_088f9010) sets
 * CHardString 0xC2 "#aRotate Camera  #h#jChange Menu" while the menu takes input
 * and the OKE can be turned, 0xBF "#h#jChange Menu" when it can't (a new card),
 * and 0xC3 "#aRotate Camera" in the sliders and lists. Which test FUN_088fd15c makes
 * isn't checked: the port turns the OKE whenever the card is in use. */
static void draw_hw_guide(void)
{
    static Picture *sheet;
    if (!sheet)
        sheet = picture_load("parts/hard/cm_btn_p.gim");
    bool turn = savedata_card_used(current());
    const char *text;
    if (g.mode == MODE_HARDWARE)
        text = hard_string(turn ? 0xC2 : 0xBF);
    else
        text = turn ? hard_string(0xC3) : "";
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(text, sheet, &st, 1, 0xCE, 1.0f);
}

/* The list's scroll bar picture (CCtrlScrollBarListAni, part 0x42); its width is how
 * far right of the list the prompt opens when the bar is shown (FUN_088b29cc). */
#define PART_SCROLL_BAR 0x42
static int scroll_width(void)
{
    Picture *p = ui_part(PART_SCROLL_BAR);
    return p ? picture_width(p) : 0x10;
}

/* CCtrlScrollBarListAnim (Create FUN_088b28d0 at the list's +0xA4, as tall as the list;
 * shown from 9 parts; draw FUN_088b2f00): part 0x42's top half and bottom half make
 * the frame (as wide as the picture), a well in colour 8 at (+4, +4) (w - 0xB) x
 * (h - 0xB), and the thumb, a white bar (w - 0xD) wide at x + 5: (h - 0xD) x rows /
 * count high (at least 1), at y + 5 + (h - 0xD) x top / count, or at the bottom
 * (h - its height - 8) once the last row shows (FUN_088b2b7c). A one-row scroll
 * slides the thumb there in 1/12 s (FUN_088b3f40). */
static void draw_scroll_bar(int x, int y, int h)
{
    ui_scroll_bar_at(x, y, h, g.part_count, PART_ROWS, (int)lroundf(part_thumb_y()));
}

/* The Ammo Amount prompt, CNumListWnd (Create FUN_089e10e0 from FUN_088d91a0, layout
 * FUN_089e2b14, draw FUN_089e1c20) on bf_swnd2, at the list's right and the cursor's
 * row + 8 (FUN_088db208):
 *   - CDesignString 0x3E "Ammo Amount" in the list's style (0, 6, 12, 12, colour 8)
 *     at (+0x1C, number's y + (0x12 - 12) / 2);
 *   - the number (CNumWnd, FUN_089e2724) at (label width + 0x20, 0xD): sd_wind4 as a
 *     4 | stretched | 4 strip 0x12 high and digits x 10 + 0xC wide (FUN_089e283c),
 *     the digits from sd_num1's 10 x 11 cells from +6, leading zeros left out
 *     (FUN_089e2dac);
 *   - bf_cnt_u above it (y - 8) while the value can go up, bf_cnt_d below while it
 *     can go down, centred (FUN_089e1fac);
 *   - the unit, CUnitPicture 9 of sd_tani0 (0x08c40c60: Shl), at the number's right
 *     edge - 1 (FUN_089e1ea4);
 *   - the window 0x10 wider than that, 0x12 + 0x1B high. */
#define PART_SD_WIND4 0x53
#define PART_SD_TANI0 0x55
#define PART_SD_NUM1 0x5C
#define PART_CNT_UP 0xA3
#define PART_CNT_DOWN 0xA4
static int digit_count(int v)
{
    int n = 1;
    while ((v /= 10) != 0)
        n++;
    return n;
}

static void draw_ammo(int x, int y)
{
    TextStyle st = text_style(0, 6, 12, 12, 0, 4, game_color(8, 0xFF), 0);
    const char *label = nz(dstr(0x3E));
    int lw = ui_text_width(label, &st);
    int digits = digit_count(g.ammo_max), nw = digits * 10 + 0xC, nh = 0x12;
    int nx = lw + 0x20, ny = 0xD;
    uint32_t r = gamedata_available() ? gamedata_word(0x0043CC60u + 4u * 9u, 0) : 0x0B0C0C00u; /* 0x08c40c60 */
    int uu = (int)(r & 0xFF), uv = (int)(r >> 8 & 0xFF), uw = (int)(r >> 16 & 0xFF), uh = (int)(r >> 24);
    int w = nx + nw - 1 + uw + 0x10, h = nh + 0x1B;
    ui_frame(ui_part(PART_BF_SWND2), x, y, w, h, 8, 1.0f);
    oke_view_mouse_cover(x, y, w, h); /* port: mouse */
    ui_text(label, &st, x + 0x1C, y + ny + (nh - st.height) / 2, 1.0f);
    int bx = x + nx, by = y + ny;
    Picture *bg = ui_part(PART_SD_WIND4);
    if (bg) {
        picture_draw_ex(bg, bx, by, 0, 4, nh, 0, 0, 4, nh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        if (nw > 8)
            picture_draw_ex(bg, bx + 4, by, 0, nw - 8, nh, 4, 0, nw - 8 < 0x2B ? nw - 8 : 0x23, nh, BLEND_ALPHA,
                            0xFFFFFFFF, 0, 0, 0, 0);
        picture_draw_ex(bg, bx + nw - 4, by, 0, 4, nh, 0x27, 0, 4, nh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    } else {
        ui_fill(bx, by, nw, nh, 0xFF606060);
    }
    Picture *num = ui_part(PART_SD_NUM1);
    int dx = bx + 6, dy = by + (nh - 0xB) / 2;
    bool started = false;
    for (int i = digits - 1; i >= 0; i--) {
        int p = 1;
        for (int k = 0; k < i; k++)
            p *= 10;
        int dgt = g.ammo_value / p % 10;
        if (started || dgt > 0 || i == 0) {
            if (num)
                picture_draw_rect(num, dx, dy, 0, dgt * 10, 0, 10, 0xB, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
            started = true;
        }
        dx += 10;
    }
    Picture *unit = ui_part(PART_SD_TANI0);
    if (unit && uw > 0)
        picture_draw_rect(unit, bx + nw - 1, by + (nh - uh) / 2, 0, uu, uv, uw, uh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    int ax = bx + (nw - 0xB) / 2;
    if (g.ammo_value < g.ammo_max)
        ui_pic(ui_part(PART_CNT_UP), ax, by - 8, 1.0f, false);
    if (g.ammo_value > g.ammo_min)
        ui_pic(ui_part(PART_CNT_DOWN), ax, by + nh, 1.0f, false);
}

/* CEquipmentSelectWnd's list (draw FUN_088da750: FUN_088dc490 for bodies and CPUs,
 * FUN_088db7a4 with icons for the rest): the frame bf_swnd2, rows 16 px.
 *  - The cursor (+0x374, FUN_088b3b8c with no picture) is a 0x98 x 0xC bar in the
 *    game's colour 8 (3F3F3F) at (+8, +8 + 16 r), drawn first into the stencil.
 *  - Outside it (stencil GEQUAL 0): the part on the card marked by a 0x98 x 0xC bar
 *    in colour 10 (BFBFBF), and each name in its weight-state colour (+0x6CC,
 *    FUN_088da22c: green when the OKE would stay under 70% of its payload, dark grey
 *    to 100%, orange to 130%, red over).
 *  - Inside it (stencil LESS 0): the name in colour 0, white (+0x7C0, FUN_088da2c0).
 *  - Names at +0xB, or at +0x1E after the part's icon at (+0xB, +6 + 16 r) (none for
 *    id 0 of the additional armour, weapons and options).
 * The cursor slides from row to row in 1/12 s (FUN_088b3f40) and the rows slide in
 * from 16 px away when the list scrolls (FUN_088db208), so a name can be part white
 * (the port cuts it with a scissor on the bar where the game uses the stencil). */
static void draw_parts(void)
{
    OkePartsLayout l;
    oke_parts_layout(&l);
    int x = l.list[0], y = l.list[1];
    int item = g.hw_items[g.hw_cursor];
    const OkeDataBase *card = savedata_card(current());
    bool used = savedata_card_used(current());
    ui_frame(ui_part(PART_BF_SWND2), x, y, l.list[2], l.list[3], 8, 1.0f);
    oke_view_mouse_cover(x, y, l.list[2], l.list[3]); /* port: mouse */
    int now = used ? hw_item_part(card, item) : -1;
    bool icons = item != HWI_BODY && item != HWI_CPU;
    /* rows -1 .. 8 moved by the scroll slide, clipped to the rows' area (a guess, as
     * in the Shop); names in their colours, then white again through the bar */
    int shift = (int)lroundf(tween_value(&g.part_list_slide));
    int bar = (int)lroundf(part_bar_y());
    int clip_y0 = y + 6, clip_y1 = y + 8 + PART_ROWS * 16 - 2;
    sceGuScissor(x, clip_y0, l.list[2], clip_y1 - clip_y0);
    sceGuEnable(GU_SCISSOR_TEST);
    for (int r = -1; r <= PART_ROWS && g.part_scroll + r < g.part_count; r++) {
        int i = g.part_scroll + r;
        if (i < 0 || g.parts[i] != now || i == g.part_cursor)
            continue;
        ui_fill(x + 8, y + 8 + r * 16 + shift, 0x98, 0xC, game_color(10, 0xFF));
    }
    ui_fill(x + 8, y + bar, 0x98, 0xC, ui_cursor_bar(&g.part_cursor, true, game_color(8, 0xFF))); /* +0x374 */
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            int y0 = SDL_max(y + bar, clip_y0), y1 = SDL_min(y + bar + 0xC, clip_y1);
            if (y1 <= y0)
                break;
            sceGuScissor(x + 8, y0, 0x98, y1 - y0);
        }
        for (int r = -1; r <= PART_ROWS && g.part_scroll + r < g.part_count; r++) {
            int i = g.part_scroll + r;
            if (i < 0)
                continue;
            int ry = y + 8 + r * 16 + shift, id = g.parts[i];
            TextStyle st = *dark();
            st.color = pass ? game_color(0, 0xFF) : part_state_color(g.part_state[i]);
            int u, v;
            bool icon = icons && part_icon(item, id, &u, &v);
            ui_text(nz(part_name(item, id)), &st, x + (icon ? 0x1E : 0xB), ry, 1.0f);
            if (icon && pass == 0)
                draw_part_icon(item, id, x + 0xB, ry - 2);
        }
    }
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    for (int r = 0; r < PART_ROWS && g.part_scroll + r < g.part_count && !g.ammo_open; r++)
        mouse_target(&g.part_cursor, g.part_scroll + r, x + 8, y + 8 + r * 16 - 2, 0x98, 16); /* port: mouse */
    if (g.part_count > PART_ROWS)
        draw_scroll_bar(x + l.list[2], y, l.list[3]);
    if (g.part_count <= 0)
        return;
    int id = g.parts[g.part_cursor];
    OkeDataBase preview = *card;
    if (!used)
        hw_new_design(&preview, id);
    else
        hw_equip(&preview, item, id);
    if (g.ammo_open) /* GetTemporary's mode 1 (FUN_088dad64): the prompt's ammo */
        hw_set(&preview, HW_AMMO + 4 * (item - HWI_WEAPON1), g.ammo_value);
    draw_weight(&preview);
    oke_parts_draw_specs(item, id, &preview, used, g.ammo_open ? g.ammo_value : -1);
    /* CEquipmentViewerWnd (FUN_088de520 at (0x1E0 - 0x80, 0x23), frame parts 0xD4-0xD8
     * from FUN_088de444) and the part turning inside it (part_view.c) */
    /* its open slide moves the frame and the model; the fade is drawn on the frame only
     * (whether the game's alpha reaches the 3D model wasn't read), as in the Shop */
    int vx = PART_VIEW_X + (int)lroundf(tween_value(&g.part_view_slide));
    float va = g.part_view_fade.active ? tween_value(&g.part_view_fade) : 1.0f;
    ui_five_piece_alpha(0xD4, vx, PART_VIEW_Y, PART_VIEW_SIZE, PART_VIEW_SIZE, va);
    oke_view_mouse_cover(PART_VIEW_X, PART_VIEW_Y, PART_VIEW_SIZE, PART_VIEW_SIZE); /* port: mouse */
    part_view_draw(vx, PART_VIEW_Y, used ? card : NULL);
    sceGuEnable(GU_BLEND);
    if (g.ammo_open)
        draw_ammo(x + l.list[2] + (g.part_count > PART_ROWS ? scroll_width() : 0),
                  y + 8 + (g.part_cursor - g.part_scroll) * 16);
}

static const char *help_text(void)
{
    if (g.message)
        return g.message;
    switch (g.mode) {
    case MODE_TOP: return dstr(g.top.item[g.top.cursor].help);
    case MODE_ASK: /* the question leaves the mode's help (PPSSPP shows copying's) */
        return card_msg(g.ask_kind == ASK_COPY ? 0x1E : 0x1D);
    case MODE_CARDS: return card_msg(0x1D);  /* FUN_089ea1e4 */
    case MODE_COPY: return card_msg(0x1E); /* FUN_089e7fc8 */
    case MODE_HARDWARE: return g.hw_count ? hw_item_help(g.hw_items[g.hw_cursor]) : NULL;
    case MODE_PARTS:
        return g.part_count ? part_help(g.hw_items[g.hw_cursor], g.parts[g.part_cursor]) : NULL;
    case MODE_SOFTWARE: return soft_help();
    case MODE_SLIDER: return hw_item_help(g.slider_item);
    case MODE_PRIVACY: return dstr(0x2B);
    case MODE_NOTES: return notes_help();
    case MODE_CUSTOM: return custom_help();
    case MODE_EMBLEM: return emblem_help();
    case MODE_SNAPSHOT: return dstr(0x23 + ITEM_SNAPSHOT); /* the item's help stays (not checked) */
    default: return NULL;
    }
}

/* CHardDesignMngr's title, a literal of the class (s_Hardware_08beb94c). */
static const char *hard_title(void)
{
    return gamedata_string(0x003E794Cu);
}

/* The title bands (menu_title.c): Battle Mode's (battle_menu_titles), then what
 * OKE Configuration pushes, all with colour 2 (MTW_BG_COLOR_OKE_D, bf_ttl2, the blue
 * band with the gear):
 *   CDesignMngr's top menu (mode 1, FUN_088be348): "OKE Configuration" (0xC6);
 *   Select OKE Card (COkeCard FUN_089e76a8): CDesignString 0x18;
 *   OKE Customization (mode 2, FUN_088ba534), Emblems (mode 7, FUN_088bad64) and
 *     Notes (mode 10, FUN_088bb110): the top menu item's text; Name OKE (9) and
 *     Privacy Level (0xB) push nothing;
 *   CHardDesignMngr: "Hardware" (FUN_088f6748), then a category's list or slider the
 *     category's text (FUN_088f6ac0 and the others: FUN_08ad8358 of the menu);
 *   Software Setup: oke_soft.c's own (soft_titles). */
static void draw_title(void)
{
    MenuTitle t[MENU_TITLE_MAX];
    int n = battle_menu_titles(t, MENU_TITLE_MAX);
    if (n < MENU_TITLE_MAX)
        t[n++] = (MenuTitle){nz(dstr(0xC6)), MTW_COLOR_OKE_DESIGN};
    const char *sub[2] = {NULL, NULL};
    switch (g.mode) {
    case MODE_CARDS: case MODE_COPY: case MODE_ASK: sub[0] = dstr(0x18); break;
    case MODE_CUSTOM: sub[0] = dstr(0x18 + ITEM_CUSTOMIZE); break;
    case MODE_EMBLEM: sub[0] = dstr(0x18 + ITEM_EMBLEMS); break;
    case MODE_SNAPSHOT: sub[0] = dstr(0x18 + ITEM_SNAPSHOT); break; /* FUN_0895ef54(.., 2, 1) */
    case MODE_NOTES:
        if (notes_title_hidden()) /* a keyboard hides CDesignMngr's window */
            return;
        sub[0] = dstr(0x18 + ITEM_NOTES);
        sub[1] = notes_title();
        break;
    case MODE_HARDWARE: sub[0] = hard_title(); break;
    case MODE_PARTS:
        sub[0] = hard_title();
        sub[1] = g.hw_count ? hard_string(0xCF + g.hw_items[g.hw_cursor]) : NULL;
        break;
    case MODE_SLIDER:
        sub[0] = hard_title();
        sub[1] = hard_string(0xCF + g.slider_item);
        break;
    case MODE_SOFTWARE: n += soft_titles(t + n, MENU_TITLE_MAX - n); break;
    default: break;
    }
    for (int i = 0; i < 2 && sub[i] && n < MENU_TITLE_MAX; i++)
        t[n++] = (MenuTitle){sub[i], MTW_COLOR_OKE_DESIGN};
    /* The lesson guide's "go back" mark: each manager sets its own screen every frame
     * (CDesignMngr FUN_088bc9fc: 6 in modes 2-6, else 2; Select OKE Card FUN_089e746c;
     * CHardDesignMngr FUN_088f55d4 with the category in focus, -1 on the categories;
     * CSoftDesignMngr FUN_08a85cd4; the emblem editor FUN_088c778c). */
    switch (g.mode) {
    case MODE_CARDS: case MODE_COPY: case MODE_ASK: menu_title_guide(GUIDE_SCREEN_CARD, 0); break;
    case MODE_HARDWARE: menu_title_guide(GUIDE_SCREEN_HARDWARE, -1); break;
    case MODE_PARTS:
        menu_title_guide(GUIDE_SCREEN_HARDWARE, g.hw_count ? g.hw_items[g.hw_cursor] : -1);
        break;
    case MODE_SLIDER: menu_title_guide(GUIDE_SCREEN_HARDWARE, g.slider_item); break;
    case MODE_SOFTWARE: menu_title_guide(GUIDE_SCREEN_SOFTWARE, 0); break;
    case MODE_CUSTOM: menu_title_guide(GUIDE_SCREEN_CUSTOMIZE, 0); break;
    case MODE_EMBLEM: menu_title_guide(GUIDE_SCREEN_EMBLEM, 0); break;
    default: menu_title_guide(GUIDE_SCREEN_OKE_CONFIG, 0); break;
    }
    menu_title_draw(t, n);
}

/* Snapshot's window (+0x6ee0, draw FUN_08a77008, made 0x1E0 x 0x110 by FUN_08a76f08):
 * colour 1 at alpha 0x80 over everything round the picture's 0x60 square, then in
 * colour 0 an outline round it (0xBF, 0x57, 0x61 x 0x61) and a cross at its middle.
 * The outline and cross take the window's fade alpha; the port draws them at full
 * (the fade's timing isn't ported). */
static void draw_snapshot_window(void)
{
    uint32_t dim = game_color(1, 0x80), line = game_color(0, 0xFF);
    ui_fill(0, 0, 0x1E0, 0x58, dim);
    ui_fill(0, 0xB8, 0x1E0, 0x58, dim);
    ui_fill(0, 0x58, 0xC0, 0x60, dim);
    ui_fill(0x120, 0x58, 0xC0, 0x60, dim);
    ui_line_box(0xBF, 0x57, 0x61, 0x61, line);
    ui_fill(0xEF, 0x84, 2, 8, line);
    ui_fill(0xEC, 0x87, 8, 2, line);
}

/* The port's mouse drag on the OKE (docs/mod-features/mouse-oke-view.md): the modes
 * where the stick turns it (oke_menu_update) and nothing covers it; right of the menus'
 * column (items 0x9C wide, the Hardware arrow at +0x88..0x9C), under the title band,
 * above the key guide (0xCE). */
#define VIEW_DRAG_X 0xA0
#define VIEW_DRAG_Y 0x1C
#define VIEW_DRAG_BOTTOM 0xCE
static bool view_takes_mouse(void)
{
    switch (g.mode) {
    case MODE_TOP:
    case MODE_HARDWARE:
    case MODE_PARTS:
    case MODE_SLIDER:
    case MODE_PRIVACY:
    case MODE_CUSTOM:
        return true;
    default:
        return false;
    }
}

void oke_menu_draw(void)
{
    sceGuEnable(GU_BLEND);
    oke_snapshot_run(); /* FUN_088bce14: under the screen, which covers it */
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    else
        ui_fill(0, 0, 480, 272, 0xFF404040);
    /* The design viewer's OKE beside the menus (oke_view.c); Software Setup and Emblems
     * cover it, Notes' panel lets it show through. */
    bool cards = g.mode == MODE_CARDS || g.mode == MODE_COPY || g.mode == MODE_ASK;
    if (g.mode == MODE_SNAPSHOT) {
        /* FUN_088bcdac: the background grey under the 0x60 square that becomes the
         * picture, then the OKE from the snapshot camera over the whole screen */
        ui_fill(0xC0, 0x58, 0x60, 0x60, oke_snapcam_back_color(g.snap.back));
        oke_view_draw_snapshot_live(savedata_card(current()), &g.snap);
        sceGuEnable(GU_BLEND);
        draw_snapshot_window();
        mouse_target_all(&g.snap, 0, 0, 0, 0x1E0, 0xCE); /* port: mouse (above the key guide) */
    } else if (g.mode != MODE_SOFTWARE && g.mode != MODE_EMBLEM && !cards) {
        oke_view_draw(savedata_card(current()));
        sceGuEnable(GU_BLEND);
        /* port: the mouse (docs/mod-features/mouse-oke-view.md): a left drag on the view
         * turns the OKE, as the stick does; registered first, so the menus and windows
         * drawn after it keep their clicks */
        if (view_takes_mouse())
            oke_view_mouse_area(VIEW_DRAG_X, VIEW_DRAG_Y, 0x1E0 - VIEW_DRAG_X, VIEW_DRAG_BOTTOM - VIEW_DRAG_Y);
    }
    /* the title bands (draw_title); OKE Configuration uses colour 2 in lessons too */
    draw_title();
    int c = current();
    switch (g.mode) {
    case MODE_TOP:
        ui_menu_draw(&g.top);
        draw_card(c);
        break;
    case MODE_CARDS:
    case MODE_COPY:
    case MODE_ASK:
        oke_card_grid_draw(&g_grid, NULL, g.mode != MODE_ASK);
        draw_card_guide();
        if (g.mode == MODE_ASK)
            ui_ask_draw(&g.ask);
        break;
    case MODE_HARDWARE:
        draw_hw_guide();
        ui_menu_draw(&g.hw_menu);
        draw_hw_arrow();
        draw_weight(savedata_card(c));
        if (g.hw_count > 0)
            draw_hw_info(g.hw_items[g.hw_cursor]);
        break;
    case MODE_PARTS:
        draw_parts();
        break;
    case MODE_SOFTWARE:
        soft_draw();
        /* the full-size grid scrolls under the title band (the band is a window
         * over CPgChipWnd: not checked, the port's choice) */
        draw_title();
        soft_draw_over();
        break;
    case MODE_NAME:
    case MODE_PRIVACY:
        ui_menu_draw(&g.top);
        draw_card(c);
        if (g.mode == MODE_PRIVACY)
            draw_privacy();
        break;
    case MODE_NOTES:
        notes_draw();
        break;
    case MODE_EMBLEM:
        emblem_draw();
        break;
    case MODE_SNAPSHOT: /* the top menu and the card window are hidden (FUN_088be640) */
        draw_snapshot_guide();
        break;
    case MODE_CUSTOM: /* the colour info window takes the card window's place (mode 2) */
        custom_draw();
        break;
    case MODE_SLIDER:
        draw_hw_guide();
        ui_menu_draw(&g.hw_menu);
        draw_weight(savedata_card(c));
        draw_hw_info(g.slider_item);
        { /* CHardDesignMngr's Initialize: the slider at (2, bf_ttl2's height) (FUN_08adf2f4) */
            Picture *band = ui_part(PART_BF_TTL0 + MTW_COLOR_OKE_DESIGN);
            draw_slider(2, band ? picture_height(band) : 0x18);
        }
        break;
    }
    oke_view_mouse_area_end();
    if (!(g.mode == MODE_NOTES && notes_help_hidden()))
        ui_help_draw_kind(help_text(), g.mode == MODE_SOFTWARE && soft_help_error() ? UI_HELP_ERROR : UI_HELP_NORMAL);
    if (g.mode == MODE_NOTES)
        notes_draw_over();
    if (g.mode == MODE_SOFTWARE)
        soft_draw_over_help();
    osk_draw(); /* over everything, as the system keyboard is; nothing when it's closed */
    sceGuEnable(GU_TEXTURE_2D);
}
