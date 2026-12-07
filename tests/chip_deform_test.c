/* Checks Pull and Drag (src/game/pgchip_deform.c, the game's CPgChipDeform* classes)
 * on small hand-made programs whose result can be worked out by hand from the game's
 * rules (docs/program-format.md, "Pull and Drag"):
 *   - Pull into an empty cell next to the start chip: the chip moves in, its arrow is
 *     turned to keep pointing at the Return under its old cell, and START follows it;
 *   - Drag a chip in the middle of a chain one cell right: the chip moves, the arrow
 *     coming in and the one going out are turned to keep the chain;
 *   - a blank cell with no chip round it offers nothing to pull; a direction that
 *     wasn't offered changes nothing;
 *   - Drag never goes along one of the chip's own arrows (onto the chip it points at).
 * No game files needed (only chips without a branch are used, whose rules need no
 * table from the EBOOT).
 *
 *   chexa-chip-deform-test [-v] */
#include <stdio.h>
#include <string.h>

#include "pgchip_deform.h"

static int g_verbose, g_failures;
static PgDeform g_d;

#define CHECK(cond, ...)                                                                                     \
    do {                                                                                                      \
        if (!(cond)) {                                                                                        \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                       \
            printf(__VA_ARGS__);                                                                              \
            printf("\n");                                                                                     \
            g_failures++;                                                                                     \
        } else if (g_verbose) {                                                                               \
            printf("ok: ");                                                                                   \
            printf(__VA_ARGS__);                                                                              \
            printf("\n");                                                                                     \
        }                                                                                                     \
    } while (0)

enum { UP, UP_RIGHT, RIGHT, DOWN_RIGHT, DOWN, DOWN_LEFT, LEFT, UP_LEFT };
#define PROCESS 0x02 /* a chip with one exit */

static void put(SoftwareDataBase *sw, int x, int y, int type, int exit)
{
    PgChipCommand *c = &sw->main[y * sw->width[0] + x];
    memset(c, 0, sizeof *c);
    c->b[0] = (uint8_t)(type | 0x80);
    c->b[1] = (uint8_t)(exit & 0x0F);
}

static int type_at(const SoftwareDataBase *sw, int x, int y)
{
    return pgchip_type(&sw->main[y * sw->width[0] + x]);
}

static int exit_at(const SoftwareDataBase *sw, int x, int y)
{
    return pgchip_exit(&sw->main[y * sw->width[0] + x]);
}

static void fresh(SoftwareDataBase *sw)
{
    memset(sw, 0, sizeof *sw);
    sw->width[0] = 6;
    sw->start[0] = 0;
}

static void test_pull_start(void)
{
    /* A at (0, 0) = START, its arrow down onto a Return at (0, 1); pull into (1, 0) */
    SoftwareDataBase sw;
    fresh(&sw);
    put(&sw, 0, 0, PROCESS, DOWN);
    put(&sw, 0, 1, PGCHIP_RETURN, 0);
    PgChipArea a = pgchip_area(&sw, 0);
    int n = pgchip_deform_scan(&g_d, &a, 0, 1, 0);
    CHECK(n == 2, "pull at (1, 0): %d directions (left: A, down-left: the Return)", n);
    CHECK(pgchip_deform_ok(&g_d, LEFT), "pull: the chip on the left can come in");
    CHECK(pgchip_deform_ok(&g_d, DOWN_LEFT), "pull: the Return down-left can come in");
    CHECK(!pgchip_deform_ok(&g_d, RIGHT), "pull: nothing on the right");
    CHECK(!pgchip_deform_apply(&g_d, &a, RIGHT), "pull: a direction not offered does nothing");
    CHECK(pgchip_deform_apply(&g_d, &a, LEFT), "pull: A comes in");
    CHECK(type_at(&sw, 1, 0) == PROCESS, "pull: A now at (1, 0) (type %d)", type_at(&sw, 1, 0));
    CHECK(exit_at(&sw, 1, 0) == DOWN_LEFT, "pull: A's arrow turned down-left onto the Return (%d)",
          exit_at(&sw, 1, 0));
    CHECK(type_at(&sw, 0, 0) == 0, "pull: (0, 0) empty now (type %d)", type_at(&sw, 0, 0));
    CHECK(type_at(&sw, 0, 1) == PGCHIP_RETURN, "pull: the Return stays at (0, 1)");
    CHECK(sw.start[0] == 1, "pull: START follows A to column 1 (%d)", sw.start[0]);
}

static void test_drag_chain(void)
{
    /* A (0, 0) START -> B (0, 1) -> Return (0, 2); drag B right to (1, 1) */
    SoftwareDataBase sw;
    fresh(&sw);
    put(&sw, 0, 0, PROCESS, DOWN);
    put(&sw, 0, 1, PROCESS, DOWN);
    put(&sw, 0, 2, PGCHIP_RETURN, 0);
    PgChipArea a = pgchip_area(&sw, 0);
    int n = pgchip_deform_scan(&g_d, &a, 1, 0, 1);
    CHECK(n > 0, "drag B: %d directions", n);
    CHECK(!pgchip_deform_ok(&g_d, UP), "drag B: never onto A, which points at it");
    CHECK(!pgchip_deform_ok(&g_d, DOWN), "drag B: never along its own arrow");
    CHECK(pgchip_deform_ok(&g_d, RIGHT), "drag B: right is offered");
    CHECK(pgchip_deform_apply(&g_d, &a, RIGHT), "drag B right");
    CHECK(type_at(&sw, 1, 1) == PROCESS && exit_at(&sw, 1, 1) == DOWN_LEFT,
          "drag: B at (1, 1) pointing down-left at the Return (type %d, exit %d)", type_at(&sw, 1, 1),
          exit_at(&sw, 1, 1));
    CHECK(type_at(&sw, 0, 0) == PROCESS && exit_at(&sw, 0, 0) == DOWN_RIGHT,
          "drag: A stays, its arrow turned down-right onto B (exit %d)", exit_at(&sw, 0, 0));
    CHECK(type_at(&sw, 0, 1) == 0, "drag: B's old cell is empty (type %d)", type_at(&sw, 0, 1));
    CHECK(type_at(&sw, 0, 2) == PGCHIP_RETURN, "drag: the Return stays");
    CHECK(sw.start[0] == 0, "drag: START stays (%d)", sw.start[0]);
}

static void test_nothing(void)
{
    SoftwareDataBase sw;
    fresh(&sw);
    put(&sw, 0, 0, PROCESS, DOWN);
    put(&sw, 0, 1, PGCHIP_RETURN, 0);
    PgChipArea a = pgchip_area(&sw, 0);
    SoftwareDataBase keep = sw;
    int n = pgchip_deform_scan(&g_d, &a, 0, 4, 4);
    CHECK(n == 0, "pull at (4, 4) with nothing round it: %d directions", n);
    for (int k = 0; k < PGCHIP_DIRS; k++)
        CHECK(!pgchip_deform_apply(&g_d, &a, k), "pull at (4, 4): direction %d does nothing", k);
    CHECK(!memcmp(&keep, &sw, sizeof sw), "pull at (4, 4): the program is unchanged");
    CHECK(pgchip_deform_scan(&g_d, &a, 0, 6, 0) == -1, "a cell off the area can't be scanned");
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            g_verbose = 1;
    test_pull_start();
    test_drag_chain();
    test_nothing();
    if (g_failures) {
        printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    printf("chip deform: all checks passed\n");
    return 0;
}
