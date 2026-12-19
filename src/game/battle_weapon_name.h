/* CIndicatorWeaponName (weaponname.cpp in the game): the readied weapon's name in a
 * small box above the weapon window, ported from:
 *   ctor FUN_089142a8, init FUN_08914324, SetTarget FUN_0891441c,
 *   update FUN_08914470, draw FUN_0891464c -> DrawWeaponName FUN_08914b30.
 *
 * Update (each battle update, with the weapon window's FUN_0891312c): when the watched
 * OKE changes, the readied slot is taken without an animation. When the readied slot
 * changes, the old name (if the old slot was a slot) and the new one swap over
 * DAT_08bf51b8 seconds (0.15 in the EBOOT, read at run time): v goes 0 -> 1 with
 * (e^-4 + 1) - e^(-4 t / d). The old name fades out (alpha 1 - v) while it slides
 * down from y 156 to 164; the new one fades in (alpha v) while it slides from 148 to
 * 156. At rest the name is at y 156, alpha 1.
 *
 * Draw: the box (bs_wind01) at (360 - name width + 0x62, y), the name in font style
 * (0, 5, 10, 10) at (360 - width + 0x73, y + 6), white, or red (0x7474FF) while the
 * slot's rounds are 0, then "W" and the slot's digit from bs_font0 (8 x 8 cells at
 * the EBOOT's u/v words 0x08bf51bc and 0x08bf51c4 + slot x 8) at x + 99 and x + 0x6b,
 * y + 12. */
#ifndef GAME_BATTLE_WEAPON_NAME_H
#define GAME_BATTLE_WEAPON_NAME_H

#include <stdbool.h>

typedef struct {
    int target;     /* +0x10: the OKE the last update saw, -1 none yet */
    int slot;       /* +0x14: the readied slot that update saw, -1 none */
    int old_slot;   /* +0x18: the slot before the change, -1 none */
    bool old_named; /* +0x1c != 0: the old slot had a mount (FUN_0884372c gave a name) */
    float t, dur;   /* +0x30 / +0x2c */
    bool run;       /* +0x34: the swap's clock was started */
    bool changed;   /* +0x38: a swap shows */
} WeaponName;

/* One name to draw: which slot, its alpha and its top y. */
typedef struct {
    int slot;
    float alpha;
    int y;
} WeaponNameRow;

void weapon_name_reset(WeaponName *w);

/* FUN_08914470. `target` is the watched OKE, `readied` its readied slot (-1 none),
 * `mounted` a bit per slot that has a weapon mount (FUN_0884372c gives a name only
 * then), `dur` the swap's length (DAT_08bf51b8). */
void weapon_name_update(WeaponName *w, int target, int readied, unsigned mounted, float dur, float dt);

/* The swap's v (CTimeValue at +0x20..+0x35): 0 -> 1. */
float weapon_name_value(const WeaponName *w);

/* FUN_0891464c's rows: the old name first (while a swap shows), then the readied
 * slot's. A readied slot without a mount is left out: the game would pass a NULL
 * name there (its own assert, "pWeaponName != NULL"); not seen in a battle.
 * Returns how many (0-2). */
int weapon_name_rows(const WeaponName *w, int readied, unsigned mounted, WeaponNameRow out[2]);

#endif
