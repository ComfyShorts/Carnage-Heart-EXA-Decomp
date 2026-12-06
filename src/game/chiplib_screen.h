/* The Chip Grid Library's screen, opened from Software Setup's menu (oke_soft.c). A PC
 * port mod feature, not in the PSP game: docs/mod-features/chip-grid-library.md.
 *
 * Left: the saved grids as compact cards (number, name, a coloured Memory Capacity
 * badge) under capacity tabs (All, 16c, 36c, 100c, 323c). Right: the selected grid's
 * note. The help window at the bottom shows its details (capacity, the chip counts by
 * kind in the chips' colours, when and from which OKE it was saved). */
#ifndef GAME_CHIPLIB_SCREEN_H
#define GAME_CHIPLIB_SCREEN_H

#include <stdbool.h>

#include "okedb.h"

enum { CLS_RUNNING, CLS_CLOSED, CLS_LOAD };

/* `current`: the program being edited (saved from, and compared when loading);
 * `oke_name`: its card's name (the grid's source). */
void chiplib_screen_open(const SoftwareDataBase *current, const char *oke_name);
/* CLS_RUNNING, CLS_CLOSED once closed, or CLS_LOAD once (closed too) when a grid was
 * chosen and the question answered Yes: chiplib_screen_loaded() is the grid. */
int chiplib_screen_update(float dt);
const SoftwareDataBase *chiplib_screen_loaded(void);
const char *chiplib_screen_loaded_name(void);

void chiplib_screen_draw(void);
/* After the help window: the grid's details in it (nothing when help text shows). */
void chiplib_screen_draw_over_help(void);
/* The help window's text, or NULL when it shows the selected grid's details. */
const char *chiplib_screen_help(void);
/* The key guide line (key_guide.h's format). */
const char *chiplib_screen_guide(void);
const char *chiplib_screen_title(void);

/* For tests: the tab (0 All, 1 16c, 2 36c, 3 100c, 4 323c) for a capacity. */
int chiplib_tab_of_capacity(int capacity);
/* For tests: lays `text` out in lines at most `cols` characters long (a word longer
 * than a line is split; '\n' ends a line). starts[i] / lens[i]; returns the count
 * (at least 1; at most max). */
int chiplib_wrap(const char *text, int cols, int *starts, int *lens, int max);

#endif
