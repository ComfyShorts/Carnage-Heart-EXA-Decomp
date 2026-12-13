/* See bgm_custom.h. Hand-written from CBgmCustomWnd (src/product/bgmcustomwnd.cpp in
 * the game's asserts):
 *   ctor FUN_08887bf4, Create FUN_08887e2c (CSystemMngr creates it at (4, 0x18)),
 *   open FUN_0888816c, input FUN_08888af8, draw FUN_08888310 with the left pane
 *   FUN_0888a328 (the lists chosen) / FUN_0888ad48 (the track list open) and the track
 *   list FUN_0888b6f8, the key guide FUN_0888c358;
 *   the BGM Player (CBgmPlayer, music.c) and its settings in the save
 *   (CGameCommonDataBase FUN_0889cf68.., savedata_bgm_*).
 *
 * The window (positions on the screen, the window at (4, 0x18)):
 *   - left: Sound Levels' frame (part 0x9D, borders 12) at (0x90, 0x53), 0x109 x 0x3D;
 *     a row 0x11 apart per list, its name picture 0x4B + 2 row (lit 0x4C + 2 row) at
 *     (+0xE, +7) and what it plays at (+0x5A, +7): "No Music" (design string 0x101), the
 *     one track's title, or "Repeat / Shuffle / Random Play (%d Songs)" (0x102-0x104);
 *     the cursor bar at (+8, +6 + 0x11 row), 0xFD x 0xD;
 *   - right, while a list is open: the frame (part 0x9D) at (0x10D, 0x18), 0xBB x 0xCC;
 *     12 tracks 0x10 apart, the ticked ones on a bar of the game's colour 10 at
 *     (+8, +6), 0xAF x 0xD, the titles at (+0x11, +7); the cursor bar at (+8, +6);
 *     the scroll bar (part 0x42) at the frame's right, 0xCC high;
 *   - text (0, 7, 12, 11) with 4 between lines (FUN_08b15ee0 at +0xC0): colour 8 (dark
 *     grey), colour 0 (white) on the cursor's row;
 *   - the key guide (FUN_08919ec8) at (1, 0xCE): on the left "Change Play Format"
 *     (0xFD / 0xFE / 0xFC by the list's format) when its list has 2 tracks or more, on
 *     the right "Select Music" (0xFF) or "Remove Selected Music" (0x100) with "Play
 *     Music".
 * The cursor bar is the game's colour 8 in the pane that takes input and colour 9 in
 * the other (FUN_088b40ac). The panes slide in 50 pixels over 1/12 s (DAT_08bdc558).
 * The cursor bars slide between rows and the tracks scroll 17 px as in the game
 * (see the struct below). The bar of the pane that takes input breathes: its alpha is
 * times the bar's +0x114 value (FUN_088b4e84 -> FUN_0888f870), switched on for that
 * pane and off for the other by FUN_088b4284 (ui_breath_*). */
#include "bgm_custom.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "mouse.h"
#include "music.h"
#include "pad.h"
#include "psp_shim.h"
#include "savedata.h"
#include "sound.h"
#include "ui.h"

#define WX 4
#define WY 0x18
#define LEFT_X (WX + 0x8C)
#define LEFT_Y (WY + 0x3B)
#define LEFT_W 0x109
#define LEFT_H 0x3D
#define RIGHT_X (WX + 0x109)
#define RIGHT_Y WY
#define RIGHT_W 0xBB
#define RIGHT_H 0xCC
#define ROWS 12   /* tracks shown */
#define FLAGS 0x37 /* the working copy's rows (0..0x36) */
#define SLIDE 50.0f
#define SLIDE_TIME (1.0f / 12.0f) /* DAT_08bdc558 */

/* This frame's buttons: pressed now, and pressed or repeating (pad_pressed /
 * pad_repeat; a fresh press is also a trigger). */
static uint32_t k_press, k_repeat;
static bool pressed(uint32_t b) { return (k_press & b) != 0; }
static bool repeat(uint32_t b) { return (k_repeat & b) != 0; }

