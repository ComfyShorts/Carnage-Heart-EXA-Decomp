/* Select Replay Folder: see replay_folders.h. */
#include "replay_folders.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "mouse.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "savedata.h"
#include "sound.h"
#include "ui.h"

/* CReplayCameraEditString (FUN_08a44098): 0x30 / 0x31 the help lines (0x31 when a
 * new folder can be made), 0x5A the key guide. CSaveMngr's help 1: checking. */
#define EDIT_STRINGS 0x00481648u
#define HELP_STRINGS 0x00484C18u
#define HELP_PICK 0x30
#define HELP_PICK_OR_NEW 0x31
#define GUIDE_STRING 0x5A
#define GUIDE_X 0x1A0 /* FUN_08a5beac: the key guide (part 0xE0) at (0x1A0, 0xCE) */
#define GUIDE_Y 0xCE

#define PART_FOLDER 0x83 /* rp_folder: the folder (0,0)-(122,59), its shadow (0,67)-(122,120) */
#define PART_FONT 0x84   /* rp_folder_font: digits, "Folder :", "Last Upd:", "New File" */

/* The durations (0x08c26c1c, 0x08c26c24, 0x08c26c28): fades 0.2 s, a turn 0.1 s, a
 * place set at once (1/60 s). */
#define FADE_TIME 0.2f
#define TURN_TIME 0.1f
#define SET_TIME (1.0f / 60.0f)

enum { FS_CLOSED, FS_LISTING, FS_CHOOSE };

/* CTimeValue's ease (FUN_0888fc48 and the readers in FUN_08a5c8d4): from + (to - from)
 * x (1 + e^-4 - e^(-4 t / T)), from at t <= 0 and to from t >= T. */
typedef struct Ease {
    float from, to, time, t;
} Ease;

static void ease_start(Ease *e, float from, float to, float time)
{
    e->from = from;
    e->to = to;
    e->time = time;
    e->t = 0.0f;
}

static float ease_value(const Ease *e)
{
    if (e->from == e->to || e->t <= 0.0f)
        return e->from;
    if (e->t >= e->time)
        return e->to;
    return (1.0f + expf(-4.0f) - expf(-4.0f * e->t / e->time)) * (e->to - e->from) + e->from;
}

static void ease_step(Ease *e, float dt)
{
    if (e->t < e->time)
        e->t += dt;
}

typedef struct Folder {
    int number;  /* REPLAY<n> */
    bool is_new; /* the folder that can be made */
    ScePspDateTime mtime;
    Ease angle;
} Folder;

static struct {
    int state;
    bool saving, cancel_asks;
    Folder list[REPLAY_FOLDERS];
    int count;       /* +0x338: folders, the new one with them */
    bool has_new;
    int turn;        /* +0x1CC: the wheel's turn, 0..9 */
    Ease window;     /* +0x58: the window's fade in */
    Ease shown;      /* +0xB4: the folders' fade in once listed */
    float t;         /* +0x70: the cursor's pulse */
    int chosen;
    int mouse_goal;  /* the port's mouse: the folder clicked, turning to the front (-1 none) */
} g;

/* The wheel's places (filled at start-up from 0x08a5f3a8 into 0x08c85830): 30 angles,
 * the folder at index i standing at place 10 + i + turn. The front is a quarter turn
 * (place 10); the back half is closer together than the front. */
static const float k_place[30] = {
    -1.5f, -1.25f, -1.0f, -5.0f / 6, -4.0f / 6, -0.5f, -2.0f / 6, -1.0f / 6, 0.0f, 0.25f,
    0.5f, 0.75f, 1.0f, 7.0f / 6, 8.0f / 6, 1.5f, 10.0f / 6, 11.0f / 6, 2.0f, 2.25f,
    2.5f, 2.75f, 3.0f, 19.0f / 6, 20.0f / 6, 3.5f, 22.0f / 6, 23.0f / 6, 4.0f, 4.25f,
};
static float place(int i) { return k_place[i] * (float)M_PI; }

