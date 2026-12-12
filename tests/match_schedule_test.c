/* Plays whole tournaments and leagues of 2-16 teams through the Start Match schedule
 * (src/game/match_schedule.c) with set results and checks the order and the outcome
 * against the traced CTournamentGame / CLeagueGame rules (docs/matchmaking.md). */
#include "match_schedule.h"
#include "match_progress.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond, ...)                                                                   \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            failures++;                                                                    \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                    \
            printf(__VA_ARGS__);                                                           \
            printf("\n");                                                                  \
        }                                                                                  \
    } while (0)

/* A small fixed random number source, so the runs are the same everywhere. */
static unsigned rng = 1;
static unsigned next_rand(void)
{
    rng = rng * 1103515245u + 12345u;
    return (rng >> 16) & 0x7fff;
}

enum { ALL_HOME, ALL_AWAY, ALTERNATE, RANDOM_NO_DRAW, RANDOM_DRAWS, ALL_DRAW, PATTERNS };

static int pick(int pattern, int battle)
{
    switch (pattern) {
    case ALL_HOME: return SCHED_HOME;
    case ALL_AWAY: return SCHED_AWAY;
    case ALTERNATE: return battle & 1 ? SCHED_AWAY : SCHED_HOME;
    case RANDOM_NO_DRAW: return next_rand() & 1;
    case RANDOM_DRAWS: return next_rand() % 3;
    default: return SCHED_DRAW;
    }
}

/* The order the first battles must come in: the deepest matches, left to right. */
static void tournament_fixed_orders(void)
{
    MatchSchedule s;
    static const int want[][4][2] = {
        /* 2 teams: the final only */
        {{0, 1}, {-1, -1}},
        /* 3 teams: 0 v 1, then the winner meets 2 */
        {{0, 1}, {0, 2}, {-1, -1}},
        /* 4 teams: 0 v 1, 2 v 3, then the final */
        {{0, 1}, {2, 3}, {0, 2}, {-1, -1}},
        /* 5 teams: 0 v 1 (deepest), then the winner v 2 and 3 v 4, then the final */
        {{0, 1}, {0, 2}, {3, 4}, {0, 3}},
    };
    for (int t = 0; t < 4; t++) {
        int teams = t + 2;
        sched_start(&s, SCHED_TOURNAMENT, teams);
        for (int b = 0; b < 4 && want[t][b][0] >= 0; b++) {
            CHECK(!sched_finished(&s), "%d teams: finished before battle %d", teams, b);
            CHECK(sched_home(&s) == want[t][b][0] && sched_away(&s) == want[t][b][1],
                  "%d teams battle %d: %d v %d, want %d v %d", teams, b, sched_home(&s), sched_away(&s),
                  want[t][b][0], want[t][b][1]);
            sched_result(&s, SCHED_HOME, NULL, NULL);
            sched_step(&s);
        }
        CHECK(sched_finished(&s), "%d teams: not finished after the final", teams);
        CHECK(sched_champion(&s) == 0, "%d teams: champion %d, want 0", teams, sched_champion(&s));
    }

    /* 16 teams, the full tree: the 8 first-round matches are 0v1, 2v3, ... in order. */
    sched_start(&s, SCHED_TOURNAMENT, 16);
    for (int b = 0; b < 8; b++) {
        CHECK(sched_home(&s) == 2 * b && sched_away(&s) == 2 * b + 1, "16 teams battle %d: %d v %d", b,
              sched_home(&s), sched_away(&s));
        sched_result(&s, SCHED_AWAY, NULL, NULL);
        sched_step(&s);
    }
    /* second round: the away winners 1 v 3, 5 v 7, ... */
    CHECK(sched_home(&s) == 1 && sched_away(&s) == 3, "16 teams round 2: %d v %d", sched_home(&s), sched_away(&s));

    /* A drawn first match: 2 teams' final drawn means no champion. */
    sched_start(&s, SCHED_TOURNAMENT, 2);
    sched_result(&s, SCHED_DRAW, NULL, NULL);
    CHECK(!sched_step(&s) && sched_finished(&s), "2 teams drawn: still running");
    CHECK(sched_champion(&s) == -1, "2 teams drawn: champion %d", sched_champion(&s));

    /* 4 teams, 0 v 1 drawn: 2 v 3 is played, its winner takes the title without a battle. */
    sched_start(&s, SCHED_TOURNAMENT, 4);
    sched_result(&s, SCHED_DRAW, NULL, NULL);
    CHECK(sched_step(&s), "4 teams: nothing after a draw");
    CHECK(sched_home(&s) == 2 && sched_away(&s) == 3, "4 teams after a draw: %d v %d", sched_home(&s), sched_away(&s));
    sched_result(&s, SCHED_AWAY, NULL, NULL);
    CHECK(!sched_step(&s), "4 teams: a final was played after a draw");
    CHECK(sched_champion(&s) == 3, "4 teams walkover champion %d, want 3", sched_champion(&s));

    /* 4 teams, both semi-finals drawn: nobody wins. */
    sched_start(&s, SCHED_TOURNAMENT, 4);
    sched_result(&s, SCHED_DRAW, NULL, NULL);
    sched_step(&s);
    sched_result(&s, SCHED_DRAW, NULL, NULL);
    CHECK(!sched_step(&s), "4 teams: a final after two draws");
    CHECK(sched_champion(&s) == -1, "4 teams two draws: champion %d", sched_champion(&s));
}

