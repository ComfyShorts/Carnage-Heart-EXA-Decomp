/* CNumListWnd (FUN_089e10e0 create, FUN_089e2590 input, FUN_089e1c20 draw,
 * FUN_089e2b14 layout) in the grey popup frame (part 0x9B): a number between two ends,
 * with a label before it and a unit after it. The Test Program opens it for Test Time
 * (CBattleTestMngr +0x9C) and for the off-map time limit (+0x98), Matchmaking for the
 * same two (+0x70 / +0x74). */
#ifndef GAME_NUM_WND_H
#define GAME_NUM_WND_H

#include <stdbool.h>

#include "ui.h"

#define NUM_WND_H (0x12 + 0x1B) /* the box's height + 0x1B */
#define NUM_WND_UNIT_S 0xB      /* sd_tani0's "s" */

typedef struct NumWnd {
    int x, y, min_w;     /* its place, and the width it never goes under */
    const char *label;   /* NULL for none */
    int unit;
    int min, max, step, value; /* CNumSupport: the ends lie on the step's grid from the value */
    Tween slide, fade;   /* from its own width to the right and see-through, 1/12 s each */
} NumWnd;

void num_wnd_open(NumWnd *w, int x, int y, int min_w, const char *label, int unit, int min, int max, int step,
                  int value);
/* The number after a frame's up / down (fresh: pressed this frame, not held): past an
 * end a held key stops there and a fresh press goes round to the other end. */
int num_wnd_move(const NumWnd *w, bool up, bool down, bool up_fresh, bool down_fresh);
/* One step: -1 while open, 1 when circle keeps the number, 0 when cross drops it.
 * Plays the number's sound itself; the caller plays decide / cancel. */
int num_wnd_update(NumWnd *w, float dt);
/* The slide and the fade alone (Network Play's clients, who only watch). */
void num_wnd_step(NumWnd *w, float dt);
void num_wnd_draw(const NumWnd *w);

/* The seconds off the map that choosing "No Barricade" sets: 5 when there was a barricade
 * until then, else what was set (FUN_08829e58, FUN_0894f0ec). */
int num_wnd_off_map_start(int barricade, int seconds);

typedef struct NumWndLayout {
    int w, label_x, box_x, box_w, unit_x; /* from the window's left */
} NumWndLayout;
/* label_w 0 for no label. */
void num_wnd_layout(int min, int max, int min_w, int label_w, int unit_w, NumWndLayout *l);

#endif
