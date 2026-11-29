/* Software Setup (OKE Configuration's Software item): CSoftDesignMngr with its
 * CPgChipWnd, CPgChipSelectWnd and CPgChipConnectWnd. See oke_soft.c and
 * docs/screens.md ("Software Setup"). */
#ifndef GAME_OKE_SOFT_H
#define GAME_OKE_SOFT_H

void soft_open(int card);
/* 1 while open, 0 once it has written the program back into the card and closed. */
int soft_update(float dt);
void soft_draw(void);
const char *soft_help(void);

#include <stdbool.h>

#include "pgchip.h"
/* One chip (tile and face) at screen pixel (x, y), full size, as the chip list draws
 * it; `face` false draws the tile alone (for tests comparing the two). */
void soft_draw_chip_px(const PgChipCommand *c, int x, int y, bool face);

/* For tests. The main glyph of a chip's face (an index into sd_cicn0's glyph table
 * at 0x08c1df90), or -1 for none. */
int soft_face_glyph(const PgChipCommand *c);
/* For tests. The mini-map's layout for areas `main`, `sub1`, `sub2` wide (0: none):
 * its layout number (-1 none, then false), place and size (FUN_08a2d4ec). */
bool soft_minimap_layout(int main, int sub1, int sub2, int *base, int *x, int *y, int *w, int *h);
/* The size of layout `base`'s background picture (type 39 + base). */
bool soft_minimap_back_size(int base, int *w, int *h);
/* The scroll that keeps a cursor at `cursor` (`size` long) in [lo, lo + len] on screen. */
int soft_scroll_box(int scroll, int cursor, int size, int lo, int len);

#endif
