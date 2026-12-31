/* See battle.h and docs/battle.md. */
#include "battle.h"
#include "battle_sim.h"
#include "missile_smoke.h"
#include "battle_menu.h"
#include "battle_pause.h"
#include "battle_alert.h"
#include "battle_warning.h"
#include "battle_weapon_name.h"
#include "battle_damage_list.h"
#include "battle_result.h"
#include "battle_camera.h"
#include "replay.h"
#include "replay_camera.h"
#include "replay_camera_edit.h"
#include "replay_movie.h"
#include "replay_files.h"
#include "key_guide.h"
#include "key_prompt.h"
#include "menu_title.h"
#include "ui.h"
#include "savedata.h"
#include "shadow.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "font.h"
#include "fx_light.h"
#include "gamedata.h"
#include "gu.h"
#include "gmo.h"
#include "heap.h"
#include "okemodel.h"
#include "paint_patterns.h"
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
#include "battle_hash.h"
#include "netplay_battle.h"
#include "netplay_lockstep.h"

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
static const BattleSetup *battle_setup(void);
static void replay_menu_draw(void);

/* The 3D scene: the field and a body per OKE (see docs/battle.md). */
#define OKE_HW_BODY 0x240   /* s32 in the hardware block: body type (COkeFile id) */
#define OKE_HW_PAINT 0x244  /* s32: paint scheme 0-3 (assumed from the presets) */
#define OKE_HW_MAIN_COLOR 0x248   /* the card's main colour (FUN_089ed24c) */
#define OKE_HW_ACCENT_COLOR 0x24C /* its accent colour (FUN_089ed25c) */
#define OKE_HW_EMBLEM_PAL 0x200   /* the emblem's 16-colour palette; pixels at +0 */
#define OKE_HW_EMBLEM_SLOTS 0x254 /* which emblem slots show (FUN_08a6b288) */
/* A scenery model's boxes (land/mapNN/mapNN_nature0M_n.bbx intact, _d.bbx broken;
 * "BBOX", CBoundingBoxObject FUN_08b05bb4: the count at 0x10, the boxes from the
 * offset at 0x14, 0x30 bytes each: centre f32 x 3 at +0, full size f32 x 3 at +0x10,
 * a turn about the vertical f32 at +0x20 (0 in every file); extra words, their count
 * at 0x1c and offset at 0x20). SceneryBox is battle_sim.h's. The radar shows each
 * intact box (FUN_088630a8). */

static struct {
    int map;    /* the loaded land/mapNN, -1 none */
    int land_map; /* the map g_scene.land was made for, -1 none */
    bool land_seed_set; /* the land's generator seed, as the setup gave it */
    uint32_t land_seed;
    Terrain *land;
    Gmo *sky;
    Gmo *distant[3]; /* the map's surroundings (a stadium, distant hills) */
    /* the generator's scenery models (CStageModel, FUN_08aaa3ac): nature00-02, then
     * a built map's build00-06 (TERRAIN_BUILD_MODEL on) */
    Gmo *nature[TERRAIN_MODELS];
    /* each model's boxes by state (0 _n.bbx, 1 _d.bbx) and the files' first extra
     * word (set: the object breaks without blowing up, FUN_08aac27c) */
    SceneryBox nature_box[TERRAIN_MODELS][2][SCENERY_BOXES];
    int nature_boxes[TERRAIN_MODELS][2];
    bool nature_quiet[TERRAIN_MODELS][2];
    int prop_scenery[MAX_SCENERY]; /* the land's prop i -> g_b.scenery index, -1 none */
    /* the map's rubble models (CFragmentMgr's stage fragments, FUN_088f0f3c from
     * CStageModel FUN_08aaa7ac: land/mapNN/mapNN_piece_s / _m / _l.gmo) */
    Gmo *piece[3];
    /* each rubble model's box for the Collision (CFragmentMgr FUN_088f0e00: half the
     * size of the first box of land/mapNN/mapNN_piece_s / _m / _l_n.bbx, its centre
     * left out; none: 0) */
    float piece_half[3][3];
    OkeModel *body[MAX_OKES];
    float top[MAX_OKES]; /* the body's height (its highest hit box), for the marker */
    float cam_eye[3], cam_at[3], cam_up[3];
    bool cam_valid;
} g_scene;

static BattleCamera g_cam; /* the menu's camera modes (battle_camera.c) */
static float g_cam_dt;                  /* camera_due: time since the camera's last step */
static int g_cam_tick;                  /* the battle step at the camera's last step */
static uint32_t g_cam_frames;           /* the watched body's 30 Hz frame then */
static struct { bool on, pad_on, paused; float dt; uint32_t pressed, held; } g_cam_req; /* camera_tick's request */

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

const char *battle_distant_path(int map, int k)
{
    if (map < 0 || map >= SKY_MAPS || k < 0 || k > 2)
        return NULL;
    uint32_t p = gamedata_word(DISTANT_TABLE + 12u * (uint32_t)map + 4u * (uint32_t)k, 0);
    return p ? gamedata_string(p >= 0x08804000u ? p - 0x08804000u : p) : NULL;
}

/* The land for the battle's map and seed (loaded before the simulation starts, as
 * it needs the ground: flyers start over its highest point). */
static void land_load(void)
{
    const BattleSetup *set = battle_setup();
    int map = set->map;
    if (g_scene.land && g_scene.land_map == map && g_scene.land_seed_set == set->land_seed_set &&
        g_scene.land_seed == set->land_seed)
        return;
    terrain_free(g_scene.land);
    g_scene.land = terrain_load_seeded(map, set->land_seed_set ? &set->land_seed : NULL);
    g_scene.land_map = map;
    g_scene.land_seed_set = set->land_seed_set;
    g_scene.land_seed = set->land_seed;
}

/* One state's box file (CStageModel FUN_08aaadf0 / FUN_08aaae58: "_n" intact,
 * "_d" broken) into out[], its first extra word into *quiet. */
static void load_bbx(const char *path, SceneryBox *out, int *count, bool *quiet)
{
    *count = 0;
    *quiet = false;
    int32_t size = fileio_file_size(path);
    uint8_t *b = size >= 0x40 ? SDL_malloc((size_t)size) : NULL;
    if (b && fileio_read_file(path, b, size) == size && !memcmp(b, "BBOX", 4)) {
        int32_t n, off, nx, xoff;
        memcpy(&n, b + 0x10, 4);
        memcpy(&off, b + 0x14, 4);
        memcpy(&nx, b + 0x1c, 4);
        memcpy(&xoff, b + 0x20, 4);
        for (int i = 0; i < n && i < SCENERY_BOXES && off >= 0x40 && off + 0x30 * (i + 1) <= size; i++) {
            SceneryBox *x = &out[(*count)++];
            memcpy(x->c, b + off + 0x30 * i, sizeof x->c);
            memcpy(x->size, b + off + 0x30 * i + 0x10, sizeof x->size);
            memcpy(&x->yaw, b + off + 0x30 * i + 0x20, sizeof x->yaw);
        }
        if (nx > 0 && xoff >= 0x40 && xoff + 4 <= size) {
            int32_t w;
            memcpy(&w, b + xoff, 4);
            *quiet = w != 0;
        }
    }
    SDL_free(b);
}

static void load_boxes(int fm, const char *kind, int m, int state, SceneryBox *out, int *count, bool *quiet)
{
    char path[64];
    snprintf(path, sizeof path, "land/map%02d/map%02d_%s%02d_%s.bbx", fm, fm, kind, m, state ? "d" : "n");
    load_bbx(path, out, count, quiet);
}

/* CStageObjectMngr (FUN_08aad64c / FUN_08aadaec): one object per placed piece, in the
 * land's order, at its cell's middle on the ground, turned as it's drawn. */
static void mine_bounds(void);

static void scenery_start(void)
{
    int n = 0;
    const TerrainProp *props = terrain_props(g_scene.land, &n);
    float e[4] = {-360, -360, 720, 720};
    if (g_scene.land)
        terrain_extent(g_scene.land, e);
    g_b.n_scenery = 0;
    for (int i = 0; i < MAX_SCENERY; i++)
        g_scene.prop_scenery[i] = -1;
    for (int i = 0; i < n && i < MAX_SCENERY; i++) {
        const TerrainProp *pr = &props[i];
        int k = pr->model;
        const Gmo *g = k < TERRAIN_MODELS ? g_scene.nature[k] : NULL;
        if (!g)
            continue;
        float fx = (pr->x - e[0]) / e[2] * FIELD, fy = (pr->z - e[1]) / e[3] * FIELD;
        float h = terrain_height(g_scene.land, pr->x, pr->z);
        g_scene.prop_scenery[i] = battle_scenery_add(
            &g_b, fx, fy, h, 6.2831855f - (float)pr->turn * 3.1415927f * 0.125f, k, gmo_part_count(g) > 1,
            g_scene.nature_box[k][0], g_scene.nature_boxes[k][0], g_scene.nature_quiet[k][0],
            g_scene.nature_box[k][1], g_scene.nature_boxes[k][1], g_scene.nature_quiet[k][1]);
        float mb[6];
        gmo_bounds(g, mb);
        battle_scenery_bounds(&g_b, g_scene.prop_scenery[i], mb);
    }
    SDL_Log("[battle] scenery: %d objects", g_b.n_scenery);
}

/* The land and the map's models (sky, distant, rubble, scenery and their boxes):
 * before the OKEs are placed, which keep clear of the scenery (FUN_08869a28). */
static void scene_load_map(void)
{
    const BattleSetup *set = battle_setup();
    int map = set->map;
    /* The land is generated again when the battle's seed changes (CPresetStage gives
     * most battles a new one), the map's models only when the map does. */
    land_load();
    if (g_scene.map != map) {
        gmo_free(g_scene.sky);
        const char *sky = battle_sky_path(map); /* the game's table: not every map has one */
        g_scene.sky = sky ? gmo_load(sky) : NULL;
        /* FUN_088c37fc loads the map's three distant models from FUN_088c3c68's table
         * (0x08c7ad58: 12 bytes a map, an empty slot is 0). */
        for (int k = 0; k < 3; k++) {
            gmo_free(g_scene.distant[k]);
            g_scene.distant[k] = NULL;
            const char *path = battle_distant_path(map, k);
            if (path)
                g_scene.distant[k] = gmo_load(path);
        }
        /* CStageModel (FUN_08aaa3ac, FUN_08aab128 / FUN_08aab1fc): the scenery models
         * and their boxes; a missing build model is skipped, as the game's list does. */
        int fm = terrain_files_map(map); /* 12 -> 02 and so on (FUN_08aab128) */
        for (int k = 0; k < TERRAIN_MODELS; k++) {
            gmo_free(g_scene.nature[k]);
            g_scene.nature[k] = NULL;
            char path[64];
            const char *kind = k < TERRAIN_BUILD_MODEL ? "nature" : "build";
            int m = k < TERRAIN_BUILD_MODEL ? k : k - TERRAIN_BUILD_MODEL;
            snprintf(path, sizeof path, "land/map%02d/map%02d_%s%02d.gmo", fm, fm, kind, m);
            if (fileio_file_size(path) > 0)
                g_scene.nature[k] = gmo_load(path);
            for (int st = 0; st < 2; st++)
                load_boxes(fm, kind, m, st, g_scene.nature_box[k][st], &g_scene.nature_boxes[k][st],
                           &g_scene.nature_quiet[k][st]);
            /* CStageObject (FUN_08aab88c): a model with no intact boxes gets one box
             * round the whole model (FUN_08aac9dc), and its broken state uses that too */
            if (g_scene.nature[k] && g_scene.nature_boxes[k][0] < 1) {
                float bd[6];
                gmo_bounds(g_scene.nature[k], bd);
                SceneryBox *x = &g_scene.nature_box[k][0][0];
                for (int a = 0; a < 3; a++) {
                    x->c[a] = (bd[a] + bd[3 + a]) * 0.5f;
                    x->size[a] = bd[3 + a] - bd[a];
                }
                x->yaw = 0.0f;
                g_scene.nature_boxes[k][0] = 1;
                if (gmo_part_count(g_scene.nature[k]) > 1) {
                    g_scene.nature_box[k][1][0] = *x;
                    g_scene.nature_boxes[k][1] = 1;
                }
            }
        }
        static const char k_size[3] = {'s', 'm', 'l'};
        for (int k = 0; k < 3; k++) {
            gmo_free(g_scene.piece[k]);
            g_scene.piece[k] = NULL;
            char path[64];
            snprintf(path, sizeof path, "land/map%02d/map%02d_piece_%c.gmo", fm, fm, k_size[k]);
            if (fileio_file_size(path) > 0)
                g_scene.piece[k] = gmo_load(path);
            SceneryBox pb[SCENERY_BOXES];
            int npb = 0;
            bool quiet;
            snprintf(path, sizeof path, "land/map%02d/map%02d_piece_%c_n.bbx", fm, fm, k_size[k]);
            load_bbx(path, pb, &npb, &quiet);
            for (int r = 0; r < 3; r++)
                g_scene.piece_half[k][r] = npb > 0 ? fabsf(pb[0].size[r]) * 0.5f : 0.0f;
            SDL_Log("[battle] rubble %c: %d box(es), half size %.2f %.2f %.2f", k_size[k], npb, g_scene.piece_half[k][0],
                    g_scene.piece_half[k][1], g_scene.piece_half[k][2]);
        }
        g_scene.map = map;
    }
}

/* CBattleOkeSetupBody for one card (FUN_0885bfd0 -> FUN_0885b938 / FUN_0885b794): the
 * body's model with the card's paint, weapons, emblem and polish. NULL when the model
 * didn't load. Also used by the debug menu's OKE VIEW (debug_menu.c). */
OkeModel *battle_oke_model_load(const OkeDataBase *rec)
{
    OkeModel *m = okemodel_load(hw_word(rec, OKE_HW_BODY), hw_word(rec, OKE_HW_PAINT));
    /* CBattleOkeSetupBody::SetupPaint (FUN_0885a678 -> FUN_08a6a378, FUN_08859da8):
     * each OKE's own main and accent colours (hardware +0x248 / +0x24C) recolour
     * the paint's marked palette entries, and its emblem (hardware +0, palette
     * +0x200, slots +0x254) goes on the body, as the design viewer does
     * (oke_view.c). Without this every OKE showed the paint files' placeholder
     * red. The polish level (+0x250) sets the painted materials' specular, as
     * in the design viewer (FUN_08859da8). */
    if (!m)
        return NULL;
    /* FUN_0885b794: the card's weapons (hardware +0x258) on the mounts */
    int weapons[OKEMODEL_WEAPON_SLOTS];
    for (int w = 0; w < OKEMODEL_WEAPON_SLOTS; w++)
        weapons[w] = hw_word(rec, 0x258 + 4 * w);
    okemodel_set_battle_weapons(m, weapons);
    /* port: a borrowed Paint Pattern (docs/mod-features/all-paint-patterns.md),
     * baked now if this session hasn't yet */
    paint_wear(m, paint_source_words(hw_word(rec, OKE_HW_BODY), (uint32_t)hw_word(rec, OKE_HW_EMBLEM_SLOTS)), true);
    okemodel_set_paint_colors(m, (uint32_t)hw_word(rec, OKE_HW_MAIN_COLOR), (uint32_t)hw_word(rec, OKE_HW_ACCENT_COLOR));
    uint32_t emblem_pal[16];
    memcpy(emblem_pal, rec->hardware + OKE_HW_EMBLEM_PAL, sizeof emblem_pal);
    okemodel_set_emblem(m, rec->hardware, emblem_pal, (uint32_t)hw_word(rec, OKE_HW_EMBLEM_SLOTS));
    okemodel_set_polish(m, hw_word(rec, 0x250));
    return m;
}

