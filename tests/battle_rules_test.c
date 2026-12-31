/* The battle rules (no disc needed):
 *   - Conditions: the winner by CBattleParam +0 (battle_decide, FUN_08874ec0) and
 *     Defeat Leader's leader check (battle_leader_alive, FUN_0881f860); the lessons',
 *     missions' and arena's conditions 4-6 and the Ally Survival enemies' return;
 *   - the arena's medals and the team's battles in the save;
 *   - the save keeps the condition and the four damage switches (CBattleParam +0 /
 *     +0x18), all on in a new game;
 *   - a replay saved before BattleSetup had them still loads (they read as 0).
 *
 *   chexa-battle-rules-test [-v] */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_menu.h"
#include "battle_sim.h"
#include "replay.h"
#include "savedata.h"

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

/* Two teams of `n` members; hp[side][m] out of 100 (0 = destroyed). */
static void teams(Battle *b, int n0, const int *hp0, int n1, const int *hp1)
{
    memset(b, 0, sizeof *b);
    for (int m = 0; m < n0; m++) {
        Oke *o = &b->oke[b->count++];
        o->side = 0, o->member = m, o->hp_max = 100, o->hp = hp0[m], o->wrecked = hp0[m] <= 0;
    }
    for (int m = 0; m < n1; m++) {
        Oke *o = &b->oke[b->count++];
        o->side = 1, o->member = m, o->hp_max = 100, o->hp = hp1[m], o->wrecked = hp1[m] <= 0;
    }
    b->leader_down[0] = b->leader_down[1] = -1.0f;
}

static void conditions(void)
{
    static Battle b;
    /* yours: 2 standing at 30 % each (avg 20 % with the dead one); theirs: 1 at 90 % */
    teams(&b, 3, (int[]){30, 30, 0}, 3, (int[]){90, 0, 0});
    b.condition = 0;
    CHECK(battle_decide(&b) == 1, "Durability Left %%: 20 %% vs 30 %% -> enemy wins");
    b.condition = 1;
    CHECK(battle_decide(&b) == 0, "Remaining OKEs: 2 vs 1 -> you win");
    b.condition = 2;
    CHECK(battle_decide(&b) == 0, "OKEs & Durability: 2 vs 1 -> you win");
    teams(&b, 2, (int[]){80, 0}, 2, (int[]){20, 0});
    b.condition = 2;
    CHECK(battle_decide(&b) == 0, "OKEs & Durability: 1 vs 1, 40 %% vs 10 %% -> you win");
    b.condition = 1;
    CHECK(battle_decide(&b) == 2, "Remaining OKEs: 1 vs 1 -> draw");

    /* Defeat Leader */
    teams(&b, 2, (int[]){0, 100}, 2, (int[]){100, 100});
    CHECK(!battle_leader_alive(&b, 0) && battle_leader_alive(&b, 1), "your leader (member 0) is down, theirs stands");
    b.condition = 3;
    b.leader_down[0] = 12.3f;
    CHECK(battle_decide(&b) == 1, "Defeat Leader: your leader fell -> enemy wins");
    b.leader_down[1] = 10.0f; /* theirs fell first, at 10 s */
    CHECK(battle_decide(&b) == 0, "Defeat Leader: both fell, yours later -> you win");
    b.leader_down[0] = b.leader_down[1] = -1.0f;
    CHECK(battle_decide(&b) == 2, "Defeat Leader: both stand at time out -> draw");
    teams(&b, 1, (int[]){0}, 2, (int[]){50, 50});
    b.condition = 1;
    CHECK(battle_decide(&b) == 1, "a wiped-out team loses under any condition");
}

/* Conditions 4-6 (FUN_0889dfcc / dfec / e034): the lessons', missions' and arena's
 * "Destroy Enemy OKEs", its version with a draw, and "Ally Survival". */