/* Every size and result pattern: sides valid and still in, nobody plays twice in a
 * round, n - 1 battles without draws, one team left at the end. */
static void tournament_play_through(void)
{
    for (int teams = 2; teams <= 16; teams++)
        for (int pattern = 0; pattern < PATTERNS; pattern++) {
            MatchSchedule s;
            CHECK(sched_start(&s, SCHED_TOURNAMENT, teams), "start %d", teams);
            bool out[SCHED_TEAMS] = {0};
            int battles = 0, draws = 0;
            while (!sched_finished(&s) && battles < 64) {
                int h = sched_home(&s), a = sched_away(&s);
                CHECK(h >= 0 && h < teams && a >= 0 && a < teams && h != a, "%d teams pat %d: sides %d v %d",
                      teams, pattern, h, a);
                if (h < 0 || a < 0)
                    break;
                CHECK(!out[h] && !out[a], "%d teams pat %d: %d v %d, one is already out", teams, pattern, h, a);
                int r = pick(pattern, battles);
                SchedRecord rh = {50.0f + battles, 0, 0}, ra = {25.0f, 0, 0};
                sched_result(&s, r, &rh, &ra);
                if (r != SCHED_AWAY)
                    out[a] = true;
                if (r != SCHED_HOME)
                    out[h] = true;
                if (r == SCHED_DRAW)
                    draws++;
                battles++;
                sched_step(&s);
            }
            CHECK(sched_finished(&s), "%d teams pat %d: never finished", teams, pattern);
            CHECK(s.played == battles, "%d teams pat %d: played %d of %d", teams, pattern, s.played, battles);
            int left = 0, last = -1;
            for (int t = 0; t < teams; t++) {
                CHECK(s.alive[t] == !out[t], "%d teams pat %d: team %d alive flag", teams, pattern, t);
                if (!out[t]) {
                    left++;
                    last = t;
                }
            }
            if (draws == 0) {
                CHECK(battles == teams - 1, "%d teams pat %d: %d battles, want %d", teams, pattern, battles, teams - 1);
                CHECK(left == 1 && sched_champion(&s) == last, "%d teams pat %d: champion %d, %d left (last %d)",
                      teams, pattern, sched_champion(&s), left, last);
            } else {
                CHECK(battles <= teams - 1, "%d teams pat %d: %d battles with draws", teams, pattern, battles);
                CHECK(left <= 1, "%d teams pat %d: %d teams left with draws", teams, pattern, left);
                CHECK(sched_champion(&s) == (left == 1 ? last : -1), "%d teams pat %d: champion %d (left %d, last %d)",
                      teams, pattern, sched_champion(&s), left, left ? last : -1);
            }
            if (pattern == ALL_HOME)
                CHECK(sched_champion(&s) == 0, "%d teams all home: champion %d", teams, sched_champion(&s));
        }
}

/* Leagues: the cells in the game's order (k = row + n col), each pair once a half,
 * sides swapped in a Full League's second half, results kept from the row team's side. */
