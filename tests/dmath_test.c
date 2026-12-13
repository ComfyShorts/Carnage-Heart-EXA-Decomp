/* dmath_test: the port's own maths functions (src/game/dmath.c) against the C library.
 *
 * Each function runs over a sweep of inputs (steps through the ranges the battle code
 * uses, plus pseudo-random floats). A result more than one float step away from the C
 * library's fails the test; results one step apart are counted and printed (they are
 * the rounding cases where the two libraries pick a different neighbour, which is the
 * very difference dmath.c removes). dm_sscanf is checked against strtof the same way.
 *
 * Also prints a fingerprint (FNV-1a of every result): it must be the same on Windows
 * and Linux. This file is not force-included with dmath_force.h, so the plain names
 * here are the C library's. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dmath.h"

static int g_fail;
static uint64_t g_hash = 0xcbf29ce484222325ull;

static void hash_float(float f)
{
    uint32_t b;
    memcpy(&b, &f, 4);
    for (int i = 0; i < 4; i++) {
        g_hash ^= (b >> (i * 8)) & 0xff;
        g_hash *= 0x100000001b3ull;
    }
}

/* Distance in float steps (0 = the same bits, NaN == NaN). */
static uint32_t ulps(float a, float b)
{
    if (isnan(a) && isnan(b)) return 0;
    if (isnan(a) || isnan(b)) return 0xffffffffu;
    if (a == b) return 0;
    int32_t ia, ib;
    memcpy(&ia, &a, 4);
    memcpy(&ib, &b, 4);
    if (ia < 0) ia = (int32_t)0x80000000 - ia;
    if (ib < 0) ib = (int32_t)0x80000000 - ib;
    int64_t d = (int64_t)ia - ib;
    return (uint32_t)(d < 0 ? -d : d);
}

static uint32_t g_rng = 12345;
static float rand_float(float lo, float hi)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(g_rng >> 8) * (1.0f / 16777216.0f);
}

typedef struct {
    const char *name;
    float (*mine)(float);
    float (*libm)(float);
    float lo, hi;
} Fn1;

static float l_sinf(float x) { return sinf(x); }
static float l_cosf(float x) { return cosf(x); }
static float l_tanf(float x) { return tanf(x); }
static float l_atanf(float x) { return atanf(x); }
static float l_asinf(float x) { return asinf(x); }
static float l_acosf(float x) { return acosf(x); }
static float l_expf(float x) { return expf(x); }
static float l_logf(float x) { return logf(x); }
static float l_log10f(float x) { return log10f(x); }
static float l_log2f(float x) { return log2f(x); }

static void check1(const Fn1 *f, int n)
{
    unsigned one = 0, worst = 0;
    float worst_x = 0;
    for (int i = 0; i <= n; i++) {
        float x = i < n / 2 ? f->lo + (f->hi - f->lo) * (float)i / (float)(n / 2) : rand_float(f->lo, f->hi);
        float a = f->mine(x), b = f->libm(x);
        hash_float(a);
        uint32_t d = ulps(a, b);
        if (d == 1) one++;
        if (d > worst) { worst = d; worst_x = x; }
    }
    int bad = worst > 1;
    if (bad) g_fail = 1;
    printf("%s %-7s %d inputs in [%g, %g]: %u one step off, worst %u step(s)", bad ? "FAIL" : "ok  ", f->name,
           n + 1, f->lo, f->hi, one, worst);
    if (worst) printf(" at %.9g", worst_x);
    printf("\n");
}

typedef struct {
    const char *name;
    float (*mine)(float, float);
    float (*libm)(float, float);
    float lo, hi, lo2, hi2;
} Fn2;

static float l_atan2f(float y, float x) { return atan2f(y, x); }
static float l_powf(float x, float y) { return powf(x, y); }
static float l_hypotf(float x, float y) { return hypotf(x, y); }

static void check2(const Fn2 *f, int n)
{
    unsigned one = 0, worst = 0;
    float wx = 0, wy = 0;
    for (int i = 0; i < n; i++) {
        float x = rand_float(f->lo, f->hi), y = rand_float(f->lo2, f->hi2);
        if (i % 7 == 0) y = (float)(int)y; /* whole numbers too */
        float a = f->mine(x, y), b = f->libm(x, y);
        hash_float(a);
        uint32_t d = ulps(a, b);
        if (d == 1) one++;
        if (d > worst) { worst = d; wx = x; wy = y; }
    }
    int bad = worst > 1;
    if (bad) g_fail = 1;
    printf("%s %-7s %d inputs: %u one step off, worst %u step(s)", bad ? "FAIL" : "ok  ", f->name, n, one, worst);
    if (worst) printf(" at (%.9g, %.9g)", wx, wy);
    printf("\n");
}

