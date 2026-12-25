/* The debug menu's LAND > STAGE GENERATE (object FUN_08ae704c, ctor FUN_08ae7370, update
 * FUN_08ae71fc): the developers' editor for the parameters of the land generator
 * (CStageGenerator, terrain.c).
 *
 * The object's mode (+0x588c): 0 start (FUN_08ae7b50), 1 the menu (FUN_08ae8888), 2 the
 * camera (FUN_08ae8cd0), 3 save (FUN_08ae7cec), 4 load (FUN_08ae96f8), 5 the END
 * question (FUN_08ae7ee4), 6 the end (FUN_08ae7fc8). +0x5890 is the open page (-1 none)
 * and +0x5894 the cursor, or the step of modes 3-5. Each page both reads the pad and
 * writes its text, so the port's pages do too, into a list of lines that the draw shows.
 *
 * The parameters are kept as the 0x140 bytes of a land/param file ("CHLG", the blocks of
 * terrain.c), 32 of them in a ring (+0x5780 first, +0x5784 end, +0x5788 the current
 * one): a generation copies the current set into the slot after it, and the slots past
 * that are dropped. L and R only move between the sets; the land stays until the next
 * generation.
 *
 * All texts and the tables come from the EBOOT at run time.
 *
 * The port's own choices:
 *  - Save writes to the port's data folder (land/param/mapNN_x.mpp). The game writes to
 *    disc0:, which a retail PSP can't. Load takes the data folder's file first, then the
 *    disc's. Battles only ever read the disc's.
 *  - The bytes the game leaves unset between the blocks are zeros in the saved file.
 *  - The debug objects are drawn with the stage's lights (whether CGmo's draw keeps the
 *    lighting on for them wasn't read). */
#include "debug_stagegen.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "battle.h"
#include "battle_camera.h"
#include "debug_ask.h"
#include "fileio.h"
#include "game_rng.h"
#include "gamedata.h"
#include "gmo.h"
#include "gu.h"
#include "picture.h"
#include "portable.h"
#include "psp_shim.h"
#include "ui.h"

#define S(a) ((a) - 0x08804000u)

#define SLOTS 32
#define STAGES 25
#define PAGES 16
#define OBJECTS 6
#define MAX_LINES 48
#define WHITE 0xFFFFFFu
#define GREY 0x808080u

enum { M_INIT, M_MENU, M_CAMERA, M_SAVE, M_LOAD, M_FINISH, M_END };

typedef struct Line {
    int x, y;
    uint32_t color;
    char text[96];
} Line;

static struct {
    bool open;
    int mode, page, cur;
    uint8_t slot[SLOTS][TERRAIN_PARAMS];
    int begin, end, idx;
    int light;     /* +0x5898 */
    bool broken;   /* +0x589c: the stage objects drawn broken */
    int file_type; /* +0x5cf4: 0-3, A-D */
    /* the scene */
    Terrain *land;
    Gmo *sky, *distant[3], *model[TERRAIN_MODELS];
    Gmo *object;
    float object_at[OBJECTS][3];
    /* the camera (+0x5cc0): turn, place, the speeds, the follow lock */
    bool cam_used; /* mode 2 has set the view; before that it is the scene's own */
    float pitch, yaw, pos[3], move_speed, turn_speed;
    bool lock;
    float lock_dist, lock_height;
    float view_dist;       /* how far behind pos the eye is */
    float back[3], up[3];  /* the view's z and y axes */
    DebugAsk q;
    char message[320];
    Line line[MAX_LINES];
    int n_lines;
} g;

static char g_write_dir[1024];

/* ---- the parameter block (offsets of the file) ---- */

#define P_STAGE 0x08
#define P_BASE 0x40
#define P_MID 0x60
#define P_VORONOI 0x70
#define P_SMOOTH 0x80
#define P_HYDRO 0x90
#define P_THERMAL 0xA0
#define P_ALIAS 0xB0
#define P_COLOR 0xC0
#define P_SHADOW 0xD0
#define P_OBJECT 0xE0
#define P_AMBIENT 0xF0
#define P_LIGHT 0x100
#define P_FOG 0x130

static uint8_t *cur(void) { return g.slot[g.idx]; }

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void wr32(uint8_t *p, uint32_t v)
{
    for (int k = 0; k < 4; k++)
        p[k] = (uint8_t)(v >> (8 * k));
}
static float rdf(const uint8_t *p)
{
    uint32_t w = rd32(p);
    float f;
    memcpy(&f, &w, 4);
    return f;
}
static void wrf(uint8_t *p, float f)
{
    uint32_t w;
    memcpy(&w, &f, 4);
    wr32(p, w);
}

static uint32_t random_word(void) { return game_rng_next(game_rng_system()); } /* FUN_08b0474c */

static bool stage_ok(int stage) { return stage >= 0 && stage < STAGES; } /* FUN_08b7d8c0 */

/* FUN_08b7f8c8: the stages whose first form is ARTIFACT (built maps) */
static bool stage_built(int stage)
{
    return stage > 1 && stage != 3 && stage != 6 && stage != 7 && !(stage >= 0x10 && stage <= 0x14) && stage != 0x16 &&
           stage != 0x17;
}

/* FUN_089247d8 and the 13 blocks' own (0x08b808b4 .. 0x08b81a1c): a stage's first values.
 * A stage that isn't one of the 25 is stage 0. */
