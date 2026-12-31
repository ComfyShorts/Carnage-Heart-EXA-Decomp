/* CNumListWnd; see num_wnd.h. */
#include "num_wnd.h"

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "mouse.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "sound.h"

#define OPEN_TIME (1.0f / 12.0f) /* DAT_08c13a10, DAT_08c13a14 */
#define BOX_Y 0xD
#define BOX_H 0x12
#define DIGIT_W 10
#define DIGIT_H 0xB
#define ARROW_W 0xB
#define UNIT_RECTS 0x0043CC60u /* 0x08c40c60: sd_tani0's places (x, y, w, h bytes) */
#define SND_NUMBER 0x10

static int digits_of(int v)
{
    int n = 1;
    for (v = v < 0 ? -v : v; v >= 10; v /= 10)
        n++;
    return n;
}

void num_wnd_open(NumWnd *w, int x, int y, int min_w, const char *label, int unit, int min, int max, int step,
                  int value)
{
    /* FUN_089e306c: the ends move in to whole steps from the starting value */
    value = SDL_clamp(value, min, max);
    *w = (NumWnd){.x = x, .y = y, .min_w = min_w, .label = label, .unit = unit, .step = step, .value = value};
    w->max = value + (max - value) / step * step;
    w->min = value - (value - min) / step * step;
    tween_start(&w->slide, 1.0f, 0.0f, OPEN_TIME); /* FUN_089e1624 */
    tween_start(&w->fade, 0.0f, 1.0f, OPEN_TIME);  /* FUN_089e1760 */
}

int num_wnd_move(const NumWnd *w, bool up, bool down, bool up_fresh, bool down_fresh)
{
    int v = w->value;
    if (up && !down) { /* FUN_089e33dc */
        v += w->step;
        if (v > w->max)
            v = up_fresh ? w->min : w->max;
    } else if (down && !up) { /* FUN_089e34b0 */
        v -= w->step;
        if (v < w->min)
            v = down_fresh ? w->max : w->min;
    }
    return v;
}

void num_wnd_step(NumWnd *w, float dt)
{
    tween_step(&w->slide, dt);
    tween_step(&w->fade, dt);
}

int num_wnd_update(NumWnd *w, float dt)
{
    num_wnd_step(w, dt);
    if (pad_pressed(PSP_CTRL_CIRCLE))
        return 1;
    if (pad_pressed(PSP_CTRL_CROSS))
        return 0;
    int v, hit;
    if (mouse_take(w, &hit)) /* port: a click on an arrow (0 up, 1 down) */
        v = num_wnd_move(w, hit == 0, hit == 1, true, true);
    else
        v = num_wnd_move(w, pad_repeat(PSP_CTRL_UP) != 0, pad_repeat(PSP_CTRL_DOWN) != 0,
                         pad_trigger(PSP_CTRL_UP) != 0, pad_trigger(PSP_CTRL_DOWN) != 0);
    if (v != w->value)
        sound_se(SND_NUMBER, 1.0f);
    w->value = v;
    return -1;
}

void num_wnd_layout(int min, int max, int min_w, int label_w, int unit_w, NumWndLayout *l)
{
    int n = SDL_max(digits_of(min), digits_of(max));
    l->box_w = n * DIGIT_W + 0xC + (min < 0 ? DIGIT_W : 0);
    l->label_x = 0x1C;
    l->box_x = label_w > 0 ? label_w + 0x20 : 0x1C;
    l->unit_x = l->box_x + l->box_w - 1;
    int need = l->unit_x + unit_w + 0x10;
    l->w = SDL_max(need, min_w);
    int right = l->w - need; /* a wider window: everything moves to its right */
    l->label_x += right;
    l->box_x += right;
    l->unit_x += right;
}

void num_wnd_draw(const NumWnd *w)
{
    TextStyle st = text_style(0, 6, 12, 12, 0, 4, ui_game_color(8, 0xFF), 0);
    uint32_t r = 0x0B0C0C1Cu; /* "s", without the game's table */
    if (gamedata_available())
        r = gamedata_word(UNIT_RECTS + 4u * (uint32_t)w->unit, 0);
    int uu = (int)(r & 0xFF), uv = (int)(r >> 8 & 0xFF), uw = (int)(r >> 16 & 0xFF), uh = (int)(r >> 24);
    NumWndLayout l;
    num_wnd_layout(w->min, w->max, w->min_w, w->label ? ui_text_width(w->label, &st) : 0, uw, &l);
    /* It comes in from its width to the right (FUN_0882a0a0), x in whole pixels. */
    int x = w->x + (int)SDL_floorf(tween_value(&w->slide) * (float)l.w + 0.5f), y = w->y;
    int bx = x + l.box_x, by = y + BOX_Y;
    draw_alpha_set(tween_value(&w->fade));
    ui_popup_frame(x, y, l.w, NUM_WND_H);
    mouse_block(x, y, l.w, NUM_WND_H); /* port: mouse */
    if (w->label)
        ui_text(w->label, &st, x + l.label_x, by + (BOX_H - st.height) / 2, 1.0f);
    Picture *box = ui_part(0x53), *num = ui_part(0x5C), *unit = ui_part(0x55);
    if (box) { /* sd_wind4: 4 | stretched | 4 (FUN_089e283c) */
        int mid = l.box_w - 8;
        picture_draw_ex(box, bx, by, 0, 4, BOX_H, 0, 0, 4, BOX_H, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        picture_draw_ex(box, bx + 4, by, 0, mid, BOX_H, 4, 0, SDL_min(mid, 0x23), BOX_H, BLEND_ALPHA, 0xFFFFFFFF, 0,
                        0, 0, 0);
        picture_draw_ex(box, bx + l.box_w - 4, by, 0, 4, BOX_H, 0x27, 0, 4, BOX_H, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0,
                        0);
    }
    if (num) { /* right-aligned in the ends' width, no leading zeros (FUN_089e2dac) */
        int n = digits_of(w->value), v = w->value < 0 ? -w->value : w->value;
        int dx = bx + l.box_w - 6 - DIGIT_W;
        for (int i = 0; i < n; i++, v /= 10, dx -= DIGIT_W)
            picture_draw_rect(num, dx, by + (BOX_H - DIGIT_H) / 2, 0, v % 10 * DIGIT_W, 0, DIGIT_W, DIGIT_H,
                              BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    }
    if (unit && uw > 0)
        picture_draw_rect(unit, x + l.unit_x, by + (BOX_H - uh) / 2, 0, uu, uv, uw, uh, BLEND_ALPHA, 0xFFFFFFFF, 0,
                          0);
    int ax = bx + (l.box_w - ARROW_W) / 2; /* FUN_089e1fac */
    if (w->value < w->max) {
        ui_pic(ui_part(0xA3), ax, by - 8, 1.0f, false);
        mouse_target(w, 0, ax - 4, by - 10, ARROW_W + 8, 10); /* port: mouse */
    }
    if (w->min < w->value) {
        ui_pic(ui_part(0xA4), ax, by + BOX_H, 1.0f, false);
        mouse_target(w, 1, ax - 4, by + BOX_H, ARROW_W + 8, 10);
    }
    draw_alpha_set(1.0f);
}

int num_wnd_off_map_start(int barricade, int seconds)
{
    return barricade ? 5 : seconds;
}
