/* Battle HUD rules that don't need a picture (battle.c):
 *   - the OKE radar's zoom level (CIndicatorRadarOke::Update FUN_0890dfa8), from the
 *     level table at 0x08bf4100 ({range, low, high}: 80 0 80, 160 70 160, 320 140 320,
 *     640 280 inf). Without the EBOOT the port's fallback copy of those numbers is
 *     used; with --elf the game's own table is read.
 *
 *   chexa-hud-test [--elf EBOOT.elf] [-v] */
#include <stdio.h>
#include <string.h>

#include "battle.h"
#include "gamedata.h"

static int failures, verbose;

#define CHECK(cond, ...)                                     \
    do {                                                     \
        if (!(cond))                                         \
            failures++;                                      \
        if (!(cond) || verbose) {                            \
            printf((cond) ? "ok    " : "FAIL  ");            \
            printf(__VA_ARGS__);                             \
            printf("\n");                                    \
        }                                                    \
    } while (0)

int main(int argc, char **argv)
{
    const char *elf = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = 1;
    }
    if (elf && !gamedata_open(elf))
        printf("note: %s not loaded, using the fallback table\n", elf);

    /* first pick: the highest level whose low..high holds d */
    CHECK(battle_radar_pick_level(-1, 50.0f, 0) == 0, "first pick at 50 m: level 0 (LV01)");
    CHECK(battle_radar_pick_level(-1, 75.0f, 0) == 1, "first pick at 75 m: level 1 (70..160 holds it)");
    CHECK(battle_radar_pick_level(-1, 150.0f, 0) == 2, "first pick at 150 m: level 2 (140..320)");
    CHECK(battle_radar_pick_level(-1, 500.0f, 0) == 3, "first pick at 500 m: level 3");
    /* afterwards: one step at a time, with the overlap as hysteresis */
    CHECK(battle_radar_pick_level(1, 75.0f, 0) == 1, "level 1 at 75 m stays");
    CHECK(battle_radar_pick_level(1, 65.0f, 0) == 0, "level 1 at 65 m (under 70) steps down");
    CHECK(battle_radar_pick_level(1, 170.0f, 0) == 2, "level 1 at 170 m (over 160) steps up");
    CHECK(battle_radar_pick_level(0, 500.0f, 0) == 1, "level 0 at 500 m steps up one level only");
    CHECK(battle_radar_pick_level(3, 5000.0f, 0) == 3, "level 3 never goes higher");
    CHECK(battle_radar_pick_level(0, 0.0f, 0) == 0, "level 0 never goes lower");
    /* display setting 2 fixes it */
    CHECK(battle_radar_pick_level(-1, 500.0f, 1) == 0, "setting 2 = 1 fixes level 0");
    CHECK(battle_radar_pick_level(0, 500.0f, 3) == 2, "setting 2 = 3 fixes level 2");

    printf(failures ? "FAILED\n" : "OK\n");
    return failures ? 1 : 0;
}
