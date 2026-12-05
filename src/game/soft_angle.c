/* See soft_angle.h. Hand-written from:
 *   CSoftDirectionWnd::CDirWnd: Create FUN_08a9941c (models CSoftModel 4, 3, 5, 6, 12 by
 *     the table at 0x08c2ff9c: circle, circle050, n025, n050, arrow; n025 / n050 moved
 *     -16.2 / -39.2 along x), the camera FUN_08a99d14 (-30 degrees, -45 degrees, centre
 *     y -14, 140 back), the stick FUN_08a9974c (CAnalogRotator FUN_08b04840: 0.0212 /
 *     0.0159 rad, 1/6 s), the arrow's turn FUN_08a99c00 (the direction + 90 degrees
 *     round -y), draw FUN_08a99b00 with the OKE (FUN_08a9caec: the design viewer's model
 *     DAT_08c7a860 turned half round y);
 *   CSoftElevationWnd::CDirWnd: Create FUN_08a9b1b0 (CSoftModel 11, 12: bundoki,
 *     arrow), the camera FUN_08a9b814 (0, -180 degrees, centre y -10.8, 230 back), the
 *     arrow's turn FUN_08a9b774 (the elevation round -z), draw FUN_08a9b684;
 *   CSoftModel: the files parts/soft/gmo/<name>.gmo (FUN_08a9c89c, names at
 *     0x08c8aa90).
 * Both views are 0x1E0 x 0x110 at (0, 0) with CCamera's 30-degree field
 * (FUN_08b08708), near 60 (FUN_08b086dc) and far 3000 (FUN_08b086ec). */
#include "soft_angle.h"

#include <math.h>
#include <stdio.h>

#include <SDL3/SDL.h>

#include "gmo.h"
#include "gu.h"
#include "oke_view.h"
#include "okemodel.h"
#include "pad.h"
#include "psp_shim.h"

#define PI_F 3.14159265f
#define DEG (PI_F / 180.0f)

enum { M_CIRCLE, M_CIRCLE050, M_N025, M_N050, M_ARROW, M_BUNDOKI, M_COUNT };
static const char *const k_model_name[M_COUNT] = {"circle", "circle050", "n025", "n050", "arrow", "bundoki"};

static struct {
    Gmo *model[M_COUNT];
    bool tried[M_COUNT];
    float pitch, yaw; /* the direction view's camera (+0x204 / +0x208) */
} g;

static Gmo *model(int i)
{
    if (!g.tried[i]) {
        g.tried[i] = true;
        char path[64];
        snprintf(path, sizeof path, "parts/soft/gmo/%s.gmo", k_model_name[i]);
        g.model[i] = gmo_load(path);
        if (!g.model[i])
            SDL_Log("[soft] %s: not loaded", path);
    }
    return g.model[i];
}

void soft_angle_open(bool elevation)
{
    (void)elevation;
    g.pitch = -0.5235988f; /* 0xbf060a92 */
    g.yaw = -0.7853982f;   /* 0xbf490fdb */
}

/* CAnalogRotator (FUN_08b04840 / FUN_08b048f8): the stick's tilt, 0.0212 rad a frame
 * round and 0.0159 rad up and down at full tilt; the pitch stops at +-90 degrees,
 * the yaw wraps. The game eases the speed over 1/6 s (not ported). */
void soft_angle_input(void)
{
    uint8_t lx, ly;
    pad_stick(&lx, &ly);
    float dx = ((float)lx - 128.0f) / 127.0f, dy = ((float)ly - 128.0f) / 127.0f;
    if (fabsf(dx) < 0.2f)
        dx = 0.0f;
    if (fabsf(dy) < 0.2f)
        dy = 0.0f;
    float pitch = g.pitch + dy * 0.0159f;
    g.pitch = pitch > PI_F / 2 ? PI_F / 2 : pitch < -PI_F / 2 ? -PI_F / 2 : pitch;
    float yaw = g.yaw + dx * 0.0212f;
    if (yaw < -PI_F)
        yaw += 2.0f * PI_F;
    else if (yaw > PI_F)
        yaw -= 2.0f * PI_F;
    g.yaw = yaw;
}

