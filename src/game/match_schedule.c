/* See match_schedule.h. */
#include "match_schedule.h"

#include <string.h>

/* ---- the tournament ---- */

/* TOURNAMENT::CTree's links (FUN_08ada6fc): node `p` takes the first free node as its
 * first child and the next as its second, then the rest are split, the odd one to the
 * first child's side. */
static void link(MatchSchedule *s, int p, int start, int end)
{
    if (start >= end)
        return;
    s->node[p].child[0] = start;
    s->node[start].parent = p;
    s->node[start].depth = s->node[p].depth + 1;
    if (start + 1 >= end)
        return;
    s->node[p].child[1] = start + 1;
    s->node[start + 1].parent = p;
    s->node[start + 1].depth = s->node[p].depth + 1;
    int rest = end - (start + 2);
    int mid = start + 2 + rest / 2 + (rest & 1);
    link(s, start, start + 2, mid);
    link(s, start + 1, mid, end);
}

/* FUN_08ada820: the nodes of one depth numbered left to right as in a full tree. */
static int number(MatchSchedule *s, int n, int depth, int counter)
{
    SchedNode *d = &s->node[n];
    if (d->depth == depth) {
        d->position = counter;
        return counter + 1;
    }
    if (d->depth > depth)
        return counter;
    for (int c = 0; c < 2; c++)
        counter = d->child[c] >= 0 ? number(s, d->child[c], depth, counter) : counter + (1 << (depth - d->depth - 1));
    return counter;
}

/* FUN_08ada9b0: the teams go into the empty sides in order, left to right. */
static int place_teams(MatchSchedule *s, int n, int team)
{
    for (int c = 0; c < 2; c++) {
        if (s->node[n].child[c] < 0)
            s->node[n].slot[c] = team++;
        else
            team = place_teams(s, s->node[n].child[c], team);
    }
    return team;
}

static bool tour_start(MatchSchedule *s)
{
    s->nodes = s->teams - 1;
    for (int i = 0; i < s->nodes; i++) {
        SchedNode *d = &s->node[i];
        memset(d, 0, sizeof *d);
        d->parent = d->child[0] = d->child[1] = -1;
        d->result = -1;
        d->slot[0] = d->slot[1] = -1;
    }
    link(s, 0, 1, s->nodes);
    int deepest = 0;
    for (int i = 0; i < s->nodes; i++)
        if (s->node[i].depth > deepest)
            deepest = s->node[i].depth;
    for (int d = 0; d <= deepest; d++)
        number(s, 0, d, 0);
    place_teams(s, 0, 0);
    /* FUN_08adab9c: sorted deepest first, then left to right (FUN_08adb3c0 never calls
     * two nodes equal, so the sort's own order doesn't matter). */
    for (int i = 0; i < s->nodes; i++)
        s->order[i] = i;
    for (int i = 1; i < s->nodes; i++)
        for (int j = i; j > 0; j--) {
            const SchedNode *a = &s->node[s->order[j - 1]], *b = &s->node[s->order[j]];
            bool after = a->depth < b->depth || (a->depth == b->depth && a->position > b->position);
            if (!after)
                break;
            int t = s->order[j - 1];
            s->order[j - 1] = s->order[j];
            s->order[j] = t;
        }
    for (int t = 0; t < s->teams; t++)
        s->alive[t] = true;
    s->current = 0;
    return true;
}

static int side_of(const MatchSchedule *s, int n)
{
    int p = s->node[n].parent;
    if (p < 0)
        return -1;
    return s->node[p].child[0] == n ? 0 : 1;
}

static void draw_up(MatchSchedule *s, int n);

/* FUN_08adb49c: the winner moves up, and on while the next match is already decided. */
static void move_up(MatchSchedule *s, int n)
{
    if (s->node[n].result == SCHED_DRAW) {
        draw_up(s, n);
        return;
    }
    for (int p = s->node[n].parent; p >= 0; n = p, p = s->node[n].parent) {
        if (s->node[n].result < 0)
            break;
        int winner = s->node[n].slot[s->node[n].result != SCHED_HOME];
        s->node[p].slot[side_of(s, n)] = winner;
    }
}

/* FUN_08adb5d0: a drawn match sends nobody up; the other side of the next match wins
 * it without a battle, or, if that side drew too, the next match is a draw as well. */
static void draw_up(MatchSchedule *s, int n)
{
    int side = side_of(s, n);
    if (side < 0)
        return; /* the final */
    int p = s->node[n].parent, other = 1 - side;
    SchedNode *d = &s->node[p];
    int wins_other = other == 1 ? SCHED_AWAY : SCHED_HOME;
    if (d->slot[other] < 0) {
        if (d->result == (side == 0 ? SCHED_HOME : SCHED_AWAY)) {
            d->result = SCHED_DRAW; /* the other side drew before */
            draw_up(s, p);
        } else {
            d->result = wins_other; /* whoever comes up that side wins */
        }
    } else {
        d->result = wins_other;
        move_up(s, p);
    }
}

