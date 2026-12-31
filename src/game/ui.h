/* Interface pieces shared by the title and the Battle Mode screens.
 *
 *   - The parts cache (FUN_0888763c / FUN_088878e4): the game's 0x2F2 interface
 *     textures, named by the table at 0x08c79468 in the EBOOT (read at run time).
 *   - Tweens: the windows' CTimeValue members.
 *   - CTopMenuWnd (FUN_08ad7248 update, FUN_08ad75ec input, FUN_08ad77ec draw): a
 *     column of CBtnWnd buttons with a cursor, used by every Battle Mode menu.
 *   - The help window (FUN_088ffcac / FUN_088ffec0): one or two lines of text on
 *     sd_wind0.
 *   - A Yes/No question (stand-in layout, see docs/screens.md). */
#ifndef GAME_UI_H
#define GAME_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "font.h"
#include "picture.h"

/* ---- parts ---- */

/* CMenuTitleWnd's band colours (the MTW_BG_COLOR_* of its Initialize asserts): colour
 * n draws bf_ttl<n>, so PART_BF_TTL0 + colour. */
enum {
    MTW_COLOR_ROOT = 0,
    MTW_COLOR_LECTURE = 1,
    MTW_COLOR_OKE_DESIGN = 2,
    MTW_COLOR_TEAM = 3,
    MTW_COLOR_BATTLE = 4,
    MTW_COLOR_SHOP = 5,
    MTW_COLOR_LOUNGE = 6,
};

enum {
    PART_BF_BACK = 0x00,
    PART_BF_NOENTRY0 = 0x05,
    PART_BF_MENB4 = 0x0C, /* CTopMenuWnd button */
    PART_BF_MENL4 = 0x0D, /* its cursor */
    PART_BF_TTL0 = 0x12,  /* title banners bf_ttl0..6 */
    PART_BF_MPI00 = 0x19, /* map previews bf_mpi00.. */
    PART_SD_WIND0 = 0x51,
    PART_BF_MPWIND = 0x58,
    PART_BM_SELEC = 0x5A,
    PART_TI_MENL0 = 0x5D,
    PART_TI_MENB0 = 0x5E,
    PART_TI_BACK = 0x5F,
    PART_TI_TITLE = 0x60,
    PART_LOGO_A = 0x71,
    PART_BF_CUR0 = 0x81,
    PART_BF_NEW00 = 0x85,
    PART_BF_SCMB1 = 0x87, /* Battle Mode top menu buttons bf_scmb1..6 */
    PART_BF_SCML1 = 0x8D, /* and their cursors bf_scml1..6 */
    PART_BF_TTL1_PIC = 0x93,
    PART_BF_SWND4 = 0x9B,
    PART_OP_WIND2 = 0x42,
    PART_COUNT = 0x2F2,
};

/* The texture for a parts index, loaded on first use; NULL if it can't be. */
Picture *ui_part(int index);
/* Interface picture `index` loaded on its own (not kept in the cache): release it with
 * picture_release. NULL without a name or file. */
Picture *ui_part_load(int index);

/* ---- tweens ----
 * An eased move from `from` to `to` over `duration` seconds:
 * value = (1 + e^-4 - e^(-4t/d)) * (to - from) + from. */

typedef struct Tween {
    float from, to, duration, t;
    bool active;
} Tween;

#define UI_TWEEN_TIME (1.0f / 6.0f) /* DAT_08be7bc4 */
#define UI_TITLE_H 0x18 /* the title bands' height (FUN_0895ef4c): the popups' y counts from it */
#define UI_OPEN_TIME (1.0f / 12.0f) /* 0x3daaaaab in FUN_08ad6f98, DAT_08bc60e0 in FUN_08ad9630 */

void tween_start(Tween *tw, float from, float to, float duration);
float tween_value(const Tween *tw);
bool tween_done(const Tween *tw);
void tween_step(Tween *tw, float dt);

/* ---- drawing ---- */

/* A textured 4-vertex strip in through mode (vertex type 0x80011E), the whole
 * texture bound before. */
void ui_quad(int x, int y, int w, int h, uint32_t color);

/* A picture at (x, y), alpha 0-1, additive or alpha blended. */
void ui_pic(Picture *p, int x, int y, float alpha, bool additive);

