/* The lessons' guide marks (the "input lock" of the old notes).
 *
 * A lesson script's op 0x2D n stores entry n - 1 at the story data's +0x2B28
 * (FUN_0889d574), op 0x2E clears it (-1). The entry picks a pair (group, item) from the
 * EBOOT's table at 0x08c815f8 (8 bytes each, 0xBE of them, read at run time): the menu
 * item the lesson wants the player to choose next. Groups are the menu limit groups
 * (CMenuLimitDataBase, FUN_0895e2fc .. FUN_0895e944): 0 the story hub, 1 OKE
 * Configuration, 2 Hardware, 3 Software, 4 Team Formation, 5 Battle and its screens,
 * 6 Shop, 7 System Menu, 8 the battle menu.
 *
 * Nothing is locked. Two marks are drawn:
 *  - on a menu, a left-pointing arrow (bf_u_arr0's left 0x25 pixels) bobbing beside the
 *    item that leads to the lesson's item (CLimitData's third column, FUN_0893c16c,
 *    set on the buttons by CTopMenuWnd::SetDrawGuide FUN_08ad7ac0);
 *  - on the title bands, when the item isn't on this screen or below it, the circle
 *    button and a U-turn arrow (bf_u_arr0's right part) bobbing beside the newest band
 *    (FUN_0895ea0c -> CMenuTitleWnd +0x57C, FUN_0895ed24; drawn by FUN_089610ac while
 *    no script window is up, +0x45D50 clear).
 * See docs/story.md, "Lesson guide marks". */
#ifndef CHEXA_LESSON_GUIDE_H
#define CHEXA_LESSON_GUIDE_H

#include <stdbool.h>

/* The menu limit groups (the first word of each, CMenuLimitDataBase). */
enum {
    GUIDE_HUB = 0,      /* word 0 */
    GUIDE_DESIGN = 1,   /* word 6 */
    GUIDE_HARDWARE = 2, /* word 0x13 */
    GUIDE_SOFTWARE = 3, /* word 0x22 */
    GUIDE_TEAM = 4,     /* word 0x30 */
    GUIDE_BATTLE = 5,   /* word 0x35 */
    GUIDE_SHOP = 6,     /* word 0x5F */
    GUIDE_SYSTEM = 7,   /* word 0x67 */
    GUIDE_PAUSE = 8,    /* word 0x70 */
    GUIDE_GROUPS = 9,
};

/* The screens of FUN_0895ea0c's first argument. */
enum {
    GUIDE_SCREEN_HUB = 0,
    GUIDE_SCREEN_OKE_CONFIG = 2,   /* CDesignMngr's top menu */
    GUIDE_SCREEN_CARD = 3,         /* Select OKE Card */
    GUIDE_SCREEN_HARDWARE = 4,     /* with the category in focus, -1 none */
    GUIDE_SCREEN_SOFTWARE = 5,
    GUIDE_SCREEN_CUSTOMIZE = 6,    /* CDesignMngr modes 2-6 */
    GUIDE_SCREEN_EMBLEM = 7,       /* FUN_088c778c */
    GUIDE_SCREEN_TEAM = 8,
    GUIDE_SCREEN_BATTLE = 9,
    GUIDE_SCREEN_TEST = 10,
    GUIDE_SCREEN_MISSION = 11,
    GUIDE_SCREEN_ARENA = 12,
    GUIDE_SCREEN_MATCHMAKING = 13,
    GUIDE_SCREEN_SHOP = 14,
    GUIDE_SCREEN_SYSTEM = 15,
};

/* The stored entry (+0x2B28), -1 for none. */
int lesson_guide_entry(void);
/* Entry n's (group, item); false for none (-1) or past the table. */
bool lesson_guide_pair(int entry, int *group, int *item);

/* FUN_0893c16c: does item `item` of limit group `group` carry the guide arrow? */
bool lesson_guide_item(int group, int item);
/* The same for a menu limit word (the group's first word + item); false for -1. */
bool lesson_guide_word(int word);

/* FUN_0895ea0c: does the screen show the "go back" mark on its title bands? `arg` is
 * the Hardware screen's category (-1 none), 0 elsewhere. */
bool lesson_guide_back(int screen, int arg);

/* The arrows' bob: an ease (k = 4) from `from` pixels to 0 over 0.4 s, again and
 * again (CTimeValue +0xe8 .. +0xf8 of the buttons, reset when it ends). */
int lesson_guide_bob(float from, float t);

/* The clock the bobs run on (seconds of display frames). */
float lesson_guide_time(void);

/* bf_u_arr0.gim: the left arrow (u 0, 0x25 wide) at (x, y), or the U-turn (u 0x25 to
 * the picture's right) when `back`. */
void lesson_guide_arrow(bool back, int x, int y, float alpha);

#endif
