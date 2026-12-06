/* Missile smoke trails (CMissileSmokeMgr): a ring of points behind a missile or
 * rocket that age, slow down and fade. The battle (battle.c) ties each smoke to its
 * bullet and draws it; this file is the ring itself, so a test can drive it. */
#ifndef MISSILE_SMOKE_H
#define MISSILE_SMOKE_H

#include <stdbool.h>

#define SMOKE_POINTS 10 /* the ring's size */

typedef struct MissileSmoke {
    bool live, attached;
    int shot;               /* the bullet's slot while attached */
    float width, life;
    int start, count, tick; /* ring start, points, updates since the last kept one */
    float pos[SMOKE_POINTS][3], vel[SMOKE_POINTS][3], age[SMOKE_POINTS];
} MissileSmoke;

/* FUN_08961768: a new smoke of width `width` with one point at `p` moving at `v`. */
void missile_smoke_start(MissileSmoke *m, int shot, float width, const float p[3], const float v[3]);
/* FUN_08961860: the newest point follows the bullet; every third call keeps it. */
void missile_smoke_add(MissileSmoke *m, const float p[3], const float v[3]);
/* FUN_08961954: ages every point but the newest by dt seconds; returns false when
 * the smoke is over. */
bool missile_smoke_age(MissileSmoke *m, float dt);

#endif
