/* CIndicatorAlert: what the Alert chip shows and plays for the watched OKE.
 *   sound FUN_08900c68 (from the OKE's update FUN_08851d30), draw FUN_0890099c.
 * The chip itself and the time it runs are in battle_sim.c (Oke.alert_*). */
#ifndef GAME_BATTLE_ALERT_H
#define GAME_BATTLE_ALERT_H

#include "battle_sim.h"

enum { ALERT_FRAME = 4 }; /* the display type that is only the frame (0-3: with an arrow) */

typedef struct {
    float beep[MAX_OKES]; /* +0x28: seconds since the last beep */
    float gap[MAX_OKES];  /* +0x2c: seconds until the next, set by each beep */
    int handle[MAX_OKES]; /* +0x1c: the last beep */
} BattleAlert;

void battle_alert_reset(BattleAlert *a);

/* After each battle step of dt seconds. Every OKE's clock runs, only the watched one is
 * heard: play(se) returns a handle, stop(handle) cuts a beep off. */
void battle_alert_step(BattleAlert *a, Battle *b, int watch, float dt, int (*play)(int), void (*stop)(int));

/* One display type's sprite: place and size on the screen, then the picture's own. */
typedef struct {
    int x, y, w, h, u, v;
} AlertSprite;

/* False without the game's table (0x08bf1628). */
bool battle_alert_sprite(int type, AlertSprite *out);

#endif
