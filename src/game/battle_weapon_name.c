/* CIndicatorWeaponName: see battle_weapon_name.h. */
#include "battle_weapon_name.h"

#include <math.h>

void weapon_name_reset(WeaponName *w)
{
    /* FUN_089143e8: +0x10 0 (no OKE), +0x14 -1, +0x1c 0, +0x34 0, +0x38 0 */
    w->target = -1;
    w->slot = -1;
    w->old_slot = -1;
    w->old_named = false;
    w->t = w->dur = 0.0f;
    w->run = false;
    w->changed = false;
}

static bool has_mount(unsigned mounted, int slot)
{
    return slot >= 0 && slot < 32 && (mounted >> slot & 1u);
}

void weapon_name_update(WeaponName *w, int target, int readied, unsigned mounted, float dur, float dt)
{
    if (target < 0)
        return; /* +0xc == 0: no OKE set */
    if (!w->run || w->t >= w->dur)
        w->changed = false;
    else
        w->t += dt;
    if (target != w->target) {
        /* a new OKE: take its slot as it is, no swap */
        w->changed = false;
        w->slot = readied;
        w->target = target;
        return;
    }
    if (readied == w->slot)
        return;
    w->changed = true;
    w->old_slot = w->slot;
    w->old_named = w->slot != -1 && has_mount(mounted, w->slot);
    w->slot = readied;
    if (dur > 0.0f) {
        w->t = 0.0f;
        w->dur = dur;
        w->run = true;
    }
}

float weapon_name_value(const WeaponName *w)
{
    /* CTimeValue with from 0, to 1 (+0x20 / +0x24) */
    if (!w->run)
        return 1.0f; /* port: the game's clock was never started (a length <= 0) */
    if (w->t <= 0.0f)
        return 0.0f;
    if (w->t >= w->dur)
        return 1.0f;
    return (expf(-4.0f) + 1.0f) - expf(w->t * -4.0f / w->dur);
}

int weapon_name_rows(const WeaponName *w, int readied, unsigned mounted, WeaponNameRow out[2])
{
    int n = 0;
    float v = weapon_name_value(w);
    if (w->old_named && w->changed && w->old_slot != -1) {
        out[n].slot = w->old_slot;
        out[n].alpha = 1.0f - v;
        out[n].y = (int)(v * 8.0f + 156.0f);
        n++;
    }
    if (readied != -1 && has_mount(mounted, readied)) {
        float a = w->changed ? v : 1.0f;
        out[n].slot = readied;
        out[n].alpha = a;
        out[n].y = (int)(a * 8.0f + 148.0f);
        n++;
    }
    return n;
}