static void one_team_conditions(void)
{
    static Battle b;
    teams(&b, 3, (int[]){100, 100, 100}, 3, (int[]){0, 0, 1});
    b.condition = 4;
    CHECK(battle_decide(&b) == 1, "Destroy Enemy OKEs: one enemy left at time out -> lost, however well you stand");
    b.condition = 6;
    CHECK(battle_decide(&b) == 0, "Ally Survival: you still stand -> won");
    teams(&b, 1, (int[]){1}, 1, (int[]){0});
    b.condition = 4;
    CHECK(battle_decide(&b) == 0, "Destroy Enemy OKEs: every enemy down -> won");
    teams(&b, 1, (int[]){0}, 1, (int[]){0});
    b.condition = 4;
    CHECK(battle_decide(&b) == 0, "Destroy Enemy OKEs: both down -> won");
    b.condition = 5;
    CHECK(battle_decide(&b) == 2, "condition 5: both down -> draw");
    b.condition = 6;
    CHECK(battle_decide(&b) == 1, "Ally Survival: both down -> lost");
    /* one that left the field keeps its hit points but counts as none */
    teams(&b, 2, (int[]){100, 40}, 1, (int[]){60});
    b.oke[0].wrecked = b.oke[0].escaped = true;
    b.condition = 0;
    CHECK(battle_decide(&b) == 1 && battle_team_percent(&b, 0) == 20, "escaped at 100 %%, the other 40 %%: 20 %% vs 60 %% -> enemy wins");
    b.condition = 1;
    CHECK(battle_decide(&b) == 2, "Remaining OKEs: 1 vs 1 -> draw");
    b.condition = 3;
    b.leader_down[0] = 5.0f;
    CHECK(!battle_leader_alive(&b, 0) && battle_decide(&b) == 1, "Defeat Leader: the leader escaped -> lost");
    teams(&b, 1, (int[]){60}, 1, (int[]){100});
    b.oke[1].wrecked = b.oke[1].escaped = true;
    b.condition = 4;
    CHECK(battle_decide(&b) == 0, "Destroy Enemy OKEs: the enemy escaped -> won");
    /* the averages are compared whole, not as rounded percents (FUN_0885faf4) */
    teams(&b, 1, (int[]){1}, 1, (int[]){1});
    b.oke[0].hp_max = b.oke[1].hp_max = 3000;
    b.oke[0].hp = 1501, b.oke[1].hp = 1500;
    b.condition = 0;
    CHECK(battle_decide(&b) == 0, "1501 vs 1500 of 3000 -> you win");
}

/* The Ally Survival missions' enemies (FUN_08820a14, FUN_0881eb60). */
static void enemies_return(void)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    b.count = 4;
    for (int i = 0; i < 4; i++) {
        b.oke[i].side = i > 0;
        b.oke[i].member = i > 0 ? i - 1 : 0;
        b.oke[i].spot = -1;
    }
    b.time_limit = 300.0f;
    b.condition = 6;
    b.enemies_return = true;
    battle_sim_start(&b, 1);
    const float dt = 1.0f / 30.0f;
    b.oke[2].hp = 0, b.oke[2].wrecked = true;
    float mid = FIELD * 0.5f;
    b.oke[0].x = mid - 10.0f, b.oke[0].y = mid - 10.0f; /* in the first quarter */
    int n = 0;
    while (b.oke[2].wrecked && n < 2000)
        battle_sim_step(&b, dt), n++;
    CHECK(n >= 899 && n <= 902, "one enemy down: back after 30 s (%d frames)", n);
    CHECK(b.oke[2].hp == b.oke[2].hp_max && b.oke[2].hp > 0 && b.oke[2].side == 1 && b.oke[2].member == 1,
          "it is whole again, in its own place in the team");
    CHECK(b.oke[2].x > mid + 100.0f && b.oke[2].y < mid - 100.0f, "in the quarter without you (%.0f, %.0f)",
          b.oke[2].x - mid, b.oke[2].y - mid);
    for (int i = 1; i < 4; i++)
        b.oke[i].hp = 0, b.oke[i].wrecked = true;
    battle_sim_step(&b, dt);
    CHECK(!b.oke[1].wrecked && b.oke[2].wrecked && b.oke[3].wrecked, "all down: the first is back at once, alone");
    for (int i = 0; i < 120; i++)
        battle_sim_step(&b, dt);
    CHECK(b.result < 0, "and the battle goes on");
    b.oke[0].hp = 0, b.oke[0].wrecked = true;
    for (n = 0; b.result < 0 && n < 200; n++)
        battle_sim_step(&b, dt);
    CHECK(b.result == 1, "your team down: lost");
}

/* The medals and team counts the battles leave (FUN_08808f98, FUN_08818ff0). */
static void records(void)
{
    savedata_new_game();
    bool better = savedata_set_arena_result(3, 1);
    CHECK(better && savedata_arena_result(3) == 1, "arena: bronze kept");
    better = savedata_set_arena_result(3, 3);
    CHECK(better && savedata_arena_result(3) == 3, "arena: gold over bronze");
    better = savedata_set_arena_result(3, 2);
    CHECK(!better && savedata_arena_result(3) == 3, "arena: silver after gold changes nothing");
    int was = savedata_team_word(0, 0x330);
    savedata_team_word_add(0, 0x330);
    CHECK(savedata_team_word(0, 0x330) == was + 1, "a team's battle counted");
    CHECK(!savedata_lesson_fail_shown(), "new game: no lesson lost yet");
}

