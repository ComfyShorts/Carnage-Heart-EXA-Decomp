/* The debug menu's LAND > STAGE OBJECT EDIT (object FUN_08af154c, ctor FUN_08af1838,
 * update FUN_08af1714): the developers' editor for the hit boxes of the stage objects
 * (the .bbx files that battle.c reads with load_bbx).
 *
 * Three parts, as in the game:
 *  - the frame: start (FUN_08af1978), run (FUN_08af1be8), two frames to the end; the
 *    camera's input (FUN_08af1cdc) and its place (FUN_08af1edc);
 *  - the windows (CDebugStageObjectEdit2d: FUN_08af5158, update FUN_08af4a64): a stack.
 *    FUN_08af2964 opens window n on top, FUN_08af2880 closes the top one. Each frame the
 *    top window's own function runs (circle, cross), then the top window takes up and
 *    down, except in the frame it was opened (FUN_08ae6608). A menu under another window
 *    stays on screen without its highlight (FUN_08ad6870);
 *  - the scene (FUN_08af613c, update FUN_08af6eb4, draw FUN_08af71cc): the stage object,
 *    a grid, three axes and the boxes, up to 16 for each of the object's three states.
 *
 * All texts, formats and tables come from the EBOOT at run time.
 *
 * The port's own choices:
 *  - Save writes to the port's data folder (land/mapNN/...bbx). The game writes over its
 *    own files, which a retail PSP can't. Load takes the data folder's file first, then
 *    the disc's. Battles only ever read the disc's.
 *  - The 12 bytes the game leaves unset in each saved box are zeros.
 *  - A box can't be added past 16. The game checks that only for the first box, and
 *    past 16 it would write over its own memory. */
#include "debug_stageobj.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "battle_camera.h"
#include "debug_ask.h" /* debug_make_folders */
#include "fileio.h"
#include "gamedata.h"
#include "gmo.h"
#include "gu.h"
#include "key_guide.h"
#include "picture.h"
#include "portable.h"
#include "psp_shim.h"
#include "soft_angle.h" /* CAnalogRotator */
#include "sound.h"
#include "terrain.h"
#include "ui.h"

#define S(a) ((a) - 0x08804000u)

#define PART_BF_MENB2 0x08 /* the menus' buttons (as oke_param.c) */
#define PART_BF_MENL2 0x09

#define PI_F 3.1415927f
#define TWO_PI 6.2831855f
#define TO_DEG 57.295776f
#define TO_RAD 0.017453292f

#define STATES 3
#define BOXES 16
#define EXTRAS 4
#define STAGES 25
#define NATURE_MODELS 3
#define BUILD_MODELS 7
#define PIECES 3
#define BBX_HEAD 0x40
#define BBX_BOX 0x30
#define GRID 36

enum { RUN, ENDING, END };
enum { SHOW_PLANE, SHOW_AXES, SHOW_MODEL, SHOW_BOXES, SHOWS };

/* CBoundingBoxObject */
typedef struct BoxList {
    StageObjBox box[BOXES];
    int n;
    int32_t extra[EXTRAS]; /* word 0: the destroy type, 0 explodes, 1 collapses */
} BoxList;

/* CPopupMenu and CListWnd: the port's popup drawing with the pad read here */
typedef struct List {
    UiPopup p;
    Tween slide, fade, row;
} List;

static struct {
    bool open;
    int mode;
    bool quit; /* the windows' +0x24 */
    /* the camera (+0x7a20 ..) */
    float target[3], pitch, yaw, dist;
    SoftRotator rot_yaw, rot_pitch;
    /* the windows */
    int stack[8], depth;
    bool opened; /* the top window was opened this frame */
    int stage, model;
    UiMenu system, edit, add, file;
    List state, show, type, stages, nature, build;
    char stage_row[STAGES][64];
    int stage_id[STAGES];
    UiAsk ask;
    unsigned held;
    /* the scene */
    bool shown[SHOWS];
    Gmo *object, *axis[3], *mark, *wire;
    int cond; /* the object's state, -1 without one */
    BoxList list[STATES];
    int sel[STATES];
} g;

static char g_write_dir[1024];

static const DebugPad *g_pad;
static bool fresh(unsigned b) { return (g_pad->pressed & b) != 0; }
static bool rep(unsigned b) { return (g_pad->repeat & b) != 0; }
static bool held(unsigned b) { return (g_pad->held & b) != 0; }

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

static const char *stage_name(int i) { return ptr_str(S(0x08c8bed4u), i); }
static const char *nature_name(int i) { return ptr_str(S(0x08c8bea0u), i); }
static const char *build_name(int i) { return ptr_str(S(0x08c8beacu), i); }
static const char *piece_name(int i) { return ptr_str(S(0x08c8bec8u), i); }

/* ---- stages and models ---- */

static bool stage_ok(int s) { return s >= 0 && s < STAGES; } /* FUN_08bc0890 */

/* FUN_08bc08a4: the stages with built objects (seven models, not three) */
static bool stage_built(int s)
{
    return s > 1 && s != 3 && s != 6 && s != 7 && !(s >= 0x10 && s <= 0x14) && s != 0x16 && s != 0x17;
}

/* How many of a stage's models come before the three pieces of rubble */
static int whole_models(int s) { return stage_built(s) ? BUILD_MODELS : NATURE_MODELS; }

static bool model_path(int stage, int model, char *out, size_t size)
{
    static const char k_size[PIECES] = {'s', 'm', 'l'};
    int whole = whole_models(stage), fm = terrain_files_map(stage);
    if (!stage_ok(stage) || model < 0 || model >= whole + PIECES)
        return false;
    if (model < whole)
        snprintf(out, size, "land/map%02d/map%02d_%s%02d.gmo", fm, fm, stage_built(stage) ? "build" : "nature", model);
    else
        snprintf(out, size, "land/map%02d/map%02d_piece_%c.gmo", fm, fm, k_size[model - whole]);
    return true;
}