static void set_defaults(uint8_t *p, int stage)
{
    if (!stage_ok(stage))
        stage = 0;
    bool built = stage_built(stage);
    memset(p, 0, TERRAIN_PARAMS);
    /* the file's header (FUN_08924a14) */
    memcpy(p, "CHLG", 4);
    wr32(p + P_STAGE, (uint32_t)stage);
    wr32(p + 0x0C, 0x38);
    wr32(p + 0x10, 0x100);
    wr32(p + 0x14, 0x40);

    uint8_t *b = p + P_BASE;
    wr32(b, built ? 0x400u : (uint32_t)time(NULL));
    wrf(b + 0x04, -360.0f);
    wrf(b + 0x08, 0.0f);
    wrf(b + 0x0C, -360.0f);
    wrf(b + 0x10, 720.0f);
    wrf(b + 0x14, 102.0f);
    wrf(b + 0x18, 720.0f);
    b[0x1C] = 0x18;
    b[0x1D] = 0x18;
    b[0x1E] = 0x40;
    b[0x1F] = built;

    b = p + P_MID;
    wrf(b, built ? 0.2f : 1.0f);
    b[4] = 1;
    memset(b + 5, 0x80, 4);
    b[9] = 3;
    p[P_VORONOI] = 8;
    p[P_VORONOI + 1] = 1;
    p[P_HYDRO] = 10;
    p[P_HYDRO + 1] = 10;
    p[P_THERMAL] = 0x10;
    p[P_ALIAS] = built ? 0x22 : 1;
    p[P_ALIAS + 1] = built ? 4 : 1;
    static const uint8_t k_color[4] = {0, 0xC0, 0x80, 0xC0};
    memcpy(p + P_COLOR, k_color, sizeof k_color);
    static const uint8_t k_shadow[6] = {0, 0x20, 0x20, 0x10, 0x20, 1};
    memcpy(p + P_SHADOW, k_shadow, sizeof k_shadow);
    static const uint8_t k_object[4] = {6, 0x14, 10, 0x14};
    memcpy(p + P_OBJECT, k_object, sizeof k_object);
    wr32(p + P_AMBIENT, 0xFF404040u);

    b = p + P_LIGHT;
    wr32(b, 1);
    for (int l = 0; l < 2; l++) {
        wr32(b + 8 + 4 * l, 0xFFFFFFFFu);
        wrf(b + 0x10 + 0x10 * l, -5.0f);
        wrf(b + 0x14 + 0x10 * l, 10.0f);
        wrf(b + 0x18 + 0x10 * l, 5.0f);
    }
    b = p + P_FOG;
    wr32(b, 1);
    wr32(b + 4, 0xFF404040u);
    wrf(b + 8, 100.0f);
    wrf(b + 0xC, 3000.0f);
}

/* ---- the history ---- */

static void slot_prev(void) /* FUN_08ae7610 */
{
    if (g.begin < g.idx)
        g.idx--;
    else if (g.end <= g.begin && g.idx < g.end)
        g.idx = g.idx > 0 ? g.idx - 1 : SLOTS - 1;
}

static void slot_next(void) /* FUN_08ae765c */
{
    if (g.idx < g.end - 1)
        g.idx++;
    else if (g.end <= g.begin && g.begin <= g.idx) {
        if (g.idx < SLOTS - 1)
            g.idx++;
        else if (g.begin != 0)
            g.idx = 0;
    }
}

static void slot_new(void) /* FUN_08ae76c0 */
{
    g.idx = (g.idx + 1) % SLOTS;
    g.end = (g.idx + 1) % SLOTS;
    if (g.idx == g.begin)
        g.begin = g.end;
}

/* ---- the scene ---- */

static void free_scene(void)
{
    terrain_free(g.land);
    g.land = NULL;
    gmo_free(g.sky);
    g.sky = NULL;
    for (int k = 0; k < 3; k++) {
        gmo_free(g.distant[k]);
        g.distant[k] = NULL;
    }
    for (int k = 0; k < TERRAIN_MODELS; k++) {
        gmo_free(g.model[k]);
        g.model[k] = NULL;
    }
}

/* FUN_08ae7748: the land, the distant models, the sky and the stage objects from the
 * current set, which then goes on as a new slot. */
static void generate(void)
{
    int stage = (int)rd32(cur() + P_STAGE);
    if (!stage_ok(stage))
        stage = 0;
    Terrain *land = terrain_load_params(stage, cur());
    if (land) {
        free_scene();
        g.land = land;
        const char *path = battle_sky_path(stage);
        g.sky = path ? gmo_load(path) : NULL;
        for (int k = 0; k < 3; k++)
            if ((path = battle_distant_path(stage, k)))
                g.distant[k] = gmo_load(path);
        int fm = terrain_files_map(stage);
        for (int k = 0; k < TERRAIN_MODELS; k++) {
            char file[64];
            bool nature = k < TERRAIN_BUILD_MODEL;
            snprintf(file, sizeof file, "land/map%02d/map%02d_%s%02d.gmo", fm, fm, nature ? "nature" : "build",
                     nature ? k : k - TERRAIN_BUILD_MODEL);
            if (fileio_file_size(file) > 0)
                g.model[k] = gmo_load(file);
        }
        const uint8_t *from = cur();
        slot_new();
        memcpy(cur(), from, TERRAIN_PARAMS);
    }
    int n;
    terrain_props(g.land, &n);
    SDL_Log("[debug] STAGE GENERATE: stage %d %s, %d objects, set %d", stage, land ? "generated" : "not generated", n, g.idx);
}

static void objects_off(void)
{
    gmo_free(g.object);
    g.object = NULL;
}

/* A random place along an axis: min + (random % (size x 1000)) / 1000. */
static float random_place(float min, float size)
{
    uint32_t n = (uint32_t)(int)(size * 1000.0f);
    return min + (float)(n ? random_word() % n : 0) / 1000.0f;
}

static void objects_on(void)
{
    const char *path = gamedata_string(S(0x08c42520u));
    g.object = path ? gmo_load(path) : NULL;
    if (!g.object)
        return;
    float e[4];
    terrain_extent(g.land, e);
    for (int k = 0; k < OBJECTS; k++) {
        float *at = g.object_at[k];
        at[0] = random_place(e[0], e[2]);
        at[2] = random_place(e[1], e[3]);
        at[1] = terrain_height(g.land, at[0], at[2]) + 2.0f;
    }
}

/* ---- the text ---- */

static const char *str(uint32_t a)
{
    const char *s = gamedata_string(a);
    return s ? s : "";
}

static const char *ptr_str(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    return p ? str(p >= 0x08804000u ? p - 0x08804000u : p) : "";
}

static void text(int x, int y, uint32_t color, const char *s)
{
    if (g.n_lines >= MAX_LINES)
        return;
    Line *l = &g.line[g.n_lines++];
    l->x = x;
    l->y = y;
    l->color = color;
    snprintf(l->text, sizeof l->text, "%s", s);
}

static const char *mark(bool on) { return str(on ? S(0x08c4158cu) : S(0x08c41590u)); }

