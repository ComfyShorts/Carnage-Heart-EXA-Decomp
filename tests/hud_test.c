/* Battle HUD rules that don't need a picture (battle.c):
 *   - the OKE radar's zoom level (CIndicatorRadarOke::Update FUN_0890dfa8), from the
 *     level table at 0x08bf4100 ({range, low, high}: 80 0 80, 160 70 160, 320 140 320,
 *     640 280 inf). Without the EBOOT the port's fallback copy of those numbers is
 *     used; with --elf the game's own table is read.
 *   - which OKEs the marker badges (CIndicatorMarker draw FUN_089056a0): opponents,
 *     then the watched OKE's team, without its lock target and the scene's pad OKE
 *     (FUN_0885fd78); the watched OKE itself, unless it's the pad OKE, with bs_mark3.
 *   - CIndicatorWarning's lists and sounds
 *     (battle_warning.c).
 *   - CIndicatorWeaponName's swap (battle_weapon_name.c, FUN_08914470 / FUN_0891464c):
 *     no swap on the first OKE or a new OKE, the old name sliding down and out while
 *     the new one slides in over the swap's length, the rest place y 156.
 *   - CIndicatorDamageConsole's lines (battle_damage_list.c, FUN_08902674): HIT for
 *     the attacker, DAMAGE for the OKE hit, added to the last line within 1/3 s,
 *     at most 9999, 9 lines a ring.
 *
 *   chexa-hud-test [--elf EBOOT.elf] [-v] */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "battle.h"
#include "battle_alert.h"
#include "battle_warning.h"
#include "battle_weapon_name.h"
#include "battle_damage_list.h"
#include "gamedata.h"
#include "pgchip_edit.h"

static int failures, verbose;
static int sounds[64], n_sounds;
static void rec_sound(int se)
{
    if (n_sounds < 64)
        sounds[n_sounds++] = se;
}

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


static void warning_checks(void)
{
    static Battle b;
    static BattleWarning w;
    const float dt = 1.0f / 30.0f;
    memset(&b, 0, sizeof b);
    b.count = 2;
    for (int i = 0; i < 2; i++) {
        b.oke[i].index = i;
        b.oke[i].hp = b.oke[i].hp_max = 1000;
        b.oke[i].heat_max = 1000;
        b.oke[i].energy = b.oke[i].energy_max = 1000.0f;
    }
    battle_warning_reset(&w);
    /* an empty weapon 2 on the watched OKE: one short warning, row 2, its sound (20)
     * once the 0.2 s clock allows */
    for (int f = 0; f < 10; f++)
        battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    n_sounds = 0;
    b.oke[0].ev_empty[2]++;
    battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    CHECK(w.n_short[0] == 1 && battle_warning_short_row(&w.shorts[0][0]) == 2 && n_sounds == 0,
          "empty weapon 3 (slot 2): one short warning, row 2, no sound yet (%d, %d)", w.n_short[0], n_sounds);
    battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    CHECK(n_sounds == 1 && sounds[0] == 20, "its sound next update: SE 20 (%d sounds)", n_sounds);
    /* shown 0.25 s, hidden 0.15, shown 1.5, fade 0.25: gone after about 2.15 s */
    int hidden = 0, gone_at = -1;
    for (int f = 0; f < 90 && gone_at < 0; f++) {
        battle_warning_update(&w, &b, 0, false, dt, rec_sound);
        if (w.n_short[0] && w.shorts[0][0].state == 3)
            hidden++;
        if (!w.n_short[0])
            gone_at = f;
    }
    CHECK(hidden >= 4 && hidden <= 6, "the blink: hidden for %d updates (0.15 s)", hidden);
    CHECK(gone_at >= 60 && gone_at <= 66, "gone after %d more updates (about 2.1 s)", gone_at);
    /* a broken weapon is registered as kind 0 too (FUN_08911988), a part without a
     * weapon as kind 2 (row 10); at most 5, the oldest goes */
    b.oke[0].ev_broken[1]++;
    b.oke[0].ev_shield++;
    battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    CHECK(w.n_short[0] == 2 && battle_warning_short_row(&w.shorts[0][0]) == 10 &&
              battle_warning_short_row(&w.shorts[0][1]) == 1,
          "part report first (row 10), then broken slot 1 as row 1 (NoAMO, as the game)");
    for (int i = 0; i < 5; i++)
        b.oke[0].ev_empty[i]++;
    battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    CHECK(w.n_short[0] == 5 && battle_warning_short_row(&w.shorts[0][0]) == 0 &&
              battle_warning_short_row(&w.shorts[0][4]) == 4,
          "7 warnings: only the newest 5 kept (%d)", w.n_short[0]);
    /* eternal: over heat on, its sound 23; the enemy's low HP shows on its own list
     * without a sound */
    battle_warning_reset(&w);
    n_sounds = 0;
    b.oke[0].heat = 1001;
    b.oke[1].hp = 100;
    for (int f = 0; f < 50; f++)
        battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    CHECK(w.n_eternal[0] == 1 && w.eternal[0][0].type == WARN_OVER_HEAT && w.n_eternal[1] == 1 &&
              w.eternal[1][0].type == WARN_DAMAGE_LIMIT,
          "heat 100.1%%: OVER HEAT on ours, DAMAGE LIMIT on the enemy's list");
    CHECK(n_sounds == 1 && sounds[0] == 23, "one over-heat sound (23) after 1.5 s (%d)", n_sounds);
    b.oke[0].heat = 1000;
    battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    CHECK(w.n_eternal[0] == 0, "heat back to 100%%: OVER HEAT off (only over 100%% counts)");
    /* all four: the last true one in the game's order (energy, heat, HP, out) sounds */
    battle_warning_reset(&w);
    n_sounds = 0;
    b.oke[0].heat = 1200;
    b.oke[0].energy = 10.0f;
    b.oke[0].hp = 100;
    b.oke[0].out_time = 1.0f;
    for (int f = 0; f < 46; f++)
        battle_warning_update(&w, &b, 0, false, dt, rec_sound);
    CHECK(w.n_eternal[0] == 4 && w.eternal[0][0].type == WARN_ENERGY_EMPTY && w.eternal[0][3].type == 0,
          "all four listed in the game's order: ENERGY EMPTY first, OUT OF FIELD last");
    CHECK(n_sounds == 1 && sounds[0] == 26, "the out-of-field sound (26) wins");
    /* Abnormal Status Warning off: no sounds */
    battle_warning_reset(&w);
    n_sounds = 0;
    for (int f = 0; f < 100; f++)
        battle_warning_update(&w, &b, 0, true, dt, rec_sound);
    CHECK(n_sounds == 0 && w.n_eternal[0] == 4, "warnings off: listed but silent");
}