static const char *edit_string(int i)
{
    uint32_t p = gamedata_word(EDIT_STRINGS + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    const char *s = p ? gamedata_string(p) : NULL;
    return s ? s : "";
}

static const char *help_string(int i)
{
    uint32_t p = gamedata_word(HELP_STRINGS + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    const char *s = p ? gamedata_string(p) : NULL;
    return s ? s : "";
}

void replay_folders_relist(void)
{
    g.state = FS_LISTING;
    g.count = 0;
    savedata_replay_folders_start();
}

void replay_folders_open(bool saving, bool cancel_asks)
{
    memset(&g, 0, sizeof g);
    g.saving = saving;
    g.cancel_asks = cancel_asks;
    ease_start(&g.window, 0.0f, 1.0f, FADE_TIME);
    ease_start(&g.shown, 0.0f, 1.0f, FADE_TIME);
    g.mouse_goal = -1;
    replay_folders_relist();
    SDL_Log("[replay] %s", edit_string(0x5E));
}

int replay_folders_chosen(void) { return g.chosen; }
bool replay_folders_listing(void) { return g.state == FS_LISTING; }

static int by_number(const void *a, const void *b)
{
    return ((const Folder *)a)->number - ((const Folder *)b)->number;
}

/* FUN_08a5c2e0 (the list: the folders by number, then the first number not used) and
 * FUN_08a5cc10 (the turn that puts the chosen folder at the front). */
static void build(void)
{
    const ReplayFolder *f;
    int n = savedata_replay_folders(&f);
    bool used[REPLAY_FOLDERS] = {false};
    g.count = 0;
    for (int i = 0; i < n && g.count < REPLAY_FOLDERS; i++) {
        Folder *e = &g.list[g.count++];
        memset(e, 0, sizeof *e);
        e->number = f[i].number;
        e->mtime = f[i].mtime;
        used[f[i].number] = true;
    }
    qsort(g.list, (size_t)g.count, sizeof g.list[0], by_number);
    g.has_new = false;
    for (int i = 0; i < REPLAY_FOLDERS && g.count < REPLAY_FOLDERS; i++)
        if (!used[i]) {
            Folder *e = &g.list[g.count++];
            memset(e, 0, sizeof *e);
            e->number = i;
            e->is_new = true;
            g.has_new = true;
            break;
        }
    int current = savedata_replay_folder(), i;
    for (i = 0; i < g.count; i++)
        if (g.list[i].number == current && !g.list[i].is_new)
            break;
    g.turn = i < g.count ? (10 - i) % 10 : 0;
    for (i = 0; i < REPLAY_FOLDERS; i++) {
        float a = place(10 + i + g.turn);
        ease_start(&g.list[i].angle, a - 0.01f, a, SET_TIME);
    }
    ease_start(&g.shown, 0.0f, 1.0f, FADE_TIME);
    g.state = FS_CHOOSE;
}

static float wrap_pi(float a)
{
    if (a < -(float)M_PI || a > (float)M_PI) {
        a -= (float)(int)(a * 0.15915494f) * 2.0f * (float)M_PI;
        if (a < -(float)M_PI)
            a += 2.0f * (float)M_PI;
        else if (a > (float)M_PI)
            a -= 2.0f * (float)M_PI;
    }
    return a;
}

/* FUN_08a5e2c4's turn: every folder eases from where it is to its new place, the
 * short way round in the turn's direction. */
static void turn_to(int first_place, int dir)
{
    for (int i = 0; i < g.count; i++) {
        float from = wrap_pi(ease_value(&g.list[i].angle)), to = wrap_pi(place(first_place + i));
        if (dir == 1 && from < to)
            from += 2.0f * (float)M_PI;
        else if (dir == -1 && to < from)
            from -= 2.0f * (float)M_PI;
        ease_start(&g.list[i].angle, from, to, TURN_TIME);
    }
    g.turn = (g.turn + 10) % 10;
}

/* Left: the next folder comes to the front; held, it stops at the last one, a fresh
 * press (`wrap`) goes round to the first. Right the other way. */
static void step_left(bool wrap)
{
    if (g.count == 10 || (g.turn + g.count - 1) % 10 != 0) {
        int from = g.turn;
        g.turn--;
        sound_se(SE_CURSOR, 1.0f);
        turn_to(from + 9, 1);
    } else if (wrap && g.count > 1) {
        int from = g.turn;
        g.turn = from + g.count - 11;
        sound_se(SE_CURSOR, 1.0f);
        turn_to(from + g.count - 1, 1);
    }
}

static void step_right(bool wrap)
{
    if (g.count == 10 || g.turn != 0) {
        int from = g.turn;
        g.turn++;
        sound_se(SE_CURSOR, 1.0f);
        turn_to(from + 11, -1);
    } else if (wrap && g.count > 1) {
        int from = g.turn;
        g.turn = from - g.count + 11;
        sound_se(SE_CURSOR, 1.0f);
        turn_to(from - g.count + 21, -1);
    }
}

static int front_folder(void)
{
    return (10 - g.turn) % 10;
}

/* The port's mouse (docs/mod-features/mouse-menus.md): a click on the front folder is
 * circle; a click on another turns the wheel a step at a time (each turn's 0.1 s)
 * until it is at the front. Left brings the next folder (index + 1) forward. */
static void mouse_input(void)
{
    int hit;
    if (mouse_take(&g.list, &hit) && hit < g.count) {
        if (hit == front_folder())
            mouse_confirm();
        else
            g.mouse_goal = hit;
    }
    if (g.mouse_goal < 0)
        return;
    int front = front_folder();
    if (g.mouse_goal == front || g.mouse_goal >= g.count) {
        g.mouse_goal = -1;
        return;
    }
    if (g.list[0].angle.t < g.list[0].angle.time) /* still turning */
        return;
    if (g.mouse_goal > front)
        step_left(false);
    else
        step_right(false);
}

static int update_choose(void)
{
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        return g.cancel_asks ? REPLAY_FOLDERS_CANCEL : REPLAY_FOLDERS_BACK;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE) && g.count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        const Folder *f = &g.list[front_folder()];
        g.chosen = f->number; /* the wheel stays drawn under the messages */
        g.mouse_goal = -1;
        return f->is_new ? REPLAY_FOLDERS_CREATE : REPLAY_FOLDERS_PICKED;
    }
    if (pad_repeat(PSP_CTRL_LEFT)) {
        g.mouse_goal = -1;
        step_left(pad_pressed(PSP_CTRL_LEFT));
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        g.mouse_goal = -1;
        step_right(pad_pressed(PSP_CTRL_RIGHT));
    } else {
        mouse_input();
    }
    return REPLAY_FOLDERS_RUNNING;
}