/* A picture stretched to w x h as a nine-slice with `border` pixels kept. */
void ui_frame(Picture *p, int x, int y, int w, int h, int border, float alpha);
/* The same with a colour (ARGB) instead of white at an alpha. */
void ui_frame_color(Picture *p, int x, int y, int w, int h, int border, uint32_t color);
/* CWnd's frame with its own borders (FUN_08ae2b28): left, top, right and bottom kept
 * from the picture's edges, the middle stretched. */
void ui_frame4(Picture *p, int x, int y, int w, int h, int l, int t, int r, int b);

void ui_fill(int x, int y, int w, int h, uint32_t abgr);
/* FUN_08ae3fbc: the outline of a w x h box at (x, y) as four lines (eight ends: down
 * the left, along the bottom to w + 1, up the right, back along the top). */
void ui_line_box(int x, int y, int w, int h, uint32_t abgr);
/* FUN_088c8d54: a box as one line strip, its left end 1 higher than its right end as
 * in the game. `turned` turns the colours under the line round (white minus what is
 * there: subtract, both factors FIX white), so it shows on any picture and is steady:
 * the game works out a breathing alpha for it (+0x810) and then draws in plain white. */
void ui_cell_box(int x, int y, int w, int h, bool turned);

/* Text in the given style with its colour's alpha scaled; returns the width. */
int ui_text(const char *s, const TextStyle *st, int x, int y, float alpha);
int ui_text_width(const char *s, const TextStyle *st);

/* FUN_08b168e0: the game's colour `index` (three bytes at 0x08c480d0, read from the
 * EBOOT) with `alpha`, as ABGR. */
uint32_t ui_game_color(int index, int alpha);
/* A window of five CDesignPicture parts from `first` (0xCA, 0xCF or 0xD4): top edge,
 * stripes, bottom edge (FUN_08ab2d60's pictures). */
void ui_five_piece(int first, int x, int y, int w, int h);
void ui_five_piece_alpha(int first, int x, int y, int w, int h, float alpha);
/* The game's list scroll bar (part 0x42) at (x, y), h tall; count / shown / top in
 * rows or pixels. */
int ui_scroll_bar_width(void);
void ui_scroll_bar(int x, int y, int h, int count, int shown, int top);
int ui_scroll_thumb_y(int h, int count, int shown, int top);
void ui_scroll_bar_at(int x, int y, int h, int count, int shown, int thumb_y);

/* The stacks of the cards a carousel list doesn't show (FUN_08aceeb4 for the team
 * lists, FUN_08940eb4 for Select Match Card): see ui_card_stack_draw in ui.c. */
typedef struct UiCardStack {
    int part;              /* the card picture drawn for each hidden card */
    int x, bottom;         /* the list window: its x and where its rows end */
    int item_h, rows;      /* one row's height and the rows shown */
    float eye_x, eye_y, eye_z; /* the camera fields, before the game's + 0.5 on y and z */
    int view_x;            /* added to x for the viewport's centre (0x624 / 0x61E) */
} UiCardStack;
void ui_card_stack_draw(const UiCardStack *s, int count, int top);
/* The rectangles (x, y, w, h) it draws, in drawing order, for a card picture
 * pic_w x pic_h; returns how many (at most max). */
int ui_card_stack_rects(const UiCardStack *s, int pic_w, int pic_h, int count, int top, int rects[][4], int max);

/* The game's breathing (the CTimeValue pair at a CCursorWnd's +0x114: FUN_0888f3d8
 * family). While on it loops: a fall from 1 to 0 over 0.3 s on the e^-4 ease, then a
 * rise from 0 to 1 over 0.3 s on a half sine; its value is min(1, that + base 0.7).
 * Off (FUN_0888fc3c), idle, or while a script window is up it is 1. */
typedef struct UiBreath {
    bool off;   /* state 1 */
    int phase;  /* 0 idle, 1 falling (+0xC..), 2 rising (+0x24..) */
    float from, to, t, time;
} UiBreath;
void ui_breath_start(UiBreath *b);           /* FUN_0888f474 */
void ui_breath_set(UiBreath *b, bool on);    /* FUN_088b4284 */
void ui_breath_step(UiBreath *b, float dt);  /* FUN_0888fc48 */
float ui_breath_value(const UiBreath *b);    /* FUN_0888f870 */
/* A bar's colour (ARGB) with its alpha times the breathing (FUN_088b4e84, no picture). */
uint32_t ui_breath_bar(const UiBreath *b, uint32_t color);
/* A picture cursor's colour (FUN_088b4e84 with a picture: grey (0.5 + 0.5 v) at full
 * alpha, so 0.85 .. 1 while breathing). */
