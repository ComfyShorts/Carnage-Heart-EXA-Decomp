/* See battle.h and docs/battle.md. */
#include "battle.h"
#include "battle_sim.h"
#include "battle_menu.h"
#include "savedata.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "gmo.h"
#include "heap.h"
#include "okemodel.h"
#include "packfile.h"
#include "pad.h"
#include "music.h"
#include "sound.h"
#include "pgchip.h"
#include "picture.h"
#include "psp_imports.h"
#include "psp_shim.h"
#include "render.h"
#include "terrain.h"

#define DEG (3.14159265f / 180.0f)

/* ---- the records ---- */

static Pack g_pack;
static bool g_pack_open;

static bool open_pack(void)
{
    if (!g_pack_open) {
        if (pack_open(&g_pack, "disc0:/PSP_GAME/USRDIR") < 0) {
            SDL_Log("[battle] can't open the pack index");
            return false;
        }
        g_pack_open = true;
    }
    return true;
}

static bool load_record(const char *path, OkeDataBase *out)
{
    const PackEntry *e = pack_find(&g_pack, path);
    if (!e || pack_read(&g_pack, e, out, sizeof *out) != (long)sizeof *out) {
        SDL_Log("[battle] can't read %s", path);
        return false;
    }
    return true;
}

static Battle g_b;

/* The 3D scene: the field and a body per OKE (see docs/battle.md). */
#define OKE_HW_BODY 0x240   /* s32 in the hardware block: body type (COkeFile id) */
#define OKE_HW_PAINT 0x244  /* s32: paint scheme 0-3 (assumed from the presets) */
static struct {
    int map;    /* the loaded land/mapNN, -1 none */
    Terrain *land;
    Gmo *sky;
    Gmo *distant[3]; /* the map's surroundings (a stadium, distant hills) */
    OkeModel *body[MAX_OKES];
    float top[MAX_OKES]; /* the body's height (its highest hit box), for the marker */
    float cam_eye[3], cam_at[3], cam_target[3], cam_yaw;
    bool cam_valid;
} g_scene;

static int hw_word(const OkeDataBase *rec, int off)
{
    int32_t v;
    memcpy(&v, rec->hardware + off, sizeof v);
    return v;
}

#define SKY_TABLE 0x00476598u /* 25 pointers, 0x08c7a598 */
#define DISTANT_TABLE 0x00476D58u /* 25 x 3 pointers, 0x08c7ad58 */
#define SKY_MAPS 25

const char *battle_sky_path(int map)
{
    if (map < 0 || map >= SKY_MAPS)
        return NULL;
    if (gamedata_available()) {
        uint32_t p = gamedata_word(SKY_TABLE + 4u * (uint32_t)map, 0);
        return p ? gamedata_string(p) : NULL;
    }
    static const unsigned char k_own[SKY_MAPS] = {1, 1, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0,
                                                  0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0};
    static char path[32];
    int m = map == 17 || map == 23 ? 16 : map;
    if (!k_own[m])
        return NULL;
    snprintf(path, sizeof path, "land/map%02d/map%02d_sky.gmo", m, m);
    return path;
}

static void scene_load(void)
{
    int map = battle_menu_setup()->map;
    if (!g_scene.land || g_scene.map != map) {
        terrain_free(g_scene.land);
        gmo_free(g_scene.sky);
        g_scene.land = terrain_load(map);
        const char *sky = battle_sky_path(map); /* the game's table: not every map has one */
        g_scene.sky = sky ? gmo_load(sky) : NULL;
        /* FUN_088c37fc loads the map's three distant models from FUN_088c3c68's table
         * (0x08c7ad58: 12 bytes a map, an empty slot is 0). */
        for (int k = 0; k < 3; k++) {
            gmo_free(g_scene.distant[k]);
            g_scene.distant[k] = NULL;
            uint32_t p = map >= 0 && map < SKY_MAPS ? gamedata_word(DISTANT_TABLE + 12u * (uint32_t)map + 4u * (uint32_t)k, 0) : 0;
            const char *path = p ? gamedata_string(p >= 0x08804000u ? p - 0x08804000u : p) : NULL;
            if (path)
                g_scene.distant[k] = gmo_load(path);
        }
        g_scene.map = map;
    }
    for (int i = 0; i < MAX_OKES; i++) {
        okemodel_free(g_scene.body[i]);
        g_scene.body[i] = NULL;
        if (i < g_b.count) {
            const OkeDataBase *rec = &g_b.oke[i].rec;
            g_scene.body[i] = okemodel_load(hw_word(rec, OKE_HW_BODY), hw_word(rec, OKE_HW_PAINT));
        }
    }
    for (int i = 0; i < g_b.count; i++)
        g_scene.top[i] = oke_body_height(g_b.oke[i].motion.s);
    g_scene.cam_valid = false;
}

/* ---- screens ---- */

typedef enum { SCR_MENU, SCR_BATTLE, SCR_RESULT } Screen;

static struct {
    Screen screen;
    float t;          /* seconds in this screen */
    int fileset;
    bool node_added;
    bool exit_request;
    int watch;        /* the OKE the camera and the HUD follow (Battle.oke index) */
    const char *label[MAX_OKES];
    bool direct;      /* --mission: straight into one battle */
} g;

/* CBattleScene +0xd4b70 (set in FUN_08868e24, run down in FUN_08864c64): the fight
 * starts 1.2 s after the battle screen opens (FUN_0885fc94). */
#define START_BANNER 1.2f

static void enter(Screen s)
{
    g.screen = s;
    g.t = 0.0f;
}

static int battle_team_count(int side)
{
    int n = 0;
    for (int i = 0; i < g_b.count; i++)
        n += g_b.oke[i].side == side;
    return n;
}

/* From the choices made on the Battle Mode screens (battle_menu.c). */
static void battle_sound(void *user, int se, float x, float y);

static void build_hints(const Oke *o);

