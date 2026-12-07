/* CDamageSettingWnd; see damage_wnd.h. */
#include "damage_wnd.h"
#include <string.h>
#include "font.h"
#include "mouse.h"
#include "pad.h"
#include "psp_shim.h"
#include "sound.h"
#include "ui.h"

#define WND_W 0xA2
#define WND_H 0x47
#define ROW_H 0xE

void damage_wnd_open(DamageWnd *w, int x, int y, const bool on[DAMAGE_ROWS])
{
    w->x = x;
    w->y = y;
    w->row = 0; /* FUN_088b55c4 */
    memcpy(w->on, on, sizeof w->on);
}

/* FUN_088b56a4: up / down move (a fresh press wraps), left / right switch the row,
 * circle keeps, cross drops; sound 9 when the cursor or a switch changes. */
int damage_wnd_update(DamageWnd *w)
{
    int old = w->row, hit;
    bool old_v = w->on[w->row];
    /* port: point at a row to move to it, click On / Off to set it */
    if (mouse_take(w->on, &hit) && hit < 2 * DAMAGE_ROWS) {
        w->row = hit / 2;
        w->on[w->row] = hit % 2 == 0;
    } else if ((mouse_click(&w->row, &hit) || mouse_hover(&w->row, &hit)) && hit < DAMAGE_ROWS)
        w->row = hit;
    else if (pad_repeat(PSP_CTRL_UP))
        w->row = w->row > 0 ? w->row - 1 : pad_trigger(PSP_CTRL_UP) ? DAMAGE_ROWS - 1 : 0;
    else if (pad_repeat(PSP_CTRL_DOWN))
        w->row = w->row < DAMAGE_ROWS - 1 ? w->row + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : DAMAGE_ROWS - 1;
    else if (pad_pressed(PSP_CTRL_LEFT) || pad_pressed(PSP_CTRL_RIGHT))
        w->on[w->row] = !w->on[w->row];
    if (old != w->row || old_v != w->on[old])
        sound_se(SE_CURSOR, 1.0f);
    if (pad_pressed(PSP_CTRL_CIRCLE))
        return 1;
    if (pad_pressed(PSP_CTRL_CROSS))
        return 0;
    return -1;
}

/* FUN_088b59cc: the frame (part 0x9B, 12 x 12 corners), the cursor box (8, 6 + 14 row,
 * 0x42 x 0xE, FUN_088b3d78), the labels (+0xC, +7 + 14 row; grey 0xFF404040, white
 * under the cursor), each switch's place lit (0x28 x 0xE at +0x4B for On, +0x76 for
 * Off, colour 0xFF98A88A), "On" at +0x53, "Off" at +0x7E (the lit one white). */
void damage_wnd_draw(const DamageWnd *w, const char *const labels[DAMAGE_ROWS], const char *on, const char *off)
{
    int x = w->x, y = w->y;
    ui_popup_frame(x, y, WND_W, WND_H);
    mouse_block(x, y, WND_W, WND_H);
    ui_fill(x + 8, y + 6 + ROW_H * w->row, 0x42, ROW_H, 0xFF3F3F3F); /* measured in PPSSPP */
    for (int d = 0; d < DAMAGE_ROWS; d++) {
        int ry = y + 7 + ROW_H * d;
        TextStyle lab = text_style(0, 6, 12, 12, 0, 4, d == w->row ? 0xFFFFFFFF : 0xFF404040, 0);
        ui_text(labels[d], &lab, x + 0xC, ry, 1.0f);
        ui_fill(x + (w->on[d] ? 0x4B : 0x76), ry - 1, 0x28, ROW_H, 0xFF98A88A);
        TextStyle ts_on = text_style(0, 6, 12, 12, 0, 4, w->on[d] ? 0xFFFFFFFF : 0xFF404040, 0);
        TextStyle ts_off = text_style(0, 6, 12, 12, 0, 4, w->on[d] ? 0xFF404040 : 0xFFFFFFFF, 0);
        ui_text(on, &ts_on, x + 0x53, ry, 1.0f);
        ui_text(off, &ts_off, x + 0x7E, ry, 1.0f);
        mouse_target(&w->row, d, x + 8, ry - 1, WND_W - 16, ROW_H); /* port: mouse */
        mouse_target(w->on, d * 2, x + 0x4B, ry - 1, 0x28, ROW_H);
        mouse_target(w->on, d * 2 + 1, x + 0x76, ry - 1, 0x28, ROW_H);
    }
}
