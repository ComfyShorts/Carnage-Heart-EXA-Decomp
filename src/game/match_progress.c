/* See match_progress.h. */
#include "match_progress.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "game_rng.h"
#include "match_export.h"
#include "savedata.h"

/* The Match Card (CMatchMakeDataBase, 0x394 bytes; matchmake.c has the whole layout). */
#define C_ENTRIES 0x020
#define C_ENTRY 0x024 /* 16 x 0x1C: +0 team, +0x18 -1 the card's own team */
#define ENTRY_SIZE 0x1C
#define C_ORDER 0x1E4
#define C_STYLE 0x224
#define C_REG 0x228
#define C_STAGES 0x310
#define STAGES 25
#define C_FIXED 0x374
#define C_SEED 0x378
#define C_RATED 0x38C
#define C_RESULTS 0x390
#define TEAMS 16

/* the team card's words kept aside (FUN_08ad34b4 / 3494 / 34a4) */
#define T_RATING 0x338
#define T_BATTLES 0x330
#define T_WINS 0x334
#define RATING_MAX 99999999

static struct {
    bool running;
    int card;
    MatchSchedule sched;
    MatchKept kept[TEAMS]; /* by entry */
    /* a Full League's maps and seeds, one per pair for both halves (CMatchMakeFlow
     * +0x12b0, made at the start, FUN_08947ffc; used by FUN_0894901c) */
    int pair_stage[TEAMS * (TEAMS - 1) / 2];
    uint32_t pair_seed[TEAMS * (TEAMS - 1) / 2];
} g;

