/* Checks the team rule check (src/game/team_rules.c, the game's CBreachRegulation):
 *   chexa-team-rules-test [--elf FILE]
 * Needs the EBOOT (orig/EBOOT.elf) for the body weights and payloads; exits 77
 * without it. Makes cards in memory (light, Hades, overloaded, manual, blank), then
 * checks Register Member's answers (FUN_08ac8144), the trim a team gets when its
 * screen opens (FUN_08890f04) and the per-part rules of a Match Card's rule set. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "netplay_member_room.h"
#include "oke_parts.h"
#include "savedata.h"
#include "team_rules.h"

static int failures;

#define CHECK(cond, ...)                      \
    do {                                      \
        bool ok_ = (cond);                    \
        printf(ok_ ? "ok    " : "FAIL  ");    \
        if (!ok_)                             \
            failures++;                       \
        printf(__VA_ARGS__);                  \
        printf("\n");                         \
    } while (0)

enum { LIGHT = 0, LIGHT2 = 1, HADES = 2, HEAVY = 3, MANUAL = 4, MANUAL2 = 5, BLANK = 6, NIDHOGG = 7 };
#define BODY_HADES 14
#define BODY_NIDHOGG 33

static void make_card(int c, int body, int output, bool manual)
{
    OkeDataBase *k = savedata_card_edit(c);
    memset(k, 0, sizeof *k);
    int32_t one = 1;
    memcpy(k->header, &one, 4);
    hw_set(k, HW_BODY, body);
    hw_set(k, HW_OUTPUT, output);
    hw_set(k, HW_CPU, 1);
    if (manual) { /* Button Input (chip type 9) in the main program */
        k->software.width[0] = 1;
        k->software.main[0].b[0] = 9;
    }
}

static int g_owner_of_manual2 = 1;

static int test_owner(int card)
{
    return card == MANUAL2 ? g_owner_of_manual2 : 0;
}

static void team(int t, int a, int b, int c)
{
    savedata_team_create(t, "T", "Me");
    int cards[3] = {a, b, c};
    for (int m = 0; m < 3; m++)
        savedata_team_set_member(t, m, cards[m], cards[m] >= 0 ? m : -1);
}

static bool members(int t, int a, int b, int c)
{
    return savedata_team_member(t, 0) == a && savedata_team_member(t, 1) == b && savedata_team_member(t, 2) == c;
}

