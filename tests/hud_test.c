/* Battle HUD rules that don't need a picture (battle.c):
 *   - the OKE radar's zoom level (CIndicatorRadarOke::Update FUN_0890dfa8), from the
 *     level table at 0x08bf4100 ({range, low, high}: 80 0 80, 160 70 160, 320 140 320,
 *     640 280 inf). Without the EBOOT the port's fallback copy of those numbers is
 *     used; with --elf the game's own table is read.
 *   - which OKEs the marker badges (CIndicatorMarker draw FUN_089056a0): opponents,
 *     then the watched OKE's team, without its lock target and the scene's pad OKE
 *     (FUN_0885fd78); the watched OKE itself, unless it's the pad OKE, with bs_mark3.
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

    /* the model's heat colour (FUN_08851d30): white below 70%, orange (255, 128, 0)
     * at 100% and over, the shield's 0xffffc0c0 over both */
    CHECK(battle_oke_tint(0.0f, false) == 0xFFFFFFFFu, "heat 0 percent: white");
    CHECK(battle_oke_tint(0.69f, false) == 0xFFFFFFFFu, "heat 69 percent: white");
    CHECK(battle_oke_tint(0.7f, false) == 0xFFFFFFFFu, "heat 70 percent: still white (t 0)");
    CHECK(battle_oke_tint(0.85f, false) == 0xFF7FBFFFu, "heat 85 percent: half way (R 255, G 191, B 127)");
    CHECK(battle_oke_tint(1.0f, false) == 0xFF0080FFu, "heat 100 percent: orange (R 255, G 128, B 0)");
    CHECK(battle_oke_tint(1.2f, false) == 0xFF0080FFu, "heat 120 percent: stays orange");
    CHECK(battle_oke_tint(1.0f, true) == 0xFFFFC0C0u, "shield over heat: 0xffffc0c0");

    {
        /* 2 v 2: OKEs 0, 1 on side 0, OKEs 2, 3 on side 1 */
        int side[4] = {0, 0, 1, 1}, list[8], self, n;
        bool shown[4] = {true, true, true, true};
        /* a CPU battle (no pad OKE) watching OKE 0, locked on 2 */
        n = battle_marker_pick(4, side, shown, 0, 2, -1, 0, list, &self);
        CHECK(n == 1 && list[0] == 3 && self == -1, "opponents: OKE 3 only (2 is the lock target)");
        n = battle_marker_pick(4, side, shown, 0, 2, -1, 1, list, &self);
        CHECK(n == 2 && list[0] == 0 && list[1] == 1 && self == 0,
              "team: the watched OKE 0 and OKE 1, bs_mark3 on OKE 0");
        /* the player drives OKE 0 and watches it */
        n = battle_marker_pick(4, side, shown, 0, -1, 0, 1, list, &self);
        CHECK(n == 1 && list[0] == 1 && self == -1, "pad OKE watched: no badge, no bs_mark3 on it");
        /* the player drives OKE 0 and watches team-mate 1 */
        n = battle_marker_pick(4, side, shown, 1, -1, 0, 1, list, &self);
        CHECK(n == 1 && list[0] == 1 && self == 0, "watching mate 1: its badge with bs_mark3, none on pad OKE 0");
        /* watching an opponent: its team is the marker's team */
        n = battle_marker_pick(4, side, shown, 2, -1, 0, 0, list, &self);
        CHECK(n == 1 && list[0] == 1 && self == -1, "watching OKE 2: the other side minus pad OKE 0 = OKE 1");
        n = battle_marker_pick(4, side, shown, 2, -1, 0, 1, list, &self);
        CHECK(n == 2 && list[0] == 2 && list[1] == 3 && self == 0, "watching OKE 2: its team, bs_mark3 on 2");
        /* a wrecked OKE isn't on the list */
        shown[1] = false;
        n = battle_marker_pick(4, side, shown, 0, -1, -1, 1, list, &self);
        CHECK(n == 1 && list[0] == 0 && self == 0, "OKE 1 gone: only the watched OKE 0");
    }
    printf(failures ? "FAILED\n" : "OK\n");
    return failures ? 1 : 0;
}
