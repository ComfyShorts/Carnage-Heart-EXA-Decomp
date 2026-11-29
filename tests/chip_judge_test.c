/* The late chips that did nothing before: Determine Remaining (0x0A), the target
 * judges (0x15-0x18), Assess Line of Fire (0x19), Activate Option (0x2D), Change
 * Sight Location (0x30), Change Camera View (0x33) and Alert (0x34). Each chip runs in
 * the battle simulation on a small hand-made program, against what the game's code
 * (the Ghidra export, see docs/battle.md) says it should answer.
 *
 *   chexa-chip-judge-test [-v]
 *
 * Needs no game files: the OKEs are blank records with only a program, so every
 * number the simulation would read from the EBOOT takes its fallback (no options
 * fitted, weapon abilities 0, body class 5). State the EBOOT would supply is set by
 * hand after the battle starts. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_sim.h"

static int g_fail, g_checks, g_verbose;

#define CHECK(cond, ...) \
    do { \
        g_checks++; \
        if (!(cond)) { \
            g_fail++; \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } else if (g_verbose) { \
            printf("ok   "); \
            printf(__VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

/* A program as a column of chips going down from the top-left cell of a 15-wide
 * grid, ending with a Return. */
#define W 15
typedef struct Prog { PgChipCommand *c; int n; } Prog;

static PgChipCommand *put(Prog *p, int type, const int *bytes, int nbytes)
{
    PgChipCommand *c = &p->c[p->n++ * W];
    memset(c, 0, sizeof *c);
    c->b[0] = (uint8_t)(0x80 | type);
    c->b[1] = 0x44; /* exit down, branch down */
    for (int i = 0; i < nbytes && i < 6; i++)
        c->b[2 + i] = (uint8_t)bytes[i];
    return c;
}

static void end(Prog *p)
{
    PgChipCommand *c = &p->c[p->n * W];
    memset(c, 0, sizeof *c);
    c->b[0] = 0x80 | PGCHIP_RETURN;
    c->b[1] = 0x40;
}

static void set_counter(Prog *p, int dest, int32_t value)
{
    int b[6] = {value & 0xFF, (value >> 8) & 0xFF, (value >> 16) & 0xFF, (value >> 24) & 0xFF,
                (dest & 0xF) | PGCOUNTER_VALUE << 4, PGCOUNTER_SET};
    put(p, 0x06, b, 6);
}

static Prog prog_of(Oke *o)
{
    memset(&o->rec.software, 0, sizeof o->rec.software);
    o->rec.software.width[0] = W;
    o->rec.software.start[0] = 0;
    return (Prog){o->rec.software.main, 0};
}

static Battle g_b;
static PgChipHistory g_hist[MAX_OKES];

/* Three OKEs: 0 and 1 on your side, 2 on the other. */
static void setup(void)
{
    memset(&g_b, 0, sizeof g_b);
    g_b.count = 3;
    g_b.oke[0].side = g_b.oke[1].side = 0;
    g_b.oke[2].side = 1;
    g_b.oke[1].member = 1;
    for (int i = 0; i < 3; i++) {
        g_b.oke[i].spot = -1;
        prog_of(&g_b.oke[i]);
    }
    g_b.time_limit = 180.0f;
    g_b.map_size = 180.0f;
}

static void start(void)
{
    battle_sim_start(&g_b, 1);
    for (int i = 0; i < g_b.count; i++) {
        memset(&g_hist[i], 0, sizeof g_hist[i]);
        g_b.history[i] = &g_hist[i];
    }
}

static void run(float seconds)
{
    for (int n = 0; n < (int)(seconds * 60.0f + 0.5f); n++)
        battle_sim_step(&g_b, 1.0f / 60.0f);
}

static int result_at(int i, int row)
{
    int r = -1;
    for (int k = 0; k < g_hist[i].count; k++)
        if (g_hist[i].entries[k].position == row * W && g_hist[i].entries[k].program == 0)
            r = g_hist[i].entries[k].result;
    return r;
}

static void lock(int from, int to)
{
    g_b.oke[from].locked = true;
    g_b.oke[from].target = to;
}

/* One judge chip for OKE 0, branching right into "c7 = 1"; falling through sets
 * c7 = 2. `prep` runs after the start, before the chips do. Returns 1 when the judge
 * branched, 0 when it didn't, -1 when neither ran. */
typedef void (*Prep)(void);

