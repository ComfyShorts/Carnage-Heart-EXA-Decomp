/* See oke_custom.h. Hand-written from CDesignMngr:
 *   mode 2, the sub-menu (FUN_088ba534 / FUN_088bb668, built by FUN_088b9edc):
 *     CDesignString 0x106 + i, help 0x10A + i, each item kept only while its
 *     menu-limit word 6 + 9 + i is on (FUN_0893ab4c);
 *   mode 3, Design: CColorDesignWnd (+0x4548, input FUN_088a08ac's class, update
 *     FUN_088bbaf8): the pattern 0-3, left / right, the card written as it changes;
 *   modes 4 / 5, Main / Accent Color: CColorEditWnd (+0x3E90 / +0x4124, FUN_088a1128;
 *     updates FUN_088bbc40 / FUN_088bbeac): R, G and B 0-100, up / down pick the row,
 *     left / right change it (sound 0x10), triangle picks all three at random
 *     (rand % 101, sound 0x11), packed by FUN_088a0fe8 into the card at once;
 *   mode 6, Polish: CColorLusterWnd (+0x47D4, FUN_088a3658, update FUN_088bc118):
 *     0-4, left / right.
 * In every window circle keeps the value (sound 0xC) and cross puts back the one it
 * opened with (sound 0xB); then the sub-menu again (FUN_088ba1f4(.., 2, 1)).
 *
 * Beside them (mode 2's setup FUN_088ba534): the colour info window (+0x43B8, draw
 * FUN_088a3310) at the right, the OKE's model turning, and CDesignMngr's key guide
 * "#aRotate Camera" (+0x58, design string 0x88, at (1, 0xCE) on part 0xE0). The help
 * line is the top menu item's (0x23 + 3) in every one of these modes: CDesignMngr's
 * update (FUN_088bc9fc) sets 0x23 + the top menu's id each frame. */
#include "oke_custom.h"
#include "oke_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "numeric.h"
#include "oke_parts.h"
#include "paint_patterns.h"
#include "mouse.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "savedata.h"
#include "sound.h"
#include "ui.h"

#define PART_BF_MENB2 0x08
#define PART_BF_MENL2 0x09
#define PART_OP_SVF_L 0x43 /* the gauge's bed; 0x44 on the cursor's row */
#define PART_BF_TWND2 0x9E
#define PART_BF_LUSTER 0xA1 /* CColorLusterWnd's scale */
#define PART_BF_CEWND 0xA5  /* CColorEditWnd's frame */
#define PART_BF_CE_R 0xA6   /* R, G, B labels: 0xA6 / 0xA8 / 0xAA, + 1 on the cursor's row */
#define PART_BF_CE_FILL 0xD9 /* the bars, 0xD9 / 0xDA / 0xDB */

#define S_PAINT_PATTERN 0x003DBAD4u /* "Paint Pattern" (0x08bdfad4) */
#define S_POLISH 0x003DBE04u        /* "Polish" (0x08bdfe04) */

enum { SUB_DESIGN, SUB_MAIN, SUB_ACCENT, SUB_POLISH, SUB_COUNT };
typedef enum { C_MENU, C_DESIGN, C_COLOR, C_POLISH } CState;

static struct {
    int card;
    CState state;
    UiMenu menu;
    int item;                 /* the sub-menu item open */
    int value, keep;          /* Design / Polish */
    ColorEdit color;
    bool closed;
    int keep_paint, keep_places; /* port: Design's +0x244 / +0x254 as it opened */
    int page_btn;                /* port: the page arrows' mouse owner */
    Tween cursor_x; /* CColorDesignWnd's cursor (+0xFC) sliding to its digit, 1/12 s;
                     * CColorLusterWnd's marker (+0xB8 .. +0xC8) to its level, 0.2 s */
    float t;
} g;

#define PART_BF_CS_FRAME 0xAE /* CColorSampleCell's frame */
#define PART_CM_BTN 0xE0      /* the key guide's buttons */

static const char *dstr(int id)
{
    return design_string(id, 1);
}

static const char *nz(const char *s)
{
    return s ? s : "";
}

static const TextStyle *dark(void)
{
    static TextStyle s;
    static bool init;
    if (!init) {
        s = text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0);
        init = true;
    }
    return &s;
}