/* FUN_08aaaa00 / FUN_08aaab00 / FUN_08aaac60: a model's box file, whole or broken */
static bool box_path(int stage, int model, bool broken, char *out, size_t size)
{
    static const uint32_t k_piece[PIECES] = {S(0x08c388c8u), S(0x08c388ecu), S(0x08c38910u)};
    int whole = whole_models(stage), fm = terrain_files_map(stage);
    if (!stage_ok(stage) || model < 0 || model >= whole + PIECES)
        return false;
    const char *suffix = str(broken ? S(0x08c3889cu) : S(0x08c38898u));
    if (model < whole)
        snprintf(out, size, str(stage_built(stage) ? S(0x08c388a0u) : S(0x08c38870u)), fm, fm, model, suffix);
    else
        snprintf(out, size, str(k_piece[model - whole]), fm, fm, suffix);
    return out[0] != 0;
}

/* ---- the boxes ---- */

static float cm(float metres) { return rintf(metres * 100.0f); }       /* FUN_08af7310 */
static float metres(float c) { return rintf(c) / 100.0f; }             /* FUN_08af7334 */
static float add_cm(float v, float by) { return metres(cm(v) + by); }  /* FUN_08af735c */
static float add_deg(float v, float by) { return rintf(rintf(v * TO_DEG) + by) * TO_RAD; } /* FUN_08af73dc */
static float snap(float v) { return metres((float)(int)((cm(v) + 2.5f) / 5.0f) * 5.0f); }

/* FUN_08af7408: everything to steps of 5 cm, and no turn. The game cuts the number off
 * towards 0, so a centre below 0 that is on a step already moves one step up; loading and
 * saving a file again and again moves it to 0. */
static void snap_box(StageObjBox *b)
{
    for (int k = 0; k < 3; k++) {
        b->c[k] = snap(b->c[k]);
        b->size[k] = snap(b->size[k]);
    }
    b->yaw = 0.0f;
}

static void tidy_box(StageObjBox *b)
{
    for (int k = 0; k < 3; k++)
        b->size[k] = SDL_max(b->size[k], 0.0f);
    b->c[3] = b->size[3] = 1.0f;
    b->yaw -= (float)(int)(b->yaw / TWO_PI) * TWO_PI;
    if (b->yaw > PI_F)
        b->yaw -= TWO_PI;
    else if (b->yaw < -PI_F)
        b->yaw += TWO_PI;
}

static BoxList *cur_list(void) { return g.cond >= 0 ? &g.list[g.cond] : NULL; }

static StageObjBox *cur_box(void)
{
    BoxList *l = cur_list();
    int i = l ? g.sel[g.cond] : -1;
    return i >= 0 && i < l->n ? &l->box[i] : NULL;
}

/* FUN_08af69ac (no box selected: at the end) and FUN_08af6ab0 (before the selected one,
 * which leaves the new box selected) */
static void add_box(bool model_size)
{
    BoxList *l = cur_list();
    if (!l || l->n >= BOXES || (model_size && !g.object))
        return;
    StageObjBox b;
    if (model_size) { /* FUN_08aac584: the box round the whole model */
        float bd[6];
        gmo_bounds(g.object, bd);
        for (int k = 0; k < 3; k++) {
            b.c[k] = (bd[k] + bd[3 + k]) * 0.5f;
            b.size[k] = bd[3 + k] - bd[k];
        }
        b.yaw = 0.0f;
        tidy_box(&b);
        snap_box(&b);
    } else { /* the box at 0x08c42e30 */
        float w[9];
        for (int k = 0; k < 9; k++) {
            uint32_t v = gamedata_word(S(0x08c42e30u) + 4u * (uint32_t)k, 0);
            memcpy(&w[k], &v, 4);
        }
        memcpy(b.c, w, sizeof b.c);
        memcpy(b.size, w + 4, sizeof b.size);
        b.yaw = w[8];
    }
    int at = g.sel[g.cond] < 0 ? l->n : g.sel[g.cond];
    memmove(&l->box[at + 1], &l->box[at], (size_t)(l->n - at) * sizeof b);
    l->box[at] = b;
    l->n++;
    g.sel[g.cond] = at;
}

static void delete_box(void) /* FUN_08af6bb4 */
{
    BoxList *l = cur_list();
    if (!cur_box())
        return;
    int at = g.sel[g.cond];
    l->n--;
    memmove(&l->box[at], &l->box[at + 1], (size_t)(l->n - at) * sizeof l->box[0]);
    if (at >= l->n)
        g.sel[g.cond] = l->n > 0 ? 0 : -1;
}

/* FUN_08aac0b8: a model with one part only has no broken form, so it is gone instead */
static void set_state(int state)
{
    if (g.cond < 0 || state < 0 || state >= STATES)
        return;
    g.cond = state == 1 && gmo_part_count(g.object) < 2 ? 2 : state;
}

static int volume(const StageObjBox *b) { return (int)(b->size[0] * b->size[1] * b->size[2]); } /* FUN_08aab060 */

static int hit_points(const BoxList *l) /* FUN_08aab080 */
{
    int sum = 0;
    for (int i = 0; i < l->n; i++)
        sum += volume(&l->box[i]);
    return SDL_clamp(sum, 0x32, 0x4B0);
}

/* The editing itself (FUN_08af7558) */
static void edit_step(void)
{
    StageObjBox *b = cur_box();
    if (!b)
        return;
    bool tri = held(PSP_CTRL_TRIANGLE);
    float x = (rep(PSP_CTRL_RIGHT) ? 1.0f : 0.0f) - (rep(PSP_CTRL_LEFT) ? 1.0f : 0.0f);
    float up = (rep(PSP_CTRL_UP) ? 1.0f : 0.0f) - (rep(PSP_CTRL_DOWN) ? 1.0f : 0.0f);
    float *across = NULL, *along = NULL;
    if (held(PSP_CTRL_LTRIGGER)) {
        across = tri ? NULL : &b->size[0];
        along = tri ? &b->size[1] : &b->size[2];
    } else if (tri) {
        along = &b->c[1];
        if (x != 0.0f)
            b->yaw = add_deg(b->yaw, 2.0f * x);
    } else {
        across = &b->c[0];
        along = &b->c[2];
        up = -up; /* up is away from the viewer */
    }
    if (across && x != 0.0f)
        *across = add_cm(*across, 5.0f * x);
    if (up != 0.0f)
        *along = add_cm(*along, 5.0f * up);
    if (!held(PSP_CTRL_UP | PSP_CTRL_RIGHT | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER | PSP_CTRL_TRIANGLE |
              PSP_CTRL_CIRCLE | PSP_CTRL_CROSS | PSP_CTRL_SQUARE) &&
        fresh(PSP_CTRL_RTRIGGER))
        g.sel[g.cond] = (g.sel[g.cond] + 1) % g.list[g.cond].n;
    tidy_box(b);
}

