/* OKE Configuration (CDesignFlow FUN_088b94f0 / CDesignMngr), opened from the Battle
 * Mode top menu: the card being worked on, Select OKE Card, Hardware (CHardDesignMngr)
 * and Software (CSoftDesignMngr). Hand-written from the functions named in
 * oke_menu.c; what is a stand-in is listed in docs/screens.md.
 *
 * The cards are the save's (savedata.h); changes go straight into them, so the
 * battles and the next save use them. */
#ifndef GAME_OKE_MENU_H
#define GAME_OKE_MENU_H

/* CDesignMngr's constructor (FUN_088bd918) and its top menu (FUN_088b9c28). */
void oke_menu_open(void);
/* The open menu's items again, after a lesson script switched some on. */
void oke_menu_refresh(void);

/* One step: 1 while the screen runs, 0 once the player backs out, 2 for Software
 * Setup's Start Test Program (the caller runs the test battle). */
int oke_menu_update(float dt);
/* Back from a test battle started in Software Setup (oke_menu_update returned 2). */
void oke_menu_resume(void);

/* The whole screen, background and help window included. */
void oke_menu_draw(void);

/* The parts list's windows (CHardDesignMngr's Initialize), x y w h on the 480 x 272
 * screen: the list, the weight window and the specs window. */
typedef struct OkePartsLayout {
    int list[4], weight[4], specs[4];
} OkePartsLayout;
void oke_parts_layout(OkePartsLayout *l);
/* Where the specs window's cell (row, col) puts its label and its number. */
void oke_parts_cell(int row, int col, int *lx, int *ly, int *vx, int *vy);

#include <stdbool.h>
#include "okedb.h"
/* The specs window (FUN_088dce10) at the layout's place, for part `id` of the hardware
 * item `item` (HwItem): `preview` is the card the numbers are read from, `used` says
 * whether it is a real card (the weights that depend on one), `ammo` the Ammo Amount
 * prompt's value or -1. The Shop draws the same window (CShopMngr +0x82C). */
void oke_parts_draw_specs(int item, int id, const OkeDataBase *preview, bool used, int ammo);

#endif