static void build_menu(void)
{
    int keep = g.menu.cursor;
    ui_menu_init(&g.menu, 0, 0x18 + 4, 24 - 5, 8, *dark());
    for (int i = 0; i < SUB_COUNT; i++)
        if (savedata_menu_limit(LIMIT_DESIGN + 9 + i)) {
            UiMenuItem *it = ui_menu_add(&g.menu, dstr(0x106 + i), i, 0x10A + i, PART_BF_MENB2, PART_BF_MENL2);
            if (it) /* FUN_0893ab4c: FUN_0893c16c(1, 9 + i) */
                it->guide = LIMIT_DESIGN + 9 + i + 1;
        }
    if (keep < g.menu.count)
        g.menu.cursor = keep;
}

void custom_open(int card)
{
    memset(&g, 0, sizeof g);
    g.card = card;
    build_menu();
    ui_menu_open(&g.menu);
    g.state = C_MENU;
}

static int color_field(void)
{
    return g.item == SUB_MAIN ? HW_MAIN_COLOR : HW_ACCENT_COLOR;
}

/* ---- port: the Design window's pages (docs/mod-features/all-paint-patterns.md) ----
 * With "All OKEs can use every unique paint pattern" off, the window is the game's:
 * patterns 1-4. On, the list goes on with every other body's pattern 4 (5, 6, ...),
 * shown four to a page; the window grows 0x26 to fit two digits and the page arrows
 * (the emblem strip's sd_saro0 / sd_saro1). */
#define DESIGN_W 0x78
#define DESIGN_W_PAGED (DESIGN_W + 0x26)
#define T_HARD_PARTS 0x0047AC50u /* CHardDesignMngr's part names (oke_emblem.c) */

static int design_list(int *list)
{
    return paint_pattern_list(hw_get(savedata_card(g.card), HW_BODY), list);
}

static bool design_paged(void)
{
    int list[PAINT_PATTERNS_MAX];
    return design_list(list) > PAINT_OWN;
}

/* Slot i's cell: one digit 0xE apart (the game's), two digits on a page that has one
 * 0x18 apart. */
static int design_spacing(int page)
{
    return (page + 1) * 4 >= 10 ? 0x18 : 0xE;
}

static int design_slot_x(int value)
{
    return 0x24 + (value % 4) * design_spacing(value / 4);
}

static Picture *design_arrow(int right)
{
    static Picture *pic[2];
    static bool tried[2];
    if (!tried[right]) {
        tried[right] = true;
        uint32_t p = gamedata_word(T_HARD_PARTS + 4u * (uint32_t)(0x75 + right), 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u;
        const char *name = p ? gamedata_string(p) : NULL;
        char path[64];
        if (name) {
            snprintf(path, sizeof path, "parts/soft/%s.gim", name);
            pic[right] = picture_load(path);
        }
    }
    return pic[right];
}

static void open_window(int item)
{
    const OkeDataBase *card = savedata_card(g.card);
    g.item = item;
    switch (item) {
    case SUB_DESIGN: /* FUN_088ba754 (port: the index into paint_pattern_list, 0-3 = +0x244) */
        g.value = g.keep = paint_pattern_index(card);
        g.keep_paint = hw_get(card, HW_PAINT);
        g.keep_places = hw_get(card, 0x254);
        g.state = C_DESIGN;
        g.cursor_x = (Tween){0};
        tween_start(&g.cursor_x, (float)design_slot_x(g.value), (float)design_slot_x(g.value), 0.0f);
        break;
    case SUB_MAIN: /* FUN_088ba8b0 / FUN_088baa5c */
    case SUB_ACCENT:
        color_edit_open(&g.color, (uint32_t)hw_get(card, color_field()), 3, true);
        g.state = C_COLOR;
        break;
    default: /* FUN_088bac08 */
        g.value = g.keep = hw_get(card, HW_POLISH);
        g.state = C_POLISH;
        g.cursor_x = (Tween){0};
        tween_start(&g.cursor_x, (float)(g.value * 16), (float)(g.value * 16), 0.0f);
        break;
    }
}

/* Left / right over 0 .. max: held keys stop at the ends, a fresh press wraps. */
static bool step(int *v, int max)
{
    int old = *v;
    if (pad_repeat(PSP_CTRL_LEFT)) {
        if (*v > 0)
            (*v)--;
        else if (pad_trigger(PSP_CTRL_LEFT))
            *v = max;
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        if (*v < max)
            (*v)++;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            *v = 0;
    }
    return *v != old;
}

/* Circle 1, cross 0, -1 neither. */
static int decide(void)
{
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        return 1;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        return 0;
    }
    return -1;
}

static void write_field(int field, int32_t v)
{
    if (hw_get(savedata_card(g.card), field) != v)
        hw_set(savedata_card_edit(g.card), field, v);
}