static void weapon_name_checks(void)
{
    WeaponName w;
    WeaponNameRow r[2];
    const float dur = 0.15f, dt = 1.0f / 30.0f;
    const unsigned mounts = 0x7; /* slots 0-2 have mounts */
    weapon_name_reset(&w);
    /* the first update takes the slot without a swap: one row at rest */
    weapon_name_update(&w, 0, 1, mounts, dur, dt);
    int n = weapon_name_rows(&w, 1, mounts, r);
    CHECK(n == 1 && r[0].slot == 1 && r[0].alpha == 1.0f && r[0].y == 156, "first OKE: slot 1 at rest, y 156 alpha 1");
    /* Start Reticle readies slot 2: the swap starts at v 0 */
    weapon_name_update(&w, 0, 2, mounts, dur, dt);
    n = weapon_name_rows(&w, 2, mounts, r);
    CHECK(n == 2 && r[0].slot == 1 && r[0].alpha == 1.0f && r[0].y == 156 && r[1].slot == 2 && r[1].alpha == 0.0f &&
              r[1].y == 148,
          "swap start: old slot 1 at 156 alpha 1, new slot 2 at 148 alpha 0");
    /* one update later: t = 1/30, v = e^-4 + 1 - e^(-4 t / 0.15) */
    weapon_name_update(&w, 0, 2, mounts, dur, dt);
    float v = expf(-4.0f) + 1.0f - expf(-4.0f * dt / dur);
    n = weapon_name_rows(&w, 2, mounts, r);
    CHECK(n == 2 && fabsf(r[1].alpha - v) < 1e-6f && r[1].y == (int)(v * 8.0f + 148.0f) &&
              fabsf(r[0].alpha - (1.0f - v)) < 1e-6f && r[0].y == (int)(v * 8.0f + 156.0f),
          "swap at 1/30 s: v %.3f, new y %d, old y %d", v, n == 2 ? r[1].y : -1, n == 2 ? r[0].y : -1);
    /* past the length: v 1 (new at 156, old gone to alpha 0 at 164), then the next update ends it */
    for (int i = 0; i < 4; i++)
        weapon_name_update(&w, 0, 2, mounts, dur, dt);
    n = weapon_name_rows(&w, 2, mounts, r);
    CHECK(n == 2 && r[1].alpha == 1.0f && r[1].y == 156 && r[0].alpha == 0.0f && r[0].y == 164,
          "swap at 0.167 s: new at 156, old at 164 alpha 0");
    weapon_name_update(&w, 0, 2, mounts, dur, dt);
    n = weapon_name_rows(&w, 2, mounts, r);
    CHECK(n == 1 && r[0].slot == 2 && r[0].y == 156 && r[0].alpha == 1.0f, "after the swap: only slot 2, at rest");
    /* no slot readied: the old name fades, nothing new */
    weapon_name_update(&w, 0, -1, mounts, dur, dt);
    n = weapon_name_rows(&w, -1, mounts, r);
    CHECK(n == 1 && r[0].slot == 2 && r[0].alpha == 1.0f, "slot 2 -> none: only the old name, fading from 1");
    /* from none to slot 0: no old name (the old slot was -1) */
    for (int i = 0; i < 6; i++)
        weapon_name_update(&w, 0, -1, mounts, dur, dt);
    weapon_name_update(&w, 0, 0, mounts, dur, dt);
    n = weapon_name_rows(&w, 0, mounts, r);
    CHECK(n == 1 && r[0].slot == 0 && r[0].alpha == 0.0f && r[0].y == 148, "none -> slot 0: only the new name, at 148");
    /* watching another OKE: its slot is taken without a swap */
    weapon_name_update(&w, 3, 1, mounts, dur, dt);
    n = weapon_name_rows(&w, 1, mounts, r);
    CHECK(n == 1 && r[0].slot == 1 && r[0].alpha == 1.0f && r[0].y == 156, "new OKE watched: slot 1 at rest, no swap");
    /* a readied slot without a mount draws nothing (the game would pass a NULL name) */
    n = weapon_name_rows(&w, 4, mounts, r);
    CHECK(n == 0, "slot 4 without a mount: nothing");
}

