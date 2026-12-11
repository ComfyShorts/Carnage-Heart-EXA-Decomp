/* See oke_view.h. The lighting and the hangar the game draws round the model aren't
 * ported; the model stands in front of the menu background. */
#include "oke_view.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "gu.h"
#include "mouse.h"
#include "oke_script.h"
#include "okemodel.h"
#include "paint_patterns.h"
#include "pad.h"

#define VIEW_DIST_TABLE 0x0047ABB0u /* 0x08c7ebb0: a float per body type */
#define SNAP_TABLE 0x0047A300u     /* 0x08c7e300: the snapshot camera, 0x30 a body */
#define CLOSE_UP_TABLE 0x00479770u  /* 0x08c7d770: 4 x (at x, at y, distance, two angles) a body */
#define VIEW_PITCH (-0.25f)         /* 0xbe800000 */
#define VIEW_YAW 0.45f              /* 0x3ee66666 */
/* FUN_088fb530's view in mode 1 (the mode OKE Configuration sets, FUN_088fcab8(.., 1,
 * 1)): x 0x14, y -0x14, 0x1E0 x 0x110. Mode 2's 0x5A / 0x186 (+0x18a78..) are only
 * used in the other modes. */
#define VIEW_X 0x14
#define VIEW_Y (-0x14)
#define VIEW_W 0x1E0
#define VIEW_H 0x110
#define VIEW_FOV 0.5235988f /* 0x3f05f92d */
/* The analog stick's turn (FUN_088fd20c mode 1): (stick - 0x80) x 0.0006 rad a frame
 * (+0x1ab60 = 0x3a1d4952), x on +0x18bf8 (round), y on +0x18bf4 (up and down); the
 * up-and-down angle is kept in -1.0207964 .. pi/2 (DAT_08bec878, 0x3fc90fdb), also
 * after adding the start's -0.25 (FUN_088fd7f0 mode 1), and round wraps at +-pi. */
#define VIEW_TURN 0.0006f
#define VIEW_PITCH_MIN (-1.0207964f)
#define VIEW_PITCH_MAX 1.5707964f
#define VIEW_PI 3.1415927f

static float float_word(uint32_t splat, float fallback)
{
    uint32_t w = gamedata_word(splat, 0);
    if (!w)
        return fallback;
    float f;
    memcpy(&f, &w, sizeof f);
    return f;
}

static float clampf(float x, float lo, float hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}

void oke_view_turn(OkeViewTurn *t, int lx, int ly)
{
    t->yaw += (float)(lx - 0x80) * VIEW_TURN;
    t->pitch = clampf(t->pitch + (float)(ly - 0x80) * VIEW_TURN, VIEW_PITCH_MIN, VIEW_PITCH_MAX);
    if (t->yaw < -VIEW_PI)
        t->yaw += 2.0f * VIEW_PI;
    else if (t->yaw > VIEW_PI)
        t->yaw -= 2.0f * VIEW_PI;
}

void oke_view_frame(int body, float height, const OkeViewTurn *turn, OkeViewFrame *v)
{
    memset(v, 0, sizeof *v);
    v->distance = body >= 0 && body < 37 ? float_word(VIEW_DIST_TABLE + 4u * (uint32_t)body, 23.6f) : 23.6f;
    v->at[1] = height * 0.5f;
    /* The eye: the distance back along the view, turned by the two angles plus the
     * stick's turn. */
    float pitch = clampf(VIEW_PITCH + (turn ? turn->pitch : 0.0f), VIEW_PITCH_MIN, VIEW_PITCH_MAX);
    float yaw = VIEW_YAW + (turn ? turn->yaw : 0.0f);
    float cp = cosf(pitch), sp = sinf(pitch);
    v->eye[0] = v->at[0] + v->distance * cp * sinf(yaw);
    v->eye[1] = v->at[1] - v->distance * sp;
    v->eye[2] = v->at[2] + v->distance * cp * cosf(yaw);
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
    OkeViewTurn turn; /* kept across cards, as +0x18bf4 / +0x18bf8 are */
} g_view = {NULL, -1, -1, 0, {0, 0}};