static struct {
    int pane;  /* +0x50: 0 the lists, 1 the tracks */
    int list;  /* +0x44 */
    int track; /* +0x48 */
    int top;   /* +0x4C */
    bool work[FLAGS]; /* +0x57C */
    bool closed;
    Tween left, right; /* +0x58, +0x70 */
    /* FUN_08888af8: the cursor bars (+0x294 lists, +0x3FC tracks) slide to their new
     * row over 1/12 s (FUN_088b3f40, the bar's +0x158); the tracks slide 17 px when
     * the list scrolls (+0x564, DAT_08bdc54c); a wrap places everything at once. The
     * bars' colours cross-fade between 8 and 9 over 1/18 s when the pane changes
     * (FUN_088b40ac: the bar's time / 1.5). */
    Tween list_bar, track_bar, scroll, colour;
    UiBreath list_breath, track_breath; /* the bars' +0x114 */
    bool wrapped;
} g;

#define BAR_TIME (1.0f / 12.0f)      /* the bar's +0x158 (FUN_088b3c6c) */
#define SCROLL_TIME (1.0f / 12.0f)   /* DAT_08bdc54c */
#define COLOUR_TIME (1.0f / 18.0f)   /* FUN_088b40ac: +0x158 / 1.5 */

static float list_bar_y(void)
{
    return g.list_bar.active ? tween_value(&g.list_bar) : (float)(6 + g.list * 0x11);
}

static float track_bar_y(void)
{
    return g.track_bar.active ? tween_value(&g.track_bar) : (float)(6 + (g.track - g.top) * 0x10);
}

/* Colour 8 at 0, colour 9 at 1, its alpha times the breathing (FUN_088b4e84). */
static uint32_t bar_colour(float t, const UiBreath *breath)
{
    uint32_t a = ui_game_color(8, 0xFF), b = ui_game_color(9, 0xFF);
    uint32_t c = (uint32_t)(int)(255.0f * ui_breath_value(breath)) << 24;
    for (int sh = 0; sh < 24; sh += 8) {
        float v = (float)((a >> sh) & 0xFF) + ((float)((b >> sh) & 0xFF) - (float)((a >> sh) & 0xFF)) * t;
        c |= (uint32_t)SDL_lroundf(v) << sh;
    }
    return c;
}

void bgm_custom_reset(void)
{
    memset(&g, 0, sizeof g);
}

void bgm_custom_open(void)
{
    g.pane = 0;
    g.closed = false;
    /* FUN_0888816c: both bars get their picture (FUN_088b3cc0 starts the breathing),
     * then the lists' is switched on and the tracks' off. */
    ui_breath_set(&g.list_breath, true);
    ui_breath_set(&g.track_breath, false);
    tween_start(&g.left, SLIDE, 0.0f, SLIDE_TIME);
}

int bgm_custom_pane(void) { return g.pane; }
int bgm_custom_list(void) { return g.list; }
int bgm_custom_track(void) { return g.track; }
int bgm_custom_top(void) { return g.top; }
float bgm_custom_bar_y(int pane) { return pane == 0 ? list_bar_y() : track_bar_y(); }
float bgm_custom_bar_alpha(int pane) { return ui_breath_value(pane == 0 ? &g.list_breath : &g.track_breath); }
float bgm_custom_scroll(void) { return tween_value(&g.scroll); }
bool bgm_custom_ticked(int row) { return row >= 0 && row < FLAGS && g.work[row]; }

const char *bgm_custom_help(void)
{
    return design_string(0xCE + g.list, 1);
}

static void clear_work(void)
{
    memset(g.work, 0, sizeof g.work);
}

/* Circle on the tracks: the ticks go into the save. With none or one ticked, only the
 * cursor's track is kept and the list plays it on repeat (FUN_08888af8 counts the
 * ticks and branches on 0 and 1 alike; checked in the machine code at 0x088891cc). */
static void keep_ticks(void)
{
    int ticked = 0;
    for (int row = 0; row < FLAGS; row++)
        ticked += g.work[row];
    if (ticked <= 1) {
        int cur = music_track_row(g.track);
        for (int row = 0; row < FLAGS; row++)
            savedata_set_bgm_enabled(g.list, row, row == cur);
        savedata_set_bgm_mode(g.list, 0);
    } else {
        for (int row = 0; row < FLAGS; row++)
            savedata_set_bgm_enabled(g.list, row, g.work[row]);
    }
    music_list_rebuild(g.list);
    if (g.list == 0) { /* FUN_0888c7cc(0.2): the menu music starts again */
        music_set_fade(0.2f);
        music_stop();
    }
    SDL_Log("[bgm-custom] list %d: %d track(s), format %d", g.list, music_list_count(g.list),
            savedata_bgm_mode(g.list));
}