static int judge(int type, const int *bytes, int nbytes, Prep prep)
{
    setup();
    Prog p = prog_of(&g_b.oke[0]);
    PgChipCommand *j = put(&p, type, bytes, nbytes);
    j->b[1] = 0x24; /* exit down, branch right */
    set_counter(&p, 7, 200);
    end(&p);
    PgChipCommand *yes = &p.c[0 * W + 1];
    memset(yes, 0, sizeof *yes);
    yes->b[0] = 0x80 | 0x06;
    yes->b[1] = 0x44;
    yes->b[2] = 100;
    yes->b[6] = 7 | PGCOUNTER_VALUE << 4;
    PgChipCommand *ret = &p.c[1 * W + 1];
    memset(ret, 0, sizeof *ret);
    ret->b[0] = 0x80 | PGCHIP_RETURN;
    ret->b[1] = 0x40;
    start();
    if (prep)
        prep();
    run(0.25f);
    int32_t c7 = g_b.oke[0].counters[7];
    return c7 == 100 ? 1 : c7 == 200 ? 0 : -1;
}

/* ---- Determine Remaining (0x0A) ---- */

static void prep_ammo(void)
{
    g_b.oke[0].weapon[1] = 3;
    g_b.oke[0].ammo[1] = 30;
    g_b.oke[0].option_uses[1] = 3;
}

static void remaining_test(void)
{
    /* bytes: b2-b3 the value (16-bit), b4 what, b5 how (0 at least, 2 equal, else at most) */
    CHECK(judge(0x0A, (int[]){30, 0, 2, 0}, 4, prep_ammo) == 1, "Determine Remaining: slot 2's 30 rounds at least 30");
    CHECK(judge(0x0A, (int[]){31, 0, 2, 0}, 4, prep_ammo) == 0, "Determine Remaining: 30 rounds not at least 31");
    CHECK(judge(0x0A, (int[]){30, 0, 2, 2}, 4, prep_ammo) == 1, "Determine Remaining: 30 rounds equal 30");
    CHECK(judge(0x0A, (int[]){29, 0, 2, 1}, 4, prep_ammo) == 0, "Determine Remaining: 30 rounds not at most 29");
    CHECK(judge(0x0A, (int[]){0, 0, 0, 2}, 4, prep_ammo) == 1,
          "Determine Remaining: b4 0 with no weapon readied counts 0");
    CHECK(judge(0x0A, (int[]){3, 0, 7, 2}, 4, prep_ammo) == 1, "Determine Remaining: b4 7 is option slot 1's 3 uses");
    CHECK(judge(0x0A, (int[]){0x2C, 0x01, 2, 1}, 4, prep_ammo) == 1,
          "Determine Remaining: the value is 16 bits (30 at most 300)");
}

/* ---- Assess Target Movement (0x15) ---- */

static void prep_defending(void)
{
    lock(0, 2);
    g_b.oke[2].act = ACT_DEFEND;
    g_b.oke[2].act_left = 10.0f;
}
static void prep_defending_unlocked(void)
{
    g_b.oke[2].act = ACT_DEFEND;
    g_b.oke[2].act_left = 10.0f;
}
static void prep_locks_back(void)
{
    lock(0, 2);
    lock(2, 0);
}
static void prep_hot(void)
{
    lock(0, 2);
    g_b.oke[2].heat = g_b.oke[2].heat_max * 2;
}
static void prep_shield(void)
{
    lock(0, 2);
    g_b.oke[2].option_id[0] = 9;
    g_b.oke[2].option_left[0] = 5.0f;
}
static void prep_lock_only(void) { lock(0, 2); }

static void movement_test(void)
{
    CHECK(judge(0x15, (int[]){6}, 1, prep_defending) == 1, "Target Movement 6: the target is defending");
    CHECK(judge(0x15, (int[]){5}, 1, prep_defending) == 0, "Target Movement 5: it isn't attacking");
    CHECK(judge(0x15, (int[]){6}, 1, prep_defending_unlocked) == 0, "Target Movement: no lock, always no");
    CHECK(judge(0x15, (int[]){0}, 1, prep_lock_only) == 1, "Target Movement 0: an idle target");
    CHECK(judge(0x15, (int[]){11}, 1, prep_locks_back) == 1, "Target Movement 11: the target has us locked");
    CHECK(judge(0x15, (int[]){11}, 1, prep_lock_only) == 0, "Target Movement 11: it hasn't");
    CHECK(judge(0x15, (int[]){10}, 1, prep_hot) == 1, "Target Movement 10: its heat is over the limit");
    CHECK(judge(0x15, (int[]){10}, 1, prep_lock_only) == 0, "Target Movement 10: a cold target");
    CHECK(judge(0x15, (int[]){9}, 1, prep_shield) == 1, "Target Movement 9: its shield option (type 9) runs");
    CHECK(judge(0x15, (int[]){9}, 1, prep_lock_only) == 0, "Target Movement 9: no shield");
}