/* The port's mouse (not in the game; docs/mod-features/mouse-oke-view.md). */
#define VIEW_MOUSE_TURN 0.01f /* radians a pixel, as Snapshot's left drag */
static struct {
    int target;   /* the owner of the drag area's mouse target */
    bool on;      /* oke_view_mouse_cover blocks (between area and area_end) */
    bool held;    /* a drag was going on last frame */
    int x, y;     /* where the pointer was then */
} g_mouse;

void oke_view_mouse_turn(OkeViewTurn *t, int dx, int dy)
{
    t->yaw += (float)dx * VIEW_MOUSE_TURN;
    t->pitch = clampf(t->pitch + (float)dy * VIEW_MOUSE_TURN, VIEW_PITCH_MIN, VIEW_PITCH_MAX);
    while (t->yaw < -VIEW_PI)
        t->yaw += 2.0f * VIEW_PI;
    while (t->yaw > VIEW_PI)
        t->yaw -= 2.0f * VIEW_PI;
}

void oke_view_mouse_area(int x, int y, int w, int h)
{
    mouse_target_drag(&g_mouse.target, 0, x, y, w, h);
    g_mouse.on = true;
}

void oke_view_mouse_cover(int x, int y, int w, int h)
{
    if (g_mouse.on)
        mouse_block(x, y, w, h);
}

void oke_view_mouse_area_end(void)
{
    g_mouse.on = false;
}

static void mouse_input(void)
{
    int from, x, y;
    if (!mouse_dragging(&g_mouse.target, &from) || !mouse_pos(&x, &y)) {
        g_mouse.held = false;
        return;
    }
    if (g_mouse.held)
        oke_view_mouse_turn(&g_view.turn, x - g_mouse.x, y - g_mouse.y);
    g_mouse.held = true;
    g_mouse.x = x;
    g_mouse.y = y;
}

void oke_view_input(void)
{
    /* FUN_088fcaf4: only while a model is shown */
    if (!g_view.model)
        return;
    uint8_t lx, ly;
    pad_stick(&lx, &ly);
    oke_view_turn(&g_view.turn, lx, ly);
    mouse_input();
}

void oke_view_emblem_turn_from(int lx, int ly, float *yaw, float *pitch)
{
    /* (v * 100 - 0x3200) / 128, C's division (towards zero, as the sra sequence), then
     * as a double x 0.25 (0x083e31c0 + 0x08804000) / 100 (0x083e31c8 + ..) */
    int x = (lx * 100 - 0x3200) / 128, y = (ly * 100 - 0x3200) / 128;
    *yaw = (float)((double)x * 0.25 / 100.0);
    *pitch = (float)((double)y * 0.25 / 100.0);
}

void oke_view_emblem_turn(void)
{
    if (!g_view.model)
        return;
    uint8_t lx, ly;
    pad_stick(&lx, &ly);
    oke_view_emblem_turn_from(lx, ly, &g_view.turn.yaw, &g_view.turn.pitch); /* +0x18bf8 / +0x18bf4 */
}

void oke_view_emblem_turn_stick(int lx, int ly)
{
    if (g_view.model)
        oke_view_emblem_turn_from(lx, ly, &g_view.turn.yaw, &g_view.turn.pitch);
}

void oke_view_reset_turn(void)
{
    g_view.turn.pitch = g_view.turn.yaw = 0.0f;
}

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

/* FUN_0885c184 (CHardDesignMngr, when the card's weapons change): the card's five
 * weapons (hardware +0x258) onto the model's mounts. The body's file defaults went on
 * at load (FUN_0885b794); an empty slot keeps what its mount showed. */
static void put_weapons(OkeModel *model, const OkeDataBase *card)
{
    int w[OKEMODEL_WEAPON_SLOTS];
    for (int i = 0; i < OKEMODEL_WEAPON_SLOTS; i++)
        w[i] = hw_word(card, 0x258 + 4 * i);
    okemodel_set_weapons(model, w);
}