uint32_t ui_breath_tint(const UiBreath *b);
/* Its value t seconds after the start, for a cursor that is never switched off and goes
 * on under a script window (+0x3C = 0, FUN_0888f394: questions, the script's page mark). */
float ui_breath_at(float t);

/* A cursor drawn each frame, told apart by any address (as mouse_target's owner). Its
 * breathing starts on the first frame it shows (the game starts it when the cursor's
 * window is created), goes on when the cursor moves, is steady without `keys` and starts
 * again with them (FUN_088b4284). ui_clock_step is the frame's dt, from the main loop. */
void ui_clock_step(float dt);
float ui_clock(void); /* the seconds stepped so far */
const UiBreath *ui_cursor_breath(const void *cursor, bool keys);
/* The cursor as a picture frame (nine pieces, tinted) and as a bar's colour. */
void ui_cursor_frame(const void *cursor, bool keys, Picture *p, int x, int y, int w, int h, int border);
uint32_t ui_cursor_bar(const void *cursor, bool keys, uint32_t color);

/* ---- CTopMenuWnd ---- */

#define UI_MENU_MAX 12

typedef struct UiMenuItem {
    const char *text;
    int id;          /* CBtnWnd user param 0 */
    int help;        /* user param 1: the help string's id */
    int button, cursor; /* parts indices */
    bool disabled, is_new;
    const char *value; /* drawn right-aligned in the button, or NULL */
    int guide;         /* the item's menu limit word + 1 for the lesson guide arrow
                          (lesson_guide.h), 0 none */
} UiMenuItem;

typedef struct UiMenu {
    int x, y, pitch;
    int text_x;      /* text offset in the button */
    TextStyle style;
    uint32_t selected_color; /* text colour on the selected button */
    int value_x;     /* where item values go, from the button's left; 0: right-aligned inside */
    UiMenuItem item[UI_MENU_MAX];
    int count, cursor;
    bool active;     /* takes input (top of the window stack) */
    Tween fade, slide;
    float pulse_t;   /* seconds since the cursor moved */
    UiBreath breath; /* the chosen button's (ui_menu_breath) */
    bool root;       /* CTopMenuWndRoot's buttons (ui_menu_init_root) */
} UiMenu;

void ui_menu_init(UiMenu *m, int x, int y, int pitch, int text_x, TextStyle style);
/* CTopMenuWndRoot (Create FUN_08ad9150, draw FUN_08ad99b8), the Battle Mode and Story
 * Mode top menus: buttons 0x1B apart, text (0, 7, 14, 14) at (+0x20, +4); the selected
 * button grows (see ui_menu_draw). */
void ui_menu_init_root(UiMenu *m, int x, int y);
UiMenuItem *ui_menu_add(UiMenu *m, const char *text, int id, int help, int button, int cursor);
/* The game's menu open: see ui.c (FUN_08ad6f98, root FUN_08ad9630). */
void ui_menu_open(UiMenu *m);
void ui_menu_close(UiMenu *m);
/* A menu built again while it is up (an item was added): the cursor stays on the same
 * item, and the slide, fade and input state go on. */
void ui_menu_keep(UiMenu *m, const UiMenu *old);
void ui_menu_update(UiMenu *m, float dt);
/* Up and down: hold repeats, a fresh press past either end wraps. Returns true when
 * the cursor moved (the game plays sound 9). */
bool ui_menu_input(UiMenu *m);
void ui_menu_draw(const UiMenu *m);
/* The text's y in a CTopMenuWnd button (FUN_08ad6634; FUN_08897248 for the selected one). */
int ui_menu_text_y(int text_h, bool selected);
/* How strongly the chosen button's dark picture and text show, 0.7 .. 1: it breathes
 * while the menu has the keys and is 1 otherwise; a root menu's never stops. */
float ui_menu_breath(const UiMenu *m);
int ui_menu_id(const UiMenu *m); /* the id under the cursor */

/* ---- help window ---- */

#define UI_HELP_Y 226 /* the panel's top: the port's place (see ui.c) */

void ui_help_draw(const char *text);
/* The same in the help window's other colour: CHelpWnd's SetColor (FUN_088ffe94) 1,
 * red, which Team Formation uses for its strings 0x44-0x49. */
enum { UI_HELP_NORMAL, UI_HELP_ERROR };
void ui_help_draw_kind(const char *text, int kind);

