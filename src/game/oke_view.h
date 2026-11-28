/* The OKE model beside OKE Configuration's menus: the design viewer (DAT_08c7a860,
 * draw FUN_088fb530) that CDesignMngr opens in mode 1 (FUN_088bcfb4 -> FUN_088fad64)
 * and frames with its default view (FUN_088fde78 mode 2, from FUN_088fb12c):
 *
 *  - look-at point: the body's place, at the middle of its bounding box's height
 *    (+0xb164: (min y + max y) / 2)
 *  - distance: the body's word of 0x08c7ebb0 (23.6 for most bodies; 22, 27, 26.1,
 *    37.6 and 25.6 for bodies 10, 12, 13, 14 and 32; FUN_0883d63c)
 *  - angles: -0.25 rad (looking down) and 0.45 rad round the body (+0x18b00)
 *  - the view: x 0x5a, y -0x14, 0x186 x 0x110 (+0x18a78..), so the model sits right
 *    of the menus; CCamera's default 30-degree field (0x3f05f92d, FUN_08b08708), the
 *    aspect of the view (FUN_08b08804), near 1 and far 1000
 *
 * The game also has close-up presets per body (0x08c7d770, 4 x 5 floats a body:
 * look-at x, y, distance, two angles; the fourth is the whole body at 23.6) that its
 * part screens ease to; those aren't used here. */
#ifndef GAME_OKE_VIEW_H
#define GAME_OKE_VIEW_H

#include "okedb.h"

typedef struct OkeViewFrame {
    float at[3], eye[3];
    float fovy_deg, aspect;
    int x, y, w, h; /* the view on screen */
    float distance;
} OkeViewFrame;

/* The game's framing for body type `body` standing `height` tall (feet at 0). */
void oke_view_frame(int body, float height, OkeViewFrame *out);

/* Draws card's OKE in the view (the model is loaded on first use and kept while the
 * body and paint stay the same). */
void oke_view_draw(const OkeDataBase *card);
void oke_view_release(void);

#endif