static void back_to_menu(const char *what, int32_t v)
{
    SDL_Log("[oke] card %d: %s = %d (0x%08X)", g.card + 1, nz(what), (int)v, (unsigned)v);
    g.state = C_MENU;
}

static void update_value(int field, int max, int sound)
{
    int old = g.value, hit;
    /* port: point at a digit / level to move there; a click also decides it
     * (docs/mod-features/mouse-menus.md) */
    bool moved = (mouse_click(&g.value, &hit) || mouse_hover(&g.value, &hit)) && hit <= max;
    if (moved)
        g.value = hit;
    else
        moved = step(&g.value, max);
    if (moved && g.value != old) {
        sound_se(sound, 1.0f);
        if (g.state == C_DESIGN) /* FUN_088b3f40: the cursor slides over 1/12 s */
            tween_start(&g.cursor_x, tween_value(&g.cursor_x), (float)(0x24 + g.value * 0xE), 1.0f / 12.0f);
        else /* FUN_088a3a30: the marker slides from where it is to value x 16 over 0.2 s */
            tween_start(&g.cursor_x, tween_value(&g.cursor_x), (float)(g.value * 16), 0.2f);
    }
    int d = decide();
    if (d == 0) {
        g.value = g.keep;
        if (g.state == C_POLISH) /* cross: the kept level at once */
            tween_start(&g.cursor_x, (float)(g.keep * 16), (float)(g.keep * 16), 0.0f);
    }
    write_field(field, g.value);
    if (d >= 0)
        back_to_menu(dstr(0x106 + g.item), g.value);
}

/* Mode 3 with the port's pages: as update_value, over the whole list, plus the page
 * arrows (mouse) and L / R a page at a time; the card is written as it changes. */
static void update_design(void)
{
    int list[PAINT_PATTERNS_MAX], n = design_list(list), max = n - 1;
    if (g.value > max) /* the option went off while open */
        g.value = paint_pattern_index(savedata_card(g.card));
    int old = g.value, hit, page = g.value / 4, last_page = max / 4;
    bool moved = (mouse_click(&g.value, &hit) || mouse_hover(&g.value, &hit)) && hit <= max;
    if (moved) {
        g.value = hit;
    } else if (mouse_take(&g.page_btn, &hit) || pad_repeat(PSP_CTRL_LTRIGGER) || pad_repeat(PSP_CTRL_RTRIGGER)) {
        /* an arrow click only turns the page (no circle) */
        bool right = pad_repeat(PSP_CTRL_LTRIGGER) ? false : pad_repeat(PSP_CTRL_RTRIGGER) ? true : hit == 1;
        int to = page + (right ? 1 : -1);
        if (to >= 0 && to <= last_page)
            g.value = SDL_min(to * 4 + g.value % 4, max);
    } else {
        step(&g.value, max);
    }
    if (g.value != old) {
        sound_se(SE_CURSOR, 1.0f);
        float x = (float)design_slot_x(g.value);
        if (g.value / 4 != old / 4) /* a new page: the cursor is there at once */
            tween_start(&g.cursor_x, x, x, 0.0f);
        else /* FUN_088b3f40: the cursor slides over 1/12 s */
            tween_start(&g.cursor_x, tween_value(&g.cursor_x), x, 1.0f / 12.0f);
    }
    int d = decide();
    OkeDataBase *card = NULL;
    if (d == 0) { /* cross: the card as it opened */
        g.value = g.keep;
        if (hw_get(savedata_card(g.card), HW_PAINT) != g.keep_paint)
            hw_set(card = savedata_card_edit(g.card), HW_PAINT, g.keep_paint);
        if (hw_get(savedata_card(g.card), 0x254) != g.keep_places)
            hw_set(card ? card : savedata_card_edit(g.card), 0x254, g.keep_places);
    } else if (paint_pattern_index(savedata_card(g.card)) != g.value) {
        paint_pattern_set(savedata_card_edit(g.card), g.value);
    }
    if (d >= 0)
        back_to_menu(dstr(0x106 + g.item), g.value);
}

/* Modes 4 / 5 (FUN_088bbc40 / FUN_088bbeac): the window's input, triangle for a random
 * colour, the value into the card every frame. */
static void update_color(void)
{
    int d = color_edit_update(&g.color);
    if (d < 0 && pad_pressed(PSP_CTRL_TRIANGLE)) {
        for (int i = 0; i < 3; i++)
            g.color.v[i] = rand() % 101;
        sound_se(0x11, 1.0f);
    }
    write_field(color_field(), (int32_t)color_edit_value(&g.color));
    if (d >= 0)
        back_to_menu(dstr(0x106 + g.item), (int32_t)color_edit_value(&g.color));
}