static void rot_axis(const float axis[3], float a, const float v[3], float out[3])
{
    float c = cosf(a), s = sinf(a), d = axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2];
    float cx = axis[1] * v[2] - axis[2] * v[1], cy = axis[2] * v[0] - axis[0] * v[2],
          cz = axis[0] * v[1] - axis[1] * v[0];
    out[0] = v[0] * c + cx * s + axis[0] * d * (1 - c);
    out[1] = v[1] * c + cy * s + axis[1] * d * (1 - c);
    out[2] = v[2] * c + cz * s + axis[2] * d * (1 - c);
}

/* FUN_08a99d14 / FUN_08a9b814: the axes turned by the yaw round y, then by the pitch
 * round the turned x; the view looks from 'back' along the turned z at (0, y, 0). */
static void camera(float pitch, float yaw, float y, float back)
{
    static const float X[3] = {1, 0, 0}, Y[3] = {0, 1, 0}, Z[3] = {0, 0, 1};
    float x1[3], y1[3], z1[3], fwd[3], up[3];
    rot_axis(Y, yaw, X, x1);
    rot_axis(Y, yaw, Y, y1);
    rot_axis(Y, yaw, Z, z1);
    rot_axis(x1, pitch, z1, fwd);
    rot_axis(x1, pitch, y1, up);
    ScePspFVector3 at = {0, y, 0};
    ScePspFVector3 eye = {at.x + back * fwd[0], at.y + back * fwd[1], at.z + back * fwd[2]};
    ScePspFVector3 u = {up[0], up[1], up[2]};
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &at, &u);
}

static void begin_view(void)
{
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(30.0f, 480.0f / 272.0f, 60.0f, 3000.0f);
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
    sceGuDepthMask(0);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(0, 2, 3, 0xFFFFFFFF, 0xFFFFFFFF);
}

static void draw_at(int i, float x, float turn, int axis)
{
    Gmo *m = model(i);
    if (!m)
        return;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    if (x != 0.0f) {
        ScePspFVector3 t = {x, 0, 0};
        sceGumTranslate(&t);
    }
    if (axis == 1)
        sceGumRotateY(-turn); /* round -y */
    else if (axis == 2)
        sceGumRotateZ(-turn); /* round -z */
    gmo_draw(m);
}

void soft_angle_draw(const OkeDataBase *card, bool elevation, int centideg, bool tenths)
{
    (void)tenths;
    begin_view();
    if (!elevation) {
        camera(g.pitch, g.yaw, -14.0f, 140.0f);
        /* the OKE first (FUN_08a9caec: turned pi round y) */
        OkeModel *oke = oke_view_model(card);
        if (oke) {
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            sceGumRotateY(PI_F);
            okemodel_draw(oke, 0);
        }
        /* the floor's pieces lie on one plane, drawn in order: tested against the OKE
         * but not writing depth (else each hides the next; the port's choice) */
        sceGuDepthMask(1);
        draw_at(M_CIRCLE, 0, 0, 0);
        draw_at(M_CIRCLE050, 0, 0, 0);
        draw_at(M_N025, -16.2f, 0, 0);
        draw_at(M_N050, -39.2f, 0, 0);
        int a = (centideg + 9000) % 36000; /* FUN_089fc614 */
        draw_at(M_ARROW, 0, (float)a / 100.0f * DEG, 1);
    } else {
        camera(0.0f, -PI_F, -10.8f, 230.0f);
        sceGuDepthMask(1);
        draw_at(M_BUNDOKI, 0, 0, 0);
        draw_at(M_ARROW, 0, (float)centideg / 100.0f * DEG, 2);
    }
    end_view();
}

void soft_angle_release(void)
{
    for (int i = 0; i < M_COUNT; i++) {
        gmo_free(g.model[i]);
        g.model[i] = NULL;
        g.tried[i] = false;
    }
}