static void scene_load(void)
{
    scene_load_map();
    for (int i = 0; i < MAX_OKES; i++) {
        okemodel_free(g_scene.body[i]);
        g_scene.body[i] = NULL;
        if (i < g_b.count) {
            const OkeDataBase *rec = &g_b.oke[i].rec;
            g_scene.body[i] = battle_oke_model_load(rec);
            if (g_scene.body[i])
                SDL_Log("[battle] OKE %d: polish level %d", i, hw_word(rec, 0x250) + 1);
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
    int pad_oke;      /* CBattleScene's pad OKE (FUN_0885fd78's pick, before the alive test), -1 for none */
    const char *label[MAX_OKES];
    bool direct;      /* --mission: straight into one battle */
    BattleSpeedClock speed_clock;
    int stick_latch;  /* Manual camera's OKE switch by the stick (+0xd4ba8) */
    /* Replays (replay.h): the record being played (NULL: a real battle, which is
     * recorded), the next step to run, and the playback clock's time not yet used. */
    const Replay *play;
    int play_at;
    float play_acc;
    /* The Replay Menu on the result screen (CBattleSceneMngr state 3, FUN_0887d318). */
    bool replay_menu;
    bool play_from_menu; /* the replay came from the System Menu's Play Replay */
    bool saving_replay;  /* Save Replay Data is open over the result */
    bool editing_camera; /* Edit Replay Camera (mode 5, +0x268) is open over the result */
    bool asking_leave;
    bool movie_stopped; /* the conversion was stopped with SELECT */   /* mode 8: leave with the camera frames unsaved? */
    UiAsk ask;
    bool result_panels;  /* the result screen (mode 2) has come up over the battle */
    bool titles_used; /* the menu's title band was drawn: the stack is the battle's now */
    UiMenu rmenu;
    /* Network Play (PR 7a): a lockstep battle, its next frame, whether this PC waits
     * for another's pad, and --fixed-step as it was before. */
    bool net;
    uint32_t net_frame;
    bool net_waiting;
    bool net_fixed_was;
} g;

/* The battle's setup: the replay's while one plays. */
static const BattleSetup *battle_setup(void) { return g.play ? &g.play->setup : battle_menu_setup(); }

/* CBattleScene +0xd4b70 (set in FUN_08868e24, run down in FUN_08864c64): the fight
 * starts 1.2 s after the battle screen opens (FUN_0885fc94). */
#define START_BANNER 1.2f

static void battle_sounds_end(void);

static void enter(Screen s)
{
    battle_sounds_end();
    g.screen = s;
    g.t = 0.0f;
    if (s == SCR_RESULT) { /* FUN_0887b06c: the result screen's figures */
        battle_result_capture(&g_b, battle_setup());
        if (!g.play)
            battle_menu_battle_ended(&g_b);
        g.result_panels = false;
        if (!g.play) /* a new record: its frames are the director's (FUN_08a4c238) */
            replay_camera_edit_set_dirty(false);
    }
}

static int battle_team_count(int side)
{
    int n = 0;
    for (int i = 0; i < g_b.count; i++)
        n += g_b.oke[i].side == side;
    return n;
}

/* From the choices made on the Battle Mode screens (battle_menu.c). */
static void battle_sound(void *user, int se, int oke, float x, float y);

static void build_hints(const Oke *o);
static void radar_reset(void);
static void smoke_reset(void);
static void console_reset(void);
static float g_weapon_clock;
static WeaponName g_wname; /* CIndicatorWeaponName (see draw_weapon_name) */
static DamageList g_dlist; /* CIndicatorDamageConsole (see draw_damage_list) */
static BattleWarning g_warn; /* CIndicatorWarning */
static BattleAlert g_alert;  /* CIndicatorAlert */
static void alert_step(float dt);
/* The lock-on reticle's state in CIndicatorMarker (see draw_lock_on). */
static struct {
    int watched, target; /* marker +0x18 and +0x28: what Update saw last */
    float t, dur;        /* the fly-in's clock (+0x3c) and length (+0x38) */
    bool on;             /* +0x40 */
} g_lock = {-1, -1, 0, 0, false};

static void oke_radar_reset(void);
static void chip_trail_attach(void);
static float sim_ground(void *user, float x, float y);
static float sim_land(void *user, float x, float y);
static void sim_ground_normal(void *user, float x, float y, float n[3]);
static void debris_reset(uint32_t seed);

/* Network Play (PR 7a). ControllerSetup4NetworkPlay (FUN_088656cc): each manual OKE
 * reads its player's port; each PC's camera follows its own manual OKE if it has one.
 * The battle steps by the lockstep (netplay_lockstep.h) at the fixed 1/30 s step. */
static void net_battle_end(void)
{
    if (!g.net)
        return;
    netlock_end();
    g.net = false;
    g_battle_fixed_step = g.net_fixed_was;
}

/* A lockstep frame is over: the next one, and the port's desync check. */
static void net_frame_done(void)
{
    g.net_frame++;
    if (g.net_frame % NETLOCK_HASH_EVERY == 0) {
        uint64_t h = battle_state_hash(&g_b);
        netlock_hash_local(g.net_frame, h);
        netplay_battle_send_hash(g.net_frame, h);
    }
}

static void net_battle_setup(void)
{
    net_battle_end();
    if (g.play || !battle_menu_is_net() || !netplay_battle_active())
        return;
    int me = netplay_battle_slot();
    g_b.net_pads = true;
    g.pad_oke = -1; /* ControllerSetup4NetworkPlay sets +0xd4bd8 = -1, then this PC's OKE */
    bool watching = false;
    for (int i = 0; i < g_b.count; i++) {
        Oke *o = &g_b.oke[i];
        o->pad_port = (int8_t)(o->manual ? battle_menu_net_port(o->side, o->member) : -1);
        if (o->manual)
            SDL_Log("[battle] network: OKE %d (%s) reads port %d", i, g.label[i] ? g.label[i] : "?", o->pad_port);
        if (o->manual && o->pad_port == me && !watching) {
            g.watch = g.pad_oke = i; /* +0xd4bd8, FUN_0885fdc4 */
            watching = true;
        }
    }
    unsigned ports = netplay_battle_slots();
    int n = 0;
    for (int p = 0; p < NETLOCK_PORTS; p++)
        n += (ports >> p) & 1;
    netlock_begin(me, ports, netlock_delay(n, false), netplay_battle_send_pad, NULL);
    g.net = true;
    g.net_frame = 0;
    g.net_waiting = false;
    g.net_fixed_was = g_battle_fixed_step;
    g_battle_fixed_step = true; /* the same 1/30 s steps on every PC (PR 2) */
}

static bool start_battle(void)
{
    uint64_t perf_t0 = PERF_BEGIN();
    const BattleSetup *set = battle_setup();
    memset(&g_b, 0, sizeof g_b);
    g.play_at = 0;
    g.play_acc = 0.0f;
    if (g.play) { /* the records as the recorded battle loaded them */
        for (int i = 0; i < g.play->count && i < MAX_OKES; i++) {
            Oke *o = &g_b.oke[i];
            o->rec = g.play->rec[i];
            o->side = g.play->side[i];
            o->member = g.play->member[i];
            o->spot = g.play->spot[i];
            g.label[i] = set->oke[o->side][o->member].label;
        }
        g_b.count = g.play->count;
    } else {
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
    }
    if (battle_team_count(0) == 0 || battle_team_count(1) == 0)
        return false;
    g_b.time_limit = set->time_limit;
    g_b.map_size = set->map_size;
    g_b.barricade = set->barricade;
    g_b.off_map_limit = set->off_map_limit;
    g_b.condition = set->condition; /* CBattleParam +0 and +0x18 (Test Program) */
    g_b.enemies_return = set->enemies_return;
    for (int d = 0; d < 4; d++)
        g_b.damage_off[d] = set->damage_off[d];
    g_b.gravity = terrain_gravity(set->map, 0.0f);
    g_b.radiation = terrain_radiation(set->map);
    land_load();
    g_b.land_top = g_scene.land ? terrain_max_height(g_scene.land) : 0.0f;
    g_b.visibility_rate = terrain_visibility_rate(set->map, 12.0f);
    /* CBattleScene's setup (FUN_0885f580): on a stage of gravity kind 2 the bullet
     * manager's gravity scale (+0x91234, 1 from its constructor) becomes 15
     * (0x08bca57c, FUN_088104d0). */
    g_b.bullet_gravity = 1.0f;
    g_b.gravity_kind2 = terrain_gravity_kind(set->map) == 2;
    if (g_b.gravity_kind2) {
        uint32_t w = gamedata_word(0x003C657Cu, 0x41700000u); /* 0x08bca57c */
        memcpy(&g_b.bullet_gravity, &w, sizeof w);
        if (!(g_b.bullet_gravity > 0.0f && g_b.bullet_gravity < 1000.0f))
            g_b.bullet_gravity = 1.0f;
    }
    SDL_Log("[battle] map %02d gravity %.1f (CStageSetup), bullet gravity x%.0f", set->map,
            g_b.gravity > 0.0f ? g_b.gravity : 117.6f, g_b.bullet_gravity);
    const BattleOke *lead = &set->oke[1][0];
    uint32_t seed = 0x12345678u;
    for (const char *c = lead->path[0] ? lead->path : lead->label; *c; c++)
        seed = seed * 31u + (uint8_t)*c;
    seed ^= (uint32_t)set->map;
    if (set->battle_seed_set) /* CBattleParam +0x6d0 -> DAT_08ccd830 (FUN_0885ecd4) */
        seed = set->battle_seed;
    if (g.play)
        seed = g.play->seed;
    g_b.sound = battle_sound;
    g_b.ground = sim_ground;
    g_b.land = sim_land;
    g_b.ground_normal = sim_ground_normal;
    /* CBattleScene makes the stage objects (FUN_0886936c) before it places the OKEs
     * (FUN_08869a28), which keep 16 clear of them */
    scene_load_map();
    scenery_start();
    mine_bounds();
    battle_sim_start(&g_b, seed);
    debris_reset(seed);
    if (g.play)
        SDL_Log("[replay] playing %d steps (%.1f s)%s", g.play->steps, g.play->end_time,
                replay_build_matches(g.play) ? "" : "; made by another port build, it may play out differently");
    else
        replay_record_begin(set, &g_b, seed);
    /* the battle bank (FUN_08b26998(.., 1, "sound/se/seset_01bat.phd", ".pbd")) */
    sound_bank_open(SE_BANK_BATTLE);
    /* FUN_088754d8: a battle that names its own track plays it (FUN_08b34e88);
     * Battle Mode's don't, so the battle list (FUN_0888dfb0) */
    music_battle();
    /* your leader, or the OKE you control. Offline every manual OKE reads the one pad,
     * and in a Matchmaking battle your team can be the away side (1): the first manual
     * OKE of side 0, else of any side. */
    g.watch = -1;
    for (int pass = 0; pass < 2 && g.watch < 0; pass++)
        for (int i = 0; i < g_b.count; i++)
            if (g_b.oke[i].manual && (pass == 1 || g_b.oke[i].side == 0)) {
                g.watch = i;
                break;
            }
    /* ControllerSet (FUN_0885f244) marks the pad OKE (+0xd4c68 = 0) only for a live
     * battle; a replay's controllers (+0x6c8) get 1, so FUN_0885fe38 finds none. */
    g.pad_oke = g.play ? -1 : g.watch;
    if (g.watch < 0)
        g.watch = 0;
    net_battle_setup();
    build_hints(&g_b.oke[g.watch]);
    radar_reset();
    chip_trail_attach();
    console_reset();
    g_weapon_clock = 0.0f;
    weapon_name_reset(&g_wname);
    damage_list_reset(&g_dlist);
    battle_warning_reset(&g_warn);
    battle_alert_reset(&g_alert);
    g_lock.watched = g_lock.target = -1;
    g_lock.on = false;
    smoke_reset();
    battle_pause_reset(set->kind);
    battle_pause_set_net(g.net);
    g.speed_clock = (BattleSpeedClock){0};
    uint64_t perf_t1 = PERF_BEGIN();
    scene_load();
    battle_camera_reset(&g_cam, seed);
    g_cam_dt = 0.0f;
    g_cam_tick = g_b.tick;
    g_cam_frames = 0;
    g_cam_req.on = false;
    g_cam_req.dt = 0.0f;
    g_cam_req.pressed = g_cam_req.held = 0;
    g.stick_latch = 0;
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

/* The stage's fog as CBattleScene's draw sets it (FUN_08864650), when the stage has
 * fog: with f = 1 - (visibility - 50) / 450 (0 normally, 1 in the thickest Jamming
 * Fog) the colour goes toward red 0, green 0x80, blue 0xff and the near distance
 * toward -500 (near - (near + 500) x f); the far distance stays. */
static void stage_fog(const TerrainFog *fog)
{
    float v = g_b.visibility > 0.0f ? g_b.visibility : 500.0f;
    float f = 1.0f - (v - 50.0f) / 450.0f;
    f = fminf(fmaxf(f, 0.0f), 1.0f);
    uint32_t c = fog->color;
    int r = (int)(c & 0xFF), gr = (int)(c >> 8 & 0xFF), bl = (int)(c >> 16 & 0xFF);
    r += (int)((float)-r * f);
    gr += (int)((float)(0x80 - gr) * f);
    bl += (int)((float)(0xFF - bl) * f);
    uint32_t col = (c & 0xFF000000u) | (uint32_t)bl << 16 | (uint32_t)gr << 8 | (uint32_t)r;
    sceGuFog(fog->near - (fog->near + 500.0f) * f, fog->far, col);
}

/* Battle.ground: the terrain's height under field point x, y (world_pos's). */
/* The terrain's up direction at a field point, its slopes scaled from the terrain's
 * extent to the field's 720 units (world_pos). */
static void sim_ground_normal(void *user, float x, float y, float n[3])
{
    (void)user;
    n[0] = 0.0f;
    n[1] = 1.0f;
    n[2] = 0.0f;
    if (!g_scene.land)
        return;
    float e[4], p[3], w[3];
    terrain_extent(g_scene.land, e);
    world_pos(x, y, p);
    terrain_ground_normal(g_scene.land, p[0], p[2], w);
    if (!(w[1] > 0.0f))
        return;
    float dx = -w[0] / w[1] * e[2] / FIELD, dz = -w[2] / w[1] * e[3] / FIELD;
    float l = sqrtf(dx * dx + 1.0f + dz * dz);
    n[0] = -dx / l;
    n[1] = 1.0f / l;
    n[2] = -dz / l;
}

static float sim_ground(void *user, float x, float y)
{
    (void)user;
    float p[3];
    world_pos(x, y, p);
    return g_scene.land ? terrain_ground(g_scene.land, p[0], p[2]) : 0.0f;
}

/* The field's own land alone, which the bullets meet (FUN_08862ce4). */
static float sim_land(void *user, float x, float y)
{
    (void)user;
    float p[3];
    world_pos(x, y, p);
    return p[1];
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

static Gmo *bullet_model(int m);

/* The model's colour each frame (CBattleOke::UpdateGameAfter, FUN_08851d30, through
 * FUN_08a6aa2c on +0xa0 -> FUN_08b0a330: every material's colour +0x2c): first white
 * (0xffffffff); at 70% heat or more (FUN_0883d8e0: heat / limit) t = (ratio - 0.7) / 0.3,
 * at most 1, mixes white towards orange: red 255, green 255 (1 - t) + 128 t, blue
 * 255 (1 - t), each cut to a whole number; then a running Shield (option 9) sets
 * 0xffffc0c0 over it. */
uint32_t battle_oke_tint(float heat_ratio, bool shielded)
{
    uint32_t c = 0xFFFFFFFFu;
    if (heat_ratio >= 0.7f) {
        float t = (heat_ratio - 0.7f) / 0.3f;
        if (t < 0.0f)
            t = 0.0f;
        else if (t > 1.0f)
            t = 1.0f;
        float u = 1.0f - t;
        uint32_t r = (uint32_t)(int)(u * 255.0f + t * 255.0f) & 0xFF;
        uint32_t g = (uint32_t)(int)(u * 255.0f + t * 128.0f) & 0xFF;
        uint32_t bl = (uint32_t)(int)(u * 255.0f + t * 0.0f) & 0xFF;
        c = 0xFF000000u | bl << 16 | g << 8 | r;
    }
    if (shielded)
        c = 0xFFFFC0C0u;
    return c;
}

/* Shield (option 9) running: the game tints the model 0xffffc0c0 (FUN_08851d30). */
static bool oke_shielded(const Oke *o)
{
    for (int k = 0; k < o->option_slots; k++)
        if (o->option_id[k] == 9 && o->option_left[k] > 0.0f)
            return true;
    return false;
}

/* The OKE's model matrix (GU_MODEL): its place, heading and the wreck/knock-down
 * tilts (stand-ins). */
static void oke_model_matrix(const Oke *o)
{
    float p[3];
    world_pos(o->x, o->y, p);
    p[1] += o->motion.h; /* a leap (0x20e): height over the ground */
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 t = {p[0], p[1], p[2]};
    sceGumTranslate(&t);
    if (o->motion.tilt[0] != 0.0f || o->motion.tilt[1] != 0.0f) { /* a tank on a slope */
        float ax[3][3];
        oke_axes(o, ax);
        ScePspFMatrix4 m = {{ax[0][0], ax[0][1], ax[0][2], 0.0f, ax[1][0], ax[1][1], ax[1][2], 0.0f,
                             ax[2][0], ax[2][1], ax[2][2], 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}};
        sceGumMultMatrix(&m);
    } else {
        sceGumRotateY(3.14159265f - o->heading * DEG);
    }
    if (o->hp <= 0) /* stand-in for the wreck: knocked over */
        sceGumRotateZ(1.4f);
    else if (o->down_left > 0.0f && !o->rag_on) /* stand-in where the ragdoll isn't used yet */
        sceGumRotateX(-1.2f);
}

/* ---- flying debris (CFragmentMgr, scene +0x6610) ----
 * A part that breaks throws three pieces (ef_piece00-02, bullet models 57-59) from
 * its bone (FUN_088412b0 -> FUN_088f04a8); a wreck, after its blast, flies apart into
 * one fragment per bone drawn as that bone's "_b" part (FUN_088f13dc), each throwing
 * two pieces as it goes and two more that hop off where it lands. Each piece flies
 * under the stage's fragment gravity, spinning, until it meets the ground
 * (FUN_088ef87c). Fragments (not the small pieces) also hit OKEs and the
 * scenery (debris_collide). */
#define MAX_DEBRIS 256 /* FRAGMENT_MAX */
#define DEBRIS_PIECE0 0x39
typedef struct Debris {
    bool live, part; /* part: an OKE bone's or the stage's fragment (smokes, throws pieces on landing) */
    int oke, bone, piece;
    int stage; /* a stage fragment: the map's rubble model 0-2 (piece_s / m / l), else -1 */
    float pos[3], vel[3], spin[3];
    float rot[9]; /* column-major 3x3 */
    /* the Collision's boxes (CFragmentObj +0x24.. / SetOkeBoundingBox FUN_088efddc):
     * half sizes about the fragment's origin, and the damage it does to scenery (+0xb0) */
    int n_box, damage;
    float half[4][3];
    float whole[6]; /* the box round all of them in its own frame, low then high (+0xa0, +0x90) */
} Debris;
static Debris g_debris[MAX_DEBRIS];
static int g_debris_seen;   /* g_b.break_next handled */
static uint32_t g_debris_rng;
static bool g_oke_gone[MAX_OKES]; /* flew apart: no longer drawn whole */

/* Not drawn: flown apart, or taken out of the battle for leaving the field. */
static bool oke_gone(int i)
{
    return g_oke_gone[i] || g_b.oke[i].escaped;
}

static float debris_rand(void) /* 0..1 */
{
    g_debris_rng = g_debris_rng * 1664525u + 1013904223u;
    return (float)(g_debris_rng >> 8) / 16777216.0f;
}

/* FUN_088f125c: length l in a random direction (a random turn and a random pitch). */
static void debris_dir(float l, float out[3])
{
    float a = debris_rand() * 6.2831855f, lat = debris_rand() * 3.1415927f - 1.5707964f;
    out[0] = l * sinf(a) * cosf(lat);
    out[1] = l * sinf(lat);
    out[2] = l * cosf(a) * cosf(lat);
}

static Debris *debris_new(void)
{
    for (int i = 0; i < MAX_DEBRIS; i++)
        if (!g_debris[i].live) {
            memset(&g_debris[i], 0, sizeof g_debris[i]);
            g_debris[i].live = true;
            g_debris[i].rot[0] = g_debris[i].rot[4] = g_debris[i].rot[8] = 1.0f;
            g_debris[i].stage = -1;
            return &g_debris[i];
        }
    return NULL;
}

/* FUN_088f04a8: n pieces from pos with base velocity v; `hop` throws them across the
 * ground at 10-25 and up at 35, otherwise 36-43 in any direction. */
static void debris_pieces(int n, const float pos[3], const float v[3], bool hop)
{
    for (int k = 0; k < n; k++) {
        Debris *d = debris_new();
        if (!d)
            return;
        d->piece = DEBRIS_PIECE0 + (int)(debris_rand() * 3.0f) % 3;
        d->oke = d->bone = -1;
        debris_dir(12.566371f, d->spin);
        if (hop) {
            float a = debris_rand() * 6.2831855f, l = debris_rand() * 15.0f + 10.0f;
            d->vel[0] = l * sinf(a);
            d->vel[1] = 35.0f;
            d->vel[2] = l * cosf(a);
        } else {
            debris_dir(debris_rand() * 7.0f + 36.0f, d->vel);
        }
        for (int c = 0; c < 3; c++) {
            d->vel[c] += v[c];
            d->pos[c] = pos[c] + d->vel[c] / 30.0f;
        }
    }
}

/* The bone's world matrix (the OKE's model matrix times its skeleton chain). */
static bool oke_bone_world(int i, int bone, ScePspFMatrix4 *out)
{
    const Oke *o = &g_b.oke[i];
    if (!g_scene.body[i] || !o->motion.skel_ok)
        return false;
    oke_model_matrix(o);
    return okemodel_skel_bone_matrix(g_scene.body[i], o->motion.cur.root, (const float (*)[4])o->motion.cur.q,
                                     OKE_BONES, bone, out);
}

static void debris_turn(float r[9], const float w[3], float dt);

/* FUN_088f0b00: a stage fragment's box is its rubble model's and its damage the
 * table at 0x08beb110 by type (30, 60, 90). */
#define STAGE_FRAGMENT_DAMAGE 0x003E7110u
static void debris_stage_box(Debris *d)
{
    d->n_box = 1;
    memcpy(d->half[0], g_scene.piece_half[d->stage], sizeof d->half[0]);
    for (int r = 0; r < 3; r++) { /* FUN_088f0e00: round its origin */
        d->whole[r] = -d->half[0][r];
        d->whole[3 + r] = d->half[0][r];
    }
    d->damage = gamedata_available() ? (int)gamedata_word(STAGE_FRAGMENT_DAMAGE + 4u * (uint32_t)d->stage, 0)
                                     : 30 * (d->stage + 1);
}

/* CFragmentMgr FUN_088f0408 -> FUN_088f18b4 for each box of the broken scenery
 * object's state: the box is cut into cells (its size / 3.5 across, / 4 up, at least
 * one each way), and each cell throws one stage fragment from its
 * middle, moved up to 3 either way on each axis, at 50-80 in a random direction,
 * turned up when it starts within 5 of the first cell's height going down. */
static void debris_scenery(const BattleBreak *br)
{
    if (br->scenery < 0 || br->scenery >= g_b.n_scenery || br->state < 0 || br->state > 1)
        return;
    const Scenery *o = &g_b.scenery[br->scenery];
    float base[3];
    world_pos(o->x, o->y, base);
    base[1] = o->ground;
    for (int k = 0; k < o->n_box[br->state]; k++) {
        const SceneryBox *bx = &o->box[br->state][k];
        float a = o->turn + bx->yaw, c = cosf(a), sn = sinf(a);
        /* the box's axes in the world (sceGumRotateY's turn) and its middle */
        float ax[3] = {c, 0.0f, -sn}, az[3] = {sn, 0.0f, c};
        float ot = cosf(o->turn), os = sinf(o->turn);
        float mid[3] = {base[0] + ot * bx->c[0] + os * bx->c[2], base[1] + bx->c[1],
                        base[2] - os * bx->c[0] + ot * bx->c[2]};
        int nx = SDL_max(1, (int)(bx->size[0] / 3.5f)), ny = SDL_max(1, (int)(bx->size[1] * 0.25f)),
            nz = SDL_max(1, (int)(bx->size[2] / 3.5f));
        float cx = bx->size[0] / (float)nx, cy = bx->size[1] / (float)ny, cz = bx->size[2] / (float)nz;
        float lx0 = -bx->size[0] * 0.5f + cx * 0.5f, ly0 = -bx->size[1] * 0.5f + cy * 0.5f,
              lz0 = -bx->size[2] * 0.5f + cz * 0.5f;
        float first_y = mid[1] + ly0;
        for (int iy = 0; iy < ny; iy++)
            for (int ix = 0; ix < nx; ix++)
                for (int iz = 0; iz < nz; iz++) {
                    Debris *d = debris_new();
                    if (!d)
                        return;
                    float lx = lx0 + cx * (float)ix, ly = ly0 + cy * (float)iy, lz = lz0 + cz * (float)iz;
                    /* FUN_088f0b00: a stage fragment of a random type (the map's
                     * piece_s / _m / _l), turned at random, spinning at 4 pi, smoking
                     * and throwing two pieces where it lands like an OKE's part */
                    d->stage = (int)(debris_rand() * 3.0f) % 3;
                    d->part = true;
                    debris_stage_box(d);
                    d->oke = d->bone = -1;
                    float axis[3];
                    debris_dir(debris_rand() * 6.2831855f, axis);
                    debris_turn(d->rot, axis, 1.0f);
                    for (int r = 0; r < 3; r++)
                        d->pos[r] = mid[r] + ax[r] * lx + az[r] * lz + (r == 1 ? ly : 0.0f) +
                                    debris_rand() * 6.0f - 3.0f;
                    debris_dir(12.566371f, d->spin);
                    debris_dir(debris_rand() * 30.0f + 50.0f, d->vel);
                    if (d->pos[1] - first_y < 5.0f && d->vel[1] < 0.0f)
                        d->vel[1] = -d->vel[1];
                }
    }
}

static void debris_break(const BattleBreak *br)
{
    if (br->oke < 0 && br->scenery == -2) { /* a mine's pieces */
        float p[3], v[3] = {0.0f, 0.0f, 0.0f};
        world_pos(br->at[0], br->at[2], p);
        p[1] = br->at[1];
        debris_pieces(br->pieces, p, v, br->hop);
        return;
    }
    if (br->oke < 0) {
        debris_scenery(br);
        return;
    }
    int i = br->oke;
    if (i < 0 || i >= g_b.count)
        return;
    float push[3] = {br->dir[0] * 0.5f, br->dir[1] * 0.5f, br->dir[2] * 0.5f};
    ScePspFMatrix4 m;
    if (br->bone >= 0) {
        if (oke_bone_world(i, br->bone, &m))
            debris_pieces(3, &m.m[12], push, false);
        return;
    }
    /* the wreck flies apart (FUN_088f13dc) */
    const Oke *o = &g_b.oke[i];
    int n = okemodel_bone_count(g_scene.body[i]);
    float ground = 0.0f;
    if (oke_bone_world(i, 0, &m))
        ground = g_scene.land ? terrain_height(g_scene.land, m.m[12], m.m[14]) : 0.0f;
    bool any = false;
    for (int b = 0; b < n && b < 32; b++) {
        if (!oke_bone_world(i, b, &m) || okemodel_bone_part(g_scene.body[i], b) < 0)
            continue;
        Debris *d = debris_new();
        if (!d)
            break;
        any = true;
        d->part = true;
        d->oke = i;
        d->bone = b;
        d->piece = -1;
        /* CreateOkeFragments (FUN_088f13dc): the body's hit boxes on this bone (up to
         * 4) are its boxes, and it does 30 + their volume, at most 60, to scenery */
        const OkeScripts *sc = o->motion.s;
        float vol = 0.0f;
        for (int k = 0; sc && k < sc->n_boxes && d->n_box < 4; k++)
            if (sc->box[k].bone == b) {
                /* the overlap test puts each box at the origin, the bounds where it is
                 * on the bone (FUN_08a6c35c) */
                for (int r = 0; r < 3; r++) {
                    float half = fabsf(sc->box[k].s[r]) * 0.5f, lo = sc->box[k].c[r] - half, hi = sc->box[k].c[r] + half;
                    d->half[d->n_box][r] = half;
                    d->whole[r] = d->n_box ? fminf(d->whole[r], lo) : lo;
                    d->whole[3 + r] = d->n_box ? fmaxf(d->whole[3 + r], hi) : hi;
                }
                vol += sc->box[k].s[0] * sc->box[k].s[1] * sc->box[k].s[2];
                d->n_box++;
            }
        d->damage = (int)SDL_clamp(vol + 30.0f, 30.0f, 60.0f);
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++)
                d->rot[c * 3 + r] = m.m[c * 4 + r];
        memcpy(d->pos, &m.m[12], sizeof d->pos);
        debris_dir(12.566371f, d->spin);
        debris_dir(debris_rand() * 30.0f + 50.0f, d->vel);
        if (d->pos[1] - ground < 5.0f && d->vel[1] < 0.0f)
            d->vel[1] = -d->vel[1];
        for (int c = 0; c < 3; c++)
            d->vel[c] += push[c];
        debris_pieces(2, d->pos, d->vel, false);
    }
    if (any)
        g_oke_gone[i] = true;
}

/* Turns 3x3 rotation r by the angle |w| dt about the world axis w (r = R(w dt) r). */
static void debris_turn(float r[9], const float w[3], float dt)
{
    float ax = w[0] * dt, ay = w[1] * dt, az = w[2] * dt, a = sqrtf(ax * ax + ay * ay + az * az);
    if (a < 1e-6f)
        return;
    ax /= a, ay /= a, az /= a;
    float c = cosf(a), sn = sinf(a), t = 1.0f - c;
    float R[9] = {t * ax * ax + c,      t * ax * ay + sn * az, t * ax * az - sn * ay,
                  t * ax * ay - sn * az, t * ay * ay + c,      t * ay * az + sn * ax,
                  t * ax * az + sn * ay, t * ay * az - sn * ax, t * az * az + c};
    float o[9];
    for (int col = 0; col < 3; col++)
        for (int row = 0; row < 3; row++)
            o[col * 3 + row] = R[0 * 3 + row] * r[col * 3 + 0] + R[1 * 3 + row] * r[col * 3 + 1] +
                               R[2 * 3 + row] * r[col * 3 + 2];
    memcpy(r, o, sizeof o);
}

static void debris_fx(int effect, const float pos[3], const float dir[3])
{
    float e[4] = {-360, -360, 720, 720};
    if (g_scene.land)
        terrain_extent(g_scene.land, e);
    float fx = (pos[0] - e[0]) / e[2] * FIELD, fy = (pos[2] - e[1]) / e[3] * FIELD;
    float g = g_scene.land ? terrain_height(g_scene.land, pos[0], pos[2]) : 0.0f;
    BattleFx *f = &g_b.fx[g_b.fx_next++ % MAX_FX];
    *f = (BattleFx){true, effect, fx, pos[1] - g, fy, {dir[0], dir[1], dir[2]}, 0.0f, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0};
}

/* The Collision (FUN_08865a2c), a fragment against the OKEs (battle_oke_touch: its
 * hit goes to the OKE with effect 7 at the box's bone, battle_fragment_hit), then
 * against the scenery: when one of its
 * boxes, about its origin and turned with it, overlaps a standing object's box, the
 * fragment ends as on landing (FUN_088f0764 -> FUN_088f00e0: two pieces hop off,
 * where it is), effect 7 plays at it, and the object takes the fragment's damage
 * (FUN_088ef7c0, FUN_08aac39c) and may break, as from a bullet. */
static bool debris_collide(Debris *d)
{
    float e[4] = {-360, -360, 720, 720};
    if (g_scene.land)
        terrain_extent(g_scene.land, e);
    float c[3] = {(d->pos[0] - e[0]) / e[2] * FIELD, d->pos[1], (d->pos[2] - e[1]) / e[3] * FIELD};
    float ax[3][3];
    for (int a = 0; a < 3; a++) {
        const float *col = &d->rot[a * 3];
        float l = sqrtf(col[0] * col[0] + col[1] * col[1] + col[2] * col[2]);
        for (int r = 0; r < 3; r++)
            ax[a][r] = l > 1e-6f ? col[r] / l : (float)(a == r);
    }
    /* the OKEs first (the Collision's order), then the scenery */
    int oke = -1, box = -1;
    for (int k = 0; k < d->n_box && oke < 0; k++)
        oke = battle_oke_touch(&g_b, c, (const float (*)[3])ax, d->half[k], d->whole, &box);
    float v[3] = {d->vel[0], 0.0f, d->vel[2]}, zero[3] = {0.0f, 0.0f, 0.0f};
    if (oke >= 0) {
        float vel[3] = {d->vel[0] / e[2] * FIELD, d->vel[1], d->vel[2] / e[3] * FIELD};
        battle_fragment_hit(&g_b, oke, box, d->damage, vel);
        debris_pieces(2, d->pos, v, true);
        return true;
    }
    int hit = -1;
    for (int k = 0; k < d->n_box && hit < 0; k++)
        hit = battle_scenery_touch(&g_b, c, (const float (*)[3])ax, d->half[k], d->whole);
    if (hit < 0)
        return false;
    debris_pieces(2, d->pos, v, true);
    debris_fx(7, d->pos, zero);
    SDL_Log("[battle] fragment (OKE %d bone %d, stage %d) hits scenery %d for %d", d->oke, d->bone, d->stage, hit,
            d->damage);
    battle_scenery_strike(&g_b, hit, d->damage);
    return true;
}

/* One step (FUN_088ef87c for each live fragment), after the simulation's. */
static void debris_step(float dt)
{
    while (g_debris_seen < g_b.break_next) {
        if (g_b.break_next - g_debris_seen <= MAX_BREAKS)
            debris_break(&g_b.breaks[g_debris_seen % MAX_BREAKS]);
        g_debris_seen++;
    }
    for (int i = 0; i < g_b.count; i++) /* an enemy that came back (Ally Survival) is whole again */
        if (!g_b.oke[i].wrecked)
            g_oke_gone[i] = false;
    float g = terrain_fragment_gravity(battle_setup()->map, 58.8f);
    for (int i = 0; i < MAX_DEBRIS; i++) {
        Debris *d = &g_debris[i];
        if (!d->live)
            continue;
        d->vel[1] -= g * dt;
        for (int c = 0; c < 3; c++)
            d->pos[c] += d->vel[c] * dt;
        debris_turn(d->rot, d->spin, dt);
        float ground = g_scene.land ? terrain_height(g_scene.land, d->pos[0], d->pos[2]) : 0.0f;
        if (d->pos[1] <= ground) {
            if (d->part) { /* FUN_088f00e0: two pieces hop off */
                float at[3] = {d->pos[0], ground, d->pos[2]}, v[3] = {d->vel[0], 0.0f, d->vel[2]};
                debris_pieces(2, at, v, true);
            }
            d->live = false;
            continue;
        }
        if (d->part && d->n_box > 0 && debris_collide(d)) {
            d->live = false;
            continue;
        }
        if (d->part && (int)(debris_rand() * 256.0f) % 8 == 0) {
            /* smoke 0x23 at twice its size or 0x1e at three times, drifting with a tenth
             * of the fragment's speed */
            static const float still[3] = {0.0f, 0.0f, 0.0f};
            bool smoke = debris_rand() < 0.5f;
            debris_fx(smoke ? 0x23 : 0x1e, d->pos, still);
            BattleFx *f = &g_b.fx[(g_b.fx_next - 1) % MAX_FX];
            f->scale = smoke ? 2.0f : 3.0f;
            for (int c = 0; c < 3; c++)
                f->vel[c] = d->vel[c] * 0.1f;
        }
    }
}

/* Each OKE model's effect lights (CEffectLightUser at CBattleOke +0xf0, which is
 * its model's +0x50: the model is at +0xa0). A gun's muzzle flash (FUN_0884cc40)
 * plays a directional light on the shooter's own model: CLight defaults
 * (FUN_08b17cf4: type 0, diffuse and specular, ambient black), diffuse and specular
 * white (FUN_08b17ccc / FUN_08b17cd4 with -1), its direction the muzzle matrix's
 * third row (the flash's z; here the flash's direction, normalised), for the flash
 * effect's length (FUN_08b10420), fading by the time left (mode 1). The model's
 * update (FUN_08a6a030 -> FUN_08b185d0) fades them each frame; its draw turns the
 * first two on in GE lights 2 and 3 (FUN_08a6a074: PushLight with {2, 3}). */
static FxLightUser g_oke_light[MAX_OKES];
static int g_oke_light_seen; /* g_b.fx_next up to which the effects were looked at */

static Gmo *fx_model(int id);

static void oke_light_update(float dt)
{
    int from = g_oke_light_seen;
    if (g_b.fx_next - from > MAX_FX)
        from = g_b.fx_next - MAX_FX;
    for (int k = from; k < g_b.fx_next; k++) {
        const BattleFx *fx = &g_b.fx[k % MAX_FX];
        int o = fx->light_oke - 1;
        if (o < 0 || o >= g_b.count || o >= MAX_OKES)
            continue;
        Gmo *g = fx_model(fx->effect);
        float life = g ? gmo_motion_length(g) : 0.0f;
        float d[3] = {fx->dir[0], fx->dir[1], fx->dir[2]};
        float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dl > 1e-4f)
            for (int i = 0; i < 3; i++)
                d[i] /= dl;
        fx_light_play(&g_oke_light[o], life, 1, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, d, 0xFF000000u, 0xFFFFFFFFu,
                      0xFFFFFFFFu);
    }
    g_oke_light_seen = g_b.fx_next;
    for (int i = 0; i < g_b.count && i < MAX_OKES; i++)
        fx_light_update(&g_oke_light[i], dt);
}

/* PushLight / PopLight around OKE i's model. */
static void oke_light_push(int i, bool on)
{
    for (int l = 0; l < FX_LIGHTS_DRAWN; l++) {
        const FxLight *fl = i >= 0 && i < MAX_OKES ? fx_light_drawn(&g_oke_light[i], l) : NULL;
        if (!fl)
            break;
        if (!on) {
            sceGuDisable(GU_LIGHT2 + l);
            continue;
        }
        ScePspFVector3 v = {fl->pos[0], fl->pos[1], fl->pos[2]};
        sceGuEnable(GU_LIGHT2 + l);
        sceGuLight(2 + l, fl->type, fl->components, &v);
        sceGuLightColor(2 + l, GU_AMBIENT, fl->color[0]);
        sceGuLightColor(2 + l, GU_DIFFUSE, fl->color[1]);
        sceGuLightColor(2 + l, GU_SPECULAR, fl->color[2]);
    }
}

static void debris_reset(uint32_t seed)
{
    memset(g_oke_light, 0, sizeof g_oke_light);
    g_oke_light_seen = 0;
    memset(g_debris, 0, sizeof g_debris);
    memset(g_oke_gone, 0, sizeof g_oke_gone);
    g_debris_seen = 0;
    g_debris_rng = seed * 2654435761u + 1u;
}

static void draw_debris3d(void)
{
    for (int i = 0; i < MAX_DEBRIS; i++) {
        const Debris *d = &g_debris[i];
        if (!d->live)
            continue;
        ScePspFMatrix4 m = {{d->rot[0], d->rot[1], d->rot[2], 0, d->rot[3], d->rot[4], d->rot[5], 0, d->rot[6],
                             d->rot[7], d->rot[8], 0, d->pos[0], d->pos[1], d->pos[2], 1}};
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadMatrix(&m);
        if (d->stage >= 0) {
            if (g_scene.piece[d->stage])
                gmo_draw(g_scene.piece[d->stage]);
        } else if (d->part) {
            okemodel_draw_bone_part(g_scene.body[d->oke], d->bone, true);
        } else {
            Gmo *gm = bullet_model(d->piece);
            if (gm)
                gmo_draw(gm);
        }
    }
}

static void draw_oke3d(int i)
{
    const Oke *o = &g_b.oke[i];
    if (oke_gone(i))
        return;
    oke_model_matrix(o);
    float heat_ratio = o->heat_max > 0 ? (float)o->heat / (float)o->heat_max : 0.0f;
    okemodel_set_tint(g_scene.body[i], battle_oke_tint(heat_ratio, oke_shielded(o)));
    uint32_t broken = 0;
    for (int b = 0; b < OKE_BONES && b < 32; b++)
        if (o->motion.s && b < o->motion.s->n_bones && o->part_hp[b] <= 0 && part_had_armour(o, b))
            broken |= 1u << b;
    oke_light_push(i, true);
    if (o->motion.skel_ok) /* the pose blend (COkeMotion::Animate) */
        okemodel_draw_skel(g_scene.body[i], o->motion.cur.root, (const float (*)[4])o->motion.cur.q, OKE_BONES,
                           broken);
    else
        okemodel_draw_hiding(g_scene.body[i], o->motion.pose, broken);
    oke_light_push(i, false);
}

/* Each OKE's CShadowObj (CBattleOke +0x9640): put in the scene's draw list with
 * the OKE (FUN_0883d220) and taken out with it, following bone 0 (FUN_08a71338 with
 * FUN_08a6ae3c(model, 0) each frame); see shadow.c. A wreck that has flown apart has
 * none. */
static void draw_shadows3d(void)
{
    if (!g_scene.land)
        return;
    for (int i = 0; i < g_b.count; i++) {
        ScePspFMatrix4 m;
        if (oke_gone(i) || !oke_bone_world(i, 0, &m))
            continue;
        shadow_draw(g_scene.land, battle_record_body(&g_b.oke[i].rec), &m);
    }
}

/* The body's camera row (16 bytes by body id at 0x08c79118): +0 the look-at height
 * over bone 0, +4 the pitch, +8 the distance; +0xc is where the body starts fading as
 * the camera comes near (FUN_08863888). The RC view's zoom distances (0x08c79370) and
 * view turns (0x08c7937c) follow. */
#define CAMERA_TABLE 0x00475118u
#define CAMERA_RC_DIST 0x00475370u
#define CAMERA_RC_TURN 0x0047537Cu
#define CAMERA_RC_FIT 0x003D3F0Cu /* 0x08bd7f0c: view 6's framing factor by zoom */

static float ed_float(uint32_t addr, float fallback);

/* The pitch column (+4) is 0 in the EBOOT's data: a start-up function (0x088744b4)
 * stores it, one lui / ori / mtc1 / swc1 run per body (-7 to -12 degrees, looking
 * down). The port runs those instructions once, reading them from the EBOOT. */
#define CAMERA_PITCH_INIT 0x000704B4u
#define CAMERA_BODIES 37

float battle_body_cam_pitch(int body)
{
    static float pitch[CAMERA_BODIES];
    static bool done;
    if (!done && gamedata_available()) {
        done = true;
        uint32_t r[32] = {0}, f[32] = {0};
        for (uint32_t pc = CAMERA_PITCH_INIT, n = 0; n < 1024; n++, pc += 4) {
            uint32_t w = gamedata_word(pc, 0), op = w >> 26, rs = (w >> 21) & 31, rt = (w >> 16) & 31;
            uint32_t imm = w & 0xFFFFu, simm = (uint32_t)(int32_t)(int16_t)imm;
            if (op == 0 && (w & 0x3F) == 8) /* jr: the end */
                break;
            if (op == 0x0F) /* lui */
                r[rt] = imm << 16;
            else if (op == 0x0D) /* ori */
                r[rt] = r[rs] | imm;
            else if (op == 0x09) /* addiu */
                r[rt] = r[rs] + simm;
            else if (op == 0x11 && rs == 4) /* mtc1 */
                f[(w >> 11) & 31] = r[rt];
            else if (op == 0x39) { /* swc1 */
                uint32_t a = r[rs] + simm;
                if (a >= CAMERA_TABLE + 4u && (a - CAMERA_TABLE - 4u) % 16u == 0) {
                    uint32_t i = (a - CAMERA_TABLE - 4u) / 16u;
                    if (i < CAMERA_BODIES)
                        memcpy(&pitch[i], &f[rt], sizeof(float));
                }
            }
            r[0] = 0;
        }
    }
    return body >= 0 && body < CAMERA_BODIES ? pitch[body] : 0.0f;
}

/* The camera modes of the battle menu (battle_camera.c): Active, Tracking and Manual.
 * They run while no OKE is driven by the player; a battle with a manual OKE keeps the
 * chase view above (the game's RC view isn't ported). */

static float cam_ground(void *user, float x, float z)
{
    (void)user;
    return g_scene.land ? terrain_ground(g_scene.land, x, z) : 0.0f;
}

static bool cam_modes_on(void)
{
    /* FUN_0885f7a0 turns the RC view on only outside a replay (FUN_0887e454): a
     * replay of a battle with a driven OKE runs the camera modes, so the replay's
     * own camera frames film it */
    return g_b.manual_count == 0 || g.play != NULL;
}

static int cam_mode(void)
{
    int m = savedata_display_setting(BMENU_CAMERA);
    return m >= BCAM_ACTIVE && m <= BCAM_MANUAL ? m : BCAM_ACTIVE;
}

static void cam_world(BattleCamWorld *w, bool pad_on, bool paused)
{
    memset(w, 0, sizeof *w);
    for (int i = 0; i < g_b.count && i < BCAM_OKES; i++) {
        const Oke *o = &g_b.oke[i];
        BattleCamOke *c = &w->oke[i];
        c->present = true;
        c->alive = o->hp > 0 && !o->wrecked;
        /* "in action" (motion scripts 0x22-0x24, upper body 0x2a-0x2e, reactions
         * 0x57-0x60) from the port's state */
        c->busy = o->firing >= 0 || o->act == ACT_ATTACK || oke_flinching(o);
        c->team = o->side;
        c->target = o->attack_target >= 0 && o->attack_target < BCAM_OKES ? o->attack_target : -1;
        c->lock = o->locked && o->target >= 0 && o->target < BCAM_OKES ? o->target : -1;
        world_pos(o->x, o->y, c->pos);
        c->pos[1] += o->motion.h; /* a leap or a flying body's height, as the model is drawn */
        float b0[3];
        if (o->motion.skel_ok && oke_skel_bone(o->motion.s, &o->motion.cur, 0, b0))
            c->pos[1] += b0[1];
        float h = o->heading * DEG;
        c->fwd[0] = sinf(h);
        c->fwd[2] = -cosf(h);
        int body = hw_word(&o->rec, OKE_HW_BODY);
        uint32_t e = CAMERA_TABLE + 16u * (uint32_t)(body >= 0 && body <= 0x24 ? body : 0);
        c->look = ed_float(e, 2.0f);
        c->pitch = battle_body_cam_pitch(body >= 0 && body <= 0x24 ? body : 0);
        c->dist = ed_float(e + 8, 12.0f);
        float a = (o->heading + o->sight_yaw) * DEG;
        c->aim[0] = sinf(a);
        c->aim[2] = -cosf(a);
        c->updated = !o->wrecked;
        /* the place (+0x60 = +0x70): x, the ground under it plus a leap or flight, z */
        world_pos(o->x, o->y, c->place);
        c->place[1] += o->motion.h;
        /* the sight's aim point (FUN_0883b3e8): the OKE's matrix turned by the sight's
         * yaw (+0x50) and pitch (+0x54); its +0x50 row x the distance (+0x1c) + the
         * place. */
        c->sight = o->readied >= 0;
        float sp[3];
        battle_sight_point(o, sp);
        c->sight_pt[0] = c->place[0] + sp[0] - o->x;
        c->sight_pt[1] = c->place[1] + sp[1] - sim_ground(NULL, o->x, o->y) - o->motion.h;
        c->sight_pt[2] = c->place[2] + sp[2] - o->y;
    }
    w->watch = g.watch < BCAM_OKES ? g.watch : 0;
    w->countdown = g.screen == SCR_BATTLE && g.t < START_BANNER;
    w->paused = paused;
    w->pad_on = pad_on;
    if (pad_on) {
        w->held = pad_buttons();
        for (uint32_t bit = 1; bit; bit <<= 1)
            if ((w->held & bit) && pad_pressed(bit))
                w->pressed |= bit;
    }
    w->ground = cam_ground;
    if (g.play && g.screen == SCR_BATTLE) { /* FUN_0886a348(1): the replay's frames */
        Replay *r = (Replay *)g.play;
        w->replay = true;
        w->second = w->countdown ? 0 : (int)g_b.time + 1;
        w->past_end = w->second >= r->seconds + 1;
        uint32_t *f = replay_cam_at(r, w->second);
        w->frame = f ? *f : 0;
        w->frame_start = f ? replay_cam_start(r, f) : 0;
    }
    for (int i = 0; i < 3; i++)
        w->rc_dist[i] = ed_float(CAMERA_RC_DIST + 4u * (uint32_t)i, 0.0f);
    for (int i = 0; i < 7; i++)
        w->rc_turn[i] = ed_float(CAMERA_RC_TURN + 4u * (uint32_t)i, 0.0f);
    for (int i = 0; i < 3; i++)
        w->rc_fit[i] = ed_float(CAMERA_RC_FIT + 4u * (uint32_t)i, 2.0f);
}

/* The camera steps with the bodies. The game updates both once a 30 Hz frame; the
 * port's battle steps every display frame (1/60 s) and the bodies move only on the
 * steps where a 30 Hz frame passes (oke_motion_step). A camera eased every display
 * frame closed in on a body that stood still between its steps, so the player's OKE
 * shook back and forth on screen (Windows, 2026-12-20: Rotate 135 sideways direction
 * changes 52 of 58 frames, main 4). So a display frame where the battle stepped but
 * the watched body didn't move passes without a camera step, and the next step takes
 * the time of both. While the battle doesn't step (paused, before the start, the
 * slower Battle Speeds between steps) the camera steps every display frame. */

static bool camera_due(float *dt)
{
    if (*dt <= 0.0f) /* no time passes (before the first update): place it */
        return true;
    g_cam_dt += *dt;
    int i = g.watch >= 0 && g.watch < g_b.count ? g.watch : 0;
    const OkeMotion *m = &g_b.oke[i].motion;
    bool stepped = g_b.tick != g_cam_tick;
    g_cam_tick = g_b.tick;
    bool due;
    if (stepped && m->s)
        due = m->frames != g_cam_frames;
    else /* the battle stands still: the camera keeps its own 30 Hz frames */
        due = g_cam_dt >= 1.0f / 30.0f - 1e-6f;
    if (!due)
        return false;
    /* at most a few frames at once: a long gap would ease past the goal */
    *dt = g_cam_dt < 0.1f ? g_cam_dt : 0.1f;
    g_cam_dt = 0.0f;
    g_cam_frames = m->frames;
    return true;
}

/* camera_tick's request, run once the battle has stepped (camera_run, from
 * draw_battle), so the camera follows the bodies' new places in the same frame. */

/* One camera update; the view goes to the 3D scene and the sound listener. */
static void camera_tick(float dt, bool pad_on, bool paused)
{
    if (!cam_modes_on())
        return;
    g_cam_req.on = true;
    g_cam_req.dt += dt;
    if (pad_on) { /* presses and taps wait for the camera's next step */
        uint32_t held = pad_buttons();
        g_cam_req.held |= held;
        for (uint32_t bit = 1; bit; bit <<= 1)
            if ((held & bit) && pad_pressed(bit))
                g_cam_req.pressed |= bit;
    }
    g_cam_req.pad_on = pad_on;
    g_cam_req.paused = paused;
}

static void camera_tick_now(float dt, bool pad_on, bool paused)
{
    if (!cam_modes_on())
        return;
    if (!camera_due(&dt))
        return;
    BattleCamWorld w;
    cam_world(&w, pad_on, paused);
    if (pad_on) {
        w.pressed = g_cam_req.pressed;
        w.held |= g_cam_req.held;
    }
    g_cam_req.pressed = g_cam_req.held = 0;
    int mode0 = g_cam.mode;
    uint32_t frame0 = g_cam.rp.word;
    battle_camera_update(&g_cam, &w, cam_mode(), dt);
    if (w.replay && g_cam.rp.word != frame0 && g_cam.rp.word)
        SDL_Log("[replay] camera frame at %d s: type %u, OKE %u, %u s", g_cam.rp.start, g_cam.rp.word & 0xFu,
                (g_cam.rp.word >> 25) & 7u, (g_cam.rp.word >> 16) & 0x1FFu);
    if (g_cam.mode != mode0)
        SDL_Log("[camera] mode %d (%s)", g_cam.mode,
                g_cam.mode == BCAM_ACTIVE ? "Active" : g_cam.mode == BCAM_TRACKING ? "Tracking" : "Manual");
    battle_camera_view(&g_cam, g_scene.cam_eye, g_scene.cam_at, g_scene.cam_up);
    battle_camera_pull_back(g_scene.cam_eye, g_scene.cam_at, BCAM_NEAR);
    g_scene.cam_valid = true;
    sound_set_listener(g_scene.cam_eye, g_scene.cam_at);
}

/* A battle where the player drives an OKE: the game's RC view (battle_camera.c), with
 * the Change Camera View chip's last request when the driven OKE made it. */
static void update_camera(float dt)
{
    BattleCamWorld w;
    cam_world(&w, false, false);
    if (g_b.camera_from >= 0) {
        if (g_b.camera_from == w.watch)
            battle_camera_rc_chip(&g_cam, &w, g_b.camera_mode, g_b.camera_b3);
        g_b.camera_from = -1;
    }
    if (camera_due(&dt))
        battle_camera_rc_update(&g_cam, &w, dt);
    battle_camera_view(&g_cam, g_scene.cam_eye, g_scene.cam_at, g_scene.cam_up);
    battle_camera_pull_back(g_scene.cam_eye, g_scene.cam_at, BCAM_NEAR);
    g_scene.cam_valid = true;
    sound_set_listener(g_scene.cam_eye, g_scene.cam_at);
}

/* The watched OKE: L and R step through every OKE on the field; in the Manual camera
 * L and R move it, so the stick does (0x08865290: past the dead zone to the right is
 * the next, to the left the one before, and it has to come back to the middle). */
static void switch_watch(void)
{
    if (g_b.manual_count != 0 || g_b.count < 2)
        return;
    int d = 0;
    if (cam_modes_on() && cam_mode() == BCAM_MANUAL) {
        uint8_t lx, ly;
        pad_stick(&lx, &ly);
        int x = lx;
        if (abs(x - 0x80) < 0x40) /* the pad reader's dead zone */
            x = 0x80;
        if (g.stick_latch == -1) {
            if (x > 0x80) {
                g.stick_latch = 1;
                d = 1;
            }
        } else if (x >= 0x80) {
            if (g.stick_latch != 1 && x > 0x80) {
                g.stick_latch = 1;
                d = 1;
            }
        } else {
            g.stick_latch = -1;
            d = -1;
        }
        if (x == 0x80)
            g.stick_latch = 0;
    } else if (pad_pressed(PSP_CTRL_LTRIGGER)) {
        d = -1;
    } else if (pad_pressed(PSP_CTRL_RTRIGGER)) {
        d = 1;
    }
    if (!d)
        return;
    g.watch = (g.watch + (d > 0 ? 1 : g_b.count - 1)) % g_b.count;
    if (!cam_modes_on())
        g_scene.cam_valid = false;
    SDL_Log("[battle] watching %s", g.label[g.watch] ? g.label[g.watch] : "?");
}

/* The sounds that move with an OKE while they play, and each OKE's engine. */
static struct {
    struct { int handle, oke; } on[48];
    int engine[MAX_OKES];
} g_snd;

static void oke_sound_place(int oke, float out[3])
{
    const Oke *o = &g_b.oke[oke];
    world_pos(o->x, o->y, out);
    out[1] += o->motion.h;
}

/* The sim's sound events, placed at the field point (FUN_08b36cac). */
static void battle_sound(void *user, int se, int oke, float x, float y)
{
    (void)user;
    float p[3];
    if (oke >= 0 && oke < g_b.count)
        oke_sound_place(oke, p);
    else
        world_pos(x, y, p);
    int h = sound_3d_start(se, 1.0f, p, false);
    for (int i = 0; h && oke >= 0 && i < (int)SDL_arraysize(g_snd.on); i++)
        if (!sound_3d_playing(g_snd.on[i].handle)) {
            g_snd.on[i].handle = h;
            g_snd.on[i].oke = oke;
            break;
        }
}

/* Once a frame: the engines (FUN_0884fa9c, FUN_0884df08), then every battle sound's
 * place, volume and pan for where the camera is now (FUN_08b36eb0). */
static void battle_sounds_update(void)
{
    float p[3], bend;
    for (int i = 0; i < g_b.count && i < MAX_OKES; i++) {
        int se = oke_engine_sound(&g_b.oke[i], &bend);
        oke_sound_place(i, p);
        if (se < 0) {
            sound_3d_stop(g_snd.engine[i]);
            g_snd.engine[i] = 0;
        } else if (!g_snd.engine[i]) {
            g_snd.engine[i] = sound_3d_start(se, 1.0f, p, true);
        }
        sound_3d_move(g_snd.engine[i], p);
        sound_3d_bend(g_snd.engine[i], bend);
    }
    for (int i = 0; i < (int)SDL_arraysize(g_snd.on); i++)
        if (g_snd.on[i].handle && g_snd.on[i].oke < g_b.count) {
            oke_sound_place(g_snd.on[i].oke, p);
            sound_3d_move(g_snd.on[i].handle, p);
        }
    sound_3d_update();
}

/* The battle is over: what still sounds ends with it (the engines would run on). */
static void battle_sounds_end(void)
{
    for (int i = 0; i < MAX_OKES; i++)
        sound_3d_stop(g_snd.engine[i]);
    memset(&g_snd, 0, sizeof g_snd);
}

typedef struct ShotVertex {
    uint32_t color;
    float x, y, z;
} ShotVertex;

/* CBulletModelManager (Setup FUN_0889a1f4): the 61 bullet models, effect/ef_*.gmo
 * named by the pointer table at 0x08c7a498, loaded once. Each bullet row (0x28 bytes
 * at 0x08bca59c, the bullet's +0x184 row) names its head model (+0) and a second
 * model (+4, the rocket flame ef_rf_s, or ef_pl01 / ef_mfire), 0x3d none, and the
 * second model's scale (+8, float). +0x24 is a roll speed (radians a second, 12.6 for
 * the hand grenades and napalm). The models point down -z: the nose at z = 0. */
#define BULLET_MODELS 0x3d
#define BULLET_MODEL_NAMES 0x00476498u /* 0x08c7a498 */
#define BULLET_MODEL_ROWS 0x003C659Cu  /* 0x08bca59c */
#define BULLET_ROWS BATTLE_BULLET_ROWS /* 0-76: the dispensers' children 69-76 too */

static Gmo *g_bullet_gmo[BULLET_MODELS];
static bool g_bullet_tried[BULLET_MODELS];

static Gmo *bullet_model(int m)
{
    if (m < 0 || m >= BULLET_MODELS)
        return NULL;
    if (!g_bullet_tried[m]) {
        g_bullet_tried[m] = true;
        uint32_t p = gamedata_word(BULLET_MODEL_NAMES + 4u * (uint32_t)m, 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u; /* relocated pointers are offsets from the load address */
        const char *name = p ? gamedata_string(p) : NULL;
        if (name && name[0])
            g_bullet_gmo[m] = gmo_load(name);
        if (!g_bullet_gmo[m])
            SDL_Log("[battle] bullet model %d (%s) not loaded", m, name ? name : "?");
    }
    return g_bullet_gmo[m];
}

/* FUN_0881026c, CBattleBulletManager's draw: each bullet's two models with lighting
 * off, at the bullet's place, turned to its flight (the bullet's matrix +0x70) and
 * scaled (head 1, the second model by its row's +8). Returns false for a shot with
 * no model, which draw_shots3d then shows as a line. */
static bool draw_bullet3d(const Shot *s)
{
    int ids[2];
    if (s->bullet < 0 || battle_shot_models(s, ids) == 0)
        return false;
    uint32_t row = BULLET_MODEL_ROWS + (uint32_t)s->bullet * 0x28u;
    Gmo *mh = bullet_model(ids[0]), *mt = bullet_model(ids[1]);
    if (!mh && !mt)
        return false;
    float p[3];
    world_pos(s->x, s->y, p);
    p[1] = s->z; /* its height in the world: bullets fly straight, not along the ground */
    /* the flight direction (field x, height, y = world x, y, z); a rolling bullet
     * keeps the way it was launched (FUN_088125e0 turns only the others' drawn matrix
     * to their flight) */
    float z[3] = {s->vx, s->vz, s->vy}, roll = ed_float(row + 0x24, 0.0f) * s->age;
    if (roll != 0.0f && s->nose[0] * s->nose[0] + s->nose[1] * s->nose[1] + s->nose[2] * s->nose[2] > 0.0f)
        memcpy(z, s->nose, sizeof z);
    float zl = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (zl < 1e-4f)
        return true;
    for (int i = 0; i < 3; i++)
        z[i] /= zl;
    float up[3] = {0.0f, 1.0f, 0.0f};
    if (fabsf(z[1]) > 0.99f) {
        up[1] = 0.0f;
        up[2] = 1.0f;
    }
    float x[3] = {up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0]};
    float xl = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    for (int i = 0; i < 3; i++)
        x[i] /= xl;
    float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    if (roll != 0.0f) { /* turn x and y about the flight */
        float c = cosf(roll), sn = sinf(roll), nx[3], ny[3];
        for (int i = 0; i < 3; i++) {
            nx[i] = x[i] * c + y[i] * sn;
            ny[i] = y[i] * c - x[i] * sn;
        }
        memcpy(x, nx, sizeof x);
        memcpy(y, ny, sizeof y);
    }
    for (int k = 0; k < 2; k++) {
        Gmo *g = k ? mt : mh;
        if (!g)
            continue;
        float sc = k ? ed_float(row + 8, 1.0f) : 1.0f;
        ScePspFMatrix4 m = {{x[0] * sc, x[1] * sc, x[2] * sc, 0, y[0] * sc, y[1] * sc, y[2] * sc, 0, z[0] * sc,
                             z[1] * sc, z[2] * sc, 0, p[0], p[1], p[2], 1}};
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadMatrix(&m);
        gmo_draw(g);
    }
    return true;
}

#define DISPENSER_ROWS 0x003C78DCu /* 0x08bcb8dc, 0x34 each */
#define DISPENSERS 10

/* The rules take a mine's size from its model (FUN_08815948: +0x50, its bounds). */
static void mine_bounds(void)
{
    for (int i = 0; i < DISPENSERS; i++) {
        Gmo *g = bullet_model((int)gamedata_word(DISPENSER_ROWS + (uint32_t)i * 0x34u, BULLET_MODELS));
        float box[6];
        if (!g)
            continue;
        gmo_bounds(g, box);
        battle_mine_bounds(&g_b, i, box);
    }
}

/* CBattleDispenser's model (its row of 0x08bcb8dc +0 names a bullet model: the
 * ground mines ef_wjd00-04, the aerial ones ef_wkd00-04; FUN_08815948 gets it
 * through FUN_0889a1d4 and the update draws it with FUN_08b0c9a8 at the mine's
 * matrix +0x60, Shot.mine_ax: not turned at the launch). Drawn as the bullets, lighting
 * off. */
static bool draw_mine3d(const Shot *s)
{
    if (s->mine < 0 || s->mine >= DISPENSERS)
        return false;
    Gmo *g = bullet_model((int)gamedata_word(DISPENSER_ROWS + (uint32_t)s->mine * 0x34u, BULLET_MODELS));
    if (!g)
        return false;
    float p[3];
    world_pos(s->x, s->y, p);
    p[1] = s->z;
    const float (*a)[3] = s->mine_ax;
    ScePspFMatrix4 m = {{a[0][0], a[0][1], a[0][2], 0, a[1][0], a[1][1], a[1][2], 0, a[2][0], a[2][1], a[2][2], 0, p[0], p[1],
                         p[2], 1}};
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(&m);
    gmo_draw(g);
    return true;
}

/* CMissileSmokeMgr (0x100 smokes; update FUN_08961e9c / FUN_08961954, draw
 * FUN_08961f18 / FUN_08961ac4). A bullet whose row has a smoke width (+0x1c > 0, the
 * missiles and rockets) starts one at launch (FUN_08811940 -> FUN_08962040): width
 * W = +0x1c, life 0.5 s (0.2 s when W < 0.6). Each bullet update (FUN_08810024 ->
 * FUN_08961860) puts the newest point at the bullet's place moved by +0x20 along its
 * flight (behind it), with half the bullet's velocity, and every third update keeps
 * it and starts a new one (10 points at most, a ring). Each update every point but
 * the newest ages, slows to 0.9 of its speed and drifts; points past the life drop
 * off the tail, and the smoke ends when one point is left. Drawn lit by ambient only:
 * between each two points the model 0x3c (ef_msm00, 5 long down -z) placed at the
 * newer point, its z along the gap times 0.22 x the gap (x a fade over the last 0.1
 * s), x and y times (1 + age / life) x W; ambient white with alpha 1 - age / life, skipped
 * under 24 (0x08c82628). The game's smoke model is set in the constructor
 * (LAB_08961740: +0x168 = 0x3c, a point every +0x17c = 3 updates). */
#define SMOKE_MAX 64
#define SMOKE_MODEL 0x3c
#define SMOKE_ALPHA_MIN 0x0047E628u /* 0x08c82628 */

typedef MissileSmoke Smoke;

static Smoke g_smoke[SMOKE_MAX];
static uint32_t g_smoke_shot_serial[MAX_SHOTS]; /* each shot slot's bullet last update: a new one restarts */
static bool g_smoke_shot_has[MAX_SHOTS];

static void smoke_reset(void)
{
    memset(g_smoke, 0, sizeof g_smoke);
    memset(g_smoke_shot_has, 0, sizeof g_smoke_shot_has);
}

/* The bullet's smoke point (world) and half its velocity (world units a second). */
static bool smoke_point(const Shot *s, float ofs, float p[3], float v[3])
{
    float d[3] = {s->vx, s->vz, s->vy};
    float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (l < 1e-4f)
        return false;
    world_pos(s->x, s->y, p);
    p[1] = s->z;
    for (int i = 0; i < 3; i++) {
        p[i] += d[i] / l * ofs;
        v[i] = d[i] * 0.5f;
    }
    return true;
}

static void smoke_update(float dt)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot *s = &g_b.shots[i];
        bool fresh = s->live && (!g_smoke_shot_has[i] || s->serial != g_smoke_shot_serial[i]);
        if (!s->live || fresh)
            for (int k = 0; k < SMOKE_MAX; k++) /* the old bullet ended: its smoke goes on alone */
                if (g_smoke[k].live && g_smoke[k].attached && g_smoke[k].shot == i)
                    g_smoke[k].attached = false;
        g_smoke_shot_has[i] = s->live;
        g_smoke_shot_serial[i] = s->serial;
        if (!s->live || s->mine >= 0 || s->melee || s->bullet < 0 || s->bullet >= BULLET_ROWS)
            continue;
        uint32_t row = BULLET_MODEL_ROWS + (uint32_t)s->bullet * 0x28u;
        float width = ed_float(row + 0x1c, 0.0f), ofs = ed_float(row + 0x20, 0.0f), p[3], v[3];
        if (!(width > 0.0f) || !smoke_point(s, ofs, p, v))
            continue;
        Smoke *m = NULL;
        if (!fresh)
            for (int k = 0; k < SMOKE_MAX && !m; k++)
                if (g_smoke[k].live && g_smoke[k].attached && g_smoke[k].shot == i)
                    m = &g_smoke[k];
        if (!m) {
            if (!fresh)
                continue; /* no room when it started */
            for (int k = 0; k < SMOKE_MAX && !m; k++)
                if (!g_smoke[k].live)
                    m = &g_smoke[k];
            if (!m)
                continue;
            missile_smoke_start(m, i, width, p, v); /* FUN_08961768 */
            continue;
        }
        missile_smoke_add(m, p, v);
    }
    for (int k = 0; k < SMOKE_MAX; k++) /* FUN_08961954 for each smoke */
        missile_smoke_age(&g_smoke[k], dt);
}