int custom_update(float dt)
{
    ui_menu_update(&g.menu, dt);
    g.t += dt;
    tween_step(&g.cursor_x, dt);
    /* the menu keeps its selected button while a window is open (PPSSPP shot); only
     * C_MENU reads its input */
    g.menu.active = true;
    switch (g.state) {
    case C_MENU:
        ui_menu_input(&g.menu);
        if (pad_pressed(PSP_CTRL_CIRCLE) && g.menu.count) {
            sound_se(SE_DECIDE, 1.0f);
            open_window(ui_menu_id(&g.menu));
        } else if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            g.closed = true;
        }
        break;
    case C_DESIGN:
        if (design_paged() || g.value > 3)
            update_design(); /* port: the pages */
        else
            update_value(HW_PAINT, 3, SE_CURSOR);
        break;
    case C_COLOR: update_color(); break;
    case C_POLISH: update_value(HW_POLISH, 4, SE_CURSOR); break;
    }
    return g.closed ? 0 : 1;
}

/* ---- drawing ---- */

static int window_y(int below)
{
    Picture *b = ui_part(PART_BF_MENB2);
    return 0x18 + (b ? picture_height(b) : 0x14) * 4 + below;
}

static void cursor_box(int x, int y, int w, int h)
{
    ui_frame(ui_part(PART_BF_CUR0), x, y, w, h, 6, ui_pulse(SDL_GetTicks() / 1000.0f));
}

/* CColorDesignWnd and CColorLusterWnd's frame: bf_twnd2 with borders 0x12, 0x12, 8, 8
 * (FUN_088a06dc / FUN_088a3730). */
static void value_window(int x, int y, int w, int h)
{
    ui_frame4(ui_part(PART_BF_TWND2), x, y, w, h, 0x12, 0x12, 8, 8);
    oke_view_mouse_cover(x, y, w, h); /* port: mouse */
}

/* CColorDesignWnd (Create FUN_088a07a8: 0x78 x 0x2C; draw FUN_088a0b80): the opening
 * value marked by a box in colour 10; "Paint Pattern" at (0xC, 4) in (0, 6, 12, 12)
 * 0xFF3F3F3F; the cursor (+0xFC, a box in colour 8 breathing, FUN_088b4e84) at the
 * value's digit, written into the stencil; the digits 1-4 (CDrawNumeric, one place,
 * the dark pictures) 0xE apart from (0x24, 0x17); then the white digits wherever the
 * cursor is, so the digit under it shows white. The stencil is a scissor here. */
static void draw_design_paged(int x, int y);

static void draw_design(int x, int y)
{
    if (design_paged() || g.value > 3) {
        draw_design_paged(x, y); /* port */
        return;
    }
    value_window(x, y, 0x78, 0x2C);
    ui_fill(x + 0x24 + g.keep * 0xE, y + 0x17, 10, 12, ui_game_color(10, 0xFF));
    TextStyle ts = text_style(0, 6, 12, 12, 0, 4, 0xFF3F3F3F, 0);
    ui_text(nz(gamedata_string(S_PAINT_PATTERN)), &ts, x + 0xC, y + 4, 1.0f);
    int cx = x + (int)(tween_value(&g.cursor_x) + 0.5f), cy = y + 0x17;
    uint32_t c8 = ui_game_color(8, 0xFF);
    ui_fill(cx, cy, 10, 12, (uint32_t)(ui_pulse(g.t) * (float)(c8 >> 24)) << 24 | (c8 & 0xFFFFFF));
    NumericStyle dark = numeric_style(1, 0), white = numeric_style(1, 0);
    white.selected = true;
    for (int i = 0; i < 4; i++) {
        numeric_draw(&dark, (float)(i + 1), 0, NUM_UNIT_NONE, x + 0x24 + i * 0xE, cy, 1.0f);
        mouse_target(&g.value, i, x + 0x22 + i * 0xE, cy - 2, 0xE, 16); /* port: mouse */
    }
    sceGuScissor(cx, cy, 10, 12);
    sceGuEnable(GU_SCISSOR_TEST);
    for (int i = g.value - 1; i <= g.value + 1; i++)
        if (i >= 0 && i < 4)
            numeric_draw(&white, (float)(i + 1), 0, NUM_UNIT_NONE, x + 0x24 + i * 0xE, cy, 1.0f);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
}

/* Port: the Design window with pages (see design_list): as draw_design, a page of
 * up to four numbers (two digits get two cells), the opening value's box only on its
 * page, and the arrows at the ends while there's a page that way. */
