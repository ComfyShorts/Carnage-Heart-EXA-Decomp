/* See pad.h. The game's repeat timing comes from small tables indexed by how long a
 * direction has been held (it speeds up); the port uses one fixed delay and rate. */
#include "pad.h"

#include <stdbool.h>

#include "mouse.h"

#include "psp_imports.h"
#include "psp_shim.h"

#define REPEAT_DELAY 20 /* vertical blanks before the first repeat */
#define REPEAT_RATE 6   /* then one repeat every this many */

static uint32_t g_now, g_prev, g_repeat;
static uint8_t g_lx = 0x80, g_ly = 0x80; /* DAT_08cd2f6c / 6d: before the dead zone */
static int g_held_frames;
/* The d-pad chord (DAT_08cb78d4 / DAT_08cd2f88 / DAT_08cd2f7c, mask DAT_08cb78d8 =
 * 0xF0): directions pressed within 5 frames of each other come as one, so two keys
 * make a diagonal. */
static uint32_t g_chord_acc, g_chord_out;
static int g_chord_frames;
/* Network Play's NetPlayChildController (FUN_08974a74): see pad_set_released. */
static bool g_released;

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
    /* FUN_08b1ed50's chord: reported when the keys come up, or 5 frames on (then
     * again every 17 or so while they stay down) */
    if ((g_now & 0xF0) == 0) {
        g_chord_frames = 0;
        g_chord_out = g_chord_acc;
        g_chord_acc = 0;
    } else {
        g_chord_frames += frames;
        if (g_chord_frames < 5) {
            g_chord_acc |= g_now & 0xF0;
        } else {
            if (g_chord_frames > 0x10)
                g_chord_frames = 0;
            g_chord_out = g_chord_acc;
            g_chord_acc = 0;
        }
    }
    if (g_released) {
        g_now = g_prev = g_repeat = g_chord_out = 0;
        g_lx = g_ly = 0x80;
    }
}

void pad_set_released(bool released)
{
    g_released = released;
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

int pad_released(uint32_t mask)
{
    return (g_prev & ~g_now & mask) != 0;
}

int pad_repeat(uint32_t mask)
{
    return (g_repeat & mask) != 0;
}

int pad_trigger(uint32_t mask)
{
    return (g_now & ~g_prev & mask) != 0;
}

int pad_chord(uint32_t mask)
{
    return (g_chord_out & mask) != 0;
}

int pad_chord_dir(void)
{
    /* FUN_08a26ce8's table at 0x08C20B3C: [left / none / right][up / none / down] */
    static const int k_dir[3][3] = {{7, 6, 5}, {0, -1, 4}, {1, 2, 3}};
    int lr = (pad_chord(PSP_CTRL_LEFT) ? 0 : 1) + (pad_chord(PSP_CTRL_RIGHT) ? 1 : 0);
    int ud = (pad_chord(PSP_CTRL_UP) ? 0 : 1) + (pad_chord(PSP_CTRL_DOWN) ? 1 : 0);
    return k_dir[lr][ud];
}
