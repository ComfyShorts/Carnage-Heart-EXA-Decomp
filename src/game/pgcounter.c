/* The counter chips' arithmetic (CBattleOke, FUN_088555ac and friends). Hand-written
 * from the behaviour in the Ghidra export; see pgcounter.h and docs/battle.md. */
#include "pgcounter.h"

#include <math.h>

int32_t pgcounter_clamp(int64_t v)
{
    if (v >= PGCOUNTER_MAX)
        return PGCOUNTER_MAX;
    if (v < -PGCOUNTER_MAX)
        return -PGCOUNTER_MAX;
    return (int32_t)v;
}

/* (int)(f) for results that may be huge (tan near 90 degrees); the clamp follows. */
static int64_t to_int(float f)
{
    if (f != f)
        return 0;
    if (f >= 2147483647.0f)
        return 2147483647;
    if (f <= -2147483648.0f)
        return -2147483647 - 1;
    return (int64_t)(int32_t)f;
}

/* The +-99999.99 limit multiply, divide, power and square root apply first. */
static float limit(float f)
{
    if (f < -99999.99f)
        return -99999.99f;
    if (f >= 99999.99f)
        return 99999.99f;
    return f;
}

/* Radians wrapped into -pi .. pi the way the game does it before sin / cos / tan. */
static float wrap_pi(float a)
{
    if (a < -3.1415927f) {
        a -= (float)(int)(a * 0.15915494f) * 6.2831855f;
        if (a < -3.1415927f)
            a += 6.2831855f;
    } else if (a > 3.1415927f) {
        a -= (float)(int)(a * 0.15915494f) * 6.2831855f;
        if (a > 3.1415927f)
            a -= 6.2831855f;
    }
    return a;
}

int32_t pgcounter_value(int b2_u16, int b4_s16)
{
    return (int32_t)((uint32_t)(int16_t)b4_s16 << 16 | (uint32_t)(b2_u16 & 0xFFFF));
}

int32_t pgcounter_operand(const int32_t c[PGCOUNTER_COUNT], int src, int32_t value)
{
    return src >= 0 && src < PGCOUNTER_COUNT ? c[src] : value;
}

int pgcounter_control(int32_t c[PGCOUNTER_COUNT], int dest, int src, int32_t value, int op)
{
    if (dest < 0 || dest >= PGCOUNTER_COUNT)
        return 0;
    const int32_t d = c[dest], s = pgcounter_operand(c, src, value);
    const float fs = (float)s * 0.01f;
    int64_t r;
    switch (op) {
    case PGCOUNTER_ADD: r = (int64_t)d + s; break;
    case PGCOUNTER_SUB: r = (int64_t)d - s; break;
    case PGCOUNTER_MUL: { /* rounded at the third decimal, toward zero for negatives */
        int32_t t = (int32_t)to_int(limit(fs * (float)d * 0.01f) * 1000.0f);
        if (t % 10 > 4)
            t++;
        r = t / 10;
        break;
    }
    case PGCOUNTER_DIV:
        if (s == 0)
            return PGCOUNTER_ERR_DIV0;
        r = to_int(limit(((float)d * 0.01f) / fs) * 100.0f);
        break;
    case PGCOUNTER_INT: r = (int64_t)(s / 100) * 100; break;
    case PGCOUNTER_POW:
        if (s == 0) /* the game refuses an exponent of 0, like a divide */
            return PGCOUNTER_ERR_DIV0;
        r = to_int(limit((float)pow((double)((float)d * 0.01f), (double)fs)) * 100.0f);
        break;
    case PGCOUNTER_ABS: r = s < 0 ? -(int64_t)s : s; break;
    case PGCOUNTER_MAX_OF: r = d < s ? s : d; break;
    case PGCOUNTER_MIN_OF: r = s < d ? s : d; break;
    case PGCOUNTER_SQRT:
        if (fs < 0.0f)
            return PGCOUNTER_ERR_SQRT;
        r = to_int(limit(sqrtf(fs)) * 100.0f);
        break;
    case PGCOUNTER_SIN: r = to_int(sinf(wrap_pi(fs * 0.017453292f)) * 100.0f); break;
    case PGCOUNTER_COS: r = to_int(cosf(wrap_pi(fs * 0.017453292f)) * 100.0f); break;
    case PGCOUNTER_TAN:
        if ((s / 100 - 90) % 180 == 0)
            return PGCOUNTER_ERR_TAN;
        r = to_int(tanf(wrap_pi(fs * 0.017453292f)) * 100.0f);
        break;
    case PGCOUNTER_ATAN: r = to_int(atanf(fs) * 57.295776f * 100.0f); break;
    case PGCOUNTER_NOT: r = (int64_t)~(s / 100) * 100; break;
    case PGCOUNTER_AND: r = (int64_t)((s / 100) & (d / 100)) * 100; break;
    case PGCOUNTER_OR: r = (int64_t)((s / 100) | (d / 100)) * 100; break;
    case PGCOUNTER_XOR: r = (int64_t)((s / 100) ^ (d / 100)) * 100; break;
    default: r = s; break; /* 0: set */
    }
    c[dest] = pgcounter_clamp(r);
    return 0;
}

int pgcounter_compare(int32_t a, int32_t b, int how)
{
    if (how == 2)
        return a == b;
    return how == 0 ? a >= b : a <= b;
}

int pgcounter_assess(const int32_t c[PGCOUNTER_COUNT], int which, int src, int32_t value, int how)
{
    return pgcounter_compare(c[which & 7], pgcounter_operand(c, src, value), how);
}

int pgcounter_oke_number(int32_t counter)
{
    float f = (float)counter;
    f = f >= 0.0f ? f + 0.5f : f - 0.5f;
    return (int)((float)(int)f / 100.0f) - 1;
}
