/* OKE shadows in battle: CShadowMgr / CShadowObj (shadow.cpp in the game).
 *
 * The game doesn't cast the model's shadow. Each OKE has a CShadowObj
 * (CBattleOke +0x9640) that lays a soft dark picture, shadow/kage00.gim (round) or
 * kage01.gim (rounded square), on the ground under its bone 0: the land grid's cells
 * the picture covers are drawn again with the picture projected straight down onto
 * them, so the shadow follows the hills. See docs/battle.md, "Shadows". */
#ifndef GAME_SHADOW_H
#define GAME_SHADOW_H

#include <stdbool.h>

#include "gu.h"

typedef struct Terrain Terrain;

/* The body's row of the shadow table (0x08c8a120, 0x1c a body, CShadowObj::Setup
 * FUN_08a711a8): the picture (0 kage00, 1 kage01), the box's min and max (x, z). */
typedef struct ShadowBody {
    int type;
    float min[2], max[2];
} ShadowBody;
bool shadow_body(int body, ShadowBody *out);

/* The ground spot: the picture's square (u, v in 0..1) placed under bone 0's world
 * matrix `m`. `corners` gets its four corners on the ground plane (x, z), `tex` the
 * world-to-picture map: u = tex[0] x + tex[1] z + tex[2], v = tex[3] x + tex[4] z +
 * tex[5] (FUN_08a713cc). */
typedef struct ShadowSpot {
    int type;
    float corners[4][2];
    float tex[6];
} ShadowSpot;
bool shadow_spot(int body, const ScePspFMatrix4 *m, ShadowSpot *out);

/* The land cells the spot covers, as FUN_08a718e0 picks them: [u0, u1) x [v0, v1). */
void shadow_cells(const Terrain *t, const ShadowSpot *s, int *u0, int *u1, int *v0, int *v1);

/* Draws one OKE's shadow (FUN_08a718e0) with the current view; call after the land.
 * Loads the two pictures the first time. */
void shadow_draw(const Terrain *t, int body, const ScePspFMatrix4 *m);

#endif