/* Row i of the open page: the EBOOT's format at `format`, which starts with the cursor. */
static void row(int y, int i, bool on, uint32_t format, ...)
{
    char f[96], buf[96];
    const char *s = str(format);
    snprintf(f, sizeof f, "%s%s", mark(g.cur == i), strncmp(s, "%s", 2) ? s : s + 2);
    va_list ap;
    va_start(ap, format);
    vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    text(0x10, y + 0x10 + 8 * i, on ? WHITE : GREY, buf);
}

static void title(int y, uint32_t s) { text(8, y, WHITE, str(s)); }

/* ---- the pages ---- */

static const DebugPad *g_pad;

static bool fresh(unsigned b) { return (g_pad->pressed & b) != 0; }
static bool rep(unsigned b) { return (g_pad->repeat & b) != 0; }
static bool held(unsigned b) { return (g_pad->held & b) != 0; }

/* Cross (fresh) closes page `page` with the list's cursor on it; up and down move over
 * its n rows. False when it closed. */
static bool page_nav(int page, int n)
{
    if (fresh(PSP_CTRL_CROSS)) {
        g.page = -1;
        g.cur = page;
        return false;
    }
    if (rep(PSP_CTRL_UP))
        g.cur = (g.cur + n - 1) % n;
    if (rep(PSP_CTRL_DOWN))
        g.cur = (g.cur + 1) % n;
    return true;
}

/* Left and right by 1, with square held by `big`; true when a button moved it. */
static bool adjust(int *v, int big)
{
    int by = held(PSP_CTRL_SQUARE) ? big : 1, was = *v;
    if (rep(PSP_CTRL_LEFT))
        *v -= by;
    if (rep(PSP_CTRL_RIGHT))
        *v += by;
    return rep(PSP_CTRL_LEFT | PSP_CTRL_RIGHT) || *v != was;
}

static void adjust_byte(uint8_t *b)
{
    int v = *b;
    adjust(&v, 10);
    *b = (uint8_t)v; /* wraps */
}

/* The bytes that may not be 0 (Diff Max): left from 1 goes to 255, and a 0 becomes 1. */
static void adjust_nonzero(uint8_t *b)
{
    uint8_t v = *b;
    if (rep(PSP_CTRL_LEFT))
        v = (uint8_t)(v - (held(PSP_CTRL_SQUARE) ? 10 : v == 1 ? 2 : 1));
    if (rep(PSP_CTRL_RIGHT))
        v = (uint8_t)(v + (held(PSP_CTRL_SQUARE) ? 10 : 1));
    *b = v ? v : 1;
}

/* A merge weight: a signed byte kept in -16..16. */
static void adjust_combine(uint8_t *b, int big)
{
    int v = (int8_t)*b;
    adjust(&v, big);
    *b = (uint8_t)SDL_clamp((int8_t)v, -16, 16);
}

static void toggle(uint8_t *b, bool on)
{
    if (on)
        *b = *b == 0;
}

/* One byte of an ABGR colour; true when a button moved it. */
static bool adjust_channel(uint8_t *color, int ch)
{
    bool moved = rep(PSP_CTRL_LEFT | PSP_CTRL_RIGHT);
    adjust_byte(color + ch);
    return moved;
}

static bool adjust_float(uint8_t *at)
{
    float v = rdf(at), by = held(PSP_CTRL_SQUARE) ? 10.0f : 1.0f;
    if (rep(PSP_CTRL_LEFT))
        v -= by;
    if (rep(PSP_CTRL_RIGHT))
        v += by;
    if (!rep(PSP_CTRL_LEFT | PSP_CTRL_RIGHT))
        return false;
    wrf(at, v);
    return true;
}

static int page_generate(int y) /* FUN_08ae995c */
{
    if (!page_nav(0, 3))
        return y;
    if (g.cur == 0 && fresh(PSP_CTRL_CIRCLE))
        generate();
    if (g.cur == 1) {
        int s = (int)rd32(cur() + P_STAGE);
        if (fresh(PSP_CTRL_LEFT) && !stage_ok(--s))
            s = 0xB; /* the game's: not the last of the 25 */
        if (fresh(PSP_CTRL_RIGHT) && !stage_ok(++s))
            s = 0;
        wr32(cur() + P_STAGE, (uint32_t)s);
    }
    if (g.cur == 2 && fresh(PSP_CTRL_CIRCLE))
        set_defaults(cur(), (int)rd32(cur() + P_STAGE));
    title(y, S(0x08c41bc0u));
    row(y, 0, true, S(0x08c41bd4u));
    int s = (int)rd32(cur() + P_STAGE);
    row(y, 1, true, S(0x08c41becu), stage_ok(s) ? ptr_str(S(0x08c8bcb8u), s) : str(S(0x08c41c00u)));
    row(y, 2, true, S(0x08c41c10u));
    return y + 0x30;
}

static int page_base(int y) /* FUN_08ae9e98 */
{
    if (!page_nav(1, 4))
        return y;
    uint8_t *b = cur() + P_BASE;
    if (g.cur == 0) {
        int by = held(PSP_CTRL_SQUARE) ? 100 : 1;
        uint32_t v = rd32(b);
        if (rep(PSP_CTRL_LEFT))
            v -= (uint32_t)by;
        if (rep(PSP_CTRL_RIGHT))
            v += (uint32_t)by;
        if (fresh(PSP_CTRL_CIRCLE))
            v = random_word();
        wr32(b, v);
    } else if (g.cur == 1) {
        float h = rdf(b + 0x14);
        int v = (int)(h >= 0.0f ? h + 0.5f : h - 0.5f);
        adjust(&v, 10);
        wrf(b + 0x14, SDL_clamp((float)v, 1.0f, 204.0f));
    } else if (g.cur == 2) {
        adjust_byte(b + 0x1E);
    } else {
        toggle(b + 0x1F, fresh(PSP_CTRL_LEFT | PSP_CTRL_RIGHT));
    }
    title(y, S(0x08c41c64u));
    row(y, 0, true, S(0x08c41c70u), (unsigned)rd32(b));
    row(y, 1, true, S(0x08c41c88u), (double)rdf(b + 0x14));
    row(y, 2, true, S(0x08c41ca0u), b[0x1E]);
    row(y, 3, true, S(0x08c41cb8u), str(b[0x1F] ? S(0x08c41cd8u) : S(0x08c41cd0u)));
    return y + 0x38;
}

