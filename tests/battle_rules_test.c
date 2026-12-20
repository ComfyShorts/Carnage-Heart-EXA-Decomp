/* The Test Program's rules (no disc needed):
 *   - Conditions: the winner by CBattleParam +0 (battle_decide, FUN_08874ec0) and
 *     Defeat Leader's leader check (battle_leader_alive, FUN_0881f860);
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
    save_values();
    old_replay();
    printf("%s (%d failure%s)\n", failures ? "FAILED" : "passed", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
