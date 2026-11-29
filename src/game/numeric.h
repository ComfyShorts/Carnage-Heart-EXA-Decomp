/* CDrawNumeric: the game's numbers drawn from pictures (docs/screens.md, "number
 * pictures").
 *
 *   - The digits come from interface parts 0xDE (dark, "Numeric") and 0xDF (white,
 *     "NumericSelected", tinted by the number's colour): cells of 10 x 12 at u = digit x
 *     10, the point at u = 100, the mark before a second number at u = 0x82
 *     (Initialize FUN_088c3fa4, Draw FUN_088c4814).
 *   - The units (kg, P, GJ, ...) come from parts/bf/sd_tani0.gim; unit n is the
 *     rectangle (u, v, w, h) at 0x08c7af50 + 16 n in the EBOOT, read at run time
 *     (DrawUnit FUN_088c4610). Unit 0 has no rectangle, so draws nothing.
 *
 * Positions are the game's: `digits` cells of 10 px from x, the number right-aligned
 * in them, then the decimals after a point cell, then the unit. */
#ifndef GAME_NUMERIC_H
#define GAME_NUMERIC_H

#include <stdbool.h>
#include <stdint.h>

/* The units the parts screens pass (CEquipmentSpecWnd's cells, the weight window). */
enum {
    NUM_UNIT_NONE = 0,
    NUM_UNIT_P = 2,  /* durability, armour, heat */
    NUM_UNIT_KG = 3, /* weights, payload */
    NUM_UNIT_GJ = 4, /* energy */
};

typedef struct NumericStyle {
    int digits;      /* +0x64, 5 by default */
    int decimals;    /* +0x68, 0 by default */
    bool zeros;      /* +0x6C: leading zeros */
    bool selected;   /* +0x3C: picture 0xDF instead of 0xDE */
    uint32_t color;  /* +0x60, ABGR; 0xFFFFFFFF by default */
} NumericStyle;

/* The defaults of FUN_088c3f5c. */
NumericStyle numeric_style(int digits, int decimals);

/* CDrawNumeric::Draw: `value` at (x, y), then, when `second` > 0, the 0x82 mark and
 * `second` in the last cells, then the unit. `alpha` scales the colour's alpha (the
 * window's fade). */
void numeric_draw(const NumericStyle *st, float value, int second, int unit, int x, int y, float alpha);

/* CDrawNumeric::DrawUnit alone, white with `alpha` (FUN_08b168e0 colour 0). */
void numeric_draw_unit(int unit, bool selected, int x, int y, float alpha);

/* The x where Draw puts the unit, for tests. */
int numeric_unit_x(const NumericStyle *st, int x);

/* Unit n's rectangle in sd_tani0 (false when the EBOOT isn't open or n has none). */
bool numeric_unit_rect(int unit, int *u, int *v, int *w, int *h);

void numeric_release(void);

#endif