/* ---- the files ---- */

static void data_path(const char *name, char *out, size_t size)
{
    if (g_write_dir[0])
        snprintf(out, size, "%s/%s", g_write_dir, name);
    else
        portable_data_path(name, out, size);
}

/* The whole file, from the data folder or else the disc; SDL_free it. */
static uint8_t *read_file(const char *name, size_t *size)
{
    char path[1200];
    data_path(name, path, sizeof path);
    uint8_t *d = SDL_LoadFile(path, size);
    if (d)
        return d;
    int32_t n = fileio_file_size(name);
    d = n > 0 ? SDL_malloc((size_t)n) : NULL;
    if (d && fileio_read_file(name, d, n) != n) {
        SDL_free(d);
        d = NULL;
    }
    *size = d ? (size_t)n : 0;
    return d;
}

/* FUN_08b061a4 -> FUN_08b05bb4. A file that isn't there or isn't right leaves no box
 * and the extra words as they were. */
static void load_boxes(BoxList *l, const char *name)
{
    size_t size = 0;
    uint8_t *d = read_file(name, &size);
    l->n = 0;
    if (d && size >= BBX_HEAD && !memcmp(d, "BBOX", 4)) {
        uint32_t h[9];
        memcpy(h, d, sizeof h); /* id, version, header, bytes, count, at, extra bytes, count, at */
        size_t n = h[4], at = h[5];
        if (at <= size && n <= (size - at) / BBX_BOX) {
            for (size_t i = 0; i < n && i < BOXES; i++) {
                StageObjBox *b = &l->box[l->n++];
                const uint8_t *p = d + at + i * BBX_BOX;
                memcpy(b->c, p, sizeof b->c);
                memcpy(b->size, p + 0x10, sizeof b->size);
                memcpy(&b->yaw, p + 0x20, sizeof b->yaw);
            }
            memset(l->extra, 0, sizeof l->extra);
            if (h[1] != 0 && h[8] <= size)
                memcpy(l->extra, d + h[8], 4 * SDL_min(SDL_min(h[7], (size_t)EXTRAS), (size - h[8]) / 4));
        }
    }
    SDL_free(d);
}

static bool save_boxes(const BoxList *l, const char *name) /* FUN_08b05f44, FUN_08b059f0 */
{
    uint8_t d[BBX_HEAD + BOXES * BBX_BOX + 4 * EXTRAS] = {0};
    uint32_t n = (uint32_t)l->n, bytes = n * BBX_BOX;
    const uint32_t h[8] = {1, BBX_HEAD, bytes, n, BBX_HEAD, 4 * EXTRAS, EXTRAS, bytes + BBX_HEAD};
    memcpy(d, "BBOX", 4);
    memcpy(d + 4, h, sizeof h);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t *p = d + BBX_HEAD + i * BBX_BOX;
        memcpy(p, l->box[i].c, sizeof l->box[i].c);
        memcpy(p + 0x10, l->box[i].size, sizeof l->box[i].size);
        memcpy(p + 0x20, &l->box[i].yaw, 4);
    }
    memcpy(d + BBX_HEAD + bytes, l->extra, sizeof l->extra);
    size_t size = BBX_HEAD + bytes + sizeof l->extra;
    char path[1200];
    data_path(name, path, sizeof path);
    debug_make_folders(path);
    SDL_IOStream *f = SDL_IOFromFile(path, "wb");
    if (!f)
        return false;
    bool ok = SDL_WriteIO(f, d, size) == size;
    return SDL_CloseIO(f) && ok;
}

/* The save question's Yes (in FUN_08af4774): both states' files, or a piece's one */
static bool save_object(void)
{
    char name[96];
    int states = g.model < whole_models(g.stage) ? 2 : 1;
    bool ok = stage_ok(g.stage);
    for (int s = 0; s < states && ok; s++) {
        ok = box_path(g.stage, g.model, s == 1, name, sizeof name) && save_boxes(&g.list[s], name);
        SDL_Log("[debug] STAGE OBJECT EDIT: save %s: %s", name, ok ? "done" : "failed");
    }
    return ok;
}

/* The load question's Yes (in FUN_08af5e44). The boxes are taken even when the stage
 * has no such model; the object, stage and model then stay as they were. */
static bool load_object(int stage, int model)
{
    char name[96];
    BoxList l = {0};
    int states = model < whole_models(stage) ? 2 : 1;
    for (int s = 0; s < states; s++) {
        if (box_path(stage, model, s == 1, name, sizeof name))
            load_boxes(&l, name);
        g.list[s] = l;
        g.sel[s] = l.n > 0 ? 0 : -1;
        for (int i = 0; i < l.n; i++)
            snap_box(&g.list[s].box[i]);
    }
    Gmo *m = model_path(stage, model, name, sizeof name) && fileio_file_size(name) > 0 ? gmo_load(name) : NULL;
    SDL_Log("[debug] STAGE OBJECT EDIT: stage %d, %s: %s", stage, name, m ? "loaded" : "no such model");
    if (!m)
        return false;
    gmo_free(g.object);
    g.object = m;
    g.cond = 0;
    g.stage = stage;
    g.model = model;
    return true;
}

/* ---- the windows ---- */

static int top(void) { return g.depth > 0 ? g.stack[g.depth - 1] : -1; }

