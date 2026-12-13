/* The debug menu's SOUND TEST tools (FUN_08aa2d5c's three items): BGM TEST
 * (FUN_08bb8e50, update FUN_08bb7960), SE TEST (FUN_08bb8d90, update FUN_08bb6824) and
 * VOICE TEST (FUN_08bb8f0c, update FUN_08bb83b8). See docs/mod-features/debug-menu.md. */
#ifndef GAME_DEBUG_SOUND_H
#define GAME_DEBUG_SOUND_H

#include <stdbool.h>

enum { DEBUG_SOUND_BGM = 0, DEBUG_SOUND_SE = 1, DEBUG_SOUND_VOICE = 2 };

/* The buttons of one frame, as the game's pad reads them: fresh presses (FUN_08b0ea34),
 * presses with auto-repeat (FUN_08b0ea94) and the first press only (FUN_08b0eaf4, used
 * to wrap at the ends). */
typedef struct DebugPad {
    unsigned pressed, repeat, trigger;
    unsigned held, released; /* FUN_08b0e974 / FUN_08b0e9d4 (the PAD test) */
} DebugPad;

void debug_sound_open(int kind);
/* One frame; false once cross ended the tool (its state 1). */
bool debug_sound_step(const DebugPad *pad);
/* The tool's text, with the debug menu's print (8 x 8 font, white). */
void debug_sound_draw(void (*print)(int x, int y, const char *s));

/* For the test: the list's first row (+0x20), the cursor's row on screen (+0x24), the
 * id the cursor is on (+0x18), the row count (+0x1C), the master volume (0..1) and
 * line `i` of the text as last drawn (0 volume, 1 header, 2.. rows; NULL past). */
int debug_sound_top(void);
int debug_sound_row(void);
int debug_sound_id(void);
int debug_sound_count(void);
float debug_sound_volume(void);
const char *debug_sound_line(int i);

#endif
