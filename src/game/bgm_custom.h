/* The System Menu's Customize Music (CSystemMngr mode 6, CBgmCustomWnd): which tracks
 * Battle Mode's screens, Software Setup and battles play, and in what order. The
 * choices are the save's BGM Player settings (savedata_bgm_*), which music.c plays
 * from. See docs/screens.md ("System Menu", "Customize Music"). */
#ifndef GAME_BGM_CUSTOM_H
#define GAME_BGM_CUSTOM_H

#include <stdbool.h>
#include <stdint.h>

/* The window's cursors back at the top (a new CSystemMngr). */
void bgm_custom_reset(void);
/* FUN_0888816c: the window slides in on the left list. */
void bgm_custom_open(void);
/* FUN_08888af8, once a frame. Returns false once cross closed the window. */
bool bgm_custom_update(float dt);
/* The same with the buttons given (PSP_CTRL_*: pressed this frame, and held long
 * enough to repeat), for tests. */
bool bgm_custom_step(float dt, uint32_t pressed, uint32_t repeat);
/* FUN_08888310: the left pane, and the track list while it is open. */
void bgm_custom_draw(void);
/* The help line (CSystemMngr FUN_08ab6c4c): design string 0xCE + the list's row. */
const char *bgm_custom_help(void);

/* For tests: the pane (0 the lists, 1 the tracks), the list's row, the track
 * cursor and its top row, and the working copy of a BGM row's tick. */
int bgm_custom_pane(void);
int bgm_custom_list(void);
int bgm_custom_track(void);
int bgm_custom_top(void);
/* For tests: the cursor bar's y in its pane's frame (pane 0 the lists, 1 the tracks),
 * sliding or placed, and the tracks' scroll offset (17 px to 0). */
float bgm_custom_bar_y(int pane);
/* The cursor bar's breathing factor (1 when off). */
float bgm_custom_bar_alpha(int pane);
float bgm_custom_scroll(void);
bool bgm_custom_ticked(int row);

#endif