int replay_folders_update(float dt)
{
    g.t += dt;
    ease_step(&g.window, dt);
    ease_step(&g.shown, dt);
    for (int i = 0; i < REPLAY_FOLDERS; i++)
        ease_step(&g.list[i].angle, dt);
    switch (g.state) {
    case FS_LISTING:
        if (!savedata_list_update())
            build();
        return REPLAY_FOLDERS_RUNNING;
    case FS_CHOOSE:
        return update_choose();
    default:
        return REPLAY_FOLDERS_BACK;
    }
}

/* ---- drawing ---- */

typedef struct FVertex {
    uint16_t u, v;
    float x, y, z;
} FVertex;

static void sprite(float x0, float y0, float x1, float y1, int u0, int v0, int u1, int v1)
{
    FVertex *v = sceGuGetMemory(2 * (int)sizeof *v);
    if (!v)
        return;
    v[0] = (FVertex){(uint16_t)u0, (uint16_t)v0, x0, y0, 0.0f};
    v[1] = (FVertex){(uint16_t)u1, (uint16_t)v1, x1, y1, 0.0f};
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, NULL, v);
}

/* A folder's place on screen (FUN_08a5c8d4): an ellipse 175 x 54 round (240, 112),
 * 0.6 of the size at the back to 1.0 at the front, depth for the draw order. */
typedef struct Placed {
    int index;
    float x, y, depth, scale;
} Placed;