/* ---- Assess Target Code (0x16) ---- */

static void body7(void)
{
    int32_t body = 7;
    memcpy(g_b.oke[2].rec.hardware + 0x240, &body, sizeof body);
}
static void prep_body7(void)
{
    body7();
    lock(0, 2);
}

static void code_test(void)
{
    CHECK(judge(0x16, (int[]){7}, 1, prep_body7) == 1, "Target Code: body 7 is code 7");
    CHECK(judge(0x16, (int[]){8}, 1, prep_body7) == 0, "Target Code: body 7 isn't code 8");
    CHECK(judge(0x16, (int[]){0x25 + 5}, 1, prep_body7) == 1,
          "Target Code 0x2A: body class 5 (the fallback without the EBOOT) is code 0x25 + 5");
    CHECK(judge(0x16, (int[]){0x80}, 1, NULL) == 1, "Target Code: a negative code without a lock is true");
    CHECK(judge(0x16, (int[]){7}, 1, NULL) == 0, "Target Code: code 7 without a lock is false");
    CHECK(judge(0x16, (int[]){0x80}, 1, prep_body7) == 0, "Target Code: a negative code with a lock is false");
}

/* ---- Assess Target Lock-On Alert (0x17) ---- */

static void prep_two_locks(void)
{
    lock(1, 0);
    lock(2, 0);
}
static void prep_one_lock(void) { lock(2, 0); }

static void alert_judge_test(void)
{
    CHECK(judge(0x17, (int[]){2}, 1, prep_two_locks) == 1, "Lock-On Alert 2: two OKEs (a team-mate too) lock on us");
    CHECK(judge(0x17, (int[]){3}, 1, prep_two_locks) == 0, "Lock-On Alert 3: only two");
    CHECK(judge(0x17, (int[]){1}, 1, prep_one_lock) == 1, "Lock-On Alert 1: the enemy locks on us");
    CHECK(judge(0x17, (int[]){1}, 1, NULL) == 0, "Lock-On Alert 1: nobody locks on us");
}

/* ---- Assess Target Weapon (0x18) ---- */

static void weapon_test(void)
{
    /* Without the EBOOT every weapon's ability reads 0. */
    CHECK(judge(0x18, (int[]){0, 0}, 2, prep_lock_only) == 1, "Target Weapon: slot 0's ability is 0 (fallback)");
    CHECK(judge(0x18, (int[]){0, 3}, 2, prep_lock_only) == 0, "Target Weapon: slot 0's ability isn't 3");
    CHECK(judge(0x18, (int[]){0, 15}, 2, prep_lock_only) == 0, "Target Weapon 15: 0 isn't one of 15-18");
    CHECK(judge(0x18, (int[]){0, 0}, 2, NULL) == 0, "Target Weapon: no lock, always no");
}

/* ---- Assess Line of Fire (0x19) ---- */

static void place(int i, float x, float y)
{
    g_b.oke[i].x = x;
    g_b.oke[i].y = y;
}
static void prep_ally_between(void)
{
    lock(0, 2);
    place(0, 360, 500);
    place(1, 360, 400);
    place(2, 360, 300);
}
static void prep_ally_aside(void)
{
    lock(0, 2);
    place(0, 360, 500);
    place(1, 460, 400);
    place(2, 360, 300);
}

static void line_of_fire_test(void)
{
    CHECK(judge(0x19, (int[]){1}, 1, prep_ally_between) == 1, "Line of Fire 1: a team-mate stands between us and the target");
    CHECK(judge(0x19, (int[]){1}, 1, prep_ally_aside) == 0, "Line of Fire 1: the team-mate stands aside");
    CHECK(judge(0x19, (int[]){3}, 1, prep_ally_between) == 1, "Line of Fire 3: any of them");
    CHECK(judge(0x19, (int[]){0}, 1, prep_ally_between) == 0, "Line of Fire 0: no ground relief in the simulation");
    CHECK(judge(0x19, (int[]){2}, 1, prep_ally_between) == 0, "Line of Fire 2: no obstacles in the simulation");
}