/* ---- CPopupMenu ---- */

/* CPopupMenu (Create FUN_08a6fce8, input FUN_08a700c0): a small list window opened
 * beside a menu, as the Test Program's Enemy / Friend. The window is part 0x9B with
 * borders 12, 4, 6, 6 (FUN_08ae2b28), w wide and (rows of 14 + 1 apart) + 10 high;
 * the list (CSelectListWnd FUN_08a6f1b0) at (8, 4), w - 12 wide. */
#define UI_POPUP_MAX 0x48 /* Matchmaking's Weapon Limit has 0x45 rows */

typedef struct UiPopup {
    int x, y, w;
    const char *item[UI_POPUP_MAX];
    int help[UI_POPUP_MAX];
    int count, cursor;
    /* A long list (FUN_08a6fce8's height limit, e.g. 0xC6): 0 for none. Only the rows
     * that fit are drawn, scrolled with the cursor, with the scroll bar (part 0x42). */
    int max_h, top;
    /* CSelectListWnd's per-row state (FUN_08a6ede4 / FUN_08a6e3a0): the marked rows of
     * a multi-choice list are drawn with the popup's colour behind them. */
    bool mark[UI_POPUP_MAX];
    /* 0 for the defaults: the frame part (0x9B), the marked rows' colour (0xFF98A88A,
     * CPopupMenu's Create argument) and the text's x in its row (5; 7 on part 0x99). The Edit Chips
     * value lists use part 0x99, Assign Button marks in 0xFFC79F83 (FUN_08a8c4bc), and
     * CListWnd (FUN_0893e3b4) puts its text 5 nearer the row's left (text_dx 5). */
    int frame_part;
    uint32_t mark_color;
    int text_dx;
    /* CListWnd's cursor (FUN_0893e2ac): when `slide` is set the bar sits at the shown
     * row `cursor_at` (a fraction while it moves) and the white text is cut to it. */
    bool slide;
    float cursor_at;
    /* Shown under another window (its +0x44 off, FUN_0882a0a0): the cursor's bar isn't
     * drawn, its row's text stays white (PPSSPP's Barricade popup under the off-map box). */
    bool resting;
    /* Another window has the keys while it shows: the bar is there but steady. */
    bool steady;
    const void *cursor_key; /* whose cursor it is, for a popup copied to draw (NULL: its own) */
} UiPopup;

void ui_popup_init(UiPopup *p, int x, int y, int w);
void ui_popup_add(UiPopup *p, const char *text, int help);
/* Up / down (hold repeats, a fresh press past either end wraps); returns the row
 * chosen with circle, -2 for cross, else -1. */
int ui_popup_update(UiPopup *p);
void ui_popup_draw(const UiPopup *p);
/* The popup window (part 0x9B, nine pieces) at any size, for other small windows. */
void ui_popup_frame(int x, int y, int w, int h);
/* The same nine pieces from another part (borders 12, 4, 6, 6). */
void ui_popup_frame_part(int part, int x, int y, int w, int h);
/* The rows drawn at once (all of them without max_h). */
int ui_popup_rows(const UiPopup *p);
/* CPopupMenu's own height (FUN_08a6fce8: 15 a row - 1 + 10), what the game lays other
 * windows out by. */
int ui_popup_window_h(const UiPopup *p);

/* ---- Yes/No question ---- */

typedef struct UiAsk {
    const char *question, *yes, *no;
    int cursor; /* 0 yes, 1 no */
    bool open;
    Tween fade;
    float pulse_t; /* seconds since it opened: the chosen button's breathing */
} UiAsk;

/* `no` NULL: one button (a notice); `yes` and `no` NULL: no buttons (CDialogWnd type 2,
 * "Please wait": ui_ask_update then leaves the pad to the caller). A question of
 * several lines grows the box. */
void ui_ask_open(UiAsk *a, const char *question, const char *yes, const char *no, int cursor);
/* Returns 1 for yes, 0 for no (circle on No or cross), -1 while undecided. */
int ui_ask_update(UiAsk *a, float dt);
void ui_ask_draw(const UiAsk *a);
/* CDialogWnd's size (FUN_088c0ed0): the window picture's, or the question's width +
 * 0x20 and its height + one line + 0x18 where the picture is no larger. */
void ui_dialog_size(int pic_w, int pic_h, int text_w, int text_h, int line_h, int *w, int *h);

#endif