static int by_depth(const void *a, const void *b)
{
    float da = ((const Placed *)a)->depth, db = ((const Placed *)b)->depth;
    return da < db ? -1 : da > db ? 1 : 0;
}

/* FUN_08a5ce5c: the folder, 122 x 59, centred. */
static void draw_folder(const Placed *p)
{
    float w = p->scale * 122.0f, h = p->scale * 59.0f;
    float x = p->x - w * 0.5f, y = p->y - h * 0.5f;
    sprite(x, y, x + w, y + h, 0, 0, 0x7A, 0x3B);
}

/* FUN_08a5d1f8: the shadow, leaning right on the floor (a strip of two triangles). */
static void draw_shadow(const Placed *p)
{
    float w = p->scale * 122.0f * 1.2f, h = p->scale * 53.0f * 0.8f;
    float x0 = p->x - w * 0.5f + p->scale * -32.0f, x1 = x0 + w;
    float y0 = p->y - h * 0.5f + (2.0f - p->scale) * 24.0f;
    FVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
    if (!v)
        return;
    v[0] = (FVertex){0, 0x43, x0, y0, 0.0f};
    v[1] = (FVertex){0x7A, 0x43, x1, y0, 0.0f};
    v[2] = (FVertex){0, 0x78, x0 + h / ((x0 * -4.124f) / 480.0f + 4.5f), y0 + h, 0.0f};
    v[3] = (FVertex){0x7A, 0x78, x1 + h / ((x1 * -4.124f) / 480.0f + 4.5f), y0 + h, 0.0f};
    sceGuDisable(GU_CULL_FACE);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_16BIT | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, NULL, v);
}

/* FUN_08a5d928: digits, '/' and ':' of rp_folder_font (7 x 10 cells 8 apart, drawn 8
 * x 10 scaled); the slash and colon advance 5, the others 8. */
static void draw_digits(float x, float y, float s, const char *text)
{
    for (const char *c = text; *c; c++) {
        float right = x + s * 8.0f;
        int cell;
        float advance;
        if (*c == ' ') {
            x = right;
            continue;
        }
        if (*c >= '0' && *c <= '9') {
            cell = *c - '0';
            advance = s * 8.0f;
        } else if (*c == '/' || *c == ':') {
            cell = *c == '/' ? 10 : 11;
            advance = s * 5.0f;
        } else {
            cell = 0;
            advance = 0.0f;
        }
        sprite(x, y, right, y + s * 10.0f, cell * 8 + 1, 1, cell * 8 + 8, 0xB);
        x += advance;
    }
}

/* FUN_08a5d4c8: "Folder :" and its number (dark, on the tab), or "New File" (black);
 * "Last Upd:", the date and the time in white for a folder there is. */
static void draw_labels(const Folder *f, const Placed *p, uint32_t alpha)
{
    float s = p->scale, x = p->x, y = p->y;
    char text[24];
    if (f->is_new) { /* FUN_08a5d3bc */
        sceGuColor(alpha << 24);
        float lx = x + s * -59.0f, ly = y + s * -27.0f;
        sprite(lx, ly, lx + s * 43.0f, ly + s * 12.0f, 0x34, 0x19, 0x5F, 0x25);
        return;
    }
    /* FUN_08a5d5b4 */
    sceGuColor(alpha << 24 | 0x404040u);
    float lx = x + s * -59.0f, ly = y + s * -27.0f;
    sprite(lx, ly, lx + s * 45.0f, ly + s * 12.0f, 0, 0xC, 0x2D, 0x18);
    SDL_snprintf(text, sizeof text, "%d", f->number + 1);
    draw_digits(lx + s * 45.0f, ly, s, text);
    /* FUN_08a5d724 */
    sceGuColor(alpha << 24 | 0xFFFFFFu);
    lx = x + s * -55.0f;
    ly = y + s * -12.0f;
    sprite(lx, ly, lx + s * 48.0f, ly + s * 12.0f, 0x31, 0xC, 0x61, 0x18);
    SDL_snprintf(text, sizeof text, "%04d/%02d/%02d", f->mtime.year % 10000, f->mtime.month % 100,
                 f->mtime.day % 100);
    draw_digits(x + s * -20.0f, y + s * 2.0f, s, text);
    SDL_snprintf(text, sizeof text, "%02d:%02d", f->mtime.hour % 100, f->mtime.minute % 100);
    draw_digits(x + s * 17.0f, y + s * 14.0f, s, text);
}

