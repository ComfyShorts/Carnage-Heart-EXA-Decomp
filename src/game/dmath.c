/* dmath.c: the port's own maths functions (see dmath.h for why).
 *
 * Every function works in double using only + - * /, sqrt and exact scaling by powers
 * of two. IEEE 754 rounds those the same on every PC, so the same source compiled by
 * GCC (Linux) or MinGW-GCC (Windows) gives the same bits. The method is the textbook
 * one: bring the argument into a small range (by pi/2 for sin/cos, by halving the
 * angle for atan, by powers of two for exp/log), then sum a short series. In double
 * the error is far below one float step, so the float results are almost always the
 * correctly rounded ones, the same as glibc gives. tests/dmath_test.c checks every
 * function against the C library. */
#include "dmath.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>

/* pi/2 in three pieces: the first two have 24 significant bits, so k * piece is exact
 * for any k below 2^29 (Cody and Waite's reduction). */
#define PIO2_1 0x1.921fb6p+0
#define PIO2_2 -0x1.777a5cp-25
#define PIO2_3 -0x1.ee59d9cceba4p-50
#define INV_PIO2 0x1.45f306dc9c883p-1
#define PI 0x1.921fb54442d18p+1
#define PI_2 0x1.921fb54442d18p+0
#define LN2_HI 6.93147180369123816490e-01 /* 32 significant bits */
#define LN2_LO 1.90821492927058770002e-10
#define INV_LN2 0x1.71547652b82fep+0
#define INV_LN10 0x1.bcb7b1526e50ep-2

static double nan_value(void)
{
    volatile double z = 0.0;
    return z / z;
}

static double inf_value(void)
{
    volatile double z = 0.0;
    return 1.0 / z;
}

static int is_nan(double x) { return isnan(x); }
static int is_inf(double x) { return isinf(x); }
static double dabs(double x) { return x < 0 ? -x : (x == 0 ? 0.0 : x); }

/* Round to the nearest whole number (halves away from zero), |x| below 2^52. */
static double nearest(double x)
{
    return (double)(int64_t)(x < 0 ? x - 0.5 : x + 0.5);
}

/* x times 2^n, exact while the result is a normal number. */
static double scale2(double x, int n)
{
    while (n > 1000) { x *= 0x1p1000; n -= 1000; }
    while (n < -1000) { x *= 0x1p-1000; n += 1000; }
    uint64_t bits = (uint64_t)(n + 1023) << 52;
    double p;
    memcpy(&p, &bits, sizeof p);
    return x * p;
}

/* ---- sin, cos, tan ---- */

static double sin_series(double r) /* |r| <= about pi/4 */
{
    double r2 = r * r;
    double p = 1.0 / 121645100408832000.0;          /* 1/19! */
    p = p * -r2 + 1.0 / 355687428096000.0;          /* 1/17! */
    p = p * -r2 + 1.0 / 1307674368000.0;            /* 1/15! */
    p = p * -r2 + 1.0 / 6227020800.0;               /* 1/13! */
    p = p * -r2 + 1.0 / 39916800.0;                 /* 1/11! */
    p = p * -r2 + 1.0 / 362880.0;                   /* 1/9! */
    p = p * -r2 + 1.0 / 5040.0;                     /* 1/7! */
    p = p * -r2 + 1.0 / 120.0;                      /* 1/5! */
    p = p * -r2 + 1.0 / 6.0;                        /* 1/3! */
    return r - r * r2 * p;
}

static double cos_series(double r)
{
    double r2 = r * r;
    double p = 1.0 / 6402373705728000.0;            /* 1/18! */
    p = p * -r2 + 1.0 / 20922789888000.0;           /* 1/16! */
    p = p * -r2 + 1.0 / 87178291200.0;              /* 1/14! */
    p = p * -r2 + 1.0 / 479001600.0;                /* 1/12! */
    p = p * -r2 + 1.0 / 3628800.0;                  /* 1/10! */
    p = p * -r2 + 1.0 / 40320.0;                    /* 1/8! */
    p = p * -r2 + 1.0 / 720.0;                      /* 1/6! */
    p = p * -r2 + 1.0 / 24.0;                       /* 1/4! */
    p = p * -r2 + 0.5;                              /* 1/2! */
    return 1.0 - r2 * p;
}