static void tour_result(MatchSchedule *s, int result, const SchedRecord *home, const SchedRecord *away)
{
    SchedNode *d = &s->node[s->order[s->current]];
    d->result = result;
    d->vital[0] = home ? home->durability : 0.0f;
    d->vital[1] = away ? away->durability : 0.0f;
    if (result != SCHED_AWAY && d->slot[1] >= 0)
        s->alive[d->slot[1]] = false;
    if (result != SCHED_HOME && d->slot[0] >= 0)
        s->alive[d->slot[0]] = false;
    move_up(s, s->order[s->current]);
}

static bool tour_step(MatchSchedule *s)
{
    for (s->current++; s->current < s->nodes; s->current++) {
        const SchedNode *d = &s->node[s->order[s->current]];
        if (d->slot[0] >= 0 && d->slot[1] >= 0)
            return true;
    }
    s->finished = true;
    return false;
}

/* ---- the league ---- */

/* FUN_0892a27c: the next cell to play from k = row + n col on, below the diagonal. */
static bool league_find(MatchSchedule *s, int from, int to)
{
    int n = s->teams;
    for (int k = from; k < to; k++) {
        int row = k % n, col = k / n;
        if (col < row && s->pair[s->half][row][col].status == 0) {
            s->row = row;
            s->col = col;
            return true;
        }
    }
    return false;
}

static bool league_step(MatchSchedule *s)
{
    int n = s->teams, at = s->row + n * s->col;
    if (league_find(s, at, n * n) || league_find(s, 0, at))
        return true;
    if (s->type == SCHED_FULL_LEAGUE && s->half == 0) { /* the second half, sides swapped */
        s->row = 1;
        s->col = 0;
        s->half = 1;
        return true;
    }
    s->finished = true;
    return false;
}

static void league_result(MatchSchedule *s, int result, const SchedRecord *home, const SchedRecord *away)
{
    static const SchedRecord none = {0};
    SchedPair *p = &s->pair[s->half][s->row][s->col];
    bool swap = s->half == 1; /* the column team was at home */
    p->result = !swap ? result : result == SCHED_HOME ? SCHED_AWAY : result == SCHED_AWAY ? SCHED_HOME : SCHED_DRAW;
    p->rec[0] = *((swap ? away : home) ? (swap ? away : home) : &none);
    p->rec[1] = *((swap ? home : away) ? (swap ? home : away) : &none);
    p->status = 2;
}

/* ---- both ---- */

bool sched_start(MatchSchedule *s, int type, int teams)
{
    memset(s, 0, sizeof *s);
    if (teams < 2 || teams > SCHED_TEAMS || type < SCHED_TOURNAMENT || type > SCHED_FULL_LEAGUE)
        return false;
    s->type = type;
    s->teams = teams;
    s->started = true;
    if (type == SCHED_TOURNAMENT)
        return tour_start(s);
    s->row = 1;
    s->col = 0;
    s->half = 0;
    return true;
}

bool sched_finished(const MatchSchedule *s) { return !s->started || s->finished; }

int sched_home(const MatchSchedule *s)
{
    if (sched_finished(s))
        return -1;
    if (s->type == SCHED_TOURNAMENT)
        return s->node[s->order[s->current]].slot[0];
    return s->half == 0 ? s->row : s->col;
}

int sched_away(const MatchSchedule *s)
{
    if (sched_finished(s))
        return -1;
    if (s->type == SCHED_TOURNAMENT)
        return s->node[s->order[s->current]].slot[1];
    return s->half == 0 ? s->col : s->row;
}

void sched_result(MatchSchedule *s, int result, const SchedRecord *home, const SchedRecord *away)
{
    if (sched_finished(s) || result < SCHED_HOME || result > SCHED_DRAW)
        return;
    if (s->type == SCHED_TOURNAMENT)
        tour_result(s, result, home, away);
    else
        league_result(s, result, home, away);
    s->played++;
}

bool sched_step(MatchSchedule *s)
{
    if (sched_finished(s))
        return false;
    return s->type == SCHED_TOURNAMENT ? tour_step(s) : league_step(s);
}

int sched_league_games(int teams) { return teams * (teams - 1) / 2; }

int sched_champion(const MatchSchedule *s)
{
    if (s->type != SCHED_TOURNAMENT || !s->finished || s->nodes < 1)
        return -1;
    const SchedNode *root = &s->node[0];
    if (root->result != SCHED_HOME && root->result != SCHED_AWAY)
        return -1;
    return root->slot[root->result];
}

int sched_round(const MatchSchedule *s)
{
    if (s->type != SCHED_TOURNAMENT || sched_finished(s))
        return -1;
    return s->node[s->order[s->current]].depth;
}

int sched_half(const MatchSchedule *s) { return s->half; }

