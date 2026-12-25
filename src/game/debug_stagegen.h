/* The debug menu's LAND > STAGE GENERATE (FUN_08ae704c). See debug_stagegen.c and
 * docs/mod-features/debug-menu.md. */
#ifndef GAME_DEBUG_STAGEGEN_H
#define GAME_DEBUG_STAGEGEN_H

#include <stdbool.h>
#include <stdint.h>

#include "debug_sound.h" /* DebugPad */
#include "terrain.h"

void stagegen_open(void);
/* One frame; false once it has ended. */
bool stagegen_step(float dt, const DebugPad *pad);
void stagegen_draw(void (*print)(int x, int y, const char *s),
                   void (*print_color)(int x, int y, uint32_t color, const char *s));
void stagegen_close(void);
bool stagegen_is_open(void);

/* For the test: the save folder in place of the data folder (NULL for the data folder);
 * the mode (0-6, -1 closed) with the page (-1 none) and the cursor or sub-state; the
 * current slot's parameter block (and its place and count in the history); the land; the
 * question box; line `i` of the text as last made (NULL past), its place and colour; the
 * camera's place, pitch and yaw; debug object k's place, false when there is none. */
void stagegen_set_write_dir(const char *dir);
int stagegen_mode(int *page, int *cursor);
const uint8_t *stagegen_params(int *index, int *count);
const Terrain *stagegen_land(void);
bool stagegen_asking(int *cursor);
const char *stagegen_line(int i, int *x, int *y, uint32_t *color);
void stagegen_camera(float pos[3], float turn[2]);
bool stagegen_object(int k, float at[3]);

#endif
