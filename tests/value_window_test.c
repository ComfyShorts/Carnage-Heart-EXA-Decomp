/* The Edit Chips value windows and the Yes/No dialog: their layout rules
 * (CNumListWnd FUN_089e2b14, CDialogWnd FUN_088c0ed0), the value windows' slide-in,
 * the list cursor's move times, the window alpha and the direction / range views'
 * stick camera (CAnalogRotator). No game files needed. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "num_wnd.h"
#include "oke_param.h"
#include "picture.h"
#include "soft_angle.h"
#include "ui.h"

static int failures;

static void check(const char *what, int got, int want)
{
    if (got != want) {
        printf("FAIL %s: got %d, want %d\n", what, got, want);
        failures++;
    }
}

/* The Test Program's and Matchmaking's number windows (num_wnd.c). */
static void number_window(void)
{
    NumWnd w;
    NumWndLayout l;
    /* seconds off the map: 1-10 by 1, both ends go round on a fresh press only */
    num_wnd_open(&w, 0x8C, 0x82, 0x9E, "x", NUM_WND_UNIT_S, 1, 10, 1, 1);
    check("off map opens on", w.value, 1);
    check("off map down held", num_wnd_move(&w, false, true, false, false), 1);
    check("off map down fresh", num_wnd_move(&w, false, true, false, true), 10);
    check("off map up", num_wnd_move(&w, true, false, true, false), 2);
    check("off map both", num_wnd_move(&w, true, true, true, true), 1);
    w.value = 10;
    check("off map up held", num_wnd_move(&w, true, false, false, false), 10);
    check("off map up fresh", num_wnd_move(&w, true, false, true, false), 1);
    check("off, was on", num_wnd_off_map_start(2, 1), 5);
    check("off, was off", num_wnd_off_map_start(0, 3), 3);
    /* the menus' button text, 12 high */
    check("menu text y", ui_menu_text_y(12, false), 3);
    check("menu selected text y", ui_menu_text_y(12, true), 2);
    /* Test Time: 30-300 by 10 */
    num_wnd_open(&w, 0x8C, 0x40, 0x50, NULL, NUM_WND_UNIT_S, 30, 300, 10, 120);
    check("time step", num_wnd_move(&w, true, false, true, false), 130);
    w.value = 300;
    check("time up fresh", num_wnd_move(&w, true, false, true, false), 30);
    /* a value off the tens keeps its own grid (FUN_089e306c); outside the ends it is cut */
    num_wnd_open(&w, 0, 0, 0, NULL, NUM_WND_UNIT_S, 30, 300, 10, 125);
    check("grid min", w.min, 35);
    check("grid max", w.max, 295);
    num_wnd_open(&w, 0, 0, 0, NULL, NUM_WND_UNIT_S, 1, 10, 1, 0);
    check("zero in the save", w.value, 1);
    /* it slides in from the right and fades in over 1/12 s */
    check("slide start", (int)tween_value(&w.slide), 1);
    check("fade start", (int)(tween_value(&w.fade) * 100), 0);
    for (int i = 0; i < 6; i++)
        num_wnd_step(&w, 1.0f / 60.0f);
    check("slide end", (int)(tween_value(&w.slide) * 100), 0);
    check("fade end", (int)(tween_value(&w.fade) * 100), 100);
    /* FUN_089e2b14: no label, 3 digits and "s" (0xC wide): it outgrows 0x50 */
    num_wnd_layout(30, 300, 0x50, 0, 0xC, &l);
    check("time box x", l.box_x, 0x1C);
    check("time box w", l.box_w, 42);
    check("time unit x", l.unit_x, 0x1C + 41);
    check("time window w", l.w, 0x1C + 41 + 0xC + 0x10);
    /* a label in a wider window: label, box and unit all go right */
    num_wnd_layout(1, 10, 200, 90, 0xC, &l);
    check("label window w", l.w, 200);
    check("label unit x", l.unit_x, 200 - 0x10 - 0xC);
    check("label box x", l.box_x, 200 - 0x10 - 0xC - 31);
    check("label x", l.label_x, l.box_x - 90 - 4);
    /* it sits 0xC under the Barricade popup's window, 3 rows = 54 high */
    UiPopup p;
    ui_popup_init(&p, 0x8C, 0x40, 0x9E);
    for (int i = 0; i < 3; i++)
        ui_popup_add(&p, "", 0);
    check("popup window h", ui_popup_window_h(&p), 54);
    p.count = 16;
    p.max_h = 0xC6; /* a long list: 13 rows */
    check("long popup window h", ui_popup_window_h(&p), 204);
}