static void menu_init(UiMenu *m, int x, int y, int n, const uint32_t *text)
{
    Picture *button = ui_part(PART_BF_MENB2);
    ui_menu_init(m, x, y, button ? picture_height(button) - 5 : 19, 8, text_style(0, 6, 12, 12, 0, 0, 0xFFFFFFFFu, 0));
    for (int i = 0; i < n; i++)
        ui_menu_add(m, str(text[i]), i, -1, PART_BF_MENB2, PART_BF_MENL2);
}

static void menu_open(UiMenu *m)
{
    m->cursor = 0;
    ui_menu_open(m);
}

static void list_init(List *l, int x, int y, int w)
{
    ui_popup_init(&l->p, x, y, w);
    l->p.frame_part = 0x99;
    l->p.slide = true;
}

static void list_cursor(List *l, int row, float time)
{
    float from = time > 0.0f ? tween_value(&l->row) : (float)row;
    l->p.cursor = row;
    tween_start(&l->row, from, (float)row, time > 0.0f ? time : 1.0f / 60.0f);
}

/* Slides from half its width to the left while it fades in, 1/12 s */
static void list_open(List *l, int row)
{
    int shown = ui_popup_rows(&l->p);
    tween_start(&l->slide, -(float)(l->p.w / 2), 0.0f, UI_OPEN_TIME);
    tween_start(&l->fade, 0.0f, 1.0f, UI_OPEN_TIME);
    list_cursor(l, row, 0.0f);
    l->p.top = SDL_clamp(l->p.top, SDL_max(0, row - shown + 1), row);
}

static void list_mark(List *l, int row) /* one row only */
{
    for (int i = 0; i < l->p.count; i++)
        l->p.mark[i] = i == row;
}

/* The menu or list under window n, for the draw */
static UiMenu *menu_of(int n)
{
    return n == SOE_SYSTEM ? &g.system : n == SOE_EDIT_MENU ? &g.edit : n == SOE_ADD ? &g.add : n == SOE_FILE ? &g.file : NULL;
}
static List *list_of(int n)
{
    return n == SOE_STATE    ? &g.state
           : n == SOE_SHOW   ? &g.show
           : n == SOE_TYPE   ? &g.type
           : n == SOE_STAGE  ? &g.stages
           : n == SOE_NATURE ? &g.nature
           : n == SOE_BUILD  ? &g.build
                             : NULL;
}

static void push(int n) /* FUN_08af2964 */
{
    UiMenu *under = menu_of(top());
    if (under)
        under->active = false;
    g.stack[g.depth++] = n;
    g.opened = true;
    if (menu_of(n))
        menu_open(menu_of(n));
    switch (n) {
    case SOE_STATE:
        list_open(&g.state, SDL_max(g.cond, 0));
        list_mark(&g.state, g.cond);
        break;
    case SOE_SHOW: list_open(&g.show, g.show.p.cursor); break;
    case SOE_TYPE: {
        int type = cur_list() ? cur_list()->extra[0] : 0;
        if (type < 0 || type > 1) /* no such row: the list keeps its own */
            type = g.type.p.cursor;
        list_open(&g.type, type);
        list_mark(&g.type, type);
        break;
    }
    case SOE_STAGE: {
        int row = 0;
        for (int i = 0; i < g.stages.p.count; i++)
            if (g.stage_id[i] == g.stage)
                row = i;
        list_open(&g.stages, row);
        break;
    }
    case SOE_NATURE:
    case SOE_BUILD: list_open(list_of(n), g.stage_id[g.stages.p.cursor] == g.stage ? g.model : 0); break;
    case SOE_SAVE: ui_ask_open(&g.ask, str(S(0x08c42974u)), "", "", 1); break;
    case SOE_LOAD: ui_ask_open(&g.ask, str(S(0x08c42988u)), "", "", 1); break;
    case SOE_FINISH: ui_ask_open(&g.ask, str(S(0x08c4299cu)), "", "", 1); break;
    default: break;
    }
}

static void pop(void) /* FUN_08af2880 */
{
    if (g.depth < 2)
        return;
    if (top() >= SOE_SAVE)
        g.ask.open = false;
    g.depth--;
    if (menu_of(top()))
        menu_of(top())->active = true;
}