static void draw_design_paged(int x, int y)
{
    int list[PAINT_PATTERNS_MAX], n = design_list(list);
    int page = g.value / 4, sp = design_spacing(page), cy = y + 0x17;
    value_window(x, y, DESIGN_W_PAGED, 0x2C);
    int keep_w = g.keep + 1 >= 10 ? 20 : 10, cur_w = g.value + 1 >= 10 ? 20 : 10;
    if (g.keep / 4 == page)
        ui_fill(x + design_slot_x(g.keep), cy, keep_w, 12, ui_game_color(10, 0xFF));
    TextStyle ts = text_style(0, 6, 12, 12, 0, 4, 0xFF3F3F3F, 0);
    ui_text(nz(gamedata_string(S_PAINT_PATTERN)), &ts, x + 0xC, y + 4, 1.0f);
    int cx = x + (int)(tween_value(&g.cursor_x) + 0.5f);
    uint32_t c8 = ui_game_color(8, 0xFF);
    ui_fill(cx, cy, cur_w, 12, (uint32_t)(ui_pulse(g.t) * (float)(c8 >> 24)) << 24 | (c8 & 0xFFFFFF));
    for (int pass = 0; pass < 2; pass++) {
        if (pass) { /* the white digits under the cursor */
            sceGuScissor(cx, cy, cur_w, 12);
            sceGuEnable(GU_SCISSOR_TEST);
        }
        for (int i = 0; i < 4; i++) {
            int v = page * 4 + i;
            if (v >= n)
                break;
            int digits = v + 1 >= 10 ? 2 : 1;
            NumericStyle st = numeric_style(digits, 0);
            st.selected = pass == 1;
            numeric_draw(&st, (float)(v + 1), 0, NUM_UNIT_NONE, x + 0x24 + i * sp, cy, 1.0f);
            if (!pass)
                mouse_target(&g.value, v, x + 0x22 + i * sp, cy - 2, digits * 10 + 4, 16);
        }
    }
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    for (int right = 0; right < 2; right++) {
        Picture *a = design_arrow(right);
        bool more = right ? (page + 1) * 4 < n : page > 0;
        if (!a || !more)
            continue;
        int aw = picture_width(a), ah = picture_height(a);
        int last = SDL_min(n - 1, page * 4 + 3) % 4, end = 0x24 + last * sp + ((page * 4 + last + 1) >= 10 ? 20 : 10);
        int ax = right ? x + end + 4 : x + 0x22 - 2 - aw, ay = cy + 6 - ah / 2;
        picture_draw(a, ax, ay, 0, BLEND_ALPHA, 0xFF909090u, 0, 0);
        mouse_target(&g.page_btn, right, ax - 2, ay - 2, aw + 4, ah + 4);
    }
}

/* The pattern's name in the info window: the game's "Paint Pattern n" for 1-4, the
 * same words and the number after them for the port's 5 and up. */
static const char *pattern_name(int index)
{
    static char buf[64];
    if (index < PAINT_OWN)
        return nz(dstr(0x110 + index));
    snprintf(buf, sizeof buf, "%s %d", nz(gamedata_string(S_PAINT_PATTERN)), index + 1);
    return buf;
}

/* ---- the colour info window (vtable 0x08c90360: Initialize FUN_088a2ff8, Create
 * FUN_088a30dc, update FUN_088a31f8, draw FUN_088a3310) ----
 * A CStripeWnd (parts 0xCF-0xD3) 0x7C x 0x78 at (0x1E0 - 0x7C, the title band + 0x39).
 * In (0, 6, 12, 12) colour 8: "Paint Pattern n" (design string 0x110 + pattern) at
 * (8, 8), "Polish Level n" (0x114 + polish) at (8, 0x16), "Main" (0x10E) at (8, 0x24),
 * "Accent" (0x10F) at (8, 0x4B); a CColorSampleCell for each colour at (0x4C, 0x24)
 * and (0x4C, 0x4B). */

#define INFO_W 0x7C
#define INFO_H 0x78

/* CColorSampleCell (FUN_088a4784 .. FUN_088a4bf0): part 0xAE, then a 32 x 32 cell of
 * its own copy of parts/bf/cs_cell.gim (rectangle by polish, 0x08c7a660) centred on
 * it, the copy's palette rebuilt from the colour (TunePalette FUN_088a4528). */
typedef struct Sample {
    Picture *cell;
    bool tried;
} Sample;

static Sample g_sample[2];