/* Loads card's model when the body or paint changed, and gives the paint the card's
 * colours and emblem. False when there's nothing to draw. */
static bool prepare(const OkeDataBase *card)
{
    if (!card || !card->header[0])
        return false;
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
        return false;
    /* CHardDesignOke (FUN_088fb12c -> FUN_0885c07c -> FUN_0885b938): the card's main and
     * accent colours (hardware +0x248 / +0x24C) recolour the paint's marked palette
     * entries (COkeObject::UpdatePaintColor); unpainted, those are the files'
     * placeholder red. Only redone when the colours change (the Colour editor). */
    /* port: a borrowed Paint Pattern (docs/mod-features/all-paint-patterns.md), baked in
     * the background the first time */
    paint_wear(g_view.model, paint_source(card), false);
    okemodel_set_paint_colors(g_view.model, (uint32_t)hw_word(card, 0x248), (uint32_t)hw_word(card, 0x24c));
    /* The card's emblem (hardware +0, palette +0x200) into the paint's EMBLEM01 and the
     * slots of +0x254 (FUN_0885b938 -> FUN_0885b478 -> FUN_08a6b050); without it the
     * placeholder emblem (a black triangle) shows on every slot. */
    uint32_t emblem_pal[16];
    memcpy(emblem_pal, card->hardware + 0x200, sizeof emblem_pal);
    okemodel_set_emblem(g_view.model, card->hardware, emblem_pal, (uint32_t)hw_word(card, 0x254));
    /* The polish (+0x250): the paint's specular (FUN_08859da8 -> COkeObject). */
    okemodel_set_polish(g_view.model, hw_word(card, 0x250));
    put_weapons(g_view.model, card);
    return true;
}

static void draw_model(const OkeViewFrame *v, bool scissor, OkeModel *model);

static void draw_frame(const OkeViewFrame *v, bool scissor)
{
    draw_model(v, scissor, g_view.model);
}

/* The viewer's light (the scene's CLight, FUN_08b17cf4 / FUN_08b17bd4: directional,
 * diffuse and specular, ambient black, diffuse and specular white), placed each frame
 * by FUN_088fd7f0 at the eye minus the look-at (+0xa4c0, read from the machine code:
 * the eye there is the turned translation row), so it shines from the camera. The
 * global ambient is white (CEntryLightUser, FUN_08b18280 / FUN_08b20770), which with
 * the paint materials' white ambient leaves the lit colour at full: only the specular
 * (the polish) shows, added after the texture (the GMO runtime's LMODE 1). */
static void lights_on(const OkeViewFrame *v)
{
    ScePspFVector3 dir = {v->eye[0] - v->at[0], v->eye[1] - v->at[1], v->eye[2] - v->at[2]};
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_LIGHT0);
    sceGuDisable(GU_LIGHT1);
    sceGuDisable(GU_LIGHT2);
    sceGuDisable(GU_LIGHT3);
    sceGuAmbient(0xFFFFFFFF);
    sceGuColorMaterial(0);
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &dir);
    sceGuLightColor(0, GU_AMBIENT, 0xFF000000u);
    sceGuLightColor(0, GU_DIFFUSE, 0xFFFFFFFFu);
    sceGuLightColor(0, GU_SPECULAR, 0xFFFFFFFFu);
}

static void lights_off(void)
{
    sceGuDisable(GU_LIGHT0);
    sceGuDisable(GU_LIGHTING);
    sceGuLightMode(0);
}