/* The top window's own function (FUN_08af2b18): cross first, then circle */
static void window_step(void)
{
    bool cross = fresh(PSP_CTRL_CROSS), circle = fresh(PSP_CTRL_CIRCLE), square = fresh(PSP_CTRL_SQUARE);
    int n = top(), c;
    switch (n) {
    case -1: push(SOE_EDIT); break;
    case SOE_EDIT: /* FUN_08af3cd4 */
        if (cross)
            push(SOE_SYSTEM);
        else if (square && stage_ok(g.stage) && g.object)
            push(SOE_EDIT_MENU);
        break;
    case SOE_SYSTEM: { /* FUN_08af3d80 */
        static const int k_to[4] = {SOE_CAMERA, SOE_FILE, SOE_SHOW, SOE_FINISH};
        if (cross || square)
            pop();
        else if (circle)
            push(k_to[g.system.cursor]);
        break;
    }
    case SOE_EDIT_MENU: /* FUN_08af3eac */
        if (cross || square) {
            pop();
        } else if (circle) {
            c = g.edit.cursor;
            if (c == 0 && g.model < whole_models(g.stage) && gmo_part_count(g.object) > 1)
                push(SOE_STATE);
            else if (c == 1)
                push(SOE_TYPE);
            else if (c == 2)
                push(SOE_ADD);
            else if (c == 3) {
                delete_box();
                pop();
            }
        }
        break;
    case SOE_ADD: /* FUN_08af4048 */
        if (cross) {
            pop();
        } else if (circle) {
            add_box(g.add.cursor == 1);
            pop();
            pop();
        }
        break;
    case SOE_FILE: /* FUN_08af41b0 */
        if (cross)
            pop();
        else if (circle)
            push(g.file.cursor == 0 ? SOE_STAGE : SOE_SAVE);
        break;
    case SOE_CAMERA: /* FUN_08af4290 */
        if (cross)
            pop();
        break;
    case SOE_STATE: /* FUN_08af4300 */
        if (cross)
            pop();
        else if (circle)
            set_state(g.state.p.cursor);
        break;
    case SOE_SHOW: /* FUN_08af43b4 */
        if (cross)
            pop();
        else if (circle)
            g.shown[g.show.p.cursor] = !g.show.p.mark[g.show.p.cursor];
        break;
    case SOE_TYPE: /* FUN_08af4484 */
        if (cross)
            pop();
        else if (circle && cur_list())
            cur_list()->extra[0] = g.type.p.cursor;
        break;
    case SOE_STAGE: /* FUN_08af4534 */
        if (cross)
            pop();
        else if (circle)
            push(stage_built(g.stage_id[g.stages.p.cursor]) ? SOE_BUILD : SOE_NATURE);
        break;
    case SOE_NATURE:
    case SOE_BUILD: /* FUN_08af463c, FUN_08af46d8 */
        if (cross)
            pop();
        else if (circle)
            push(SOE_LOAD);
        break;
    case SOE_SAVE: /* FUN_08af4774: circle on No does nothing */
        if (cross || (circle && g.ask.cursor == 0 && save_object()))
            pop();
        break;
    case SOE_LOAD: /* FUN_08af5e44: a load that worked goes back to the file menu */
        if (circle && g.ask.cursor == 0 &&
            load_object(g.stage_id[g.stages.p.cursor], list_of(g.stack[g.depth - 2])->p.cursor)) {
            pop();
            pop();
        }
        if (cross || circle)
            pop();
        break;
    case SOE_FINISH: /* FUN_08af4984 */
        if (circle && g.ask.cursor == 0)
            g.quit = true;
        if (cross || circle)
            pop();
        break;
    default: break;
    }
}

/* Up and down in a list of n rows: hold repeats, a fresh press wraps. The new row. */
static int move_row(int row, int n, bool *wrapped)
{
    int by = (rep(PSP_CTRL_DOWN) ? 1 : 0) - (rep(PSP_CTRL_UP) ? 1 : 0);
    *wrapped = false;
    if (by == 0 || n <= 0)
        return row;
    if (row + by >= 0 && row + by < n)
        return row + by;
    *wrapped = by < 0 ? (g_pad->trigger & PSP_CTRL_UP) != 0 : (g_pad->trigger & PSP_CTRL_DOWN) != 0;
    return !*wrapped ? row : by < 0 ? n - 1 : 0;
}

/* The top window's own input (FUN_08ae6608): FUN_08af7558, FUN_08ad75ec, FUN_08a700c0,
 * FUN_0893cd14 and the question's Yes / No */
static void window_input(void)
{
    int n = top();
    UiMenu *m = menu_of(n);
    List *l = list_of(n);
    bool wrapped;
    if (n == SOE_EDIT) {
        edit_step();
    } else if (m) {
        int row = move_row(m->cursor, m->count, &wrapped);
        if (row != m->cursor) {
            m->cursor = row;
            m->pulse_t = 0.0f;
            sound_se(SE_CURSOR, 1.0f);
        }
    } else if (l) {
        int row = move_row(l->p.cursor, l->p.count, &wrapped), shown = ui_popup_rows(&l->p);
        if (row != l->p.cursor) {
            list_cursor(l, row, wrapped ? 1.0f / 60.0f : 1.0f / 6.0f);
            l->p.top = SDL_clamp(l->p.top, SDL_max(0, row - shown + 1), row);
            sound_se(SE_CURSOR, 1.0f);
        }
        if (n == SOE_SHOW && fresh(PSP_CTRL_TRIANGLE)) { /* CPopupMenu's kind 0 */
            bool *on = &l->p.mark[row];
            sound_se(*on ? 0xE : 0xC, 1.0f);
            *on = !*on;
        } else if ((n == SOE_STATE || n == SOE_TYPE) && fresh(PSP_CTRL_CIRCLE) && !l->p.mark[row]) { /* kind 2 */
            list_mark(l, row);
            sound_se(0xC, 1.0f);
        }
    } else if (n >= SOE_SAVE && rep(PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_UP | PSP_CTRL_DOWN)) {
        g.ask.cursor ^= 1;
        sound_se(SE_CURSOR, 1.0f);
    }
}

static void windows_step(float dt)
{
    window_step();
    if (g.opened)
        g.opened = false;
    else
        window_input();
    for (int i = 0; i < g.depth; i++) {
        List *l = list_of(g.stack[i]);
        if (menu_of(g.stack[i]))
            ui_menu_update(menu_of(g.stack[i]), dt);
        if (l) {
            tween_step(&l->slide, dt);
            tween_step(&l->fade, dt);
            tween_step(&l->row, dt);
        }
    }
    tween_step(&g.ask.fade, dt);
    g.ask.pulse_t += dt;
    g.held = g_pad->held;
}

