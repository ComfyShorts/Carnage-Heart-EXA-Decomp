/* dmath.h: the port's own maths functions, the same bits on every PC.
 *
 * Network Play keeps two PCs in step by running the same battle on both. The C
 * library's sinf/cosf/atan2f/expf/... differ in the last bit between glibc (Linux)
 * and the MinGW/Microsoft runtime (Windows), which is enough for a battle to drift
 * apart. These versions are worked out in double with only + - * / and sqrt, which
 * IEEE 754 rounds the same everywhere, then rounded to float. See docs/DESIGN.md,
 * "Plan: the same battle maths on Windows and Linux".
 *
 * dmath_force.h (force-included into every C file of the game and the PSP layer)
 * maps the usual names onto these. */
#ifndef CHEXA_DMATH_H
#define CHEXA_DMATH_H

double dm_sin(double x);
double dm_cos(double x);
double dm_tan(double x);
double dm_atan(double x);
double dm_atan2(double y, double x);
double dm_asin(double x);
double dm_acos(double x);
double dm_exp(double x);
double dm_log(double x);
double dm_log10(double x);
double dm_log2(double x);
double dm_pow(double x, double y);
double dm_hypot(double x, double y);

float dm_sinf(float x);
float dm_cosf(float x);
float dm_tanf(float x);
float dm_atanf(float x);
float dm_atan2f(float y, float x);
float dm_asinf(float x);
float dm_acosf(float x);
float dm_expf(float x);
float dm_logf(float x);
float dm_log10f(float x);
float dm_log2f(float x);
float dm_powf(float x, float y);
float dm_hypotf(float x, float y);

/* sscanf for the game's text files: only %d, %f, %Ns (N required), whitespace and
 * literal characters. A decimal becomes a float the same way on every PC. Returns
 * the number of values stored, or -1 if the text ends before the first one. */
int dm_sscanf(const char *s, const char *fmt, ...);

#endif