static void leave_tracks(void)
{
    g.pane = 0;
    clear_work();
    music_menu(); /* FUN_0888d2ac: after a track was played, the menu list again */
}

static int update_lists(void)
{
    if (pressed(PSP_CTRL_CIRCLE)) {
        g.pane = 1;
        for (int row = 0; row < FLAGS; row++)
            g.work[row] = savedata_bgm_enabled(g.list, row);
        tween_start(&g.right, SLIDE, 0.0f, SLIDE_TIME);
        return SE_DECIDE;
    }
    if (pressed(PSP_CTRL_CROSS)) {
        g.closed = true;
        return SE_CANCEL;
    }
    if (pressed(PSP_CTRL_TRIANGLE)) {
        if (music_list_count(g.list) >= 2) {
            music_change_play_mode(g.list);
            music_list_rebuild(g.list);
            return 0x10;
        }
        return 0;
    }
    if (repeat(PSP_CTRL_UP)) {
        if (g.list > 0)
            g.list--;
        else if (pressed(PSP_CTRL_UP)) {
            g.list = 2;
            g.wrapped = true;
        }
    } else if (repeat(PSP_CTRL_DOWN)) {
        if (g.list < 2)
            g.list++;
        else if (pressed(PSP_CTRL_DOWN)) {
            g.list = 0;
            g.wrapped = true;
        }
    }
    return 0;
}

static int update_tracks(void)
{
    int n = music_track_count();
    if (pressed(PSP_CTRL_CIRCLE)) {
        keep_ticks();
        leave_tracks();
        return SE_DECIDE;
    }
    if (pressed(PSP_CTRL_CROSS)) {
        leave_tracks();
        return SE_CANCEL;
    }
    int row = music_track_row(g.track);
    if (pressed(PSP_CTRL_TRIANGLE)) {
        if (row < 0 || row >= FLAGS)
            return 0;
        g.work[row] = !g.work[row];
        return g.work[row] ? SE_DECIDE : 0xE;
    }
    if (pressed(PSP_CTRL_SQUARE)) {
        if (row >= 0)
            music_play(row, MUSIC_TITLE, true); /* FUN_0888c648(row, 0, 1) */
        return SE_DECIDE;
    }
    if (repeat(PSP_CTRL_UP)) {
        if (g.track > 0) {
            g.track--;
            if (g.track < g.top)
                g.top--;
        } else if (pressed(PSP_CTRL_UP)) {
            g.top = SDL_max(n - ROWS, 0);
            g.track = n - 1;
            g.wrapped = true;
        }
    } else if (repeat(PSP_CTRL_DOWN)) {
        if (g.track < n - 1) {
            g.track++;
            if (g.track - g.top >= ROWS)
                g.top++;
        } else if (pressed(PSP_CTRL_DOWN)) {
            g.track = g.top = 0;
            g.wrapped = true;
        }
    }
    return 0;
}

bool bgm_custom_update(float dt)
{
    uint32_t press = 0, rep = 0;
    static const uint32_t k_buttons[] = {PSP_CTRL_CIRCLE, PSP_CTRL_CROSS, PSP_CTRL_TRIANGLE, PSP_CTRL_SQUARE,
                                         PSP_CTRL_UP,     PSP_CTRL_DOWN};
    for (unsigned i = 0; i < sizeof k_buttons / sizeof k_buttons[0]; i++) {
        if (pad_pressed(k_buttons[i]))
            press |= k_buttons[i];
        if (pad_repeat(k_buttons[i]))
            rep |= k_buttons[i];
    }
    /* port: the mouse (docs/mod-features/mouse-menus.md). Lists: point to move, click
     * to open. Tracks: point to move, click to tick or untick (triangle). */
    int hit, old_list = g.list, old_track = g.track;
    if (g.pane == 0) {
        if ((mouse_click(&g.list, &hit) || mouse_hover(&g.list, &hit)) && hit < 3)
            g.list = hit;
    } else if (mouse_take(&g.track, &hit) && hit < music_track_count()) {
        g.track = hit;
        press |= PSP_CTRL_TRIANGLE;
    } else if (mouse_hover(&g.track, &hit) && hit < music_track_count()) {
        g.track = hit;
    }
    if ((g.list != old_list || g.track != old_track) && !(press & PSP_CTRL_TRIANGLE))
        sound_se(SE_CURSOR, 1.0f);
    return bgm_custom_step(dt, press, rep);
}