static void windows_init(void)
{
    static const uint32_t k_system[4] = {S(0x08c42cc0u), S(0x08c42cc8u), S(0x08c42cd4u), S(0x08c42cdcu)};
    static const uint32_t k_edit[4] = {S(0x08c42ce4u), S(0x08c42cf0u), S(0x08c42cfcu), S(0x08c42d04u)};
    static const uint32_t k_add[2] = {S(0x08c42d0cu), S(0x08c42d20u)};
    static const uint32_t k_file[2] = {S(0x08c42d30u), S(0x08c42d38u)};
    static const uint32_t k_state[STATES] = {S(0x08c42c38u), S(0x08c42c54u), S(0x08c42d40u)};
    static const uint32_t k_show[SHOWS] = {S(0x08c42d4cu), S(0x08c42d58u), S(0x08c42d64u), S(0x08c42d74u)};
    static const uint32_t k_type[2] = {S(0x08c42d80u), S(0x08c42d88u)};
    menu_init(&g.system, 4, 2, 4, k_system);
    menu_init(&g.edit, 4, 2, 4, k_edit);
    menu_init(&g.add, 0x12, 0x1A, 2, k_add);
    menu_init(&g.file, 0x12, 0x1A, 2, k_file);
    list_init(&g.state, 0x12, 0x1A, 0x9E);
    for (int i = 0; i < STATES; i++)
        ui_popup_add(&g.state.p, str(k_state[i]), -1);
    list_init(&g.show, 0x12, 0x1A, 0x9E);
    for (int i = 0; i < SHOWS; i++) {
        ui_popup_add(&g.show.p, str(k_show[i]), -1);
        g.show.p.mark[i] = g.shown[i];
    }
    list_init(&g.type, 0x12, 0x1A, 0x9E);
    for (int i = 0; i < 2; i++)
        ui_popup_add(&g.type.p, str(k_type[i]), -1);
    /* CListWnd: its text sits 5 nearer the left (ui.h) */
    list_init(&g.stages, 0x20, 0x32, 0xDC);
    g.stages.p.max_h = 0xA0;
    g.stages.p.text_dx = 5;
    for (int s = 0; s < STAGES; s++) {
        if (s == 0xC || s == 0xD || s == 0x11 || s == 0x17) /* they share another stage's files */
            continue;
        int i = g.stages.p.count;
        g.stage_id[i] = s;
        snprintf(g.stage_row[i], sizeof g.stage_row[i], str(S(0x08c42d90u)), s, stage_name(s));
        ui_popup_add(&g.stages.p, g.stage_row[i], -1);
    }
    list_init(&g.nature, 0xB0, 0x4A, 0x80);
    list_init(&g.build, 0xB0, 0x4A, 0x80);
    g.nature.p.max_h = g.build.p.max_h = 0xA0;
    g.nature.p.text_dx = g.build.p.text_dx = 5;
    for (int i = 0; i < NATURE_MODELS; i++)
        ui_popup_add(&g.nature.p, nature_name(i), -1);
    for (int i = 0; i < BUILD_MODELS; i++)
        ui_popup_add(&g.build.p, build_name(i), -1);
    for (int i = 0; i < PIECES; i++) {
        ui_popup_add(&g.nature.p, piece_name(i), -1);
        ui_popup_add(&g.build.p, piece_name(i), -1);
    }
}

/* ---- the object ---- */

void stageobj_open(void)
{
    stageobj_close();
    memset(&g, 0, sizeof g);
    g.open = true;
    g.stage = g.model = g.cond = -1;
    for (int s = 0; s < STATES; s++)
        g.sel[s] = -1;
    for (int i = 0; i < SHOWS; i++)
        g.shown[i] = true;
    g.target[1] = 5.0f;
    g.pitch = -0.2617994f; /* 0xbe860a92 */
    g.yaw = 0.3926991f;    /* 0x3ec90fdb */
    g.dist = 36.0f;
    soft_rotator_init(&g.rot_yaw, 0.0212f, 1.0f / 6.0f);
    soft_rotator_init(&g.rot_pitch, 0.0212f, 1.0f / 6.0f);
    static const uint32_t k_axis[3] = {S(0x08c42e6cu), S(0x08c42e80u), S(0x08c42e94u)};
    for (int i = 0; i < 3; i++)
        if ((g.axis[i] = gmo_load(str(k_axis[i]))))
            gmo_set_tint(g.axis[i], 0x80FFFFFFu);
    const char *simple = str(S(0x08c4959cu));
    g.mark = gmo_load_model(simple, 2);
    g.wire = gmo_load_model(simple, 3);
    if (g.mark)
        gmo_set_tint(g.mark, 0x80FFFFFFu);
    windows_init();
    SDL_Log("[debug] STAGE OBJECT EDIT");
}

void stageobj_close(void)
{
    if (!g.open)
        return;
    gmo_free(g.object);
    for (int i = 0; i < 3; i++)
        gmo_free(g.axis[i]);
    gmo_free(g.mark);
    gmo_free(g.wire);
    g.object = g.axis[0] = g.axis[1] = g.axis[2] = g.mark = g.wire = NULL;
    g.open = false;
}

/* FUN_08af1cdc and FUN_08af1edc: the stick always turns the view; the d-pad moves it
 * while the camera window is on top */
static void camera_step(float dt, uint8_t lx, uint8_t ly)
{
    soft_rotator_step(&g.rot_yaw, dt, soft_stick_level(lx));
    soft_rotator_step(&g.rot_pitch, dt, soft_stick_level(ly));
    g.pitch = SDL_clamp(g.pitch + soft_rotator_speed(&g.rot_pitch), -PI_F / 2, PI_F / 2);
    g.yaw += soft_rotator_speed(&g.rot_yaw);
    if (g.yaw < -PI_F)
        g.yaw += TWO_PI;
    else if (g.yaw > PI_F)
        g.yaw -= TWO_PI;
    if (top() == SOE_CAMERA) {
        g.target[1] += dt * 8.0f * ((held(PSP_CTRL_UP) ? 1.0f : 0.0f) - (held(PSP_CTRL_DOWN) ? 1.0f : 0.0f));
        g.dist += dt * 8.0f * ((held(PSP_CTRL_RIGHT) ? 1.0f : 0.0f) - (held(PSP_CTRL_LEFT) ? 1.0f : 0.0f));
    }
    g.dist = SDL_max(g.dist, 2.0f);
}

bool stageobj_step(float dt, const DebugPad *pad, uint8_t stick_lx, uint8_t stick_ly)
{
    if (!g.open)
        return false;
    g_pad = pad;
    if (g.mode == END) {
        stageobj_close();
        SDL_Log("[debug] STAGE OBJECT EDIT ended: back to the menu");
        return false;
    }
    if (g.mode == ENDING)
        g.mode = END;
    else if (g.quit)
        g.mode = ENDING;
    camera_step(dt, stick_lx, stick_ly);
    windows_step(dt);
    return true;
}

/* ---- the draw ---- */

static void plain(void)
{
    sceGuDisable(GU_FOG);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_TEXTURE_2D);
}