static void draw_smoke3d(void)
{
    Gmo *g = bullet_model(SMOKE_MODEL);
    if (!g)
        return;
    int min_alpha = (int)gamedata_word(SMOKE_ALPHA_MIN, 24);
    /* FUN_08961f18: lighting on with the four lights off, so the colour is the global
     * ambient (white, the smoke's alpha) times the material's ambient; the material's
     * diffuse is black, so unlit it would add nothing. */
    sceGuEnable(GU_LIGHTING);
    for (int l = 0; l < 4; l++)
        sceGuDisable(GU_LIGHT0 + l);
    for (int k = 0; k < SMOKE_MAX; k++) {
        const Smoke *m = &g_smoke[k];
        if (!m->live)
            continue;
        int j = m->start;
        for (int n = 0; n < m->count - 1; n++, j = (j + 1) % SMOKE_POINTS) {
            int nx = (j + 1) % SMOKE_POINTS;
            float t = m->age[j] / m->life, left = m->life - m->age[j];
            float fade = left < 0.1f ? left / 0.1f : 1.0f;
            float a = SDL_clamp(1.0f - t, 0.0f, 1.0f);
            if ((int)(a * 255.0f) < min_alpha)
                continue;
            /* FUN_08961528: z along the gap, x = up x z, y = z x x */
            float z[3] = {m->pos[nx][0] - m->pos[j][0], m->pos[nx][1] - m->pos[j][1], m->pos[nx][2] - m->pos[j][2]};
            float l = sqrtf(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
            if (l <= 0.01f)
                continue;
            for (int r = 0; r < 3; r++)
                z[r] /= l;
            float x[3] = {z[2], 0.0f, -z[0]}; /* (0,1,0) x z */
            float xl = sqrtf(x[0] * x[0] + x[2] * x[2]);
            if (xl < 0.0001f) { /* straight up or down: -((1,0,0) x z) */
                x[0] = 0.0f;
                x[1] = z[2];
                x[2] = -z[1];
                xl = sqrtf(x[1] * x[1] + x[2] * x[2]);
            }
            for (int r = 0; r < 3; r++)
                x[r] /= xl;
            float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
            float w = (t + 1.0f) * m->width, zl = fade * l * 0.22f;
            ScePspFMatrix4 mm = {{x[0] * w, x[1] * w, x[2] * w, 0, y[0] * w, y[1] * w, y[2] * w, 0, z[0] * zl,
                                  z[1] * zl, z[2] * zl, 0, m->pos[nx][0], m->pos[nx][1], m->pos[nx][2], 1}};
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadMatrix(&mm);
            sceGuAmbient((uint32_t)(a * 255.0f) << 24 | 0xFFFFFFu);
            gmo_draw(g);
        }
    }
    sceGuAmbient(0xFFFFFFFFu);
    sceGuDisable(GU_LIGHTING);
}

static void draw_shots3d(void)
{
    sceGuDisable(GU_LIGHTING);
    for (int i = 0; i < MAX_SHOTS; i++)
        if (g_b.shots[i].live && g_b.shots[i].mine < 0 && !g_b.shots[i].melee)
            draw_bullet3d(&g_b.shots[i]);
        else if (g_b.shots[i].live && g_b.shots[i].mine >= 0)
            draw_mine3d(&g_b.shots[i]);
    picture_set_blend(BLEND_ALPHA);
    ShotVertex *v = sceGuGetMemory(sizeof(ShotVertex) * MAX_SHOTS * 2);
    int n = 0;
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot *s = &g_b.shots[i];
        if (!s->live)
            continue;
        int ids[2];
        if (battle_shot_models(s, ids) > 0 && (bullet_model(ids[0]) || bullet_model(ids[1])))
            continue; /* drawn as its model above (bullets 0-76, mines) */
        float a[3], b[3];
        world_pos(s->x, s->y, a);
        /* The trail: 0.05 s back along its flight, but never behind the muzzle. */
        float back = s->age < 0.05f ? s->age : 0.05f;
        world_pos(s->x - s->vx * back, s->y - s->vy * back, b);
        uint32_t c = s->owner ? 0xFF4080FF : 0xFFFFC040; /* by side */
        /* At its height in the world (the muzzle's at first). */
        v[n++] = (ShotVertex){c, a[0], s->z, a[2]};
        v[n++] = (ShotVertex){c, b[0], s->z - s->vz * back, b[2]};
    }
    if (!n)
        return;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF, n, NULL, v);
}

