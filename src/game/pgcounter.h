/* The counter chips' arithmetic, without battle state.
 *
 * CBattleOke keeps 8 counters at +0xaf18: 32-bit integers holding the value x 100
 * (1.5 is 150), clamped to +-9,999,999 on every write. Each team shares 8 channels in
 * the OKE manager (+0x38 + team * 0x20 + channel * 4) that Send / Receive Counter
 * copy to and from. See docs/battle.md, "Counters". */
#ifndef GAME_PGCOUNTER_H
#define GAME_PGCOUNTER_H

#include <stdint.h>

#define PGCOUNTER_COUNT 8
#define PGCOUNTER_MAX 9999999
#define PGCOUNTER_VALUE 8 /* b6's high nibble 8 (or more): use the chip's value */

/* The refusals Control Counter returns (the chip's result; the counter is unchanged). */
enum {
    PGCOUNTER_ERR_DIV0 = 0x0E, /* divide or power by 0 */
    PGCOUNTER_ERR_SQRT = 0x0F, /* square root of a negative */
    PGCOUNTER_ERR_TAN = 0x10,  /* tan of 90 + 180n degrees */
};

/* Control Counter's operations (byte 7). */
enum {
    PGCOUNTER_SET, PGCOUNTER_ADD, PGCOUNTER_SUB, PGCOUNTER_MUL, PGCOUNTER_DIV,
    PGCOUNTER_INT, PGCOUNTER_POW, PGCOUNTER_ABS, PGCOUNTER_MAX_OF, PGCOUNTER_MIN_OF,
    PGCOUNTER_SQRT, PGCOUNTER_SIN, PGCOUNTER_COS, PGCOUNTER_TAN, PGCOUNTER_ATAN,
    PGCOUNTER_NOT, PGCOUNTER_AND, PGCOUNTER_OR, PGCOUNTER_XOR,
};

/* -9,999,999 .. 9,999,999 (the tail of FUN_08854c1c / FUN_088555ac). */
int32_t pgcounter_clamp(int64_t v);

/* The chip's 32-bit value: the signed 16 bits at b4 above the 16 bits at b2. */
int32_t pgcounter_value(int b2_u16, int b4_s16);

/* The operand of Control / Assess Counter: counter `src` when below 8, else `value`. */
int32_t pgcounter_operand(const int32_t c[PGCOUNTER_COUNT], int src, int32_t value);

/* Control Counter (FUN_088555ac): c[dest] = c[dest] `op` operand. Returns 0, or a
 * refusal (PGCOUNTER_ERR_*) that leaves c[dest] alone. An unknown op sets. */
int pgcounter_control(int32_t c[PGCOUNTER_COUNT], int dest, int src, int32_t value, int op);

/* The game's three-way comparison (FUN_08a184f0): how 0 a >= b, 2 a == b, else a <= b. */
int pgcounter_compare(int32_t a, int32_t b, int how);

/* Assess Counter (FUN_08847c58): c[which] against the operand. 1 = branch. */
int pgcounter_assess(const int32_t c[PGCOUNTER_COUNT], int which, int src, int32_t value, int how);

/* Counter and Lock-On's OKE number (FUN_088475a0): the counter rounded to a whole
 * value x 100, / 100, minus 1. -1 or less means none. */
int pgcounter_oke_number(int32_t counter);

#endif
