/* Effect lights on a model: CEffectLightUser (Play FUN_08b1837c, Update FUN_08b185d0,
 * colours FUN_08b186d0) on top of CEntryLightUser (the list FUN_08b17e30 /
 * FUN_08b18050, PushLight FUN_08b180c0). Hand-written from those functions. */
#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "fx_light.h"

void fx_light_clear(FxLightUser *u)
{
    memset(u, 0, sizeof *u);
}

bool fx_light_play(FxLightUser *u, float life, int mode, int type, int components, const float pos[3],
                   uint32_t ambient, uint32_t diffuse, uint32_t specular)
{
    /* (the game asserts flTime != 0; a light of no time would divide by 0) */
    if (life == 0.0f || u->count >= FX_LIGHTS)
        return false;
    FxLight *l = &u->light[u->count++];
    memset(l, 0, sizeof *l);
    l->life = l->left = life;
    l->mode = mode;
    l->type = type;
    l->components = components;
    memcpy(l->pos, pos, sizeof l->pos);
    l->base[0] = l->color[0] = ambient;
    l->base[1] = l->color[1] = diffuse;
    l->base[2] = l->color[2] = specular;
    /* FUN_08b17e30 with priority 0: after every entry of priority 0 or more, so the
     * lights stay in the order they were played. */
    return true;
}

/* Each byte of r, g and b times t, truncated; alpha 0xff. */
static uint32_t scaled(uint32_t c, float t)
{
    uint32_t r = (uint32_t)(int)((float)(c & 0xff) * t) & 0xff;
    uint32_t g = (uint32_t)(int)((float)((c >> 8) & 0xff) * t) & 0xff;
    uint32_t b = (uint32_t)(int)((float)((c >> 16) & 0xff) * t) & 0xff;
    return 0xff000000u | b << 16 | g << 8 | r;
}

void fx_light_update(FxLightUser *u, float dt)
{
    int n = 0;
    for (int i = 0; i < u->count; i++) {
        FxLight l = u->light[i];
        if (l.left <= 0.0f) /* out of time: taken off the list */
            continue;
        float t = l.left / l.life;
        if (l.mode == 2)
            t = sinf(t * 3.1415927f);
        else if (l.mode != 1)
            t = 1.0f;
        for (int k = 0; k < 3; k++)
            l.color[k] = scaled(l.base[k], t);
        l.left -= dt;
        u->light[n++] = l;
    }
    u->count = n;
}

const FxLight *fx_light_drawn(const FxLightUser *u, int i)
{
    return i >= 0 && i < FX_LIGHTS_DRAWN && i < u->count ? &u->light[i] : NULL;
}
