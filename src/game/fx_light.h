/* Effect lights on a model (CEffectLightUser, the OKE's +0xf0 = its model's +0x50):
 * timed lights that fade out, of which the model's draw turns on the first two. */
#ifndef CHEXA_FX_LIGHT_H
#define CHEXA_FX_LIGHT_H

#include <stdbool.h>
#include <stdint.h>

#define FX_LIGHTS 8 /* FUN_08b18280: 8 timed records (0x60 each) and 8 list entries */
#define FX_LIGHTS_DRAWN 2 /* FUN_08a6a074: PushLight(+0x50, {2, 3}, 2) */

typedef struct FxLight {
    float life, left; /* Play's time, twice (+0x44 / +0x48) */
    int mode;         /* Play's last argument (+0x40): 1 fades by left / life, 2 by sin(pi left / life) */
    int type, components; /* the CLight's +0 (0 directional) and +4 (6 diffuse and specular) */
    float pos[3];         /* its +0x20: for a directional light, the direction */
    uint32_t base[3];     /* the colours it was played with: ambient, diffuse, specular */
    uint32_t color[3];    /* the colours now (FUN_08b186d0) */
} FxLight;

typedef struct FxLightUser {
    int count;
    FxLight light[FX_LIGHTS]; /* in list order: the oldest first (all priority 0) */
} FxLightUser;

void fx_light_clear(FxLightUser *u);
/* CEffectLightUser::Play (FUN_08b1837c): false when all 8 are in use or life is 0. */
bool fx_light_play(FxLightUser *u, float life, int mode, int type, int components, const float pos[3],
                   uint32_t ambient, uint32_t diffuse, uint32_t specular);
/* FUN_08b185d0, each frame from the model's update (FUN_08a6a030). */
void fx_light_update(FxLightUser *u, float dt);
/* The light a draw turns on in GE slot 2 + i, NULL past the drawn ones. */
const FxLight *fx_light_drawn(const FxLightUser *u, int i);

#endif
