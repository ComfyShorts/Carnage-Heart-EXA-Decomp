/* See menu_title.h. Hand-written from CMenuTitleWnd:
 *   Initialize FUN_0895f348 (bands parts/bf/bf_ttl0-7.gim for colours 0-7; the text
 *     style FUN_08b15dc0(0, 8, 16, 16), white);
 *   Push FUN_0895ef54 (at most 6, 0x50 characters; the same text and colour as the
 *     top is not pushed again), Pop FUN_0895f104 (3 frames' wait), Clear FUN_0895f188;
 *   the update FUN_0895f74c: one change at a time, each a 0.1 s ease
 *     v = from + (to - from) * (1 + e^-4 - e^(-4 t / 0.1)):
 *     push of the first band: it drops from y -24 to 0;
 *     push onto others: the older bands move 14 right and 3 up (from where they were),
 *       then the new band drops from -24 to 0;
 *     pop: the top band rises from 0 to -24, goes, and the others move 14 left and 3
 *       down;
 *     same count, other titles: the bands are put in place at once;
 *   the draw FUN_089610ac: oldest first, the band at (x, y) and its text at
 *     (x + 0x36, y + 3); at rest band i of n is at x = (n - 1 - i) * 14 - 30,
 *     y = -(n - 1 - i) * 3.
 * The lesson guide's mark (+0x57C, set by FUN_0895ed24 from FUN_0895ea0c): while no
 * script window is up (+0x45D50), the circle button (+0x598, cm_btn_p) at the newest
 * band's (x + 0xDC, y + 0xD) and bf_u_arr0's U-turn at (x + 0xF0, y + 2 + bob), the
 * bob easing 10 -> 0 over 0.4 s again and again (+0x580 .. +0x590). */
#include "menu_title.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "key_guide.h"
#include "lesson_guide.h"
#include "picture.h"
#include "psp_shim.h"
#include "scene.h"
#include "ui.h"

#define TEXT_MAX 0x51
#define STEP_X 14
#define STEP_Y 3
#define DROP 24
#define BASE_X (-30)
#define EASE_TIME 0.1f

typedef enum {
    A_NONE,
    A_SHIFT_IN,  /* older bands make room for a push */
    A_DROP,      /* the new top band drops in */
    A_RISE,      /* the top band leaves */
    A_SHIFT_OUT, /* the others close up after a pop */
} Anim;

static struct {
    char text[MENU_TITLE_MAX][TEXT_MAX];
    int colour[MENU_TITLE_MAX];
    int count;
    Anim anim;
    float t;
    int wait;     /* the pop's 3 frames (+0x5A0) */
    bool waited;  /* ... already spent for the pop now due */
    uint32_t last_frame;
    bool frame_seen;
} g;

static Picture *g_band[8];
static bool g_band_failed[8];

static Picture *band(int colour)
{
    if (colour < 0 || colour >= 8 || g_band_failed[colour])
        return NULL;
    if (!g_band[colour]) {
        char path[32];
        SDL_snprintf(path, sizeof path, "parts/bf/bf_ttl%d.gim", colour);
        g_band[colour] = picture_load(path);
        if (!g_band[colour])
            g_band_failed[colour] = true;
    }
    return g_band[colour];
}

/* The game's eased value (CTimeValue with its exponential curve). */
static float ease(float from, float to, float t)
{
    if (t <= 0.0f)
        return from;
    if (t >= EASE_TIME)
        return to;
    float k = 1.0f + expf(-4.0f) - expf(-4.0f * t / EASE_TIME);
    return from + (to - from) * k;
}

static bool same(int i, const MenuTitle *m)
{
    return g.colour[i] == m->colour && strncmp(g.text[i], m->text ? m->text : "", TEXT_MAX - 1) == 0;
}

static void set(int i, const MenuTitle *m)
{
    SDL_strlcpy(g.text[i], m->text ? m->text : "", TEXT_MAX);
    g.colour[i] = m->colour;
}

static bool matches(const MenuTitle *titles, int n)
{
    if (n != g.count)
        return false;
    for (int i = 0; i < n; i++)
        if (!same(i, &titles[i]))
            return false;
    return true;
}

void menu_title_reset(void)
{
    g.count = 0;
    g.anim = A_NONE;
    g.t = 0.0f;
    g.wait = 0;
    g.waited = false;
}

