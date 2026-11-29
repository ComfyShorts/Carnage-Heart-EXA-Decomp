/* The PC port's zoom levels for Software Setup's chip grid (oke_soft.c; the game has
 * only its 100 % view, see docs/DESIGN.md "zoom levels"). Checks, without the game
 * files:
 *   - the grid's size at 100 % for each CPU class's program (4, 6, 10, 15 + 7 + 7);
 *   - the Fit scale puts the whole grid inside the space Fit uses (296 x 202 when the
 *     mini-map is narrower than the status box) and never zooms in past 100 %;
 *   - SELECT's cycle: every level for a 15 x 15 program, the fixed levels smaller than
 *     Fit skipped for a small one, and back to 100 % after Fit.
 *
 *   chexa-soft-zoom-test [-v] */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "oke_soft.h"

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

/* The space Fit uses on a 480 x 272 screen: x 4 to the status box (480 - 172 - 4),
 * y 24 (under the title band) to 226 (the help line). */
#define BOX_W (480 - 172 - 4 - 4 - 4)
#define BOX_H (226 - 24)

static void cycle(const char *name, int main, int sub1, int sub2, const int *want, int n)
{
    int w, h;
    soft_grid_px(main, sub1, sub2, &w, &h);
    float fit = soft_zoom_fit(w, h, BOX_W, BOX_H);
    CHECK(w * fit <= BOX_W + 0.5f && h * fit <= BOX_H + 0.5f, "%s: grid %d x %d at Fit %.3f is %.0f x %.0f, inside %d x %d",
          name, w, h, fit, w * fit, h * fit, BOX_W, BOX_H);
    char got[64] = "", exp[64] = "";
    int level = 0;
    for (int i = 0; i < n; i++) {
        level = soft_zoom_next(level, fit);
        snprintf(got + strlen(got), sizeof got - strlen(got), " %s", soft_zoom_label(level));
        snprintf(exp + strlen(exp), sizeof exp - strlen(exp), " %s", soft_zoom_label(want[i]));
    }
    CHECK(!strcmp(got, exp), "%s: SELECT from 100%% goes%s (want%s)", name, got, exp);
    for (int l = 0; l < SOFT_ZOOM_LEVELS; l++) {
        float s = soft_zoom_scale(l, fit);
        CHECK(s >= fit - 1e-6f && s <= 1.0f, "%s: level %s scale %.3f is between Fit and 1", name, soft_zoom_label(l), s);
    }
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            verbose = 1;

    int w, h;
    soft_grid_px(4, 0, 0, &w, &h);
    CHECK(w == 400 && h == 400, "4 x 4: %d x %d (want 400 x 400: 0x50 a cell + 0x10 + 2 x 0x20)", w, h);
    soft_grid_px(15, 7, 7, &w, &h);
    CHECK(w == 1280 + 640 && h == 1280, "15 + 7 + 7: %d x %d (want 1920 x 1280)", w, h);

    CHECK(soft_zoom_fit(100, 100, 480, 272) == 1.0f, "a grid smaller than the box stays at 100%%");
    CHECK(soft_zoom_scale(0, 0.2f) == 1.0f, "level 0 is the game's 100%%");
    CHECK(soft_zoom_scale(SOFT_ZOOM_FIT, 0.2f) == 0.2f, "Fit is the fit scale");
    CHECK(soft_zoom_scale(3, 0.5f) == 0.5f, "a fixed level smaller than Fit draws at Fit");

    static const int big[] = {1, 2, 3, SOFT_ZOOM_FIT, 0, 1};
    cycle("15 + 7 + 7", 15, 7, 7, big, 6);
    static const int ten[] = {1, 2, 3, SOFT_ZOOM_FIT, 0};
    cycle("10 x 10", 10, 0, 0, ten, 5);
    static const int six[] = {1, 2, SOFT_ZOOM_FIT, 0};
    cycle("6 x 6", 6, 0, 0, six, 4);
    static const int four[] = {1, SOFT_ZOOM_FIT, 0};
    cycle("4 x 4", 4, 0, 0, four, 3);

    printf("%s: %d failure(s)\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
