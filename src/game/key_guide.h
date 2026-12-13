/* CKeyGuideWnd: the game's button guides ("#aRotate Camera  #h#jChange Menu").
 *
 * The text is split by the parser CKeyGuideParser (FUN_08919940): a '#', an optional
 * '!' (the text after it greyed), an optional digit n (n buttons, 1 when left out),
 * the button letters (FUN_08919c04), then plain text up to the next '#'. Buttons are
 * CKeyPicture cells of cm_btn_p.gim (rectangles at 0x08bf6698, read at run time).
 * Layout (CreateList FUN_0891b438, sizes FUN_0891a93c / FUN_0891aaf0):
 *   - a group of buttons takes 2/3 of each button's width but the last one's; the
 *     last is drawn first at the group's right, every other one 1/10 of its height
 *     higher;
 *   - the line is as tall as the tallest piece (the buttons are 21 px); buttons sit
 *     at its bottom, text is centred on half a button's height from the bottom;
 *   - the text follows its buttons with no gap (the strings carry full-width spaces).
 * Text is drawn twice (FUN_0891b26c): the game's colour 1 at (+1, +1), then 0xEFCFAF;
 * greyed text uses 0x1F1F1F and the game's colour 9.
 *
 * The PC port draws the buttons as PC key caps (and mouse pictures) unless the
 * "Button prompts" setting is the PSP's: see key_prompt.h. */
#ifndef GAME_KEY_GUIDE_H
#define GAME_KEY_GUIDE_H

#include <stdbool.h>
#include <stdint.h>

#include "font.h"
#include "picture.h"

/* CKeyPicture's key types (FUN_08919c04's letters). */
enum {
    KEY_CIRCLE = 0,   /* o */
    KEY_CROSS = 1,    /* x */
    KEY_TRIANGLE = 2, /* t */
    KEY_SQUARE = 3,   /* s */
    KEY_L = 4,        /* l */
    KEY_R = 5,        /* r */
    KEY_ANALOG = 6,   /* a */
    KEY_DPAD = 7,     /* d */
    KEY_UP = 8,       /* k */
    KEY_DOWN = 9,     /* g */
    KEY_LEFT = 10,    /* h */
    KEY_RIGHT = 11,   /* j */
    KEY_START = 12,   /* p */
    KEY_SELECT2 = 13, /* m: two pieces */
    KEY_TYPES = 15,
};

/* The letter's key type, -1 for none. */
int key_guide_type(char c);

/* One drawn piece: a button (key >= 0) or a run of text (key -1). */
typedef struct KeyGuideItem {
    int key;
    int x, y;
    const char *text; /* into the caller's string; len bytes */
    int len;
    bool greyed;
    bool pc;    /* drawn as the port's key cap (key_prompt.h), not the PSP picture */
    bool mouse; /* with the mouse picture after it */
} KeyGuideItem;

/* Lays `text` out at (x, y) in style `st`; returns the item count (at most max).
 * Items come in the game's draw order. */
int key_guide_layout(const char *text, const TextStyle *st, int x, int y, KeyGuideItem *out, int max);

/* The widest line's width (GetGuideSize, FUN_0891a780). */
int key_guide_width(const char *text, const TextStyle *st);

/* Draws the guide from `sheet` (cm_btn_p). */
void key_guide_draw(const char *text, Picture *sheet, const TextStyle *st, int x, int y, float alpha);

/* One key alone at (x, y) (FUN_0891d2f4), as the port's key cap when the prompts are
 * the PC's. */
void key_guide_draw_key(int key, Picture *sheet, int x, int y, float alpha);

#endif
