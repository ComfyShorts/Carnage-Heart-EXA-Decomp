/* Missile smoke trails: the point ring of CMissileSmokeMgr (constructor LAB_08961740,
 * start FUN_08961768, add FUN_08961860, update FUN_08961954). See missile_smoke.h. */
#include "missile_smoke.h"

#include <string.h>

void missile_smoke_start(MissileSmoke *m, int shot, float width, const float p[3], const float v[3])
{
    memset(m, 0, sizeof *m);
    m->live = m->attached = true;
    m->shot = shot;
    m->width = width;
    m->life = width < 0.6f ? 0.2f : 0.5f;
    m->count = 1;
    m->tick = 2; /* +0x180 = +0x17c - 1: the next call keeps a point */
    memcpy(m->pos[0], p, sizeof m->pos[0]);
    memcpy(m->vel[0], v, sizeof m->vel[0]);
}

void missile_smoke_add(MissileSmoke *m, const float p[3], const float v[3])
{
    if (++m->tick == 3) { /* +0x17c = 3 updates a point (the constructor) */
        m->tick = 0;
        if (++m->count > SMOKE_POINTS) {
            m->start = (m->start + 1) % SMOKE_POINTS;
            m->count = SMOKE_POINTS;
        }
        m->age[(m->start + m->count - 1) % SMOKE_POINTS] = 0.0f;
    }
    int n = (m->start + m->count - 1) % SMOKE_POINTS;
    memcpy(m->pos[n], p, sizeof m->pos[n]);
    memcpy(m->vel[n], v, sizeof m->vel[n]);
}

bool missile_smoke_age(MissileSmoke *m, float dt)
{
    if (!m->live)
        return false;
    int before = m->count, gone = 0, j = m->start;
    for (int n = 0; n < m->count - 1; n++, j = (j + 1) % SMOKE_POINTS) {
        m->age[j] += dt;
        if (m->age[j] >= m->life)
            gone++;
        for (int r = 0; r < 3; r++) {
            m->vel[j][r] *= 0.9f;
            m->pos[j][r] += m->vel[j][r] * dt;
        }
    }
    if (gone > 0) {
        m->count -= gone;
        m->start = (m->start + gone) % SMOKE_POINTS;
    }
    /* The game frees the smoke (FUN_08962278) when the tail caught up with the head;
     * the port also drops a lone point once its bullet is gone. */
    if ((before >= 2 && m->count == 1) || (!m->attached && m->count <= 1))
        m->live = false;
    return m->live;
}
