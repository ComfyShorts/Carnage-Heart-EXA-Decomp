/* See mouse.h. */
#include "mouse.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "psp_imports.h"
#include "psp_shim.h"

#define MAX_TARGETS 1024

typedef struct Target {
    const void *owner; /* NULL: a blocker */
    int index, x, y, w, h;
    bool takes_right;  /* a right press here is the item's, not cross */
    bool takes_wheel;  /* the wheel here is the item's, not up / down */
    bool captures;     /* a press here keeps the other items from hover until it comes up */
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
static int g_wheel_x_pending;        /* sideways notches not yet pressed */
static const void *g_wheel_owner;    /* the item that took this frame's notches */
static int g_wheel_taken;
/* Drags: the item the left button went down on, and the item it came up over */
static struct {
    const void *owner;
    int index;
    int x, y;   /* where it went down */
    bool moved; /* the pointer has moved a few pixels since */
    bool down;
    bool captures; /* it went down on a mouse_target_drag item */
    bool up_now;   /* it came up this frame */
} g_press;
static struct {
    const void *owner;
    int from, to;
    bool valid;
} g_drop;
static struct {
    const void *owner; /* the item a right press landed on, when it takes the right button */
    bool down;
} g_rpress;

void mouse_target_ex(const void *owner, int index, int x, int y, int w, int h, bool takes_right)
{
    if (g_n[g_cur] < MAX_TARGETS && w > 0 && h > 0)
        g_t[g_cur][g_n[g_cur]++] = (Target){owner, index, x, y, w, h, takes_right, false, false};
}

void mouse_target_drag(const void *owner, int index, int x, int y, int w, int h)
{
    if (g_n[g_cur] < MAX_TARGETS && w > 0 && h > 0)
        g_t[g_cur][g_n[g_cur]++] = (Target){owner, index, x, y, w, h, false, false, true};
}

void mouse_target_all(const void *owner, int index, int x, int y, int w, int h)
{
    if (g_n[g_cur] < MAX_TARGETS && w > 0 && h > 0)
        g_t[g_cur][g_n[g_cur]++] = (Target){owner, index, x, y, w, h, true, true, false};
}

int mouse_wheel(const void *owner)
{
    return owner && g_wheel_owner == owner ? g_wheel_taken : 0;
}

void mouse_target(const void *owner, int index, int x, int y, int w, int h)
{
    mouse_target_ex(owner, index, x, y, w, h, false);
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
    /* drags: the press's item, then the item under the pointer when it comes up */
    g_drop.valid = false;
    g_press.up_now = false;
    if (m.left != g_prev.left && m.inside) {
        g_press.down = true;
        g_press.owner = g_hit ? g_hit->owner : NULL;
        g_press.index = g_hit ? g_hit->index : 0;
        g_press.x = m.x;
        g_press.y = m.y;
        g_press.moved = false;
        g_press.captures = g_hit && g_hit->captures;
    }
    if (g_press.down && (SDL_abs(m.x - g_press.x) > 3 || SDL_abs(m.y - g_press.y) > 3))
        g_press.moved = true;
    /* (a click quicker than a frame goes down and comes up between two frames) */
    if (g_press.down && !m.left_held && (g_prev.left_held || m.left != g_prev.left)) {
        g_press.down = false;
        g_press.up_now = true;
        if (g_press.owner && g_hit && g_hit->owner == g_press.owner) {
            g_drop.owner = g_press.owner;
            g_drop.from = g_press.index;
            /* a pointer that didn't move lets go where it went down, even when what's
             * under it scrolled away meanwhile (the chip grid follows its cursor) */
            g_drop.to = g_press.moved ? g_hit->index : g_press.index;
            g_drop.valid = true;
        }
    }
    if (m.right != g_prev.right) {
        /* a right press on an item that takes it (the emblem's canvas) isn't cross */
        g_rpress.down = true;
        g_rpress.owner = m.inside && g_hit && g_hit->takes_right ? g_hit->owner : NULL;
        if (!g_rpress.owner)
            press |= PSP_CTRL_CROSS;
    }
    if (!m.right_held && m.right == g_prev.right)
        g_rpress.down = false;
    /* the wheel over an item that takes it is the item's, all the notches at once */
    g_wheel_owner = NULL;
    g_wheel_taken = 0;
    if (m.inside && g_hit && g_hit->takes_wheel && m.wheel != g_prev.wheel) {
        g_wheel_owner = g_hit->owner;
        g_wheel_taken = m.wheel - g_prev.wheel;
        g_prev.wheel = m.wheel;
    }
    g_wheel_pending += m.wheel - g_prev.wheel;
    g_wheel_pending = SDL_clamp(g_wheel_pending, -8, 8);
    if (g_wheel_pending > 0) {
        press |= PSP_CTRL_UP;
        g_wheel_pending--;
    } else if (g_wheel_pending < 0) {
        press |= PSP_CTRL_DOWN;
        g_wheel_pending++;
    }
    g_wheel_x_pending += m.wheel_x - g_prev.wheel_x;
    g_wheel_x_pending = SDL_clamp(g_wheel_x_pending, -8, 8);
    if (g_wheel_x_pending > 0) {
        press |= PSP_CTRL_RIGHT;
        g_wheel_x_pending--;
    } else if (g_wheel_x_pending < 0) {
        press |= PSP_CTRL_LEFT;
        g_wheel_x_pending++;
    }
    g_prev = m;
    return press;
}

bool mouse_hover(const void *owner, int *index)
{
    if (!g_moved || !g_hit || g_hit->owner != owner || !owner)
        return false;
    /* a drag that began on a mouse_target_drag item (turning a view) doesn't move the
     * cursors of the menus it passes over */
    if ((g_press.down || g_press.up_now) && g_press.captures && g_press.owner != owner)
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

bool mouse_take(const void *owner, int *index)
{
    if (!g_click || g_click->owner != owner || !owner)
        return false;
    *index = g_click->index;
    g_click = NULL;
    return true;
}

void mouse_confirm(void)
{
    g_confirm_next = true;
}

bool mouse_dragging(const void *owner, int *from)
{
    if (!g_press.down || g_press.owner != owner || !owner)
        return false;
    *from = g_press.index;
    return true;
}

bool mouse_release(const void *owner, int *from, int *to)
{
    if (!g_drop.valid || g_drop.owner != owner || !owner)
        return false;
    *from = g_drop.from;
    *to = g_drop.to;
    g_drop.valid = false;
    return true;
}

bool mouse_under(const void *owner, int *index)
{
    if (!g_hit || g_hit->owner != owner || !owner)
        return false;
    *index = g_hit->index;
    return true;
}

bool mouse_held(const void *owner, bool right, int *index)
{
    if (!owner || !g_hit || g_hit->owner != owner)
        return false;
    const PspMouse *m = &g_prev; /* this frame's */
    if (right ? !(g_rpress.down && g_rpress.owner == owner && m->right_held)
              : !(g_press.down && g_press.owner == owner && m->left_held))
        return false;
    *index = g_hit->index;
    return true;
}

bool mouse_drag_moved(void)
{
    return g_press.down && g_press.moved;
}

bool mouse_pos(int *x, int *y)
{
    if (!g_prev.seen)
        return false;
    *x = g_prev.x;
    *y = g_prev.y;
    return true;
}

bool mouse_middle_held(void)
{
    return g_started && g_prev.middle_held && g_prev.inside;
}