static bool start_battle(void)
{
    uint64_t perf_t0 = PERF_BEGIN();
    const BattleSetup *set = battle_menu_setup();
    memset(&g_b, 0, sizeof g_b);
    for (int side = 0; side < 2; side++)
        for (int m = 0; m < set->count[side] && m < SETUP_TEAM_MAX; m++) {
            const BattleOke *bo = &set->oke[side][m];
            Oke *o = &g_b.oke[g_b.count];
            const OkeDataBase *card = savedata_card(bo->card);
            if (card) /* a saved OKE card */
                o->rec = *card;
            else if (!open_pack() || !load_record(bo->path, &o->rec))
                return false;
            o->side = side;
            o->member = m;
            o->spot = bo->spot;
            g.label[g_b.count++] = bo->label;
        }
    if (battle_team_count(0) == 0 || battle_team_count(1) == 0)
        return false;
    g_b.time_limit = set->time_limit;
    g_b.map_size = set->map_size;
    g_b.gravity = terrain_gravity(set->map, 0.0f);
    SDL_Log("[battle] map %02d gravity %.1f (CStageSetup)", set->map, g_b.gravity > 0.0f ? g_b.gravity : 117.6f);
    const BattleOke *lead = &set->oke[1][0];
    uint32_t seed = 0x12345678u;
    for (const char *c = lead->path[0] ? lead->path : lead->label; *c; c++)
        seed = seed * 31u + (uint8_t)*c;
    g_b.sound = battle_sound;
    battle_sim_start(&g_b, seed ^ (uint32_t)set->map);
    /* the battle bank (FUN_08b26998(.., 1, "sound/se/seset_01bat.phd", ".pbd")) */
    sound_bank_open(SE_BANK_BATTLE);
    /* FUN_088754d8: a battle that names its own track plays it (FUN_08b34e88);
     * Battle Mode's don't, so the battle list (FUN_0888dfb0) */
    music_battle();
    g.watch = 0; /* your leader, or the OKE you control */
    for (int i = 0; i < g_b.count; i++)
        if (g_b.oke[i].manual && g_b.oke[i].side == 0) {
            g.watch = i;
            break;
        }
    build_hints(&g_b.oke[g.watch]);
    uint64_t perf_t1 = PERF_BEGIN();
    scene_load();
    if (perf_t0)
        SDL_Log("[perf] battle loaded in %.1f ms (field and models %.1f ms)",
                (double)(psp_perf_now() - perf_t0) / 1e6, (double)(psp_perf_now() - perf_t1) / 1e6);
    SDL_Log("[battle] %s (%d) vs %s (%d) on map %02d, %.0f s", set->team_label[0], set->count[0],
            set->team_label[1], set->count[1], set->map, set->time_limit);
    return true;
}

/* ---- drawing helpers ---- */

typedef struct ColorVertex {
    uint32_t color;
    int16_t x, y, z, pad;
} ColorVertex;

static void fill_rect(int x, int y, int w, int h, uint32_t abgr)
{
    ColorVertex *v = sceGuGetMemory(2 * (int)sizeof *v);
    if (!v)
        return;
    v[0] = (ColorVertex){abgr, (int16_t)x, (int16_t)y, 0, 0};
    v[1] = (ColorVertex){abgr, (int16_t)(x + w), (int16_t)(y + h), 0, 0};
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, v);
}

static void text(const char *s, int x, int y, uint32_t color)
{
    TextStyle st = text_style(0, 6, 14, 14, 0, 4, color, 0);
    text_draw(s, &st, x, y, 0, NULL, NULL);
}

static void text_right(const char *s, int rx, int y, uint32_t color)
{
    TextStyle st = text_style(0, 6, 14, 14, 0, 4, color, 0);
    int w, h;
    text_measure(s, &st, &w, &h);
    text_draw(s, &st, rx - w, y, 0, NULL, NULL);
}

static void text_centered(const char *s, int cx, int y, uint32_t color)
{
    TextStyle st = text_style(0, 6, 14, 14, 0, 4, color, 0);
    int w, h;
    text_measure(s, &st, &w, &h);
    text_draw(s, &st, cx - w / 2, y, 0, NULL, NULL);
}

static Picture *pic(const char *name)
{
    return picture_load(name); /* cached after the first load */
}

/* ---- the battle screen ---- */

/* The simulation's 800x800 field maps onto the terrain's extent; its heading 0 is
 * "up" (-z) and turns clockwise seen from above. */
static void world_pos(float sx, float sy, float out[3])
{
    float e[4] = {-360, -360, 720, 720};
    if (g_scene.land)
        terrain_extent(g_scene.land, e);
    out[0] = e[0] + sx / FIELD * e[2];
    out[2] = e[1] + sy / FIELD * e[3];
    out[1] = g_scene.land ? terrain_height(g_scene.land, out[0], out[2]) : 0.0f;
}

/* A bone with boxes or a weapon mount has armour at the start; at 0 it's off. */
static bool part_had_armour(const Oke *o, int bone)
{
    const OkeScripts *s = o->motion.s;
    for (int i = 0; i < s->n_boxes; i++)
        if (s->box[i].bone == bone)
            return true;
    for (int i = 0; i < OKE_MOUNTS; i++)
        if (s->mount_bone[i] == bone)
            return true;
    return false;
}

static void draw_oke3d(int i)
{
    const Oke *o = &g_b.oke[i];
    float p[3];
    world_pos(o->x, o->y, p);
    p[1] += o->motion.h; /* a leap (0x20e): height over the ground */
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = {p[0], p[1], p[2]};
    sceGumTranslate(&t);
    sceGumRotateY(3.14159265f - o->heading * DEG);
    if (o->hp <= 0) /* stand-in for the wreck: knocked over */
        sceGumRotateZ(1.4f);
    else if (o->down_left > 0.0f) /* stand-in for the knock-down ragdoll */
        sceGumRotateX(-1.2f);
    uint32_t broken = 0;
    for (int b = 0; b < OKE_BONES && b < 32; b++)
        if (o->motion.s && b < o->motion.s->n_bones && o->part_hp[b] <= 0 && part_had_armour(o, b))
            broken |= 1u << b;
    if (o->motion.skel_ok) /* the pose blend (COkeMotion::Animate) */
        okemodel_draw_skel(g_scene.body[i], o->motion.cur.root, (const float (*)[4])o->motion.cur.q, OKE_BONES,
                           broken);
    else
        okemodel_draw_hiding(g_scene.body[i], o->motion.pose, broken);
}

