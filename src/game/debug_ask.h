/* The debug tools' question box (the game's system message dialog, FUN_08b23b98), as
 * OKE EDIT and STAGE GENERATE use it, and the folders their files are written to. */
#ifndef GAME_DEBUG_ASK_H
#define GAME_DEBUG_ASK_H

#include <stdbool.h>

#include "debug_sound.h" /* DebugPad */

typedef struct DebugAsk {
    bool up;
    bool notice; /* a message with OK only */
    int cursor;  /* 0 Yes, 1 No */
    int result;
    const char *text; /* kept by the caller while the box is up */
} DebugAsk;

/* A Yes / No question; `start_no` puts the cursor on No (the game's options 0x100). */
void debug_ask(DebugAsk *q, const char *text, int start_no);
/* A message with OK only (options 0 and 1). */
void debug_notice(DebugAsk *q, const char *text);
/* Circle picks, cross is back, left / right move. Returns 0 while the box is up and in
 * the frame it closes, then the button: 1 Yes (or OK), 2 No, 3 back. */
int debug_ask_step(DebugAsk *q, const DebugPad *pad);
void debug_ask_draw(const DebugAsk *q, void (*print)(int x, int y, const char *s));

/* Makes each folder of `path` (up to its last separator) that isn't there yet. */
void debug_make_folders(const char *path);

#endif