void replay_folders_draw(bool help)
{
    if (g.state == FS_CLOSED)
        return;
    float wa = ease_value(&g.window), la = ease_value(&g.shown);
    uint32_t a1 = (uint32_t)(wa * 255.0f), a2 = (uint32_t)(la * 255.0f);
    if (a1 > 255)
        a1 = 255;
    if (a2 > 255)
        a2 = 255;
    uint32_t alpha = a1 * a2 / 255u;
    Picture *folder = ui_part(PART_FOLDER), *font = ui_part(PART_FONT);
    if (g.state == FS_CHOOSE && folder && font && alpha > 0) {
        Placed placed[REPLAY_FOLDERS];
        for (int i = 0; i < g.count; i++) {
            float a = ease_value(&g.list[i].angle), c = cosf(a), s = sinf(a);
            placed[i] = (Placed){i, 240.0f + c * 175.0f, 136.0f + s * 54.0f - 24.0f, (s + 1.1f) * 108.0f,
                                 (s + 1.0f) * 0.39999998f * 0.5f + 0.6f};
        }
        qsort(placed, (size_t)g.count, sizeof placed[0], by_depth);
        sceGuEnable(GU_TEXTURE_2D);
        picture_set_blend(BLEND_ALPHA);
        /* FUN_08a5d114: every shadow first, palette 0 */
        picture_set_palette(folder, 0);
        picture_bind(folder);
        sceGuColor(alpha << 24 | 0xFFFFFFu);
        for (int i = 0; i < g.count; i++)
            draw_shadow(&placed[i]);
        sceGuEnable(GU_CULL_FACE);
        /* FUN_08a5cd2c: the folders back to front, each with its labels (the game
         * draws the labels after all the folders, depth-tested) */
        for (int i = 0; i < g.count; i++) {
            picture_set_palette(folder, 0);
            picture_bind(folder);
            sceGuColor(alpha << 24 | 0xFFFFFFu);
            draw_folder(&placed[i]);
            float fw = placed[i].scale * 122.0f, fh = placed[i].scale * 59.0f; /* port: mouse */
            mouse_target(&g.list, placed[i].index, (int)(placed[i].x - fw * 0.5f), (int)(placed[i].y - fh * 0.5f),
                         (int)fw, (int)fh);
            picture_bind(font);
            draw_labels(&g.list[placed[i].index], &placed[i], alpha);
        }
        /* FUN_08a5cf38: the front folder's outline (palette 1, pulsing) and a white
         * glow (palette 2, a quarter of the alpha) */
        int front = (10 - g.turn) % 10;
        for (int i = 0; i < g.count; i++) {
            if (placed[i].index != front)
                continue;
            float pulse = ui_breath_at(g.t);
            picture_set_palette(folder, 1);
            picture_bind(folder);
            sceGuColor((uint32_t)((float)alpha * pulse) << 24 | 0xFFFFFFu);
            draw_folder(&placed[i]);
            picture_set_palette(folder, 2);
            picture_bind(folder);
            sceGuColor((alpha >> 2) << 24 | 0xFFFFFFu);
            draw_folder(&placed[i]);
            picture_set_palette(folder, 0);
            break;
        }
        sceGuColor(0xFFFFFFFFu);
    }
    TextStyle ks = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(edit_string(GUIDE_STRING), ui_part(0xE0), &ks, GUIDE_X, GUIDE_Y, wa);
    if (!help)
        return;
    if (g.state == FS_LISTING)
        ui_help_draw(help_string(1));
    else
        ui_help_draw(edit_string(g.has_new ? HELP_PICK_OR_NEW : HELP_PICK));
}
