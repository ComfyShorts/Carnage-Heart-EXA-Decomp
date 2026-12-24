/* Where FSTRING::Draw / ClipDraw put each character (font.c text_layout), in the four
 * layout directions the debug menu's SYSTEM > FONT shows: the pen and line steps of
 * the jump tables at 0x08c8d148-0x08c8d1b8, the clip box's checks and turn
 * (FUN_08b16fac), CR LF as one line (FUN_08b17168) and the hanging comma / full stop
 * (FUN_08b1710c). Needs no disc: text_layout draws nothing. */
#include <stdio.h>
#include <string.h>

#include "font.h"

static int failures;

static void check(int ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

static int box_is(const TextBox *b, int x, int y, int w, int h, int corner)
{
    return b->x == x && b->y == y && b->w == w && b->h == h && b->corner == corner;
}

int main(void)
{
    TextBox b[16];
    TextStyle st;
    int n;

    /* Draw: half 8, full 16, height 16, spacing 2 after characters and lines */
    st = text_style(0, 8, 16, 16, 2, 2, 0xFFFFFFFF, 0);
    n = text_layout("AB\nC", &st, 10, 20, false, 0, 0, b, 16);
    check(n == 3 && box_is(&b[0], 10, 20, 8, 16, 0) && box_is(&b[1], 20, 20, 8, 16, 0) &&
              box_is(&b[2], 10, 38, 8, 16, 0),
          "mode 0: left to right, the next line 18 down");
    st.mode = 1;
    n = text_layout("AB\nC", &st, 0, 272, false, 0, 0, b, 16);
    check(n == 3 && box_is(&b[0], 0, 264, 16, 8, 1) && box_is(&b[1], 0, 254, 16, 8, 1) &&
              box_is(&b[2], 18, 264, 16, 8, 1),
          "mode 1: bottom to top, turned (16 x 8 boxes), the next line 18 right");
    st.mode = 2;
    n = text_layout("AB\nC", &st, 480, 272, false, 0, 0, b, 16);
    check(n == 3 && box_is(&b[0], 472, 256, 8, 16, 2) && box_is(&b[1], 462, 256, 8, 16, 2) &&
              box_is(&b[2], 472, 238, 8, 16, 2),
          "mode 2: right to left, upside down, the next line 18 up");
    st.mode = 3;
    n = text_layout("AB\nC", &st, 480, 0, false, 0, 0, b, 16);
    check(n == 3 && box_is(&b[0], 464, 0, 16, 8, 3) && box_is(&b[1], 464, 10, 16, 8, 3) &&
              box_is(&b[2], 446, 0, 16, 8, 3),
          "mode 3: top to bottom, turned, the next line 18 left");
    st.mode = 0;
    n = text_layout("A\r\nB\rC", &st, 0, 0, false, 0, 0, b, 16);
    check(n == 3 && b[1].y == 18 && b[2].y == 36, "CR LF is one new line, a CR alone one too");
    n = text_layout("\x82\xa0" "A\tB", &st, 0, 0, false, 0, 0, b, 16);
    check(n == 3 && box_is(&b[0], 0, 0, 16, 16, 0) && b[1].x == 18 && b[2].x == 28,
          "a Shift-JIS character steps the double-byte width; a tab is skipped");

    /* ClipDraw */
    st = text_style(0, 8, 16, 16, 0, 0, 0xFFFFFFFF, 0);
    n = text_layout("AAAA", &st, 0, 0, true, 20, 40, b, 16);
    check(n == 4 && b[1].x == 8 && b[2].x == 0 && b[2].y == 16 && b[3].x == 8 && b[3].y == 16,
          "clip: a character past the right edge starts the next line");
    n = text_layout("AAAAAA", &st, 0, 0, true, 20, 20, b, 16);
    check(n == 2, "clip: the text ends where a next line wouldn't fit");
    n = text_layout("\x82\xa0\x82\xa0\x81\x42", &st, 0, 0, true, 32, 40, b, 16);
    check(n == 3 && b[2].x == 32 && b[2].y == 0, "clip: the full stop 0x8142 hangs past the edge");
    n = text_layout("\x82\xa0\x82\xa0\x82\xa0", &st, 0, 0, true, 32, 40, b, 16);
    check(n == 3 && b[2].x == 0 && b[2].y == 16, "clip: another character there wraps");
    n = text_layout("A", &st, 0, 0, true, 10, 40, b, 16);
    check(n == 0, "clip: nothing in a box narrower than a double-byte character");
    n = text_layout("AAA", &st, 0, 0, true, 0, 0, b, 16);
    check(n == 3 && b[2].x == 16 && b[2].y == 0, "clip: a size of 0 is no limit");
    st.mode = 1;
    n = text_layout("AAA", &st, 0, 100, true, 20, 40, b, 16);
    check(n == 3 && box_is(&b[0], 0, 92, 16, 8, 1) && box_is(&b[1], 0, 84, 16, 8, 1) &&
              box_is(&b[2], 16, 92, 16, 8, 1),
          "clip, mode 1: w along the text (up), h across the lines (right)");
    st.mode = 3;
    n = text_layout("AAA", &st, 100, 0, true, 20, 40, b, 16);
    check(n == 3 && box_is(&b[1], 84, 8, 16, 8, 3) && box_is(&b[2], 68, 0, 16, 8, 3),
          "clip, mode 3: down the box, the next line left");
    st.mode = 2;
    n = text_layout("AAA", &st, 100, 100, true, 20, 40, b, 16);
    check(n == 3 && box_is(&b[1], 84, 84, 8, 16, 2) && box_is(&b[2], 92, 68, 8, 16, 2),
          "clip, mode 2: leftward, the next line up");

    printf(failures ? "FAIL (%d failed)\n" : "PASS (%d failed)\n", failures);
    return failures ? 1 : 0;
}