int main(int argc, char **argv)
{
    const char *elf = "orig/EBOOT.elf";
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
    if (!gamedata_open(elf)) {
        printf("skip  no EBOOT at %s\n", elf);
        return 77;
    }
    savedata_new_game();
    make_card(LIGHT, 0, 100, false);
    make_card(LIGHT2, 0, 100, false);
    make_card(HADES, BODY_HADES, 100, false);
    make_card(HEAVY, 0, 1, false); /* 1% engine output: nothing it carries fits */
    make_card(MANUAL, 0, 100, true);
    make_card(MANUAL2, 0, 100, true);
    make_card(NIDHOGG, BODY_NIDHOGG, 100, false);
    savedata_card_clear(BLANK);

    CHECK(team_rules_body_weight(BODY_HADES) == 3, "Hades takes 3 spots (%d)", team_rules_body_weight(BODY_HADES));
    CHECK(team_rules_body_weight(BODY_NIDHOGG) == 2, "Nidhogg takes 2 spots (%d)", team_rules_body_weight(BODY_NIDHOGG));
    CHECK(team_rules_body_weight(0) == 1, "body 0 takes 1 spot");
    CHECK(oke_weight_state(savedata_card(LIGHT)) <= 2, "the light card isn't overloaded (state %d)",
          oke_weight_state(savedata_card(LIGHT)));
    CHECK(oke_weight_state(savedata_card(HEAVY)) == 3, "the 1%% output card is overloaded");
    CHECK(team_rules_manual(MANUAL) && !team_rules_manual(LIGHT), "Button Input makes a manual OKE");

    /* Register Member (default rules) */
    team(0, LIGHT, -1, -1);
    CHECK(team_rules_register(0, 1, LIGHT2, NULL) == 0, "a second light OKE may join");
    CHECK(team_rules_register(0, 1, HADES, NULL) == 6, "Hades beside one OKE is too heavy (code 6)");
    CHECK(team_rules_spots_left(0, 1) == 2, "two spots left for slot 2 (%d)", team_rules_spots_left(0, 1));
    CHECK(team_rules_spots_left(0, 0) == 3, "three spots left when slot 1 is replaced (%d)", team_rules_spots_left(0, 0));
    CHECK(team_rules_register(0, 0, HADES, NULL) == 0, "Hades may replace the only member");
    CHECK(team_rules_register(0, 1, NIDHOGG, NULL) == 0, "Nidhogg (2) beside one OKE fits");
    CHECK(team_rules_register(0, 1, BLANK, NULL) == 9, "a blank card gives code 9");
    CHECK(team_rules_register(0, 1, HEAVY, NULL) == 8, "an overloaded OKE gives code 8");
    team(1, MANUAL, -1, -1);
    CHECK(team_rules_register(1, 1, MANUAL2, NULL) == 7, "a second manual OKE gives code 7");
    CHECK(team_rules_register(1, 0, MANUAL2, NULL) == 0, "a manual OKE may replace the manual one");

    /* The trim when the screen opens */
    team(2, LIGHT, HADES, LIGHT2); /* weight 5 */
    CHECK(!team_rules_repair(2, NULL) && members(2, LIGHT, -1, -1),
          "weight 5 drops slots 3 then 2 (%d %d %d)", savedata_team_member(2, 0), savedata_team_member(2, 1),
          savedata_team_member(2, 2));
    team(3, LIGHT, HEAVY, -1);
    CHECK(!team_rules_repair(3, NULL) && members(3, LIGHT, -1, -1), "an overloaded member is dropped");
    team(4, MANUAL, LIGHT, MANUAL2);
    CHECK(!team_rules_repair(4, NULL) && members(4, MANUAL, LIGHT, -1), "the second manual OKE is dropped");
    team(5, LIGHT, LIGHT2, -1);
    CHECK(team_rules_repair(5, NULL) && members(5, LIGHT, LIGHT2, -1), "a team that keeps the rules is left alone");
    team(6, LIGHT, BLANK, HADES);
    CHECK(!team_rules_repair(6, NULL) && members(6, LIGHT, BLANK, HADES), "a team with a blank member isn't trimmed");
    TeamBreach r;
    CHECK(!team_rules_check_team(&r, 6, NULL) && r.team[BREACH_UNUSED], "a blank member is breach 0");
    CHECK(!team_rules_check_team(&r, 15, NULL) && r.team[BREACH_UNUSED], "an unused team is breach 0");

    /* A Match Card's rules */
    uint8_t reg[REG_SIZE];
    memset(reg, 1, sizeof reg);
    int32_t okes = 3;
    memcpy(reg + REG_OKES, &okes, 4);
    reg[REG_BODY + BODY_HADES] = 0;
    int t[3] = {HADES, -1, -1};
    CHECK(!team_rules_check(&r, 1, t, reg) && r.oke[0][BREACH_BODY] == BODY_HADES, "a body the rules forbid");
    reg[REG_BODY + BODY_HADES] = 1;
    okes = 2;
    memcpy(reg + REG_OKES, &okes, 4);
    int three[3] = {LIGHT, LIGHT2, MANUAL};
    CHECK(!team_rules_check(&r, 1, three, reg) && r.team[BREACH_COUNT] && r.team[BREACH_WEIGHT],
          "3 OKEs against a 2-OKE rule: count and weight");
    okes = 3;
    memcpy(reg + REG_OKES, &okes, 4);
    reg[REG_CHIP + 9] = 0;
    CHECK(!team_rules_check(&r, 1, three, reg) && r.oke[2][BREACH_CHIP] == 9 && r.oke[0][BREACH_CHIP] < 0,
          "a chip the rules forbid");
    reg[REG_CHIP + 9] = 1;
    reg[REG_KIND + 1] = 0;
    CHECK(!team_rules_check(&r, 1, three, reg) && r.oke[2][BREACH_KIND] == 1, "manual OKEs forbidden");
    reg[REG_KIND + 1] = 1;
    reg[REG_CPU + 1] = 0;
    CHECK(!team_rules_check(&r, 1, three, reg) && r.oke[1][BREACH_CPU] == 1, "a CPU the rules forbid");
    reg[REG_CPU + 1] = 1;
    CHECK(team_rules_check(&r, 1, three, reg), "the same team passes when everything is allowed");

    /* The Member Recruitment room's register check (FUN_089ae70c), player slots 0 and 1 */
    member_room_reset();
    const OkeDataBase *k[8];
    for (int i = 0; i < 8; i++)
        k[i] = savedata_card(i);
    CHECK(member_room_register(0, 1, 0, k[LIGHT]) == -1 && savedata_team_member(NET_TEAM(1), 0) == NET_CARD(1, 0),
          "member room: a light OKE goes to Team A slot 1 (NET_CARD(1, 0))");
    CHECK(member_room_check(1, 1, 0, k[LIGHT2]) == 0, "member room: another player's slot is refused (code 0)");
    CHECK(member_room_check(0, 1, 0, k[LIGHT2]) == -1, "member room: one's own slot can be replaced");
    CHECK(member_room_check(1, 1, 1, k[BLANK]) == 4, "member room: a blank card is refused (code 4)");
    CHECK(member_room_check(1, 1, 1, k[HEAVY]) == 7, "member room: an overloaded OKE is refused (code 7)");
    CHECK(member_room_register(1, 1, 1, k[NIDHOGG]) == -1, "member room: a Nidhogg (weight 2) fits beside a light OKE");
    CHECK(member_room_check(1, 1, 2, k[LIGHT2]) == 5, "member room: a third OKE over team weight 3 is refused (code 5)");
    CHECK(member_room_check(1, 0, 0, k[HADES]) == -1, "member room: a Hades alone fits Team B");
    CHECK(member_room_register(1, 0, 0, k[MANUAL]) == -1 && member_room_check(1, 0, 1, k[MANUAL2]) == 6,
          "member room: a player's second manual OKE in a team is refused (code 6)");
    CHECK(member_room_check(0, 0, 1, k[MANUAL2]) == -1, "member room: another player's manual OKE is allowed");
    CHECK(savedata_team_count(NET_TEAM(1)) == 2 && savedata_team_count(NET_TEAM(0)) == 1,
          "member room: the teams follow the slots (2 in Team A, 1 in Team B)");
    member_room_reset();

    /* Network Play's Test Program (FUN_088917c4): the manual OKE rule counts per
     * player. Owners: MANUAL and LIGHT player 0, MANUAL2 player 1. */
    team_rules_set_owner(test_owner);
    team(7, MANUAL, -1, -1);
    CHECK(team_rules_register(7, 1, MANUAL2, NULL) == 0, "net: another player's manual OKE may join the team");
    CHECK(team_rules_register(7, 1, MANUAL, NULL) == 7, "net: the same manual OKE twice gives code 7");
    g_owner_of_manual2 = 0;
    CHECK(team_rules_register(7, 1, MANUAL2, NULL) == 7, "net: a player's second manual OKE gives code 7");
    team(8, MANUAL, LIGHT, MANUAL2);
    CHECK(!team_rules_repair(8, NULL) && members(8, MANUAL, LIGHT, -1), "net: the player's second manual OKE is dropped");
    g_owner_of_manual2 = 1;
    team(9, MANUAL, LIGHT, MANUAL2);
    CHECK(team_rules_repair(9, NULL) && members(9, MANUAL, LIGHT, MANUAL2), "net: two players' manual OKEs stay");
    team_rules_set_owner(NULL);
    team(10, MANUAL, -1, -1);
    CHECK(team_rules_register(10, 1, MANUAL2, NULL) == 7, "offline again: a second manual OKE gives code 7");

    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
