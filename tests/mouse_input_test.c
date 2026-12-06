/* The port's mouse (docs/mod-features/mouse-menus.md), through the platform's real event
 * pump in SDL's offscreen video driver and the game side (src/game/mouse.c, pad.c):
 *   - the window's pixels become PSP pixels (a 2x window: (200, 100) is (100, 50));
 *   - hovering a registered item reports it; a left click on it reports it and becomes
 *     a circle press on the next frame (not the same one);
 *   - a click outside every item does nothing, also on a screen with no items;
 *   - a click taken without its circle (mouse_take) presses nothing, a quick click
 *     is also a release in place, and a drag from one item to another is reported
 *     (the chip grid's moves);
 *   - a right press on an item that takes the right button isn't cross, and
 *     mouse_held reports the held button;
 *   - an item made with mouse_target_all takes the wheel's notches (mouse_wheel);
 *   - a right click is cross; each wheel notch is one up or down press, a sideways
 *     notch or Shift + wheel one left or right press;
 *   - with the settings menu open the game sees no mouse.
 *
 *   chexa-mouse-input-test
 *
 * Needs no game files. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "mouse.h"
#include "overlay.h"
#include "pad.h"
#include "psp_imports.h"
#include "psp_shim.h"
#include "settings.h"

static int failures;

#define CHECK(cond, ...)                      \
    do {                                      \
        if (!(cond)) {                        \
            printf("FAIL  ");                 \
            failures++;                       \
        } else {                              \
            printf("ok    ");                 \
        }                                     \
        printf(__VA_ARGS__);                  \
        printf("\n");                         \
    } while (0)

static SDL_WindowID g_win;

static void motion(float x, float y)
{
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.windowID = g_win;
    ev.motion.x = x;
    ev.motion.y = y;
    SDL_PushEvent(&ev);
}

static void button(float x, float y, int b, bool down)
{
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    ev.button.windowID = g_win;
    ev.button.button = (Uint8)b;
    ev.button.down = down;
    ev.button.clicks = 1;
    ev.button.x = x;
    ev.button.y = y;
    SDL_PushEvent(&ev);
}

static void wheel_xy(float dx, float dy)
{
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = SDL_EVENT_MOUSE_WHEEL;
    ev.wheel.windowID = g_win;
    ev.wheel.x = dx;
    ev.wheel.y = dy;
    ev.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    SDL_PushEvent(&ev);
}

static void wheel(float dy)
{
    wheel_xy(0.0f, dy);
}

/* One game frame: the pump, then the pad (which runs mouse_frame), then a "draw" that
 * registers a column of three items at (100, 40 + 20 i), 80 x 18. */
static int g_owner;
static bool g_draw_items = true;

static void frame(void)
{
    psp_platform_pump();
    pad_update(1);
    if (g_draw_items)
        for (int i = 0; i < 3; i++)
            mouse_target(&g_owner, i, 100, 40 + 20 * i, 80, 18);
}