static void draw_model(const OkeViewFrame *v, bool scissor, OkeModel *model)
{
    /* The view's centre on screen, from the GE's 2048 offset (the screen's centre). */
    sceGuViewport(2048 - 240 + v->x + v->w / 2, 2048 - 136 + v->y + v->h / 2, v->w, v->h);
    if (scissor) {
        sceGuEnable(GU_SCISSOR_TEST);
        sceGuScissor(v->x, v->y, v->w, v->h);
    }
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(v->fovy_deg, v->aspect, 1.0f, 1000.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = {v->eye[0], v->eye[1], v->eye[2]}, at = {v->at[0], v->at[1], v->at[2]}, up = {0, 1, 0};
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
    lights_on(v);
    okemodel_draw(model, 0);
    lights_off();
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    if (scissor) {
        sceGuScissor(0, 0, 480, 272);
        sceGuDisable(GU_SCISSOR_TEST);
    }
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}

OkeModel *oke_view_model(const OkeDataBase *card)
{
    return prepare(card) ? g_view.model : NULL;
}

void oke_view_draw(const OkeDataBase *card)
{
    if (!prepare(card))
        return;
    OkeViewFrame v;
    oke_view_frame(g_view.body, g_view.height, &g_view.turn, &v);
    draw_frame(&v, false);
}

/* ---- the close-ups (FUN_088fde78 modes 0 and 1 with +0x18ac8 set) ---- */

static struct {
    int body, preset;
    float from[5], to[5];
    uint64_t start;
} g_close = {-1, -1, {0}, {0}, 0};

static float wrap_pi(float a)
{
    while (a > VIEW_PI)
        a -= 2.0f * VIEW_PI;
    while (a < -VIEW_PI)
        a += 2.0f * VIEW_PI;
    return a;
}

static void close_now(float out[5])
{
    float t = g_close.start ? (float)(SDL_GetTicks() - g_close.start) / (1000.0f / 6.0f) : 1.0f;
    if (t > 1.0f)
        t = 1.0f;
    for (int i = 0; i < 5; i++)
        out[i] = g_close.from[i] + (g_close.to[i] - g_close.from[i]) * t;
}

void oke_view_close_up(const OkeDataBase *card, int preset, bool snap)
{
    if (!card || !card->header[0])
        return;
    int body = hw_word(card, 0x240);
    if (body < 0 || body >= 37 || preset < 0 || preset > 3)
        return;
    if (body == g_close.body && preset == g_close.preset && !snap)
        return;
    float to[5];
    for (int i = 0; i < 5; i++)
        to[i] = float_word(CLOSE_UP_TABLE + 0x50u * (uint32_t)body + 0x14u * (uint32_t)preset + 4u * (uint32_t)i, 0.0f);
    if (snap || g_close.body != body) {
        memcpy(g_close.from, to, sizeof to);
        g_close.start = 0;
    } else {
        close_now(g_close.from);
        /* the angles turn the short way round (FUN_088fde78 mode 1) */
        to[3] = g_close.from[3] + wrap_pi(to[3] - g_close.from[3]);
        to[4] = g_close.from[4] + wrap_pi(to[4] - g_close.from[4]);
        g_close.start = SDL_GetTicks();
    }
    memcpy(g_close.to, to, sizeof to);
    g_close.body = body;
    g_close.preset = preset;
}

void oke_view_draw_close_up(const OkeDataBase *card, int x, int y, int w, int h)
{
    if (!prepare(card) || g_close.body != g_view.body)
        return;
    float c[5];
    close_now(c);
    OkeViewFrame v;
    memset(&v, 0, sizeof v);
    v.at[0] = c[0];
    v.at[1] = c[1];
    v.distance = c[2];
    float pitch = clampf(c[3] + g_view.turn.pitch, VIEW_PITCH_MIN, VIEW_PITCH_MAX);
    float yaw = c[4] + g_view.turn.yaw;
    float cp = cosf(pitch), sp = sinf(pitch);
    v.eye[0] = v.at[0] + v.distance * cp * sinf(yaw);
    v.eye[1] = v.at[1] - v.distance * sp;
    v.eye[2] = v.at[2] + v.distance * cp * cosf(yaw);
    v.fovy_deg = VIEW_FOV * 180.0f / 3.14159265f;
    v.x = x;
    v.y = y;
    v.w = w;
    v.h = h;
    v.aspect = (float)w / (float)h;
    draw_frame(&v, true);
}

/* The snapshot's own copy of the card's model: the screen may draw another card's model
 * (and recolour the shared one) in the same packet, and the packet runs after the whole
 * frame is built. Kept until oke_view_snapshot_release, once the packet has run. */
static OkeModel *g_snap_model;

void oke_view_snapshot_release(void)
{
    okemodel_free(g_snap_model);
    g_snap_model = NULL;
}

bool oke_view_draw_snapshot(const OkeDataBase *card, int x, int y, int w, int h)
{
    if (!card || !card->header[0])
        return false;
    int body = hw_word(card, 0x240), paint = hw_word(card, 0x244);
    if (body < 0 || body >= 37)
        return false;
    oke_view_snapshot_release();
    g_snap_model = okemodel_load(body, paint);
    if (!g_snap_model)
        return false;
    paint_wear(g_snap_model, paint_source(card), false); /* port: a borrowed pattern */
    okemodel_set_paint_colors(g_snap_model, (uint32_t)hw_word(card, 0x248), (uint32_t)hw_word(card, 0x24c));
    uint32_t emblem_pal[16];
    memcpy(emblem_pal, card->hardware + 0x200, sizeof emblem_pal);
    okemodel_set_emblem(g_snap_model, card->hardware, emblem_pal, (uint32_t)hw_word(card, 0x254));
    okemodel_set_polish(g_snap_model, hw_word(card, 0x250));
    put_weapons(g_snap_model, card);
    /* FUN_08a77758 -> FUN_088fde78(viewer, 3, 0): the "snapshot" camera, framed by the
     * card's own Snapshot settings (+0x1EA0, oke_snapcam_frame). */
    uint32_t row = SNAP_TABLE + 0x30u * (uint32_t)body;
    int bone = (int16_t)(gamedata_word(row, 0) & 0xFFFF);
    float at[3] = {0, 0, 0};
    okemodel_bone_position(g_snap_model, 0, bone, at);
    OkeSnapCam cam;
    oke_snapcam_from_card(card, &cam);
    OkeViewFrame v;
    oke_snapcam_frame(body, at, &cam, &v);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuScissor(x, y, w, h);
    draw_model(&v, false, g_snap_model);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    return true;
}

/* ---- Snapshot ---- */

#define SNAP_BACK_COLORS 0x00486A00u /* 0x08c8aa00: 8 greys (FUN_08a7740c) */
#define SNAP_TURN 0.0003f            /* 0x399d4952, +0x1ab60 in FUN_088fde78 mode 3 */
#define SNAP_MOVE_STEP 0.1f          /* 0x3dcccccd */
#define SNAP_ZOOM_STEP 0.2f
#define SNAP_ZOOM_MIN (-5.0f)
#define SNAP_ZOOM_MAX 50.0f
#define SNAP_MOVE_MAX 5.0f

static float card_float(const OkeDataBase *card, int i)
{
    float f;
    memcpy(&f, &card->color_block[i], sizeof f);
    return isfinite(f) ? f : 0.0f;
}

void oke_snapcam_from_card(const OkeDataBase *card, OkeSnapCam *c)
{
    memset(c, 0, sizeof *c);
    c->back = 1;
    if (!card)
        return;
    c->pitch = card_float(card, 0);
    c->yaw = card_float(card, 1);
    c->zoom = card_float(card, 2);
    for (int i = 0; i < 3; i++)
        c->move[i] = card_float(card, 3 + i);
    c->back = card->color_block[6];
}

void oke_snapcam_to_card(const OkeSnapCam *c, OkeDataBase *card)
{
    float f[6] = {c->pitch, c->yaw, c->zoom, c->move[0], c->move[1], c->move[2]};
    for (int i = 0; i < 6; i++)
        memcpy(&card->color_block[i], &f[i], sizeof f[i]);
    card->color_block[6] = c->back;
}

void oke_snapcam_reset(OkeSnapCam *c)
{
    memset(c, 0, sizeof *c);
    c->back = 1;
}

void oke_snapcam_next_back(OkeSnapCam *c)
{
    c->back = c->back + 1 > 7 ? 0 : c->back + 1;
}

uint32_t oke_snapcam_back_color(int back)
{
    if (back < 0 || back >= 8)
        return 0xFF3F3F3Fu;
    uint32_t w = gamedata_word(SNAP_BACK_COLORS + 4u * (uint32_t)back, 0);
    return w ? w : 0xFF3F3F3Fu;
}

/* The view's rotation in the port's convention (eye = look-at + d (cos p sin y, -sin p,
 * cos p cos y), see oke_view_frame): camera x (right on screen) is (cos y, 0, -sin y),
 * camera y (up on screen) is (sin p sin y, cos p, sin p cos y). FUN_088bd2a4 turns the
 * move by the unclamped angles (+0x18b00 + +0x18bf4, +0x18b04 + +0x18bf8). Which way
 * the game's dropped VFPU code turns it isn't checked. */
void oke_snapcam_move_axes(const OkeSnapCam *c, float dx, float dy, float out[3])
{
    float p = VIEW_PITCH + c->pitch, y = VIEW_YAW + c->yaw;
    float sp = sinf(p), cp = cosf(p), sy = sinf(y), cy = cosf(y);
    out[0] = dx * cy + dy * sp * sy;
    out[1] = dy * cp;
    out[2] = -dx * sy + dy * sp * cy;
}

void oke_snapcam_input(OkeSnapCam *c, int lx, int ly, uint32_t held)
{
    /* the viewer's stick (FUN_088fd20c mode 1) at the snapshot speed */
    c->yaw += (float)(lx - 0x80) * SNAP_TURN;
    c->pitch = clampf(c->pitch + (float)(ly - 0x80) * SNAP_TURN, VIEW_PITCH_MIN, VIEW_PITCH_MAX);
    if (c->yaw < -VIEW_PI)
        c->yaw += 2.0f * VIEW_PI;
    else if (c->yaw > VIEW_PI)
        c->yaw -= 2.0f * VIEW_PI;
    /* FUN_088bf2f8: up 0x10 / down 0x40 on camera y, right 0x20 / left 0x80 on x; up
     * wins over down and left over right */
    float dy = 0.0f, dx = 0.0f;
    if (held & 0x10)
        dy = SNAP_MOVE_STEP;
    else if (held & 0x40)
        dy = -SNAP_MOVE_STEP;
    if (held & 0x80)
        dx = -SNAP_MOVE_STEP;
    else if (held & 0x20)
        dx = SNAP_MOVE_STEP;
    /* Up / down and left / right are two calls of FUN_088bd2a4 on one matrix whose
     * translation row holds the step: the second call (left / right) still carries the
     * first one's y, so up + right moves up twice as far. Kept as the game does it. */
    if (dy != 0.0f || dx != 0.0f) {
        float step[3];
        if (dy != 0.0f) {
            oke_snapcam_move_axes(c, 0.0f, dy, step);
            for (int i = 0; i < 3; i++)
                c->move[i] += step[i];
        }
        if (dx != 0.0f) {
            oke_snapcam_move_axes(c, dx, dy, step);
            for (int i = 0; i < 3; i++)
                c->move[i] += step[i];
        }
    }
    /* L 0x100 zooms in, R 0x200 out */
    if (held & 0x100)
        c->zoom -= SNAP_ZOOM_STEP;
    else if (held & 0x200)
        c->zoom += SNAP_ZOOM_STEP;
    c->zoom = clampf(c->zoom, SNAP_ZOOM_MIN, SNAP_ZOOM_MAX);
    for (int i = 0; i < 3; i++)
        c->move[i] = clampf(c->move[i], -SNAP_MOVE_MAX, SNAP_MOVE_MAX);
}

/* The port's mouse (not in the game; docs/mod-features/mouse-menus.md): a left drag
 * turns, a right drag moves, the wheel zooms, kept in the same limits as the keys. */
#define SNAP_MOUSE_TURN 0.01f  /* radians a pixel */
#define SNAP_MOUSE_MOVE 0.05f  /* a pixel */
#define SNAP_MOUSE_ZOOM 1.0f   /* a notch: five frames of L / R */
void oke_snapcam_mouse(OkeSnapCam *c, int turn_dx, int turn_dy, int move_dx, int move_dy, int wheel)
{
    c->yaw += (float)turn_dx * SNAP_MOUSE_TURN;
    c->pitch = clampf(c->pitch + (float)turn_dy * SNAP_MOUSE_TURN, VIEW_PITCH_MIN, VIEW_PITCH_MAX);
    if (c->yaw < -VIEW_PI)
        c->yaw += 2.0f * VIEW_PI;
    else if (c->yaw > VIEW_PI)
        c->yaw -= 2.0f * VIEW_PI;
    if (move_dx || move_dy) {
        float step[3];
        /* the picture follows the pointer: dragging right moves the view left */
        oke_snapcam_move_axes(c, -(float)move_dx * SNAP_MOUSE_MOVE, (float)move_dy * SNAP_MOUSE_MOVE, step);
        for (int i = 0; i < 3; i++)
            c->move[i] = clampf(c->move[i] + step[i], -SNAP_MOVE_MAX, SNAP_MOVE_MAX);
    }
    c->zoom = clampf(c->zoom - (float)wheel * SNAP_MOUSE_ZOOM, SNAP_ZOOM_MIN, SNAP_ZOOM_MAX); /* up: in */
}

void oke_snapcam_frame(int body, const float bone_at[3], const OkeSnapCam *c, OkeViewFrame *v)
{
    memset(v, 0, sizeof *v);
    if (body < 0 || body >= 37)
        body = 0;
    uint32_t row = SNAP_TABLE + 0x30u * (uint32_t)body;
    /* FUN_088fde78 mode 3: the bone plus the row's offset (+0x10..), half the row's
     * distance (+0x20), the overall view's angles (-0.25, 0.45). FUN_088fd7f0 adds the
     * zoom to the distance and the move to both the eye and the look-at. */
    for (int i = 0; i < 3; i++)
        v->at[i] = bone_at[i] + float_word(row + 0x10u + 4u * (uint32_t)i, 0.0f);
    v->distance = float_word(row + 0x20u, 47.2f) * 0.5f + c->zoom;
    float pitch = clampf(VIEW_PITCH + c->pitch, VIEW_PITCH_MIN, VIEW_PITCH_MAX), yaw = VIEW_YAW + c->yaw;
    float cp = cosf(pitch), sp = sinf(pitch);
    v->eye[0] = v->at[0] + v->distance * cp * sinf(yaw);
    v->eye[1] = v->at[1] - v->distance * sp;
    v->eye[2] = v->at[2] + v->distance * cp * cosf(yaw);
    for (int i = 0; i < 3; i++) {
        v->eye[i] += c->move[i];
        v->at[i] += c->move[i];
    }
    v->fovy_deg = VIEW_FOV * 180.0f / 3.14159265f;
    /* The viewer stays in mode 1 (+0x18ac8), so FUN_088fb530 draws through mode 1's
     * view, not the 0, 0, 0x1E0, 0x110 that mode 3 writes to +0x18a78. */
    v->x = VIEW_X;
    v->y = VIEW_Y;
    v->w = VIEW_W;
    v->h = VIEW_H;
    v->aspect = (float)VIEW_W / (float)VIEW_H;
}

void oke_view_draw_snapshot_live(const OkeDataBase *card, const OkeSnapCam *c)
{
    if (!prepare(card))
        return;
    int bone = (int16_t)(gamedata_word(SNAP_TABLE + 0x30u * (uint32_t)g_view.body, 0) & 0xFFFF);
    float at[3] = {0, 0, 0};
    okemodel_bone_position(g_view.model, 0, bone, at);
    OkeViewFrame v;
    oke_snapcam_frame(g_view.body, at, c, &v);
    draw_frame(&v, false);
}
