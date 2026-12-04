/* The title bands (menu_title.c, CMenuTitleWnd). Checks, without the game files:
 *   - one title drops in from y -24 to 0 at x -30 in 0.1 s;
 *   - a push moves the older band 14 right and 3 up, then the new one drops in; at
 *     rest band i of n is at ((n - 1 - i) * 14 - 30, -(n - 1 - i) * 3);
 *   - the same text and colour as the top is not a new band;
 *   - a pop waits 3 frames, the top rises to -24 and goes, the rest close up;
 *   - a list with another root starts again from empty (the game's clear);
 *   - the same count with other titles is put in place at once.
 *
 *   chexa-menu-title-test [-v] */
#include <stdio.h>
#include <string.h>

#include "menu_title.h"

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

static int count(void)
{
    int n = 0;
    while (menu_title_shown(n, NULL, NULL, NULL, NULL))
        n++;
    return n;
}

static void at(int i, int *x, int *y)
{
    *x = *y = 9999;
    menu_title_shown(i, x, y, NULL, NULL);
}

/* Run until nothing moves (at most 2 s). */
static void settle(const MenuTitle *t, int n)
{
    for (int f = 0; f < 120; f++)
        menu_title_update(t, n, 1);
}

int main(int argc, char **argv)
{
    verbose = argc > 1 && strcmp(argv[1], "-v") == 0;
    MenuTitle t[4] = {{"Battle Mode", 7}, {"OKE Configuration", 2}, {"Hardware", 2}, {"Weapon 1", 2}};
    int x, y;

    menu_title_reset();
    menu_title_update(t, 1, 0);
    CHECK(count() == 1, "a push shows the band at once (count %d)", count());
    at(0, &x, &y);
    CHECK(x == -30 && y == -24, "the first band starts at (-30, -24): (%d, %d)", x, y);
    menu_title_update(t, 1, 3);
    at(0, &x, &y);
    CHECK(y > -24 && y < 0, "after 3 frames it is on its way down: y %d", y);
    settle(t, 1);
    at(0, &x, &y);
    CHECK(x == -30 && y == 0, "at rest the band is at (-30, 0): (%d, %d)", x, y);

    menu_title_update(t, 2, 0);
    at(0, &x, &y);
    CHECK(count() == 2 && x == -30 && y == 0, "a push: the old band starts where it was (%d, %d)", x, y);
    at(1, &x, &y);
    CHECK(y == -24, "... and the new one waits above the screen: y %d", y);
    settle(t, 4);
    settle(t, 4);
    CHECK(count() == 4, "pushes go one at a time up to 4 bands: %d", count());
    for (int i = 0; i < 4; i++) {
        at(i, &x, &y);
        int d = 3 - i;
        CHECK(x == d * 14 - 30 && y == -d * 3, "band %d at rest at (%d, %d): (%d, %d)", i, d * 14 - 30, -d * 3, x, y);
    }

    MenuTitle dup[5] = {t[0], t[1], t[2], t[3], {"Weapon 1", 2}};
    settle(dup, 4);
    CHECK(count() == 4, "the top's own title again is no new band: %d", count());

    menu_title_update(t, 3, 0);
    menu_title_update(t, 3, 3);
    at(3, &x, &y);
    CHECK(count() == 4 && y == 0, "a pop waits 3 frames first: y %d", y);
    menu_title_update(t, 3, 3);
    at(3, &x, &y);
    CHECK(y < 0, "... then the top band rises: y %d", y);
    settle(t, 3);
    CHECK(count() == 3, "... and goes: %d bands", count());
    at(0, &x, &y);
    CHECK(x == 2 * 14 - 30 && y == -6, "the rest close up: band 0 at (%d, %d)", x, y);

    MenuTitle other[2] = {{"Story Mode", 0}, {"OKE Configuration", 2}};
    menu_title_update(other, 2, 0);
    CHECK(count() == 1, "another root starts from empty, one push at a time: %d", count());
    settle(other, 2);
    CHECK(count() == 2, "... up to the 2 titles: %d", count());

    MenuTitle swap[2] = {{"Story Mode", 0}, {"Shop", 5}};
    menu_title_update(swap, 2, 0);
    const char *text = NULL;
    int colour = -1;
    menu_title_shown(1, NULL, NULL, &colour, &text);
    CHECK(text && strcmp(text, "Shop") == 0 && colour == 5, "the same count, other titles: in place at once (%s, %d)",
          text ? text : "-", colour);

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