static void league_play_through(void)
{
    for (int type = SCHED_HALF_LEAGUE; type <= SCHED_FULL_LEAGUE; type++)
        for (int teams = 2; teams <= 16; teams++) {
            MatchSchedule s;
            CHECK(sched_start(&s, type, teams), "league start %d", teams);
            int halves = type == SCHED_FULL_LEAGUE ? 2 : 1, want = sched_league_games(teams) * halves;
            int seen[2][SCHED_TEAMS][SCHED_TEAMS];
            memset(seen, 0, sizeof seen);
            int battles = 0, prev_k = -1, prev_half = 0;
            while (!sched_finished(&s) && battles < 600) {
                int h = sched_home(&s), a = sched_away(&s);
                int half = battles < sched_league_games(teams) ? 0 : 1;
                int row = half == 0 ? h : a, col = half == 0 ? a : h;
                CHECK(row > col && col >= 0 && row < teams, "league %d/%d battle %d: %d v %d", type, teams, battles, h,
                      a);
                if (!(row > col && col >= 0 && row < teams))
                    break;
                int k = row + teams * col;
                CHECK(half != prev_half || k > prev_k, "league %d/%d battle %d: cell %d after %d", type, teams, battles,
                      k, prev_k);
                prev_k = half != prev_half ? -1 : prev_k;
                prev_k = k;
                prev_half = half;
                seen[half][row][col]++;
                int r = battles % 3;
                SchedRecord rh = {60.0f, 1, 2}, ra = {40.0f, 3, 4};
                sched_result(&s, r, &rh, &ra);
                const SchedPair *p = &s.pair[half][row][col];
                int want_r = half == 0 ? r : r == SCHED_HOME ? SCHED_AWAY : r == SCHED_AWAY ? SCHED_HOME : SCHED_DRAW;
                CHECK(p->status == 2 && p->result == want_r, "league %d/%d battle %d: stored %d/%d want %d", type,
                      teams, battles, p->status, p->result, want_r);
                CHECK(p->rec[0].durability == (half == 0 ? 60.0f : 40.0f), "league %d/%d battle %d: row record",
                      type, teams, battles);
                battles++;
                sched_step(&s);
            }
            CHECK(battles == want, "league %d/%d: %d battles, want %d", type, teams, battles, want);
            for (int half = 0; half < halves; half++)
                for (int row = 1; row < teams; row++)
                    for (int col = 0; col < row; col++)
                        CHECK(seen[half][row][col] == 1, "league %d/%d half %d: %d v %d played %d times", type, teams,
                              half, row, col, seen[half][row][col]);
            CHECK(sched_champion(&s) == -1, "league has a tournament champion");
        }

    /* The first battles of a 4-team league: (1,0) (2,0) (3,0) (2,1) (3,1) (3,2). */
    MatchSchedule s;
    sched_start(&s, SCHED_HALF_LEAGUE, 4);
    static const int order[6][2] = {{1, 0}, {2, 0}, {3, 0}, {2, 1}, {3, 1}, {3, 2}};
    for (int b = 0; b < 6; b++) {
        CHECK(sched_home(&s) == order[b][0] && sched_away(&s) == order[b][1], "4-team league battle %d: %d v %d", b,
              sched_home(&s), sched_away(&s));
        sched_result(&s, SCHED_HOME, NULL, NULL);
        sched_step(&s);
    }
    CHECK(sched_finished(&s), "4-team half league not finished after 6");
}

/* The table's cells, picking the next battle, and the ranking. */
static void table_and_ranking(void)
{
    MatchSchedule s;
    /* 3-team half league: (1,0) home 1 wins, (2,0) draw, (2,1) away 1 wins */
    sched_start(&s, SCHED_HALF_LEAGUE, 3);
    int row, col;
    sched_current_cell(&s, &row, &col);
    CHECK(row == 0 && col == 1, "first cell %d,%d want 0,1", row, col);
    CHECK(sched_cell_pickable(&s, 0, 2) && !sched_cell_pickable(&s, 2, 0) && !sched_cell_pickable(&s, 1, 1),
          "pickable cells");
    SchedRecord h = {70.0f, 2, 0}, a = {10.0f, 0, 5};
    sched_result(&s, SCHED_HOME, &h, &a); /* 1 beats 0 */
    sched_step(&s);
    sched_result(&s, SCHED_DRAW, &h, &a); /* 2 draws 0 */
    sched_step(&s);
    CHECK(sched_home(&s) == 2 && sched_away(&s) == 1, "third battle %d v %d", sched_home(&s), sched_away(&s));
    sched_result(&s, SCHED_AWAY, &h, &a); /* 1 beats 2 */
    CHECK(!sched_step(&s), "3-team league not over");
    SchedRecord mine, theirs;
    CHECK(sched_cell_result(&s, 0, 1, &mine, &theirs) == SCHED_AWAY && mine.durability == 10.0f &&
              theirs.durability == 70.0f, "cell 0,1 (team 0 lost to 1)");
    CHECK(sched_cell_result(&s, 1, 2, &mine, NULL) == SCHED_HOME && mine.durability == 10.0f,
          "cell 1,2 (team 1 beat 2 away)");
    CHECK(sched_cell_result(&s, 0, 2, NULL, NULL) == SCHED_DRAW, "cell 0,2 draw");
    CHECK(sched_cell_result(&s, 2, 0, NULL, NULL) == -1 && !sched_cell_shown(&s, 2, 0), "second half cell in a half league");
    SchedRank r[SCHED_TEAMS];
    sched_ranking(&s, r);
    CHECK(r[0].team == 1 && r[0].wins == 2 && r[0].score == 6 && r[0].place == 1, "league first %d (%d)", r[0].team,
          r[0].score);
    CHECK(r[1].team == 0 && r[1].score == 1 && r[1].draws == 1 && r[1].losses == 1 && r[1].place == 2,
          "league second %d (%d)", r[1].team, r[1].score);
    CHECK(r[2].team == 2 && r[2].score == 1 && r[2].place == -1, "league third %d (%d, place %d)", r[2].team,
          r[2].score, r[2].place);

    /* picking: a 4-team league plays (3,2) first when asked */
    sched_start(&s, SCHED_FULL_LEAGUE, 4);
    CHECK(sched_pick(&s, 2, 3) && sched_home(&s) == 3 && sched_away(&s) == 2, "picked 3 v 2");
    CHECK(!sched_pick(&s, 3, 2), "picked a second-half cell in the first half");

    /* tournament ranking, 4 teams all home: 0 champion, 2 runner-up, 1 and 3 out first */
    sched_start(&s, SCHED_TOURNAMENT, 4);
    while (!sched_finished(&s)) {
        sched_result(&s, SCHED_HOME, NULL, NULL);
        sched_step(&s);
    }
    sched_ranking(&s, r);
    CHECK(r[0].team == 0 && r[0].score == 1003 && r[0].place == 1, "tournament first %d (%d)", r[0].team, r[0].score);
    CHECK(r[1].team == 2 && r[1].score == 1000 && r[1].place == 2, "tournament second %d (%d)", r[1].team, r[1].score);
    CHECK(r[2].team == 1 && r[2].score == 0 && r[2].place == 3 && r[3].team == 3 && r[3].place == -1,
          "tournament third %d / %d", r[2].team, r[3].team);
    CHECK(sched_round(&s) == -1, "round after the end");
}

