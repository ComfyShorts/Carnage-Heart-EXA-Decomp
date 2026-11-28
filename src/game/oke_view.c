/* See oke_view.h. The lighting and the hangar the game draws round the model aren't
 * ported; the model stands in front of the menu background. */
#include "oke_view.h"

#include <math.h>
#include <string.h>

#include "gamedata.h"
#include "gu.h"
#include "oke_script.h"
#include "okemodel.h"

#define VIEW_DIST_TABLE 0x0047ABB0u /* 0x08c7ebb0: a float per body type */
#define VIEW_PITCH (-0.25f)         /* 0xbe800000 */
#define VIEW_YAW 0.45f              /* 0x3ee66666 */
#define VIEW_X 0x5A
#define VIEW_Y (-0x14)
#define VIEW_W 0x186
#define VIEW_H 0x110
#define VIEW_FOV 0.5235988f /* 0x3f05f92d */

static float float_word(uint32_t splat, float fallback)
{
    uint32_t w = gamedata_word(splat, 0);
    if (!w)
        return fallback;
    float f;
    memcpy(&f, &w, sizeof f);
    return f;
}

void oke_view_frame(int body, float height, OkeViewFrame *v)
{
    memset(v, 0, sizeof *v);
    v->distance = body >= 0 && body < 37 ? float_word(VIEW_DIST_TABLE + 4u * (uint32_t)body, 23.6f) : 23.6f;
    v->at[1] = height * 0.5f;
    /* The eye: the distance back along the view, turned by the two angles. */
    float cp = cosf(VIEW_PITCH), sp = sinf(VIEW_PITCH);
    v->eye[0] = v->at[0] + v->distance * cp * sinf(VIEW_YAW);
    v->eye[1] = v->at[1] - v->distance * sp;
    v->eye[2] = v->at[2] + v->distance * cp * cosf(VIEW_YAW);
    v->fovy_deg = VIEW_FOV * 180.0f / 3.14159265f;
    v->x = VIEW_X;
    v->y = VIEW_Y;
    v->w = VIEW_W;
    v->h = VIEW_H;
    v->aspect = (float)VIEW_W / (float)VIEW_H;
}

static struct {
    OkeModel *model;
    int body, paint;
    float height;
} g_view = {NULL, -1, -1, 0};

static int hw_word(const OkeDataBase *rec, int off)
{
    int32_t w;
    memcpy(&w, rec->hardware + off, sizeof w);
    return w;
}

void oke_view_release(void)
{
    okemodel_free(g_view.model);
    g_view.model = NULL;
    g_view.body = g_view.paint = -1;
}

void oke_view_draw(const OkeDataBase *card)
{
    if (!card || !card->header[0])
        return;
    int body = hw_word(card, 0x240), paint = hw_word(card, 0x244);
    if (body != g_view.body || paint != g_view.paint) {
        oke_view_release();
        g_view.model = okemodel_load(body, paint);
        g_view.body = body;
        g_view.paint = paint;
        const OkeScripts *s = oke_scripts_get(body);
        g_view.height = s ? oke_body_height(s) : 8.0f;
    }
    if (!g_view.model)
        return;
    OkeViewFrame v;
    oke_view_frame(body, g_view.height, &v);
    /* The view's centre on screen, from the GE's 2048 offset (the screen's centre). */
    sceGuViewport(2048 - 240 + v.x + v.w / 2, 2048 - 136 + v.y + v.h / 2, v.w, v.h);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(v.fovy_deg, v.aspect, 1.0f, 1000.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = {v.eye[0], v.eye[1], v.eye[2]}, at = {v.at[0], v.at[1], v.at[2]}, up = {0, 1, 0};
    sceGumLookAt(&eye, &at, &up);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGuShadeModel(1);
    sceGuTexFunc(0, 1);
    sceGuTexFilter(1, 1);
    okemodel_draw(g_view.model, 0);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}
