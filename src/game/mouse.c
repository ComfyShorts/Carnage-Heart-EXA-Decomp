/* See mouse.h. */
#include "mouse.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "psp_imports.h"
#include "psp_shim.h"

#define MAX_TARGETS 512

typedef struct Target {
    const void *owner; /* NULL: a blocker */
    int index, x, y, w, h;
} Target;

/* Drawn this frame (cur) and last frame (last): the input of a frame sees what the
 * previous frame drew, which is what is on screen. */
static Target g_t[2][MAX_TARGETS];
static int g_n[2], g_cur;

static PspMouse g_prev;
static bool g_started;
static bool g_moved;                 /* the pointer moved this frame */
static const Target *g_hit;          /* under the pointer (last frame's list), or NULL */
static const Target *g_click;        /* where this frame's left click landed */
static bool g_confirm_next;          /* a click was taken: circle on the next frame */
static int g_wheel_pending;          /* notches not yet pressed */

void mouse_target(const void *owner, int index, int x, int y, int w, int h)
{
    if (g_n[g_cur] < MAX_TARGETS && w > 0 && h > 0)
        g_t[g_cur][g_n[g_cur]++] = (Target){owner, index, x, y, w, h};
}

void mouse_block(int x, int y, int w, int h)
{
    mouse_target(NULL, 0, x, y, w, h);
}

/* The topmost of last frame's targets under (x, y). */
static const Target *hit_test(int x, int y)
{
    int last = g_cur ^ 1;
    for (int i = g_n[last] - 1; i >= 0; i--) {
        const Target *t = &g_t[last][i];
        if (x >= t->x && y >= t->y && x < t->x + t->w && y < t->y + t->h)
            return t;
    }
    return NULL;
}

uint32_t mouse_frame(void)
{
    uint32_t press = 0;
    /* the targets the last frame drew become the ones to test */
    g_cur ^= 1;
    g_n[g_cur] = 0;
    PspMouse m;
    psp_mouse_read(&m);
    if (!g_started) {
        g_prev = m;
        g_started = true;
    }
    if (g_confirm_next) {
        press |= PSP_CTRL_CIRCLE;
        g_confirm_next = false;
    }
    g_moved = m.moves != g_prev.moves && m.inside;
    g_hit = m.seen && m.inside ? hit_test(m.x, m.y) : NULL;
    g_click = NULL;
    /* A click lands only on a registered item. (Clicking a screen with no items used to
     * press circle, but on a screen not mouse-aware yet, such as the chip grid, that
     * confirmed whatever the cursor was on: the owner's test, 2026-12-06.) */
    if (m.left != g_prev.left && m.inside && g_hit && g_hit->owner)
        g_click = g_hit;
    if (m.right != g_prev.right)
        press |= PSP_CTRL_CROSS;
    g_wheel_pending += m.wheel - g_prev.wheel;
    g_wheel_pending = SDL_clamp(g_wheel_pending, -8, 8);
    if (g_wheel_pending > 0) {
        press |= PSP_CTRL_UP;
        g_wheel_pending--;
    } else if (g_wheel_pending < 0) {
        press |= PSP_CTRL_DOWN;
        g_wheel_pending++;
    }
    g_prev = m;
    return press;
}

bool mouse_hover(const void *owner, int *index)
{
    if (!g_moved || !g_hit || g_hit->owner != owner || !owner)
        return false;
    *index = g_hit->index;
    return true;
}

bool mouse_click(const void *owner, int *index)
{
    if (!g_click || g_click->owner != owner || !owner)
        return false;
    *index = g_click->index;
    g_click = NULL;
    g_confirm_next = true;
    return true;
}

bool mouse_pos(int *x, int *y)
{
    if (!g_prev.seen)
        return false;
    *x = g_prev.x;
    *y = g_prev.y;
    return true;
}
