/* dmath_force.h: force-included (-include) into every C file of chexa_core by
 * CMakeLists.txt, so the game's maths calls go to the port's own functions in
 * dmath.c (the same bits on Windows and Linux; see dmath.h). math.h comes first, so
 * a later #include <math.h> changes nothing. dmath.c itself calls none of the mapped
 * names (only sqrt, which IEEE 754 rounds the same everywhere). */
#ifndef CHEXA_DMATH_FORCE_H
#define CHEXA_DMATH_FORCE_H
#include <math.h>
#include <stdio.h>
#include "dmath.h"
#ifndef DMATH_IMPL
#define sin(x) dm_sin(x)
#define cos(x) dm_cos(x)
#define tan(x) dm_tan(x)
#define atan(x) dm_atan(x)
#define atan2(y, x) dm_atan2(y, x)
#define asin(x) dm_asin(x)
#define acos(x) dm_acos(x)
#define exp(x) dm_exp(x)
#define log(x) dm_log(x)
#define log10(x) dm_log10(x)
#define log2(x) dm_log2(x)
#define pow(x, y) dm_pow(x, y)
#define hypot(x, y) dm_hypot(x, y)
#define sinf(x) dm_sinf(x)
#define cosf(x) dm_cosf(x)
#define tanf(x) dm_tanf(x)
#define atanf(x) dm_atanf(x)
#define atan2f(y, x) dm_atan2f(y, x)
#define asinf(x) dm_asinf(x)
#define acosf(x) dm_acosf(x)
#define expf(x) dm_expf(x)
#define logf(x) dm_logf(x)
#define log10f(x) dm_log10f(x)
#define log2f(x) dm_log2f(x)
#define powf(x, y) dm_powf(x, y)
#define hypotf(x, y) dm_hypotf(x, y)
#endif
#endif
