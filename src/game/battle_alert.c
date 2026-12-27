/* CIndicatorAlert's sound and its table of sprites: see battle_alert.h. */
#include "battle_alert.h"

#include <string.h>

#include "gamedata.h"
#include "pgchip_edit.h"

#define ALERT_GAP 0x003ED70Cu     /* 0x08bf170c: 5 floats: seconds between two beeps */
#define ALERT_SPRITES 0x003ED628u /* 0x08bf1628: 5 x 8 floats: left, top, right, bottom, u, v, width, height */

void battle_alert_reset(BattleAlert *a)
{
    memset(a, 0, sizeof *a);
}

static float table_float(uint32_t splat, float fallback)
{
    uint32_t bits;
    memcpy(&bits, &fallback, sizeof bits);
    bits = gamedata_word(splat, bits);
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

void battle_alert_step(BattleAlert *a, Battle *b, int watch, float dt, int (*play)(int), void (*stop)(int))
{
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        if (o->alert_new) { /* FUN_08900e1c: another type */
            o->alert_new = false;
            if (a->handle[i] && stop)
                stop(a->handle[i]);
            a->handle[i] = 0;
            a->beep[i] = 10.0f;
        }
        if (o->alert_sound < 0)
            continue;
        a->beep[i] += dt;
        if (i != watch || a->beep[i] < a->gap[i])
            continue;
        int se = pgchip_alert_se(o->alert_sound);
        a->handle[i] = play && se >= 0 ? play(se) : 0;
        a->beep[i] = 0.0f;
        a->gap[i] = table_float(ALERT_GAP + 4u * (uint32_t)o->alert_sound, 1.0f);
    }
}

bool battle_alert_sprite(int type, AlertSprite *out)
{
    if (type < 0 || type >= 5 || !gamedata_available())
        return false;
    int f[8];
    for (int i = 0; i < 8; i++)
        f[i] = (int)table_float(ALERT_SPRITES + 0x20u * (uint32_t)type + 4u * (uint32_t)i, 0.0f);
    *out = (AlertSprite){f[0], f[1], f[2] - f[0], f[3] - f[1], f[4], f[5]};
    return true;
}