/* FUN_08b21bfc, 36 x 36 crosses 1 m apart: green, white through the middle */
static void draw_plane(void)
{
    typedef struct { uint32_t color; float x, y, z; } Vert;
    plain();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    for (int j = 0; j < GRID; j++) {
        Vert *v = sceGuGetMemory(GRID * 4 * (int)sizeof *v);
        if (!v)
            return;
        float z = (float)(j - GRID / 2);
        for (int i = 0; i < GRID; i++) {
            float x = (float)(i - GRID / 2);
            uint32_t along = z == 0.0f ? 0xFFFFFFFFu : 0x8000FF00u, across = x == 0.0f ? 0xFFFFFFFFu : 0x8000FF00u;
            v[4 * i] = (Vert){along, x - 0.5f, 0.0f, z};
            v[4 * i + 1] = (Vert){along, x + 0.5f, 0.0f, z};
            v[4 * i + 2] = (Vert){across, x, 0.0f, z - 0.5f};
            v[4 * i + 3] = (Vert){across, x, 0.0f, z + 0.5f};
        }
        sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF, GRID * 4, NULL, v);
    }
}

/* Red along x, green along z, blue along y (FUN_08af6320's turns; OKE EDIT has green
 * and blue the other way round) */
static void draw_axes(void)
{
    ScePspFVector3 size = {20.0f, 20.0f, 20.0f};
    for (int i = 0; i < 3; i++) {
        if (!g.axis[i])
            continue;
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        if (i == 1)
            sceGumRotateY(-PI_F / 2);
        else if (i == 2)
            sceGumRotateZ(PI_F / 2);
        sceGumScale(&size);
        sceGumUpdateMatrix();
        gmo_draw(g.axis[i]);
    }
}

static void box_matrix(const StageObjBox *b)
{
    ScePspFVector3 at = {b->c[0], b->c[1], b->c[2]}, size = {b->size[0], b->size[1], b->size[2]};
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumTranslate(&at);
    sceGumRotateY(b->yaw);
    sceGumScale(&size);
    sceGumUpdateMatrix();
}

/* A CPrimitive's draw (FUN_08b2233c) with the model matrix as it is */
static void draw_shape(Gmo *shape, uint32_t color)
{
    if (!shape)
        return;
    plain();
    sceGuPatchDivision(4, 4);
    gmo_set_tint(shape, color);
    gmo_draw(shape);
}

/* Every box of the state, and the three lines at 0x08c8d340 from the selected one's
 * middle, as long as the box is (FUN_08b21b44) */
static void draw_boxes(void)
{
    const BoxList *l = cur_list();
    for (int i = 0; l && i < l->n; i++) {
        box_matrix(&l->box[i]);
        draw_shape(g.wire, i == g.sel[g.cond] ? 0xA0FFFFCFu : 0xA0808080u);
    }
    const StageObjBox *b = cur_box();
    uint32_t *v = b ? sceGuGetMemory(6 * 16) : NULL;
    if (!v)
        return;
    for (int i = 0; i < 6 * 4; i++)
        v[i] = gamedata_word(S(0x08c8d340u) + 4u * (uint32_t)i, 0);
    plain();
    box_matrix(b);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF, 6, NULL, v);
}

static void draw_scene(void)
{
    sceGuViewport(2048, 2048, 480, 272);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(BCAM_FOV_DEG, BCAM_ASPECT, 2.0f, 5000.0f);
    /* the target, seen from `dist` along the view's own z axis (FUN_08af1edc) */
    float cp = cosf(g.pitch), sp = sinf(g.pitch), cy = cosf(g.yaw), sy = sinf(g.yaw);
    ScePspFVector3 at = {g.target[0], g.target[1], g.target[2]};
    ScePspFVector3 eye = {at.x + cp * sy * g.dist, at.y - sp * g.dist, at.z + cp * cy * g.dist};
    ScePspFVector3 up = {sp * sy, cp, sp * cy};
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &at, &up);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(1);
    sceGuTexFilter(7, 1);
    sceGuTexFunc(0, 1);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(0);
    sceGuDepthFunc(7);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGuBlendFunc(0, 2, 3, 0, 0);
    sceGumMatrixMode(GU_MODEL); /* the mark at the camera's target */
    sceGumLoadIdentity();
    sceGumTranslate(&at);
    ScePspFVector3 tenth = {0.1f, 0.1f, 0.1f};
    sceGumScale(&tenth);
    sceGumUpdateMatrix();
    draw_shape(g.mark, 0x80FFFFFFu);
    if (g.shown[SHOW_MODEL] && g.object && g.cond < 2) {
        sceGuEnable(GU_TEXTURE_2D);
        sceGuFog(100.0f, 30000.0f, 0xFF404040u);
        sceGuEnable(GU_FOG);
        sceGumLoadIdentity();
        gmo_draw_scenery(g.object, g.cond);
        sceGuBlendFunc(0, 2, 3, 0, 0);
    }
    if (g.shown[SHOW_PLANE])
        draw_plane();
    if (g.shown[SHOW_AXES])
        draw_axes();
    if (g.shown[SHOW_BOXES])
        draw_boxes();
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

#define PANEL_X 0x180
#define PANEL_W 0x60

/* The panel's frame: sd_wind0 with borders of 8 and the pieces 0x1D, so without its
 * right edge (FUN_08ae4308 draws the middle there) */
static void panel_frame(void)
{
    Picture *p = ui_part(PART_SD_WIND0);
    if (!p)
        return;
    int pw = picture_width(p), ph = picture_height(p);
    const int xs[3] = {PANEL_X, PANEL_X + 8, PANEL_X + PANEL_W - 8}, ws[3] = {8, PANEL_W - 16, 8};
    const int us[3] = {0, 8, 8}, uw[3] = {8, pw - 16, 8};
    const int ys[3] = {0, 8, 272 - 8}, hs[3] = {8, 272 - 16, 8}, vs[3] = {0, 8, ph - 8}, vh[3] = {8, ph - 16, 8};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            picture_draw_ex(p, xs[i], ys[j], 0, ws[i], hs[j], us[i], vs[j], uw[i], vh[j], BLEND_ALPHA, 0xFFFFFFFFu, 0,
                            0, 0, 0);
}

