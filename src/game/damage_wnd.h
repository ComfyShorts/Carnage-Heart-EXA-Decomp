/* CDamageSettingWnd (FUN_088b53d4 create, FUN_088b56a4 update, FUN_088b59cc draw):
 * the four damage switches (Knock Down, Weapon Dam., Armor Dam., Obst. Dam.), each
 * On or Off. The Test Program (CBattleTestMngr +0xA0) and Matchmaking's rules both
 * open it. */
#ifndef GAME_DAMAGE_WND_H
#define GAME_DAMAGE_WND_H

#include <stdbool.h>

#include "ui.h"

#define DAMAGE_ROWS 4

typedef struct DamageWnd {
    int x, y;              /* the window's top left; it is 0xA2 x 0x47 */
    int row;               /* the cursor (+0x8C) */
    bool on[DAMAGE_ROWS];  /* the switches (+0x90) */
    /* The cursor box slides between rows (FUN_088b3f40, 1/12 s, the game's ease):
     * where the slide started and how long ago. */
    float slide_from, slide_t;
    UiBreath breath; /* the box's +0x114: breathes from the open (FUN_088b53a4) */
} DamageWnd;

void damage_wnd_open(DamageWnd *w, int x, int y, const bool on[DAMAGE_ROWS]);
/* One step: -1 while open, 1 when circle keeps the switches, 0 when cross drops
 * them. Plays the cursor sound itself; the caller plays decide / cancel. */
int damage_wnd_update(DamageWnd *w, float dt);
/* labels[row]: "Knock Down" ..., on / off: "On", "Off" (the caller's string table). */
void damage_wnd_draw(const DamageWnd *w, const char *const labels[DAMAGE_ROWS], const char *on, const char *off);

#endif