int main(void)
{
    char path[512];
    snprintf(path, sizeof path, "%s/chexa-mouse-test-%d.ini", SDL_GetCurrentDirectory(), (int)SDL_GetTicksNS());
    remove(path);
    SDL_setenv_unsafe("CHEXA_SETTINGS", path, 1);
    SDL_setenv_unsafe("SDL_VIDEO_DRIVER", "offscreen", 1);
    settings_load();
    g_settings.gpu = false;
    if (!psp_platform_init("mouse test", 2)) {
        printf("skip: no window (%s)\n", SDL_GetError());
        return 77;
    }
    psp_platform_overlay_start("", "", "", 1);
    sceCtrlSetSamplingMode(1);
    {
        int n = 0;
        SDL_Window **all = SDL_GetWindows(&n);
        g_win = all && n ? SDL_GetWindowID(all[0]) : 0;
        SDL_free(all);
    }
    frame();
    frame(); /* the items are on "screen" (last frame's list) */

    /* Window (2x) to PSP pixels */
    motion(200.0f, 100.0f);
    frame();
    PspMouse m;
    psp_mouse_read(&m);
    CHECK(m.seen && m.inside && m.x == 100 && m.y == 50, "window (200, 100) is PSP (100, 50) in a 2x window (%d, %d)",
          m.x, m.y);
    int idx = -1;
    motion(240.0f, 130.0f); /* PSP (120, 65): item 1 (y 60..77) */
    psp_platform_pump();
    pad_update(1);
    CHECK(mouse_hover(&g_owner, &idx) && idx == 1, "hover over the second item reports item 1 (%d)", idx);
    for (int i = 0; i < 3; i++)
        mouse_target(&g_owner, i, 100, 40 + 20 * i, 80, 18);
    psp_platform_pump();
    pad_update(1);
    CHECK(!mouse_hover(&g_owner, &idx), "no hover when the pointer stays still");
    for (int i = 0; i < 3; i++)
        mouse_target(&g_owner, i, 100, 40 + 20 * i, 80, 18);

    /* Left click on item 2 (PSP (150, 85), window (300, 170)) */
    button(300.0f, 170.0f, SDL_BUTTON_LEFT, true);
    button(300.0f, 170.0f, SDL_BUTTON_LEFT, false);
    psp_platform_pump();
    pad_update(1);
    idx = -1;
    bool clicked = mouse_click(&g_owner, &idx);
    CHECK(clicked && idx == 2, "a left click on the third item reports item 2 (%d)", idx);
    CHECK(!pad_pressed(PSP_CTRL_CIRCLE), "no circle on the click's own frame");
    for (int i = 0; i < 3; i++)
        mouse_target(&g_owner, i, 100, 40 + 20 * i, 80, 18);
    frame();
    CHECK(pad_pressed(PSP_CTRL_CIRCLE), "circle on the next frame");
    frame();
    CHECK(!pad_held(PSP_CTRL_CIRCLE), "and only for that frame");

    /* A click outside every item: nothing */
    button(20.0f, 20.0f, SDL_BUTTON_LEFT, true);
    button(20.0f, 20.0f, SDL_BUTTON_LEFT, false);
    frame();
    CHECK(!mouse_click(&g_owner, &idx), "a click outside the items reports nothing");
    frame();
    CHECK(!pad_held(PSP_CTRL_CIRCLE), "and presses nothing");

    /* A screen with no items: click = circle at once */
    g_draw_items = false;
    frame();
    frame();
    button(20.0f, 20.0f, SDL_BUTTON_LEFT, true);
    button(20.0f, 20.0f, SDL_BUTTON_LEFT, false);
    frame();
    CHECK(!pad_held(PSP_CTRL_CIRCLE), "no items on screen: a left click does nothing");
    frame();
    CHECK(!pad_held(PSP_CTRL_CIRCLE), "not on the next frame either");
    frame();
    g_draw_items = true;

    /* mouse_take: the click without its circle; a quick click is a release in place */
    frame();
    button(300.0f, 130.0f, SDL_BUTTON_LEFT, true); /* PSP (150, 65): item 1 */
    button(300.0f, 130.0f, SDL_BUTTON_LEFT, false);
    psp_platform_pump();
    pad_update(1);
    int from = -1, to = -1;
    idx = -1;
    CHECK(mouse_take(&g_owner, &idx) && idx == 1, "mouse_take reports item 1 (%d)", idx);
    CHECK(mouse_release(&g_owner, &from, &to) && from == 1 && to == 1,
          "a click within a frame is a release in place (%d -> %d)", from, to);
    for (int i = 0; i < 3; i++)
        mouse_target(&g_owner, i, 100, 40 + 20 * i, 80, 18);
    frame();
    CHECK(!pad_held(PSP_CTRL_CIRCLE), "a taken click presses no circle");

    /* A drag from item 0 to item 2 */
    button(300.0f, 90.0f, SDL_BUTTON_LEFT, true); /* PSP (150, 45) */
    frame();
    CHECK(mouse_take(&g_owner, &idx) && idx == 0, "the drag's press is on item 0 (%d)", idx);
    motion(300.0f, 170.0f);
    frame();
    CHECK(mouse_dragging(&g_owner, &from) && from == 0, "dragging from item 0 (%d)", from);
    CHECK(!mouse_release(&g_owner, &from, &to), "no release while the button is held");
    button(300.0f, 170.0f, SDL_BUTTON_LEFT, false);
    frame();
    from = to = -1;
    CHECK(mouse_release(&g_owner, &from, &to) && from == 0 && to == 2, "let go over item 2: dropped 0 -> 2 (%d -> %d)",
          from, to);
    frame();
    CHECK(!pad_held(PSP_CTRL_CIRCLE), "a drag presses nothing");

    /* An item that takes the right button: a right press there isn't cross, and
     * mouse_held follows the pointer while the button is down */
    static int canvas;
    frame();
    mouse_target_ex(&canvas, 0, 200, 100, 50, 50, true);
    frame();
    mouse_target_ex(&canvas, 0, 200, 100, 50, 50, true);
    button(440.0f, 240.0f, SDL_BUTTON_RIGHT, true); /* PSP (220, 120) */
    psp_platform_pump();
    pad_update(1);
    mouse_target_ex(&canvas, 0, 200, 100, 50, 50, true);
    CHECK(!pad_pressed(PSP_CTRL_CROSS), "a right press on an item that takes it is not cross");
    CHECK(mouse_held(&canvas, true, &idx), "and the right button is held on it");
    CHECK(!mouse_held(&canvas, false, &idx), "(the left one isn't)");
    button(440.0f, 240.0f, SDL_BUTTON_RIGHT, false);
    psp_platform_pump();
    pad_update(1);
    CHECK(!mouse_held(&canvas, true, &idx), "let go: not held");
    frame();

    /* Right click = cross */
    button(20.0f, 20.0f, SDL_BUTTON_RIGHT, true);
    button(20.0f, 20.0f, SDL_BUTTON_RIGHT, false);
    frame();
    CHECK(pad_pressed(PSP_CTRL_CROSS), "a right click is cross");
    frame();
    CHECK(!pad_held(PSP_CTRL_CROSS), "for one frame");

    /* Wheel: two notches down = down on two frames */
    wheel(-2.0f);
    frame();
    bool d1 = pad_repeat(PSP_CTRL_DOWN) != 0;
    frame();
    bool d2 = pad_repeat(PSP_CTRL_DOWN) != 0;
    frame();
    bool d3 = pad_repeat(PSP_CTRL_DOWN) != 0;
    CHECK(d1 && d2 && !d3, "two wheel notches down: down on two frames, then none (%d %d %d)", d1, d2, d3);
    wheel(1.0f);
    frame();
    CHECK(pad_repeat(PSP_CTRL_UP), "a notch up: up");
    frame();
    wheel_xy(1.0f, 0.0f);
    frame();
    CHECK(pad_repeat(PSP_CTRL_RIGHT) && !pad_repeat(PSP_CTRL_UP | PSP_CTRL_DOWN), "a sideways notch right: right");
    frame();
    SDL_SetModState(SDL_KMOD_LSHIFT);
    wheel(-1.0f);
    frame();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK(pad_repeat(PSP_CTRL_RIGHT) && !pad_repeat(PSP_CTRL_DOWN), "Shift + a notch down: right");
    frame();
    SDL_SetModState(SDL_KMOD_LSHIFT);
    wheel(1.0f);
    frame();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK(pad_repeat(PSP_CTRL_LEFT) && !pad_repeat(PSP_CTRL_UP), "Shift + a notch up: left");
    frame();

    /* An item that takes the wheel (Snapshot's picture): the notches are its own */
    static int view;
    motion(100.0f, 100.0f);
    mouse_target_all(&view, 0, 0, 0, 480, 272);
    frame();
    mouse_target_all(&view, 0, 0, 0, 480, 272);
    wheel(2.0f);
    frame();
    CHECK(mouse_wheel(&view) == 2 && !pad_repeat(PSP_CTRL_UP), "the wheel over a view that takes it: 2 notches, no up (%d)",
          mouse_wheel(&view));
    CHECK(mouse_wheel(&canvas) == 0, "(no other item gets them)");
    frame();
    CHECK(!pad_repeat(PSP_CTRL_UP) && mouse_wheel(&view) == 0, "and nothing left over on the next frame");
    frame();

    /* The settings menu open: no mouse for the game */
    if (overlay_available()) {
        overlay_set_open(true);
        frame();
        button(20.0f, 20.0f, SDL_BUTTON_RIGHT, true);
        button(20.0f, 20.0f, SDL_BUTTON_RIGHT, false);
        frame();
        psp_platform_present();
        CHECK(!pad_held(PSP_CTRL_CROSS), "settings menu open: a right click doesn't reach the game");
        overlay_set_open(false);
        frame();
    }

    psp_platform_shutdown();
    remove(path);
    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
