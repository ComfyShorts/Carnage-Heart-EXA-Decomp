/* The F1 settings overlay (src/overlay/) and the game's input, through the platform's
 * real event pump (src/platform/sdl_platform.c) in SDL's offscreen video driver:
 *   - F1 opens it, and while it's open neither keys nor the gamepad reach the game;
 *   - Escape closes it instead of quitting; with it closed, Escape quits as before;
 *   - the gamepad's START + SELECT opens and closes it, and the game never sees that
 *     START or SELECT; a lone START still reaches the game after a short wait;
 *   - F11 turns fullscreen on and saves settings.ini (CHEXA_SETTINGS, a temp file).
 *
 *   chexa-overlay-input-test [-v]
 *
 * Needs no game files. Skips (77) when built without Dear ImGui. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "controls.h"
#include "overlay.h"
#include "psp_imports.h"
#include "psp_shim.h"
#include "settings.h"
#include "controls.h"
#include "ge.h"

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

static void key(SDL_Scancode sc, SDL_Keycode k, bool down)
{
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    ev.key.scancode = sc;
    ev.key.key = k;
    ev.key.down = down;
    SDL_PushEvent(&ev);
}

/* START, then SELECT 30 ms later (as a person presses both), both held for a few
 * pumps, then let go; checks the game never sees either. */
static int g_combo_leaks;

static uint32_t buttons(void);

static void combo(SDL_Joystick *joy)
{
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START, true);
    SDL_UpdateJoysticks();
    psp_platform_pump();
    g_combo_leaks += (buttons() & (PSP_CTRL_START | PSP_CTRL_SELECT)) != 0;
    SDL_Delay(30);
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_BACK, true);
    SDL_UpdateJoysticks();
    for (int i = 0; i < 3; i++) {
        psp_platform_pump();
        psp_platform_present();
        g_combo_leaks += (buttons() & (PSP_CTRL_START | PSP_CTRL_SELECT)) != 0;
        SDL_Delay(20);
    }
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START, false);
    SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_BACK, false);
    SDL_UpdateJoysticks();
    psp_platform_pump();
    g_combo_leaks += (buttons() & (PSP_CTRL_START | PSP_CTRL_SELECT)) != 0;
    SDL_Delay(MENU_COMBO_TAP_MS + 20); /* nothing comes out late either */
    psp_platform_pump();
    g_combo_leaks += (buttons() & (PSP_CTRL_START | PSP_CTRL_SELECT)) != 0;
}

