/* The counter chips (Input / Control / Send / Receive / Assess Counter, Counter-Type
 * Reticle, Counter and Lock-On): their arithmetic (pgcounter.c) against values worked
 * out by hand from the game's code, then each chip run by the battle simulation on
 * small hand-made programs.
 *
 *   chexa-counter-test [-v]
 *
 * Needs no game files: the OKEs are blank records with only a program, so every
 * number the simulation would read from the EBOOT takes its fallback. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_sim.h"
#include "pgcounter.h"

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

/* ---- pgcounter.c ---- */

/* Control Counter on a fresh array: counter 0 starts at `dest`, the operand is `value`. */
static int control(int32_t dest, int32_t value, int op, int32_t *out)
{
    int32_t c[PGCOUNTER_COUNT] = {dest};
    int r = pgcounter_control(c, 0, PGCOUNTER_VALUE, value, op);
    *out = c[0];
    return r;
}

static void arithmetic_tests(void)
{
    int32_t v;
    /* Values are x 100: 150 is 1.5. */
    CHECK(pgcounter_value(0x86A0, 0x0001) == 100000, "value from b2 / b4: 0x0001 86A0 = 100000");
    CHECK(pgcounter_value(0xFF38, -1) == -200, "negative value: 0xFFFF FF38 = -200");

    struct { int op; int32_t dest, value, want; const char *what; } k[] = {
        {PGCOUNTER_SET, 777, 150, 150, "0 set 1.5"},
        {PGCOUNTER_ADD, 250, 150, 400, "1 add: 2.5 + 1.5 = 4"},
        {PGCOUNTER_SUB, 250, 400, -150, "2 subtract: 2.5 - 4 = -1.5"},
        {PGCOUNTER_MUL, 250, 150, 375, "3 multiply: 2.5 x 1.5 = 3.75"},
        {PGCOUNTER_MUL, 333, 333, 1108, "3 multiply: 3.33 x 3.33 = 11.0889 -> 11.08 (the game's +1 on the thousandths rarely rounds up)"},
        {PGCOUNTER_MUL, 1, 9, 0, "3 multiply: 0.01 x 0.09 = 0.0009 -> 0"},
        {PGCOUNTER_MUL, -333, 333, -1108, "3 multiply: -3.33 x 3.33 = -11.08 (the game truncates negatives)"},
        {PGCOUNTER_DIV, 700, 200, 350, "4 divide: 7 / 2 = 3.5"},
        {PGCOUNTER_INT, 0, 375, 300, "5 whole part of 3.75 = 3"},
        {PGCOUNTER_INT, 0, -375, -300, "5 whole part of -3.75 = -3"},
        {PGCOUNTER_POW, 200, 300, 800, "6 power: 2 ^ 3 = 8 (base = the counter: a guess)"},
        {PGCOUNTER_ABS, 0, -425, 425, "7 absolute of -4.25"},
        {PGCOUNTER_MAX_OF, 100, 300, 300, "8 larger of 1 and 3"},
        {PGCOUNTER_MIN_OF, 100, 300, 100, "9 smaller of 1 and 3"},
        {PGCOUNTER_SQRT, 0, 1600, 400, "10 square root of 16 = 4"},
        {PGCOUNTER_NOT, 0, 500, -600, "15 NOT 5 = -6"},
        {PGCOUNTER_AND, 600, 300, 200, "16 6 AND 3 = 2"},
        {PGCOUNTER_OR, 600, 300, 700, "17 6 OR 3 = 7"},
        {PGCOUNTER_XOR, 600, 300, 500, "18 6 XOR 3 = 5"},
        {19, 5, 42, 42, "an unknown operation sets"},
        {PGCOUNTER_ADD, 9999000, 5000, PGCOUNTER_MAX, "add clamps at 9,999,999"},
        {PGCOUNTER_SUB, -9999000, 5000, -PGCOUNTER_MAX, "subtract clamps at -9,999,999"},
        {PGCOUNTER_MUL, 9999999, 9999999, PGCOUNTER_MAX, "multiply clamps (99999.99 limit)"},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        int r = control(k[i].dest, k[i].value, k[i].op, &v);
        CHECK(r == 0 && v == k[i].want, "Control Counter %s: got %d (result %d), want %d", k[i].what, (int)v, r,
              (int)k[i].want);
    }

    /* sin / cos / tan / arctan are single-precision and truncated, so the last digit
     * depends on the maths library (the PSP's may differ from the PC's by one). */
    struct { int op; int32_t value, want; const char *what; } f[] = {
        {PGCOUNTER_SIN, 3000, 50, "11 sin 30 degrees = 0.5"},
        {PGCOUNTER_SIN, -9000, -100, "11 sin -90 degrees = -1"},
        {PGCOUNTER_COS, 6000, 50, "12 cos 60 degrees = 0.5"},
        {PGCOUNTER_COS, 36000, 100, "12 cos 360 degrees = 1 (wrapped)"},
        {PGCOUNTER_TAN, 4500, 100, "13 tan 45 degrees = 1"},
        {PGCOUNTER_ATAN, 100, 4500, "14 arctan 1 = 45 degrees"},
    };
    for (size_t i = 0; i < sizeof f / sizeof f[0]; i++) {
        int r = control(0, f[i].value, f[i].op, &v);
        CHECK(r == 0 && abs((int)v - (int)f[i].want) <= 1, "Control Counter %s: got %d, want %d +-1", f[i].what,
              (int)v, (int)f[i].want);
    }

    /* Refusals leave the counter alone. */
    CHECK(control(700, 0, PGCOUNTER_DIV, &v) == PGCOUNTER_ERR_DIV0 && v == 700, "divide by 0 refused (0xE)");
    CHECK(control(200, 0, PGCOUNTER_POW, &v) == PGCOUNTER_ERR_DIV0 && v == 200, "power of 0 refused (0xE)");
    CHECK(control(300, -400, PGCOUNTER_SQRT, &v) == PGCOUNTER_ERR_SQRT && v == 300, "square root of -4 refused (0xF)");
    CHECK(control(300, 9000, PGCOUNTER_TAN, &v) == PGCOUNTER_ERR_TAN && v == 300, "tan 90 refused (0x10)");
    CHECK(control(300, -9000, PGCOUNTER_TAN, &v) == PGCOUNTER_ERR_TAN && v == 300, "tan -90 refused (0x10)");

    /* The operand from another counter (b6 high nibble below 8). */
    int32_t c[PGCOUNTER_COUNT] = {100, 0, 0, 250};
    pgcounter_control(c, 0, 3, 999, PGCOUNTER_ADD);
    CHECK(c[0] == 350, "add counter 3 to counter 0: got %d, want 350", (int)c[0]);

    /* Assess Counter: 0 at least, 2 equal, else at most. */
    CHECK(pgcounter_assess(c, 0, PGCOUNTER_VALUE, 350, 0) == 1, "350 at least 350");
    CHECK(pgcounter_assess(c, 0, PGCOUNTER_VALUE, 351, 0) == 0, "350 not at least 351");
    CHECK(pgcounter_assess(c, 0, PGCOUNTER_VALUE, 350, 2) == 1, "350 equals 350");
    CHECK(pgcounter_assess(c, 0, PGCOUNTER_VALUE, 349, 2) == 0, "350 doesn't equal 349");
    CHECK(pgcounter_assess(c, 0, PGCOUNTER_VALUE, 349, 1) == 0, "350 not at most 349");
    CHECK(pgcounter_assess(c, 0, 3, 0, 1) == 0 && pgcounter_assess(c, 3, 0, 0, 1) == 1,
          "counters against each other: 350 <= 250 no, 250 <= 350 yes");

    /* Counter and Lock-On's OKE number: value - 1. */
    CHECK(pgcounter_oke_number(100) == 0 && pgcounter_oke_number(300) == 2 && pgcounter_oke_number(399) == 2,
          "OKE numbers from 1, 3 and 3.99: 0, 2, 2");
    CHECK(pgcounter_oke_number(0) < 0 && pgcounter_oke_number(-500) < 0, "0 and negative mean none");
}

