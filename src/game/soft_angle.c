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
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gmo.h"
#include "gu.h"
#include "oke_view.h"
#include "okemodel.h"
#include "pad.h"
#include "pgchip_edit.h"
#include "psp_shim.h"

#define PI_F 3.14159265f
#define DEG (PI_F / 180.0f)

/* CSoftModel's numbers (the names at 0x08c8aa90). */
enum {
    M_SQUARE000, M_SQUARE050, M_SQUARE, M_CIRCLE050, M_CIRCLE, M_N025, M_N050, M_N100, M_N200, M_N400, M_N800,
    M_BUNDOKI, M_ARROW, M_COUNT
};
static const char *const k_model_name[M_COUNT] = {"square000", "square050", "square", "circle050", "circle", "n025",
                                                  "n050", "n100", "n200", "n400", "n800", "bundoki", "arrow"};

static struct {
    Gmo *model[M_COUNT];
    bool tried[M_COUNT];
    float pitch, yaw; /* the direction view's camera (+0x204 / +0x208) */
    SoftRotator rot_x, rot_y; /* CAnalogRotator: round / up and down */
    /* the range view (CSoftRangeWnd::CRangeWnd): the scale level shown, the one
     * before it and the change's progress (1/3 s, +0x2E04.. / +0x2E1C..) */
    int level, old_level, kind;
    float scale_from, change_t;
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
    soft_rotator_init(&g.rot_x, 0.0212f, 1.0f / 6.0f); /* 0x3cadd6f2 */
    soft_rotator_init(&g.rot_y, 0.0159f, 1.0f / 6.0f); /* 0x3c826136 */
}

/* CAnalogRotator's stick reading (FUN_08b050ec): the raw byte 0..255 (128 = centre)
 * gives 0 inside 64 either side of the centre, then -63..-1 / 1..63 out to the ends. */
int soft_stick_level(int raw)
{
    if (raw < 0x80)
        return raw - 0x7F < -0x40 ? raw - 0x3F : 0;
    if (raw < 0x81)
        return 0;
    return raw - 0x80 > 0x40 ? raw - 0xC0 : 0;
}

void soft_rotator_init(SoftRotator *r, float max, float time)
{
    memset(r, 0, sizeof *r);
    r->max = max;
    r->time = time < 1.0f / 60.0f ? 1.0f / 60.0f : time; /* FUN_08b04840 */
}

/* The speed now (FUN_08b04ce4 / FUN_08b05034): while the change runs, a half-sine
 * ease from the old speed to the new one; else the level's own speed. */
float soft_rotator_speed(const SoftRotator *r)
{
    if (!r->running || r->t >= r->time) {
        if (r->level == 0)
            return 0.0f;
        return r->level == 63 ? r->max : r->level == -63 ? -r->max : (float)r->level * r->max / 63.0f;
    }
    if (r->from == r->to || !(r->t > 0.0f))
        return r->from;
    float e = sinf(r->t / r->time * 3.1415927f - 1.5707964f);
    return (e + 1.0f) * 0.5f * (r->to - r->from) + r->from;
}

/* FUN_08b048f8 for one axis: the running change moves on by dt, then a new stick
 * level starts a fresh change from the speed now (old level's speed when none runs). */
void soft_rotator_step(SoftRotator *r, float dt, int level)
{
    if (r->running && r->t < r->time)
        r->t += dt;
    if (level == r->level)
        return;
    if (!r->running || r->t >= r->time)
        r->from = r->max * (float)r->level / 63.0f;
    else
        r->from = soft_rotator_speed(r);
    r->to = r->max * (float)level / 63.0f;
    r->t = 0.0f;
    r->running = true;
    r->level = level;
}

/* CAnalogRotator (FUN_08b04840 / FUN_08b048f8, made by FUN_08a9941c and the range
 * view's FUN_08a9d730 with 0.0212 / 0.0159 rad and DAT_08c45e38 = 1/6 s): the stick
 * turns the camera 0.0212 rad a frame round and 0.0159 rad up and down at full tilt,
 * the speed easing over 1/6 s whenever the tilt changes; the pitch stops at +-90
 * degrees, the yaw wraps (FUN_08a9974c / FUN_08a9ef78). */