static uint32_t buttons(void)
{
    SceCtrlData d;
    sceCtrlPeekBufferPositive(&d, 1);
    return d.buttons;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    if (!overlay_available()) {
        printf("skip: built without Dear ImGui\n");
        return 77;
    }
    char path[512];
    snprintf(path, sizeof path, "%s/chexa-overlay-test-%d.ini", SDL_GetCurrentDirectory(), (int)SDL_GetTicksNS());
    remove(path);
    SDL_setenv_unsafe("CHEXA_SETTINGS", path, 1);
    char ctl_path[512];
    snprintf(ctl_path, sizeof ctl_path, "%s/chexa-overlay-test-%d-controls.ini", SDL_GetCurrentDirectory(),
             (int)SDL_GetTicksNS());
    remove(ctl_path);
    SDL_setenv_unsafe("CHEXA_CONTROLS", ctl_path, 1);
    SDL_setenv_unsafe("SDL_VIDEO_DRIVER", "offscreen", 1);
    settings_load();
    if (!psp_platform_init("overlay test", 1)) {
        printf("skip: no window (%s)\n", SDL_GetError());
        return 77;
    }
    psp_platform_overlay_start("", "", "", 1);
    sceCtrlSetSamplingMode(1);

    /* The keyboard reaches the game while the menu is closed. */
    key(SDL_SCANCODE_Z, SDLK_Z, true);
    CHECK(psp_platform_pump() && (buttons() & PSP_CTRL_CIRCLE), "menu closed: Z is circle (0x%X)", buttons());
    key(SDL_SCANCODE_Z, SDLK_Z, false);
    psp_platform_pump();

    /* F1 opens it; Z then reaches nobody but the menu. */
    key(SDL_SCANCODE_F1, SDLK_F1, true);
    key(SDL_SCANCODE_F1, SDLK_F1, false);
    psp_platform_pump();
    psp_platform_present();
    CHECK(overlay_is_open(), "F1 opens the menu");
    key(SDL_SCANCODE_Z, SDLK_Z, true);
    psp_platform_pump();
    psp_platform_present();
    CHECK(buttons() == 0, "menu open: Z doesn't reach the game (0x%X)", buttons());
    key(SDL_SCANCODE_Z, SDLK_Z, false);
    psp_platform_pump();
    CHECK(psp_display_paused(), "menu open: the game is paused (the default)");

    /* Rebinding on the Controls page: the next key becomes a new circle key. */
    overlay_open_page("controls");
    psp_platform_present();
    overlay_begin_rebind(CTL_CIRCLE, CTL_MAX_BINDS, false);
    key(SDL_SCANCODE_F11, SDLK_F11, true); /* the port's own: refused... */
    key(SDL_SCANCODE_F11, SDLK_F11, false);
    psp_platform_pump();
    psp_platform_present();
    key(SDL_SCANCODE_M, SDLK_M, true); /* ...F11 still toggles fullscreen; M is taken */
    key(SDL_SCANCODE_M, SDLK_M, false);
    psp_platform_pump();
    psp_platform_present();
    {
        const Controls *c = psp_controls();
        bool has_m = false;
        for (int k = 0; k < CTL_MAX_BINDS; k++)
            has_m |= c->keys[CTL_CIRCLE][k] == SDL_SCANCODE_M;
        CHECK(has_m && c->keys[CTL_CIRCLE][0] == SDL_SCANCODE_Z, "rebinding: M added to circle, Z kept");
    }
    if (g_settings.fullscreen) { /* the F11 above: back to a window */
        key(SDL_SCANCODE_F11, SDLK_F11, true);
        key(SDL_SCANCODE_F11, SDLK_F11, false);
        psp_platform_pump();
    }

    /* A gamepad: blocked while open, START + SELECT toggles the menu. */
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "chexa test pad";
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    SDL_Joystick *joy = id ? SDL_OpenJoystick(id) : NULL;
    CHECK(joy != NULL, "a virtual gamepad attached");
    if (joy) {
        psp_platform_pump(); /* SDL_EVENT_GAMEPAD_ADDED */
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(buttons() == 0, "menu open: the gamepad's east button doesn't reach the game (0x%X)", buttons());
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, false);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        /* Rebinding from the gamepad: pressing the left stick in becomes triangle's. */
        overlay_begin_rebind(CTL_TRIANGLE, 0, true);
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        psp_platform_present();
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_LEFT_STICK, false);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(psp_controls()->pad[CTL_TRIANGLE][0].kind == PAD_BUTTON &&
                  psp_controls()->pad[CTL_TRIANGLE][0].code == SDL_GAMEPAD_BUTTON_LEFT_STICK,
              "rebinding from the gamepad: left stick press is triangle");
        combo(joy);
        CHECK(!overlay_is_open(), "START + SELECT closes the menu");
        CHECK(buttons() == 0, "and the game saw neither START nor SELECT (0x%X)", buttons());
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(buttons() & PSP_CTRL_CIRCLE, "menu closed: the east button is circle again (0x%X)", buttons());
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, false);
        SDL_UpdateJoysticks();
        psp_platform_pump();

        /* START alone: held back for a moment, then the game's. */
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(!(buttons() & PSP_CTRL_START), "START alone: not at once (0x%X)", buttons());
        SDL_Delay(MENU_COMBO_WAIT_MS + 20);
        psp_platform_pump();
        CHECK((buttons() & PSP_CTRL_START) && !overlay_is_open(), "START alone reaches the game after %d ms (0x%X)",
              MENU_COMBO_WAIT_MS, buttons());
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_START, false);
        SDL_UpdateJoysticks();
        psp_platform_pump();

        combo(joy);
        CHECK(overlay_is_open(), "START + SELECT opens it again");
        CHECK(buttons() == 0, "and nothing is held for the game (0x%X)", buttons());
        /* The Guide button no longer does anything here. */
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_GUIDE, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        SDL_Delay(300); /* SDL holds back a Guide release under 250 ms */
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_GUIDE, false);
        SDL_UpdateJoysticks();
        SDL_Delay(10);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(overlay_is_open(), "Guide doesn't close it");
    }

    /* The new binding works for the game, and closing the menu saved controls.ini. */
    if (overlay_is_open())
        overlay_set_open(false);
    psp_platform_pump();
    CHECK(!psp_display_paused(), "menu closed: the game runs again");
    key(SDL_SCANCODE_M, SDLK_M, true);
    psp_platform_pump();
    CHECK(buttons() & PSP_CTRL_CIRCLE, "menu closed: M is circle now (0x%X)", buttons());
    key(SDL_SCANCODE_M, SDLK_M, false);
    psp_platform_pump();
    {
        size_t sz = 0;
        char *ctl = SDL_LoadFile(ctl_path, &sz);
        Controls back;
        controls_defaults(&back);
        char e[200];
        CHECK(ctl && controls_parse(&back, ctl, e, sizeof e) == 0 && back.keys[CTL_CIRCLE][2] == SDL_SCANCODE_M,
              "controls.ini written on close, with M for circle (%s)", ctl_path);
        SDL_free(ctl);
        remove(ctl_path);
    }

    /* "Pause the game while this menu is open" off: the game runs behind it. */
    g_settings.menu_pause = false;
    overlay_set_open(true);
    psp_platform_pump();
    CHECK(overlay_is_open() && !psp_display_paused(), "pause off: the menu is open and the game runs");
    g_settings.menu_pause = true;

    /* Escape: closes the menu, doesn't quit. */
    if (!overlay_is_open())
        overlay_set_open(true);
    key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE, true);
    bool running = psp_platform_pump();
    key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE, false);
    psp_platform_pump();
    CHECK(running && !overlay_is_open(), "Escape closes the menu and the game keeps running");

    /* F11: fullscreen, saved straight away while the menu is closed. */
    key(SDL_SCANCODE_F11, SDLK_F11, true);
    key(SDL_SCANCODE_F11, SDLK_F11, false);
    psp_platform_pump();
    CHECK(g_settings.fullscreen, "F11 turns fullscreen on");
    size_t size = 0;
    char *text = SDL_LoadFile(path, &size);
    CHECK(text && strstr(text, "fullscreen = yes"), "and settings.ini says so (%s)", path);
    Settings back;
    settings_defaults(&back);
    char err[200];
    CHECK(text && settings_parse(&back, text, err, sizeof err) == 0 && back.fullscreen,
          "the saved file reads back");
    SDL_free(text);

    /* With the menu closed, Escape quits as before. */
    key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE, true);
    CHECK(!psp_platform_pump(), "menu closed: Escape quits");

    CHECK(g_combo_leaks == 0, "the game never saw the combo's START or SELECT (%d leaks)", g_combo_leaks);
    if (joy) {
        SDL_CloseJoystick(joy);
        SDL_DetachVirtualJoystick(id);
    }
    psp_platform_shutdown();
    remove(path);
    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