static void damage_list_checks(void)
{
    static DamageList d;
    const float dt = 1.0f / 30.0f;
    damage_list_reset(&d);
    /* OKE 0 hits OKE 1 for 92: a HIT line on 0, a DAMAGE line on 1 */
    BattleDamage hit = {1, 0, 92};
    damage_list_update(&d, &hit, 1, dt);
    CHECK(d.end[0] - d.begin[0] == 1 && d.line[0][0].used && d.line[0][0].category == 0 && d.line[0][0].value == 92,
          "OKE 0 hit OKE 1 for 92: HIT 92 on OKE 0");
    CHECK(d.end[1] - d.begin[1] == 1 && d.line[1][0].category == 1 && d.line[1][0].value == 92,
          "and DAMAGE 92 on OKE 1");
    /* 9 updates later (0.3 s, still within 1/3 s): adds to the same lines */
    for (int i = 0; i < 8; i++)
        damage_list_update(&d, NULL, 0, dt);
    BattleDamage hit2 = {1, 0, 64};
    damage_list_update(&d, &hit2, 1, dt);
    CHECK(d.end[0] - d.begin[0] == 1 && d.line[0][0].value == 156, "a second hit 0.3 s later: HIT 156, one line");
    /* 11 quiet updates (0.367 s): the next hit makes a new line */
    for (int i = 0; i < 11; i++)
        damage_list_update(&d, NULL, 0, dt);
    damage_list_update(&d, &hit2, 1, dt);
    CHECK(d.end[0] - d.begin[0] == 2 && d.line[0][1].value == 64, "after 0.367 s quiet: a new line HIT 64");
    /* a hit taken right after a hit dealt: a new DAMAGE line (another category) */
    BattleDamage taken = {0, 1, 30};
    damage_list_update(&d, &taken, 1, dt);
    CHECK(d.end[0] - d.begin[0] == 3 && d.line[0][2].category == 1 && d.line[0][2].value == 30,
          "a hit taken next update: a new DAMAGE 30 line");
    /* a loss without an attacker (overheating): DAMAGE only */
    BattleDamage heat = {2, -1, 1};
    damage_list_update(&d, &heat, 1, dt);
    CHECK(d.end[2] - d.begin[2] == 1 && d.line[2][0].category == 1, "overheating on OKE 2: DAMAGE 1, no HIT anywhere");
    /* both in one update: HIT first, then DAMAGE */
    damage_list_reset(&d);
    BattleDamage both[2] = {{3, 4, 10}, {4, 3, 20}};
    damage_list_update(&d, both, 2, dt);
    CHECK(d.end[4] - d.begin[4] == 2 && d.line[4][0].category == 0 && d.line[4][0].value == 10 &&
              d.line[4][1].category == 1 && d.line[4][1].value == 20,
          "dealt 10 and took 20 in one update: HIT 10 then DAMAGE 20");
    /* 9999 at most: the rest is a new line */
    damage_list_reset(&d);
    BattleDamage big = {1, 0, 9990};
    damage_list_update(&d, &big, 1, dt);
    BattleDamage more = {1, 0, 20};
    damage_list_update(&d, &more, 1, dt);
    CHECK(d.end[0] - d.begin[0] == 2 && d.line[0][0].value == 9999 && d.line[0][1].value == 11,
          "9990 + 20: 9999 and a new line of 11");
    /* the ring keeps the last 9 */
    damage_list_reset(&d);
    for (int i = 0; i < 12; i++) {
        BattleDamage h = {1, 0, i + 1};
        damage_list_update(&d, &h, 1, dt);
        for (int k = 0; k < 11; k++)
            damage_list_update(&d, NULL, 0, dt);
    }
    CHECK(d.end[0] - d.begin[0] == 9 && d.line[0][d.begin[0] % DLIST_LINES].value == 4 &&
              d.line[0][(d.end[0] - 1) % DLIST_LINES].value == 12,
          "12 lines: the last 9 kept (4 .. 12)");
}