/* x = k pi/2 + r with |r| <= about pi/4; returns k mod 4. */
static int reduce_pio2(double x, double *r)
{
    if (dabs(x) <= 0.7853981633974483) {
        *r = x;
        return 0;
    }
    if (dabs(x) >= 0x1p28) {
        /* Far outside anything a battle uses: take whole turns off first (only exact
         * operations, so still the same everywhere, but not accurate). */
        double turns = nearest(x / (4.0 * PIO2_1) / 0x1p24) * 0x1p24;
        x = ((x - turns * 4.0 * PIO2_1) - turns * 4.0 * PIO2_2) - turns * 4.0 * PIO2_3;
        if (dabs(x) >= 0x1p28) x = 0.0;
    }
    double k = nearest(x * INV_PIO2);
    *r = ((x - k * PIO2_1) - k * PIO2_2) - k * PIO2_3;
    return (int)((int64_t)k & 3);
}

double dm_sin(double x)
{
    if (is_nan(x) || is_inf(x)) return nan_value();
    double r;
    switch (reduce_pio2(x, &r)) {
    case 0: return sin_series(r);
    case 1: return cos_series(r);
    case 2: return -sin_series(r);
    default: return -cos_series(r);
    }
}

double dm_cos(double x)
{
    if (is_nan(x) || is_inf(x)) return nan_value();
    double r;
    switch (reduce_pio2(x, &r)) {
    case 0: return cos_series(r);
    case 1: return -sin_series(r);
    case 2: return -cos_series(r);
    default: return sin_series(r);
    }
}

double dm_tan(double x)
{
    if (is_nan(x) || is_inf(x)) return nan_value();
    double r;
    int k = reduce_pio2(x, &r);
    double s = sin_series(r), c = cos_series(r);
    return (k & 1) ? -c / s : s / c;
}

/* ---- atan, atan2, asin, acos ---- */

static double atan_small(double x) /* |x| <= tan(pi/16) ~ 0.199 */
{
    double x2 = x * x, p = 0.0;
    for (int n = 27; n >= 3; n -= 2) p = p * -x2 + 1.0 / n; /* 1/3 - x2/5 + ... */
    return x - x * x2 * p;
}

static double atan_01(double x) /* 0 <= x <= 1: halve the angle twice, then the series */
{
    x = x / (1.0 + sqrt(1.0 + x * x));
    x = x / (1.0 + sqrt(1.0 + x * x));
    return 4.0 * atan_small(x);
}

double dm_atan(double x)
{
    if (is_nan(x)) return x;
    double a = dabs(x), r;
    if (is_inf(a)) r = PI_2;
    else if (a <= 1.0) r = atan_01(a);
    else r = PI_2 - atan_01(1.0 / a);
    return x < 0 ? -r : (x == 0 ? x : r);
}

double dm_atan2(double y, double x)
{
    if (is_nan(x) || is_nan(y)) return x + y;
    double ay = dabs(y), ax = dabs(x), r;
    int x_neg = signbit(x) != 0;
    if (ay == 0) r = x_neg ? PI : 0.0;
    else if (ax == 0) r = PI_2;
    else if (is_inf(ax) && is_inf(ay)) r = x_neg ? 3.0 * PI / 4.0 : PI / 4.0;
    else if (is_inf(ax)) r = x_neg ? PI : 0.0;
    else if (is_inf(ay)) r = PI_2;
    else {
        r = ay <= ax ? atan_01(ay / ax) : PI_2 - atan_01(ax / ay);
        if (x_neg) r = PI - r;
    }
    return signbit(y) ? -r : r;
}

double dm_asin(double x)
{
    if (is_nan(x) || dabs(x) > 1.0) return nan_value();
    return dm_atan2(x, sqrt((1.0 - x) * (1.0 + x)));
}

double dm_acos(double x)
{
    if (is_nan(x) || dabs(x) > 1.0) return nan_value();
    return dm_atan2(sqrt((1.0 - x) * (1.0 + x)), x);
}

/* ---- exp, log, pow ---- */

