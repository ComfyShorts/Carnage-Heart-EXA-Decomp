/* Matchmaking's Start Match: running a Match Card's battles, offline. Hand-written from
 * CMatchMakeFlow (modes 3-0xB: FUN_08949e6c builds each battle, FUN_08947ffc /
 * FUN_08948328 start and resume the progress screen, FUN_089484b8 / FUN_08948538 end
 * the match), CBattleModeScene's matchmake part (the singleton DAT_08c8f138: the
 * schedule, KeepMatchTeam FUN_08838f64, ReturnMatchTeam FUN_08839084, the rating
 * FUN_08839acc) and MATCHMAKE::UpdateResult (FUN_0895d4fc). The screens are in
 * matchmake.c; the order of the battles is match_schedule.c. docs/matchmaking.md,
 * "Start Match", has the trace.
 *
 * While a match runs, each entered team's rating, battle count and wins are kept
 * aside and changed there; finishing the match writes them to the team cards and adds
 * one to the card's matches played (+0x390), stopping it drops them. */
#ifndef GAME_MATCH_PROGRESS_H
#define GAME_MATCH_PROGRESS_H

#include <stdbool.h>
#include <stdint.h>

#include "match_schedule.h"

/* One battle's figures per side (CCarnageHeart +0x45d24..: FUN_0889debc and the side
 * values FUN_0889df50 / FUN_0889df04 / FUN_0889df84, filled when the battle ends,
 * FUN_088754d8). Sides as the port's battle numbers them: 0 the lower team on the
 * result screen (the game's team slot 1, the home team), 1 the upper (slot 0, the
 * away team). */
typedef struct MatchBattleResult {
    int result;            /* 0 side 0 (home) won, 1 side 1 (away) won, 2 draw (the port's) */
    float durability[2];   /* the side's average durability, 0-100 */
    int okes_left[2];      /* OKEs still standing */
    float leader_down[2];  /* when the side's leader fell, -1 never */
    /* out: the sides' kept ratings before and after (the result screen's, CBattleScene
     * Mngr +0x2a0..+0x2ac, FUN_0887b758) */
    int rating_before[2], rating_after[2];
} MatchBattleResult;

/* The next battle as the flow builds it (FUN_08948798 tournament, FUN_08948e14 Half
 * League, FUN_0894901c Full League). */
typedef struct MatchBattle {
    int team[2];          /* team cards: [0] home (the game's slot 1, below), [1] away (slot 0) */
    int stage;            /* a Select Map stage, 0-24 */
    uint32_t seed;        /* the land's seed */
    int condition;        /* the card's CBattleParam (+0x228): +0 */
    float map_size;       /* +4, metres */
    float time_limit;     /* +8, seconds */
    float off_map_limit;  /* +0xc, seconds */
    int barricade;        /* +0x10 */
    bool damage_on[4];    /* +0x18.. */
} MatchBattle;

/* Starts a match on Match Card `card_index` (0-15): the schedule for its entries and
 * style, the teams' records put aside (FUN_08947ffc). False if it can't start. */
bool match_progress_start(int card_index);
bool match_progress_running(void);
int match_progress_card(void);
const MatchSchedule *match_progress_schedule(void);
/* A team card of the schedule's team k (FUN_08945fac), -1 none. */
int match_progress_team(int k);
/* The next battle (match_progress_schedule must not be finished). */
bool match_progress_battle(MatchBattle *out);
/* The battle ended: its result goes into the schedule and the kept records
 * (FUN_0887b758 -> FUN_0895d4fc), then the schedule moves on (FUN_08959c60 param 1).
 * Returns true when the match has no battle left. */
bool match_progress_result(MatchBattleResult *r);
/* Change Battle Card (league): the next battle is the table's cell (row, col). */
bool match_progress_pick(int row, int col);
/* The end: keep = Finish (ReturnMatchTeam + the card's count), else Stop. */
void match_progress_end(bool keep);

/* A kept record (CBattleModeScene +0x14 + 0xC n): the team card's +0x338 rating,
 * +0x330 battles, +0x334 wins. */
typedef struct MatchKept {
    int rating, battles, wins;
} MatchKept;
/* FUN_08839acc on two kept records: both count a battle; the winner a win; with a
 * rating gap of 400 or less the winner takes 20 + round(gap x 0.05) (fewer when it
 * was rated higher) from the loser, clamped to 0..99999999. On a rated card
 * (+0x38C 1) only the card's own teams change when one side is an installed one.
 * result: 0 a won, 1 b won, 2 draw. a_mine / b_mine: the team isn't installed from a
 * rated card (entry +0x18 == -1). */
void match_progress_rate(MatchKept *a, MatchKept *b, int result, bool rated_card, bool a_mine, bool b_mine);

#endif
