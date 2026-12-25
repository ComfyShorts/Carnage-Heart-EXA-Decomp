/* Software Setup (OKE Configuration's Software item): CSoftDesignMngr with its
 * CPgChipWnd, CPgChipSelectWnd and CPgChipConnectWnd. See oke_soft.c and
 * docs/screens.md ("Software Setup"). */
#ifndef GAME_OKE_SOFT_H
#define GAME_OKE_SOFT_H

#include <stdbool.h>

#include "menu_title.h"

void soft_open(int card);
void soft_refresh(void); /* the menu's items again */
/* 1 while open, 0 once it has written the program back into the card and closed,
 * SOFT_TEST once after Start Test Program's Yes (the program written back; the editor
 * stays open: the caller runs the test battle, then calls soft_resume). */
#define SOFT_TEST 2
int soft_update(float dt);
/* Back from the test battle (CSoftDesignFlow FUN_08a78e54): the editor's music again. */
void soft_resume(void);
void soft_draw(void);
/* What is drawn after the title band (the chip list). */
void soft_draw_over(void);
/* What is drawn over the help window (the port's Chip Grid Library's details). */
void soft_draw_over_help(void);
const char *soft_help(void);
/* The help line is an error (the game's red, FUN_088ffe94 colour 1). */
bool soft_help_error(void);
/* The titles Software Setup has pushed for where it is now (menu_title.h), oldest
 * first; they go on top of OKE Configuration's. */
int soft_titles(MenuTitle *out, int max);

#include <stdbool.h>

#include "pgchip.h"
/* One chip (tile and face) at screen pixel (x, y), full size, as the chip list draws
 * it; `face` false draws the tile alone (for tests comparing the two). */
void soft_draw_chip_px(const PgChipCommand *c, int x, int y, bool face);
/* FUN_08a0be68: a chip as SYSTEM > CHIP draws it (tile, face, both arrows, the "?" mark)
 * at pixel (x, y), every picture as the game's white stand-in for one it couldn't find
 * (SYSTEM > CHIP's parts/test/ pictures aren't on the disc). */
void soft_draw_chip_blank(const PgChipCommand *c, int x, int y);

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

/* The PC port's zoom levels for the chip grid (the game has only 100 %): 0 100 %,
 * 1 75 %, 2 50 %, 3 33 %, SOFT_ZOOM_FIT the whole grid. SELECT cycles them. */
enum { SOFT_ZOOM_FIT = 4, SOFT_ZOOM_LEVELS = 5 };
/* The scale that fits a grid_w x grid_h grid (pixels) in box_w x box_h, at most 1. */
float soft_zoom_fit(int grid_w, int grid_h, int box_w, int box_h);
/* A level's scale: its own, or `fit` for Fit and for fixed levels no bigger than it. */
float soft_zoom_scale(int level, float fit);
/* The level after `level`, skipping fixed levels no bigger than `fit`. */
int soft_zoom_next(int level, float fit);
const char *soft_zoom_label(int level); /* "100%", ..., "Fit" */
/* The three areas' extent in pixels at 100 % for areas `main`, `sub1`, `sub2` wide. */
void soft_grid_px(int main, int sub1, int sub2, int *w, int *h);

#endif
