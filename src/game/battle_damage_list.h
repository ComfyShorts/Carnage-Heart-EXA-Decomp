/* CIndicatorDamageConsole (damageconsole.cpp in the game): the battle HUD's HIT /
 * DAMAGE list in window 8, ported from:
 *   ctor FUN_089022f0, init FUN_089024f0, SetTarget FUN_089025a0, clear FUN_089025f8,
 *   update FUN_08902674 (each battle update, FUN_08915348), draw FUN_08902940;
 *   lines: CIndicatorList<> (FUN_08b7ed1c, 9 a ring), each line FUN_08902b70 (new),
 *   FUN_08902cb0 (add), FUN_08902dc0 (text).
 *
 * Each battle update the scene's damage history (COkeDamageHistory, Battle.dmg_log:
 * every FUN_0883d7f4 call of that update) is summed per OKE: what an OKE dealt is its
 * HIT (category 0), what it lost its DAMAGE (category 1; losses without an attacker,
 * such as overheating, count too). Each OKE keeps its last 9 lines. Within 1/3 s of
 * its last line, a sum of the same category adds to that line (at most 9999; the rest
 * makes a new line); otherwise each sum makes a new line (HIT first). The watched
 * OKE's lines are drawn oldest first from (x + 0x10, y + 1), 7 pixels apart: the label
 * ("HIT" / "DAMAGE", the EBOOT's 0x08c7f458) in font style 2 and the amount ("%d%s"
 * with " P", 6 characters at most) at x + 0x48 in style 1, colour 0x08bf1d00[category]
 * (HUD colours 0 green, 1 red). */
#ifndef GAME_BATTLE_DAMAGE_LIST_H
#define GAME_BATTLE_DAMAGE_LIST_H

#include <stdbool.h>

#include "battle_sim.h"

#define DLIST_OKES 6
#define DLIST_LINES 9
#define DLIST_MAX 9999

typedef struct {
    bool used;    /* +0: initialised */
    int category; /* +0x10: 0 HIT, 1 DAMAGE */
    int value;    /* +0x14: 1..9999 */
} DamageLine;

typedef struct {
    DamageLine line[DLIST_OKES][DLIST_LINES];
    int begin[DLIST_OKES], end[DLIST_OKES]; /* ring positions (+0xc / +0x10) */
    float t[DLIST_OKES];                    /* +0x14: seconds since the last line changed */
} DamageList;

void damage_list_reset(DamageList *d);
void damage_list_update(DamageList *d, const BattleDamage *log, int n, float dt);

#endif