double dm_exp(double x)
{
    if (is_nan(x)) return x;
    if (x > 709.8) return inf_value();
    if (x < -745.2) return 0.0;
    double k = nearest(x * INV_LN2);
    double r = (x - k * LN2_HI) - k * LN2_LO; /* |r| <= about ln2/2 */
    double p = 1.0 / 6227020800.0;            /* 1/13! */
    static const double inv_fact[] = { 1.0 / 479001600.0, 1.0 / 39916800.0, 1.0 / 3628800.0,
                                       1.0 / 362880.0, 1.0 / 40320.0, 1.0 / 5040.0, 1.0 / 720.0,
                                       1.0 / 120.0, 1.0 / 24.0, 1.0 / 6.0, 0.5, 1.0, 1.0 };
    for (unsigned i = 0; i < sizeof inv_fact / sizeof inv_fact[0]; i++) p = p * r + inv_fact[i];
    return scale2(p, (int)k);
}

double dm_log(double x)
{
    if (is_nan(x) || x < 0) return nan_value();
    if (x == 0) return -inf_value();
    if (is_inf(x)) return x;
    int e = 0;
    if (x < 0x1p-1022) { x *= 0x1p54; e = -54; } /* subnormal */
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    e += (int)((bits >> 52) & 0x7ff) - 1022;
    bits = (bits & 0x000fffffffffffffull) | 0x3fe0000000000000ull; /* m in [0.5, 1) */
    double m;
    memcpy(&m, &bits, sizeof m);
    if (m < 0.7071067811865476) { m *= 2.0; e--; }
    /* log m = 2 atanh(s), s = (m - 1)/(m + 1), |s| <= 0.1716 */
    double s = (m - 1.0) / (m + 1.0), s2 = s * s, p = 0.0;
    for (int n = 27; n >= 3; n -= 2) p = p * s2 + 1.0 / n;
    double lm = 2.0 * s + 2.0 * s * s2 * p;
    return e * LN2_HI + (lm + e * LN2_LO);
}

double dm_log10(double x) { return dm_log(x) * INV_LN10; }

double dm_log2(double x)
{
    if (x > 0 && !is_inf(x)) { /* exact for powers of two */
        uint64_t bits;
        memcpy(&bits, &x, sizeof bits);
        if ((bits & 0x000fffffffffffffull) == 0 && (bits >> 52) != 0) return (double)((int)(bits >> 52) - 1023);
    }
    return dm_log(x) * INV_LN2;
}

static int is_whole(double y) { return dabs(y) < 0x1p52 ? nearest(y) == y : !is_inf(y); }
static int is_odd(double y) { return dabs(y) < 0x1p53 && is_whole(y) && ((int64_t)y & 1); }

double dm_pow(double x, double y)
{
    if (y == 0 || x == 1.0) return 1.0;
    if (is_nan(x) || is_nan(y)) return x + y;
    if (x == 0) {
        if (y < 0) return is_odd(y) && signbit(x) ? -inf_value() : inf_value();
        return is_odd(y) ? x : 0.0;
    }
    double sign = 1.0;
    if (x < 0) {
        if (!is_whole(y)) return nan_value();
        if (is_odd(y)) sign = -1.0;
        x = -x;
    }
    if (is_whole(y) && dabs(y) <= 64) { /* small whole powers: plain multiplying */
        int n = (int)dabs(y);
        double r = 1.0, b = x;
        for (; n; n >>= 1, b *= b)
            if (n & 1) r *= b;
        return sign * (y < 0 ? 1.0 / r : r);
    }
    return sign * dm_exp(y * dm_log(x));
}

double dm_hypot(double x, double y)
{
    if (is_inf(x) || is_inf(y)) return inf_value();
    x = dabs(x);
    y = dabs(y);
    double a = x > y ? x : y, b = x > y ? y : x;
    if (a == 0) return 0.0;
    b /= a;
    return a * sqrt(1.0 + b * b);
}

/* ---- float versions: the double result rounded once ---- */

float dm_sinf(float x) { return (float)dm_sin(x); }
float dm_cosf(float x) { return (float)dm_cos(x); }
float dm_tanf(float x) { return (float)dm_tan(x); }
float dm_atanf(float x) { return (float)dm_atan(x); }
float dm_atan2f(float y, float x) { return (float)dm_atan2(y, x); }
float dm_asinf(float x) { return (float)dm_asin(x); }
float dm_acosf(float x) { return (float)dm_acos(x); }
float dm_expf(float x) { return (float)dm_exp(x); }
float dm_logf(float x) { return (float)dm_log(x); }
float dm_log10f(float x) { return (float)dm_log10(x); }
float dm_log2f(float x) { return (float)dm_log2(x); }
float dm_powf(float x, float y) { return (float)dm_pow(x, y); }

