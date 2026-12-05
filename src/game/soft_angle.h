/* Software Setup's direction and elevation editors (CSoftDesignMngr modes 0x18 /
 * 0x19): CSoftDirectionWnd (FUN_08a98d3c) and CSoftElevationWnd (FUN_08a9ab50), each
 * a whole-screen 3D view drawn with the game's own models (parts/soft/gmo/, CSoftModel
 * FUN_08a9c7d4) plus a small window with the value. The rules for the value itself
 * are in pgchip_edit.c (pgchip_angle_edit); oke_param.c owns the editing. See
 * docs/screens.md ("Software Setup"). */
#ifndef GAME_SOFT_ANGLE_H
#define GAME_SOFT_ANGLE_H

#include <stdbool.h>

#include "okedb.h"

/* Opens the view (the camera back at its start: FUN_08a9941c / FUN_08a9b1b0). */
void soft_angle_open(bool elevation);
/* The stick turns the direction view's camera (FUN_08a9974c); call once a frame. */
void soft_angle_input(void);
/* Draws the view of `centideg` (hundredths of a degree), with `card`'s OKE in the
 * direction view, and the value window ("Direct." / "Elevat."); `tenths` shows one
 * decimal (a step of 10). */
void soft_angle_draw(const OkeDataBase *card, bool elevation, int centideg, bool tenths);
void soft_angle_release(void);

#endif
