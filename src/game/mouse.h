/* The port's mouse in the game's screens (not in the PSP game; see
 * docs/mod-features/mouse-menus.md).
 *
 * Screens that take the mouse register what they draw: each frame their draw calls
 * mouse_target() for every item the pointer can pick (the owner is the widget, the
 * index its item) and mouse_block() for windows that cover what's under them. Their
 * input, on the next frame, asks:
 *   - mouse_hover(): the pointer moved onto one of its items (move the cursor there);
 *   - mouse_click(): a left click landed on one of its items (move the cursor there;
 *     the click then becomes a circle press on the next frame, so the screen confirms
 *     the item through its own code).
 * Everywhere, a right click is a cross press and the wheel presses up / down. On a
 * screen that registered nothing, a left click is a circle press. */
#ifndef GAME_MOUSE_H
#define GAME_MOUSE_H

#include <stdbool.h>
#include <stdint.h>

/* Once a frame, from pad_update: the buttons the mouse presses this frame (added to
 * the pad's). Also starts a new list of targets. */
uint32_t mouse_frame(void);

/* From draw code. Later calls are on top of earlier ones. */
void mouse_target(const void *owner, int index, int x, int y, int w, int h);
void mouse_block(int x, int y, int w, int h);

bool mouse_hover(const void *owner, int *index);
bool mouse_click(const void *owner, int *index);

/* The pointer in PSP pixels; false before the mouse was first used. */
bool mouse_pos(int *x, int *y);

#endif
