/* The Edit Chips value windows and the Yes/No dialog: their layout rules
 * (CNumListWnd FUN_089e2b14, CDialogWnd FUN_088c0ed0), the value windows' slide-in,
 * the list cursor's move times and the window alpha. No game files needed. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "oke_param.h"
#include "picture.h"
#include "ui.h"

static int failures;

static void check(const char *what, int got, int want)
{
    if (got != want) {
        printf("FAIL %s: got %d, want %d\n", what, got, want);
        failures++;
    }
}

int main(int argc, char **argv)
{
    bool verbose = argc > 1 && strcmp(argv[1], "-v") == 0;
    int x, w;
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
    if (verbose || failures)
        printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
