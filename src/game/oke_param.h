/* Software Setup's parameter sub-menus: CSoftDesignMngr modes 0x13 (the sub-menu),
 * 0x14 (a value window), 0x15 (the number after "Value" / "Specify Altitude"),
 * 0x17 (the range editor) and 0x18 / 0x19 (direction / elevation). They edit a
 * working copy of one chip; oke_soft.c puts it on the cell. See oke_param.c and
 * docs/screens.md ("Software Setup"). */
#ifndef GAME_OKE_PARAM_H
#define GAME_OKE_PARAM_H

#include <stdbool.h>

#include "okedb.h"
#include "pgchip.h"

typedef enum {
    PARAM_OPEN,    /* still editing */
    PARAM_CONFIRM, /* Confirm: on to the exit step (mode 0x1A) */
    PARAM_CANCEL,  /* cross: back where it came from, the chip kept as edited */
} ParamResult;

/* A chip type with parameters (a non-empty list in the table at 0x08C2DCFC). */
bool param_has(int type);
/* Start on a copy of `chip`. `sw` names the counters, `card` gives the weapon and
 * option counts and the CPU's class. */
void param_open(const PgChipCommand *chip, const SoftwareDataBase *sw, const OkeDataBase *card);
ParamResult param_update(float dt);
const PgChipCommand *param_chip(void);
/* param_draw draws the menu and CPgChipInfoWnd; oke_soft.c draws CPgChipRefWnd (the
 * chip) at (0, param_reference_y()) when param_reference_shown(). */
void param_draw(void);
/* The direction / elevation editors cover the whole screen: the grid isn't drawn. */
bool param_full_screen(void);
bool param_reference_shown(void);
/* The reference and info panels' alpha: they fade in over 1/6 s when the sub-menu
 * opens (FUN_08a84270). */
float param_panel_alpha(void);
/* A value window's x offset t seconds after it opens: from half its width w to 0
 * over 1/12 s (CListWnd FUN_0893c5d0, CPopupMenu FUN_08a6df74, CNumListWnd
 * FUN_089e1624). */
int param_slide_offset(int w, float t);
/* CListWnd's cursor move time from row old to sel, pressed up (dir -1), down (1) or
 * pointed at with the port's mouse (0): 1/6 s, 1/60 s going round. */
float param_cursor_move_time(int old, int sel, int dir);
int param_reference_x(void);
int param_reference_y(void);
/* CNumListWnd's number box inside its 0x8C wide window (FUN_089e2b14): its left and
 * width for a number from min to max with a unit unit_w wide (0 for none). */
void param_num_box_layout(int32_t min, int32_t max, int unit_w, int *box_x, int *box_w);
/* The help line, or NULL for the chip's own sentence; `error` when it is one of the
 * game's red warnings. */
const char *param_help(bool *error);
/* The key guide's CSoftString for the current window, -1 none (UpdateKeyGuide
 * FUN_08a94ae4); where it goes: right-aligned, and over the info window. */
int param_key_guide(bool *right, bool *above_info);
/* The CSoftString the open editor pushes onto the title stack, -1 none. */
int param_title(void);

#endif