#define T_SAMPLE_RECT 0x00476660u /* 0x08c7a660: {u, v, w, h} s32 per polish level */
#define S_SAMPLE_FILE 0x003DBEC4u /* 0x08bdfec4, CColorSampleCell's picture's name */

static void tune_palette(Picture *p, uint32_t color, int polish)
{
    int n = 0;
    uint32_t *pal = picture_palette_entries(p, 0, &n);
    if (!pal || n < 256)
        return;
    int c[3] = {(int)(color & 0xFF), (int)(color >> 8 & 0xFF), (int)(color >> 16 & 0xFF)};
    int shine = polish * 0x1B / 4;
    for (int i = 0; i < 256; i++) {
        uint8_t b[3];
        for (int k = 0; k < 3; k++) {
            int v;
            if (i < 0xBC) /* shade up to the colour */
                v = c[k] * i * 2 / 0xBC + 0x1B;
            else if (i < 0xE0) /* the colour */
                v = c[k] * 2 + 0x1B;
            else /* on towards the shine, more with more polish */
                v = c[k] * 2 + (shine - c[k] * 2 + 200) * (i - 0xDF) / 32 + 0x1B;
            b[k] = (uint8_t)v;
        }
        pal[i] = (pal[i] & 0xFF000000u) | (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 | b[0];
    }
}

static void draw_sample(int which, uint32_t color, int polish, int x, int y)
{
    Sample *s = &g_sample[which];
    if (!s->tried) {
        s->tried = true;
        const char *name = gamedata_string(S_SAMPLE_FILE);
        int32_t size = name ? fileio_file_size(name) : -1;
        uint8_t *bytes = size > 0 ? SDL_malloc((size_t)size) : NULL;
        if (bytes && fileio_read_file(name, bytes, (uint32_t)size) == size)
            s->cell = picture_from_memory(which ? "cs_cell (accent)" : "cs_cell (main)", bytes, size);
        if (!s->cell)
            SDL_Log("[oke] can't load the colour sample %s", name ? name : "?");
        SDL_free(bytes);
    }
    Picture *frame = ui_part(PART_BF_CS_FRAME);
    int fw = frame ? picture_width(frame) : 0x20, fh = frame ? picture_height(frame) : 0x20;
    if (frame)
        picture_draw(frame, x, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    if (!s->cell || polish < 0 || polish > 4)
        return;
    tune_palette(s->cell, color, polish);
    uint32_t r = T_SAMPLE_RECT + 16u * (uint32_t)polish;
    int u = (int)gamedata_word(r, 0), v = (int)gamedata_word(r + 4, 0);
    int w = (int)gamedata_word(r + 8, 0), h = (int)gamedata_word(r + 12, 0);
    picture_draw_rect(s->cell, x + (fw - 0x20) / 2, y + (fh - 0x20) / 2, 0, u, v, w, h, BLEND_ALPHA, 0xFFFFFFFF, 0,
                      0);
}

static void draw_info(void)
{
    const OkeDataBase *card = savedata_card(g.card);
    if (!card)
        return;
    Picture *band = ui_part(PART_BF_TTL0 + MTW_COLOR_OKE_DESIGN);
    const int x = 0x1E0 - INFO_W, y = (band ? picture_height(band) : 0x18) + 0x39;
    ui_five_piece(0xCF, x, y, INFO_W, INFO_H);
    oke_view_mouse_cover(x, y, INFO_W, INFO_H); /* port: mouse */
    int paint = hw_get(card, HW_PAINT), polish = hw_get(card, HW_POLISH);
    TextStyle st = text_style(0, 6, 12, 12, 0, 4, ui_game_color(8, 0xFF), 0);
    ui_text(pattern_name(paint_pattern_index(card)), &st, x + 8, y + 8, 1.0f); /* port: 5+ */
    (void)paint;
    ui_text(nz(dstr(0x114 + polish)), &st, x + 8, y + 0x16, 1.0f);
    ui_text(nz(dstr(0x10E)), &st, x + 8, y + 0x24, 1.0f);
    ui_text(nz(dstr(0x10F)), &st, x + 8, y + 0x4B, 1.0f);
    draw_sample(0, (uint32_t)hw_get(card, HW_MAIN_COLOR), polish, x + 0x4C, y + 0x24);
    draw_sample(1, (uint32_t)hw_get(card, HW_ACCENT_COLOR), polish, x + 0x4C, y + 0x4B);
}

/* CDesignMngr's key guide (+0x58, FUN_08919ec8 at (1, 0xCE) on part 0xE0, style
 * (0, 6, 12, 12) white): design string 0x88 "#aRotate Camera". Mode 2 hides it while
 * a lesson script runs there (FUN_088df690 menu 2, event 4); the port has none. */
static void draw_guide(void)
{
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(nz(dstr(0x88)), ui_part(PART_CM_BTN), &st, 1, 0xCE, 1.0f);
}

/* CColorLusterWnd (FUN_088a3d40): "Polish", the scale 0xA1 at (0x23, 0x19) between
 * two caps of 0x43, the marker: a 0xF x 9 outline in the game's colour 2 (red) at the
 * sliding x (FUN_08ae3fbc, eight line ends), then the unit 5 ("Lv", DrawUnit
 * FUN_088c4610) at (0x82, 0x19) and the level + 1 in the number pictures (one digit,
 * FUN_088c3e6c, the dark 0xDE ones, FUN_088c4814) at (0x91, 0x18). */
static void draw_polish(int x, int y)
{
    value_window(x, y, 0xAA, 0x2C); /* Create FUN_088a3918: 0xAA x 0x2C */
    ui_text(nz(gamedata_string(S_POLISH)), dark(), x + 0xC, y + 4, 1.0f);
    Picture *scale = ui_part(PART_BF_LUSTER), *cap = ui_part(PART_OP_SVF_L);
    if (scale)
        picture_draw(scale, x + 0x23, y + 0x19, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    if (cap) {
        picture_draw_rect(cap, x + 0x18, y + 0x18, 0, 0x12, 0, 10, 0xD, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        picture_draw_rect(cap, x + 0x73, y + 0x18, 0, 0x9E, 0, 10, 0xD, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    ui_line_box(x + 0x23 + (int)tween_value(&g.cursor_x), y + 0x19, 0xF, 9, ui_game_color(2, 0xFF));
    for (int i = 0; i < 5; i++) /* port: mouse, the five levels 16 apart */
        mouse_target(&g.value, i, x + 0x23 + i * 16, y + 0x16, 16, 15);
    numeric_draw_unit(5, false, x + 0x82, y + 0x19, 1.0f);
    NumericStyle num = numeric_style(1, 0);
    numeric_draw(&num, (float)(g.value + 1), 0, NUM_UNIT_NONE, x + 0x91, y + 0x18, 1.0f);
}

void custom_draw(void)
{
    draw_guide();
    ui_menu_draw(&g.menu);
    draw_info();
    switch (g.state) {
    case C_DESIGN: draw_design(2, window_y(0x2A)); break;
    case C_COLOR: color_edit_draw(&g.color, 2, window_y(0x16)); break;
    case C_POLISH: draw_polish(2, window_y(0x2A)); break;
    default: break;
    }
}

const char *custom_help(void)
{
    /* port: on a borrowed pattern, whose it is (the body's name from the game) */
    if (g.state == C_DESIGN) {
        int list[PAINT_PATTERNS_MAX], n = design_list(list);
        if (g.value >= PAINT_OWN && g.value < n) {
            static char buf[160];
            snprintf(buf, sizeof buf, "Pattern 4 of %s (copied by the port)",
                     nz(oke_body_name(list[g.value])));
            return buf;
        }
    }
    return dstr(0x23 + 3); /* the top menu's OKE Customization item (FUN_088bc9fc) */
}

/* ---- CColorEditWnd (FUN_088a1128 .. FUN_088a2aa8) ---- */

void color_edit_open(ColorEdit *c, uint32_t packed, int rows, bool restore)
{
    memset(c, 0, sizeof *c);
    for (int i = 0; i < 4; i++) /* FUN_088a1014 / FUN_088a10f8 */
        c->v[i] = c->keep[i] = (int)(packed >> (8 * i) & 0xFF);
    c->rows = rows;
    c->restore = restore;
}

uint32_t color_edit_value(const ColorEdit *c) /* FUN_088a0fe8 */
{
    return (uint32_t)c->v[0] | (uint32_t)c->v[1] << 8 | (uint32_t)c->v[2] << 16 | (uint32_t)c->v[3] << 24;
}

/* FUN_088a1c10: the row (FUN_088a1640 / FUN_088a1740 for three or four rows), the
 * value 0-100 (FUN_088a1840, sound 0x10), the end (FUN_088a1a2c: circle keeps, cross
 * puts +0xA8.. back when the window was made to). */
/* The port's mouse: where the last drawn colour window's bars start (x), and which
 * window that was. A bar is 128 pixels for 0-100. */
static const ColorEdit *g_bar_for;
static int g_bar_x;

int color_edit_update(ColorEdit *c)
{
    int old = c->row, last = c->rows - 1, hit, mx, my;
    /* the port's mouse: point at a row to move to it; click or hold the left button
     * on a bar to set the value there */
    bool bar = (mouse_take(c->v, &hit) || mouse_held(c->v, false, &hit)) && hit < c->rows && g_bar_for == c &&
               mouse_pos(&mx, &my);
    if (bar) {
        c->row = hit;
        int v = SDL_clamp(((mx - g_bar_x) * 100 + 64) / 128, 0, 100);
        if (v != c->v[hit])
            sound_se(0x10, 1.0f);
        c->v[hit] = v;
    } else if (mouse_hover(c, &hit) && hit < c->rows) {
        c->row = hit;
    } else if (pad_repeat(PSP_CTRL_UP)) {
        if (c->row > 0)
            c->row--;
        else if (pad_trigger(PSP_CTRL_UP))
            c->row = last;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (c->row < last)
            c->row++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            c->row = 0;
    }
    if (c->row != old)
        sound_se(SE_CURSOR, 1.0f);
    int *v = &c->v[c->row], before = *v;
    if (pad_repeat(PSP_CTRL_LEFT)) {
        if (*v > 0)
            (*v)--;
        else if (pad_trigger(PSP_CTRL_LEFT))
            *v = 100;
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        if (*v < 100)
            (*v)++;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            *v = 0;
    }
    if (*v != before)
        sound_se(0x10, 1.0f);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        return 1;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        if (c->restore)
            memcpy(c->v, c->keep, sizeof c->v);
        sound_se(SE_CANCEL, 1.0f);
        return 0;
    }
    return -1;
}

/* FUN_088a266c: the row's label (0xA6 + 2 * row, + 1 bright), the bed (0x43 from
 * u 0x10, 0x44 bright), the bar 0xD9 + row of value * 128 / 100 by 9 from + 0x28, the
 * number at + 0xB6. */
static void color_row(const ColorEdit *c, int x, int y, int row, bool hot)
{
    Picture *label = ui_part(PART_BF_CE_R + 2 * row + (hot ? 1 : 0));
    Picture *bed = ui_part(hot ? PART_OP_SVF_L + 1 : PART_OP_SVF_L);
    Picture *bar = ui_part(PART_BF_CE_FILL + row);
    if (label)
        picture_draw(label, x + 0xD, y + (0x10 - picture_height(label)) / 2, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    if (bed)
        picture_draw_rect(bed, x + 0x1B, y + (0x10 - picture_height(bed)) / 2, 0, 0x10, 0, picture_width(bed) - 0x25,
                          picture_height(bed), BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    int v = c->v[row], w = (v << 7) / 100;
    if (bar)
        picture_draw_ex(bar, x + 0x28, y + (0x10 - picture_height(bar)) / 2, 0, w, 9, 0, 0, picture_width(bar),
                        picture_height(bar), BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    char n[16];
    snprintf(n, sizeof n, "%d", v);
    ui_text(n, dark(), x + 0xB6, y + 2, 1.0f);
}

/* FUN_088a1e14 / FUN_088a21e4: the frame 0xA5 (0xDF by 0x3E, or 0x4E for four rows),
 * the rows 0x10 apart from + 6, the cursor 0xD3 by 0x10 at (8, row * 0x10 + 6). */
void color_edit_draw(const ColorEdit *c, int x, int y)
{
    ui_frame(ui_part(PART_BF_CEWND), x, y, 0xDF, c->rows > 3 ? 0x4E : 0x3E, 6, 1.0f);
    oke_view_mouse_cover(x, y, 0xDF, c->rows > 3 ? 0x4E : 0x3E); /* port: mouse (no-op off OKE Config) */
    /* every row plain, then the cursor's row in its bright pictures (the game masks
     * that second pass to the cursor's box with the stencil) */
    for (int r = 0; r < c->rows; r++)
        color_row(c, x, y + 6 + r * 0x10, r, false);
    color_row(c, x, y + 6 + c->row * 0x10, c->row, true);
    cursor_box(x + 8, y + c->row * 0x10 + 6, 0xD3, 0x10);
    /* the port's mouse: the window, its rows, and over them the bars */
    mouse_block(x, y, 0xDF, c->rows > 3 ? 0x4E : 0x3E);
    for (int r = 0; r < c->rows; r++) {
        mouse_target(c, r, x + 8, y + 6 + r * 0x10, 0xD3, 0x10);
        mouse_target(c->v, r, x + 0x28 - 4, y + 6 + r * 0x10, 128 + 8, 0x10);
    }
    g_bar_for = c;
    g_bar_x = x + 0x28;
}