static void panel_text(int y, const char *s)
{
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFFFFFFFFu, 0);
    ui_text(s, &st, PANEL_X + 4, y, 1.0f);
}

static void panel_number(int y, uint32_t format, float v)
{
    char n[16], buf[64];
    snprintf(n, sizeof n, "%d", (int)rintf(v));
    snprintf(buf, sizeof buf, str(format), n);
    panel_text(y, buf);
}

static void panel_pair(int y, uint32_t format, int a, int b)
{
    char na[16], nb[16], buf[64];
    snprintf(na, sizeof na, "%d", a);
    snprintf(nb, sizeof nb, "%d", b);
    snprintf(buf, sizeof buf, str(format), na, nb);
    panel_text(y, buf);
}

static void draw_panel(void) /* FUN_08bc0a4c */
{
    static const uint32_t k_xyz[3] = {S(0x08c42c80u), S(0x08c42c88u), S(0x08c42c90u)};
    panel_frame();
    const BoxList *l = cur_list();
    if (!stage_ok(g.stage) || !l)
        return;
    int whole = whole_models(g.stage), type = l->extra[0];
    panel_text(6, stage_name(g.stage));
    panel_text(0x13, g.model >= whole ? piece_name(g.model - whole)
                     : stage_built(g.stage) ? build_name(g.model)
                                            : nature_name(g.model));
    panel_text(0x22, str(type == 0 ? S(0x08c42c14u) : type == 1 ? S(0x08c42c20u) : S(0x08c42c2cu)));
    panel_text(0x31, str(g.cond != 0                       ? S(0x08c42c54u)
                         : gmo_part_count(g.object) > 1    ? S(0x08c42c38u)
                                                           : S(0x08c42c44u)));
    const StageObjBox *b = cur_box();
    if (!b)
        return;
    panel_pair(0x3E, S(0x08c42c60u), g.sel[g.cond], l->n); /* counted from 0, as the game does */
    panel_text(0x4D, str(S(0x08c42c70u)));
    panel_text(0x83, str(S(0x08c42c98u)));
    for (int k = 0; k < 3; k++) {
        panel_number(0x5A + 0xD * k, k_xyz[k], b->c[k] * 100.0f);
        panel_number(0x90 + 0xD * k, k_xyz[k], b->size[k] * 100.0f);
    }
    panel_text(0xB9, str(S(0x08c42ca4u)));
    panel_number(0xC6, S(0x08c42c88u), b->yaw * TO_DEG);
    panel_text(0xD5, str(S(0x08c42cb0u)));
    panel_pair(0xE2, S(0x08c42cb8u), volume(b), hit_points(l));
}

static void draw_guide(int y, uint32_t text)
{
    TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFFu, 0);
    key_guide_draw(str(text), ui_part(0xE0), &st, 2, y, 1.0f);
}

static void draw_guides(void) /* in FUN_08af4a64 */
{
    if (top() == SOE_CAMERA)
        draw_guide(0xF7, S(0x08c42a78u));
    if (top() != SOE_EDIT)
        return;
    bool l = (g.held & PSP_CTRL_LTRIGGER) != 0, t = (g.held & PSP_CTRL_TRIANGLE) != 0;
    draw_guide(0xFE, S(0x08c429acu));
    draw_guide(0xE5, l ? (t ? S(0x08c429e8u) : S(0x08c429f8u)) : (t ? S(0x08c42a20u) : S(0x08c42a44u)));
}

static void draw_list(const List *l)
{
    UiPopup p = l->p;
    p.cursor_key = l;
    p.steady = l != list_of(top());
    p.x += (int)tween_value(&l->slide);
    p.cursor_at = SDL_clamp(tween_value(&l->row) - (float)p.top, 0.0f, (float)(ui_popup_rows(&p) - 1));
    draw_alpha_set(tween_value(&l->fade));
    ui_popup_draw(&p);
    draw_alpha_set(1.0f);
}

void stageobj_draw(void)
{
    if (!g.open)
        return;
    ui_fill(0, 0, 480, 272, 0xFF800000u);
    draw_scene();
    for (int i = 0; i < g.depth; i++) {
        if (menu_of(g.stack[i]))
            ui_menu_draw(menu_of(g.stack[i]));
        if (list_of(g.stack[i]))
            draw_list(list_of(g.stack[i]));
    }
    ui_ask_draw(&g.ask);
    draw_panel();
    draw_guides();
}

/* ---- for the test ---- */

bool stageobj_is_open(void) { return g.open; }

void stageobj_set_write_dir(const char *dir) { snprintf(g_write_dir, sizeof g_write_dir, "%s", dir ? dir : ""); }

int stageobj_mode(int *cursor)
{
    int n = g.open ? top() : -1;
    if (cursor)
        *cursor = menu_of(n) ? menu_of(n)->cursor : list_of(n) ? list_of(n)->p.cursor : g.ask.cursor;
    return n;
}

int stageobj_loaded(int *model)
{
    if (model)
        *model = g.model;
    return g.stage;
}

int stageobj_state(int *count, int *selected, int *type)
{
    const BoxList *l = cur_list();
    if (count)
        *count = l ? l->n : 0;
    if (selected)
        *selected = l ? g.sel[g.cond] : -1;
    if (type)
        *type = l ? l->extra[0] : 0;
    return g.cond;
}

const StageObjBox *stageobj_box(int i)
{
    const BoxList *l = cur_list();
    return l && i >= 0 && i < l->n ? &l->box[i] : NULL;
}

bool stageobj_shown(int part) { return part >= 0 && part < SHOWS && g.shown[part]; }

void stageobj_camera(float target[3], float turn[2], float *distance)
{
    memcpy(target, g.target, sizeof g.target);
    turn[0] = g.pitch;
    turn[1] = g.yaw;
    *distance = g.dist;
}