float dm_hypotf(float x, float y)
{
    if (is_inf(x) || is_inf(y)) return (float)inf_value();
    double dx = x, dy = y; /* the squares of floats are exact in double */
    return (float)sqrt(dx * dx + dy * dy);
}

/* ---- dm_sscanf ---- */

static const double pow10_exact[] = { 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
                                      1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };

/* A decimal number at *s: [sign] digits [. digits] [e [sign] digits]. Up to 19
 * digits count; with up to 15 (every number in the game's files) and a power of ten
 * up to 22 the double is exact-rounded (one multiply or divide by an exact power of
 * ten), then rounded to float. */
static int read_float(const char **sp, float *out)
{
    const char *s = *sp;
    int neg = 0, digits = 0, dexp = 0;
    uint64_t m = 0;
    if (*s == '+' || *s == '-') neg = *s++ == '-';
    for (; isdigit((unsigned char)*s); s++, digits++) {
        if (m < 1000000000000000000ull) m = m * 10 + (uint64_t)(*s - '0');
        else dexp++;
    }
    if (*s == '.') {
        s++;
        for (; isdigit((unsigned char)*s); s++, digits++)
            if (m < 1000000000000000000ull) { m = m * 10 + (uint64_t)(*s - '0'); dexp--; }
    }
    if (!digits) return 0;
    if (*s == 'e' || *s == 'E') {
        const char *e = s + 1;
        int eneg = 0, ev = 0, ed = 0;
        if (*e == '+' || *e == '-') eneg = *e++ == '-';
        for (; isdigit((unsigned char)*e); e++, ed++)
            if (ev < 10000) ev = ev * 10 + (*e - '0');
        if (ed) {
            dexp += eneg ? -ev : ev;
            s = e;
        }
    }
    double v = (double)m; /* exact below 2^53 */
    while (dexp > 22) { v *= 1e22; dexp -= 22; }
    while (dexp < -22) { v /= 1e22; dexp += 22; }
    v = dexp >= 0 ? v * pow10_exact[dexp] : v / pow10_exact[-dexp];
    *out = (float)(neg ? -v : v);
    *sp = s;
    return 1;
}

static int read_int(const char **sp, int *out)
{
    const char *s = *sp;
    int neg = 0;
    long long v = 0;
    if (*s == '+' || *s == '-') neg = *s++ == '-';
    if (!isdigit((unsigned char)*s)) return 0;
    for (; isdigit((unsigned char)*s); s++)
        if (v < 0x100000000ll) v = v * 10 + (*s - '0');
    *out = (int)(neg ? -v : v);
    *sp = s;
    return 1;
}

int dm_sscanf(const char *s, const char *fmt, ...)
{
    va_list ap;
    int stored = 0;
    va_start(ap, fmt);
    for (; *fmt; fmt++) {
        if (isspace((unsigned char)*fmt)) {
            while (isspace((unsigned char)*s)) s++;
            continue;
        }
        if (*fmt != '%' || fmt[1] == '%') {
            if (*fmt == '%') fmt++;
            if (*s != *fmt) break;
            s++;
            continue;
        }
        fmt++;
        int width = 0;
        while (isdigit((unsigned char)*fmt)) width = width * 10 + (*fmt++ - '0');
        while (isspace((unsigned char)*s)) s++;
        if (!*s) {
            if (!stored) stored = -1;
            break;
        }
        if (*fmt == 'd') {
            if (!read_int(&s, va_arg(ap, int *))) break;
        } else if (*fmt == 'f') {
            if (!read_float(&s, va_arg(ap, float *))) break;
        } else if (*fmt == 's' && width > 0) {
            char *d = va_arg(ap, char *);
            int n = 0;
            while (*s && !isspace((unsigned char)*s) && n < width) d[n++] = *s++;
            d[n] = 0;
        } else {
            break; /* not supported */
        }
        stored++;
    }
    va_end(ap);
    return stored;
}