static void save_values(void)
{
    savedata_new_game();
    savedata_test_repair();
    CHECK(savedata_test_condition() == 0, "new game: condition Durability Left %%");
    bool all_on = true;
    for (int d = 0; d < 4; d++)
        all_on &= savedata_test_damage(d);
    CHECK(all_on, "new game: the four damage switches on");
    savedata_set_test_condition(3);
    savedata_set_test_damage(1, false);
    CHECK(savedata_test_condition() == 3, "condition set to Defeat Leader");
    CHECK(!savedata_test_damage(1) && savedata_test_damage(0), "Weapon Dam. off, Knock Down still on");
    savedata_set_test_condition(5);
    CHECK(savedata_test_condition() == 3, "condition 5 refused (the Test Program offers 0-3)");
}

static void old_replay(void)
{
    Replay *r = calloc(1, sizeof *r), *back = calloc(1, sizeof *back);
    r->count = 2;
    r->side[1] = 1;
    r->setup.stage = 7;
    r->setup.kind = 1;
    size_t n = replay_file_size(r);
    uint8_t *buf = malloc(n), *old = malloc(n);
    replay_to_file(r, buf);
    CHECK(replay_from_file(back, buf, n) && back->setup.stage == 7, "a replay of this build loads");
    replay_free(back);
    /* the same file as builds before the rules saved it: the setup ends at kind */
    size_t old_setup = offsetof(BattleSetup, condition), cut = sizeof(BattleSetup) - old_setup;
    size_t at = 16 + 4 + 48 + 32; /* the setup's place */
    memcpy(old, buf, at + old_setup);
    memcpy(old + at + old_setup, buf + at + sizeof(BattleSetup), n - at - sizeof(BattleSetup));
    uint32_t sz = (uint32_t)old_setup;
    memcpy(old + 16 + 4 + 48, &sz, 4); /* the size word, little-endian on every target */
    CHECK(replay_from_file(back, old, n - cut) && back->setup.stage == 7 && back->setup.kind == 1 &&
              back->setup.condition == 0 && !back->setup.damage_off[0],
          "a replay saved before the rules loads, with the default rules");
    replay_free(back);
    /* and as builds before the battle seed (the setup ends at the land seed): it loads
     * with no battle seed (the replay keeps the seed it played with on its own) */
    r->setup.land_seed_set = true;
    r->setup.land_seed = 0x1234u;
    r->setup.battle_seed_set = true;
    r->setup.battle_seed = 0x5678u;
    replay_to_file(r, buf);
    old_setup = offsetof(BattleSetup, battle_seed_set);
    cut = sizeof(BattleSetup) - old_setup;
    memcpy(old, buf, at + old_setup);
    memcpy(old + at + old_setup, buf + at + sizeof(BattleSetup), n - at - sizeof(BattleSetup));
    sz = (uint32_t)old_setup;
    memcpy(old + 16 + 4 + 48, &sz, 4);
    CHECK(replay_from_file(back, old, n - cut) && back->setup.land_seed_set && back->setup.land_seed == 0x1234u &&
              !back->setup.battle_seed_set && back->setup.battle_seed == 0u,
          "a replay saved before the battle seed loads, land seed kept, no battle seed");
    replay_free(back);
    /* and as builds before the enemies' return */
    r->setup.enemies_return = true;
    replay_to_file(r, buf);
    old_setup = offsetof(BattleSetup, enemies_return);
    cut = sizeof(BattleSetup) - old_setup;
    memcpy(old, buf, at + old_setup);
    memcpy(old + at + old_setup, buf + at + sizeof(BattleSetup), n - at - sizeof(BattleSetup));
    sz = (uint32_t)old_setup;
    memcpy(old + 16 + 4 + 48, &sz, 4);
    CHECK(replay_from_file(back, old, n - cut) && back->setup.battle_seed == 0x5678u && !back->setup.enemies_return,
          "a replay saved before the enemies' return loads");
    replay_free(back);
    /* and as builds before the off-map limit */
    r->setup.off_map_limit = 4.0f;
    replay_to_file(r, buf);
    old_setup = offsetof(BattleSetup, off_map_limit);
    cut = sizeof(BattleSetup) - old_setup;
    memcpy(old, buf, at + old_setup);
    memcpy(old + at + old_setup, buf + at + sizeof(BattleSetup), n - at - sizeof(BattleSetup));
    sz = (uint32_t)old_setup;
    memcpy(old + 16 + 4 + 48, &sz, 4);
    CHECK(replay_from_file(back, old, n - cut) && back->setup.enemies_return && back->setup.off_map_limit == 0.0f,
          "a replay saved before the off-map limit loads");
    replay_free(back);
    CHECK(replay_from_file(back, buf, n) && back->setup.battle_seed_set && back->setup.battle_seed == 0x5678u,
          "a replay of this build keeps its battle seed");
    replay_free(back);
    free(buf);
    free(old);
    free(r);
    free(back);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            verbose = 1;
    conditions();
    one_team_conditions();
    enemies_return();
    records();
    save_values();
    old_replay();
    printf("%s (%d failure%s)\n", failures ? "FAILED" : "passed", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