static void check_special(void)
{
    struct { const char *what; float got, want; } c[] = {
        { "sinf(0)", dm_sinf(0.0f), 0.0f },
        { "cosf(0)", dm_cosf(0.0f), 1.0f },
        { "atan2f(0, -1)", dm_atan2f(0.0f, -1.0f), atan2f(0.0f, -1.0f) },
        { "atan2f(-0, -1)", dm_atan2f(-0.0f, -1.0f), atan2f(-0.0f, -1.0f) },
        { "atan2f(1, 0)", dm_atan2f(1.0f, 0.0f), atan2f(1.0f, 0.0f) },
        { "atan2f(0, 0)", dm_atan2f(0.0f, 0.0f), 0.0f },
        { "expf(0)", dm_expf(0.0f), 1.0f },
        { "expf(-200)", dm_expf(-200.0f), 0.0f },
        { "expf(100)", dm_expf(100.0f), INFINITY },
        { "logf(1)", dm_logf(1.0f), 0.0f },
        { "logf(0)", dm_logf(0.0f), -INFINITY },
        { "log10f(1000)", dm_log10f(1000.0f), 3.0f },
        { "log2f(8)", dm_log2f(8.0f), 3.0f },
        { "powf(2, -3)", dm_powf(2.0f, -3.0f), 0.125f },
        { "powf(-2, 3)", dm_powf(-2.0f, 3.0f), -8.0f },
        { "powf(0, 2)", dm_powf(0.0f, 2.0f), 0.0f },
        { "powf(5, 0)", dm_powf(5.0f, 0.0f), 1.0f },
        { "hypotf(3, 4)", dm_hypotf(3.0f, 4.0f), 5.0f },
        { "acosf(-1)", dm_acosf(-1.0f), acosf(-1.0f) },
        { "asinf(1)", dm_asinf(1.0f), asinf(1.0f) },
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        int ok = ulps(c[i].got, c[i].want) == 0;
        if (!ok) g_fail = 1;
        if (!ok) printf("FAIL %s = %.9g, want %.9g\n", c[i].what, c[i].got, c[i].want);
    }
    int nan_ok = isnan(dm_sinf(INFINITY)) && isnan(dm_logf(-1.0f)) && isnan(dm_acosf(2.0f)) && isnan(dm_powf(-2.0f, 0.5f));
    if (!nan_ok) g_fail = 1;
    printf("%s special values (zeros, infinities, exact powers, NaN)\n", nan_ok ? "ok  " : "FAIL");
}

static void check_sscanf(void)
{
    unsigned one = 0, worst = 0, n = 0;
    char text[64], worst_text[64] = "";
    for (int i = 0; i < 200000; i++) {
        /* Numbers written like the game's files: up to 6 decimals, some with exponents. */
        int dec = i % 7;
        float v = rand_float(-2000.0f, 2000.0f);
        if (i % 11 == 0) snprintf(text, sizeof text, "%.4e", v);
        else snprintf(text, sizeof text, "%.*f", dec, v);
        float a = 0, b = strtof(text, NULL);
        if (dm_sscanf(text, "%f", &a) != 1) { worst = 0xffffffffu; snprintf(worst_text, sizeof worst_text, "%s", text); break; }
        hash_float(a);
        uint32_t d = ulps(a, b);
        if (d == 1) one++;
        if (d > worst) { worst = d; snprintf(worst_text, sizeof worst_text, "%s", text); }
        n++;
    }
    int d1, d2;
    float f1, f2, f3;
    char tail[8];
    int got = dm_sscanf("  12 -3 0.5 -1.25e2 .75", "%d %d %f %f %f", &d1, &d2, &f1, &f2, &f3);
    int fields_ok = got == 5 && d1 == 12 && d2 == -3 && f1 == 0.5f && f2 == -125.0f && f3 == 0.75f;
    fields_ok &= dm_sscanf("grid-42.txt", "grid-%d.%7s", &d1, tail) == 2 && d1 == 42 && strcmp(tail, "txt") == 0;
    fields_ok &= dm_sscanf("1 2", "%d %d %f", &d1, &d2, &f1) == 2;
    fields_ok &= dm_sscanf("", "%d", &d1) == -1;
    fields_ok &= dm_sscanf("x", "%d", &d1) == 0;
    int bad = worst > 1 || !fields_ok;
    if (bad) g_fail = 1;
    printf("%s sscanf  %u numbers vs strtof: %u one step off, worst %u step(s)%s%s; fields %s\n", bad ? "FAIL" : "ok  ",
           n, one, worst, worst ? " at " : "", worst_text, fields_ok ? "ok" : "WRONG");
}

int main(void)
{
    const int n = 400000;
    const Fn1 f1[] = {
        { "sinf", dm_sinf, l_sinf, -40.0f, 40.0f },
        { "sinf", dm_sinf, l_sinf, -1e5f, 1e5f },
        { "cosf", dm_cosf, l_cosf, -40.0f, 40.0f },
        { "cosf", dm_cosf, l_cosf, -1e5f, 1e5f },
        { "tanf", dm_tanf, l_tanf, -1.5f, 1.5f },
        { "atanf", dm_atanf, l_atanf, -50.0f, 50.0f },
        { "asinf", dm_asinf, l_asinf, -1.0f, 1.0f },
        { "acosf", dm_acosf, l_acosf, -1.0f, 1.0f },
        { "expf", dm_expf, l_expf, -80.0f, 80.0f },
        { "logf", dm_logf, l_logf, 1e-6f, 1e6f },
        { "logf", dm_logf, l_logf, 0.5f, 2.0f },
        { "log10f", dm_log10f, l_log10f, 1e-3f, 1e6f },
        { "log2f", dm_log2f, l_log2f, 1e-3f, 1e6f },
    };
    const Fn2 f2[] = {
        { "atan2f", dm_atan2f, l_atan2f, -100.0f, 100.0f, -100.0f, 100.0f },
        { "powf", dm_powf, l_powf, 0.0f, 10.0f, -8.0f, 8.0f },
        { "hypotf", dm_hypotf, l_hypotf, -1000.0f, 1000.0f, -1000.0f, 1000.0f },
    };
    for (unsigned i = 0; i < sizeof f1 / sizeof f1[0]; i++) check1(&f1[i], n);
    for (unsigned i = 0; i < sizeof f2 / sizeof f2[0]; i++) check2(&f2[i], n);
    check_special();
    check_sscanf();
    printf("fingerprint %016llx (must be the same on every PC)\n", (unsigned long long)g_hash);
    printf(g_fail ? "FAILED\n" : "all passed\n");
    return g_fail;
}