/* CBattleSceneCamera's pursue view. InitViewPursue (FUN_0886fc..) reads the body's
 * row of 0x08c79118 (16 bytes by body id): +0 the look-at height over bone 0 (+0x140),
 * +8 the distance (+0x144); +0xc is where the body starts fading as the camera comes
 * near (FUN_08863888), not a height. The update (FUN_0886ffe8) eases the look-at
 * point and the view's angles towards the body at 12 per second and orbits at the
 * distance. The elevation angle and the lock-on pan aren't read: 10 degrees down is
 * a stand-in, as are the collision with the field and the pad-driven modes. */
#define CAMERA_TABLE 0x00475118u
#define CAMERA_PITCH (10.0f * DEG)

static float ed_float(uint32_t addr, float fallback);

static void update_camera(float dt)
{
    const Oke *o = &g_b.oke[g.watch];
    float p[3];
    world_pos(o->x, o->y, p);
    int body = hw_word(&o->rec, OKE_HW_BODY);
    uint32_t e = CAMERA_TABLE + 16u * (uint32_t)(body >= 0 && body <= 0x24 ? body : 0);
    float look = ed_float(e, 2.0f), dist = ed_float(e + 8, 12.0f);
    if (dist <= 0.0f)
        dist = 12.0f;
    float root = 0.0f, b0[3];
    if (o->motion.skel_ok && oke_skel_bone(o->motion.s, &o->motion.cur, 0, b0))
        root = b0[1];
    float at[3] = {p[0], p[1] + root + look, p[2]};
    float yaw = o->heading * DEG;
    float k = g_scene.cam_valid ? fminf(1.0f, dt * 12.0f) : 1.0f;
    if (!g_scene.cam_valid) {
        g_scene.cam_yaw = yaw;
        memcpy(g_scene.cam_target, at, sizeof at);
    }
    float dy = yaw - g_scene.cam_yaw;
    while (dy > 3.14159265f)
        dy -= 6.2831853f;
    while (dy < -3.14159265f)
        dy += 6.2831853f;
    g_scene.cam_yaw += dy * k;
    for (int i = 0; i < 3; i++)
        g_scene.cam_target[i] += (at[i] - g_scene.cam_target[i]) * k;
    float fx = sinf(g_scene.cam_yaw), fz = -cosf(g_scene.cam_yaw);
    float back = dist * cosf(CAMERA_PITCH), up = dist * sinf(CAMERA_PITCH);
    float eye[3] = {g_scene.cam_target[0] - fx * back, g_scene.cam_target[1] + up, g_scene.cam_target[2] - fz * back};
    if (g_scene.land) {
        float ground = terrain_height(g_scene.land, eye[0], eye[2]) + 1.0f;
        if (eye[1] < ground)
            eye[1] = ground;
    }
    memcpy(g_scene.cam_eye, eye, sizeof eye);
    memcpy(g_scene.cam_at, g_scene.cam_target, sizeof eye);
    g_scene.cam_valid = true;
    sound_set_listener(g_scene.cam_eye, g_scene.cam_at);
}

/* The sim's sound events, placed at the field point (FUN_08b36cac). */
static void battle_sound(void *user, int se, float x, float y)
{
    (void)user;
    float p[3];
    world_pos(x, y, p);
    sound_se_3d(se, 1.0f, p);
}

typedef struct ShotVertex {
    uint32_t color;
    float x, y, z;
} ShotVertex;

static void draw_shots3d(void)
{
    ShotVertex *v = sceGuGetMemory(sizeof(ShotVertex) * MAX_SHOTS * 2);
    int n = 0;
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot *s = &g_b.shots[i];
        if (!s->live)
            continue;
        float a[3], b[3];
        world_pos(s->x, s->y, a);
        world_pos(s->x - s->vx * 0.05f, s->y - s->vy * 0.05f, b);
        uint32_t c = s->owner ? 0xFF4080FF : 0xFFFFC040; /* by side */
        v[n++] = (ShotVertex){c, a[0], a[1] + 4.0f, a[2]};
        v[n++] = (ShotVertex){c, b[0], b[1] + 4.0f, b[2]};
    }
    if (!n)
        return;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF, n, NULL, v);
}

/* Stand-ins for the effect library's sparks and explosions (FUN_08b0fe5c effects
 * 0x12 part burst and 0x2d blast; the melee hit's spark): a camera-facing disc that
 * grows and fades, drawn additively. */
static void draw_fx3d(void)
{
    float right[3] = {g_scene.cam_at[2] - g_scene.cam_eye[2], 0.0f, -(g_scene.cam_at[0] - g_scene.cam_eye[0])};
    float rl = hypotf(right[0], right[2]);
    if (rl < 1e-4f)
        return;
    right[0] /= rl;
    right[2] /= rl;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(0, 2, 10, 0xFFFFFFFF, 0xFFFFFFFF); /* additive */
    sceGuDepthMask(1);
    for (int i = 0; i < MAX_FX; i++) {
        const BattleFx *f = &g_b.fx[i];
        if (f->kind == FX_NONE)
            continue;
        float life = f->kind == FX_BLAST ? 1.2f : f->kind == FX_PART_BURST ? 0.6f : 0.25f;
        if (f->age >= life)
            continue;
        float t = f->age / life, size = f->kind == FX_BLAST ? 4.0f + 14.0f * t : f->kind == FX_PART_BURST ? 2.0f + 6.0f * t : 1.0f + 2.5f * t;
        uint32_t a = (uint32_t)(255.0f * (1.0f - t)), rgb = f->kind == FX_MELEE_HIT ? 0xFFFFE0u : t < 0.3f ? 0xA0E0FFu : 0x2060FFu;
        float c[3];
        world_pos(f->x, f->y, c);
        c[1] += f->h;
        ShotVertex *v = sceGuGetMemory(sizeof(ShotVertex) * 18);
        v[0] = (ShotVertex){a << 24 | rgb, c[0], c[1], c[2]};
        for (int k = 0; k <= 16; k++) {
            float ang = (float)k / 16.0f * 6.2831853f, x = cosf(ang) * size, y = sinf(ang) * size;
            v[k + 1] = (ShotVertex){0x00000000u | (rgb & 0x0000FFu), c[0] + right[0] * x, c[1] + y, c[2] + right[2] * x};
        }
        sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF, 18, NULL, v);
    }
    sceGuDepthMask(0);
    sceGuDisable(GU_BLEND);
}