static int page_midpoint(int y) /* FUN_08aea698 */
{
    if (!page_nav(2, 7))
        return y;
    uint8_t *b = cur() + P_MID;
    bool fixed = !b[4];
    if (g.cur == 0) {
        float v = rdf(b), by = held(PSP_CTRL_SQUARE) ? 0.1f : 0.01f;
        if (rep(PSP_CTRL_LEFT))
            v -= by;
        if (rep(PSP_CTRL_RIGHT))
            v += by;
        wrf(b, SDL_clamp(v, 0.2f, 2.0f));
    } else if (g.cur == 1) {
        toggle(b + 4, fresh(PSP_CTRL_LEFT | PSP_CTRL_RIGHT));
        fixed = !b[4];
    } else if (g.cur < 6) {
        if (fixed)
            adjust_byte(b + 3 + g.cur);
    } else {
        adjust_combine(b + 9, 1);
    }
    title(y, S(0x08c41d30u));
    row(y, 0, true, S(0x08c41d4cu), (double)rdf(b));
    row(y, 1, true, S(0x08c41d68u), str(fixed ? S(0x08c41404u) : S(0x08c41d84u)));
    row(y, 2, fixed, S(0x08c41d8cu), b[5]);
    row(y, 3, fixed, S(0x08c41da8u), b[6]);
    row(y, 4, fixed, S(0x08c41dc4u), b[7]);
    row(y, 5, fixed, S(0x08c41de0u), b[8]);
    row(y, 6, true, S(0x08c41dfcu), (int8_t)b[9]);
    return y + 0x50;
}

static int page_voronoi(int y) /* FUN_08aeb334 */
{
    if (!page_nav(3, 2))
        return y;
    uint8_t *b = cur() + P_VORONOI;
    if (g.cur == 0) {
        adjust_byte(b);
        b[0] = SDL_clamp(b[0], 2, 0x20);
    } else {
        adjust_combine(b + 1, 10);
    }
    title(y, S(0x08c41e60u));
    row(y, 0, true, S(0x08c41e78u), b[0]);
    row(y, 1, true, S(0x08c41e90u), (int8_t)b[1]);
    return y + 0x28;
}

static int page_smoothing(int y) /* FUN_08ae80a8 */
{
    if (!page_nav(4, 1))
        return y;
    uint8_t *b = cur() + P_SMOOTH;
    adjust_byte(b);
    title(y, S(0x08c4155cu));
    row(y, 0, true, S(0x08c41574u), b[0]);
    return y + 0x20;
}

/* FUN_08aeb8f8 and FUN_08aebe48 */
static int page_erosion(int y, int page, int block, uint32_t head, uint32_t diff)
{
    if (!page_nav(page, 2))
        return y;
    uint8_t *b = cur() + block;
    if (g.cur == 0)
        adjust_nonzero(b);
    else
        adjust_byte(b + 1);
    title(y, head);
    row(y, 0, true, diff, b[0]);
    row(y, 1, true, S(0x08c41f1cu), b[1]);
    return y + 0x28;
}

static int page_aliasing(int y) /* FUN_08aec398 */
{
    if (!page_nav(7, 2))
        return y;
    uint8_t *b = cur() + P_ALIAS;
    if (g.cur == 0) {
        adjust_byte(b);
    } else {
        if (rep(PSP_CTRL_LEFT))
            b[1] = (uint8_t)SDL_clamp(b[1] - 1, 1, 8);
        if (rep(PSP_CTRL_RIGHT))
            b[1] = (uint8_t)SDL_min(b[1] + 1, 8);
    }
    title(y, S(0x08c41fe8u));
    row(y, 0, true, S(0x08c41ff8u), b[0]);
    row(y, 1, true, S(0x08c42008u), b[1]);
    return y + 0x28;
}

static int page_color(int y) /* FUN_08aec8fc */
{
    if (!page_nav(8, 4))
        return y;
    uint8_t *b = cur() + P_COLOR;
    if (g.cur == 0)
        toggle(b, fresh(PSP_CTRL_LEFT | PSP_CTRL_RIGHT));
    else
        adjust_byte(b + g.cur);
    title(y, S(0x08c4205cu));
    row(y, 0, true, S(0x08c42070u), str(b[0] ? S(0x08c42090u) : S(0x08c42088u)));
    row(y, 1, true, S(0x08c4209cu), b[1]);
    row(y, 2, true, S(0x08c420b4u), b[2]);
    row(y, 3, true, S(0x08c420ccu), b[3]);
    return y + 0x38;
}

static int page_shadow(int y) /* FUN_08aed04c */
{
    if (!page_nav(9, 6))
        return y;
    uint8_t *b = cur() + P_SHADOW;
    if (g.cur == 0)
        toggle(b, fresh(PSP_CTRL_LEFT | PSP_CTRL_RIGHT));
    else if (g.cur == 2 || g.cur == 4)
        adjust_nonzero(b + g.cur);
    else
        adjust_byte(b + g.cur);
    title(y, S(0x08c42128u));
    row(y, 0, true, S(0x08c4213cu), str(b[0] ? S(0x08c4215cu) : S(0x08c42154u)));
    row(y, 1, true, S(0x08c42164u), b[1]);
    row(y, 2, true, S(0x08c4217cu), b[2]);
    row(y, 3, true, S(0x08c42194u), b[3]);
    row(y, 4, true, S(0x08c421acu), b[4]);
    row(y, 5, true, S(0x08c421c4u), b[5]);
    return y + 0x48;
}

static int page_objects(int y) /* FUN_08aedab0 */
{
    if (!page_nav(10, 4))
        return y;
    uint8_t *b = cur() + P_OBJECT, form = cur()[P_BASE + 0x1F], cells = cur()[P_BASE + 0x1C];
    bool nature = form == 0, built = form == 1;
    if (g.cur < 2 ? nature : built)
        adjust_byte(b + g.cur);
    if (g.cur == 0 && nature)
        b[0] = (uint8_t)(b[0] < 1 ? 1 : SDL_min((int)b[0], cells * 2));
    title(y, S(0x08c42220u));
    row(y, 0, nature, S(0x08c42234u), b[0]);
    row(y, 1, nature, S(0x08c42254u), b[1]);
    row(y, 2, built, S(0x08c42274u), b[2]);
    row(y, 3, built, S(0x08c42294u), b[3]);
    return y + 0x38;
}

