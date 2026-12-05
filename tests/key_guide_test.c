/* The button guide's layout (key_guide.c, CKeyGuideWnd). Checks, without the game
 * files (every button 21 x 21 then):
 *   - the letters name the game's key types (FUN_08919c04), in both cases;
 *   - "#aRotate Camera  #h#jChange Menu" (CHardString 0xC2): the stick at (x, y),
 *     its text right after it 5 px lower, then Left and Right one after the other
 *     (each "#x" is a group of one), then their text;
 *   - "#2hj": a group of two, the last button first at the group's right, the first
 *     2/3 of a button to its left and 2 px higher (a tenth of 21);
 *   - "#!" greys the text.
 *
 *   chexa-key-guide-test [-v] */
#include <stdio.h>
#include <string.h>

#include "key_guide.h"
#include "ui.h"

static int failures, verbose;

#define CHECK(cond, ...)                \
    do {                                \
        if (!(cond)) {                  \
            failures++;                 \
            printf("FAIL  ");           \
        } else if (verbose) {           \
            printf("ok    ");           \
        }                               \
        if (!(cond) || verbose) {       \
            printf(__VA_ARGS__);        \
            printf("\n");               \
        }                               \
    } while (0)

int main(int argc, char **argv)
{
    verbose = argc > 1 && !strcmp(argv[1], "-v");
    CHECK(key_guide_type('o') == KEY_CIRCLE && key_guide_type('X') == KEY_CROSS, "o / X");
    CHECK(key_guide_type('a') == KEY_ANALOG && key_guide_type('h') == KEY_LEFT && key_guide_type('j') == KEY_RIGHT,
          "a h j");
    CHECK(key_guide_type('k') == KEY_UP && key_guide_type('g') == KEY_DOWN && key_guide_type('q') == -1, "k g q");

    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    KeyGuideItem it[16];
    const char *text = "#aRotate Camera\x81\x40#h#jChange Menu";
    int n = key_guide_layout(text, &st, 1, 0xCE, it, 16);
    CHECK(n == 5, "0xC2: %d items (stick, text, left, right, text)", n);
    if (n == 5) {
        char first[64];
        snprintf(first, sizeof first, "%.*s", it[1].len, it[1].text);
        int tw = ui_text_width(first, &st);
        CHECK(it[0].key == KEY_ANALOG && it[0].x == 1 && it[0].y == 0xCE, "stick at (%d, %d)", it[0].x, it[0].y);
        CHECK(it[1].key == -1 && it[1].x == 1 + 21 && it[1].y == 0xCE + 5 && !strcmp(first, "Rotate Camera\x81\x40"),
              "text at (%d, %d)", it[1].x, it[1].y);
        CHECK(it[2].key == KEY_LEFT && it[2].x == 1 + 21 + tw && it[2].y == 0xCE, "left at (%d, %d)", it[2].x, it[2].y);
        CHECK(it[3].key == KEY_RIGHT && it[3].x == 1 + 21 + tw + 21, "right at %d", it[3].x);
        CHECK(it[4].key == -1 && it[4].x == 1 + 21 + tw + 42 && it[4].len == 11, "Change Menu at %d", it[4].x);
    }

    n = key_guide_layout("#2hjBoth", &st, 0, 0, it, 16);
    CHECK(n == 3, "#2hj: %d items", n);
    if (n == 3) {
        int gw = 21 * 2 / 3 + 21;
        CHECK(it[0].key == KEY_RIGHT && it[0].x == gw - 21 && it[0].y == 0, "right first at (%d, %d)", it[0].x,
              it[0].y);
        CHECK(it[1].key == KEY_LEFT && it[1].x == gw - 21 - 14 && it[1].y == -2, "left at (%d, %d)", it[1].x,
              it[1].y);
        CHECK(it[2].x == gw, "text at %d", it[2].x);
    }

    n = key_guide_layout("#!oNo", &st, 0, 0, it, 16);
    CHECK(n == 2 && it[1].greyed && !it[0].greyed, "#! greys the text");

    printf("%s\n", failures ? "FAILED" : "all ok");
    return failures != 0;
}