bool bgm_custom_step(float dt, uint32_t press, uint32_t rep)
{
    k_press = press;
    k_repeat = rep | press;
    tween_step(&g.left, dt);
    tween_step(&g.right, dt);
    tween_step(&g.list_bar, dt);
    tween_step(&g.track_bar, dt);
    tween_step(&g.scroll, dt);
    tween_step(&g.colour, dt);
    ui_breath_step(&g.list_breath, dt); /* FUN_088b4314 on +0x294 / +0x3FC */
    ui_breath_step(&g.track_breath, dt);
    int list = g.list, track = g.track, top = g.top, pane = g.pane;
    float old_list_y = list_bar_y(), old_track_y = track_bar_y();
    g.wrapped = false;
    int se = g.pane == 0 ? update_lists() : update_tracks();
    if (g.wrapped) {
        g.list_bar = g.track_bar = g.scroll = (Tween){0};
    } else {
        if (g.top != top)
            tween_start(&g.scroll, g.top > top ? 17.0f : -17.0f, 0.0f, SCROLL_TIME);
        if (g.list != list)
            tween_start(&g.list_bar, old_list_y, (float)(6 + g.list * 0x11), BAR_TIME);
        if (g.track != track || g.top != top)
            tween_start(&g.track_bar, old_track_y, (float)(6 + (g.track - g.top) * 0x10), BAR_TIME);
    }
    if (g.pane != pane) {
        ui_breath_set(&g.list_breath, g.pane == 0);
        ui_breath_set(&g.track_breath, g.pane == 1);
        float from = g.colour.active ? tween_value(&g.colour) : (float)pane;
        tween_start(&g.colour, from, (float)g.pane, COLOUR_TIME);
    }
    if (se)
        sound_se(se, 1.0f);
    else if (list != g.list || track != g.track)
        sound_se(SE_CURSOR, 1.0f);
    return !g.closed;
}

/* ---- drawing ---- */

static TextStyle style(int color)
{
    return text_style(0, 7, 12, 11, 0, 4, ui_game_color(color, 0xFF), 0);
}

static const char *track_title(int row, char *buf, size_t n)
{
    const char *title = NULL;
    if (!music_row(row, &title, NULL, NULL) || !title)
        return "";
    snprintf(buf, n, "%.32s", title); /* NUL-padded in 0x20 bytes */
    return buf;
}

/* What a list plays (FUN_0888a328's three strings). */
static const char *list_text(int list, char *buf, size_t n)
{
    int count = music_list_count(list);
    if (count == 0)
        return design_string(0x101, 1);
    if (count == 1)
        return track_title(music_list_row(list, 0), buf, n);
    int mode = savedata_bgm_mode(list);
    if (mode < 0 || mode > 2)
        return "";
    const char *fmt = design_string(0x102 + mode, 1);
    snprintf(buf, n, fmt ? fmt : "%d", count);
    return buf;
}