/* ---- the action-like chips ---- */

/* `type` with `bytes`, then a 4 s Halt, so it runs once in the 0.25 s. */
static void once(int type, const int *bytes, int nbytes, Prep prep)
{
    setup();
    Prog p = prog_of(&g_b.oke[0]);
    put(&p, type, bytes, nbytes);
    put(&p, 0x02, (int[]){120}, 1);
    end(&p);
    start();
    if (prep)
        prep();
    run(0.25f);
}

static void prep_uses(void) { g_b.oke[0].option_uses[0] = 2; }
static void prep_running(void)
{
    g_b.oke[0].option_uses[0] = 2;
    g_b.oke[0].option_left[0] = 5.0f;
}

static void option_test(void)
{
    once(0x2D, (int[]){0}, 1, prep_uses);
    CHECK(result_at(0, 0) == 0 && g_b.oke[0].option_uses[0] == 1, "Activate Option: a use is spent (left %d, result %d)",
          g_b.oke[0].option_uses[0], result_at(0, 0));
    once(0x2D, (int[]){0}, 1, NULL);
    CHECK(result_at(0, 0) == 10, "Activate Option with no uses: refused 10 (got %d)", result_at(0, 0));
    once(0x2D, (int[]){0}, 1, prep_running);
    CHECK(result_at(0, 0) == 0xB && g_b.oke[0].option_uses[0] == 2,
          "Activate Option while it runs: refused 0xB, no use spent (got %d, %d left)", result_at(0, 0),
          g_b.oke[0].option_uses[0]);
    CHECK(g_b.oke[0].option_left[0] < 5.0f && g_b.oke[0].option_left[0] > 4.5f,
          "a running option counts down (%.2f s left after 0.25 s)", g_b.oke[0].option_left[0]);
    once(0x05, (int[]){3, 0x20}, 2, prep_uses);
    CHECK(g_b.oke[0].counters[3] == 200, "Input Counter 0x20: option slot 0's uses x 100 (got %d)",
          (int)g_b.oke[0].counters[3]);
}

static void sight_test(void)
{
    once(0x30, (int[]){2}, 1, NULL);
    CHECK(result_at(0, 0) == 0xC && g_b.oke[0].sight_part == -1,
          "Change Sight Location without a lock: refused 0xC (got %d, part %d)", result_at(0, 0), g_b.oke[0].sight_part);
    once(0x30, (int[]){2}, 1, prep_lock_only);
    CHECK(result_at(0, 0) == 0 && g_b.oke[0].sight_part == 1, "Change Sight Location 2: +0x9f80 = 1 (got %d)",
          g_b.oke[0].sight_part);
}

static void alert_test(void)
{
    once(0x34, (int[]){1, 2, 3}, 3, NULL);
    const Oke *o = &g_b.oke[0];
    CHECK(result_at(0, 0) == 0 && o->alert_sound == 1 && o->alert_display == 2,
          "Alert: sound 1, display 2 (got %d, %d)", o->alert_sound, o->alert_display);
    CHECK(o->alert_display_left > 2.5f && o->alert_display_left < 3.0f, "Alert: 3 s, counting down (%.2f left)",
          o->alert_display_left);
    once(0x34, (int[]){5, 5, 3}, 3, NULL);
    CHECK(g_b.oke[0].alert_sound == -1 && g_b.oke[0].alert_display == -1, "Alert 5 / 5: both off");
}

static void camera_test(void)
{
    once(0x33, (int[]){3, 2}, 2, NULL);
    CHECK(result_at(0, 0) == 0 && g_b.camera_mode == 3 && g_b.camera_b3 == 2 && g_b.camera_from == 0,
          "Change Camera View: mode 3, b3 2, asked by OKE 0 (got %d, %d, %d)", g_b.camera_mode, g_b.camera_b3,
          g_b.camera_from);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            g_verbose = 1;
    remaining_test();
    movement_test();
    code_test();
    alert_judge_test();
    weapon_test();
    line_of_fire_test();
    option_test();
    sight_test();
    alert_test();
    camera_test();
    printf("%s: %d of %d checks passed\n", g_fail ? "FAIL" : "PASS", g_checks - g_fail, g_checks);
    return g_fail ? 1 : 0;
}