static int page_ambient(int y) /* FUN_08aee468 */
{
    if (!page_nav(11, 4))
        return y;
    uint8_t *b = cur() + P_AMBIENT;
    if (adjust_channel(b, g.cur))
        terrain_relight(g.land, cur());
    title(y, S(0x08c422f4u));
    row(y, 0, true, S(0x08c42304u), b[0]);
    row(y, 1, true, S(0x08c42318u), b[1]);
    row(y, 2, true, S(0x08c4232cu), b[2]);
    row(y, 3, true, S(0x08c42340u), b[3]);
    return y + 0x38;
}

/* FUN_08ae86a4: a light's direction as degrees, the turn from +x (0..360) and the height. */
static void light_angles(const uint8_t *dir, float *turn, float *elevation)
{
    float x = rdf(dir), y = rdf(dir + 4), z = rdf(dir + 8);
    float flat = sqrtf(x * x + z * z), len = sqrtf(x * x + y * y + z * z);
    float r = flat > 0.0001f ? acosf(x / flat) : 0.0f;
    if (z < 0.0f)
        r = 6.2831855f - r;
    float e = len > 0.0001f ? acosf(SDL_min(flat / len, 1.0f)) : 0.0f;
    if (y < 0.0f)
        e = -e;
    *turn = r * 57.295776f;
    *elevation = e * 57.295776f;
}

static int page_light(int y) /* FUN_08aeed34 */
{
    if (!page_nav(12, 7))
        return y;
    if (g.cur == 0) {
        adjust(&g.light, 1);
        g.light = SDL_clamp(g.light, 0, 1);
    }
    uint8_t *b = cur() + P_LIGHT, *on = b + 4 * g.light, *color = b + 8 + 4 * g.light, *dir = b + 0x10 + 0x10 * g.light;
    float turn, elev;
    light_angles(dir, &turn, &elev);
    bool moved = false, left = rep(PSP_CTRL_LEFT), right = rep(PSP_CTRL_RIGHT), big = held(PSP_CTRL_SQUARE);
    if (g.cur == 1 && (left || right)) {
        wr32(on, rd32(on) == 0);
        moved = true;
    } else if (g.cur >= 2 && rd32(on)) {
        if (g.cur < 5) {
            moved = adjust_channel(color, g.cur - 2);
        } else if (g.cur == 5) {
            if (left && (turn -= big ? 10.0f : 1.0f) < 0.0f)
                turn += 360.0f;
            if (right && (turn += big ? 10.0f : 1.0f) >= 360.0f)
                turn -= 360.0f;
            moved = left || right;
        } else {
            if (left) /* in the game's double constants: 1.1, not 1 */
                elev = (float)((double)elev - (big ? 10.0 : 1.1));
            if (right)
                elev += big ? 10.0f : 1.0f;
            elev = SDL_clamp(elev, -89.0f, 89.0f);
            moved = left || right;
        }
    }
    if (moved) {
        if (rd32(on)) { /* FUN_08ae87f0: the direction, now of length 1 */
            float r = turn * 0.017453292f, e = elev * 0.017453292f;
            wrf(dir, cosf(e) * cosf(r));
            wrf(dir + 4, sinf(e));
            wrf(dir + 8, cosf(e) * sinf(r));
        }
        terrain_relight(g.land, cur());
    }
    bool lit = rd32(on) != 0;
    title(y, S(0x08c42394u));
    row(y, 0, true, S(0x08c423a0u), g.light);
    row(y, 1, true, S(0x08c423b4u), str(lit ? S(0x08c423c8u) : S(0x08c423d0u)));
    row(y, 2, lit, S(0x08c423d8u), color[0]);
    row(y, 3, lit, S(0x08c423ecu), color[1]);
    row(y, 4, lit, S(0x08c42400u), color[2]);
    row(y, 5, lit, S(0x08c42414u), (double)turn);
    row(y, 6, lit, S(0x08c42428u), (double)elev);
    return y + 0x50;
}