static int rd(const uint8_t *p)
{
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

static void wr(uint8_t *p, int v)
{
    int32_t x = v;
    memcpy(p, &x, 4);
}

static float rdf(const uint8_t *p)
{
    float f;
    memcpy(&f, p, 4);
    return f;
}

static uint8_t *card(void) { return match_card(g.card); }
static int entries(void) { return SDL_clamp(rd(card() + C_ENTRIES), 0, TEAMS); }

/* FUN_08945fac: the schedule's team k is the card's order[k]'th entry. */
static int entry_of(int k)
{
    if (k < 0 || k >= entries())
        return -1;
    int e = rd(card() + C_ORDER + 4 * k);
    return e >= 0 && e < entries() ? e : -1;
}

int match_progress_team(int k)
{
    if (!g.running)
        return -1;
    int e = entry_of(k);
    return e < 0 ? -1 : rd(card() + C_ENTRY + ENTRY_SIZE * e);
}

static int battle_number(void);
static uint32_t fixed_draw(int battle);
static int stage_from(uint32_t v);

/* One battle's map and seed: Fixed Random Number Mode draws them from the card's
 * seed, else the system's random numbers. */
static void pick_land(int battle, int *stage, uint32_t *seed)
{
    if (rd(card() + C_FIXED)) {
        uint32_t v = fixed_draw(battle);
        *stage = stage_from(v);
        *seed = v;
    } else { /* FUN_08946460 and the system's generator */
        *stage = stage_from((uint32_t)SDL_rand_bits());
        *seed = (uint32_t)SDL_rand_bits();
    }
}

bool match_progress_start(int card_index)
{
    memset(&g, 0, sizeof g);
    g.card = card_index;
    uint8_t *c = match_card(card_index);
    if (!c)
        return false;
    int style = rd(c + C_STYLE), n = entries();
    if (!sched_start(&g.sched, style, n)) {
        SDL_Log("[match] Start Match: card %d can't start (style %d, %d teams)", card_index + 1, style, n);
        return false;
    }
    /* KeepMatchTeam (FUN_08838f64) */
    for (int e = 0; e < n; e++) {
        int team = rd(c + C_ENTRY + ENTRY_SIZE * e);
        g.kept[e].rating = savedata_team_word(team, T_RATING);
        g.kept[e].battles = savedata_team_word(team, T_BATTLES);
        g.kept[e].wins = savedata_team_word(team, T_WINS);
    }
    if (style == SCHED_FULL_LEAGUE)
        for (int k = 0; k < sched_league_games(n); k++)
            pick_land(k, &g.pair_stage[k], &g.pair_seed[k]);
    g.running = true;
    SDL_Log("[match] Start Match: card %d, %s, %d teams, %s", card_index + 1,
            style == 0 ? "tournament" : style == 1 ? "half league" : "full league", n,
            rd(c + C_FIXED) ? "fixed random numbers" : "random maps");
    return true;
}

bool match_progress_running(void) { return g.running; }
int match_progress_card(void) { return g.running ? g.card : -1; }
const MatchSchedule *match_progress_schedule(void) { return g.running ? &g.sched : NULL; }

/* The battle's number for Fixed Random Number Mode: the tournament's place in its
 * order (+0x10), a league pair's place in its table (FUN_0892921c / FUN_089293ec, the
 * same in both halves of a Full League). */
static int battle_number(void)
{
    const MatchSchedule *s = &g.sched;
    if (s->type == SCHED_TOURNAMENT)
        return s->current;
    /* FUN_089293ec(table, x, y), x > y: count - (n - y)(n - y - 1) / 2 + x - y - 1 */
    int n = s->teams, x = s->row, y = s->col, m = n - y;
    return sched_league_games(n) - m * (m - 1) / 2 + x - y - 1;
}

/* FUN_08946160 / FUN_089462ac: the seeded generator (DAT_08ca3f18) restarted from the
 * card's seed (+0x378), its (battle + 1)'th number: the map among the card's maps in
 * Select Map order, and the same number as the land's seed. */
static uint32_t fixed_draw(int battle)
{
    static GameRng rng;
    game_rng_seed(&rng, (uint32_t)rd(card() + C_SEED));
    uint32_t v = 0;
    for (int k = 0; k <= battle; k++)
        v = game_rng_next(&rng);
    return v;
}

static int stage_from(uint32_t v)
{
    int list[STAGES], n = 0;
    for (int st = 0; st < STAGES; st++)
        if (rd(card() + C_STAGES + 4 * st))
            list[n++] = st;
    return n ? list[v % (uint32_t)n] : 0; /* FUN_08946460 gives 0xAF for none; the menu needs one */
}

bool match_progress_battle(MatchBattle *out)
{
    memset(out, 0, sizeof *out);
    if (!g.running || sched_finished(&g.sched))
        return false;
    /* FUN_08ad34cc(+0x40, 0) takes the away team, (.., 1) the home team; the port's
     * side 0 is the game's slot 1 (the Test Program's Friend team, yours) */
    out->team[0] = match_progress_team(sched_home(&g.sched));
    out->team[1] = match_progress_team(sched_away(&g.sched));
    if (out->team[0] < 0 || out->team[1] < 0)
        return false;
    int k = battle_number();
    if (g.sched.type == SCHED_FULL_LEAGUE && k >= 0 && k < sched_league_games(g.sched.teams)) {
        out->stage = g.pair_stage[k];
        out->seed = g.pair_seed[k];
    } else {
        pick_land(k, &out->stage, &out->seed);
    }
    const uint8_t *reg = card() + C_REG; /* copied into the battle's CBattleParam */
    out->condition = rd(reg + 0x00);
    out->map_size = rdf(reg + 0x04);
    out->time_limit = rdf(reg + 0x08);
    out->off_map_limit = rdf(reg + 0x0C);
    out->barricade = rd(reg + 0x10);
    for (int d = 0; d < 4; d++)
        out->damage_on[d] = rd(reg + 0x18 + 4 * d) != 0;
    SDL_Log("[match] battle %d: team %d (home) vs team %d (away), map %d, seed 0x%08X", g.sched.played + 1,
            out->team[0] + 1, out->team[1] + 1, out->stage, (unsigned)out->seed);
    return true;
}

void match_progress_rate(MatchKept *a, MatchKept *b, int result, bool rated_card, bool a_mine, bool b_mine)
{
    if (a->battles < 0x7FFFFFFF)
        a->battles++;
    if (b->battles < 0x7FFFFFFF)
        b->battles++;
    if (result != 0 && result != 1)
        return;
    MatchKept *win = result == 0 ? a : b, *lose = result == 0 ? b : a;
    bool win_mine = result == 0 ? a_mine : b_mine, lose_mine = result == 0 ? b_mine : a_mine;
    if (win->wins < 0x7FFFFFFF)
        win->wins++;
    float gap = (float)(lose->rating - win->rating);
    if (fabsf(gap) > 400.0f)
        return;
    int step = (int)floorf(fabsf(gap) * 0.05f);
    if (gap < 0.0f)
        step = -step;
    int w = SDL_clamp(win->rating + 20 + step, 0, RATING_MAX);
    int l = SDL_clamp(lose->rating - (20 + step), 0, RATING_MAX);
    if (!rated_card || win_mine == lose_mine) {
        win->rating = w;
        lose->rating = l;
    } else if (win_mine) {
        win->rating = w;
    } else {
        lose->rating = l;
    }
}

bool match_progress_result(MatchBattleResult *r)
{
    if (!g.running || sched_finished(&g.sched))
        return true;
    int home = sched_home(&g.sched), away = sched_away(&g.sched);
    /* the port's side 0 is the home team (FUN_08adb8e4: the game's 1, slot 1 won) */
    int res = r->result == 0 ? SCHED_HOME : r->result == 1 ? SCHED_AWAY : SCHED_DRAW;
    SchedRecord rh = {r->durability[0], (float)r->okes_left[0], r->leader_down[0]};
    SchedRecord ra = {r->durability[1], (float)r->okes_left[1], r->leader_down[1]};
    sched_result(&g.sched, res, &rh, &ra);
    int eh = entry_of(home), ea = entry_of(away);
    if (eh >= 0 && ea >= 0) {
        r->rating_before[0] = g.kept[eh].rating;
        r->rating_before[1] = g.kept[ea].rating;
        uint8_t *c = card();
        bool rated = rd(c + C_RATED) == 1;
        bool mine_h = rd(c + C_ENTRY + ENTRY_SIZE * eh + 0x18) == -1;
        bool mine_a = rd(c + C_ENTRY + ENTRY_SIZE * ea + 0x18) == -1;
        match_progress_rate(&g.kept[eh], &g.kept[ea], res == SCHED_HOME ? 0 : res == SCHED_AWAY ? 1 : 2, rated,
                            mine_h, mine_a);
        SDL_Log("[match] result %s: team %d rating %d, team %d rating %d",
                res == SCHED_HOME ? "home won" : res == SCHED_AWAY ? "away won" : "draw",
                match_progress_team(home) + 1, g.kept[eh].rating, match_progress_team(away) + 1, g.kept[ea].rating);
        r->rating_after[0] = g.kept[eh].rating;
        r->rating_after[1] = g.kept[ea].rating;
    }
    return !sched_step(&g.sched);
}

bool match_progress_pick(int row, int col)
{
    return g.running && sched_pick(&g.sched, row, col);
}

void match_progress_end(bool keep)
{
    if (!g.running)
        return;
    if (keep) { /* ReturnMatchTeam (FUN_08839084), FUN_08946618 */
        uint8_t *c = card();
        for (int e = 0; e < entries(); e++) {
            int team = rd(c + C_ENTRY + ENTRY_SIZE * e);
            savedata_team_set_word(team, T_RATING, g.kept[e].rating);
            savedata_team_set_word(team, T_BATTLES, g.kept[e].battles);
            savedata_team_set_word(team, T_WINS, g.kept[e].wins);
        }
        int done = rd(c + C_RESULTS);
        if (done < 0x7FFFFFFF)
            wr(c + C_RESULTS, done + 1);
        SDL_Log("[match] finished: the results go to the team cards (card %d, %d matches)", g.card + 1, done + 1);
    } else {
        SDL_Log("[match] stopped: the teams keep their records");
    }
    g.running = false;
}