/* One step of the update towards `titles`. */
static void step(const MenuTitle *titles, int n, float dt)
{
    if (g.anim != A_NONE) {
        g.t += dt;
        if (g.t < EASE_TIME)
            return;
        Anim done = g.anim;
        g.anim = A_NONE;
        g.t = 0.0f;
        if (done == A_SHIFT_IN) {
            g.anim = A_DROP;
            return;
        }
        if (done == A_RISE) {
            g.count--;
            if (g.count > 0)
                g.anim = A_SHIFT_OUT;
            return;
        }
        return;
    }
    if (g.wait > 0) {
        g.wait--;
        return;
    }
    if (matches(titles, n))
        return;
    if (n < g.count) {
        if (!g.waited) {
            g.waited = true;
            g.wait = 3;
            return;
        }
        g.waited = false;
        g.anim = A_RISE;
    } else if (n > g.count) {
        set(g.count, &titles[g.count]);
        g.count++;
        g.anim = g.count == 1 ? A_DROP : A_SHIFT_IN;
    } else {
        for (int i = 0; i < n; i++)
            set(i, &titles[i]);
    }
}

static void place(int i, int *x, int *y)
{
    int n = g.count, d = n - 1 - i, top = i == n - 1;
    *x = d * STEP_X + BASE_X;
    *y = -d * STEP_Y;
    switch (g.anim) {
    case A_SHIFT_IN:
        if (top) {
            *y = -DROP;
        } else {
            *x -= (int)ease(STEP_X, 0, g.t);
            *y += (int)ease(STEP_Y, 0, g.t);
        }
        break;
    case A_DROP:
        if (top)
            *y = -(int)ease(DROP, 0, g.t);
        break;
    case A_RISE:
        if (top)
            *y = (int)ease(DROP, 0, g.t) - DROP;
        break;
    case A_SHIFT_OUT:
        *x += (int)ease(STEP_X, 0, g.t);
        *y -= (int)ease(STEP_Y, 0, g.t);
        break;
    default:
        break;
    }
}

void menu_title_update(const MenuTitle *titles, int n, int frames)
{
    if (n > MENU_TITLE_MAX)
        n = MENU_TITLE_MAX;
    if (n < 0)
        n = 0;
    /* a stack with another root: the game cleared it (FUN_0895f188) and pushed again */
    if (g.count > 0 && (n == 0 || !same(0, &titles[0])) && g.anim != A_RISE)
        menu_title_reset();
    if (frames > 10)
        frames = 10;
    if (frames <= 0)
        step(titles, n, 0.0f);
    for (int f = 0; f < frames; f++)
        step(titles, n, 1.0f / 60.0f);
}

int menu_title_shown(int i, int *x, int *y, int *colour, const char **text)
{
    if (i < 0 || i >= g.count)
        return 0;
    int bx, by;
    place(i, &bx, &by);
    if (x)
        *x = bx;
    if (y)
        *y = by;
    if (colour)
        *colour = g.colour[i];
    if (text)
        *text = g.text[i];
    return 1;
}

static struct {
    uint32_t frame;
    int screen, arg;
    bool set;
} s_guide;

void menu_title_guide(int screen, int arg)
{
    s_guide.frame = psp_display_frame_count();
    s_guide.screen = screen;
    s_guide.arg = arg;
    s_guide.set = true;
}

#define PART_CM_BTN_P 0xE0 /* parts/bf/cm_btn_p */

void menu_title_draw(const MenuTitle *titles, int n)
{
    /* the update runs once a frame, however many times a screen draws the bands */
    uint32_t frame = psp_display_frame_count();
    int frames = 0;
    if (g.frame_seen && frame != g.last_frame)
        frames = (int)(frame - g.last_frame);
    else if (g.frame_seen)
        frames = -1; /* drawn again in the same frame: no step */
    g.frame_seen = true;
    g.last_frame = frame;
    if (frames >= 0)
        menu_title_update(titles, n, frames);
    TextStyle st = text_style(0, 8, 16, 16, 0, 0, 0xFFFFFFFF, 0);
    for (int i = 0; i < g.count; i++) {
        int x, y;
        place(i, &x, &y);
        ui_pic(band(g.colour[i]), x, y, 1.0f, false);
        ui_text(g.text[i], &st, x + 0x36, y + 3, 1.0f);
    }
    if (g.count > 0 && s_guide.set && s_guide.frame == frame && !scene_active() &&
        lesson_guide_back(s_guide.screen, s_guide.arg)) {
        int x, y;
        place(g.count - 1, &x, &y);
        key_guide_draw_key(KEY_CIRCLE, ui_part(PART_CM_BTN_P), x + 0xDC, y + 0xD, 1.0f);
        lesson_guide_arrow(true, x + 0xF0, y + 2 + lesson_guide_bob(10.0f, lesson_guide_time()), 1.0f);
    }
}