static void draw_lists(void)
{
    int x = LEFT_X + (int)SDL_lroundf(tween_value(&g.left)), y = LEFT_Y;
    ui_frame(ui_part(0x9D), x, y, LEFT_W, LEFT_H, 12, 1.0f);
    float colour_t = g.colour.active ? tween_value(&g.colour) : (float)g.pane;
    int bar = y + (int)SDL_lroundf(list_bar_y());
    ui_fill(x + 8, bar, 0xFD, 0xD, bar_colour(colour_t, &g.list_breath));
    TextStyle dark = style(8), white = style(0);
    for (int l = 0; l < 3; l++) {
        bool on = l == g.list;
        int ry = y + 7 + l * 0x11;
        char buf[256];
        ui_pic(ui_part(0x4B + 2 * l + (on ? 1 : 0)), x + 0xE, ry, 1.0f, false);
        ui_text(list_text(l, buf, sizeof buf), &dark, x + 0x5A, ry, 1.0f);
        if (g.pane == 0)
            mouse_target(&g.list, l, x + 8, y + 6 + l * 0x11, 0xFD, 0x11); /* port: mouse */
    }
    /* The white text: the game draws it through a stencil of the bar, the port
     * through a scissor on it. */
    sceGuScissor(x + 8, bar, 0xFD, 0xD);
    sceGuEnable(GU_SCISSOR_TEST);
    for (int l = 0; l < 3; l++) {
        char buf[256];
        ui_text(list_text(l, buf, sizeof buf), &white, x + 0x5A, y + 7 + l * 0x11, 1.0f);
    }
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
}

static void draw_tracks(void)
{
    int x = RIGHT_X + (int)SDL_lroundf(tween_value(&g.right)), y = RIGHT_Y;
    int n = music_track_count();
    ui_frame(ui_part(0x9D), x, y, RIGHT_W, RIGHT_H, 12, 1.0f);
    TextStyle dark = style(8), white = style(0);
    /* Rows -1 .. ROWS, moved by the scroll slide and clipped to the rows' area (the
     * clip rectangle is the port's guess); the ticked tracks' bars (colour 10), then
     * the sliding cursor bar, then the titles dark, and white through the bar. */
    int shift = (int)SDL_lroundf(tween_value(&g.scroll));
    int clip_y0 = y + 6, clip_y1 = y + 6 + ROWS * 0x10;
    float colour_t = g.colour.active ? tween_value(&g.colour) : (float)g.pane;
    int bar = y + (int)SDL_lroundf(track_bar_y());
    sceGuScissor(x, clip_y0, RIGHT_W, clip_y1 - clip_y0);
    sceGuEnable(GU_SCISSOR_TEST);
    for (int i = -1; i <= ROWS && g.top + i < n; i++) {
        int idx = g.top + i;
        if (idx < 0)
            continue;
        int row = music_track_row(idx), ry = y + 6 + i * 0x10 + shift;
        if (bgm_custom_ticked(row))
            ui_fill(x + 8, ry, 0xAF, 0xD, ui_game_color(10, 0xFF));
    }
    ui_fill(x + 8, bar, 0xAF, 0xD, bar_colour(1.0f - colour_t, &g.track_breath));
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            int y0 = SDL_max(bar, clip_y0), y1 = SDL_min(bar + 0xD, clip_y1);
            if (y1 <= y0)
                break;
            sceGuScissor(x + 8, y0, 0xAF, y1 - y0);
        }
        for (int i = -1; i <= ROWS && g.top + i < n; i++) {
            int idx = g.top + i;
            if (idx < 0)
                continue;
            int row = music_track_row(idx), ry = y + 6 + i * 0x10 + shift;
            char buf[40];
            ui_text(track_title(row, buf, sizeof buf), pass ? &white : &dark, x + 0x11, ry + 1, 1.0f);
        }
    }
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    for (int i = 0; i < ROWS && g.top + i < n; i++)
        mouse_target(&g.track, g.top + i, x + 8, y + 6 + i * 0x10 - 1, 0xAF, 0x10); /* port: mouse */
    ui_scroll_bar(x + RIGHT_W, y, RIGHT_H, n, ROWS, g.top);
}

static const char *key_text(void)
{
    if (g.pane == 1)
        return design_string(bgm_custom_ticked(music_track_row(g.track)) ? 0x100 : 0xFF, 1);
    if (music_list_count(g.list) < 2)
        return NULL; /* FUN_0891a324: hidden */
    static const int k_format[3] = {0xFD, 0xFE, 0xFC};
    int mode = savedata_bgm_mode(g.list);
    return mode >= 0 && mode <= 2 ? design_string(k_format[mode], 1) : NULL;
}

void bgm_custom_draw(void)
{
    draw_lists();
    if (g.pane == 1)
        draw_tracks();
    const char *keys = key_text();
    if (keys) {
        TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
        key_guide_draw(keys, ui_part(0xE0), &st, 1, 0xCE, 1.0f);
    }
}