void soft_angle_input(float dt)
{
    uint8_t lx, ly;
    pad_stick(&lx, &ly);
    soft_rotator_step(&g.rot_x, dt, soft_stick_level(lx));
    soft_rotator_step(&g.rot_y, dt, soft_stick_level(ly));
    float pitch = g.pitch + soft_rotator_speed(&g.rot_y);
    g.pitch = pitch > PI_F / 2 ? PI_F / 2 : pitch < -PI_F / 2 ? -PI_F / 2 : pitch;
    float yaw = g.yaw + soft_rotator_speed(&g.rot_x);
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

/* ---- the range view (CSoftRangeWnd::CRangeWnd, FUN_08a9d508 / FUN_08a9d730) ---- */

#define RANGE_CHANGE_S (1.0f / 3.0f) /* 0x3eaaaaab */

/* The models of each kind (0 fan, 1 box) and scale level (the table at 0x08c30af8):
 * the floor, its rings or squares, the near and far labels. */
static const uint8_t k_range_models[2][5][4] = {
    {{M_CIRCLE, M_CIRCLE050, M_N025, M_N050}, {M_CIRCLE, M_CIRCLE050, M_N050, M_N100},
     {M_CIRCLE, M_CIRCLE050, M_N100, M_N200}, {M_CIRCLE, M_CIRCLE050, M_N200, M_N400},
     {M_CIRCLE, M_CIRCLE050, M_N400, M_N800}},
    {{M_SQUARE, M_SQUARE050, M_N025, M_N050}, {M_SQUARE, M_SQUARE050, M_N050, M_N100},
     {M_SQUARE, M_SQUARE050, M_N100, M_N200}, {M_SQUARE, M_SQUARE050, M_N200, M_N400},
     {M_SQUARE, M_SQUARE050, M_N400, M_N800}},
};
/* The floor's grey at each level (0x08c30b98). */
static const uint8_t k_range_grey[5] = {255, 205, 164, 131, 105};

/* PGCHIP::CRange's scale levels (FUN_089fc2f0 on a step): where each starts. */
static int range_level_of_step(int step)
{
    if (step < 25)
        return 0;
    if (step < 50)
        return 1;
    if (step < 70)
        return 2;
    return step < 90 ? 3 : 4;
}

/* The steps a distance needs (FUN_089fc410, the inverse of pgchip_range_distance). */
int soft_range_step(int metres)
{
    if (metres < 0)
        return -soft_range_step(-metres);
    static const int start_m[5] = {0, 50, 100, 200, 400}, per[5] = {2, 2, 5, 10, 20}, first[5] = {0, 25, 50, 70, 90};
    for (int i = 4; i >= 0; i--)
        if (metres >= start_m[i])
            return first[i] + (metres - start_m[i]) / per[i];
    return 0;
}

/* FUN_08a9dac0: a fan's level by its far step; a box's by the farther of its sides. */
int soft_range_level(const uint8_t *r)
{
    if (!(r[0] & 1))
        return range_level_of_step(r[2]);
    int x = abs(pgchip_range_distance((int8_t)r[2])) + pgchip_range_distance(r[1]) / 2;
    int y = abs(pgchip_range_distance((int8_t)r[3])) + pgchip_range_distance(r[0] >> 1) / 2;
    return range_level_of_step(soft_range_step(y < x ? x : y));
}

static float ease(float t) /* (sin(t pi - pi/2) + 1) / 2 */
{
    if (t <= 0.0f)
        return 0.0f;
    if (t >= 1.0f)
        return 1.0f;
    return (sinf(t * PI_F - PI_F / 2) + 1.0f) * 0.5f;
}

void soft_range_open(const uint8_t *r)
{
    soft_angle_open(false);
    g.kind = r[0] & 1;
    g.level = g.old_level = soft_range_level(r);
    g.scale_from = (float)(1 << g.level);
    g.change_t = 1.0f;
}

static float range_scale(void)
{
    float to = (float)(1 << g.level);
    return g.scale_from + (to - g.scale_from) * ease(g.change_t);
}

/* One level's models (FUN_08aa0404's matrices): the floor and rings scaled by 2^level,
 * the labels also moved -16.2 / -39.2 along x before the scale; `alpha` fades them. */
static void draw_range_models(int kind, int level, float alpha)
{
    float k = (float)(1 << level);
    uint8_t a = (uint8_t)(alpha * 255.0f);
    if (a == 0)
        return;
    for (int i = 0; i < 4; i++) {
        Gmo *m = model(k_range_models[kind][level][i]);
        if (!m)
            continue;
        uint32_t c = 0x00FFFFFFu;
        if (i == 0) {
            uint32_t gy = k_range_grey[level];
            c = gy | gy << 8 | gy << 16;
        }
        gmo_set_tint(m, c | (uint32_t)a << 24);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        ScePspFVector3 sc = {k, k, k};
        sceGumScale(&sc);
        if (i >= 2) {
            ScePspFVector3 t = {i == 2 ? -16.2f : -39.2f, 0, 0};
            sceGumTranslate(&t);
        }
        gmo_draw(m);
        gmo_set_tint(m, 0xFFFFFFFFu);
    }
}

/* FUN_08aa09b8: the range as a strip on the floor (y 0.2), yellow (FF00C0C0) at the
 * near side and red (FF0000C0) at the far (0x08c307a0), in metres: a fan every 2
 * degrees (x r sin a, z -r cos a), or a box clipped to the largest step's distance;
 * drawn added on (FUN_08a9d854). */
static void draw_range_area(const uint8_t *r)
{
    typedef struct {
        uint32_t color;
        float x, y, z;
    } V;
    const uint32_t c_near = 0xFF00C0C0u, c_far = 0xFF0000C0u;
    V *v = sceGuGetMemory(0x16C * (int)sizeof(V));
    if (!v)
        return;
    int n = 0;
    if (!(r[0] & 1)) {
        float far = (float)pgchip_range_distance(r[2]), near = (float)pgchip_range_distance(r[0] >> 1);
        int hi = r[3] * 2 + r[1], lo = r[3] * 2 - r[1];
        float nx = 0, nz = 0;
        for (int a = hi; a >= lo && n + 2 <= 0x16C; a -= 2) {
            int d = a < 0 ? a + 360 : a > 360 ? a - 360 : a;
            float t = (float)d * 0.017453292f;
            nx = near * sinf(t), nz = -(near * cosf(t));
            v[n++] = (V){c_near, nx, 0.2f, nz};
            v[n++] = (V){c_far, far * sinf(t), 0.2f, -(far * cosf(t))};
        }
        if (n == 2)
            v[n++] = (V){c_near, nx, 0.2f, nz};
    } else {
        int lim = pgchip_range_distance(0x6E);
        int x = pgchip_range_distance((int8_t)r[2]), y = pgchip_range_distance((int8_t)r[3]);
        int w = pgchip_range_distance(r[1]), d = pgchip_range_distance(r[0] >> 1);
        int x0 = SDL_max(x - w / 2, -lim), x1 = SDL_min(x + w / 2, lim);
        int z0 = SDL_max(-y - d / 2, -lim), z1 = SDL_min(-y + d / 2, lim);
        v[n++] = (V){c_near, (float)x1, 0.2f, (float)z1};
        v[n++] = (V){c_far, (float)x1, 0.2f, (float)z0};
        v[n++] = (V){c_near, (float)x0, 0.2f, (float)z1};
        v[n++] = (V){c_far, (float)x0, 0.2f, (float)z0};
    }
    if (n < 3)
        return;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(0, 2, 10, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF, n, NULL, v);
    sceGuBlendFunc(0, 2, 3, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuEnable(GU_TEXTURE_2D);
}

void soft_range_draw(const OkeDataBase *card, const uint8_t *r)
{
    int level = soft_range_level(r), kind = r[0] & 1;
    if (kind != g.kind) { /* a new shape: no change to show */
        g.kind = kind;
        g.level = g.old_level = level;
        g.scale_from = (float)(1 << level);
        g.change_t = 1.0f;
    } else if (level != g.level) { /* FUN_08a9dba0: start the change from where it is */
        g.scale_from = range_scale();
        g.old_level = g.level;
        g.level = level;
        g.change_t = 0.0f;
    }
    if (g.change_t < 1.0f)
        g.change_t += 1.0f / 60.0f / RANGE_CHANGE_S;
    float s = range_scale(), t = ease(g.change_t);
    begin_view();
    camera(g.pitch, g.yaw, -14.0f * s, 140.0f * s);
    OkeModel *oke = oke_view_model(card);
    if (oke) {
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumRotateY(PI_F);
        okemodel_draw(oke, 0);
    }
    sceGuDepthMask(1);
    draw_range_models(kind, g.level, g.old_level == g.level ? 1.0f : t);
    if (g.old_level != g.level && t < 1.0f)
        draw_range_models(kind, g.old_level, 1.0f - t);
    draw_range_area(r);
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
