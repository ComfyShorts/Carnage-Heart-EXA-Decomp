/* The port's keyboard and mouse button prompts (not in the PSP game; see
 * docs/mod-features/keyboard-mouse-prompts.md).
 *
 * Where the game shows a PSP button (the key guides' button pictures, help text such
 * as "Press the ○ button", the Assign Button list), the port can show the PC key bound
 * to that button instead, read from the live bindings (controls.ini, F1 > Controls),
 * with a small mouse picture where the mouse does the same thing (mouse.h: a left
 * click on an item is circle, a right click is cross, the wheel is up / down).
 *
 * g_key_prompts picks the look: KEY_PROMPTS_MOUSE (keys and mouse, the default),
 * KEY_PROMPTS_KEYS (keys only) or KEY_PROMPTS_PSP (the game's own). */
#ifndef GAME_KEY_PROMPT_H
#define GAME_KEY_PROMPT_H

#include <stdbool.h>
#include <stddef.h>

enum { KEY_PROMPTS_MOUSE = 0, KEY_PROMPTS_KEYS = 1, KEY_PROMPTS_PSP = 2 };
extern int g_key_prompts;

/* The mouse's part in a key type: */
enum { PROMPT_MOUSE_NONE, PROMPT_MOUSE_LEFT, PROMPT_MOUSE_RIGHT, PROMPT_MOUSE_WHEEL };

/* True when prompts are the PC's (not KEY_PROMPTS_PSP). */
bool key_prompt_pc(void);

/* The key label for a key guide type (KEY_* of key_guide.h) as the game's font draws
 * it (ASCII, arrows in Shift-JIS): "Z", "Enter", "RShift", "IJKL", ...
 * False (and "") when nothing is bound to it. */
bool key_prompt_label(int key, char *buf, size_t size);

/* What the mouse does for that key type (PROMPT_MOUSE_*). */
int key_prompt_mouse(int key);

/* A prompt piece (a key cap, then the mouse picture when `mouse`): its width, and the
 * draw with its slot's top-left at (x, y), the slot `h` tall (the cap is centred in it). */
int key_prompt_width(int key, bool mouse);
void key_prompt_draw(int key, bool mouse, int x, int y, int h, float alpha);

/* A key cap no wider than `w`, centred in the w x h box at (x, y): a label that
 * doesn't fit loses its last characters ("RShift" -> "RSh"). For places with a
 * fixed button-sized space (the Notes tags). False when nothing is bound. */
bool key_prompt_draw_fit(int key, int x, int y, int w, int h, float alpha);

/* The width of the mouse picture alone, with its gap. */
int key_prompt_mouse_width(void);

/* `s` with the PSP button names in the game's English text replaced by the PC keys
 * ("the ○ button" -> "the Z key", "directional buttons" -> "arrow keys", "L and R
 * buttons" -> "Q and W keys"; line breaks between the words are kept). Returns `s`
 * itself when prompts are the PSP's or nothing matched, else a static buffer (valid
 * until the next call). A lone ×, which is also the multiply sign, is never changed. */
const char *key_prompt_text(const char *s);

#endif