/* FUN_08839acc: 20 points, plus or minus 5% of the gap, only within 400. */
static void rating(void)
{
    MatchKept a = {1000, 0, 0}, b = {1000, 0, 0};
    match_progress_rate(&a, &b, 0, false, true, true);
    CHECK(a.rating == 1020 && b.rating == 980 && a.battles == 1 && b.battles == 1 && a.wins == 1 && b.wins == 0,
          "even: %d %d", a.rating, b.rating);
    a = (MatchKept){1020, 1, 1}, b = (MatchKept){1000, 0, 0};
    match_progress_rate(&a, &b, 0, false, true, true); /* the higher wins: 20 - floor(20 x 0.05) */
    CHECK(a.rating == 1039 && b.rating == 981, "higher won: %d %d", a.rating, b.rating);
    a = (MatchKept){1000, 0, 0}, b = (MatchKept){1300, 0, 0};
    match_progress_rate(&a, &b, 0, false, true, true); /* the lower wins: 20 + 15 */
    CHECK(a.rating == 1035 && b.rating == 1265, "lower won: %d %d", a.rating, b.rating);
    a = (MatchKept){1000, 0, 0}, b = (MatchKept){1401, 0, 0};
    match_progress_rate(&a, &b, 1, false, true, true); /* a gap over 400: no change */
    CHECK(a.rating == 1000 && b.rating == 1401 && b.wins == 1, "gap 401: %d %d", a.rating, b.rating);
    a = (MatchKept){1000, 0, 0}, b = (MatchKept){1000, 0, 0};
    match_progress_rate(&a, &b, 2, false, true, true); /* a draw: battles only */
    CHECK(a.rating == 1000 && b.rating == 1000 && a.battles == 1 && a.wins == 0 && b.wins == 0, "draw");
    a = (MatchKept){1000, 0, 0}, b = (MatchKept){1000, 0, 0};
    match_progress_rate(&a, &b, 0, true, true, false); /* rated card: only the card's own team */
    CHECK(a.rating == 1020 && b.rating == 1000, "rated, mine won: %d %d", a.rating, b.rating);
    a = (MatchKept){1000, 0, 0}, b = (MatchKept){1000, 0, 0};
    match_progress_rate(&a, &b, 1, true, true, false);
    CHECK(a.rating == 980 && b.rating == 1000, "rated, mine lost: %d %d", a.rating, b.rating);
    a = (MatchKept){10, 0, 0}, b = (MatchKept){0, 0, 0};
    match_progress_rate(&a, &b, 1, false, true, true); /* clamped at 0 */
    CHECK(a.rating == 0 && b.rating == 20, "clamp: %d %d", a.rating, b.rating);
}

static void refusals(void)
{
    MatchSchedule s;
    CHECK(!sched_start(&s, SCHED_TOURNAMENT, 1), "1 team accepted");
    CHECK(!sched_start(&s, SCHED_TOURNAMENT, 17), "17 teams accepted");
    CHECK(!sched_start(&s, 3, 4), "type 3 accepted");
    CHECK(sched_finished(&s) && sched_home(&s) == -1, "refused schedule runs");
}

int main(void)
{
    tournament_fixed_orders();
    tournament_play_through();
    league_play_through();
    table_and_ranking();
    rating();
    refusals();
    if (failures) {
        printf("match_schedule: %d failures\n", failures);
        return 1;
    }
    printf("match_schedule: all checks passed\n");
    return 0;
}