/* CEffectMgr (Setup FUN_08b0f91c from FUN_0885f580, Play FUN_08b0fe5c, draw
 * FUN_08b0fd5c / FUN_08b11198): the battle's 49 model effects, a pair (name, type)
 * each at 0x08c7b204 (effect/ef_mzl00.gmo ...). Each is a GMO whose motion (gmo.c)
 * animates its bones and colours; it plays once and ends with its motion
 * (FUN_08b11050). The type places it: 0 by the matrix it was played with (+z along
 * the muzzle or the bullet's flight), 1 upright at the point, 2 facing the camera
 * (the view's rotation, FUN_08b11198). Number 0x31 and up are the "fast billboard"
 * sprites (ef_fire5.gim's fire: draw_billboards3d below). Drawn lit with the lights
 * off, so a material's colour is its ambient one (white global ambient), as the
 * missile smoke (FUN_08961f18): the effects animate that colour (0x85); assumed for
 * this manager, whose draw sets no lighting itself. */
#define FX_MODELS 0x31
#define FX_TABLE 0x00477204u /* 0x08c7b204 */

static Gmo *g_fx_gmo[FX_MODELS];
static bool g_fx_tried[FX_MODELS];

static Gmo *fx_model(int id)
{
    if (id < 0 || id >= FX_MODELS)
        return NULL;
    if (!g_fx_tried[id]) {
        g_fx_tried[id] = true;
        uint32_t p = gamedata_word(FX_TABLE + 8u * (uint32_t)id, 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u;
        const char *name = p ? gamedata_string(p) : NULL;
        if (name && name[0])
            g_fx_gmo[id] = gmo_load(name);
        if (!g_fx_gmo[id])
            SDL_Log("[battle] effect %d (%s) not loaded", id, name ? name : "?");
    }
    return g_fx_gmo[id];
}

/* The "fast billboards" (CEffectMgr::Setup's second table, 0x08c7b38c: texture
 * count and names, layer records, billboards; effects 0x31 and up, Play FUN_08b10ca8,
 * draw FUN_08b108b8): each billboard has up to 4 layers, each a record (+0 texture,
 * +4 key count, +8 keys) of keys of 8 words: time, offset x y z, width, height, turn
 * (radians), colour (ABGR), blended linearly, colour byte by byte (FUN_08b06b84 /
 * FUN_08b066e4). A layer is a unit square (-0.5..0.5, the vertices at 0x08c8bf7c)
 * scaled by width and height, turned, moved by the offset, in the camera-facing
 * frame at the effect's place (FUN_08b065f8), textured and added to the picture
 * (FUN_08b10a08: blend src x alpha + dst, no depth writes). It lasts as long as its
 * longest layer (FUN_08b10940). Effect 0x31 is ef_fire5.gim's fire: four flames
 * rising and growing over 0.5 s, fading to black. */
#define FX_BILLBOARDS 0x0047738Cu /* 0x08c7b38c */
#define BB_LAYERS 4
#define BB_KEYS 8

typedef struct BbLayer {
    int keys;
    float k[BB_KEYS][7]; /* time, x, y, z, width, height, turn */
    uint32_t color[BB_KEYS];
    Picture *pic;
} BbLayer;

static BbLayer g_bb[4][BB_LAYERS];
static bool g_bb_tried;

static uint32_t bb_ptr(uint32_t p)
{
    return p >= 0x08804000u ? p - 0x08804000u : p;
}

static void bb_load(void)
{
    if (g_bb_tried)
        return;
    g_bb_tried = true;
    uint32_t cfg = FX_BILLBOARDS;
    int ntex = (int)gamedata_word(cfg, 0), nrec = (int)gamedata_word(cfg + 12, 0), nbb = (int)gamedata_word(cfg + 20, 0);
    uint32_t names = bb_ptr(gamedata_word(cfg + 4, 0)), recs = bb_ptr(gamedata_word(cfg + 16, 0));
    uint32_t bbs = bb_ptr(gamedata_word(cfg + 24, 0));
    if (ntex <= 0 || ntex > 8 || nrec <= 0 || nrec > 64 || nbb <= 0)
        return;
    Picture *tex[8] = {0};
    for (int i = 0; i < ntex; i++) {
        const char *name = gamedata_string(bb_ptr(gamedata_word(names + 4u * (uint32_t)i, 0)));
        if (name)
            tex[i] = picture_load(name);
        if (!tex[i])
            SDL_Log("[battle] billboard texture %d (%s) not loaded", i, name ? name : "?");
    }
    for (int b = 0; b < nbb && b < 4; b++)
        for (int l = 0; l < BB_LAYERS; l++) {
            int r = (int)gamedata_word(bbs + 16u * (uint32_t)b + 4u * (uint32_t)l, 0xFFFFFFFFu);
            if (r < 0 || r >= nrec)
                break; /* FUN_08b10838: a negative record ends the layers */
            uint32_t rec = recs + 12u * (uint32_t)r;
            int t = (int)gamedata_word(rec, 0), nk = (int)gamedata_word(rec + 4, 0);
            uint32_t keys = bb_ptr(gamedata_word(rec + 8, 0));
            BbLayer *L = &g_bb[b][l];
            L->pic = t >= 0 && t < ntex ? tex[t] : NULL;
            L->keys = nk < 0 ? 0 : nk > BB_KEYS ? BB_KEYS : nk;
            for (int k = 0; k < L->keys; k++) {
                for (int w = 0; w < 7; w++)
                    L->k[k][w] = ed_float(keys + 32u * (uint32_t)k + 4u * (uint32_t)w, 0.0f);
                L->color[k] = gamedata_word(keys + 32u * (uint32_t)k + 28u, 0);
            }
        }
}

/* The billboard's length: its longest layer's last key. */
static float bb_length(int b)
{
    float t = 0.0f;
    for (int l = 0; l < BB_LAYERS; l++)
        if (g_bb[b][l].keys > 0)
            t = fmaxf(t, g_bb[b][l].k[g_bb[b][l].keys - 1][0]);
    return t;
}

typedef struct BbVertex {
    float u, v;
    uint32_t color;
    float x, y, z;
} BbVertex;

/* One billboard at `p` (world), camera right `cr`, up `cu`, `age` seconds in. */
static void draw_billboard(int b, const float p[3], const float cr[3], const float cu[3], float age)
{
    for (int l = 0; l < BB_LAYERS; l++) {
        const BbLayer *L = &g_bb[b][l];
        if (L->keys <= 0 || !L->pic)
            continue;
        float k[7];
        uint32_t col;
        int j = 0;
        while (j < L->keys && age > L->k[j][0])
            j++;
        if (j == 0 || j == L->keys) { /* before the first key or past the last: that key */
            int e = j == 0 ? 0 : L->keys - 1;
            memcpy(k, L->k[e], sizeof k);
            col = L->color[e];
        } else {
            float a = (age - L->k[j - 1][0]) / (L->k[j][0] - L->k[j - 1][0]);
            for (int w = 0; w < 7; w++)
                k[w] = L->k[j - 1][w] * (1.0f - a) + L->k[j][w] * a;
            col = 0;
            for (int sh = 0; sh < 32; sh += 8) {
                float c = (float)(L->color[j - 1] >> sh & 0xFF) * (1.0f - a) + (float)(L->color[j] >> sh & 0xFF) * a;
                col |= (uint32_t)c << sh;
            }
        }
        float c = cosf(k[6]), sn = sinf(k[6]);
        static const float quad[4][4] = {{0, 0, -0.5f, 0.5f}, {0, 1, -0.5f, -0.5f}, {1, 0, 0.5f, 0.5f}, {1, 1, 0.5f, -0.5f}};
        BbVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
        if (!v)
            return;
        for (int q = 0; q < 4; q++) {
            float qx = quad[q][2], qy = quad[q][3];
            /* rows (c w, -s w) and (s h, c h), then the offset */
            float lx = qx * c * k[4] + qy * sn * k[5] + k[1];
            float ly = -qx * sn * k[4] + qy * c * k[5] + k[2];
            v[q] = (BbVertex){quad[q][0], quad[q][1], col, p[0] + cr[0] * lx + cu[0] * ly, p[1] + cr[1] * lx + cu[1] * ly,
                              p[2] + cr[2] * lx + cu[2] * ly};
        }
        picture_bind(L->pic);
        sceGuTexScale(1.0f, 1.0f);
        sceGuTexOffset(0.0f, 0.0f);
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF, 4, NULL, v);
    }
}

static void draw_billboards3d(const float cr[3], const float cu[3])
{
    bb_load();
    bool any = false;
    for (int i = 0; i < MAX_FX; i++) {
        const BattleFx *fx = &g_b.fx[i];
        int b = fx->effect - FX_MODELS;
        if (!fx->live || b < 0 || b >= 4 || fx->age > bb_length(b))
            continue;
        if (!any) {
            sceGuDisable(GU_LIGHTING);
            sceGuDisable(GU_CULL_FACE);
            sceGuEnable(GU_TEXTURE_2D);
            sceGuDepthMask(1);
            picture_set_blend(BLEND_ADD);
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            sceGumUpdateMatrix();
            any = true;
        }
        float p[3];
        world_pos(fx->x, fx->y, p);
        p[1] += fx->h;
        draw_billboard(b, p, cr, cu, fx->age);
    }
    if (any) {
        sceGuDepthMask(0);
        picture_set_blend(BLEND_ALPHA);
    }
}

/* One effect model with its axes x, y, z (world), size `sc` at `p`, `age` seconds into
 * its motion. */
static void fx_put(Gmo *g, const float x[3], const float y[3], const float z[3], float sc, const float p[3],
                   float age)
{
    ScePspFMatrix4 m = {{x[0] * sc, x[1] * sc, x[2] * sc, 0, y[0] * sc, y[1] * sc, y[2] * sc, 0, z[0] * sc,
                         z[1] * sc, z[2] * sc, 0, p[0], p[1], p[2], 1}};
    gmo_set_motion_time(g, age);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(&m);
    gmo_draw(g);
}

/* The lighting state the effects are drawn with (see CEffectMgr above): lit, the four
 * lights off, a white global ambient, no culling, no fog. Returns whether fog was on. */
static int fx_state_begin(void)
{
    sceGuEnable(GU_LIGHTING);
    for (int l = 0; l < 4; l++)
        sceGuDisable(GU_LIGHT0 + l);
    sceGuAmbient(0xFFFFFFFFu);
    sceGuDisable(GU_CULL_FACE);
    /* CEffectMgr's set-up (FUN_08b0f91c) turns every effect model's fog off
     * (FUN_08b09e78 property 2 = 0, as the sky's loader does). Fogged, the black of
     * an additive effect's square (Jamming Fog's ef_jfg00, blend 0/6/1, all of its
     * texture opaque) took the fog's colour and showed as a solid square. */
    int fogged = sceGuGetStatus(GU_FOG);
    sceGuDisable(GU_FOG);
    return fogged;
}

int battle_fx_model_count(void) { return FX_MODELS; }

bool battle_fx_model_loaded(int effect) { return fx_model(effect) != NULL; }

bool battle_fx_model_done(int effect, float age)
{
    Gmo *g = fx_model(effect);
    /* FUN_08b11050 (life FLT_MAX): a motion that doesn't repeat ends at its length; an
     * effect with no motion, or one that repeats, plays until it's stopped */
    return g && gmo_has_motion(g) && !gmo_motion_loops(g) && age >= gmo_motion_length(g);
}

void battle_fx_draw_free(const FreeFx *fx, int n)
{
    /* the camera's axes in the world: the view's rotation, inverted (transposed), as
     * CEffectMgr's draw does for type 2 (FUN_08b0fd5c: the view matrix inverted, its
     * translation cleared) */
    ScePspFMatrix4 v;
    sceGumMatrixMode(GU_VIEW);
    sceGumStoreMatrix(&v);
    const float cr[3] = {v.m[0], v.m[4], v.m[8]}, cu[3] = {v.m[1], v.m[5], v.m[9]};
    const float back[3] = {v.m[2], v.m[6], v.m[10]};
    int fogged = fx_state_begin();
    for (int i = 0; i < n; i++) {
        Gmo *g = fx_model(fx[i].effect);
        if (!g)
            continue;
        static const float ix[3] = {1, 0, 0}, iy[3] = {0, 1, 0}, iz[3] = {0, 0, 1};
        /* type 2 faces the camera; types 0 and 1 take the matrix Play was given (no
         * turn here: the identity, FUN_08b11198) */
        if (gamedata_word(FX_TABLE + 8u * (uint32_t)fx[i].effect + 4u, 0) == 2)
            fx_put(g, cr, cu, back, 1.0f, fx[i].pos, fx[i].age);
        else
            fx_put(g, ix, iy, iz, 1.0f, fx[i].pos, fx[i].age);
    }
    sceGuDisable(GU_LIGHTING);
    if (fogged)
        sceGuEnable(GU_FOG);
    sceGuDepthMask(0);
    picture_set_blend(BLEND_ALPHA);
}

_Static_assert(OKE_BONES == OKE_MAX_BONES, "the motion and the model hold as many bones");

/* The flying and hovering bodies' thrusters (CBattleOkeThruster: set up by FUN_08839ee8,
 * drawn by FUN_0883a160): effect models that play all battle long at a bone, sized, turned
 * (z, x, then y) and placed in its frame, their colour scaled by how far they are lit. */
static void draw_thrusters3d(void)
{
    for (int i = 0; i < g_b.count; i++) {
        const Oke *o = &g_b.oke[i];
        int body = battle_record_body(&o->rec);
        if (oke_gone(i) || body < 0 || body >= THRUSTER_BODIES)
            continue;
        for (int k = 0; k < OKE_THRUSTERS; k++) {
            uint32_t row = THRUSTER_TABLE + (uint32_t)body * 0x100u + (uint32_t)k * 0x40u;
            int bone = (int)gamedata_word(row, 0xFFFFFFFFu);
            ScePspFMatrix4 m;
            if (bone < 0 || o->thrust[k] <= 0.0f || !oke_bone_world(i, bone, &m))
                continue;
            Gmo *g = fx_model((int)gamedata_word(row + 4u, 0));
            if (!g)
                continue;
            float v[3][3]; /* place, turns, size */
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++)
                    v[r][c] = ed_float(row + 0x10u + 0x10u * (uint32_t)r + 4u * (uint32_t)c, r == 2 ? 1.0f : 0.0f);
            ScePspFVector3 at = {v[0][0], v[0][1], v[0][2]}, size = {v[2][0], v[2][1], v[2][2]};
            gmo_set_motion_time(g, g_b.time);
            uint32_t c = (uint32_t)(o->thrust[k] * 255.0f);
            gmo_set_tint(g, 0xFF000000u | c << 16 | c << 8 | c);
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadMatrix(&m);
            sceGumTranslate(&at);
            sceGumRotateY(v[1][1]);
            sceGumRotateX(v[1][0]);
            sceGumRotateZ(v[1][2]);
            sceGumScale(&size);
            gmo_draw(g);
            gmo_set_tint(g, 0xFFFFFFFFu);
        }
    }
}

static void draw_fx3d(void)
{
    const float *e = g_scene.cam_eye, *at = g_scene.cam_at, *up = g_scene.cam_up;
    float f[3] = {at[0] - e[0], at[1] - e[1], at[2] - e[2]};
    float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl < 1e-4f)
        return;
    for (int i = 0; i < 3; i++)
        f[i] /= fl;
    float cr[3] = {f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0]};
    float cl = sqrtf(cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2]);
    if (cl < 1e-4f)
        return;
    for (int i = 0; i < 3; i++)
        cr[i] /= cl;
    float cu[3] = {cr[1] * f[2] - cr[2] * f[1], cr[2] * f[0] - cr[0] * f[2], cr[0] * f[1] - cr[1] * f[0]};
    int fogged = fx_state_begin();
    for (int i = 0; i < MAX_FX; i++) {
        const BattleFx *fx = &g_b.fx[i];
        if (!fx->live)
            continue;
        Gmo *g = fx_model(fx->effect);
        float age = fx->age;
        if (!g || (!gmo_motion_loops(g) && age >= gmo_motion_length(g)) || (fx->life > 0.0f && age >= fx->life))
            continue;
        int type = (int)gamedata_word(FX_TABLE + 8u * (uint32_t)fx->effect + 4u, 0);
        float p[3];
        /* moved by its velocity, which its fall adds to first each frame (FUN_08b10fa0) */
        world_pos(fx->x + fx->vel[0] * age, fx->y + fx->vel[2] * age, p);
        p[1] += fx->h + fx->vel[1] * age - fx->fall * age * (age + 1.0f / 30.0f) * 0.5f;
        float x[3] = {1, 0, 0}, y[3] = {0, 1, 0}, z[3] = {0, 0, 1};
        if (type == 2) { /* the camera's right, up and back */
            memcpy(x, cr, sizeof x);
            memcpy(y, cu, sizeof y);
            for (int k = 0; k < 3; k++)
                z[k] = -f[k];
        } else if (type == 0) {
            float d[3] = {fx->dir[0], fx->dir[1], fx->dir[2]};
            float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (dl > 1e-4f) {
                for (int k = 0; k < 3; k++)
                    z[k] = d[k] / dl;
                float wu[3] = {0.0f, 1.0f, 0.0f};
                if (fabsf(z[1]) > 0.99f) {
                    wu[1] = 0.0f;
                    wu[2] = 1.0f;
                }
                x[0] = wu[1] * z[2] - wu[2] * z[1];
                x[1] = wu[2] * z[0] - wu[0] * z[2];
                x[2] = wu[0] * z[1] - wu[1] * z[0];
                float xl = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
                for (int k = 0; k < 3; k++)
                    x[k] /= xl;
                y[0] = z[1] * x[2] - z[2] * x[1];
                y[1] = z[2] * x[0] - z[0] * x[2];
                y[2] = z[0] * x[1] - z[1] * x[0];
            }
        }
        for (int k = 0; k < 3; k++) {
            x[k] *= fx->wide > 0.0f ? fx->wide : 1.0f;
            y[k] *= fx->tall > 0.0f ? fx->tall : 1.0f;
        }
        fx_put(g, x, y, z, fx->scale > 0.0f ? fx->scale : 1.0f, p, age);
    }
    draw_thrusters3d();
    sceGuDisable(GU_LIGHTING);
    if (fogged) /* the billboards (0x31 on) are a separate list: left as they were */
        sceGuEnable(GU_FOG);
    draw_billboards3d(cr, cu);
    sceGuDepthMask(0);
    /* Back to the frame's state (render.c): blending on, with the alpha function.
     * Leaving it off drew every HUD picture after this without its alpha, so the
     * see-through HUD windows came out solid black and the text blocky. */
    picture_set_blend(BLEND_ALPHA);
}

/* The stage model's scenery (FUN_08aad64c places them): each piece at its cell's
 * middle on the ground, turned 2 pi - turn x pi / 8 about the vertical. */
static void draw_scenery(void)
{
    int n;
    const TerrainProp *props = terrain_props(g_scene.land, &n);
    for (int i = 0; i < n; i++) {
        const Gmo *g = g_scene.nature[props[i].model];
        if (!g)
            continue;
        /* the object's state (CStageObject +0x64): gone ones aren't drawn */
        int si = i < MAX_SCENERY ? g_scene.prop_scenery[i] : -1;
        int state = si >= 0 && si < g_b.n_scenery ? g_b.scenery[si].state : 0;
        if (state >= 2)
            continue;
        ScePspFVector3 at = {props[i].x, terrain_height(g_scene.land, props[i].x, props[i].z), props[i].z};
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumTranslate(&at);
        sceGumRotateY(6.2831855f - (float)props[i].turn * 3.1415927f * 0.125f);
        gmo_draw_scenery(g, state);
    }
}

/* The stage's lights on the OKEs. CBattleScene's set-up (FUN_0886936c) makes the
 * parameter file's lights (directional, diffuse and specular: CLight FUN_08b17cf4,
 * diffuse from the file by FUN_08b17ccc, ambient left black and specular white, the
 * direction copied as the position) and the scene's draw (FUN_08b214d4) sets the
 * stage's ambient as the GE's global ambient (FUN_08b17bb8). Each OKE's draw
 * (FUN_08a6a074) turns its lights on around the model (CEntryLightUser::PushLight
 * FUN_08b180c0 / PopLight FUN_08b181b0). The OKE materials are white in ambient and
 * diffuse, so the stage's light shades the paint; the polish (specular) adds the
 * shine. */
static void oke_lights_on(void)
{
    const TerrainLights *lt = terrain_lights(g_scene.land);
    if (!lt)
        return;
    sceGuEnable(GU_LIGHTING);
    sceGuAmbient(lt->ambient);
    sceGuColorMaterial(0);
    for (int l = 0; l < 2; l++) {
        if (!lt->on[l]) {
            sceGuDisable(GU_LIGHT0 + l);
            continue;
        }
        ScePspFVector3 dir = {lt->dir[l][0], lt->dir[l][1], lt->dir[l][2]};
        sceGuEnable(GU_LIGHT0 + l);
        sceGuLight(l, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &dir);
        sceGuLightColor(l, GU_AMBIENT, 0xFF000000u);
        sceGuLightColor(l, GU_DIFFUSE, lt->diffuse[l]);
        sceGuLightColor(l, GU_SPECULAR, 0xFFFFFFFFu);
    }
}

static void oke_lights_off(void)
{
    sceGuDisable(GU_LIGHT0);
    sceGuDisable(GU_LIGHT1);
    sceGuDisable(GU_LIGHTING);
    sceGuLightMode(0);
}

static void draw_scene3d(void)
{
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(BCAM_FOV_DEG, BCAM_ASPECT, BCAM_NEAR, BCAM_FAR);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = {g_scene.cam_eye[0], g_scene.cam_eye[1], g_scene.cam_eye[2]};
    ScePspFVector3 at = {g_scene.cam_at[0], g_scene.cam_at[1], g_scene.cam_at[2]};
    ScePspFVector3 up = {g_scene.cam_up[0], g_scene.cam_up[1], g_scene.cam_up[2]};
    sceGumLookAt(&eye, &at, &up);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(1);
    /* The frame's reset state (render.c), which the game's 2D windows also go back to
     * (FUN_088c8784 and others): linear between mipmap levels when shrinking, linear
     * when growing. The game's GMO texture set-up (FUN_08b581c4) changes it only for
     * a material with its own filter flag (0x400); the port doesn't read that flag. */
    sceGuTexFilter(7, 1);
    sceGuTexFunc(0, 1);
    /* The sky model around the camera, behind everything. */
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(1);
    fill_rect(0, 0, 480, 272, 0xFF000000);
    /* CCelestialSphere (FUN_088a009c) and CDistantLandscape (FUN_088c35b8) set their
     * matrix once, a scale of 0.75 at the world's origin, and their updates
     * (FUN_088a0334, FUN_088c3a58) only copy it to the models: neither follows the
     * camera. */
    static const ScePspFVector3 k_backdrop_scale = {0.75f, 0.75f, 0.75f};
    if (g_scene.sky) {
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumScale(&k_backdrop_scale);
        gmo_draw(g_scene.sky);
    }
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    /* The stage's fog (CBattleScene FUN_0886936c copies the parameter file's fog into
     * the scene, FUN_08b214d4 sets it each frame, and the land's draw FUN_08927090
     * turns GU_FOG on when the stage has it; the effects that turn it off put it back
     * on after, FUN_08a9d854, so it stays on for the rest of the 3D scene). */
    const TerrainFog *fog = terrain_fog(g_scene.land);
    if (fog) {
        stage_fog(fog);
        sceGuEnable(GU_FOG);
    }
    for (int k = 0; k < 3; k++) /* with the stage's fog (FUN_088c3bb8 turns it on for them) */
        if (g_scene.distant[k]) {
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            sceGumScale(&k_backdrop_scale);
            gmo_draw(g_scene.distant[k]);
        }
    terrain_draw(g_scene.land);
    draw_scenery();
    draw_shadows3d();
    oke_lights_on();
    for (int i = 0; i < g_b.count; i++)
        draw_oke3d(i);
    draw_debris3d();
    oke_lights_off();
    draw_shots3d();
    draw_smoke3d();
    picture_set_blend(BLEND_ALPHA);
    draw_fx3d();
    sceGuDisable(GU_FOG);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFilter(7, 1); /* back to the frame's reset state (render.c) */
}