static int stopped;
static int alert_play(int se)
{
    rec_sound(se);
    return n_sounds;
}
static void alert_stop(int handle)
{
    stopped = handle;
}

/* CIndicatorAlert (battle_alert.c): a beep a second while it runs, the watched OKE's
 * only; a new type at once, cutting the last beep off. */
static void alert_checks(void)
{
    static Battle b;
    static BattleAlert a;
    const float dt = 1.0f / 30.0f;
    memset(&b, 0, sizeof b);
    b.count = 2;
    b.oke[0].alert_sound = b.oke[1].alert_sound = -1;
    battle_alert_reset(&a);
    if (!gamedata_available()) {
        AlertSprite none;
        CHECK(pgchip_alert_se(0) == -1 && !battle_alert_sprite(0, &none), "alert: nothing without the game's tables");
        return;
    }
    n_sounds = 0;
    b.oke[0].alert_sound = 2;
    b.oke[0].alert_new = true;
    for (int i = 0; i < 75; i++) /* 2.5 s */
        battle_alert_step(&a, &b, 0, dt, alert_play, alert_stop);
    CHECK(n_sounds == 3 && sounds[0] == pgchip_alert_se(2) && stopped == 0, "alert: 3 beeps in 2.5 s (got %d)", n_sounds);
    b.oke[0].alert_sound = 4;
    b.oke[0].alert_new = true;
    battle_alert_step(&a, &b, 0, dt, alert_play, alert_stop);
    CHECK(n_sounds == 4 && sounds[3] == pgchip_alert_se(4) && stopped == 3, "alert: another type at once, the last beep cut");
    b.oke[0].alert_sound = -1;
    b.oke[1].alert_sound = 1;
    b.oke[1].alert_new = true;
    for (int i = 0; i < 30; i++)
        battle_alert_step(&a, &b, 0, dt, alert_play, alert_stop);
    CHECK(n_sounds == 4, "alert: the other OKE's isn't heard");
    battle_alert_step(&a, &b, 1, dt, alert_play, alert_stop);
    CHECK(n_sounds == 5, "alert: heard at once when the view moves to it");
    int all_on = 1;
    for (int i = 0; i < 5; i++) {
        AlertSprite s;
        all_on &= battle_alert_sprite(i, &s) && s.w > 0 && s.h > 0 && s.x >= 0 && s.x + s.w <= 480 && s.y >= 0 &&
                  s.y + s.h <= 272 && pgchip_alert_se(i) > 0;
    }
    CHECK(all_on, "alert: five pictures on the screen, five effects");
}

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

    warning_checks();
    alert_checks();
    weapon_name_checks();
    damage_list_checks();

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
