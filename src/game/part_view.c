/* See part_view.h. What the game does, step by step (docs/DESIGN.md, "the spinning
 * part window"):
 *
 *  - SetMode (FUN_088de8e0) keeps the kind and the two ids; a new one picks the model
 *    through FUN_088dea48 and FUN_088fa2e0 loads it from the names at 0x08c7d3c0. The
 *    additional armour's second model is the card's armour thickness (FUN_089ed414 =
 *    hardware +0x280), drawn with the same matrix.
 *  - The view (FUN_088fa634 state 0): CCamera's default (30-degree field, near 1, far
 *    1000), its matrix moved 24 back (-0x3e400000 = -24.0), the viewport at the
 *    window + 4, 0x78 x 0x78 (FUN_088fa2c4 from FUN_088de520 / FUN_088deac8).
 *  - Each draw (FUN_088fa634 state 3): angle -= the frame's time, wrapped to +-pi; the
 *    model matrix is a turn of 0.47 rad round x (0x3ef0a3d7), then that turned by
 *    the angle round y (the part leans, and the lean swings round as it spins).
 *  - Bodies (kind 1, FUN_088de5fc): a design viewer in mode 4 with the body under the
 *    cursor. Mode 4 adds 0.018 to the yaw each update (FUN_088fd20c) and looks from
 *    pitch -0.4 (0xbecccccd); the distance is the body's word of 0x08c7ebb0 divided by
 *    the third float of the body's entry at 0x08c7e9f0, and the look-at height gains
 *    its second float (FUN_088fd7f0). The eye turns round the origin, not round the
 *    look-at (part_view_body_camera). Its view is at (0x165, 0x28), 0x73 x 0x76
 *    (FUN_088fb530 modes 4 / 5).
 *
 * Not ported: the game's light (FUN_08b0f17c). The rotation signs follow oke_view.c's
 * reading of the VFPU turns; for bodies the result was compared with the owner's
 * PPSSPP screenshot (Moonlight seen from the front: within about 2 px). */
#include "part_view.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "gmo.h"
#include "gu.h"
#include "oke_parts.h"
#include "oke_script.h"
#include "okemodel.h"
#include "paint_patterns.h"

#define MODEL_NAMES 0x004793C0u    /* 0x08c7d3c0: 0x60 pointers to "parts/hard/gmo/..." */
#define VIEW_DIST_TABLE 0x0047ABB0u /* 0x08c7ebb0: the design viewer's distance per body */
#define BODY_VIEW_TABLE 0x0047A9F0u /* 0x08c7e9f0: 3 floats per body (x?, height, divisor) */
#define TILT 0.47f                  /* 0x3ef0a3d7 */
#define CAMERA_BACK 24.0f           /* 0xc1c00000 in the camera matrix */
#define FOV_DEG 30.0f               /* 0x3f05f92d rad, CCamera's default */
#define INNER 4                     /* the viewport: the window + 4 */
#define INNER_SIZE 0x78
#define BODY_PITCH (-0.4f)          /* 0xbecccccd */
#define BODY_INNER (0x165 - PART_VIEW_X)
#define BODY_VIEW_W 0x73
#define BODY_VIEW_H 0x76
#define BODY_YAW_STEP 0.018f
#define PI_F 3.1415927f

static struct {
    int kind, id, id2;          /* SetMode's +0xb4.. */
    int index, index2;          /* the loaded models */
    Gmo *model, *second;
    float angle;                /* +0x7bd4 (param_2[0x1ef5]) */
    /* bodies */
    OkeModel *body;
    int body_id, body_paint;
    float body_yaw;
} g = {.kind = -1, .index = -1, .index2 = -1, .body_id = -1, .body_paint = -1};

static float float_word(uint32_t splat, float fallback)
{
    if (!gamedata_available())
        return fallback;
    uint32_t w = gamedata_word(splat, 0);
    float f;
    memcpy(&f, &w, sizeof f);
    return w ? f : fallback;
}

int part_view_index(int kind, int id)
{
    switch (kind) {
    case PART_VIEW_CPU: return id + 0xC;
    case PART_VIEW_ARMOR: return id;
    case PART_VIEW_ADD_ARMOR: return id ? id + 0x13 : -1;
    case PART_VIEW_OPTION: return id ? id + 0x1A : -1;
    case PART_VIEW_WEAPON: return id ? id + 0x24 : -1;
    default: return -1;
    }
}

