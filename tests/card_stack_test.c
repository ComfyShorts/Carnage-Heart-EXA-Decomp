/* The carousel lists' 3D card stacks (ui_card_stack_rects, FUN_08aceeb4 /
 * FUN_08940eb4). Without the game files: the card picture sizes are passed in
 * (0x2F1 is 216 x 88, 0x34 288 x 96 in the owner's game). Checks:
 *   - Select Match Card with 16 cards at the top: 14 cards after the two shown
 *     and the faded third row, drawn from the last (farthest, top left) on; the
 *     first one at (205, 186), as the owner's PPSSPP shot has it (205, 185);
 *   - each next card lower and further right (nearer the camera);
 *   - Matchmaking's Select Team (16 teams): the first at (146, 193), the shot
 *     (146, 196);
 *   - two teams: no stack; scrolled down 2 rows: one card before the list,
 *     its lower part showing at the screen's top (not checked against PPSSPP).
 *
 *   chexa-card-stack-test [-v] */
#include <stdio.h>
#include <stdlib.h>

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
    verbose = argc > 1;
    int r[64][4];
    static const UiCardStack match = {0x2F1, 0xFC, 0xE2, 0x53, 2, -1.07f, -0.77f, 1.0f, 0x624};
    int n = ui_card_stack_rects(&match, 216, 88, 16, 0, r, 64);
    CHECK(n == 13, "match cards: %d drawn (cards 15 .. 3)", n);
    CHECK(abs(r[0][0] - 205) <= 1 && abs(r[0][1] - 186) <= 1, "match: first at (%d, %d)", r[0][0], r[0][1]);
    int ok = 1;
    for (int i = 1; i < n; i++)
        ok &= r[i][0] >= r[i - 1][0] && r[i][1] > r[i - 1][1] && r[i][2] >= r[i - 1][2];
    CHECK(ok, "match: each next card lower, further right and wider");

    static const UiCardStack team = {0x34, 0xBE, 0xE2, 0x68, 2, -0.9f, -0.95f, 0.7f, 0x624};
    n = ui_card_stack_rects(&team, 288, 96, 16, 0, r, 64);
    CHECK(n == 13, "teams: %d drawn", n);
    CHECK(abs(r[0][0] - 146) <= 1 && abs(r[0][1] - 193) <= 1, "teams: first at (%d, %d)", r[0][0], r[0][1]);
    n = ui_card_stack_rects(&team, 288, 96, 2, 0, r, 64);
    CHECK(n == 0, "two teams: no stack (%d)", n);
    n = ui_card_stack_rects(&team, 288, 96, 4, 2, r, 64);
    CHECK(n == 1 && r[0][1] < 0 && r[0][1] + r[0][3] > 0, "scrolled down 2: one card before, peeking in at the top (%d: y %d h %d)", n, r[0][1], r[0][3]);

    printf("%s\n", failures ? "card stack: FAILED" : "card stack: ok");
    return failures != 0;
}
