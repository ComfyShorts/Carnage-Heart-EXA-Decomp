/* The battle menu's rules that need no picture (battle_pause.c):
 *   - Battle Speed (CBattleScene update at 0x08865100): steps per update for Normal,
 *     Slow (one when 0.1 s has gone by), Frame (0.5 s) and Fast (1/30 s steps, 30 per
 *     drawn frame in the port).
 *   - The menu's rows (FUN_0882c210): the battle kind's mask from the EBOOT AND the
 *     save's battle menu limits. Needs the EBOOT for the masks (orig/EBOOT.elf or
 *     --elf); without it only the speed checks run.
 *
 *   chexa-battle-speed-test [--elf EBOOT.elf] [-v] */
#include <stdio.h>
#include <string.h>

#include "battle_pause.h"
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

/* Steps over `frames` updates of dt. */
static int run(int speed, float dt, int frames, float *last_dt)
{
    BattleSpeedClock c = {0};
    int total = 0;
    for (int i = 0; i < frames; i++)
        total += battle_speed_steps(speed, dt, &c, last_dt);
    return total;
}

int main(int argc, char **argv)
{
    const char *elf = "orig/EBOOT.elf"; /* the owner's copy, if there */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = 1;
    }
    const float dt = 1.0f / 30.0f; /* a battle update: two vertical blanks */
    float sdt = 0.0f;

    CHECK(run(BSPEED_NORMAL, dt, 90, &sdt) == 90 && sdt == dt, "Normal: 90 steps of dt in 90 updates");
    /* port: --fixed-step (battle_pause.h) */
    g_battle_fixed_step = true;
    CHECK(run(BSPEED_NORMAL, 1.0f / 60.0f, 600, &sdt) == 300 && sdt == BATTLE_FIXED_STEP,
          "fixed step at 60 fps: 300 steps of 1/30 s in 10 s");
    CHECK(run(BSPEED_NORMAL, 1.0f / 30.0f, 300, &sdt) == 300, "fixed step at 30 fps: one step an update");
    CHECK(run(BSPEED_NORMAL, 1.0f / 144.0f, 1440, &sdt) == 300, "fixed step at 144 fps: 300 steps in 10 s");
    CHECK(run(BSPEED_NORMAL, 0.5f, 1, &sdt) == BATTLE_FIXED_MAX, "fixed step after a 0.5 s stall: at most %d steps",
          BATTLE_FIXED_MAX);
    g_battle_fixed_step = false;
    /* Slow: the wait has to pass 0.1 s, so every 4th update at 30 a second */
    CHECK(run(BSPEED_SLOW, dt, 4, &sdt) == 1, "Slow: the first step on the 4th update");
    CHECK(run(BSPEED_SLOW, dt, 3, &sdt) == 0, "Slow: none in the first 3 updates");
    CHECK(run(BSPEED_SLOW, dt, 120, &sdt) == 30 && sdt == dt, "Slow: 30 steps in 120 updates (quarter speed)");
    /* Frame: past 0.5 s, so every 16th update */
    CHECK(run(BSPEED_FRAME, dt, 16, &sdt) == 1, "Frame: the first step on the 16th update");
    CHECK(run(BSPEED_FRAME, dt, 15, &sdt) == 0, "Frame: none in the first 15 updates");
    CHECK(run(BSPEED_FRAME, dt, 160, &sdt) == 10, "Frame: 10 steps in 160 updates");
    /* Fast: 1/30 s steps, 30 per drawn frame */
    CHECK(run(BSPEED_FAST, dt, 1, &sdt) == 30 && sdt > 0.0333f && sdt < 0.0334f, "Fast: 30 steps of 1/30 s");
    /* changing speed drops what Slow had waited */
    {
        BattleSpeedClock c = {0};
        battle_speed_steps(BSPEED_SLOW, dt, &c, &sdt);
        battle_speed_steps(BSPEED_SLOW, dt, &c, &sdt);
        battle_speed_steps(BSPEED_NORMAL, dt, &c, &sdt);
        CHECK(c.acc == 0.0f, "Normal clears Slow's wait");
    }

    if (elf && gamedata_open(elf)) {
        int all[BMENU_TYPES], none[BMENU_TYPES];
        for (int t = 0; t < BMENU_TYPES; t++) {
            all[t] = 1;
            none[t] = 0;
        }
        uint32_t test = battle_menu_row_mask(BKIND_TEST, all);
        uint32_t arena = battle_menu_row_mask(BKIND_ARENA, all);
        uint32_t mission = battle_menu_row_mask(BKIND_MISSION, all);
        CHECK(test == 0xFFFF, "Test Program: types 0-15 (Restart, End Battle), got %#x", (unsigned)test);
        CHECK((arena & 1u << BMENU_QUIT) && !(arena & 1u << BMENU_RESTART), "Arena: Quit, no Restart (%#x)",
              (unsigned)arena);
        CHECK((mission & 1u << BMENU_QUIT) && !(mission & 1u << BMENU_END), "Mission: Quit, no End Battle (%#x)",
              (unsigned)mission);
        CHECK(battle_menu_row_mask(BKIND_TEST, none) == 0, "no limits unlocked: no rows");
        /* the owner's PPSSPP screenshot: Camera, Radar, Radar Level, Time, Software,
         * Speed, Replay Camera, Restart, End Battle */
        int shot[BMENU_TYPES] = {0};
        static const int k_shown[] = {0, 1, 2, 3, 7, 11, 13, 14, 15};
        for (size_t i = 0; i < sizeof k_shown / sizeof k_shown[0]; i++)
            shot[k_shown[i]] = 1 + (k_shown[i] == 1 || k_shown[i] == 2 || k_shown[i] == 13);
        CHECK(battle_menu_row_mask(BKIND_TEST, shot) == 0xE88F, "the screenshot's 9 rows (%#x)",
              (unsigned)battle_menu_row_mask(BKIND_TEST, shot));
    } else {
        printf("note: no EBOOT at %s, the row checks were skipped\n", elf);
    }

    printf(failures ? "FAILED\n" : "OK\n");
    return failures ? 1 : 0;
}
