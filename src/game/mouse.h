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
 * Everywhere, a right click is a cross press and the wheel presses up / down (a
 * sideways wheel, or Shift + wheel, left / right). A left
 * click anywhere but on a registered item does nothing. */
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
/* An item that also takes the right button: a right press on it isn't cross. */
void mouse_target_ex(const void *owner, int index, int x, int y, int w, int h, bool takes_right);
/* An item that takes the right button and the wheel too (a view turned with the mouse):
 * mouse_wheel() gives it the notches (up positive) instead of up / down presses. */
void mouse_target_all(const void *owner, int index, int x, int y, int w, int h);
int mouse_wheel(const void *owner);
/* An item that is dragged, not clicked (a view turned with the mouse): while the left
 * button is down after going down on it, other items don't take mouse_hover, so a drag
 * passing over a menu doesn't move the menu's cursor. */
void mouse_target_drag(const void *owner, int index, int x, int y, int w, int h);

bool mouse_hover(const void *owner, int *index);
/* The owner's item under the pointer now, moved or not. */
bool mouse_under(const void *owner, int *index);
bool mouse_click(const void *owner, int *index);

/* A left click on one of the owner's items, taken without the circle press (for
 * screens where a click only moves the cursor); mouse_confirm() then asks for the
 * circle on the next frame after all. */
bool mouse_take(const void *owner, int *index);
void mouse_confirm(void);

/* Drags: the left button is down after going down on the owner's item `from`
 * (mouse_dragging), or it came up this frame over one of the owner's items `to`
 * after going down on `from` (mouse_release; from == to for a click in place). */
bool mouse_dragging(const void *owner, int *from);
bool mouse_release(const void *owner, int *from, int *to);
/* The left button is down and the pointer has moved a few pixels since it went down
 * (a press that doesn't move is a click, released where it went down). */
bool mouse_drag_moved(void);
/* The left (or right) button is held after going down on one of the owner's items,
 * and the pointer is over one of them now: which (painting with the button held). */
bool mouse_held(const void *owner, bool right, int *index);

/* The middle button is down (the chip grid's Pull / Drag: square held). */
bool mouse_middle_held(void);

/* The pointer in PSP pixels; false before the mouse was first used. */
bool mouse_pos(int *x, int *y);

#endif