int main(int argc, char **argv)
{
    bool verbose = argc > 1 && strcmp(argv[1], "-v") == 0;
    int x, w;
    number_window();
    /* Number of OKEs: 1..3, no visible unit: a 1-digit box (0x16) pushed right so it
     * ends 0x10 inside the window */
    param_num_box_layout(1, 3, 0, &x, &w);
    check("1..3 width", w, 0x16);
    check("1..3 left", x, 0x8C - 0x10 - 0x16 + 1);
    /* a unit 0x10 wide moves the box left by it */
    param_num_box_layout(1, 120, 0x10, &x, &w);
    check("1..120 width", w, 3 * 10 + 0xC);
    check("1..120 left", x, 0x8C - 0x10 - 0x10 - w + 1);
    /* a negative minimum leaves room for the minus */
    param_num_box_layout(-128, 127, 0, &x, &w);
    check("-128..127 width", w, 3 * 10 + 0xC + 10);
    /* never left of 0x1C */
    param_num_box_layout(-99999999, 99999999, 0, &x, &w);
    check("8 digits left", x, 0x1C);
    /* the dialog: the picture's size unless the question needs more */
    int dw, dh;
    ui_dialog_size(0x100, 0x50, 0x80, 16, 16, &dw, &dh);
    check("short question w", dw, 0x100);
    check("short question h", dh, 0x50);
    ui_dialog_size(0x100, 0x30, 0x150, 32, 16, &dw, &dh);
    check("long question w", dw, 0x170);
    check("two lines h", dh, 32 + 16 + 0x18);
    ui_dialog_size(0x100, 0x50, 0x100, 16, 16, &dw, &dh);
    check("as wide as the picture", dw, 0x120);
    /* the slide-in: half the width at the start, 0 from 1/12 s on, eased (most of the
     * way in after half the time) */
    check("slide start", param_slide_offset(0x8C, 0.0f), 0x46);
    check("slide end", param_slide_offset(0x8C, 1.0f / 12.0f), 0);
    check("slide after", param_slide_offset(0x8C, 0.5f), 0);
    int mid = param_slide_offset(0x8C, 1.0f / 24.0f);
    check("slide half way eased", mid > 0 && mid < 0x46 / 2, 1);
    /* CCtrlScrollBarListAnim's thumb (FUN_088b2b7c): 5 + (h - 0xD) x top / count from
     * the bar's top, at the bottom (h - its height - 8) once the last row shows */
    check("thumb at the top", ui_scroll_thumb_y(0x8D, 37, 8, 0), 5);
    check("thumb a row down", ui_scroll_thumb_y(0x8D, 37, 8, 1), 5 + (0x8D - 0xD) / 37);
    check("thumb at the end", ui_scroll_thumb_y(0x8D, 37, 8, 29), 0x8D - (0x8D - 0xD) * 8 / 37 - 8);
    /* the cursor: 1/6 s a step, 1/60 s going round */
    check("cursor step ms", (int)(param_cursor_move_time(2, 3, 1) * 1000.0f + 0.5f), 167);
    check("cursor up ms", (int)(param_cursor_move_time(3, 2, -1) * 1000.0f + 0.5f), 167);
    check("cursor round down ms", (int)(param_cursor_move_time(7, 0, 1) * 1000.0f + 0.5f), 17);
    check("cursor round up ms", (int)(param_cursor_move_time(0, 7, -1) * 1000.0f + 0.5f), 17);
    check("2 rows down a step", (int)(param_cursor_move_time(0, 1, 1) * 1000.0f + 0.5f), 167);
    check("2 rows down round", (int)(param_cursor_move_time(1, 0, 1) * 1000.0f + 0.5f), 17);
    check("mouse ms", (int)(param_cursor_move_time(0, 5, 0) * 1000.0f + 0.5f), 167);
    /* the window alpha scales colours' alpha and nothing else, and 1 leaves them */
    draw_alpha_set(0.5f);
    check("alpha half", (int)(draw_alpha_apply(0xFF123456) >> 24), 0x80);
    check("alpha keeps rgb", (int)(draw_alpha_apply(0xFF123456) & 0xFFFFFF), 0x123456);
    draw_alpha_set(1.0f);
    check("alpha one", (int)draw_alpha_apply(0x80ABCDEF) == (int)0x80ABCDEF, 1);
    /* the stick (FUN_08b050ec): 64 either side of the centre is still, then 1..63 */
    check("stick centre", soft_stick_level(128), 0);
    check("stick half left", soft_stick_level(63), 0);
    check("stick past half left", soft_stick_level(62), -1);
    check("stick full left", soft_stick_level(0), -63);
    check("stick half right", soft_stick_level(192), 0);
    check("stick past half right", soft_stick_level(193), 1);
    check("stick full right", soft_stick_level(255), 63);
    /* CAnalogRotator: full tilt from rest reaches 0.0212 a frame after 1/6 s, half way
     * (half-sine) at 1/12 s, and the first frame still turns at the old speed */
    SoftRotator r;
    soft_rotator_init(&r, 0.0212f, 1.0f / 6.0f);
    soft_rotator_step(&r, 1.0f / 60.0f, 63);
    check("rot first frame", (int)(soft_rotator_speed(&r) * 1e6f), 0);
    for (int i = 0; i < 5; i++)
        soft_rotator_step(&r, 1.0f / 60.0f, 63);
    check("rot half way", (int)(soft_rotator_speed(&r) * 1e5f + 0.5f), 1060);
    for (int i = 0; i < 5; i++)
        soft_rotator_step(&r, 1.0f / 60.0f, 63);
    check("rot full", (int)(soft_rotator_speed(&r) * 1e5f + 0.5f), 2120);
    /* letting go mid-change eases back from the speed it had reached: the frame first
     * moves the change on (to 0.1 s, 65% of the way), then starts the new one */
    soft_rotator_init(&r, 0.0212f, 1.0f / 6.0f);
    soft_rotator_step(&r, 1.0f / 60.0f, 63);
    for (int i = 0; i < 5; i++)
        soft_rotator_step(&r, 1.0f / 60.0f, 63);
    soft_rotator_step(&r, 1.0f / 60.0f, 0);
    check("rot release from now", (int)(soft_rotator_speed(&r) * 1e5f + 0.5f), 1388);
    for (int i = 0; i < 10; i++)
        soft_rotator_step(&r, 1.0f / 60.0f, 0);
    check("rot stops", (int)(soft_rotator_speed(&r) * 1e6f), 0);
    /* the time is never under a frame (FUN_08b04840) */
    soft_rotator_init(&r, 1.0f, 0.0f);
    check("rot min time us", (int)(r.time * 1e6f + 0.5f), 16667);
    if (verbose || failures)
        printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