static void draw_scene3d(void)
{
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(55.0f, 480.0f / 272.0f, 1.0f, 4000.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = {g_scene.cam_eye[0], g_scene.cam_eye[1], g_scene.cam_eye[2]};
    ScePspFVector3 at = {g_scene.cam_at[0], g_scene.cam_at[1], g_scene.cam_at[2]}, up = {0, 1, 0};
    sceGumLookAt(&eye, &at, &up);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(1);
    sceGuTexFilter(1, 1);
    sceGuTexFunc(0, 1);
    /* The sky model around the camera, behind everything. */
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(1);
    fill_rect(0, 0, 480, 272, 0xFF000000);
    if (g_scene.sky) {
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumTranslate(&eye);
        gmo_draw(g_scene.sky);
    }
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    for (int k = 0; k < 3; k++)
        if (g_scene.distant[k]) { /* placed at the field's centre (assumed; the draw isn't read) */
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            gmo_draw(g_scene.distant[k]);
        }
    terrain_draw(g_scene.land);
    for (int i = 0; i < g_b.count; i++)
        draw_oke3d(i);
    draw_shots3d();
    draw_fx3d();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFilter(7, 1); /* back to the frame's reset state (render.c) */
}

/* ---- HUD ----
 * CIndicatorBase windows (FUN_089011d8 / FUN_0890126c): a table of 12-byte entries
 * {x, y, w, h, ...} at 0x003ed78c; each window is the same rectangle cut from the
 * full-screen atlas bs_wind0. The status window (2) holds the gauges drawn by
 * FUN_089104fc (HP, bs_hpguage), FUN_089106ac (heat, bs_htguage) and FUN_08910860
 * (energy, bs_enguage): 130 pixels for 1000/1000, positions at 0x003f0514 and
 * heights at 0x003f0508, relative to the window. Numbers come from the EBOOT at run
 * time, with the values below as fall-backs. */
#define HUD_WINDOWS 0x003ED78Cu
#define HUD_GAUGE_POS 0x003F0514u
#define HUD_GAUGE_H 0x003F0508u

typedef struct HudRect {
    int x, y, w, h;
} HudRect;

static int16_t ed_short(uint32_t addr, int16_t fallback)
{
    uint32_t w = gamedata_word(addr & ~3u, 0xFFFFFFFFu);
    if (w == 0xFFFFFFFFu && !gamedata_available())
        return fallback;
    return (int16_t)((addr & 2) ? w >> 16 : w & 0xFFFF);
}

static HudRect hud_window(int i)
{
    static const HudRect k_fallback[11] = {{361, 0, 119, 19}, {0, 156, 89, 96}, {89, 223, 302, 29},
                                           {402, 180, 78, 71}, {0, 252, 480, 20}, {0, 0, 126, 84},
                                           {0, 85, 117, 69},   {365, 19, 115, 68}, {132, 0, 217, 84},
                                           {100, 195, 268, 28}, {0, 0, 0, 0}};
    uint32_t a = HUD_WINDOWS + (uint32_t)i * 12;
    HudRect f = k_fallback[i];
    return (HudRect){ed_short(a, (int16_t)f.x), ed_short(a + 2, (int16_t)f.y), ed_short(a + 4, (int16_t)f.w),
                     ed_short(a + 6, (int16_t)f.h)};
}

static void draw_hud_window(int i)
{
    Picture *atlas = pic("parts/bs/bs_wind0.gim");
    HudRect r = hud_window(i);
    if (atlas && r.w > 0)
        picture_draw_rect(atlas, r.x, r.y, 0, r.x, r.y, r.w, r.h, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* One gauge: width = value / 1000 of 130 pixels; the HP texture is 12 pixels
 * stretched, the others are cut to the width. */
static void draw_gauge(const char *name, int n, int permille, bool stretch)
{
    HudRect w = hud_window(2);
    static const int k_pos[3][2] = {{104, 20}, {104, 35}, {104, 43}}, k_h[3] = {12, 5, 3};
    int gx = ed_short(HUD_GAUGE_POS + (uint32_t)n * 4, (int16_t)k_pos[n][0]);
    int gy = ed_short(HUD_GAUGE_POS + (uint32_t)n * 4 + 2, (int16_t)k_pos[n][1]);
    int h = (int)gamedata_word(HUD_GAUGE_H + (uint32_t)n * 4, (uint32_t)k_h[n]);
    int len = SDL_clamp(permille * 0x82 / 1000, n == 0 ? 1 : 0, 0x82);
    Picture *p = pic(name);
    if (p && len > 0)
        picture_draw_ex(p, w.x + gx, w.y + gy, 0, len, h, 0, 0, stretch ? 12 : len, h, BLEND_ALPHA, 0xFFFFFFFF, 0,
                        0, 0, 0);
}

/* Screen position of a world point with the battle camera, for the gun sight. */
static bool project(const float p[3], float *sx, float *sy)
{
    const float *e = g_scene.cam_eye, *a = g_scene.cam_at;
    float f[3] = {a[0] - e[0], a[1] - e[1], a[2] - e[2]};
    float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (int i = 0; i < 3; i++)
        f[i] /= fl;
    float r[3] = {-f[2], 0, f[0]}; /* f x up */
    float rl = sqrtf(r[0] * r[0] + r[2] * r[2]);
    r[0] /= rl;
    r[2] /= rl;
    float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    float d[3] = {p[0] - e[0], p[1] - e[1], p[2] - e[2]};
    float z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    if (z < 1.0f)
        return false;
    float t = 1.0f / tanf(55.0f * DEG / 2);
    *sx = 240.0f + (d[0] * r[0] + d[2] * r[2]) / z * t * 136.0f;
    *sy = 136.0f - (d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) / z * t * 136.0f;
    return true;
}

/* CIndicatorFriend (FUN_08904200): in window 4, the watched OKE's two team-mates,
 * the next member first. Each row (0x08bf28fe, plus 0x08bf28f2) has the member's
 * mark from bs_memark0 (16 x 18, cut at 0x08bf290a by member), an HP bar from
 * bs_hpguage 130 pixels for 100% and 12 high (FUN_08904178), and the OKE's name at
 * +0x18, +5. */
#define FRIEND_ROWS 0x003EE8FEu
#define FRIEND_OFFS 0x003EE8F2u
#define FRIEND_MARKS 0x003EE90Au

static void draw_friends(const Oke *me)
{
    const Oke *mate[TEAM_SIZE] = {0};
    int n = 0;
    for (int i = 0; i < g_b.count; i++)
        if (g_b.oke[i].side == me->side && g_b.oke[i].member < TEAM_SIZE)
            mate[g_b.oke[i].member] = &g_b.oke[i];
    for (int k = 0; k < TEAM_SIZE; k++)
        n += mate[k] != NULL;
    if (n < 2)
        return;
    draw_hud_window(4);
    HudRect w = hud_window(4);
    static const int16_t k_rows[2][2] = {{330, 0}, {0, 0}}, k_offs[2][2] = {{19, 5}, {19, 5}};
    static const int16_t k_marks[3][2] = {{0, 0}, {20, 0}, {40, 0}};
    Picture *marks = pic("parts/bs/bs_memark0.gim"), *bar = pic("parts/bs/bs_hpguage.gim");
    TextStyle st = text_style(0, 5, 10, 10, 0, 4, 0xFFFFFFFF, 0);
    int m = me->member;
    for (int row = 0; row < 2; row++) {
        m = (m + 1) % TEAM_SIZE;
        const Oke *o = mate[m];
        if (!o)
            continue;
        int rx = w.x + ed_short(FRIEND_ROWS + (uint32_t)row * 4, k_rows[row][0]);
        int ry = w.y + ed_short(FRIEND_ROWS + (uint32_t)row * 4 + 2, k_rows[row][1]);
        int ox = ed_short(FRIEND_OFFS + (uint32_t)row * 4, k_offs[row][0]);
        int oy = ed_short(FRIEND_OFFS + (uint32_t)row * 4 + 2, k_offs[row][1]);
        int mu = ed_short(FRIEND_MARKS + (uint32_t)m * 4, k_marks[m][0]);
        int mv = ed_short(FRIEND_MARKS + (uint32_t)m * 4 + 2, k_marks[m][1]);
        if (marks)
            picture_draw_ex(marks, rx, ry + 1, 0, 16, 18, mu, mv, 16, 18, BLEND_ALPHA,
                            o->hp > 0 ? 0xFFFFFFFF : 0xFF808080, 0, 0, 0, 0);
        int len = o->hp > 0 ? oke_hp_percent(o) * 0x82 / 100 : 0;
        if (bar && len > 0)
            picture_draw_ex(bar, rx + ox, ry + oy, 0, len, 12, 0, 0, 12, 12, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        const char *name = g.label[o->index];
        text_draw(name ? name : "", &st, rx + ox + 0x18 - 19, ry + 5, 0, NULL, NULL);
    }
}

static uint8_t ed_byte(uint32_t addr, uint8_t fallback)
{
    if (!gamedata_available())
        return fallback;
    return (uint8_t)(gamedata_word(addr & ~3u, 0) >> (8 * (addr & 3)));
}

/* CIndicatorTime (FUN_08911010; init FUN_08911080, draw FUN_089113e8): the time left
 * in tenths, (int)(limit x 10) - (int)(elapsed x 10) (FUN_08915a50), in bs_tnum0's
 * 17 x 10 digits cut by the table at 0x08bf47a8 (u, v, w, h; entry 10 is the dot).
 * As many digit places as the limit's whole seconds have, right-aligned, leading
 * zeros left blank; then the dot, the tenths and bs_sec0's "S". Centred in window 0. */
#define TIME_CELLS 0x003F07A8u /* 0x08bf47a8 */

static void draw_time(void)
{
    Picture *digits = pic("parts/bs/bs_tnum0.gim"), *sec = pic("parts/bs/bs_sec0.gim");
    if (!digits)
        return;
    int limit = (int)(battle_time_limit(&g_b) * 10.0f);
    if (limit < 1)
        return;
    int tenths = limit - (int)(g_b.time * 10.0f);
    if (tenths < 0)
        tenths = 0;
    int places = 0;
    for (int v = limit / 10; v > 0; v /= 10)
        places++;
    if (places < 1)
        places = 1;
    int cw = ed_byte(TIME_CELLS + 2, 17), ch = ed_byte(TIME_CELLS + 3, 10);
    int dot_w = ed_byte(TIME_CELLS + 40 + 2, 17);
    HudRect w = hud_window(0);
    int x = w.x + (w.w - ((places + 2) * cw + dot_w + 2)) / 2, y = w.y + (w.h - ch) / 2;
    draw_hud_window(0);
    int whole = tenths / 10, digit[12];
    for (int i = 0; i < places && i < 12; i++, whole /= 10)
        digit[i] = whole % 10;
    bool shown = false;
    for (int i = places - 1; i >= 0; i--, x += cw) {
        if (i > 0 && !shown && digit[i] == 0)
            continue;
        shown = true;
        int u = ed_byte(TIME_CELLS + 4u * (uint32_t)digit[i], (uint8_t)(17 * digit[i]));
        int v = ed_byte(TIME_CELLS + 4u * (uint32_t)digit[i] + 1, 0);
        picture_draw_rect(digits, x, y, 0, u, v, cw, ch, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    int t = tenths % 10;
    picture_draw_rect(digits, x + dot_w, y, 0, ed_byte(TIME_CELLS + 4u * (uint32_t)t, (uint8_t)(17 * t)),
                      ed_byte(TIME_CELLS + 4u * (uint32_t)t + 1, 0), cw, ch, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    picture_draw_rect(digits, x, y, 0, ed_byte(TIME_CELLS + 40, 0xAA), ed_byte(TIME_CELLS + 41, 0), dot_w,
                      ed_byte(TIME_CELLS + 43, 10), BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    if (sec)
        picture_draw(sec, x + dot_w + cw + 2, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* CIndicatorStartSignal (FUN_0890f18c; init FUN_0890f1d4, update FUN_0890f2f4, draw
 * FUN_0890f650). While the scene counts down its 1.2 s, a white pie at (240.5, 77.5)
 * of radius 10 shrinks clockwise from the top (64 steps for the whole countdown,
 * FUN_0890fd68) inside the bs_start_t ring at (229, 66) (FUN_0890fb9c), under
 * bs_start at (176, 32) (FUN_0890f6fc). When it reaches 0 the start sound (10) plays
 * (FUN_0890ffd4) and for 0.3 s (0x08bf4344) the banner grows to 1 + 16 (0x08bf4334)
 * times its size around its centre on a sine ease (FUN_08b7dbc8) while it and the
 * ring fade on 1 + e^-4 - e^(-4t/T). Then it's gone. */
#define START_FADE 0x003F0344u /* 0x08bf4344 */
#define START_GROW 0x003F0334u /* 0x08bf4334 */

static float ed_float(uint32_t addr, float fallback)
{
    uint32_t w = gamedata_word(addr, 0);
    float f;
    if (!gamedata_available())
        return fallback;
    memcpy(&f, &w, sizeof f);
    return f;
}

static void draw_start_signal(void)
{
    float T = ed_float(START_FADE, 0.3f), grow_to = ed_float(START_GROW, 16.0f);
    float after = g.t - START_BANNER;
    if (after >= T)
        return;
    float alpha = 1.0f, grow = 0.0f;
    if (after > 0.0f) {
        alpha = 1.0f - (expf(-4.0f) + 1.0f - expf(-4.0f * after / T));
        grow = (sinf(after / T * 3.14159265f - 1.5707964f) + 1.0f) * 0.5f * grow_to;
    }
    uint32_t a = (uint32_t)(SDL_clamp(alpha, 0.0f, 1.0f) * 255.0f) << 24 | 0xFFFFFF;
    float left = START_BANNER - g.t;
    int n = left >= START_BANNER ? 64 : (int)(left * 64.0f / START_BANNER + 0.5f);
    if (n >= 1) {
        struct { float x, y, z; } *v = sceGuGetMemory((n + 3) * (int)sizeof *v);
        if (v) {
            v[0].x = 240.5f, v[0].y = 77.5f, v[0].z = 0;
            for (int i = 0; i <= n; i++) {
                float t = (float)i * 6.2831855f / 64.0f;
                v[i + 1].x = sinf(t) * 10.0f + 240.5f, v[i + 1].y = 77.5f - cosf(t) * 10.0f, v[i + 1].z = 0;
            }
            v[n + 2] = v[0];
            sceGuDisable(GU_TEXTURE_2D);
            sceGuColor(0xFFFFFFFF);
            sceGuDrawArray(GU_TRIANGLE_FAN, GU_VERTEX_32BITF | GU_TRANSFORM_2D, n + 3, NULL, v);
        }
    }
    Picture *ring = pic("parts/bs/bs_start_t.gim"), *banner = pic("parts/bs/bs_start.gim");
    if (ring)
        picture_draw(ring, 229, 66, 0, BLEND_ALPHA, a, 0, 0);
    if (!banner)
        return;
    if (alpha < 1.0f) {
        int w = picture_width(banner), h = picture_height(banner);
        int gw = (int)((float)w * grow + 0.5f), gh = (int)((float)h * grow + 0.5f);
        picture_draw_ex(banner, 176 - gw / 2, 32 - gh / 2, 0, w + gw, h + gh, 0, 0, w, h, BLEND_ALPHA, a, 0, 0, 0,
                        0);
    } else
        picture_draw(banner, 176, 32, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* CIndicatorMarker (FUN_089048b0; draw FUN_089056a0): a badge over every other OKE
 * on screen, 1.5 above its position. Team colours are bs_mark1's palettes (1 for an
 * even team, FUN_0890552c; red for the opponent, blue for yours), each with a
 * one-pixel black shadow (FUN_08904cd0: 13 x 15 at -7, -23), and the member's number
 * from bs_font0 (FUN_08904e68: 7 x 5 at -4, -18, cut at u = 0x08bf2c2c[member],
 * v = 10). The watched OKE's lock target is drawn last with bs_mark0. The marker's
 * range check (the watched OKE's +0x9f8c) and the ring at the target's feet aren't
 * ported. */
#define MARKER_DIGIT_U 0x003EEC2Cu /* 0x08bf2c2c */

static void draw_marker(const Oke *o, Picture *badge)
{
    float p[3], sx, sy;
    world_pos(o->x, o->y, p);
    p[1] += o->motion.h + g_scene.top[o->index] + 1.5f;
    if (!badge || !project(p, &sx, &sy) || sx < -16 || sx > 496 || sy < 0 || sy > 300)
        return;
    int x = (int)sx, y = (int)sy;
    picture_set_palette(badge, (o->side & 1) == 0);
    picture_draw_ex(badge, x - 6, y - 22, 0, 13, 15, 0, 0, 13, 15, BLEND_ALPHA, 0xFF000000, 0, 0, 0, 0);
    picture_draw_ex(badge, x - 7, y - 23, 0, 13, 15, 0, 0, 13, 15, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_set_palette(badge, -1);
    Picture *font = pic("parts/bs/bs_font0.gim");
    int m = SDL_clamp(o->member, 0, 2);
    int u = (int16_t)ed_short(MARKER_DIGIT_U + 2u * (uint32_t)m, (int16_t)(8 + 8 * m));
    if (font)
        picture_draw_ex(font, x - 4, y - 18, 0, 7, 5, u, 10, 7, 5, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

static void draw_markers(const Oke *me)
{
    Picture *badge = pic("parts/bs/bs_mark1.gim"), *locked = pic("parts/bs/bs_mark0.gim");
    const Oke *target = me->target >= 0 && me->target < g_b.count && me->locked ? &g_b.oke[me->target] : NULL;
    for (int pass = 0; pass < 2; pass++) /* the opponents first, then team-mates */
        for (int i = 0; i < g_b.count; i++) {
            const Oke *o = &g_b.oke[i];
            if (i != g.watch && o != target && o->hp > 0 && (o->side == me->side) == (pass == 1))
                draw_marker(o, badge);
        }
    if (target && target->hp > 0)
        draw_marker(target, locked);
}

/* On-screen button hints for a manual OKE (the port's; the game has none): what each
 * button does in its program, read from the main program's Button Assignment chips
 * and the action chip their branch leads to. */
static char g_hint[2][96];

static const char *action_name(const PgChipCommand *c)
{
    static const char *const k_move[8] = {"Slide left", "Slide right", "Forward", "Back", "Fwd-left",
                                          "Fwd-right", "Back-left", "Back-right"};
    switch (pgchip_type(c)) {
    case 0x1D: return "Stop";
    case 0x1E: return k_move[c->b[2] & 7];
    case 0x1F: return c->b[2] ? "Turn right" : "Turn left";
    case 0x20: return "Jump";
    case 0x21: return "Dash";
    case 0x22: return "Quick turn";
    case 0x23: return "Attack";
    case 0x24: return "Defend";
    case 0x26: case 0x29: case 0x2B: return "Fire";
    default: return pgchip_type_name(pgchip_type(c));
    }
}

static void build_hints(const Oke *o)
{
    g_hint[0][0] = g_hint[1][0] = 0;
    const PgChipProgram *main_prog = &o->vm.prog[0];
    if (!o->manual || !main_prog->chips || main_prog->width <= 0)
        return;
    static const char *const k_btn[10] = {"Up", "Down", "Right", "Left", "O", "X", "/\\", "[]", "L", "R"};
    char line[192] = "";
    int n = main_prog->width * main_prog->width;
    for (int i = 0; i < n; i++) {
        const PgChipCommand *c = &main_prog->chips[i];
        if (pgchip_type(c) != 0x1B || !pgchip_active(c))
            continue;
        PgChipProgram walk = *main_prog;
        walk.current = i;
        pgchip_advance(&walk, (unsigned)pgchip_branch(c));
        const PgChipCommand *a = &main_prog->chips[walk.current];
        for (int k = 0; k < 4 && (pgchip_type(a) <= 1 || !pgchip_active(a)); k++) { /* through NOPs */
            pgchip_advance(&walk, (unsigned)pgchip_exit(a));
            a = &main_prog->chips[walk.current];
        }
        if (pgchip_type(a) < 0x1D || pgchip_type(a) > 0x34)
            continue;
        int bits = (c->b[2] | c->b[3] << 8) & 0x3FF;
        char item[48] = "";
        for (int b = 0; b < 10; b++)
            if (bits & (1 << b))
                snprintf(item + strlen(item), sizeof item - strlen(item), "%s%s", item[0] ? "+" : "", k_btn[b]);
        snprintf(line + strlen(line), sizeof line - strlen(line), "%s%s %s", line[0] ? "  " : "", item,
                 action_name(a));
    }
    /* split at a gap near the middle */
    size_t len = strlen(line), cut = len;
    if (len > 60)
        for (size_t k = len / 2; k < len; k++)
            if (line[k] == ' ' && line[k + 1] == ' ') {
                cut = k;
                break;
            }
    snprintf(g_hint[0], sizeof g_hint[0], "%.*s", (int)cut, line);
    snprintf(g_hint[1], sizeof g_hint[1], "%s", cut < len ? line + cut + 2 : "");
}

static void draw_hints(void)
{
    if (!g_hint[0][0])
        return;
    TextStyle st = text_style(0, 5, 10, 10, 0, 4, 0xFFE0E0E0, 0);
    int rows = g_hint[1][0] ? 2 : 1;
    fill_rect(0, 196 - rows * 12, 300, rows * 12 + 2, 0x80000000);
    for (int r = 0; r < rows; r++)
        text_draw(g_hint[r], &st, 4, 197 - (rows - r) * 12, 0, NULL, NULL);
}

static void draw_hud(void)
{
    const Oke *me = &g_b.oke[g.watch];
    /* Status window with HP and heat; energy isn't simulated, so it shows full. */
    draw_hud_window(2);
    draw_gauge("parts/bs/bs_hpguage.gim", 0, me->hp_max ? me->hp * 1000 / me->hp_max : 0, true);
    draw_gauge("parts/bs/bs_htguage.gim", 1, me->heat_max ? me->heat * 1000 / me->heat_max : 0, false);
    draw_gauge("parts/bs/bs_enguage.gim", 2, 1000, false);
    draw_friends(me);
    draw_markers(me);
    draw_time();
    draw_hints();
    /* Radar window (3) with the game's radar frame and a marker per OKE, centred on
     * the watched one. Their placement, scale and colours are stand-ins:
     * CIndicatorRadar (FUN_08909a98) isn't read yet. */
    draw_hud_window(3);
    HudRect rw = hud_window(3);
    Picture *frame = pic("parts/bs/bs_radf0.gim");
    int cx = rw.x + rw.w / 2, cy = rw.y + rw.h / 2;
    if (frame)
        picture_draw_ex(frame, rw.x + 2, rw.y + 2, 0, rw.w - 4, rw.h - 4, 0, 0, picture_width(frame),
                        picture_height(frame), BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    Picture *dot = pic("parts/bs/bs_radm2.gim");
    float scale = (float)(rw.h - 12) / FIELD;
    for (int i = 0; i < g_b.count; i++) {
        const Oke *o = &g_b.oke[i];
        int x = cx + (int)((o->x - me->x) * scale), y = cy + (int)((o->y - me->y) * scale);
        if (x < rw.x + 4 || x > rw.x + rw.w - 4 || y < rw.y + 4 || y > rw.y + rw.h - 4)
            continue;
        uint32_t c = o->hp <= 0 ? 0xFF606060 : i == g.watch ? 0xFFFFFFFF : o->side == me->side ? 0xFFFFC080 : 0xFF4040FF;
        if (dot)
            picture_draw(dot, x - 4, y - 4, 0, BLEND_ALPHA, c, 0, 0);
    }
    /* The gun sight: CBattleOkeGunSightController's HUD point (+0x70), which eases
     * after where the gun aims; the gunsite mark while locked on, else the dot. The
     * height is a stand-in (the sight's pitch isn't simulated). */
    float p[3], sx, sy;
    world_pos(me->mark_x, me->mark_y, p);
    p[1] += 4.0f;
    Picture *sight = pic(me->locked ? "parts/bs/gunsite.gim" : "parts/bs/gundot.gim");
    if (sight && me->hp > 0 && project(p, &sx, &sy) && sx > 0 && sx < 480 && sy > 0 && sy < 272)
        picture_draw(sight, (int)sx - picture_width(sight) / 2, (int)sy - picture_height(sight) / 2, 0, BLEND_ALPHA,
                     0xFFFFFFFF, 0, 0);
    /* Names: plain text until the game's top windows are read. The watched OKE's
     * name, and the other team with its OKEs left. */
    const BattleSetup *set = battle_menu_setup();
    int foe = me->side ^ 1;
    text(g.label[g.watch] ? g.label[g.watch] : "", 6, 6, me->side == 0 ? 0xFFFFC080 : 0xFF8080FF);
    text_right(set->team_label[foe], 474, 22, foe == 0 ? 0xFFFFC080 : 0xFF8080FF);
    char line[24];
    if (set->count[foe] > 1)
        snprintf(line, sizeof line, "%d/%d  %d%%", battle_team_alive(&g_b, foe), set->count[foe],
                 battle_team_percent(&g_b, foe));
    else
        snprintf(line, sizeof line, "%d%%", battle_team_percent(&g_b, foe));
    text_right(line, 474, 38, 0xFFFFFFFF);
}

static void draw_battle(void)
{
    update_camera(g.screen == SCR_BATTLE && g.t >= START_BANNER ? 1.0f / 60.0f : 1.0f);
    draw_scene3d();
    draw_hud();
    if (g.screen == SCR_BATTLE)
        draw_start_signal();
    if (g.screen == SCR_RESULT) {
        static const char *k_names[3] = {"parts/bs/rs_vict0.gim", "parts/bs/rs_lose0.gim",
                                         "parts/bs/rs_drow0.gim"};
        Picture *p = pic(k_names[g_b.result]);
        picture_draw(p, 240 - picture_width(p) / 2, 112, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        if (g.t > 1.0f)
            text_centered("O continue", 240, 236, 0xFFFFFFFF);
    }
}

static void battle_draw(void *ctx)
{
    (void)ctx;
    sceGuEnable(GU_BLEND);
    switch (g.screen) {
    case SCR_MENU:
        battle_menu_draw();
        break;
    case SCR_BATTLE:
    case SCR_RESULT:
        draw_battle();
        break;
    }
    sceGuEnable(GU_TEXTURE_2D);
}

int g_battle_forced_result = -1;

static void mode_start(bool story, bool menu)
{
    memset(&g, 0, sizeof g);
    g_scene.map = -1;
    if (!font_init())
        SDL_Log("[battle] fonts unavailable");
    music_lists_build(); /* FUN_088d3d80: the BGM Player's lists for this mode */
    g.fileset = fileset_open("battlescene", &g_default_heap, 0, 0);
    if (g.fileset < 0)
        SDL_Log("[battle] OpenFileSet(\"battlescene\") failed: no HUD art");
    render_add_node(render_instance(), 2, battle_draw, &g);
    g.node_added = true;
    if (!menu)
        ; /* the caller sets up the screens (--mission) */
    else if (story)
        battle_menu_start_story();
    else
        battle_menu_start();
    enter(SCR_MENU);
}

void battle_mode_start(void) { mode_start(false, true); }

int g_battle_mission = -1;

void battle_mode_start_mission(int rec)
{
    mode_start(true, false);
    g.direct = true;
    battle_menu_direct_mission(rec);
    if (start_battle())
        enter(SCR_BATTLE);
    else
        g.exit_request = true;
}
void battle_mode_start_story(void) { mode_start(true, true); }

int battle_mode_update(float dt)
{
    if (g.exit_request) {
        if (g.node_added)
            render_remove_node(render_instance(), &g);
        g.node_added = false;
        /* FUN_08874dd0: the scene closes "battlescene" when it ends. Without it every
         * Story Mode briefing (and every Battle Mode visit) took another slot and 808
         * KiB until OpenFileSet failed on the 11th in one session (boot and entrance
         * hold two of the 12 slots); a run that played on to mission 11 met it there. */
        if (g.fileset >= 0)
            fileset_close(g.fileset);
        g.fileset = -1;
        return 0;
    }
    g.t += dt;
    switch (g.screen) {
    case SCR_MENU: {
        int r = battle_menu_update(dt);
        if (r == 0)
            g.exit_request = true;
        else if (r == 2 && start_battle())
            enter(SCR_BATTLE);
        break;
    }
    case SCR_BATTLE:
        /* The watched OKE: L and R step through every OKE on the field (the port's
         * buttons; CBattleSceneCamera's own switching isn't read yet). */
        if (g_b.manual_count == 0 && pad_pressed(PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER) && g_b.count > 1) {
            int d = pad_pressed(PSP_CTRL_RTRIGGER) ? 1 : g_b.count - 1;
            g.watch = (g.watch + d) % g_b.count;
            g_scene.cam_valid = false;
            SDL_Log("[battle] watching %s", g.label[g.watch] ? g.label[g.watch] : "?");
        }
        if (g_battle_forced_result >= 0 && g_battle_forced_result <= 2 && g.t >= START_BANNER + 1.0f &&
            g_b.result < 0) {
            g_b.result = g_battle_forced_result;
            SDL_Log("[battle] ended as result %d (--battle-result)", g_b.result);
            enter(SCR_RESULT);
            break;
        }
        if (g.t >= START_BANNER && g.t - dt < START_BANNER)
            sound_se(SE_START, 1.0f); /* FUN_0890ffd4(10) as the signal goes */
        if (g.t >= START_BANNER) {
            g_b.pad_buttons = pad_buttons();
            pad_stick(&g_b.pad_lx, &g_b.pad_ly);
            battle_sim_step(&g_b, dt);
            if (g_b.result >= 0) {
                static const char *k_res[3] = {"you win", "you lose", "draw"};
                SDL_Log("[battle] over after %.1f s: %s (OKEs left %d vs %d, durability %d%% vs %d%%)", g_b.time,
                        k_res[g_b.result], battle_team_alive(&g_b, 0), battle_team_alive(&g_b, 1),
                        battle_team_percent(&g_b, 0), battle_team_percent(&g_b, 1));
                enter(SCR_RESULT);
            }
        }
        break;
    case SCR_RESULT:
        if (g.t > 1.0f && pad_pressed(PSP_CTRL_CIRCLE)) {
            sound_se(SE_DECIDE, 1.0f);
            sound_bank_close(SE_BANK_BATTLE);
            if (g.direct) { /* --mission: back to the title */
                g.exit_request = true;
                break;
            }
            battle_menu_battle_over(g_b.result);
            battle_menu_resume();
            enter(SCR_MENU);
        }
        break;
    }
    return 1;
}
