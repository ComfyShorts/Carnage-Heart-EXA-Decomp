/* See pad.h. The game's repeat timing comes from small tables indexed by how long a
 * direction has been held (it speeds up); the port uses one fixed delay and rate. */
#include "pad.h"

#include "mouse.h"

#include "psp_imports.h"
#include "psp_shim.h"

#define REPEAT_DELAY 20 /* vertical blanks before the first repeat */
#define REPEAT_RATE 6   /* then one repeat every this many */

static uint32_t g_now, g_prev, g_repeat;
static uint8_t g_lx = 0x80, g_ly = 0x80; /* DAT_08cd2f6c / 6d: before the dead zone */
static int g_held_frames;

void pad_update(int frames)
{
    SceCtrlData d;
    if (sceCtrlPeekBufferPositive(&d, 1) < 0)
        return;
    g_prev = g_now;
    /* The port's mouse: its presses (right click = cross, wheel = up / down, a taken
     * click = circle) last this one frame (mouse.c). */
    uint32_t mouse = mouse_frame();
    g_now = d.buttons | mouse;
    g_lx = d.lx;
    g_ly = d.ly;
    if (d.buttons & 0x20000) /* HOLD: the stick reads centred */
        g_lx = g_ly = 0x80;
    g_repeat = (g_now & ~g_prev) | mouse;
    if (g_now && g_now == g_prev) {
        int before = g_held_frames;
        g_held_frames += frames;
        if (g_held_frames >= REPEAT_DELAY &&
            (before < REPEAT_DELAY || (g_held_frames - REPEAT_DELAY) / REPEAT_RATE !=
                                          (before - REPEAT_DELAY) / REPEAT_RATE))
            g_repeat = g_now;
    } else {
        g_held_frames = 0;
    }
}

uint32_t pad_buttons(void)
{
    return g_now;
}

void pad_stick(uint8_t *lx, uint8_t *ly)
{
    *lx = g_lx;
    *ly = g_ly;
}

int pad_held(uint32_t mask)
{
    return (g_now & mask) != 0;
}

int pad_pressed(uint32_t mask)
{
    return (g_now & ~g_prev & mask) != 0;
}

int pad_repeat(uint32_t mask)
{
    return (g_repeat & mask) != 0;
}

int pad_trigger(uint32_t mask)
{
    return (g_now & ~g_prev & mask) != 0;
}