const char *part_view_file(int index)
{
    if (index < 0 || index >= PART_VIEW_MODELS || !gamedata_available())
        return NULL;
    uint32_t p = gamedata_word(MODEL_NAMES + 4u * (uint32_t)index, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static void load(Gmo **slot, int *have, int want)
{
    if (*have == want)
        return;
    gmo_free(*slot);
    *slot = NULL;
    *have = want;
    const char *f = part_view_file(want);
    if (f) {
        *slot = gmo_load(f);
        if (!*slot)
            SDL_Log("[part_view] can't load model %d (%s)", want, f);
    }
}

static int kind_of(int item)
{
    if (item == HWI_BODY)
        return PART_VIEW_BODY;
    if (item == HWI_CPU)
        return PART_VIEW_CPU;
    if (item == HWI_ARMOR)
        return PART_VIEW_ARMOR;
    if (item == HWI_ADD_ARMOR)
        return PART_VIEW_ADD_ARMOR;
    if (item >= HWI_WEAPON1 && item < HWI_WEAPON1 + OKE_WEAPON_SLOTS)
        return PART_VIEW_WEAPON;
    if (item >= HWI_OPTION1 && item < HWI_OPTION1 + OKE_OPTION_SLOTS)
        return PART_VIEW_OPTION;
    return PART_VIEW_NONE;
}

void part_view_set(int item, int id, const OkeDataBase *card)
{
    int kind = kind_of(item);
    /* FUN_088de8e0: the additional armour passes kind 3 and the card's armour as the
     * second model */
    int id2 = kind == PART_VIEW_ADD_ARMOR && card ? hw_get(card, HW_ARMOR) : 0;
    if (kind == g.kind && id == g.id && id2 == g.id2)
        return;
    g.kind = kind;
    g.id = id;
    g.id2 = id2;
    if (kind == PART_VIEW_BODY) {
        /* each body starts a new design viewer (FUN_088de5fc) framed by FUN_088fde78
         * mode 2, whose yaw is the OKE view's 0.45 (+0x18b04, oke_view.c) */
        g.body_yaw = 0.45f;
        load(&g.model, &g.index, -1);
        load(&g.second, &g.index2, -1);
        return;
    }
    int index = part_view_index(kind, id);
    /* FUN_088fa2e0 drops both when the first is none (FUN_088de8e0 only asks for the
     * second when the first exists) */
    int index2 = index != -1 && kind == PART_VIEW_ADD_ARMOR ? part_view_index(PART_VIEW_ARMOR, id2) : -1;
    load(&g.model, &g.index, index);
    load(&g.second, &g.index2, index2);
}

void part_view_update(float dt)
{
    if (g.kind == PART_VIEW_BODY) {
        g.body_yaw += BODY_YAW_STEP;
        return;
    }
    g.angle -= dt;
    /* as FUN_088fa634 wraps it */
    if (g.angle < -PI_F)
        g.angle = PI_F - (g.angle + PI_F);
    else if (g.angle > PI_F)
        g.angle = (g.angle - PI_F) - PI_F;
}

static void begin_view(int vx, int vy, int vw, int vh)
{
    /* FUN_08b08804's view: the viewport's centre from the GE's 2048 offset (the
     * screen's centre), the aspect of the view */
    sceGuViewport(2048 - 240 + vx + vw / 2, 2048 - 136 + vy + vh / 2, vw, vh);
    sceGuScissor(vx, vy, vw, vh);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(FOV_DEG, (float)vw / (float)vh, 1.0f, 1000.0f);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGuShadeModel(1);
    sceGuTexFunc(0, 1);
    sceGuTexFilter(1, 1);
}

static void end_view(void)
{
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}

void part_view_body_camera(int body, float yaw, float eye[3], float look[3])
{
    bool known = body >= 0 && body < 37;
    float dist = known ? float_word(VIEW_DIST_TABLE + 4u * (uint32_t)body, 23.6f) : 23.6f;
    float div = known ? float_word(BODY_VIEW_TABLE + 12u * (uint32_t)body + 8u, 1.0f) : 1.0f;
    float lift = known ? float_word(BODY_VIEW_TABLE + 12u * (uint32_t)body + 4u, 0.0f) : 0.0f;
    if (div <= 0.0f)
        div = 1.0f;
    dist /= div;
    /* FUN_088fde78 mode 2: the look-at's height is the middle of the box round the hit
     * boxes (CBattleOke +0xb164, FUN_0883f7e0) */
    float lo = 0.0f, hi = 8.0f;
    const OkeScripts *s = known ? oke_scripts_get(body) : NULL;
    if (s)
        oke_body_box_range(s, &lo, &hi);
    /* FUN_088fd7f0 mode 4, read from the machine code (the export loses it): the eye
     * starts at (x, the middle + the table's second float, the distance / the third
     * float) and the look-at at (x, the middle + that float, z), x and z the model's
     * place (0 here). The eye is the translation row of a matrix (sp + 0x80) that
     * FUN_08b53394 then turns by the pitch and FUN_08b53338 by the yaw, so it swings
     * round the origin, not round the look-at; the look-at isn't turned. */
    float mid = (lo + hi) * 0.5f + lift;
    float cp = cosf(BODY_PITCH), sp = sinf(BODY_PITCH);
    float ey = mid * cp - dist * sp, ez = mid * sp + dist * cp;
    eye[0] = ez * sinf(yaw);
    eye[1] = ey;
    eye[2] = ez * cosf(yaw);
    look[0] = 0.0f;
    look[1] = mid;
    look[2] = 0.0f;
}

static void draw_body(int x, int y, const OkeDataBase *card)
{
    int body = g.id;
    int paint = card ? hw_get(card, HW_PAINT) : 0;
    if (paint < 0 || paint > 3)
        paint = 0;
    if (body != g.body_id || paint != g.body_paint) {
        okemodel_free(g.body);
        g.body = okemodel_load(body, paint);
        g.body_id = body;
        g.body_paint = paint;
    }
    if (!g.body)
        return;
    /* port: the card's borrowed Paint Pattern on the body shown */
    paint_wear(g.body, card ? paint_source_words(body, (uint32_t)hw_get(card, 0x254)) : -1, false);
    if (card) { /* a guess: the card's colours and emblem, as the OKE behind the menus */
        okemodel_set_paint_colors(g.body, (uint32_t)hw_get(card, HW_MAIN_COLOR), (uint32_t)hw_get(card, HW_ACCENT_COLOR));
        uint32_t pal[16];
        memcpy(pal, card->hardware + 0x200, sizeof pal);
        okemodel_set_emblem(g.body, card->hardware, pal, (uint32_t)hw_get(card, 0x254));
    }
    float e[3], l[3];
    part_view_body_camera(body, g.body_yaw, e, l);
    ScePspFVector3 eye = {e[0], e[1], e[2]}, look = {l[0], l[1], l[2]}, up = {0, 1, 0};
    /* FUN_088fb530 modes 4 / 5: the view at (0x165 + the window's slide, 0x28),
     * 0x73 x 0x76: the window's inside from its corner + 5 */
    begin_view(x + BODY_INNER, y + BODY_INNER, BODY_VIEW_W, BODY_VIEW_H);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &look, &up);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    okemodel_draw(g.body, 0);
    end_view();
}

void part_view_draw(int x, int y, const OkeDataBase *card)
{
    if (g.kind == PART_VIEW_BODY) {
        draw_body(x, y, card);
        return;
    }
    if (!g.model && !g.second)
        return;
    begin_view(x + INNER, y + INNER, INNER_SIZE, INNER_SIZE);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 back = {0, 0, -CAMERA_BACK};
    sceGumTranslate(&back);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    /* FUN_088fa634 builds the turn round x first and then turns that round y
     * (FUN_08b532dc, then FUN_08b53338 on its result): the part is tilted, and the
     * tilted part spins round the upright axis, so on screen it leans left and right
     * as it turns (the owner's PPSSPP shot of Tungsten Shell). In gum order that is
     * the y turn first. */
    sceGumRotateY(g.angle);
    sceGumRotateX(TILT);
    gmo_draw(g.model);
    gmo_draw(g.second);
    end_view();
}

void part_view_release(void)
{
    gmo_free(g.model);
    gmo_free(g.second);
    okemodel_free(g.body);
    g.model = g.second = NULL;
    g.body = NULL;
    g.kind = g.index = g.index2 = g.body_id = g.body_paint = -1;
    g.id = g.id2 = 0;
}

float part_view_angle(void)
{
    return g.angle;
}

float part_view_body_yaw(void)
{
    return g.body_yaw;
}

int part_view_loaded_parts(void)
{
    if (g.kind == PART_VIEW_BODY)
        return g.body ? 1 : 0;
    return gmo_part_count(g.model);
}
