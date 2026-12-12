/* The order of a Match Card's battles and their results, for Matchmaking's Start Match:
 * hand-written from CTournamentGame (FUN_08adaa74..FUN_08adb5d0, with the tree of
 * TOURNAMENT::CTree FUN_08ada35c) and CLeagueGame (FUN_08929500..FUN_0892a3a8, with
 * LEAGUE::CTable). docs/matchmaking.md, "Start Match", has the trace.
 *
 * Teams are numbered by their place in the card's battle order (0..n-1), as the game's
 * schedule numbers them; the card maps them to entries (+0x1E4). */
#ifndef GAME_MATCH_SCHEDULE_H
#define GAME_MATCH_SCHEDULE_H

#include <stdbool.h>

#define SCHED_TEAMS 16
#define SCHED_NODES (SCHED_TEAMS - 1)

enum { SCHED_TOURNAMENT = 0, SCHED_HALF_LEAGUE = 1, SCHED_FULL_LEAGUE = 2 };
/* A battle's result (FUN_08adb8e4 / FUN_0892a3a8): the home side won, the away side
 * won, or neither. */
enum { SCHED_HOME = 0, SCHED_AWAY = 1, SCHED_DRAW = 2 };
/* A side's record of one battle (LEAGUE::CRecode, 3 values; the tournament keeps the
 * first, the durability %). */
typedef struct SchedRecord {
    float durability;
    float value1, value2; /* FUN_0889df04 / FUN_0889df84 (not traced further) */
} SchedRecord;

/* TOURNAMENT::CNode with its CData. */
typedef struct SchedNode {
    int parent, child[2]; /* node numbers, -1 none */
    int depth, position;  /* +0xC, +0xD: the root is depth 0; position left to right */
    int result;           /* SCHED_HOME / AWAY / DRAW, -1 not decided */
    int slot[2];          /* the teams, -1 not known yet */
    float vital[2];
} SchedNode;

typedef struct SchedPair {
    int status; /* 0 to play, 2 played */
    int result;
    SchedRecord rec[2]; /* [0] the row team's (home in the first half), [1] the column team's */
} SchedPair;

typedef struct MatchSchedule {
    int type, teams;
    bool started, finished;
    int played; /* battles recorded so far */
    /* tournament */
    SchedNode node[SCHED_NODES];
    int nodes, order[SCHED_NODES], current;
    bool alive[SCHED_TEAMS];
    /* league */
    int row, col, half;
    SchedPair pair[2][SCHED_TEAMS][SCHED_TEAMS]; /* [half][row][col], row > col */
} MatchSchedule;

/* Makes the schedule for `teams` (2-16) of a type and starts it (StartSchedule).
 * False for fewer than 2 or more than 16. */
bool sched_start(MatchSchedule *s, int type, int teams);
bool sched_finished(const MatchSchedule *s);
/* The next battle's sides (GetHomeTeam / GetAwayTeam), -1 when finished. */
int sched_home(const MatchSchedule *s);
int sched_away(const MatchSchedule *s);
/* Records the current battle (UpdateResult): the result and each side's record. */
void sched_result(MatchSchedule *s, int result, const SchedRecord *home, const SchedRecord *away);
/* Moves on to the next battle (StepSchedule); false when there is none. */
bool sched_step(MatchSchedule *s);
/* How many battles a league has (LEAGUE::CTable +8): n (n - 1) / 2 a half. */
int sched_league_games(int teams);
/* The tournament's winner, -1 none (not finished, or the final was drawn). */
int sched_champion(const MatchSchedule *s);

/* The tournament: the next battle's depth in the tree (0 the final, 1 a semifinal;
 * FUN_08ada24c picks texts 0xA4 / 0xA5 / 0xA6 by it), -1 none. */
int sched_round(const MatchSchedule *s);
/* The league's half being played (FUN_08929ea0): 0 the first, 1 the second. */
int sched_half(const MatchSchedule *s);

/* The league table's cell (row, col) of teams `row` and `col`: above the diagonal
 * (col > row) the first half's battle, below it the second's (CResultItem
 * FUN_08931054). Its battle, or NULL for the diagonal. */
const SchedPair *sched_cell(const MatchSchedule *s, int row, int col);
/* The cell's result for the row team (FUN_08928cf4 / FUN_0892886c): SCHED_HOME it won,
 * SCHED_AWAY it lost, SCHED_DRAW, -1 not played; and the two sides' records, the row
 * team's first. */
int sched_cell_result(const MatchSchedule *s, int row, int col, SchedRecord *mine, SchedRecord *theirs);
/* CResultTableWnd: a cell shows its result once played in the half being played or an
 * earlier one (FUN_08931054). */
bool sched_cell_shown(const MatchSchedule *s, int row, int col);
/* Change Battle Card (triangle + D-pad, FUN_0892f4d4 / FUN_08929d34): the cell can be
 * the next battle (unplayed, in the half being played); sched_pick makes it so. */
bool sched_cell_pickable(const MatchSchedule *s, int row, int col);
bool sched_pick(MatchSchedule *s, int row, int col);
/* The cell the next battle is in, as the table shows it. */
void sched_current_cell(const MatchSchedule *s, int *row, int *col);

/* CRankingWnd::CResult (FUN_08a3f618 tournament, FUN_08a409a0 league): the team's
 * score; a league also counts its wins, losses and draws. Teams are ranked by score,
 * highest first, then by number (the sort FUN_08b41288 with 0x08a3f570). */
typedef struct SchedRank {
    int team, wins, losses, draws, score;
    int place; /* 1.., -1 the same score as the team above (FUN_08a3ef98) */
} SchedRank;
void sched_ranking(const MatchSchedule *s, SchedRank *out);

#endif