static int page_fog(int y) /* FUN_08aefe58 */
{
    if (!page_nav(13, 6))
        return y;
    uint8_t *b = cur() + P_FOG;
    bool moved = false;
    if (g.cur == 0) {
        if (rep(PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
            wr32(b, rd32(b) == 0);
            moved = true;
        }
    } else if (rd32(b)) {
        moved = g.cur < 4 ? adjust_channel(b + 4, g.cur - 1) : adjust_float(b + 8 + 4 * (g.cur - 4));
    }
    if (moved)
        terrain_relight(g.land, cur());
    bool on = rd32(b) != 0;
    title(y, S(0x08c42498u));
    row(y, 0, true, S(0x08c424a4u), str(on ? S(0x08c423c8u) : S(0x08c423d0u)));
    row(y, 1, on, S(0x08c423d8u), b[4]);
    row(y, 2, on, S(0x08c423ecu), b[5]);
    row(y, 3, on, S(0x08c42400u), b[6]);
    row(y, 4, on, S(0x08c424b8u), (double)rdf(b + 8));
    row(y, 5, on, S(0x08c424ccu), (double)rdf(b + 0xC));
    return y + 0x48;
}

static int page_debug_object(int y) /* FUN_08af0b18 */
{
    if (!page_nav(14, 3))
        return y;
    if (fresh(PSP_CTRL_CIRCLE)) {
        if (g.cur == 0 && g.land) {
            if (g.object)
                objects_off();
            else
                objects_on();
        } else if (g.cur == 1) {
            g.lock = !g.lock;
            g.lock_dist = 20.0f;
            g.lock_height = 0.0f;
        } else if (g.cur == 2) {
            g.broken = !g.broken;
        }
    }
    title(y, S(0x08c42538u));
    row(y, 0, g.land != NULL, S(0x08c4254cu), str(g.object ? S(0x08c42558u) : S(0x08c42560u)));
    row(y, 1, true, S(0x08c4254cu), str(g.lock ? S(0x08c42568u) : S(0x08c42570u)));
    row(y, 2, true, S(0x08c42578u), str(g.broken ? S(0x08c4258cu) : S(0x08c42594u)));
    return y + 0x30;
}

static int page_file(int y) /* FUN_08af1208 */
{
    if (!page_nav(15, 3))
        return y;
    if (g.cur == 0) {
        if (fresh(PSP_CTRL_LEFT))
            g.file_type = (g.file_type + 3) % 4;
        if (fresh(PSP_CTRL_RIGHT))
            g.file_type = (g.file_type + 1) % 4;
    } else if (fresh(PSP_CTRL_CIRCLE)) {
        g.mode = g.cur == 1 ? M_SAVE : M_LOAD;
        g.cur = 0;
    }
    char type[2] = {(char)('A' + g.file_type), 0};
    title(y, S(0x08c4259cu));
    row(y, 0, true, S(0x08c425a8u), type);
    row(y, 1, true, S(0x08c425b8u));
    row(y, 2, true, S(0x08c425c4u));
    return y + 0x30;
}

static int page_step(int page, int y) /* the jump table at 0x08c425f0 */
{
    switch (page) {
    case 0: return page_generate(y);
    case 1: return page_base(y);
    case 2: return page_midpoint(y);
    case 3: return page_voronoi(y);
    case 4: return page_smoothing(y);
    case 5: return page_erosion(y, 5, P_HYDRO, S(0x08c41ef0u), S(0x08c41f08u));
    case 6: return page_erosion(y, 6, P_THERMAL, S(0x08c41f78u), S(0x08c41f90u));
    case 7: return page_aliasing(y);
    case 8: return page_color(y);
    case 9: return page_shadow(y);
    case 10: return page_objects(y);
    case 11: return page_ambient(y);
    case 12: return page_light(y);
    case 13: return page_fog(y);
    case 14: return page_debug_object(y);
    default: return page_file(y);
    }
}

/* FUN_08ae82f4: the 16 pages' names; start asks to end, circle opens the page. */
static void list_step(void)
{
    if (fresh(PSP_CTRL_START)) {
        g.mode = M_FINISH;
        g.cur = 0;
        return;
    }
    if (fresh(PSP_CTRL_CIRCLE)) {
        g.page = g.cur;
        g.cur = 0;
        return;
    }
    if (rep(PSP_CTRL_UP))
        g.cur = (g.cur + PAGES - 1) % PAGES;
    if (rep(PSP_CTRL_DOWN))
        g.cur = (g.cur + 1) % PAGES;
    for (int i = 0; i < PAGES; i++) {
        char buf[96];
        const char *s = ptr_str(S(0x08c8bc38u), i); /* "%s ..." */
        snprintf(buf, sizeof buf, "%s%s", mark(g.cur == i), strncmp(s, "%s", 2) ? s : s + 2);
        text(8, 0x10 + 8 * i, WHITE, buf);
    }
}

static void menu_step(void) /* FUN_08ae8888 */
{
    if (fresh(PSP_CTRL_SELECT)) {
        g.mode = M_CAMERA;
        return;
    }
    if (fresh(PSP_CTRL_LTRIGGER))
        slot_prev();
    if (fresh(PSP_CTRL_RTRIGGER))
        slot_next();
    if (fresh(PSP_CTRL_TRIANGLE)) {
        wr32(cur() + P_BASE, random_word());
        generate();
    }
    int at = g.idx - g.begin, count = g.end - g.begin;
    if (g.idx < g.begin)
        at += SLOTS;
    if (g.end <= g.begin)
        count += SLOTS;
    char buf[96];
    snprintf(buf, sizeof buf, str(S(0x08c41804u)), str(g.idx == g.begin ? S(0x08c4183cu) : S(0x08c41834u)),
             str(g.idx == (g.end + SLOTS - 1) % SLOTS ? S(0x08c4183cu) : S(0x08c41844u)), at, count);
    text(8, 0, WHITE, buf);
    int page = g.page, y = 0x10, i = 0;
    if (page >= 0) {
        for (; i < page; i++, y += 8)
            text(8, y, WHITE, ptr_str(S(0x08c8bc78u), i));
        y = page_step(page, y);
        i = page + 1;
    } else {
        list_step();
    }
    /* the names after the open page (all 16 in the frame that opens one) */
    if (g.page >= 0)
        for (; i < PAGES; i++, y += 8)
            text(8, y, WHITE, ptr_str(S(0x08c8bc78u), i));
}

/* ---- the camera (FUN_08ae8cd0) ---- */

static void turn_about(const float axis[3], float a, float v[3])
{
    float c = cosf(a), s = sinf(a), d = (axis[0] * v[0] + axis[1] * v[1] + axis[2] * v[2]) * (1.0f - c);
    float x[3] = {axis[1] * v[2] - axis[2] * v[1], axis[2] * v[0] - axis[0] * v[2], axis[0] * v[1] - axis[1] * v[0]};
    for (int k = 0; k < 3; k++)
        v[k] = v[k] * c + x[k] * s + axis[k] * d;
}

static void objects_step(void)
{
    if (!g.land || !g.object)
        return;
    float e[4];
    terrain_extent(g.land, e);
    for (int k = 0; k < OBJECTS; k++) {
        float *at = g.object_at[k];
        for (int a = 0; a < 2; a++) {
            uint32_t w = gamedata_word(S(0x08c4184cu) + 8u * (uint32_t)k + 4u * (uint32_t)a, 0);
            float d, *p = &at[a * 2], lo = e[a] + 1.0f, hi = e[a] + e[a + 2] - 1.0f;
            memcpy(&d, &w, 4);
            *p += d;
            if (*p > hi)
                *p = lo;
            else if (*p < lo)
                *p = hi;
        }
        at[1] = terrain_height(g.land, at[0], at[2]) + 2.0f;
    }
}

static void camera_step(float dt)
{
    if (fresh(PSP_CTRL_START)) {
        g.mode = M_FINISH;
        g.cur = 0;
        return;
    }
    if (fresh(PSP_CTRL_SELECT)) {
        g.mode = M_MENU;
        g.page = -1;
        g.cur = 0;
        return;
    }
    objects_step();
    if (held(PSP_CTRL_UP))
        g.pitch = SDL_min(g.pitch + g.turn_speed, 1.5707964f);
    else if (held(PSP_CTRL_DOWN))
        g.pitch = SDL_max(g.pitch - g.turn_speed, -1.5707964f);
    if (held(PSP_CTRL_LEFT)) {
        if ((g.yaw += g.turn_speed) > 3.1415927f)
            g.yaw -= 6.2831855f;
    } else if (held(PSP_CTRL_RIGHT)) {
        if ((g.yaw -= g.turn_speed) < -3.1415927f)
            g.yaw += 6.2831855f;
    }
    float turn = held(PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT)
                     ? g.turn_speed + (0.027925268f - g.turn_speed) * 0.04f
                     : 0.0017453292f;
    float v = g.move_speed, move[3] = {0}, rise = 0.0f;
    if (held(PSP_CTRL_TRIANGLE))
        move[2] = -v;
    else if (held(PSP_CTRL_CIRCLE))
        move[2] = v;
    if (held(PSP_CTRL_LTRIGGER))
        move[0] = -v;
    else if (held(PSP_CTRL_RTRIGGER))
        move[0] = v;
    if (held(PSP_CTRL_SQUARE))
        rise = v;
    else if (held(PSP_CTRL_CROSS))
        rise = -v;
    float along = move[2];
    float speed = held(0xF300) ? v + (2.4f - v) * 0.04f : 0.1f;
    g.move_speed = dt * 60.0f * speed;
    g.turn_speed = dt * 60.0f * turn;

    static const float k_up[3] = {0.0f, 1.0f, 0.0f};
    float right[3] = {1.0f, 0.0f, 0.0f}, up[3] = {0.0f, 1.0f, 0.0f}, back[3] = {0.0f, 0.0f, 1.0f};
    turn_about(k_up, g.yaw, right);
    turn_about(k_up, g.yaw, back);
    turn_about(k_up, g.yaw, move);
    turn_about(right, g.pitch, up);
    turn_about(right, g.pitch, back);
    turn_about(right, g.pitch, move);
    memcpy(g.up, up, sizeof g.up);
    memcpy(g.back, back, sizeof g.back);
    if (g.object && g.lock) {
        g.lock_dist = SDL_max(g.lock_dist + along, 0.0f);
        g.lock_height = SDL_max(g.lock_height + rise, 0.0f);
        memcpy(g.pos, g.object_at[0], sizeof g.pos);
        g.pos[1] += g.lock_height;
        g.view_dist = g.lock_dist;
    } else {
        for (int k = 0; k < 3; k++)
            g.pos[k] += move[k];
        g.pos[1] += rise;
        g.view_dist = 20.0f;
    }
    g.cam_used = true;
}

/* ---- save, load, end ---- */

/* FUN_08ae7ad0: "land/param/mapNN_x.mpp" of the set's stage and the page's type. */
static void file_name(char *out, size_t size)
{
    char type[2] = {(char)('a' + g.file_type), 0};
    snprintf(out, size, str(S(0x08c4144cu)), (int)rd32(cur() + P_STAGE), type);
}

static void data_path(const char *name, char *out, size_t size)
{
    if (g_write_dir[0])
        snprintf(out, size, "%s/%s", g_write_dir, name);
    else
        portable_data_path(name, out, size);
}

static void message(uint32_t format, const char *name, bool question)
{
    snprintf(g.message, sizeof g.message, str(format), name);
    if (question)
        debug_ask(&g.q, g.message, 1); /* options 0x110: Yes / No, on No */
    else
        debug_notice(&g.q, g.message);
}

static bool save_file(const char *path)
{
    debug_make_folders(path);
    SDL_IOStream *f = SDL_IOFromFile(path, "wb");
    if (!f)
        return false;
    bool ok = SDL_WriteIO(f, cur(), TERRAIN_PARAMS) == TERRAIN_PARAMS;
    return SDL_CloseIO(f) && ok;
}

static bool load_file(const char *path, const char *name, uint8_t out[TERRAIN_PARAMS])
{
    size_t n = 0;
    void *d = SDL_LoadFile(path, &n);
    bool ok = false;
    if (d) {
        ok = n >= TERRAIN_PARAMS;
        if (ok)
            memcpy(out, d, TERRAIN_PARAMS);
        SDL_free(d);
    } else {
        ok = fileio_file_size(name) >= TERRAIN_PARAMS &&
             fileio_read_file(name, out, TERRAIN_PARAMS) >= TERRAIN_PARAMS;
    }
    return ok && !memcmp(out, "CHLG", 4);
}

/* FUN_08ae7cec (save) and FUN_08ae96f8 (load): the cursor is the step: 0 look for the
 * file, 1 the question, 2 the work, 3 the message, 4 back to the menu. */
static void file_step(bool save)
{
    char name[64], path[1100];
    file_name(name, sizeof name);
    data_path(name, path, sizeof path);
    int answer = g.cur == 1 || g.cur == 3 ? debug_ask_step(&g.q, g_pad) : 0;
    switch (g.cur) {
    case 0: {
        bool there = SDL_GetPathInfo(path, NULL) || fileio_file_size(name) > 0;
        if (save && !there) {
            g.cur = 2;
        } else if (there) {
            message(save ? S(0x08c4149cu) : S(0x08c418c8u), name, true);
            g.cur = 1;
        } else {
            message(S(0x08c418b0u), name, false);
            g.cur = 3;
        }
        break;
    }
    case 1:
        if (answer)
            g.cur = answer == 1 ? 2 : 4;
        break;
    case 2: {
        uint8_t p[TERRAIN_PARAMS];
        bool ok = save ? save_file(path) : load_file(path, name, p);
        if (ok && !save) {
            memcpy(cur(), p, sizeof p);
            generate();
        }
        SDL_Log("[debug] STAGE GENERATE: %s %s: %s", save ? "save" : "load", save ? path : name, ok ? "done" : "failed");
        if (save)
            message(ok ? S(0x08c414d4u) : S(0x08c414ecu), name, false);
        else
            message(ok ? S(0x08c418ecu) : S(0x08c41904u), name, false);
        g.cur = 3;
        break;
    }
    case 3:
        if (answer)
            g.cur = 4;
        break;
    default:
        g.mode = M_MENU;
        g.page = -1;
        g.cur = 0;
        break;
    }
}

static void finish_step(void) /* FUN_08ae7ee4 */
{
    if (g.cur == 0) {
        debug_ask(&g.q, str(S(0x08c4153cu)), 1);
        g.cur = 1;
        return;
    }
    int answer = debug_ask_step(&g.q, g_pad);
    if (!answer)
        return;
    g.mode = answer == 1 ? M_END : M_MENU;
    if (answer != 1)
        g.page = -1;
    g.cur = 0;
}

/* ---- the object ---- */

void stagegen_open(void)
{
    stagegen_close();
    memset(&g, 0, sizeof g);
    g.open = true;
    g.page = -1;
    g.end = 1;
    g.turn_speed = 0.0017453292f;
    g.move_speed = 0.1f;
    g.lock_dist = 20.0f;
    SDL_Log("[debug] STAGE GENERATE");
}

void stagegen_close(void)
{
    if (!g.open)
        return;
    free_scene();
    objects_off();
    g.open = false;
}

bool stagegen_step(float dt, const DebugPad *pad)
{
    if (!g.open)
        return false;
    g_pad = pad;
    g.n_lines = 0;
    switch (g.mode) {
    case M_INIT:
        for (int i = 0; i < SLOTS; i++)
            set_defaults(g.slot[i], -1);
        g.mode = M_MENU;
        g.page = -1;
        g.cur = 0;
        break;
    case M_MENU: menu_step(); break;
    case M_CAMERA: camera_step(dt); break;
    case M_SAVE: file_step(true); break;
    case M_LOAD: file_step(false); break;
    case M_FINISH: finish_step(); break;
    default: stagegen_close(); return false;
    }
    return true;
}

/* ---- the draw ---- */

static void backdrop(const Gmo *m) /* as a battle's sky and distant models */
{
    static const ScePspFVector3 k_scale = {0.75f, 0.75f, 0.75f};
    if (!m)
        return;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumScale(&k_scale);
    gmo_draw(m);
}

static void view_matrix(void)
{
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    if (!g.cam_used) { /* the scene's own (FUN_08b0811c) */
        ScePspFVector3 t = {0.0f, 0.0f, -16.0f};
        sceGumTranslate(&t);
        return;
    }
    ScePspFVector3 eye = {g.pos[0] + g.back[0] * g.view_dist, g.pos[1] + g.back[1] * g.view_dist,
                          g.pos[2] + g.back[2] * g.view_dist};
    ScePspFVector3 at = {eye.x - g.back[0], eye.y - g.back[1], eye.z - g.back[2]};
    ScePspFVector3 up = {g.up[0], g.up[1], g.up[2]};
    sceGumLookAt(&eye, &at, &up);
}

static void draw_stage_objects(void)
{
    int n;
    const TerrainProp *p = terrain_props(g.land, &n);
    for (int i = 0; i < n; i++) {
        const Gmo *m = p[i].model < TERRAIN_MODELS ? g.model[p[i].model] : NULL;
        /* FUN_08aac0b8: broken, a model without a broken part is gone */
        if (!m || (g.broken && gmo_part_count(m) < 2))
            continue;
        ScePspFVector3 at = {p[i].x, terrain_height(g.land, p[i].x, p[i].z), p[i].z};
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumTranslate(&at);
        sceGumRotateY(6.2831855f - (float)p[i].turn * 3.1415927f * 0.125f);
        gmo_draw_scenery(m, g.broken);
    }
}

static void draw_debug_objects(void)
{
    const TerrainLights *lt = terrain_lights(g.land);
    if (!g.object || !lt)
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
    sceGuAlphaFunc(6, 0x96, 0xFF); /* FUN_08af7f94 */
    for (int k = 0; k < OBJECTS; k++) {
        ScePspFVector3 at = {g.object_at[k][0], g.object_at[k][1], g.object_at[k][2]};
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumTranslate(&at);
        gmo_draw(g.object);
    }
    sceGuAlphaFunc(6, 0, 0xFF);
    sceGuDisable(GU_LIGHT0);
    sceGuDisable(GU_LIGHT1);
    sceGuDisable(GU_LIGHTING);
}

static void draw_scene(void)
{
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(BCAM_FOV_DEG, BCAM_ASPECT, BCAM_NEAR, BCAM_FAR);
    view_matrix();
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(1);
    sceGuTexFilter(7, 1);
    sceGuTexFunc(0, 1);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDepthMask(1);
    backdrop(g.sky);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    const TerrainFog *fog = terrain_fog(g.land);
    if (fog) {
        sceGuFog(fog->near, fog->far, fog->color);
        sceGuEnable(GU_FOG);
    }
    for (int k = 0; k < 3; k++)
        backdrop(g.distant[k]);
    terrain_draw(g.land);
    draw_stage_objects();
    draw_debug_objects();
    /* back to the frame's state, as battle.c */
    picture_set_blend(BLEND_ALPHA);
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_CULL_FACE);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFilter(7, 1);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
}