/* The window's cell (row, col): the game's table keeps a pair under its larger
 * number (the scan's row) and its smaller (col); CResultTableWnd shows the first
 * half's pair (a, b), a > b, in column a of row b, above the diagonal, and the second
 * half's in row a, column b (CResultItem FUN_08931054: the second half where
 * col <= row). */
const SchedPair *sched_cell(const MatchSchedule *s, int row, int col)
{
    if (s->type == SCHED_TOURNAMENT || row == col || row < 0 || col < 0 || row >= s->teams || col >= s->teams)
        return NULL;
    return col > row ? &s->pair[0][col][row] : &s->pair[1][row][col];
}

int sched_cell_result(const MatchSchedule *s, int row, int col, SchedRecord *mine, SchedRecord *theirs)
{
    const SchedPair *p = sched_cell(s, row, col);
    if (!p || p->status != 2)
        return -1;
    /* the pair keeps the result and records from its larger number's side */
    bool flip = col > row;
    if (mine)
        *mine = p->rec[flip ? 1 : 0];
    if (theirs)
        *theirs = p->rec[flip ? 0 : 1];
    if (!flip || p->result == SCHED_DRAW)
        return p->result;
    return p->result == SCHED_HOME ? SCHED_AWAY : SCHED_HOME;
}

bool sched_cell_shown(const MatchSchedule *s, int row, int col)
{
    const SchedPair *p = sched_cell(s, row, col);
    if (!p)
        return false;
    bool second = col < row;
    if (s->half == 0)
        return !second && p->status == 2;
    return !second || p->status == 2;
}

bool sched_cell_pickable(const MatchSchedule *s, int row, int col)
{
    const SchedPair *p = sched_cell(s, row, col);
    if (!p || sched_finished(s) || p->status != 0)
        return false;
    return col > row ? s->half == 0 : s->type == SCHED_FULL_LEAGUE && s->half == 1;
}

bool sched_pick(MatchSchedule *s, int row, int col)
{
    if (!sched_cell_pickable(s, row, col))
        return false;
    s->row = row > col ? row : col;
    s->col = row > col ? col : row;
    return true;
}

void sched_current_cell(const MatchSchedule *s, int *row, int *col)
{
    *row = s->half == 0 ? s->col : s->row;
    *col = s->half == 0 ? s->row : s->col;
}

/* FUN_08ada6ec: the deepest node's depth. */
static int max_depth(const MatchSchedule *s)
{
    int d = 0;
    for (int i = 0; i < s->nodes; i++)
        if (s->node[i].depth > d)
            d = s->node[i].depth;
    return d;
}

void sched_ranking(const MatchSchedule *s, SchedRank *out)
{
    int n = s->teams;
    for (int t = 0; t < n; t++) {
        SchedRank *r = &out[t];
        memset(r, 0, sizeof *r);
        r->team = t;
        r->place = -1;
        if (s->type == SCHED_TOURNAMENT) {
            /* the match nearest the final the team was in, and how it went there */
            int deepest = max_depth(s), best = deepest + 1, how = -1;
            for (int i = 0; i < s->nodes; i++) {
                const SchedNode *d = &s->node[i];
                for (int side = 0; side < 2; side++)
                    if (d->slot[side] == t && d->depth < best) {
                        best = d->depth;
                        how = d->result < 0 || d->result == SCHED_DRAW ? d->result
                              : (d->result == SCHED_HOME) == (side == 0) ? SCHED_HOME : SCHED_AWAY;
                    }
            }
            r->score = (deepest - best) * 1000 + (how == SCHED_HOME ? 3 : how == SCHED_DRAW ? 1 : 0);
        } else {
            for (int o = 0; o < n; o++) {
                if (o == t)
                    continue;
                for (int half = 0; half < (s->type == SCHED_FULL_LEAGUE ? 2 : 1); half++) {
                    const SchedPair *p = t > o ? &s->pair[half][t][o] : &s->pair[half][o][t];
                    if (p->status != 2)
                        continue;
                    int res = p->result;
                    if (t < o && res != SCHED_DRAW) /* the pair's own row is the other team */
                        res = res == SCHED_HOME ? SCHED_AWAY : SCHED_HOME;
                    r->wins += res == SCHED_HOME;
                    r->losses += res == SCHED_AWAY;
                    r->draws += res == SCHED_DRAW;
                }
            }
            r->score = r->wins * 3 + r->draws;
        }
    }
    /* score highest first, then by number; the same score shares the place above */
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0; j--) {
            SchedRank *a = &out[j - 1], *b = &out[j];
            if (a->score > b->score || (a->score == b->score && a->team < b->team))
                break;
            SchedRank t = *a;
            *a = *b;
            *b = t;
        }
    int last = 0x7FFFFFFF;
    for (int i = 0; i < n; i++) {
        out[i].place = out[i].score == last ? -1 : i + 1;
        last = out[i].score;
    }
}
