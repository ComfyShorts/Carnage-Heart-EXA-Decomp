/* CMenuTitleWnd: the stack of title bands at the top left of the menu screens.
 *
 * The game keeps a stack of up to 6 titles (FUN_0895ef54 push, FUN_0895f104 pop,
 * FUN_0895f188 clear). The newest band sits at (-30, 0) and each older one peeks out
 * 14 pixels further right and 3 higher; pushes and pops slide (FUN_0895f74c) and the
 * bands are drawn oldest first (FUN_089610ac). See docs/screens.md, "Title bands".
 *
 * The port's screens don't push and pop as they go: each frame a screen says which
 * titles its current state stands under (menu_title_draw), and this module animates
 * the displayed stack towards that list one push or pop at a time, as the game's
 * update does towards its master stack. */
#ifndef CHEXA_MENU_TITLE_H
#define CHEXA_MENU_TITLE_H

#define MENU_TITLE_MAX 6 /* MTW_MAX_TITLE_COUNT (the push asserts count < 6) */

typedef struct {
    const char *text;
    int colour; /* MTW_COLOR_*: the band bf_ttl<colour> */
} MenuTitle;

/* Colour 7 is MTW_BG_COLOR_ROOT's second band, bf_ttl7 (the trophy): Battle Mode's. */
#define MTW_COLOR_ROOT_BATTLE 7

/* Draw the bands for `titles` (oldest first, n of them). A list whose first title
 * differs from the one shown is a new stack (the game clears before it pushes the
 * root title), shown from empty. */
void menu_title_draw(const MenuTitle *titles, int n);

/* The update alone, `frames` sixtieths of a second on (0: only a change that needs
 * no time); menu_title_draw calls it once a frame. For the tests. */
void menu_title_update(const MenuTitle *titles, int n, int frames);
/* Band i of those shown (0 the oldest): 0 past the last. */
int menu_title_shown(int i, int *x, int *y, int *colour, const char **text);

/* The lesson guide's "go back" mark for this frame's bands: `screen` and `arg` as
 * lesson_guide_back takes them (FUN_0895ea0c -> +0x57C). Call before menu_title_draw;
 * a frame without a call shows no mark. */
void menu_title_guide(int screen, int arg);

/* Forget the displayed stack (FUN_0895f188), e.g. when a screen closes. */
void menu_title_reset(void);

#endif