void stagegen_draw(void (*print)(int x, int y, const char *s),
                   void (*print_color)(int x, int y, uint32_t color, const char *s))
{
    if (!g.open)
        return;
    if (g.land)
        draw_scene();
    for (int i = 0; i < g.n_lines; i++)
        print_color(g.line[i].x, g.line[i].y, 0xFF000000u | g.line[i].color, g.line[i].text);
    debug_ask_draw(&g.q, print);
}

/* ---- for the test ---- */

bool stagegen_is_open(void) { return g.open; }

void stagegen_set_write_dir(const char *dir) { snprintf(g_write_dir, sizeof g_write_dir, "%s", dir ? dir : ""); }

int stagegen_mode(int *page, int *cursor)
{
    if (page)
        *page = g.page;
    if (cursor)
        *cursor = g.cur;
    return g.open ? g.mode : -1;
}

const uint8_t *stagegen_params(int *index, int *count)
{
    if (index)
        *index = (g.idx - g.begin + SLOTS) % SLOTS;
    if (count)
        *count = g.end - g.begin + (g.end <= g.begin ? SLOTS : 0);
    return cur();
}

const Terrain *stagegen_land(void) { return g.land; }

bool stagegen_asking(int *cursor)
{
    if (cursor)
        *cursor = g.q.cursor;
    return g.q.up;
}

const char *stagegen_line(int i, int *x, int *y, uint32_t *color)
{
    if (i < 0 || i >= g.n_lines)
        return NULL;
    if (x)
        *x = g.line[i].x;
    if (y)
        *y = g.line[i].y;
    if (color)
        *color = g.line[i].color;
    return g.line[i].text;
}

void stagegen_camera(float pos[3], float turn[2])
{
    memcpy(pos, g.pos, sizeof g.pos);
    turn[0] = g.pitch;
    turn[1] = g.yaw;
}

bool stagegen_object(int k, float at[3])
{
    if (!g.object || k < 0 || k >= OBJECTS)
        return false;
    memcpy(at, g.object_at[k], sizeof g.object_at[k]);
    return true;
}