/* ---- the chips in the battle simulation ---- */

/* A program as a column of chips going down from the top-left cell of a 15-wide grid;
 * each `put` adds the next one, and the column ends with a Return. */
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

/* Control Counter: counter `dest` op= value (x 100) or counter `src`. */
static void control_chip(Prog *p, int dest, int src, int32_t value, int op)
{
    int b[6] = {value & 0xFF, (value >> 8) & 0xFF, (value >> 16) & 0xFF, (value >> 24) & 0xFF,
                (dest & 0xF) | (src & 0xF) << 4, op};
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

/* Three OKEs: 0 and 1 on your side, 2 on the other. Programs are written by the
 * caller through prog_of() before start(). */
static void setup(void)
{
    memset(&g_b, 0, sizeof g_b);
    g_b.count = 3;
    g_b.oke[0].side = g_b.oke[1].side = 0;
    g_b.oke[2].side = 1;
    g_b.oke[0].member = 0;
    g_b.oke[1].member = 1;
    g_b.oke[2].member = 0;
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

/* The last recorded result of the chip at row `row` of OKE i's column. */
static int result_at(int i, int row)
{
    int r = -1;
    for (int k = 0; k < g_hist[i].count; k++)
        if (g_hist[i].entries[k].position == row * W && g_hist[i].entries[k].program == 0)
            r = g_hist[i].entries[k].result;
    return r;
}

static void control_test(void)
{
    setup();
    Prog p = prog_of(&g_b.oke[0]);
    control_chip(&p, 0, PGCOUNTER_VALUE, 250, PGCOUNTER_SET);  /* c0 = 2.5 */
    control_chip(&p, 1, PGCOUNTER_VALUE, 150, PGCOUNTER_SET);  /* c1 = 1.5 */
    control_chip(&p, 2, 0, 0, PGCOUNTER_SET);                  /* c2 = c0 */
    control_chip(&p, 2, 1, 0, PGCOUNTER_MUL);                  /* c2 *= c1 */
    control_chip(&p, 3, PGCOUNTER_VALUE, 0, PGCOUNTER_SET);    /* c3 = 0 */
    control_chip(&p, 4, PGCOUNTER_VALUE, 900, PGCOUNTER_SET);  /* c4 = 9 */
    control_chip(&p, 4, 3, 0, PGCOUNTER_DIV);                  /* c4 /= c3: refused */
    end(&p);
    start();
    run(0.5f);
    const Oke *o = &g_b.oke[0];
    if (g_verbose)
        for (int k = 0; k < 12 && k < g_hist[0].count; k++)
            printf("  history %d: program %d position %d result %d\n", k, (int)g_hist[0].entries[k].program,
                   (int)g_hist[0].entries[k].position, (int)g_hist[0].entries[k].result);
    CHECK(o->counters[0] == 250 && o->counters[1] == 150, "Control Counter set: c0 2.5, c1 1.5 (got %d, %d)",
          (int)o->counters[0], (int)o->counters[1]);
    CHECK(o->counters[2] == 375, "Control Counter copy then multiply by a counter: 3.75 (got %d)", (int)o->counters[2]);
    CHECK(o->counters[4] == 900 && result_at(0, 6) == PGCOUNTER_ERR_DIV0,
          "Control Counter divide by a zero counter: refused 0xE, c4 stays 9 (got %d, result %d)",
          (int)o->counters[4], result_at(0, 6));
}

static void send_receive_test(void)
{
    setup();
    Prog a = prog_of(&g_b.oke[0]), m = prog_of(&g_b.oke[1]), e = prog_of(&g_b.oke[2]);
    control_chip(&a, 0, PGCOUNTER_VALUE, 4200, PGCOUNTER_SET);
    put(&a, 0x07, (int[]){0, 3}, 2); /* Send c0 to channel 3 */
    end(&a);
    put(&m, 0x08, (int[]){5, 3}, 2); /* Receive channel 3 into c5 */
    put(&m, 0x08, (int[]){6, 2}, 2); /* Receive channel 2 (never sent) into c6 */
    end(&m);
    control_chip(&e, 5, PGCOUNTER_VALUE, 1, PGCOUNTER_SET);
    put(&e, 0x08, (int[]){5, 3}, 2); /* the enemy's channel 3 */
    end(&e);
    start();
    run(0.5f);
    CHECK(g_b.channel[0][3] == 4200, "Send Counter: your team's channel 3 holds 42 (got %d)", (int)g_b.channel[0][3]);
    CHECK(g_b.oke[1].counters[5] == 4200, "Receive Counter: the team-mate reads 42 (got %d)",
          (int)g_b.oke[1].counters[5]);
    CHECK(g_b.oke[1].counters[6] == 0, "Receive Counter: an unsent channel reads 0 (got %d)",
          (int)g_b.oke[1].counters[6]);
    CHECK(g_b.oke[2].counters[5] == 0 && g_b.channel[1][3] == 0,
          "Receive Counter: the enemy's channels are their own, it reads 0 (got %d)", (int)g_b.oke[2].counters[5]);
}

/* Assess Counter set up to branch right (exit 2) into a chip that marks c7 = 1;
 * falling through marks c7 = 2. */
static int32_t assess_path(int32_t c0, int32_t to, int how)
{
    setup();
    Prog p = prog_of(&g_b.oke[0]);
    control_chip(&p, 0, PGCOUNTER_VALUE, c0, PGCOUNTER_SET);
    PgChipCommand *j = put(&p, 0x1A, (int[]){to & 0xFF, (to >> 8) & 0xFF, (to >> 16) & 0xFF, (to >> 24) & 0xFF,
                                              0 | PGCOUNTER_VALUE << 4, how}, 6);
    j->b[1] = 0x24; /* exit down, branch right */
    control_chip(&p, 7, PGCOUNTER_VALUE, 200, PGCOUNTER_SET); /* fell through */
    end(&p);
    /* the branch: the cell right of the judge, then down to a Return */
    PgChipCommand *yes = &p.c[1 * W + 1];
    memset(yes, 0, sizeof *yes);
    yes->b[0] = 0x80 | 0x06;
    yes->b[1] = 0x44;
    yes->b[2] = 100;
    yes->b[6] = 7 | PGCOUNTER_VALUE << 4;
    PgChipCommand *ret = &p.c[2 * W + 1];
    memset(ret, 0, sizeof *ret);
    ret->b[0] = 0x80 | PGCHIP_RETURN;
    ret->b[1] = 0x40;
    start();
    run(0.25f);
    return g_b.oke[0].counters[7];
}

static void assess_test(void)
{
    CHECK(assess_path(500, 400, 0) == 100, "Assess Counter: 5 at least 4 branches");
    CHECK(assess_path(300, 400, 0) == 200, "Assess Counter: 3 at least 4 doesn't");
    CHECK(assess_path(400, 400, 2) == 100, "Assess Counter: 4 equal 4 branches");
    CHECK(assess_path(300, 400, 1) == 100, "Assess Counter: 3 at most 4 branches");
    CHECK(assess_path(-500, -400, 1) == 100, "Assess Counter: -5 at most -4 branches (negative value)");
}

static void input_test(void)
{
    setup();
    Prog p = prog_of(&g_b.oke[0]);
    static const int k_src[8] = {0, 1, 0x14, 0x17, 0x25, 8, 0x16, 0x2B};
    for (int i = 0; i < 8; i++)
        put(&p, 0x05, (int[]){i, k_src[i]}, 2);
    end(&p);
    Prog q = prog_of(&g_b.oke[1]);
    control_chip(&q, 0, PGCOUNTER_VALUE, 1234, PGCOUNTER_SET);
    put(&q, 0x05, (int[]){0, 0x12}, 2); /* distance to the target: none, refused */
    put(&q, 0x05, (int[]){1, 0x02}, 2); /* elapsed time */
    put(&q, 0x05, (int[]){2, 0x13}, 2); /* time left */
    end(&q);
    start();
    run(0.5f);
    const int32_t *c = g_b.oke[0].counters;
    CHECK(c[0] == 100, "Input Counter 0: one live team-mate besides itself = 1 (got %d)", (int)c[0]);
    CHECK(c[1] == 100, "Input Counter 1: one live enemy = 1 (got %d)", (int)c[1]);
    CHECK(c[2] == 100, "Input Counter 0x14: its own number, OKE 0 -> 1 (got %d)", (int)c[2]);
    CHECK(c[3] == 10000, "Input Counter 0x17: HP ratio x 10000, full = 10000 (got %d)", (int)c[3]);
    CHECK(c[4] == 314, "Input Counter 0x25: the constant 3.14 (got %d)", (int)c[4]);
    CHECK(c[5] == 0, "Input Counter 8: target number without a target = 0 (got %d)", (int)c[5]);
    CHECK(c[6] == 0, "Input Counter 0x16: heat ratio at the start = 0 (got %d)", (int)c[6]);
    CHECK(c[7] == 0, "Input Counter 0x2B: readied weapon + 1 with none readied = 0 (got %d)", (int)c[7]);
    const Oke *o = &g_b.oke[1];
    CHECK(o->counters[0] == 1234 && result_at(1, 1) == 0xC,
          "Input Counter 0x12 without a target: refused 0xC, counter unchanged (got %d, result %d)",
          (int)o->counters[0], result_at(1, 1));
    /* After 0.5 s: elapsed in tenths of a second, so 0.4-0.5; left 179.5-179.6. */
    CHECK(o->counters[1] >= 40 && o->counters[1] <= 50, "Input Counter 2: elapsed time ~0.5 s (got %d)",
          (int)o->counters[1]);
    CHECK(o->counters[2] >= 17940 && o->counters[2] <= 17960, "Input Counter 0x13: time left ~179.5 s (got %d)",
          (int)o->counters[2]);
}

static void lock_on_test(void)
{
    setup();
    Prog p = prog_of(&g_b.oke[0]);
    control_chip(&p, 1, PGCOUNTER_VALUE, 100, PGCOUNTER_SET); /* number 1 = OKE 0, itself */
    put(&p, 0x31, (int[]){1}, 1);
    control_chip(&p, 0, PGCOUNTER_VALUE, 300, PGCOUNTER_SET); /* number 3 = OKE 2, the enemy */
    put(&p, 0x31, (int[]){0}, 1);
    put(&p, 0x05, (int[]){2, 8}, 2);    /* target number */
    put(&p, 0x05, (int[]){3, 0x12}, 2); /* distance to it */
    end(&p);
    start();
    run(0.25f);
    const Oke *o = &g_b.oke[0];
    CHECK(result_at(0, 1) == 0xD, "Counter and Lock-On on itself: refused 0xD (got %d)", result_at(0, 1));
    CHECK(o->target == 2 && o->locked && result_at(0, 3) == 0, "Counter and Lock-On number 3: OKE 2 locked (target %d)",
          o->target);
    CHECK(o->counters[2] == 300, "Input Counter 8 after the lock: target number 3 (got %d)", (int)o->counters[2]);
    float d = hypotf(g_b.oke[2].x - o->x, g_b.oke[2].y - o->y);
    CHECK(abs((int)o->counters[3] - (int)(d * 100.0f)) <= 100,
          "Input Counter 0x12: distance to the target %.1f (got %d)", d, (int)o->counters[3]);
}

static void reticle_test(void)
{
    setup();
    Prog p = prog_of(&g_b.oke[0]);
    control_chip(&p, 0, PGCOUNTER_VALUE, -4500, PGCOUNTER_SET); /* -45 degrees */
    control_chip(&p, 1, PGCOUNTER_VALUE, 1000, PGCOUNTER_SET);
    put(&p, 0x28, (int[]){0, 1, 0}, 3); /* absolute */
    end(&p);
    start();
    run(0.1f);
    CHECK(result_at(0, 2) == 0x11, "Counter-Type Reticle with no readied weapon: refused 0x11 (got %d)",
          result_at(0, 2));
    g_b.oke[0].readied = 0; /* blank records have no weapons: ready slot 0 by hand */
    run(0.1f);
    CHECK(result_at(0, 2) == 0 && fabsf(g_b.oke[0].sight_goal + 45.0f) < 0.01f,
          "Counter-Type Reticle: the sight's goal is -45 degrees (got %.2f)", g_b.oke[0].sight_goal);

    setup();
    p = prog_of(&g_b.oke[0]);
    control_chip(&p, 0, PGCOUNTER_VALUE, 50000, PGCOUNTER_SET); /* 500 degrees: clamped */
    put(&p, 0x28, (int[]){0, 1, 0}, 3);
    end(&p);
    start();
    g_b.oke[0].readied = 0;
    run(0.1f);
    CHECK(fabsf(g_b.oke[0].sight_goal - 180.0f) < 0.01f, "Counter-Type Reticle clamps to 180 degrees (got %.2f)",
          g_b.oke[0].sight_goal);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            g_verbose = 1;
    arithmetic_tests();
    control_test();
    send_receive_test();
    assess_test();
    input_test();
    lock_on_test();
    reticle_test();
    printf("%s: %d of %d checks passed\n", g_fail ? "FAIL" : "PASS", g_checks - g_fail, g_checks);
    return g_fail ? 1 : 0;
}