void battle_preview_draw(const float eye[3], const float at[3], const float up[3], int x, int y, int w, int h,
                         void (*models)(void *user), void *user)
{
    sceGuViewport(2048 - 240 + x + w / 2, 2048 - 136 + y + h / 2, w, h);
    sceGuScissor(x, y, w, h);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(BCAM_FOV_DEG, (float)w / (float)h, BCAM_NEAR, BCAM_FAR);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 e = {eye[0], eye[1], eye[2]}, a = {at[0], at[1], at[2]}, u = {up[0], up[1], up[2]};
    sceGumLookAt(&e, &a, &u);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(1);
    sceGuTexFilter(7, 1);
    sceGuTexFunc(0, 1);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(1);
    fill_rect(x, y, w, h, 0xFF000000);
    static const ScePspFVector3 k_backdrop_scale = {0.75f, 0.75f, 0.75f};
    if (g_scene.sky) {
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumScale(&k_backdrop_scale);
        gmo_draw(g_scene.sky);
    }
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    const TerrainFog *fog = terrain_fog(g_scene.land);
    if (fog) {
        stage_fog(fog);
        sceGuEnable(GU_FOG);
    }
    for (int k = 0; k < 3; k++)
        if (g_scene.distant[k]) {
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            sceGumScale(&k_backdrop_scale);
            gmo_draw(g_scene.distant[k]);
        }
    if (g_scene.land)
        terrain_draw(g_scene.land);
    draw_scenery();
    sceGuDisable(GU_FOG);
    if (models) {
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        models(user);
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFilter(7, 1);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
}

float battle_ground_height(float x, float z) { return cam_ground(NULL, x, z); }

void battle_oke_world_pos(int index, float out[3])
{
    const Oke *o = &g_b.oke[index];
    world_pos(o->x, o->y, out);
    out[1] += o->motion.h; /* a leap: height over the ground */
}

int battle_record_body(const OkeDataBase *rec) { return hw_word(rec, OKE_HW_BODY); }

/* ---- HUD ----
 * CIndicatorBase windows: a table of 12-byte entries {u, v, x, y, w, h} at
 * 0x08bf1788 (drawn by FUN_08901428; the getters FUN_089011d8 / FUN_0890126c /
 * FUN_08901300 / FUN_08901394 return x, y, w, h). Each window is the rectangle at
 * (u, v) of the full-screen atlas bs_wind0, drawn at (x, y); only window 6 has u
 * different from x. The status window (2) holds the gauges drawn by FUN_089104fc
 * (HP, bs_hpguage), FUN_089106ac (heat, bs_htguage) and FUN_08910860 (energy,
 * bs_enguage): 130 pixels for 1000/1000, positions at 0x003f0514 and heights at
 * 0x003f0508, relative to the window. Numbers come from the EBOOT at run time,
 * with the values below as fall-backs. */
#define HUD_WINDOWS 0x003ED788u
#define HUD_GAUGE_POS 0x003F0514u
#define HUD_GAUGE_H 0x003F0508u

/* The windows by their CIndicatorWnd member (FUN_08916788 draws each member when its
 * window shows). */
enum {
    WND_TIME,        /* CIndicatorTime */
    WND_RADAR,       /* CIndicatorRadar: the OKE radar (setting 0) or the map (1) */
    WND_STATUS,      /* CIndicatorStatus, CIndicatorAction, CIndicatorFriend */
    WND_WEAPON,      /* CIndicatorWeapon, CIndicatorWeaponName */
    WND_FRIEND,      /* the strip under the status window; shows with it */
    WND_CHIPS_C3,    /* CIndicatorPgChipArea, CPU class 3 */
    WND_CHIPS,       /* CIndicatorPgChipArea, CPU classes 0-2 */
    WND_CONSOLE,     /* CIndicatorPgChipConsole */
    WND_DAMAGE,      /* CIndicatorDamageConsole */
    WND_COUNTER,     /* CIndicatorCounterChannel */
    WND_STATUS2,     /* shows with the status window */
    WND_COUNT
};

typedef struct HudRect {
    int x, y, w, h, u, v;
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
    static const int16_t k_fallback[WND_COUNT][6] = {
        {361, 0, 361, 0, 119, 19},  {0, 156, 0, 156, 89, 96}, {89, 223, 89, 223, 302, 29},
        {402, 180, 402, 180, 78, 71}, {0, 252, 0, 252, 480, 20}, {0, 0, 0, 0, 126, 84},
        {10, 0, 0, 0, 120, 84},     {0, 85, 0, 85, 117, 69},  {365, 19, 365, 19, 115, 68},
        {132, 0, 132, 0, 217, 84},  {100, 195, 100, 195, 268, 28}};
    uint32_t a = HUD_WINDOWS + (uint32_t)i * 12;
    const int16_t *f = k_fallback[i];
    return (HudRect){ed_short(a + 4, f[2]), ed_short(a + 6, f[3]), ed_short(a + 8, f[4]),
                     ed_short(a + 10, f[5]), ed_short(a, f[0]), ed_short(a + 2, f[1])};
}

static void draw_hud_window(int i)
{
    Picture *atlas = pic("parts/bs/bs_wind0.gim");
    HudRect r = hud_window(i);
    if (atlas && r.w > 0)
        picture_draw_rect(atlas, r.x, r.y, 0, r.u, r.v, r.w, r.h, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* Which windows show (CIndicatorWnd, FUN_08916cb8 with the switch FUN_08915454).
 *
 * A window first has to be unlocked. CBattleDisplayMngr (FUN_0882c210) makes a mask
 * with bit k set when menu-limit word 0x70 + k is on (CLimitData filled by
 * FUN_0893b5f4 from CMenuLimitDataBase +0x1C0), and CIndicatorWnd's create
 * (FUN_089161ec) takes bit 3 for the time, 1 for the radar, 4 for the status and
 * weapon windows, 7 for the chip window, 8, 9 and 10 for the console, damage and
 * counter windows. The story's scripts switch the words on as it goes (Battle Mode
 * has them all on), so early missions show only some windows.
 *
 * An unlocked window then shows unless its display setting (the save's words at
 * +0x40C08, all 0 in a new save) equals the "off" value of the table at 0x08bf539c
 * (-1 for the windows that have no setting). The chip window is window 5 for a CPU
 * of class 3 and window 6 for the others. The base draws the friend strip (4) when
 * the status window shows (FUN_089010ec copies window 2's flag to 4).
 *
 * Not read: the mode mask at 0x08bce418 and the 0x107F mask of FUN_0882c210's last
 * argument (the bits used here are inside the mode masks). */
#define HUD_UNLOCK_WORD 0x70
#define HUD_OFF_VALUES 0x003F139Cu /* 0x08bf539c */
#define CPU_CLASS_TABLE 0x003D1F68u /* 0x08bd5f68, FUN_088566ec */

static int hud_off_value(int w)
{
    static const int k_off[WND_COUNT] = {-1, 2, 1, 1, -1, 1, 1, 1, 1, 1, -1};
    return (int)gamedata_word(HUD_OFF_VALUES + 4u * (uint32_t)w, (uint32_t)k_off[w]);
}

/* The CPU's class 0-3 (4: none) from the table at 0x08bd5f68 (FUN_088566ec). */
static int hud_cpu_class(const Oke *me)
{
    int cpu = oke_cpu_part(&me->rec);
    int cls = cpu >= 0 && cpu < 8 ? (int)gamedata_word(CPU_CLASS_TABLE + 4u * (uint32_t)cpu, 4) : 4;
    return cls >= 0 && cls <= 3 ? cls : 4;
}

static int hud_setting(int w, const Oke *me, bool unlocked)
{
    int off = hud_off_value(w);
    if (!unlocked)
        return off;
    int cls = hud_cpu_class(me);
    switch (w) {
    case WND_TIME: return savedata_display_setting(3);
    case WND_RADAR: return savedata_display_setting(1);
    case WND_STATUS: case WND_WEAPON: case WND_STATUS2: return savedata_display_setting(4);
    case WND_FRIEND: return 1;
    case WND_CHIPS_C3: return cls == 3 ? savedata_display_setting(7) : off;
    case WND_CHIPS: return cls >= 0 && cls <= 2 ? savedata_display_setting(7) : off;
    case WND_CONSOLE: return savedata_display_setting(8);
    case WND_DAMAGE: return savedata_display_setting(9);
    case WND_COUNTER: return savedata_display_setting(10);
    }
    return off;
}

static void hud_windows(const Oke *me, bool shown[WND_COUNT], int *radar_mode)
{
    static const int k_bit[WND_COUNT] = {3, 1, 4, 4, -1, 7, 7, 8, 9, 10, 4};
    int setting[WND_COUNT];
    for (int w = 0; w < WND_COUNT; w++) {
        bool unlocked = k_bit[w] < 0 || savedata_menu_limit(HUD_UNLOCK_WORD + k_bit[w]) != 0;
        setting[w] = hud_setting(w, me, unlocked);
        shown[w] = setting[w] != hud_off_value(w);
    }
    shown[WND_FRIEND] = shown[WND_STATUS];
    *radar_mode = setting[WND_RADAR];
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
    return bcam_project(g_scene.cam_eye, g_scene.cam_at, g_scene.cam_up, p, sx, sy);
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
    HudRect w = hud_window(WND_FRIEND);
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
        if (marks) { /* palette 1 for team 0, as the status mark (FUN_08904520) */
            picture_set_palette(marks, (me->side & 1) == 0);
            picture_draw_ex(marks, rx, ry + 1, 0, 16, 18, mu, mv, 16, 18, BLEND_ALPHA,
                            o->hp > 0 ? 0xFFFFFFFF : 0xFF808080, 0, 0, 0, 0);
            picture_set_palette(marks, -1);
        }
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
    /* The battle menu's Time Display (display setting 3, window 0's +0xD0): 0 shows the
     * time left (FUN_0885fc00), anything else the time gone, (int)(limit x 10) -
     * (int)(left x 10) (FUN_0885fc20, chosen in FUN_08915a50); the digit places stay
     * the limit's (FUN_08911080). */
    if (savedata_display_setting(3) != 0)
        tenths = limit - tenths;
    int places = 0;
    for (int v = limit / 10; v > 0; v /= 10)
        places++;
    if (places < 1)
        places = 1;
    int cw = ed_byte(TIME_CELLS + 2, 17), ch = ed_byte(TIME_CELLS + 3, 10);
    int dot_w = ed_byte(TIME_CELLS + 40 + 2, 17);
    HudRect w = hud_window(0);
    int x = w.x + (w.w - ((places + 2) * cw + dot_w + 2)) / 2, y = w.y + (w.h - ch) / 2;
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

/* CIndicatorMarker (FUN_089048b0; draw FUN_089056a0): a badge over the OKEs on
 * screen, 1.5 above their position. Team colours are bs_mark1's palettes (1 for an
 * even team, FUN_0890552c; red for the opponent, blue for yours), each with a
 * one-pixel black shadow (FUN_08904cd0: 13 x 15 at -7, -23), and the member's number
 * from bs_font0 (FUN_08904e68: 7 x 5 at -4, -18, cut at u = 0x08bf2c2c[member],
 * v = 10). The marker's OKE is the scene's current OKE (SetBattleOke FUN_08915500 <-
 * GetCurrentOke +0xd4b9c), the port's watched one. Two passes, the opponents then the
 * marker's team: all badges, then all numbers. Both leave out the watched OKE's lock
 * target (+0x24 = +0x9f74, drawn last with bs_mark0) and the scene's pad OKE
 * (FUN_0885fd78: offline the first OKE given the pad, FUN_0885fe38; in Network Play
 * this PC's, FUN_0885fdc4; either only while it isn't wrecked, +0xb6a8). So the
 * watched OKE has a badge of its own unless the player drives it, and over it the
 * team pass draws bs_mark3 (bs part 0x1d, FUN_08904d9c: 28 x 4 at -14, -13, shadow
 * at +1, +1) between its badges and its numbers: the entry whose OKE index is the
 * watched OKE's own (vtable +0x14 = FUN_0883d530, +0x9f70). The marker's range check
 * (the watched OKE's +0x9f8c) and the ring at the target's feet aren't ported. */
#define MARKER_DIGIT_U 0x003EEC2Cu /* 0x08bf2c2c */

/* The badge's anchor on screen (FUN_08905550 / FUN_08905574 cut the far and the off
 * screen ones; the port keeps its own screen box). */
static bool marker_at(const Oke *o, int *x, int *y)
{
    float p[3], sx, sy;
    world_pos(o->x, o->y, p);
    p[1] += o->motion.h + g_scene.top[o->index] + 1.5f;
    if (!project(p, &sx, &sy) || sx < -16 || sx > 496 || sy < 0 || sy > 300)
        return false;
    *x = (int)sx;
    *y = (int)sy;
    return true;
}

static void marker_badge(const Oke *o, Picture *badge, int x, int y)
{
    picture_set_palette(badge, (o->side & 1) == 0);
    picture_draw_ex(badge, x - 6, y - 22, 0, 13, 15, 0, 0, 13, 15, BLEND_ALPHA, 0xFF000000, 1, 1, 0, 0);
    picture_draw_ex(badge, x - 7, y - 23, 0, 13, 15, 0, 0, 13, 15, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_set_palette(badge, -1);
}

static void marker_number(const Oke *o, int x, int y)
{
    Picture *font = pic("parts/bs/bs_font0.gim");
    int m = SDL_clamp(o->member, 0, 2);
    int u = (int16_t)ed_short(MARKER_DIGIT_U + 2u * (uint32_t)m, (int16_t)(8 + 8 * m));
    if (font)
        picture_draw_ex(font, x - 4, y - 18, 0, 7, 5, u, 10, 7, 5, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

/* The scene's pad OKE as FUN_0885fd78 returns it: -1 once it's wrecked. */
static int marker_pad_oke(void)
{
    if (g.pad_oke < 0 || g.pad_oke >= g_b.count || g_b.oke[g.pad_oke].wrecked)
        return -1;
    return g.pad_oke;
}

static void draw_markers(const Oke *me)
{
    Picture *badge = pic("parts/bs/bs_mark1.gim"), *locked = pic("parts/bs/bs_mark0.gim");
    const Oke *target = me->target >= 0 && me->target < g_b.count && me->locked ? &g_b.oke[me->target] : NULL;
    int pad = marker_pad_oke(), side[MAX_OKES];
    bool shown[MAX_OKES];
    for (int i = 0; i < g_b.count && i < MAX_OKES; i++) {
        side[i] = g_b.oke[i].side;
        shown[i] = oke_alive(&g_b.oke[i]);
    }
    for (int pass = 0; pass < 2; pass++) { /* the opponents first, then team-mates */
        int pick[MAX_OKES], list[MAX_OKES], xs[MAX_OKES], ys[MAX_OKES], n = 0, self = -1, me_at;
        int count = battle_marker_pick(g_b.count, side, shown, g.watch, target ? me->target : -1, pad, pass,
                                       pick, &me_at);
        for (int k = 0; k < count; k++)
            if (marker_at(&g_b.oke[pick[k]], &xs[n], &ys[n])) {
                if (k == me_at)
                    self = n;
                list[n++] = pick[k];
            }
        if (!badge)
            continue;
        for (int k = 0; k < n; k++)
            marker_badge(&g_b.oke[list[k]], badge, xs[k], ys[k]);
        Picture *mark = self >= 0 ? pic("parts/bs/bs_mark3.gim") : NULL;
        if (mark) {
            int x = xs[self], y = ys[self];
            picture_set_palette(mark, (me->side & 1) == 0);
            picture_draw_ex(mark, x - 13, y - 12, 0, 28, 4, 0, 0, 28, 4, BLEND_ALPHA, 0xFF000000, 1, 1, 0, 0);
            picture_draw_ex(mark, x - 14, y - 13, 0, 28, 4, 0, 0, 28, 4, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
            picture_set_palette(mark, -1);
        }
        for (int k = 0; k < n; k++)
            marker_number(&g_b.oke[list[k]], xs[k], ys[k]);
    }
    int x, y;
    if (target && oke_alive(target) && locked && marker_at(target, &x, &y)) {
        marker_badge(target, locked, x, y);
        marker_number(target, x, y);
    }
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
        char item[96] = "";
        /* the port's keyboard prompts (key_prompt.h): the keys, not the PSP's names */
        static const int k_key[10] = {KEY_UP,     KEY_DOWN,  KEY_RIGHT,    KEY_LEFT,   KEY_CIRCLE,
                                      KEY_CROSS,  KEY_TRIANGLE, KEY_SQUARE, KEY_L,      KEY_R};
        for (int b = 0; b < 10; b++)
            if (bits & (1 << b)) {
                char label[48];
                const char *name = key_prompt_pc() && key_prompt_label(k_key[b], label, sizeof label) ? label : k_btn[b];
                snprintf(item + strlen(item), sizeof item - strlen(item), "%s%s", item[0] ? "+" : "", name);
            }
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

/* CIndicatorFont (FUN_08903234 / FUN_08903708), style 0: 8 x 8 cells of bs_font0,
 * ASCII 0x20-0x5F by the cell table at 0x08bf2360 (u, v), in the colour of the
 * indicator colour table (0x08bf228c, FUN_0890306c). Align 1 ends the text at x. */
#define FONT_CELLS 0x003EE360u /* 0x08bf2360 */
#define HUD_COLORS 0x003EE28Cu /* 0x08bf228c */

static uint32_t hud_color(int i)
{
    static const uint32_t k_colors[8] = {0xFF7BEFA5, 0xFF7474FF, 0xFFFFE266, 0xFFFF8551,
                                         0xFF0000B3, 0xFFFFFFFF, 0xFF4C4CB8, 0xFF000000};
    return gamedata_word(HUD_COLORS + 4u * (uint32_t)i, i < 8 ? k_colors[i] : 0xFFFFFFFF);
}

static void hud_text(const char *s, int x, int y, bool right, int color)
{
    Picture *font = pic("parts/bs/bs_font0.gim");
    if (!font)
        return;
    int n = (int)strlen(s);
    if (right)
        x -= 8 * n;
    for (int i = 0; i < n; i++, x += 8) {
        unsigned c = (uint8_t)s[i];
        if (c < 0x20 || c >= 0x60)
            c = 0x20;
        c -= 0x20;
        int u = ed_byte(FONT_CELLS + 4u * c, (uint8_t)(c % 16 * 8));
        int v = ed_byte(FONT_CELLS + 4u * c + 1, (uint8_t)(c / 16 * 8));
        picture_draw_rect(font, x, y, 0, u, v, 8, 8, BLEND_ALPHA, hud_color(color), 0, 0);
    }
}

/* ---- CIndicatorFont styles 1 and 2, and the status, action, weapon and console
 * indicators ----
 * CIndicatorFont queues each string and draws the queue last (FUN_08903708 ->
 * FUN_08903890): style 0 in 8 x 8 cells (0x08bf2360, u v), styles 1 and 2 in cells
 * of their own width (0x08bf2460 / 0x08bf2560: u, v, w, h), standing on y + 8.
 * Align 1 ends the text at x. The characters are ASCII 0x20-0x5F; anything else is a
 * blank cell (FUN_08903eb8). Text is read from the EBOOT at run time. */
#define FONT_CELLS1 0x003EE460u /* 0x08bf2460 */
#define FONT_CELLS2 0x003EE560u /* 0x08bf2560 */

typedef struct HudText {
    char s[40];
    int16_t x, y;
    uint8_t style, align, color;
} HudText;

static HudText g_hud_text[96]; /* port: room for every window's lines */
static int g_hud_texts;

/* FUN_08903234: queue a string. */
static void hud_text_queue(const char *s, int x, int y, int style, int align, int color)
{
    if (g_hud_texts >= (int)SDL_arraysize(g_hud_text) || !s || !s[0])
        return;
    HudText *t = &g_hud_text[g_hud_texts++];
    snprintf(t->s, sizeof t->s, "%s", s);
    t->x = (int16_t)x;
    t->y = (int16_t)y;
    t->style = (uint8_t)style;
    t->align = (uint8_t)align;
    t->color = (uint8_t)color;
}

static int hud_glyph(unsigned char c)
{
    return c >= 0x20 && c < 0x60 ? c - 0x20 : 0;
}

/* FUN_08903984 / FUN_08903a40 (style 0), FUN_08903b08 / FUN_08903bf0 (1),
 * FUN_08903ce0 / FUN_08903dc8 (2). */
static void hud_text_draw(const HudText *t)
{
    Picture *font = pic("parts/bs/bs_font0.gim");
    if (!font)
        return;
    int n = (int)strlen(t->s);
    uint32_t col = hud_color(t->color);
    if (t->style == 0) {
        int x = t->align ? t->x - 8 * n : t->x;
        for (int i = 0; i < n; i++, x += 8) {
            int c = hud_glyph((unsigned char)t->s[i]);
            int u = ed_byte(FONT_CELLS + 4u * (uint32_t)c, (uint8_t)(c % 16 * 8));
            int v = ed_byte(FONT_CELLS + 4u * (uint32_t)c + 1, (uint8_t)(c / 16 * 8));
            picture_draw_rect(font, x, t->y, 0, u, v, 8, 8, BLEND_ALPHA, col, 0, 0);
        }
        return;
    }
    uint32_t table = t->style == 1 ? FONT_CELLS1 : FONT_CELLS2;
    int x = t->x;
    for (int k = 0; k < n; k++) {
        int i = t->align ? n - 1 - k : k;
        int c = hud_glyph((unsigned char)t->s[i]);
        uint32_t a = table + 4u * (uint32_t)c;
        int u = ed_byte(a, (uint8_t)(c % 16 * 8)), v = ed_byte(a + 1, (uint8_t)(c / 16 * 8));
        int w = ed_byte(a + 2, 8), h = ed_byte(a + 3, 8);
        if (t->align)
            x -= w;
        picture_draw_rect(font, x, t->y - h + 8, 0, u, v, w, h, BLEND_ALPHA, col, 0, 0);
        if (!t->align)
            x += w;
    }
}

static void hud_text_flush(void)
{
    for (int i = 0; i < g_hud_texts; i++)
        hud_text_draw(&g_hud_text[i]);
    g_hud_texts = 0;
}

/* A string the EBOOT points to from a table of pointers (relocated as offsets from
 * the load address); "" when the game files aren't there. */
static const char *ed_string_at(uint32_t ptr_table, int index, char *out, size_t n)
{
    out[0] = 0;
    uint32_t p = gamedata_word(ptr_table + 4u * (uint32_t)index, 0);
    if (!p)
        return out;
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    size_t i = 0;
    for (; i + 1 < n; i++) {
        uint8_t c = ed_byte(p + (uint32_t)i, 0);
        if (!c)
            break;
        out[i] = (char)c;
    }
    out[i] = 0;
    return out;
}

/* A string stored in the EBOOT itself (a printf format, for one). */
static const char *ed_string(uint32_t addr, char *out, size_t n)
{
    size_t i = 0;
    for (; i + 1 < n; i++) {
        uint8_t c = ed_byte(addr + (uint32_t)i, 0);
        if (!c)
            break;
        out[i] = (char)c;
    }
    out[i] = 0;
    return out;
}

static int team_alive_count(int side)
{
    int n = 0;
    for (int i = 0; i < g_b.count; i++)
        n += g_b.oke[i].side == side && oke_alive(&g_b.oke[i]);
    return n;
}

/* CIndicatorStatus (create FUN_089101bc, update FUN_089103c0, draw FUN_08910468), in
 * window 2, in this order:
 *   - the bs_warning marks (FUN_08910ac8), one row per live OKE of the watched OKE's
 *     team, at most 3 (CIndicatorWnd FUN_08915790 with FUN_0881f400); each row is two
 *     pieces of the table at 0x08bf4520 (u, v, x, y, w, h: six words), only while the
 *     OKE is alive (+0xb6a8);
 *   - "HP", "HEAT", "ENER" (strings at 0x08c7f5d0) in font style 0, colour 5, at
 *     0x08c7f5dc (FUN_089109dc);
 *   - the HP, heat and energy gauges (draw_gauge);
 *   - the OKE's name (FUN_089eebc0) at (+0x6C, +0x15), font 0, 5 / 10 x 12, white
 *     (FUN_08910d5c);
 *   - its member mark from bs_memark0, 23 x 25 at (+0x3F, +1), cut at 0x08bf44fa by
 *     member, in palette 1 for team 0 (FUN_08910bec). */
#define STATUS_WARN 0x003F0520u    /* 0x08bf4520 */
#define STATUS_LABELS 0x0047B5D0u  /* 0x08c7f5d0 */
#define STATUS_LABEL_POS 0x0047B5DCu /* 0x08c7f5dc */
#define STATUS_MARKS 0x003F04FAu   /* 0x08bf44fa */

/* oke_parts.h (not included: its OKE_OPTIONS is the part count, not the slots) */
const char *oke_body_name(int body);

static void card_name(const OkeDataBase *rec, char *out, size_t n)
{
    size_t len = strnlen((const char *)rec->header + 4, 0x1C), k = 0;
    for (size_t i = 0; i < len && k + 1 < n; i++) {
        unsigned char c = rec->header[4 + i];
        out[k++] = c < 0x20 || c >= 0x7F ? '?' : (char)c;
    }
    out[k] = 0;
    if (!out[0]) {
        int32_t body;
        memcpy(&body, rec->hardware + 0x240, sizeof body);
        const char *b = oke_body_name(body);
        snprintf(out, n, "%s", b ? b : "");
    }
}

static void draw_status(const Oke *me)
{
    HudRect w = hud_window(WND_STATUS);
    bool alive = oke_alive(me);
    Picture *warn = pic("parts/bs/bs_warning.gim");
    int rows = SDL_min(team_alive_count(me->side), 3);
    static const int k_warn[3][2][6] = {{{0, 0, 8, 11, 22, 5}, {44, 6, 272, 11, 22, 5}},
                                        {{22, 0, 28, 11, 22, 5}, {22, 6, 253, 11, 22, 5}},
                                        {{44, 0, 48, 11, 22, 5}, {0, 6, 233, 11, 22, 5}}};
    for (int r = 0; alive && warn && r < rows; r++)
        for (int k = 0; k < 2; k++) {
            int e[6];
            for (int j = 0; j < 6; j++)
                e[j] = (int)gamedata_word(STATUS_WARN + 4u * (uint32_t)((r * 2 + k) * 6 + j),
                                          (uint32_t)k_warn[r][k][j]);
            picture_draw_rect(warn, w.x + e[2], w.y + e[3], 0, e[0], e[1], e[4], e[5], BLEND_ALPHA, 0xFFFFFFFF, 0,
                              0);
        }
    static const char *k_label[3] = {"HP", "HEAT", "ENER"};
    static const int16_t k_pos[3][2] = {{86, 24}, {70, 33}, {70, 41}};
    for (int i = 0; i < 3; i++) {
        char s[16];
        ed_string_at(STATUS_LABELS, i, s, sizeof s);
        if (!s[0] && !gamedata_available())
            snprintf(s, sizeof s, "%s", k_label[i]);
        hud_text_queue(s, w.x + ed_short(STATUS_LABEL_POS + 4u * (uint32_t)i, k_pos[i][0]),
                       w.y + ed_short(STATUS_LABEL_POS + 4u * (uint32_t)i + 2, k_pos[i][1]), 0, 0, 5);
    }
    /* HP, heat and the energy left (CIndicatorStatus +0x24, per mille of the start) */
    draw_gauge("parts/bs/bs_hpguage.gim", 0, me->hp_max ? me->hp * 1000 / me->hp_max : 0, true);
    draw_gauge("parts/bs/bs_htguage.gim", 1, me->heat_max ? me->heat * 1000 / me->heat_max : 0, false);
    draw_gauge("parts/bs/bs_enguage.gim", 2, me->energy_max > 0.0f ? (int)(me->energy * 1000.0f / me->energy_max) : 0,
               false);
    char name[32];
    card_name(&me->rec, name, sizeof name);
    TextStyle st = text_style(0, 5, 10, 12, 0, 0, hud_color(5), 0);
    text_draw(name, &st, w.x + 0x6C, w.y + 0x15, 0, NULL, NULL);
    Picture *marks = pic("parts/bs/bs_memark0.gim");
    if (marks) {
        int m = SDL_clamp(me->member, 0, 2);
        static const int16_t k_mark[3][2] = {{0, 20}, {25, 20}, {50, 20}};
        int mu = ed_short(STATUS_MARKS + 4u * (uint32_t)m, k_mark[m][0]);
        int mv = ed_short(STATUS_MARKS + 4u * (uint32_t)m + 2, k_mark[m][1]);
        picture_set_palette(marks, (me->side & 1) == 0);
        picture_draw_rect(marks, w.x + 0x3F, w.y + 1, 0, mu, mv, 0x17, 0x19, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        picture_set_palette(marks, -1);
    }
}

/* CIndicatorAction (create FUN_089000d8, draw FUN_08900240), in window 2's frame:
 *   - the OKE's actions (FUN_089005f8): "Defeated" (0x08c7f3cc) once it's down,
 *     otherwise the names (table 0x08c7f248, 97 entries) of its body motion
 *     (FUN_0883eff4 channel 0; 0x5B while knocked down), its queued turn (+0xb59c)
 *     and its weapon script when that is Shoot 1-5 (0x2A-0x2E), joined by the
 *     separator at 0x08bf1508 (FUN_0883f0b4); centred on x 0xF3 at y - 3, in font 0
 *     6 / 12 x 12 when shorter than 0x17 bytes, else 6 / 9 x 12, white;
 *   - while alive, the speed "%dKM" (0x08bf1514; FUN_0883e244 x 3.6, rounded) in font
 *     style 1, right-aligned at (+0x125, +0x14), colour 5.
 *   - for a flying body (move type 4), its height "H:%dM" (FUN_0890073c) at
 *     (+10, +0x14), the same style.
 * Not ported: the two bs_trnbrk marks (state +0xb6a0 at (+0xED, +0x10), +0xb118 at
 * (+0x11A, +1)). */
#define ACTION_NAMES 0x0047B248u   /* 0x08c7f248 */
#define ACTION_DEFEATED 0x0047B3CCu /* 0x08c7f3cc */
#define ACTION_JOIN 0x003ED508u    /* 0x08bf1508 */
#define ACTION_KMH 0x003ED514u     /* 0x08bf1514 */
#define ACTION_HEIGHT 0x003ED50Cu  /* 0x08bf150c */

static void draw_action(const Oke *me)
{
    HudRect w = hud_window(WND_STATUS);
    char text[128] = "", part[40];
    if (!oke_alive(me)) {
        ed_string_at(ACTION_DEFEATED, 0, text, sizeof text);
    } else {
        /* FUN_0883f0b4: the body motion, the queued turn (+0xb59c) in its place when the
         * body is idle or after it, then the weapon layer's script while it is a fire
         * script 0x2A-0x2E (so "Shoot" goes between volleys, while the aim script
         * holds the gun). */
        int act[3], n = 0;
        bool down = me->down_left > 0.0f;
        act[n++] = down ? 0x5B : me->motion.script >= 0 ? me->motion.script : 0;
        if (me->motion.turn_queue != -1) {
            if (act[0] == 0)
                act[0] = me->motion.turn_queue;
            else
                act[n++] = me->motion.turn_queue;
        }
        int ws = down ? 0x5B : me->motion.wscript;
        if (ws >= 0x2A && ws <= 0x2E)
            act[n++] = ws;
        char join[8];
        ed_string(ACTION_JOIN, join, sizeof join);
        for (int i = 0; i < n; i++) {
            if (act[i] < 0 || act[i] >= 0x61)
                continue;
            if (i)
                SDL_strlcat(text, join, sizeof text);
            SDL_strlcat(text, ed_string_at(ACTION_NAMES, act[i], part, sizeof part), sizeof text);
        }
    }
    if (text[0]) {
        TextStyle st = strlen(text) < 0x17 ? text_style(0, 6, 12, 12, 0, 0, hud_color(5), 0)
                                           : text_style(0, 6, 9, 12, 0, 0, hud_color(5), 0);
        int tw = 0, th = 0;
        text_measure(text, &st, &tw, &th);
        text_draw(text, &st, 0xF3 - tw / 2, w.y - 3, 0, NULL, NULL);
    }
    if (oke_alive(me) && me->motion.move_type == 4) {
        /* FUN_0890073c: a flying body's height (+0xb68c, the height it holds),
         * "H:%dM" (0x08bf150c), rounded, at (+10, +0x14), left-aligned */
        char fmt[16], s[16];
        ed_string(ACTION_HEIGHT, fmt, sizeof fmt);
        if (!fmt[0] || !strstr(fmt, "%d") || strchr(fmt, '%') != strstr(fmt, "%d"))
            snprintf(fmt, sizeof fmt, "H:%%dM");
        snprintf(s, sizeof s, fmt, (int)(me->motion.altitude + 0.5f) % 1000);
        hud_text_queue(s, w.x + 10, w.y + 0x14, 1, 0, 5);
    }
    if (oke_alive(me)) {
        char fmt[16], s[16];
        ed_string(ACTION_KMH, fmt, sizeof fmt);
        if (!fmt[0] || !strstr(fmt, "%d") || strchr(fmt, '%') != strstr(fmt, "%d"))
            snprintf(fmt, sizeof fmt, "%%dKM");
        snprintf(s, sizeof s, fmt, oke_speed_kmh(me) % 10000);
        hud_text_queue(s, w.x + 0x125, w.y + 0x14, 1, 1, 5);
    }
}

/* CIndicatorWeapon (create FUN_08912fc4, update FUN_0891312c, draw FUN_0891315c), in
 * window 3: a row 14 pixels high for each of the body's weapon slots (FUN_089ed784),
 * and to their right one for each option slot (FUN_089ed7ac):
 *   - behind, at alpha 0x4D, a bs_wepguage bar 13 high for the ammunition left over the
 *     card's (43 pixels for full; the first row is cut from (0, 0), the others stretch
 *     its 8-pixel piece at (4, 0)), from (+1, +1); an option's uses left over its
 *     part's, 31 pixels from (+47, +1) (FUN_0891361c / FUN_08913888);
 *   - the bs_icon0 icon, 16 x 16 at (+2, row): the weapon's (FUN_08914174 of its
 *     ability and category, 0x08bd5578 +0 / +0xc), cell (n - 1) % 8, (n - 1) / 8; the
 *     readied weapon's from 0x80 lower while the 0.5 s clock is past 0.25; an empty
 *     slot's (0x20, 0x10); nothing for a weapon whose mount broke off. Options at
 *     (+0x30, row), 0x60 lower, an empty slot (0x30, 0x70) (FUN_08913204 / FUN_08913404);
 *   - the ammunition (at most 999) in font style 0, right-aligned at (+0x29, row + 5),
 *     colour 5, or 1 when it's out; an option's uses (at most 9) at +0x49, or, while
 *     it runs, its seconds left "%d.%d" in style 1, colour 2, without the icon. */
#define WEAPON_ABILITY_TABLE 0x003D1578u /* 0x08bd5578, 20 bytes a weapon */
#define WEAPON_FMT_COUNT 0x003F1064u     /* 0x08bf5064 */
#define WEAPON_FMT_TIME 0x003F1068u      /* 0x08bf5068 */

static float g_weapon_clock; /* CIndicatorWeapon +0x14, 0..0.5 s */

static int weapon_icon(int part)
{
    if (part <= 0 || part >= 60)
        return -1;
    int type = (int)gamedata_word(WEAPON_ABILITY_TABLE + (uint32_t)part * 20, 0);
    int cat = (int)gamedata_word(WEAPON_ABILITY_TABLE + (uint32_t)part * 20 + 0xC, 0);
    if ((type >= 1 && type <= 10) || (type >= 0xD && type <= 0x12))
        return type;
    if (type == 0xB)
        return cat == 11 ? 0x15 : cat == 12 ? 0x14 : cat == 13 ? 0x13 : -1;
    if (type == 0xC)
        return cat == 14 ? 0x18 : cat == 15 ? 0x17 : cat == 16 ? 0x16 : -1;
    return -1;
}

static void draw_weapons(const Oke *me)
{
    HudRect w = hud_window(WND_WEAPON);
    Picture *bar = pic("parts/bs/bs_wepguage.gim"), *icons = pic("parts/bs/bs_icon0.gim");
    int slots = oke_weapon_slots(me), opts = SDL_clamp(me->option_slots, 0, OKE_OPTIONS);
    char fmt[16], s[16];
    ed_string(WEAPON_FMT_COUNT, fmt, sizeof fmt);
    if (strcmp(fmt, "%d"))
        snprintf(fmt, sizeof fmt, "%%d");
    if (bar) {
        for (int i = 0; i < slots; i++) {
            int max = oke_weapon_ammo_max(me, i);
            float f = max > 0 ? (float)me->ammo[i] / (float)max : 0.0f;
            if (f <= 0.0f || oke_weapon_lost(me, i))
                continue;
            int len = (int)(f * 43.0f);
            if (i == 0)
                picture_draw_ex(bar, w.x + 1, w.y + 1, 0, len, 13, 0, 0, len, 13, BLEND_ALPHA, 0x4DFFFFFF, 0, 0, 0, 0);
            else
                picture_draw_ex(bar, w.x + 1, w.y + 1 + 14 * i, 0, len, 13, 4, 0, 8, 13, BLEND_ALPHA, 0x4DFFFFFF, 0, 0,
                                0, 0);
        }
        for (int i = 0; i < opts; i++) {
            int max = oke_option_uses_max(me->option_id[i]);
            float f = max > 0 ? (float)me->option_uses[i] / (float)max : 0.0f;
            if (f > 0.0f)
                picture_draw_ex(bar, w.x + 47, w.y + 1 + 14 * i, 0, (int)(f * 31.0f), 13, 4, 0, 8, 13, BLEND_ALPHA,
                                0x4DFFFFFF, 0, 0, 0, 0);
        }
    }
    for (int i = 0; i < slots; i++) {
        int y = w.y + 14 * i, part = me->weapon[i], icon = weapon_icon(part);
        int u = 0x20, v = 0x10;
        if (part > 0 && icon < 0)
            continue; /* the game's icon lookup gives -1: nothing drawn either */
        if (part > 0) {
            if (oke_weapon_lost(me, i))
                continue;
            int ammo = SDL_min(me->ammo[i], 999);
            snprintf(s, sizeof s, fmt, ammo);
            hud_text_queue(s, w.x + 0x29, y + 5, 0, 1, me->ammo[i] > 0 ? 5 : 1);
            u = (icon - 1) % 8 * 16;
            v = (icon - 1) / 8 * 16;
            if (i == me->readied && g_weapon_clock >= 0.25f)
                v += 0x80;
        }
        if (icons)
            picture_draw_rect(icons, w.x + 2, y, 0, u, v, 16, 16, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    for (int i = 0; i < opts; i++) {
        int y = w.y + 14 * i, part = me->option_id[i];
        int u = 0x30, v = 0x70;
        if (part > 0) {
            if (me->option_left[i] > 0.0f) {
                int t = SDL_min((int)(me->option_left[i] * 10.0f), 999);
                char tf[16];
                ed_string(WEAPON_FMT_TIME, tf, sizeof tf);
                if (strcmp(tf, "%d.%d"))
                    snprintf(tf, sizeof tf, "%%d.%%d");
                snprintf(s, sizeof s, tf, t / 10, t % 10);
                hud_text_queue(s, w.x + 0x49, y + 5, 1, 1, 2);
                continue;
            }
            snprintf(s, sizeof s, fmt, SDL_min(me->option_uses[i], 9));
            hud_text_queue(s, w.x + 0x49, y + 5, 0, 1, me->option_uses[i] > 0 ? 5 : 1);
            u = (part - 1) % 8 * 16;
            v = (part - 1) / 8 * 16 + 0x60;
        }
        if (icons)
            picture_draw_rect(icons, w.x + 0x30, y, 0, u, v, 16, 16, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
}

/* CIndicatorWeaponName (battle_weapon_name.c): the readied weapon's name above the
 * weapon window, drawn right after it (FUN_08916788 calls FUN_0891464c after
 * FUN_0891315c, both under window 3's switch). The box and the name are drawn at once;
 * the weapon window's numbers wait in the font queue and come after (FUN_08903708). */
#define WNAME_TIME 0x003F11B8u    /* 0x08bf51b8: the swap's seconds (0.15) */
#define WNAME_W_UV 0x003F11BCu    /* 0x08bf51bc: "W" in bs_font0 (u, v) */
#define WNAME_SLOT_UV 0x003F11C4u /* 0x08bf51c4: the slot digits, 8 bytes a slot */

const char *oke_weapon_name(int weapon); /* oke_parts.h (FUN_088d8c0c) */

/* A bit per slot with a weapon mount (+0x9790 + slot x 0x30 != -1). */
static unsigned weapon_mounts(const Oke *o)
{
    const OkeScripts *s = o->motion.s;
    unsigned m = 0;
    for (int i = 0; s && i < 5 && i < OKE_MOUNTS; i++)
        if (s->mount_bone[i] >= 0)
            m |= 1u << i;
    return m;
}

static void weapon_name_tick(float dt)
{
    const Oke *me = &g_b.oke[g.watch];
    weapon_name_update(&g_wname, g.watch, me->readied, weapon_mounts(me), ed_float(WNAME_TIME, 0.0f), dt);
}

/* FUN_08914b30 */
static void draw_weapon_name_row(const Oke *me, const WeaponNameRow *r)
{
    if (r->slot < 0 || r->slot > 4)
        return;
    const char *name = oke_weapon_name(me->weapon[r->slot]);
    if (!name)
        return;
    uint32_t a = (uint32_t)(int)(r->alpha * 255.0f) << 24;
    uint32_t white = a | 0xFFFFFFu;
    TextStyle st = text_style(0, 5, 10, 10, 0, 0, hud_color(5), 0);
    int w = 0, h = 0;
    text_measure(name, &st, &w, &h);
    int x = 360 - w;
    Picture *box = pic("parts/bs/bs_wind01.gim"), *font = pic("parts/bs/bs_font0.gim");
    if (box)
        picture_draw(box, x + 0x62, r->y, 0, BLEND_ALPHA, white, 0, 0);
    st.color = me->ammo[r->slot] == 0 ? (a | 0x7474FFu) : white;
    text_draw(name, &st, x + 0x73, r->y + 6, 0, NULL, NULL);
    if (font) {
        uint32_t d = WNAME_SLOT_UV + 8u * (uint32_t)r->slot;
        int wu = (int)gamedata_word(WNAME_W_UV, 0), wv = (int)gamedata_word(WNAME_W_UV + 4, 0);
        int du = (int)gamedata_word(d, 0), dv = (int)gamedata_word(d + 4, 0);
        picture_draw_rect(font, x + 99, r->y + 12, 0, wu, wv, 8, 8, BLEND_ALPHA, white, 0, 0);
        picture_draw_rect(font, x + 0x6b, r->y + 12, 0, du, dv, 8, 8, BLEND_ALPHA, white, 0, 0);
    }
}

/* FUN_0891464c */
static void draw_weapon_name(const Oke *me)
{
    WeaponNameRow rows[2];
    int n = weapon_name_rows(&g_wname, me->readied, weapon_mounts(me), rows);
    for (int i = 0; i < n; i++)
        draw_weapon_name_row(me, &rows[i]);
}

/* CIndicatorPgChipConsole (create FUN_08907d08, update FUN_08908070, draw
 * FUN_08908244), in window 7: the last 9 chips each OKE ran (a ring per OKE,
 * FUN_08b7f100), oldest at the top, the watched OKE's shown. At each battle update
 * every entry of the chip history goes in (FUN_0890851c: the chip's command, its
 * byte 0 & 0x3F, and its result). A line is 7 pixels below the last, from y + 3: the
 * command (table 0x08c7f488) in font style 2 right-aligned at +0x42, then the result
 * (0x08c7f560) at +0x43, except after Return (0x35); colour 0x08bf3544[result]. The
 * window and the lines don't show for a card of state 2 or 3 whose word +0x20 is 1
 * (FUN_08908474). */
#define CONSOLE_COMMANDS 0x0047B488u /* 0x08c7f488 */
#define CONSOLE_RESULTS 0x0047B560u  /* 0x08c7f560 */
#define CONSOLE_COLORS 0x003EF544u   /* 0x08bf3544 */
#define CONSOLE_LINES 9

typedef struct ConsoleLine {
    uint8_t command, result;
} ConsoleLine;

static struct {
    ConsoleLine line[CONSOLE_LINES];
    int begin, end; /* FUN_08b7f2ec / FUN_08b7f328: positions, end - begin <= 9 */
} g_console[MAX_OKES];

static void console_reset(void) { memset(g_console, 0, sizeof g_console); }

static void console_update(void)
{
    for (int i = 0; i < g_b.count && i < MAX_OKES; i++) {
        const PgChipHistory *h = g_b.history[i];
        const Oke *o = &g_b.oke[i];
        if (!h)
            continue;
        for (int k = 0; k < h->count; k++) {
            const PgChipHistoryEntry *e = &h->entries[k];
            if (e->program < 0 || e->program > 2 || e->position < 0 || e->result < 0 || e->result >= 0x14)
                continue;
            const PgChipProgram *p = &o->vm.prog[e->program];
            if (!p->chips || p->width <= 0 || e->position >= p->width * p->width)
                continue;
            int at = g_console[i].end++ % CONSOLE_LINES;
            if (g_console[i].end - g_console[i].begin > CONSOLE_LINES)
                g_console[i].begin = g_console[i].end - CONSOLE_LINES;
            g_console[i].line[at].command = (uint8_t)pgchip_type(&p->chips[e->position]);
            g_console[i].line[at].result = (uint8_t)e->result;
        }
    }
}

static bool console_hidden(const Oke *me)
{
    int32_t flag;
    memcpy(&flag, me->rec.header + 0x20, sizeof flag);
    return (me->rec.header[0] == 2 || me->rec.header[0] == 3) && flag == 1;
}

static void draw_console(const Oke *me)
{
    if (me->index < 0 || me->index >= MAX_OKES)
        return;
    HudRect w = hud_window(WND_CONSOLE);
    int y = w.y + 3;
    for (int pos = g_console[me->index].begin; pos < g_console[me->index].end; pos++, y += 7) {
        const ConsoleLine *l = &g_console[me->index].line[pos % CONSOLE_LINES];
        if (l->command < 1 || l->command > 0x35)
            continue;
        int color = (int)gamedata_word(CONSOLE_COLORS + 4u * l->result, l->result < 2 ? 0 : 1);
        char s[24];
        if (l->command != PGCHIP_RETURN)
            hud_text_queue(ed_string_at(CONSOLE_RESULTS, l->result, s, sizeof s), w.x + 0x43, y, 2, 0, color);
        hud_text_queue(ed_string_at(CONSOLE_COMMANDS, l->command, s, sizeof s), w.x + 0x42, y, 2, 1, color);
    }
}

/* CIndicatorDamageConsole's draw (FUN_08902940; battle_damage_list.c keeps the
 * lines), in window 8: the watched OKE's lines, oldest first, queued for the font
 * like the program log. */
#define DLIST_LABELS 0x0047B458u /* 0x08c7f458: "HIT", "DAMAGE" */
#define DLIST_SUFFIX 0x0047B460u /* 0x08c7f460: " P" */
#define DLIST_FMT 0x003EDF68u    /* 0x08bf1f68: "%d%s" */
#define DLIST_COLORS 0x003EDD00u /* 0x08bf1d00: HUD colour by category */

static void draw_damage_list(const Oke *me)
{
    int i = me->index;
    if (i < 0 || i >= DLIST_OKES)
        return;
    /* FUN_08902e3c: the two labels share a 16-character buffer */
    char label[2][17], fmt[16], suffix[16], s[16];
    ed_string_at(DLIST_LABELS, 0, label[0], sizeof label[0]);
    ed_string_at(DLIST_LABELS, 1, label[1], 17 - strlen(label[0]));
    ed_string_at(DLIST_SUFFIX, 0, suffix, sizeof suffix);
    ed_string(DLIST_FMT, fmt, sizeof fmt);
    if (strcmp(fmt, "%d%s"))
        snprintf(fmt, sizeof fmt, "%%d%%s");
    HudRect w = hud_window(WND_DAMAGE);
    int y = w.y + 1;
    for (int pos = g_dlist.begin[i]; pos < g_dlist.end[i]; pos++, y += 8 - 1) {
        const DamageLine *l = &g_dlist.line[i][pos % DLIST_LINES];
        if (!l->used || l->category < 0 || l->category > 1)
            continue;
        int color = (int)gamedata_word(DLIST_COLORS + 4u * (uint32_t)l->category, 0);
        hud_text_queue(label[l->category], w.x + 0x10, y, 2, 0, color);
        snprintf(s, 7, fmt, l->value, suffix); /* FUN_08902dc0: 7 bytes, 6 characters */
        hud_text_queue(s, w.x + 0x48, y, 1, 0, color);
    }
}

/* CIndicatorRadarMap, the map radar (display setting 1; draw FUN_08909504, update
 * FUN_0890b538), in window 1. A north-up view of a square `range` units wide around the middle of the
 * OKEs' bounding box, scaled into 79 pixels from (x + 4, y + 6) (FUN_0890b368):
 *   - the zoom level picks the range from the table at 0x08bf3f54 ({range, low,
 *     high} x 4: 180, 360, 540, 720 m). The first level is the highest whose
 *     low..high holds the bounding box's larger side; after that it steps down when
 *     the side is under `low` and up when over `high`. Display setting 2 of 4 or
 *     more fixes it at setting - 1. Range and centre ease to new values over 0.267 s
 *     (0x08bf3f48) on (sin(t pi - pi/2) + 1) / 2 (FUN_0890ae48);
 *   - clipped to 80 x 80 at (x + 3, y + 5): grid lines every 45 units, 1 pixel, in
 *     colour 0 at alpha 0.5 and 0.25 by turn (FUN_0890a298); then the bs_radf0 frame;
 *   - clipped to 78 x 78: the battle field's edge in colour 6, 2 x (1, 1, 0.5, 0.5)
 *     pixels thick by level (0x08bf3fd4, FUN_0890a758);
 *   - unclipped: a 15 x 15 mark per OKE turned to its heading, the watched team's
 *     with bs_radm0 when its team number is even (else bs_radm1) and the other team
 *     with the other picture, drawn first; each with its number from bs_ranum (4 x 7,
 *     u = 4 x number) (FUN_0890bc8c, FUN_089096a8, FUN_089098d8);
 *   - "LV%02d" (level + 1) at (x + 3, y + 0x56) and the watched OKE's radar range
 *     "%dM" ending at (x + 0x54, y + 0x56), both white (FUN_08908d00, FUN_08909288).
 *     The range is 500 (CBattleOke +0x9f8c, 0x43fa0000), doubled while an option of
 *     type 7 runs.
 * Not ported: the scenery's boxes (list 0, bs_radm2), beams (list 2), dispenser items (list 3), the cross
 * through the watched OKE (FUN_0890a97c). */
#define RADAR_LEVELS 0x003EFF54u /* 0x08bf3f54 */
#define RADAR_EASE 0x003EFF48u   /* 0x08bf3f48 */
#define RADAR_EDGE 0x003EFFD4u   /* 0x08bf3fd4 */

typedef struct Ease {
    float from, to, t; /* t < 0: settled at `to` */
} Ease;

static struct {
    int level;     /* -1 until the first update */
    Ease range, cx, cy;
    float last_time;
} g_radar = {.level = -1};

static void radar_reset(void)
{
    g_radar.level = -1;
    g_radar.last_time = 0.0f;
    oke_radar_reset();
}

static float ease_value(const Ease *e, float T)
{
    if (e->t < 0.0f || e->t >= T || T <= 0.0f)
        return e->to;
    return (sinf(e->t / T * 3.1415927f - 1.5707964f) + 1.0f) * 0.5f * (e->to - e->from) + e->from;
}

static void ease_to(Ease *e, float to, float T)
{
    if (fabsf(e->to - to) <= 0.01f)
        return;
    e->from = ease_value(e, T);
    e->to = to;
    e->t = 0.0f;
}

static float radar_level_value(int level, int k, float fallback)
{
    return ed_float(RADAR_LEVELS + 12u * (uint32_t)level + 4u * (uint32_t)k, fallback);
}

static float radar_range_of(int level)
{
    return radar_level_value(level, 0, 180.0f * (float)(level + 1));
}

static void radar_update(void)
{
    float T = ed_float(RADAR_EASE, 0.26666668f);
    float dt = g_b.time - g_radar.last_time;
    g_radar.last_time = g_b.time;
    if (dt < 0.0f || dt > 0.5f)
        dt = 0.0f;
    /* the OKEs' bounding box (FUN_0890ac8c), from the field's centre */
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool any = false;
    for (int i = 0; i < g_b.count; i++) {
        const Oke *o = &g_b.oke[i];
        if (o->wrecked) /* list 1: in play */
            continue;
        float x = o->x - FIELD * 0.5f, y = o->y - FIELD * 0.5f;
        if (!any || x < x0) x0 = x;
        if (!any || x > x1) x1 = x;
        if (!any || y < y0) y0 = y;
        if (!any || y > y1) y1 = y;
        any = true;
    }
    float side = SDL_max(x1 - x0, y1 - y0), mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f;
    int fixed = savedata_display_setting(2);
    if (g_radar.level < 0) {
        g_radar.level = 3;
        if (fixed >= 4)
            g_radar.level = SDL_min(fixed - 1, 3);
        else
            for (int l = 3; l >= 0; l--)
                if (radar_level_value(l, 1, 160.0f * l) <= side && side <= radar_level_value(l, 2, 180.0f * (l + 1))) {
                    g_radar.level = l;
                    break;
                }
        g_radar.range = (Ease){0, radar_range_of(g_radar.level), -1.0f};
        g_radar.cx = (Ease){0, mx, -1.0f};
        g_radar.cy = (Ease){0, my, -1.0f};
        return;
    }
    for (Ease *e = &g_radar.range; e <= &g_radar.cy; e++)
        if (e->t >= 0.0f)
            e->t += dt;
    int level = g_radar.level;
    if (fixed >= 4)
        level = SDL_min(fixed - 1, 3);
    else if (side < radar_level_value(level, 1, 160.0f * level) && level > 0)
        level--;
    else if (side > radar_level_value(level, 2, 1e30f) && level < 3)
        level++;
    g_radar.level = level;
    ease_to(&g_radar.range, radar_range_of(level), T);
    ease_to(&g_radar.cx, mx, T);
    ease_to(&g_radar.cy, my, T);
}

typedef struct HudTexVertex {
    uint16_t u, v;
    float x, y, z;
} HudTexVertex;

/* The watched OKE's radar range: CBattleOke +0x9f8c, the battle's visibility (500,
 * down to 50 in a Jamming Fog, FUN_08820a14), doubled while an option of type 7 runs
 * (FUN_0883da98). */
static float radar_sensor(const Oke *me)
{
    float sensor = g_b.visibility > 0.0f ? g_b.visibility : 500.0f; /* a Jamming Fog shrinks it */
    for (int i = 0; i < OKE_OPTIONS; i++)
        if (me->option_id[i] == 7 && me->option_left[i] > 0.0f)
            sensor *= 2.0f;
    return sensor;
}

/* "LV%02d" (level + 1) at (x + 3, y + 0x56) and "%dM" ending at (x + 0x54, y + 0x56),
 * both white (FUN_08908d00, FUN_08909288): shared by both radars. */
static void radar_labels(const Oke *me, HudRect w, int level)
{
    char line[16];
    if (level >= 0) {
        snprintf(line, sizeof line, "LV%02d", (level + 1) % 100);
        hud_text(line, w.x + 3, w.y + 0x56, false, 5);
    }
    snprintf(line, sizeof line, "%dM", (int)(radar_sensor(me) + 0.5f));
    hud_text(line, w.x + 0x54, w.y + 0x56, true, 5);
}

static void draw_radar_map(const Oke *me)
{
    radar_update();
    HudRect w = hud_window(WND_RADAR);
    float T = ed_float(RADAR_EASE, 0.26666668f);
    float range = SDL_max(ease_value(&g_radar.range, T), 10.0f);
    float cx = ease_value(&g_radar.cx, T), cy = ease_value(&g_radar.cy, T);
    float k = 79.0f / range, ox = (float)w.x + 4.0f, oy = (float)w.y + 6.0f;
#define RX(px) (((px) - cx + range * 0.5f) * k + ox)
#define RY(py) (((py) - cy + range * 0.5f) * k + oy)
    /* grid */
    sceGuScissor(w.x + 3, w.y + 5, 80, 80);
    int lines = (int)(range / 45.0f + 0.5f) + 2;
    int gx = (int)((cx - range * 0.5f) / 45.0f) - 1, gy = (int)((cy - range * 0.5f) / 45.0f) - 1;
    float reach = range * 0.5f * 1.1f;
    uint32_t grid = hud_color(0) & 0xFFFFFF;
    for (int i = 0; i < lines; i++) {
        uint32_t a = ((gx + i) & 1) ? 0x40000000u : 0x80000000u;
        float x = RX((float)(gx + i) * 45.0f);
        fill_rect((int)(x - 0.5f), (int)RY(cy - reach), 1, (int)(2 * reach * k) + 1, a | grid);
        a = ((gy + i) & 1) ? 0x40000000u : 0x80000000u;
        float y = RY((float)(gy + i) * 45.0f);
        fill_rect((int)RX(cx - reach), (int)(y - 0.5f), (int)(2 * reach * k) + 1, 1, a | grid);
    }
    Picture *frame = pic("parts/bs/bs_radf0.gim");
    if (frame)
        picture_draw(frame, w.x + 3, w.y + 5, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    /* the field's edge */
    sceGuScissor(w.x + 4, w.y + 6, 78, 78);
    float half = battle_map_size(&g_b) * 0.5f;
    float t = ed_float(RADAR_EDGE + 4u * (uint32_t)g_radar.level, g_radar.level < 2 ? 1.0f : 0.5f);
    int l = (int)(RX(-half) - t), r = (int)(RX(half) + t), tp = (int)(RY(-half) - t), bt = (int)(RY(half) + t);
    int th = SDL_max(1, (int)(2 * t + 0.5f));
    uint32_t edge = hud_color(6);
    fill_rect(l, tp, th, bt - tp, edge);
    fill_rect(r - th, tp, th, bt - tp, edge);
    fill_rect(l, tp, r - l, th, edge);
    fill_rect(l, bt - th, r - l, th, edge);
    sceGuScissor(0, 0, 480, 272);
    /* the marks: the other team first, then the watched OKE's team */
    Picture *mark_even = pic("parts/bs/bs_radm0.gim"), *mark_odd = pic("parts/bs/bs_radm1.gim");
    Picture *digits = pic("parts/bs/bs_ranum.gim");
    bool even = (me->side & 1) == 0;
    for (int pass = 0; pass < 2; pass++) {
        Picture *mark = (pass == 1) == even ? mark_even : mark_odd;
        for (int i = 0; i < g_b.count; i++) {
            const Oke *o = &g_b.oke[i];
            if (o->wrecked || (o->side == me->side) != (pass == 1))
                continue;
            float px = RX(o->x - FIELD * 0.5f) - ox, py = RY(o->y - FIELD * 0.5f) - oy;
            if (px < -2.0f || px > 81.0f || py < -2.0f || py > 81.0f)
                continue;
            px += ox;
            py += oy;
            float dx = cosf(o->heading * DEG), dy = sinf(o->heading * DEG);
            float f4 = (dx - dy) * 6.5f, f5 = (dy + dx) * 6.5f;
            HudTexVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
            if (mark && v) {
                v[0] = (HudTexVertex){0, 0, px - f4, py - f5, 0};
                v[1] = (HudTexVertex){15, 0, px + f5, py - f4, 0};
                v[2] = (HudTexVertex){0, 15, px - f5, py + f4, 0};
                v[3] = (HudTexVertex){15, 15, px + f4, py + f5, 0};
                sceGuEnable(GU_TEXTURE_2D);
                sceGuColor(0xFFFFFFFF);
                picture_bind(mark);
                sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_16BIT | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, NULL, v);
            }
            if (digits)
                picture_draw_rect(digits, (int)(px - 2.0f), (int)(py - 3.5f), 0, 4 * SDL_clamp(o->member, 0, 2), 0,
                                  4, 7, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        }
    }
#undef RX
#undef RY
    radar_labels(me, w, g_radar.level);
}

/* CIndicatorRadarOke, the OKE radar (display setting 0, the default; constructor
 * FUN_0890c704, update FUN_0890dfa8, draw FUN_0890c964), in window 1. A round view
 * centred on the watched OKE and turned so it faces up, 36 pixels for `range`:
 *   - centre (x + 2 + 41, y + 4 + 41); a 33-point circle table of 32 points at
 *     i x 2 pi / 33 closed by the first again;
 *   - the zoom level comes from the table at 0x08bf4100 ({range, low, high} x 4:
 *     80, 160, 320, 640) by d = min(the watched OKE's radar range, the farthest
 *     other OKE + 10) (FUN_0890daac): first the highest level whose low..high holds
 *     d, after that one step down under `low` or up over `high`. Display setting 2,
 *     when not 0, fixes it at setting - 1. The range is min(level's range, radar
 *     range) and eases over 0.267 s (0x08bf40f8) when it moves by more than 0.01;
 *     never under 10 (FUN_0890dc30);
 *   - rings for the levels up to this one (3 at most) at radius table range x 36 /
 *     range while under 36, colour 0 at alpha 0.1, 0.2, 0.3, 0.4 (FUN_0890d624);
 *   - bs_radr0 at (x + 2, y + 4) writes the stencil, and the field's edges within
 *     range x 1.1 of the watched OKE are drawn through it in colour 6, (1, 1, 0.5,
 *     0.5) x 2 pixels thick by level (0x08bf4178, FUN_0890d898 / FUN_0890ed28);
 *   - without the stencil: the other team's marks inside radar range, then the
 *     watched team's, then the watched OKE's own, each 15 x 15 turned by its heading
 *     less the watched one's, with its number from bs_ranum (FUN_0890e46c, mark
 *     FUN_0890cacc, number FUN_0890cce0).
 *   - the marks are the OKEs in play (list 1, FUN_0881f61c, +0xb6a8), one that is
 *     breaking down included. With the watched OKE itself out of play the view goes to
 *     the map's middle, not turned and at 1 pixel a unit (the identity matrix), with no
 *     other marks, its own picture of size 0 and the number 1 (FUN_0890dfa8's else; as
 *     PPSSPP shows, 2026-12-31).
 * A mark further than a set radius from the centre is skipped (DAT_08c7f5c8); that
 * value is set at start-up and isn't in the export, so 36 pixels (the ring limit) is
 * a guess. List 0 is the scenery's boxes (drawn below); not ported: beams (2) and dispenser items (3). */
#define OKE_RADAR_LEVELS 0x003F0100u /* 0x08bf4100 */
#define OKE_RADAR_EASE 0x003F00F8u   /* 0x08bf40f8 */
#define OKE_RADAR_EDGE 0x003F0178u   /* 0x08bf4178 */
#define OKE_RADAR_MARK_R2 (36.0f * 36.0f)

typedef struct FColorVertex {
    uint32_t color;
    float x, y, z;
} FColorVertex;

static struct {
    int level; /* -1 until the first update */
    Ease range;
    float last_time;
} g_oke_radar = {.level = -1};

static void oke_radar_reset(void)
{
    g_oke_radar.level = -1;
    g_oke_radar.last_time = 0.0f;
}

static float oke_radar_level(int level, int k)
{
    static const float fallback[4][3] = {{80, 0, 80}, {160, 70, 160}, {320, 140, 320}, {640, 280, 3.4e38f}};
    level = SDL_clamp(level, 0, 3);
    return ed_float(OKE_RADAR_LEVELS + 12u * (uint32_t)level + 4u * (uint32_t)k, fallback[level][k]);
}

static float oke_radar_update(const Oke *me)
{
    float T = ed_float(OKE_RADAR_EASE, 0.26666668f);
    float dt = g_b.time - g_oke_radar.last_time;
    g_oke_radar.last_time = g_b.time;
    if (dt < 0.0f || dt > 0.5f)
        dt = 0.0f;
    float sensor = radar_sensor(me), far2 = 0.0f;
    for (int i = 0; i < g_b.count; i++) {
        const Oke *o = &g_b.oke[i];
        if (o == me || o->wrecked || me->wrecked)
            continue;
        float dx = o->x - me->x, dy = o->y - me->y;
        far2 = SDL_max(far2, dx * dx + dy * dy);
    }
    float d = SDL_min(sensor, sqrtf(far2) + 10.0f);
    bool first = g_oke_radar.level < 0 || g_oke_radar.level > 3;
    int level = battle_radar_pick_level(g_oke_radar.level, d, savedata_display_setting(2));
    g_oke_radar.level = level;
    if (first) {
        g_oke_radar.range = (Ease){0, SDL_min(oke_radar_level(level, 0), sensor), -1.0f};
    } else {
        if (g_oke_radar.range.t >= 0.0f)
            g_oke_radar.range.t += dt;
        ease_to(&g_oke_radar.range, SDL_min(oke_radar_level(level, 0), sensor), T);
    }
    return SDL_max(ease_value(&g_oke_radar.range, T), 10.0f);
}

int battle_marker_pick(int count, const int *side, const bool *shown, int watched, int target, int pad,
                       int pass, int *list, int *self)
{
    int n = 0;
    *self = -1;
    if (watched < 0 || watched >= count)
        return 0;
    for (int i = 0; i < count && n < MAX_OKES; i++) {
        /* +8 (team) against the marker's +0x1c; +4 (OKE index) against +0x24 and the pad OKE */
        if (!shown[i] || (side[i] == side[watched]) != (pass == 1) || i == target || i == pad)
            continue;
        if (i == watched)
            *self = n;
        list[n++] = i;
    }
    return n;
}

int battle_radar_pick_level(int level, float d, int fixed)
{
    if (fixed != 0)
        return SDL_clamp(fixed - 1, 0, 3);
    if (level < 0 || level > 3) {
        for (int l = 3; l >= 0; l--)
            if (oke_radar_level(l, 1) <= d && d <= oke_radar_level(l, 2))
                return l;
        return 3;
    }
    if (d < oke_radar_level(level, 1) && level > 0)
        return level - 1;
    if (d > oke_radar_level(level, 2) && level < 3)
        return level + 1;
    return level;
}

static void draw_radar_oke(const Oke *me)
{
    HudRect w = hud_window(WND_RADAR);
    float range = oke_radar_update(me);
    int level = g_oke_radar.level;
    float scale = 36.0f / range;
    float ccx = (float)w.x + 2.0f + 41.0f, ccy = (float)w.y + 4.0f + 41.0f;
    bool in_play = !me->wrecked;
    float at_x = in_play ? me->x : FIELD * 0.5f, at_y = in_play ? me->y : FIELD * 0.5f;
    float hc = in_play ? cosf(me->heading * DEG) : 1.0f, hs = in_play ? sinf(me->heading * DEG) : 0.0f;
    float zoom = in_play ? scale : 1.0f;
    /* world (port units, y down) to the radar: turn back by the watched heading */
#define OX(px, py) ((((px) - at_x) * hc + ((py) - at_y) * hs) * zoom)
#define OY(px, py) ((-((px) - at_x) * hs + ((py) - at_y) * hc) * zoom)
    radar_labels(me, w, -1); /* the range text comes first (FUN_08909288) */

    /* rings */
    int rings = level == 3 ? 3 : level + 1;
    for (int r = 0; r < rings; r++) {
        float radius = scale * oke_radar_level(r, 0);
        if (radius >= 36.0f)
            break;
        uint32_t c = (hud_color(0) & 0xFFFFFFu) | (uint32_t)(0.1f * (float)(r + 1) * 255.0f) << 24;
        FColorVertex *v = sceGuGetMemory(33 * (int)sizeof *v);
        if (!v)
            break;
        for (int i = 0; i < 33; i++) {
            float a = (float)(i % 32) * 6.2831855f / 33.0f;
            v[i] = (FColorVertex){c, radius * cosf(a) + ccx, radius * sinf(a) + ccy, 0.0f};
        }
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_LINE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 33, NULL, v);
    }

    /* the disc writes the stencil; the port clears the window's stencil first, as
     * the game expects it at 0 there (PPSSPP clips the edge to the disc) */
    Picture *disc = pic("parts/bs/bs_radr0.gim");
    sceGuEnable(GU_STENCIL_TEST);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuStencilFunc(1, 0, 0xFF);
    sceGuStencilOp(1, 1, 1);
    /* and what follows stays in the window: outside it the 3D view leaves the port's
     * stencil at other values, where a field edge would show as a line across the screen */
    sceGuScissor(w.x, w.y, w.w, w.h);
    sceGuEnable(GU_SCISSOR_TEST);
    fill_rect(w.x, w.y, w.w, w.h, 0x00000000);
    sceGuEnable(GU_ALPHA_TEST);
    sceGuStencilFunc(1, 0xFF, 0xFF);
    sceGuStencilOp(0, 0, 2);
    if (disc)
        picture_draw(disc, w.x + 2, w.y + 4, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    sceGuStencilFunc(4, 0, 0xFF);
    sceGuStencilOp(0, 0, 0);

    /* the field's edges */
    float half = battle_map_size(&g_b) * 0.5f;
    float t = ed_float(OKE_RADAR_EDGE + 4u * (uint32_t)level, level < 2 ? 1.0f : 0.5f);
    float near = range * 1.1f, mid = FIELD * 0.5f;
    float px = at_x - mid, py = at_y - mid;
    uint32_t edge = hud_color(6);
    for (int e = 0; e < 4; e++) {
        float ax, ay, bx, by;
        if (e < 2) {
            float ex = e == 0 ? -half : half;
            if (fabsf(px - ex) >= near)
                continue;
            ax = bx = ex + mid;
            ay = mid - half;
            by = mid + half;
        } else {
            float ey = e == 2 ? -half : half;
            if (fabsf(py - ey) >= near)
                continue;
            ay = by = ey + mid;
            ax = mid - half;
            bx = mid + half;
        }
        float x0 = OX(ax, ay) + ccx, y0 = OY(ax, ay) + ccy, x1 = OX(bx, by) + ccx, y1 = OY(bx, by) + ccy;
        float len = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
        if (len <= 0.0f)
            continue;
        float ux = (x1 - x0) / len * t, uy = (y1 - y0) / len * t;
        FColorVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
        if (!v)
            break;
        v[0] = (FColorVertex){edge, x0 - ux - uy, y0 - uy + ux, 0.0f};
        v[1] = (FColorVertex){edge, x0 - ux + uy, y0 - uy - ux, 0.0f};
        v[2] = (FColorVertex){edge, x1 + ux - uy, y1 + uy + ux, 0.0f};
        v[3] = (FColorVertex){edge, x1 + ux + uy, y1 + uy - ux, 0.0f};
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, NULL, v);
    }

    /* the scenery's boxes, still through the disc (list 0, filled by FUN_088630a8 from
     * the stage model's pieces, drawn by FUN_0890ce64 / FUN_0890ea88): each box's
     * footprint, turned with its piece, widened by 0.7071 pixels a side, textured
     * with texel (0, 0) of bs_radm2 (yellow). Only the outline of a box that is all
     * outside the disc is cut by the stencil; FUN_0890dec8's own test isn't read. */
    int n_props;
    const TerrainProp *props = terrain_props(g_scene.land, &n_props);
    Picture *dot = pic("parts/bs/bs_radm2.gim");
    float ext[4] = {-360, -360, 720, 720};
    if (g_scene.land)
        terrain_extent(g_scene.land, ext);
    for (int i = 0; dot && i < n_props; i++) {
        const TerrainProp *pr = &props[i];
        float a = 6.2831855f - (float)pr->turn * 3.1415927f * 0.125f, c = cosf(a), sn = sinf(a);
        for (int b = 0; b < g_scene.nature_boxes[pr->model][0]; b++) {
            const SceneryBox *box = &g_scene.nature_box[pr->model][0][b];
            float hx = box->size[0] * 0.5f + 0.70710677f / scale, hz = box->size[2] * 0.5f + 0.70710677f / scale;
            static const float k_corner[4][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
            HudTexVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
            if (!v)
                break;
            bool near = false;
            for (int k = 0; k < 4; k++) {
                float lx = box->c[0] + k_corner[k][0] * hx, lz = box->c[2] + k_corner[k][1] * hz;
                /* sceGumRotateY's turn: x' = c x + s z, z' = -s x + c z */
                float wx = pr->x + c * lx + sn * lz, wz = pr->z - sn * lx + c * lz;
                float sx = (wx - ext[0]) / ext[2] * FIELD, sy = (wz - ext[1]) / ext[3] * FIELD;
                float mx = OX(sx, sy), my = OY(sx, sy);
                near = near || mx * mx + my * my < 40.0f * 40.0f;
                v[k] = (HudTexVertex){(uint16_t)(k & 1), (uint16_t)(k >> 1), mx + ccx, my + ccy, 0};
            }
            if (!near)
                continue;
            sceGuEnable(GU_TEXTURE_2D);
            sceGuColor(0xFFFFFFFF);
            picture_bind(dot);
            sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_16BIT | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, NULL, v);
        }
    }
    sceGuDisable(GU_STENCIL_TEST);
    sceGuScissor(0, 0, 480, 272);
    sceGuDisable(GU_SCISSOR_TEST);

    /* the marks: the other team, the watched team, then the watched OKE */
    Picture *mark_even = pic("parts/bs/bs_radm0.gim"), *mark_odd = pic("parts/bs/bs_radm1.gim");
    Picture *digits = pic("parts/bs/bs_ranum.gim");
    bool even = (me->side & 1) == 0;
    float sensor = radar_sensor(me);
    for (int pass = 0; pass < 3; pass++) {
        Picture *mark = (pass >= 1) == even ? mark_even : mark_odd;
        for (int i = 0; i < g_b.count; i++) {
            const Oke *o = &g_b.oke[i];
            if ((o->wrecked || !in_play) && o != me)
                continue;
            if (pass == 2 ? o != me : o == me || (o->side == me->side) != (pass == 1))
                continue;
            float dx = o->x - me->x, dy = o->y - me->y;
            if (o != me && dx * dx + dy * dy >= sensor * sensor)
                continue;
            float mx = o == me ? 0.0f : OX(o->x, o->y), my = o == me ? 0.0f : OY(o->x, o->y);
            if (mx * mx + my * my > OKE_RADAR_MARK_R2)
                continue;
            mx += ccx;
            my += ccy;
            float rel = (o->heading - me->heading) * DEG;
            float hx = cosf(rel), hy = sinf(rel);
            float f4 = (hx - hy) * 6.5f, f5 = (hy + hx) * 6.5f;
            HudTexVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
            if (mark && v && (o != me || in_play)) {
                v[0] = (HudTexVertex){0, 0, mx - f4, my - f5, 0};
                v[1] = (HudTexVertex){15, 0, mx + f5, my - f4, 0};
                v[2] = (HudTexVertex){0, 15, mx - f5, my + f4, 0};
                v[3] = (HudTexVertex){15, 15, mx + f4, my + f5, 0};
                sceGuEnable(GU_TEXTURE_2D);
                sceGuColor(0xFFFFFFFF);
                picture_bind(mark);
                sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_16BIT | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, NULL, v);
            }
            if (digits)
                picture_draw_rect(digits, (int)(mx - 2.0f), (int)(my - 3.5f), 0, 4 * (in_play ? SDL_clamp(o->member, 0, 2) : 0),
                                  0, 4, 7, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        }
    }
#undef OX
#undef OY
    char line[16];
    snprintf(line, sizeof line, "LV%02d", (level + 1) % 100);
    hud_text(line, w.x + 3, w.y + 0x56, false, 5);
}

static void draw_radar(const Oke *me, int mode)
{
    if (mode == 0)
        draw_radar_oke(me);
    else if (mode == 1)
        draw_radar_map(me);
}

/* CIndicatorPgChipArea (SetBase FUN_08906e24, update FUN_08907318, draw
 * FUN_08907050), in window 5 (CPU class 3) or 6 (classes 0-2): a small picture of the
 * watched OKE's programs with the chips run this frame marked.
 *   - per class c, from tables in the EBOOT: cell size (0x08bf2e00: 17, 11, 7, 5),
 *     gap (0x08bf2e10), origin (0x08bf2e40), inset (0x08bf2e50), atlas offset u, v
 *     (0x08bf2e20 / 0x08bf2e30), and each program's corner (0x08bf2e60, {x, y} x 3;
 *     class 3 shows the main program and both subs, the others the main only);
 *   - the background bs_cpu0(3 - c) at the main program's corner (FUN_0890756c);
 *   - each chip, cell x cell from bs_chip2 at (corner + origin + column / row x (cell
 *     + gap)): chip types 1-0x34 sort into four groups (0x08c1cbe4), drawn group by
 *     group with palette (3, 1, 0, 2)[group] (0x08bf2df0). The picture's row is the
 *     exit arrow and its column the branch arrow (group 1) or the exit again, each
 *     mapped by (4, 3, 2, 1, 0, 7, 6, 5) (0x08bf2dd0); u = cell x column + u offset,
 *     v = cell x row + v offset (FUN_089075cc, FUN_08907160, FUN_08907964);
 *   - a square cell - 2 x inset wide at each chip this OKE ran this frame (the
 *     COkePgChipHistory, cleared every battle update by FUN_08860344 / FUN_089f3714)
 *     and at the running program's last position, white, or 0xff8080ff when that
 *     chip's result was not 0 (FUN_089076f8, sixteen at most). */
#define CHIP_AREA_CELL 0x003EEE00u   /* 0x08bf2e00 */
#define CHIP_AREA_GAP 0x003EEE10u    /* 0x08bf2e10 */
#define CHIP_AREA_U 0x003EEE20u      /* 0x08bf2e20 */
#define CHIP_AREA_V 0x003EEE30u      /* 0x08bf2e30 */
#define CHIP_AREA_ORIGIN 0x003EEE40u /* 0x08bf2e40 */
#define CHIP_AREA_INSET 0x003EEE50u  /* 0x08bf2e50 */
#define CHIP_AREA_POS 0x003EEE60u    /* 0x08bf2e60 */
#define CHIP_AREA_ARROW 0x003EEDD0u  /* 0x08bf2dd0 */
#define CHIP_AREA_CLUT 0x003EEDF0u   /* 0x08bf2df0 */
#define CHIP_GROUPS 0x00418BE4u      /* 0x08c1cbe4 */

/* The chips each OKE ran since the last frame drawn (the game's COkePgChipHistory);
 * attached in start_battle to OKEs that have no history of their own. */
static PgChipHistory g_chip_trail[MAX_OKES];

static void chip_trail_attach(void)
{
    for (int i = 0; i < g_b.count && i < MAX_OKES; i++)
        if (!g_b.history[i]) {
            g_chip_trail[i].count = 0;
            g_b.history[i] = &g_chip_trail[i];
        }
}

static void chip_trail_clear(void)
{
    for (int i = 0; i < MAX_OKES; i++)
        if (g_b.history[i] == &g_chip_trail[i])
            g_chip_trail[i].count = 0;
}

static int chip_area_word(uint32_t table, int cls, int fallback)
{
    return (int)gamedata_word(table + 4u * (uint32_t)cls, (uint32_t)fallback);
}

typedef struct ChipSquare {
    int x, y;
    bool flag;
} ChipSquare;

/* FUN_08907440 / FUN_08907bd8: a square for program `prog`'s cell `pos`, once. */
static void chip_square_add(ChipSquare *sq, int *n, int cls, const PgChipVm *vm, int prog, int pos, bool flag)
{
    int progs = cls == 3 ? 3 : 1;
    if (prog < 0 || prog >= progs || prog >= PGCHIP_PROGRAM_MAX)
        return;
    int w = vm->prog[prog].width;
    if (w <= 0 || pos < 0 || pos >= w * w || *n >= 16)
        return;
    int step = chip_area_word(CHIP_AREA_CELL, cls, 7) + chip_area_word(CHIP_AREA_GAP, cls, 1);
    int off = chip_area_word(CHIP_AREA_ORIGIN, cls, 2) + chip_area_word(CHIP_AREA_INSET, cls, 1);
    int x = (int16_t)ed_short(CHIP_AREA_POS + 12u * (uint32_t)cls + 4u * (uint32_t)prog, 0) + pos % w * step + off;
    int y = (int16_t)ed_short(CHIP_AREA_POS + 12u * (uint32_t)cls + 4u * (uint32_t)prog + 2u, 0) + pos / w * step + off;
    for (int i = 0; i < *n; i++)
        if (sq[i].x == x && sq[i].y == y) {
            sq[i].flag = flag;
            return;
        }
    sq[(*n)++] = (ChipSquare){x, y, flag};
}

static void draw_chip_area(const Oke *me, int window)
{
    (void)window;
    int cls = hud_cpu_class(me);
    if (cls > 3)
        return;
    const PgChipVm *vm = &me->vm;
    int cell = chip_area_word(CHIP_AREA_CELL, cls, 7), gap = chip_area_word(CHIP_AREA_GAP, cls, 1);
    int origin = chip_area_word(CHIP_AREA_ORIGIN, cls, 2);
    int progs = cls == 3 ? 3 : 1;
    uint32_t pos_at = CHIP_AREA_POS + 12u * (uint32_t)cls;
    char name[32];
    snprintf(name, sizeof name, "parts/bs/bs_cpu%02d.gim", 3 - cls);
    Picture *back = pic(name);
    if (back)
        picture_draw(back, (int16_t)ed_short(pos_at, 0), (int16_t)ed_short(pos_at + 2u, 0), 0, BLEND_ALPHA,
                     0xFFFFFFFF, 0, 0);
    Picture *chips = pic("parts/bs/bs_chip2.gim");
    if (chips) {
        int u0 = chip_area_word(CHIP_AREA_U, cls, 0), v0 = chip_area_word(CHIP_AREA_V, cls, 0);
        for (int group = 0; group < 4; group++) {
            picture_set_palette(chips, chip_area_word(CHIP_AREA_CLUT, group, group));
            for (int prog = 0; prog < progs && prog < PGCHIP_PROGRAM_MAX; prog++) {
                const PgChipProgram *pr = &vm->prog[prog];
                if (!pr->chips || pr->width <= 0)
                    continue;
                int px = (int16_t)ed_short(pos_at + 4u * (uint32_t)prog, 0) + origin;
                int py = (int16_t)ed_short(pos_at + 4u * (uint32_t)prog + 2u, 0) + origin;
                for (int i = 0; i < pr->width * pr->width; i++) {
                    const PgChipCommand *c = &pr->chips[i];
                    int type = pgchip_type(c);
                    if (type <= 0 || type >= 0x36 || type == 0x35)
                        continue;
                    int g = (int8_t)ed_byte(CHIP_GROUPS + (uint32_t)type, 0xFF);
                    if (g != group)
                        continue;
                    int exit = c->b[1] & 0x0F, branch = c->b[1] >> 4;
                    if (exit > 7)
                        continue;
                    int col = group == 1 && branch < 8 ? branch : exit;
                    int u = cell * chip_area_word(CHIP_AREA_ARROW, col, 0) + u0;
                    int v = cell * chip_area_word(CHIP_AREA_ARROW, exit, 0) + v0;
                    picture_draw_rect(chips, px + i % pr->width * (cell + gap), py + i / pr->width * (cell + gap), 0,
                                      u, v, cell, cell, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
                }
            }
        }
        picture_set_palette(chips, -1);
    }
    /* the chips run this frame, then where the running program stands */
    ChipSquare sq[16];
    int n = 0;
    const PgChipHistory *h = me->index >= 0 && me->index < MAX_OKES ? g_b.history[me->index] : NULL;
    for (int i = 0; h && i < h->count; i++) {
        const PgChipHistoryEntry *e = &h->entries[i];
        if (e->result >= 0 && e->result < 0x14)
            chip_square_add(sq, &n, cls, vm, e->program, e->position, e->result != 0);
    }
    if (vm->current >= 0 && vm->current < PGCHIP_PROGRAM_MAX)
        chip_square_add(sq, &n, cls, vm, vm->current, vm->prog[vm->current].last_pos,
                        vm->prog[vm->current].last_result != 0);
    int size = cell - 2 * chip_area_word(CHIP_AREA_INSET, cls, 1);
    for (int i = 0; i < n; i++)
        fill_rect(sq[i].x, sq[i].y, size, size, sq[i].flag ? 0xFF8080FFu : 0xFFFFFFFFu);
}

/* ---- The lock-on reticle (CIndicatorMarker, FUN_089056a0 -> FUN_089063f0 and
 * FUN_08904f90) ----
 * For the watched OKE's lock target (+0x9f74), when its marker point and the point
 * 1.5 under it are both on screen: four corner brackets round the screen box of the
 * target's 3D box (CBattleOke +0xb164, eight corners projected, the 2D box round
 * them). Each corner is two bars (sprites, colour 0x40e4a2ff, added to the screen:
 * src alpha + dst) and two red lines (0xff514ee9) from the tables at 0x08bf2d3e
 * (bars: x, y, w, h) and 0x08bf2d7e (lines: x, y, dx, dy), moved out by the fly-in
 * value times the corner's sign (0x08bf2dbe / 0x08bf2dc6). A corner shows only while
 * its point is within 1.5 of the screen in NDC.
 * When the lock target changes (the same OKE watched), the fly-in runs from 136 to 0
 * over 0.2 s (0x08bf2ab0), easing (FUN_08904b20 / the CTimeValue in the marker:
 * (e^-4 + 1 - e^(-4 t / 0.2)) x (0 - 136) + 136). While it runs no text shows.
 * After it: from the bottom-right corner a line strip in the team colour (indicator
 * colour 0x12 for an even team, 0x11 for an odd one) goes 8 right and 9 down, then
 * 34 right; over it "%dM", the 2D distance rounded (FUN_0881ee54), in font style 1,
 * and under it style 2 "BODY", or "W%d" for the sight's part +0x9f80 (Change Sight
 * Location), both white (colour 5), at x + 10. */
#define LOCK_BARS 0x003EED3Eu  /* 0x08bf2d3e */
#define LOCK_LINES 0x003EED7Eu /* 0x08bf2d7e */
#define LOCK_DX 0x003EEDBEu    /* 0x08bf2dbe */
#define LOCK_DY 0x003EEDC6u    /* 0x08bf2dc6 */
#define LOCK_TIME 0x003EEAB0u  /* 0x08bf2ab0 */
#define LOCK_FLY 136.0f

/* CIndicatorMarker::Update (FUN_08904b20), each battle update. */
static void lock_update(float dt)
{
    if (g_lock.on && g_lock.t < g_lock.dur)
        g_lock.t += dt;
    const Oke *me = &g_b.oke[g.watch];
    if (!oke_alive(me)) {
        g_lock.target = -1;
        g_lock.watched = -1;
        return;
    }
    int target = me->locked ? me->target : -1;
    if (g_lock.watched == g.watch && target != g_lock.target) {
        float dur = ed_float(LOCK_TIME, 0.2f);
        if (dur > 0.0f) {
            g_lock.t = 0.0f;
            g_lock.dur = dur;
            g_lock.on = true;
        }
    }
    g_lock.target = target;
    g_lock.watched = g.watch;
}

/* Field point (x, height over the OKE's ground, y) -> NDC; false when it's not
 * 2 in front of the eye (FUN_08905550). */
static bool lock_ndc(float fx, float h, float fy, float ground, float *nx, float *ny)
{
    float p[3], sx, sy;
    world_pos(fx, fy, p);
    p[1] = ground + h;
    const float *e = g_scene.cam_eye, *a = g_scene.cam_at;
    float f[3] = {a[0] - e[0], a[1] - e[1], a[2] - e[2]};
    float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl < 1e-6f || ((p[0] - e[0]) * f[0] + (p[1] - e[1]) * f[1] + (p[2] - e[2]) * f[2]) / fl < 2.0f)
        return false;
    if (!project(p, &sx, &sy))
        return false;
    *nx = sx / 240.0f - 1.0f;
    *ny = 1.0f - sy / 136.0f;
    return true;
}

static void draw_lock_on(const Oke *me)
{
    if (!oke_alive(me) || !me->locked || me->target < 0 || me->target >= g_b.count)
        return;
    const Oke *t = &g_b.oke[me->target];
    if (!oke_alive(t))
        return;
    /* the marker's point (its +1.5 under) must be on screen */
    float anchor[3], sx, sy;
    world_pos(t->x, t->y, anchor);
    float ground = anchor[1];
    anchor[1] += t->motion.h + g_scene.top[t->index];
    if (!project(anchor, &sx, &sy) || fabsf(sx / 240.0f - 1.0f) > 1.5f || fabsf(1.0f - sy / 136.0f) > 1.5f)
        return;
    float fly = 0.0f;
    if (g_lock.on && g_lock.t < g_lock.dur)
        fly = ((expf(-4.0f) + 1.0f) - expf(-4.0f * g_lock.t / g_lock.dur)) * (0.0f - LOCK_FLY) + LOCK_FLY;

    /* the screen box round the 3D box's eight corners */
    float lo[3], hi[3];
    oke_bounds(t, lo, hi);
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    for (int k = 0; k < 8; k++) {
        float nx, ny;
        if (!lock_ndc((k & 1) ? hi[0] : lo[0], (k & 2) ? hi[1] : lo[1], (k & 4) ? hi[2] : lo[2], ground, &nx, &ny))
            return; /* the game projects them regardless; behind the eye the box means nothing */
        if (k == 0 || nx < x0) x0 = nx;
        if (k == 0 || nx > x1) x1 = nx;
        if (k == 0 || ny < y0) y0 = ny;
        if (k == 0 || ny > y1) y1 = ny;
    }
    const float corner[4][2] = {{x0, y1}, {x1, y1}, {x0, y0}, {x1, y0}}; /* TL, TR, BL, BR */
    ColorVertex *bars = sceGuGetMemory(16 * (int)sizeof *bars);
    FColorVertex *lines = sceGuGetMemory(16 * (int)sizeof *lines);
    if (!bars || !lines)
        return;
    int nb = 0, nl = 0;
    float lx = (x1 + 1.0f) * 0.5f * 480.0f, ly = (1.0f - y0) * 0.5f * 272.0f;
    for (int c = 0; c < 4; c++) {
        if (fabsf(corner[c][0]) > 1.5f || fabsf(corner[c][1]) > 1.5f)
            continue;
        float px = (corner[c][0] + 1.0f) * 0.5f * 480.0f, py = (1.0f - corner[c][1]) * 0.5f * 272.0f;
        int ix = (int)(px + fly * (float)(int16_t)ed_short(LOCK_DX + 2u * (uint32_t)c, (c & 1) ? 1 : -1));
        int iy = (int)(py + fly * (float)(int16_t)ed_short(LOCK_DY + 2u * (uint32_t)c, (c & 2) ? 1 : -1));
        for (int k = 0; k < 2; k++) {
            uint32_t b = LOCK_BARS + 16u * (uint32_t)c + 8u * (uint32_t)k;
            uint32_t l = LOCK_LINES + 16u * (uint32_t)c + 8u * (uint32_t)k;
            int bx = (int16_t)ed_short(b, 0), by = (int16_t)ed_short(b + 2, 0);
            int bw = (int16_t)ed_short(b + 4, 0), bh = (int16_t)ed_short(b + 6, 0);
            bars[nb++] = (ColorVertex){0x40E4A2FFu, (int16_t)(ix + bx), (int16_t)(iy + by), 0, 0};
            bars[nb++] = (ColorVertex){0x40E4A2FFu, (int16_t)(ix + bx + bw), (int16_t)(iy + by + bh), 0, 0};
            int ax = (int16_t)ed_short(l, 0), ay = (int16_t)ed_short(l + 2, 0);
            int dx = (int16_t)ed_short(l + 4, 0), dy = (int16_t)ed_short(l + 6, 0);
            lines[nl++] = (FColorVertex){0xFF514EE9u, (float)(ix + ax), (float)(iy + ay), 0.0f};
            lines[nl++] = (FColorVertex){0xFF514EE9u, (float)(ix + ax + dx), (float)(iy + ay + dy), 0.0f};
        }
        if (c == 3) { /* the leader line starts at the bottom-right corner */
            lx = px;
            ly = py;
        }
    }
    if (nb) {
        sceGuDisable(GU_TEXTURE_2D);
        sceGuEnable(GU_BLEND);
        sceGuBlendFunc(0, 2, 10, 0, 0xFFFFFFFF); /* add: src x alpha + dst */
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, nb, NULL, bars);
        picture_set_blend(BLEND_ALPHA);
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, nl, NULL, lines);
    }
    if (fly > 0.0f)
        return;

    /* FUN_08904f90: the distance and the part, and their leader line */
    char text[16];
    int dist = (int)(hypotf(me->x - t->x, me->y - t->y) + 0.5f);
    snprintf(text, sizeof text, "%dM", dist);
    int tx = (int)(lx + 8.0f + 2.0f), ty = (int)(ly - 1.0f);
    hud_text_queue(text, tx, ty, 1, 0, 5);
    if (me->sight_part < 0)
        snprintf(text, sizeof text, "BODY");
    else
        snprintf(text, sizeof text, "W%d", me->sight_part + 1);
    hud_text_queue(text, tx, ty + 11, 2, 0, 5);
    uint32_t col = hud_color((t->side & 1) == 0 ? 0x12 : 0x11);
    FColorVertex *v = sceGuGetMemory(3 * (int)sizeof *v);
    if (v) {
        float ey = ly - 1.0f + 8.0f + 2.0f;
        v[0] = (FColorVertex){col, lx, ly, 0.0f};
        v[1] = (FColorVertex){col, lx + 8.0f, ey, 0.0f};
        v[2] = (FColorVertex){col, lx + 8.0f + 34.0f, ey, 0.0f};
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_LINE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 3, NULL, v);
    }
}

/* CIndicatorWarning (battle_warning.c): updated with the weapon window's clock,
 * drawn after the markers (FUN_08916788). */

static void warning_sound(int se)
{
    sound_se(se, 1.0f); /* CSound::SEPlay at 1.0 (FUN_08b36b6c) */
}

static bool warning_off(void)
{
    return savedata_display_setting(6) == 1; /* Abnormal Status Warning (FUN_0889c4bc) */
}

static void warning_update(float dt)
{
    battle_warning_update(&g_warn, &g_b, g.watch, warning_off(), dt, warning_sound);
}

/* FUN_08911e60 / FUN_08912058: the watched OKE's lists, oldest first, upwards: the
 * short ones as bs_mtxt0 rows (64 x 12) at x 416 from y 142, 14 apart; the eternal
 * ones as bs_jtxt0 rows (160 x 10) at x 160 from y 205, 12 apart, only OUT OF FIELD
 * once the OKE has blown up (+0xb6a8). White with the warning's alpha. */
static uint32_t warning_alpha(float a)
{
    float v = a * 255.0f;
    uint32_t n = v > 0.0f ? (uint32_t)v : 0u;
    return (n < 0xFF ? n : 0xFFu) << 24 | 0xFFFFFFu;
}

static void draw_warnings(const Oke *me)
{
    int k = me->index;
    if (warning_off() || k < 0 || k >= WARN_OKES)
        return;
    Picture *m = g_warn.n_short[k] ? pic("parts/bs/bs_mtxt0.gim") : NULL;
    for (int i = 0, y = 0x8e; m && i < g_warn.n_short[k]; i++, y -= 0xe) {
        const WarnShort *s = &g_warn.shorts[k][i];
        picture_draw_rect(m, 0x1a0, y, 0, 0, battle_warning_short_row(s) * 12, 0x40, 12, BLEND_ALPHA,
                          warning_alpha(s->alpha), 0, 0);
    }
    Picture *j = g_warn.n_eternal[k] ? pic("parts/bs/bs_jtxt0.gim") : NULL;
    for (int i = 0, y = 0xcd; j && i < g_warn.n_eternal[k]; i++) {
        const WarnEternal *e = &g_warn.eternal[k][i];
        if (me->wrecked && e->type != 0)
            continue;
        picture_draw_rect(j, 0xa0, y, 0, 0, e->type * 10, 0xa0, 10, BLEND_ALPHA, warning_alpha(e->alpha), 0, 0);
        y -= 0xc;
    }
}

/* CIndicatorAlert (battle_alert.c): the watched OKE's Alert chip. */
static int alert_play(int se)
{
    return sound_se(se, 1.0f); /* CSound::SEPlay at 1.0 (FUN_08b36b6c) */
}

static void alert_step(float dt)
{
    battle_alert_step(&g_alert, &g_b, g.watch, dt, alert_play, sound_se_stop);
}

static void draw_alert_part(const char *name, int type)
{
    AlertSprite s;
    Picture *p = pic(name);
    if (p && battle_alert_sprite(type, &s))
        picture_draw_rect(p, s.x, s.y, 0, s.u, s.v, s.w, s.h, BLEND_ALPHA, 0xC01F1FFFu, 0, 0);
}

/* FUN_0890099c: the arrow of its direction, then the frame, both red and see-through. */
static void draw_alert(const Oke *me)
{
    if (me->alert_display < 0)
        return;
    if (me->alert_display < ALERT_FRAME)
        draw_alert_part("parts/bs/alert_arrow.gim", me->alert_display);
    draw_alert_part("parts/bs/alert_frm.gim", ALERT_FRAME);
}

/* CIndicatorWnd's draw (FUN_08916788): markers, then the windows of CIndicatorBase
 * (FUN_08901428: every shown window but 9, and 7 only with its console's lines),
 * then each indicator whose window shows, the time last. */
bool g_battle_hints;

static void draw_hud(void)
{
    const Oke *me = &g_b.oke[g.watch];
    bool shown[WND_COUNT];
    int radar_mode;
    hud_windows(me, shown, &radar_mode);
    draw_markers(me);
    draw_lock_on(me);
    draw_alert(me);
    draw_warnings(me);
    /* The gun sight (CIndicatorMarker's draw FUN_089063f0, FUN_0883c5a4): only while a
     * weapon is asked for. At the sight's own point (FUN_0883b3e8), gunsite (bs part
     * 0x24) as an 18 x 16 sprite of its top-left 18 x 18 (FUN_0890521c: x - 9 .. x + 9,
     * y - 8 .. y + 8), first in black one pixel right and down, then white; by it the
     * shots still to go. Then gundot (0x25) the same size, added to the screen
     * (FUN_089052e4: blend src alpha + fixed white), where the held weapon's muzzle
     * points. Before 2026-12-20 the port drew one mark at the eased point +0x70, gunsite
     * while locked and gundot otherwise. */
    float sp[3], dp[3], sx, sy;
    bool dot_on;
    if (battle_gun_sight(me, sp, &dot_on, dp)) {
        Picture *site = pic("parts/bs/gunsite.gim"), *dot = pic("parts/bs/gundot.gim");
        float p[3];
        world_pos(sp[0], sp[2], p);
        p[1] = sp[1];
        if (site && project(p, &sx, &sy) && sx > 0 && sx < 480 && sy > 0 && sy < 272) {
            int x = (int)sx - 9, y = (int)sy - 8;
            picture_draw_ex(site, x + 1, y + 1, 0, 18, 16, 0, 0, 18, 18, BLEND_ALPHA, 0xFF000000, 1, 1, 0, 0);
            picture_draw_ex(site, x, y, 0, 18, 16, 0, 0, 18, 18, BLEND_ALPHA, 0xFFFFFFFF, 1, 1, 0, 0);
            /* FUN_089053e4: by the sight, the shots the firing weapon still has to send
             * (FUN_0883fe6c: the first slot with shots queued, +0x48 + +0x4c), font style
             * 1 in indicator colour 0x13, at x + 12. */
            if (me->firing >= 0 && me->burst_left > 0 && me->ammo[me->firing] > 0) {
                char n[12];
                snprintf(n, sizeof n, "%d", me->burst_left);
                hud_text_queue(n, (int)sx + 12, (int)sy, 1, 0, 0x13);
            }
        }
        if (dot_on && dot) {
            world_pos(dp[0], dp[2], p);
            p[1] = dp[1];
            if (project(p, &sx, &sy) && sx > 0 && sx < 480 && sy > 0 && sy < 272)
                picture_draw_ex(dot, (int)sx - 9, (int)sy - 8, 0, 18, 16, 0, 0, 18, 18, BLEND_ADD, 0xFFFFFFFF, 1, 1,
                                0, 0);
        }
    }
    hud_text_flush(); /* the marker's own CIndicatorFont (FUN_08903708 at its draw's end) */
    bool console = shown[WND_CONSOLE] && !console_hidden(me);
    for (int w = 0; w < WND_COUNT; w++)
        if (shown[w] && w != WND_COUNTER && (w != WND_CONSOLE || console))
            draw_hud_window(w);
    g_hud_texts = 0;
    if (shown[WND_CHIPS_C3] || shown[WND_CHIPS])
        draw_chip_area(me, shown[WND_CHIPS_C3] ? WND_CHIPS_C3 : WND_CHIPS);
    if (console)
        draw_console(me);
    if (shown[WND_DAMAGE])
        draw_damage_list(me);
    if (shown[WND_WEAPON]) {
        draw_weapons(me);
        draw_weapon_name(me);
    }
    if (shown[WND_STATUS]) {
        draw_status(me);
        draw_action(me);
        draw_friends(me);
    }
    if (shown[WND_RADAR])
        draw_radar(me, radar_mode);
    hud_text_flush(); /* FUN_08903708: the CIndicatorFont queue, after the windows */
    if (shown[WND_TIME])
        draw_time();
    if (g_battle_hints)
        draw_hints();
}

/* The battle's end: the port's banner over the battle for RESULT_BANNER s, then the
 * game's result screen (CBattleSceneMngr mode 2, battle_result.c). What the game shows
 * between the battle's end and mode 2 (CBattleScene's end) isn't traced. */
#define RESULT_BANNER 1.0f

static void draw_battle(void)
{
    if (g.screen == SCR_RESULT && g.result_panels) {
        battle_result_draw();
        if (g.replay_menu) /* FUN_0887d318: the result window dims (black, alpha 0x80) */
            ui_fill(0, 0, 480, 272, 0x80000000u);
        if (!g.direct)
            replay_menu_draw();
        if (g.asking_leave)
            ui_ask_draw(&g.ask);
        return;
    }
    if (!cam_modes_on()) {
        update_camera(g.screen == SCR_BATTLE && g.t >= START_BANNER ? 1.0f / 60.0f : 0.0f);
    } else if (g_cam_req.on) {
        g_cam_req.on = false;
        float dt = g_cam_req.dt;
        g_cam_req.dt = 0.0f;
        camera_tick_now(dt, g_cam_req.pad_on, g_cam_req.paused);
    } else if (!g_scene.cam_valid) {
        camera_tick_now(0.0f, false, false); /* before the first update */
    }
    draw_scene3d();
    /* The battle-end dimming (FUN_088689c8 -> FUN_088632cc / FUN_0886356c): the
     * stage's ambient and lights lose brightness (their Y, scaled by f x 0.8 + 0.2)
     * from 1 s after the judge found the battle over. Stand-in: the 3D picture is
     * darkened by the same factor under a black layer (the HUD stays). */
    float fade = battle_end_fade(&g_b);
    if (fade < 1.0f) {
        uint32_t a = (uint32_t)((1.0f - (fade * 0.8f + 0.2f)) * 255.0f + 0.5f);
        ui_fill(0, 0, 480, 272, a << 24);
    }
    if (!replay_movie_hide_hud()) /* a movie conversion in Display Mode (0x7E Yes) */
        draw_hud();
    if (g.screen == SCR_BATTLE) {
        draw_start_signal();
        battle_pause_draw();
    }
    if (g.screen == SCR_RESULT) {
        static const char *k_names[3] = {"parts/bs/rs_vict0.gim", "parts/bs/rs_lose0.gim",
                                         "parts/bs/rs_drow0.gim"};
        Picture *p = pic(k_names[g_b.result]);
        picture_draw(p, 240 - picture_width(p) / 2, 112, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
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
    g_scene.land_map = -1;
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

/* Network Play (CNetPlayGameFlow mode 2, FUN_0897d308): the Battle screen alone, in
 * Story or Battle play mode as the player's save is (battle_menu_start_net). */
void battle_mode_start_net(bool story)
{
    mode_start(story, false);
    battle_menu_start_net(story);
}

/* ---- replays ---- */

/* The replay has ended or was stopped: back to the result screen of the battle it
 * replayed, where the Replay Menu is again. */
static void replay_finish(void)
{
    g_b.result = g.play->result;
    g.play = NULL;
    int movie = replay_movie_active() ? replay_movie_finish(g.movie_stopped) : -1;
    g.movie_stopped = false;
    if (g.play_from_menu) { /* back to the System Menu's Replay */
        g.play_from_menu = false;
        sound_bank_close(SE_BANK_BATTLE);
        battle_menu_resume();
        if (movie >= 0) /* the conversion's message (0x80 + status) */
            battle_menu_movie_message(movie);
        enter(SCR_MENU);
        return;
    }
    enter(SCR_RESULT);
}

/* One update of a replay (Start Replay, FUN_0887dd8c item 0 -> state 0xB): the
 * recorded steps the clock has reached, each with its own length and the pad it was
 * recorded with (CReplayController), at the Battle Speed setting as in a battle. */
static void replay_play(float dt)
{
    const Replay *r = g.play;
    int speed = savedata_display_setting(BMENU_SPEED);
    if (replay_movie_active()) /* the movie keeps the battle's own time (port's choice) */
        speed = BSPEED_NORMAL;
    float unused;
    int budget = 1 << 30;
    if (speed == BSPEED_FAST)
        budget = 30;
    else if (speed == BSPEED_SLOW || speed == BSPEED_FRAME)
        budget = battle_speed_steps(speed, dt, &g.speed_clock, &unused);
    else
        g.play_acc += dt;
    uint64_t t0 = SDL_GetTicksNS();
    int ran = 0;
    while (g.play_at < r->steps && g_b.result < 0 && ran < budget) {
        const ReplayStep *st = &r->step[g.play_at];
        if (speed != BSPEED_FAST && speed != BSPEED_SLOW && speed != BSPEED_FRAME) {
            if (g.play_acc + 1e-6f < st->dt)
                break;
            g.play_acc -= st->dt;
        } else if (ran > 0 && SDL_GetTicksNS() - t0 > 12000000u) {
            break;
        }
        g_b.pad_buttons = st->buttons;
        g_b.pad_lx = st->lx;
        g_b.pad_ly = st->ly;
        chip_trail_clear();
        battle_sim_step(&g_b, st->dt);
        alert_step(st->dt);
        debris_step(st->dt);
        console_update();
        damage_list_update(&g_dlist, g_b.dmg_log, g_b.n_dmg_log, st->dt); /* FUN_08902674 */
        g.play_at++;
        ran++;
    }
    if (ran > 0) {
        g_weapon_clock += dt;
        if (g_weapon_clock >= 0.5f)
            g_weapon_clock -= 0.5f;
        lock_update(dt);
        weapon_name_tick(dt); /* FUN_08914470, with FUN_0891312c */
        warning_update(dt);
        smoke_update(dt);
        oke_light_update(dt);
    }
    if (g_b.result >= 0 || g.play_at >= r->steps) {
        uint32_t h = replay_hash(&g_b);
        /* (a --battle-result battle ends by fiat, so only the steps and the digest count) */
        bool same = g.play_at == r->steps && h == r->end_hash;
        SDL_Log("[replay] ended after %d of %d steps, %.1f s, result %d: %s", g.play_at, r->steps, g_b.time,
                g_b.result, same ? "the same as the battle" : "NOT the same as the battle (out of step)");
        replay_finish();
    }
}

/* The Replay Menu (CBattleSceneMngr +0x70, a CTopMenuWnd made in FUN_0887be60 on
 * parts 0xC / 0xD / 0x85 with the design strings 0xDE-0xE0, opened by state 3
 * FUN_0887d318 under the title 0xDD in colour 4, help 0xE1 + item). Triangle on the
 * result screen opens it (state 2's update) when the battle was recorded. */
enum { RITEM_START, RITEM_SAVE, RITEM_CAMERA };

static void replay_menu_open(void)
{
    /* At the left under the title band, as the owner's PPSSPP shot shows it
     * (FUN_0887d318: y = the title's height + 2). */
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0);
    Picture *btn = ui_part(0xC);
    ui_menu_init(&g.rmenu, 0, 0x18 + 2, btn ? picture_height(btn) - 5 : 19, 8, st);
    for (int i = 0; i < 3; i++) {
        ui_menu_add(&g.rmenu, design_string(0xDE + i, 1), i, 0xE1 + i, 0xC, 0xD);
    }
    ui_menu_open(&g.rmenu);
    g.replay_menu = true;
    g.titles_used = true;
}

/* FUN_0887dd8c: cross closes (state 2), circle runs the item. */
static void replay_menu_update(float dt)
{
    ui_menu_update(&g.rmenu, dt);
    ui_menu_input(&g.rmenu);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        ui_menu_close(&g.rmenu);
        g.replay_menu = false;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    int id = ui_menu_id(&g.rmenu);
    if (id == RITEM_SAVE) { /* state 4: CReplayFileWnd (+0x270) to save */
        sound_se(SE_DECIDE, 1.0f);
        replay_files_open(true);
        g.saving_replay = true;
        return;
    }
    if (id == RITEM_CAMERA) { /* mode 5 (FUN_08879ce8): the editor on the record */
        Replay *r = replay_last_edit();
        if (!r)
            return;
        sound_se(SE_DECIDE, 1.0f);
        replay_camera_edit_open(r, (int)g_b.time);
        g.editing_camera = true;
        return;
    }
    sound_se(SE_DECIDE, 1.0f);
    g.replay_menu = false;
    menu_title_reset();
    g.titles_used = false;
    g.play = replay_last();
    if (g.play && start_battle()) {
        enter(SCR_BATTLE);
    } else {
        g.play = NULL;
        SDL_Log("[replay] couldn't start the replay");
    }
}

static void replay_menu_draw(void)
{
    if (g.saving_replay) { /* the screen over the result, its own band */
        replay_files_draw();
        return;
    }
    if (g.editing_camera) { /* the editor covers the screen (window at 0,0) */
        replay_camera_edit_draw();
        battle_menu_field_draw();
        return;
    }
    MenuTitle t = {design_string(0xDD, 1), 4};
    if (g.titles_used) /* the band slides in and out with the menu */
        menu_title_draw(&t, g.replay_menu ? 1 : 0);
    if (g.replay_menu) {
        ui_menu_draw(&g.rmenu);
        const UiMenuItem *it = &g.rmenu.item[g.rmenu.cursor];
        ui_help_draw(design_string(it->help, 1));
    } else if (replay_last()) { /* state 2's key guide, 0xD3 */
        TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
        key_guide_draw(design_string(0xD3, 1), ui_part(0xE0), &st, 4, 0xFD - 21, 1.0f);
    }
}

/* FUN_0887b42c: the result screen closes, back to the menus. */
static void leave_result(void)
{
    net_battle_end();
    if (g.titles_used) /* the menus draw their own bands again */
        menu_title_reset();
    g.titles_used = false;
    sound_se(SE_DECIDE, 1.0f);
    sound_bank_close(SE_BANK_BATTLE);
    if (g.direct) { /* --mission: back to the title */
        g.exit_request = true;
        return;
    }
    battle_menu_battle_over(g_b.result);
    battle_menu_resume();
    enter(SCR_MENU);
}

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
        else if (r == 2) /* the battle couldn't start: back to the screen that asked */
            battle_menu_resume();
        else if (r == 3) { /* System Menu, Replay, Play Replay */
            g.play = replay_files_loaded();
            g.play_from_menu = true;
            int movie = replay_movie_chosen() >= 0 && g.play ? replay_movie_start() : -1;
            if (movie > 0) { /* couldn't start converting: 0x80 + status */
                g.play = NULL;
                g.play_from_menu = false;
                battle_menu_resume();
                battle_menu_movie_message(movie);
            } else if (g.play && start_battle()) {
                enter(SCR_BATTLE);
            } else {
                if (replay_movie_active())
                    replay_movie_finish(true);
                SDL_Log("[replay] couldn't start the replay");
                g.play = NULL;
                g.play_from_menu = false;
                battle_menu_resume();
            }
        }
        break;
    }
    case SCR_BATTLE: {
        if (replay_movie_active()) { /* converting: SELECT stops (0x7F), the frame goes in */
            if (pad_pressed(PSP_CTRL_SELECT) && g.play) {
                SDL_Log("[movie] stopped with SELECT");
                g.movie_stopped = true;
                replay_finish();
                break;
            }
            replay_movie_tick(dt);
        }
        if (g.net) { /* Network Play: the session runs; a desync or the host leaving stops it */
            netplay_battle_update();
            bool ends = false;
            uint32_t at = 0;
            bool desync = netlock_desync(&at);
            if ((netplay_battle_notice_pending(&ends) && ends) || desync) {
                SDL_Log("[battle] network battle stopped: %s", desync ? "desync" : "Network Play is over");
                net_battle_end();
                sound_bank_close(SE_BANK_BATTLE);
                battle_menu_resume();
                if (desync)
                    battle_menu_net_battle_over("The battle went out of step between the PCs,\nso it was stopped.");
                enter(SCR_MENU);
                break;
            }
        }
        /* START pauses, SELECT opens the battle menu (battle_pause.c). In a network
         * battle they only ask, once the battle runs: the request travels with the pad
         * and takes effect on the frame it is stamped for, on every PC. */
        int action = g.net && g.t < START_BANNER ? BPAUSE_NONE : battle_pause_update(dt, g_b.oke[g.watch].manual);
        if (action == BPAUSE_RESTART) { /* the restart question yes (FUN_0885f9c4) */
            SDL_Log("[battle] restart");
            if (start_battle())
                enter(SCR_BATTLE);
            else
                g.exit_request = true;
            break;
        }
        if (action == BPAUSE_END && g.play) { /* a replay stops: back to the result */
            SDL_Log("[replay] stopped from the battle menu");
            replay_finish();
            break;
        }
        if (action == BPAUSE_END) { /* the end question / the quit question yes (FUN_0885f96c) */
            SDL_Log("[battle] ended from the battle menu");
            sound_bank_close(SE_BANK_BATTLE);
            if (g.direct) {
                g.exit_request = true;
                break;
            }
            battle_menu_resume();
            enter(SCR_MENU);
            break;
        }
        /* CBattleScene's update: with the battle menu open (pause flag 1) neither the
         * OKE switch nor the camera runs; START's pause (flag 0) stops the battle and
         * Active's cuts, but the switch and the other camera modes still work. */
        if (!battle_pause_menu_open()) {
            switch_watch();
            camera_tick(dt, true, battle_pause_holds());
        }
        battle_sounds_update();
        if (battle_pause_holds() && !g.net) { /* a network battle's frames keep coming */
            g.t -= dt; /* the countdown (+0xd4b70) waits too */
            break;
        }
        if (g_battle_forced_result >= 0 && g_battle_forced_result <= 2 && g.t >= START_BANNER + 1.0f &&
            g_b.result < 0 && !g.play) {
            g_b.result = g_battle_forced_result;
            SDL_Log("[battle] ended as result %d (--battle-result)", g_b.result);
            replay_record_end(&g_b);
            enter(SCR_RESULT);
            break;
        }
        if (g.t >= START_BANNER && g.t - dt < START_BANNER)
            sound_se(SE_START, 1.0f); /* FUN_0890ffd4(10) as the signal goes */
        if (g.t >= START_BANNER) {
            if (g.play) {
                replay_play(dt);
                break;
            }
            g_b.pad_buttons = pad_buttons();
            pad_stick(&g_b.pad_lx, &g_b.pad_ly);
            uint32_t my_btn = g_b.pad_buttons;
            uint8_t my_lx = g_b.pad_lx, my_ly = g_b.pad_ly;
            if (g.net) { /* the local pad goes to the lockstep only: the state stays alike */
                g_b.pad_buttons = 0;
                g_b.pad_lx = g_b.pad_ly = 0x80;
            }
            /* Battle Speed (display word 11): CBattleScene's update steps the battle
             * once, every 0.1 s (Slow) or 0.5 s (Frame), or as fast as it can with
             * one frame drawn in 30 (Fast; here 30 steps, cut short after ~12 ms).
             * A network battle is always Normal at the fixed step. */
            float step_dt;
            int steps = battle_speed_steps(g.net ? BSPEED_NORMAL : savedata_display_setting(BMENU_SPEED), dt,
                                           &g.speed_clock, &step_dt);
            uint64_t t0 = SDL_GetTicksNS();
            uint8_t my_flags = battle_pause_net_flags();
            if (g.net && battle_pause_menu_open()) { /* the menu has the pad */
                my_btn = 0;
                my_lx = my_ly = 0x80;
            }
            if (g.net && steps == 0) /* keep our newest pad going out while nothing steps */
                netlock_local(g.net_frame, my_btn, my_lx, my_ly, my_flags);
            int stepped = 0;
            for (int i = 0; i < steps && g_b.result < 0; i++) {
                if (i > 0 && SDL_GetTicksNS() - t0 > 12000000u)
                    break;
                if (g.net) { /* CanProgress (FUN_088afc70): every live port's pad is here */
                    netlock_local(g.net_frame, my_btn, my_lx, my_ly, my_flags);
                    if (!netlock_ready(g.net_frame)) {
                        if (!g.net_waiting)
                            SDL_Log("[battle] network: waiting for the others' pads at frame %u", (unsigned)g.net_frame);
                        g.net_waiting = true;
                        g.speed_clock.acc = 0.0f; /* no catching up in a burst */
                        break;
                    }
                    g.net_waiting = false;
                    for (int p = 0; p < NETLOCK_PORTS; p++)
                        netlock_pad(p, g.net_frame, &g_b.port_buttons[p], &g_b.port_lx[p], &g_b.port_ly[p]);
                    /* The frame's flags (FUN_08864c64): this PC's own pause / menu
                     * follow them; while any port has one, the frame passes without a
                     * battle step (FUN_088afe58(.., 3)), alike on every PC. */
                    uint8_t own = netlock_flags(netplay_battle_slot(), g.net_frame);
                    uint8_t others = netlock_flags_others(g.net_frame);
                    battle_pause_net_frame(own, others);
                    if (own | others) {
                        net_frame_done();
                        continue;
                    }
                }
                /* The game clears the chip history every battle update (FUN_089f3714),
                 * so the chip window shows the last step's chips, also while Slow or
                 * Frame waits. */
                chip_trail_clear();
                replay_record_step(step_dt, g_b.pad_buttons, g_b.pad_lx, g_b.pad_ly);
                battle_sim_step(&g_b, step_dt);
                alert_step(step_dt);
                stepped++;
                if (g.net)
                    net_frame_done();
                debris_step(step_dt);
                replay_record_second(&g_b);
                console_update(); /* FUN_08915348 -> FUN_08908070, each battle update */
                damage_list_update(&g_dlist, g_b.dmg_log, g_b.n_dmg_log, step_dt); /* FUN_08902674 */
            }
            if (g.net ? stepped > 0 : steps > 0) { /* FUN_0891312c: the weapon window's 0.5 s blink clock */
                g_weapon_clock += dt;
                if (g_weapon_clock >= 0.5f)
                    g_weapon_clock -= 0.5f;
                lock_update(dt);
                weapon_name_tick(dt); /* FUN_08914470, with FUN_0891312c */
                warning_update(dt);
                smoke_update(dt);
                oke_light_update(dt);
            }
            if (g_b.result >= 0) {
                static const char *k_res[3] = {"you win", "you lose", "draw"};
                SDL_Log("[battle] over after %.1f s: %s (OKEs left %d vs %d, durability %d%% vs %d%%)", g_b.time,
                        k_res[g_b.result], battle_team_alive(&g_b, 0), battle_team_alive(&g_b, 1),
                        battle_team_percent(&g_b, 0), battle_team_percent(&g_b, 1));
                replay_record_end(&g_b);
                enter(SCR_RESULT);
            }
        }
        break;
    }
    case SCR_RESULT:
        if (g.net) { /* the last pads keep going out until this PC leaves the result */
            netplay_battle_update();
            netlock_local(g.net_frame, 0, 0x80, 0x80, 0);
            bool ends = false;
            if (netplay_battle_notice_pending(&ends) && ends) {
                net_battle_end();
                sound_bank_close(SE_BANK_BATTLE);
                battle_menu_resume();
                enter(SCR_MENU);
                break;
            }
        }
        camera_tick(dt, false, false);
        if (!g.result_panels) {
            if (g.t < RESULT_BANNER)
                break;
            g.result_panels = true; /* mode 10 -> 2 (FUN_0887a9c0) */
            battle_result_open();
        }
        battle_result_update(dt);
        if (g.saving_replay) {
            if (replay_files_update(dt) == REPLAY_FILES_RUNNING)
                break;
            g.saving_replay = false; /* back to the Replay Menu */
            menu_title_reset();
            ui_menu_open(&g.rmenu);
            break;
        }
        if (g.editing_camera) { /* FUN_0887abcc: back to the Replay Menu */
            if (battle_menu_field_update(dt)) /* a lesson's script over it (FUN_08a4be90) */
                break;
            if (replay_camera_edit_update(dt))
                break;
            g.editing_camera = false;
            menu_title_reset();
            ui_menu_open(&g.rmenu);
            break;
        }
        if (g.replay_menu) {
            replay_menu_update(dt);
            break;
        }
        if (g.asking_leave) { /* FUN_0887a6a4: circle on Yes leaves, else back */
            int a = ui_ask_update(&g.ask, dt);
            if (a < 0)
                break;
            g.asking_leave = false;
            if (a == 0)
                break;
            leave_result();
            break;
        }
        if (!g.direct && replay_last() && pad_pressed(PSP_CTRL_TRIANGLE)) {
            sound_se(SE_DECIDE, 1.0f);
            replay_menu_open();
            break;
        }
        /* FUN_0887d654: a Matchmaking battle's square switches the averages and the
         * ratings (sound 0x10) */
        if (pad_pressed(PSP_CTRL_SQUARE) && battle_result_toggle_rating()) {
            sound_se(0x10, 1.0f);
            break;
        }
        if (pad_pressed(PSP_CTRL_CIRCLE)) {
            /* FUN_0887d654: frames edited and not saved ask first (mode 8, the
             * editor's string 0x5F, the cursor on No) */
            if (!g.direct && replay_last() && replay_camera_edit_dirty()) {
                sound_se(SE_DECIDE, 1.0f);
                ui_ask_open(&g.ask, replay_camera_edit_string(0x5F), battle_yes_no(true), battle_yes_no(false), 1);
                g.asking_leave = true;
                break;
            }
            leave_result();
        }
        break;
    }
    return 1;
}
