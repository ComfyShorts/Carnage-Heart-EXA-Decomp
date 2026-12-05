/* The F1 settings overlay (src/overlay/) and the game's input, through the platform's
 * real event pump (src/platform/sdl_platform.c) in SDL's offscreen video driver:
 *   - F1 opens it, and while it's open neither keys nor the gamepad reach the game;
 *   - Escape closes it instead of quitting; with it closed, Escape quits as before;
 *   - the gamepad's Guide button opens and closes it;
 *   - F11 turns fullscreen on and saves settings.ini (CHEXA_SETTINGS, a temp file).
 *
 *   chexa-overlay-input-test [-v]
 *
 * Needs no game files. Skips (77) when built without Dear ImGui. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "overlay.h"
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
    SDL_setenv_unsafe("CHEXA_CONTROLS", "/nonexistent/controls.ini", 1);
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

    /* A gamepad: blocked while open, the Guide button toggles the menu. */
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
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_GUIDE, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        SDL_Delay(300); /* SDL holds back a Guide release under 250 ms */
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_GUIDE, false);
        SDL_UpdateJoysticks();
        SDL_Delay(10);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(!overlay_is_open(), "Guide closes the menu");
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(buttons() & PSP_CTRL_CIRCLE, "menu closed: the east button is circle again (0x%X)", buttons());
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_EAST, false);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_GUIDE, true);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        SDL_Delay(300); /* SDL holds back a Guide release under 250 ms */
        SDL_SetJoystickVirtualButton(joy, SDL_GAMEPAD_BUTTON_GUIDE, false);
        SDL_UpdateJoysticks();
        SDL_Delay(10);
        SDL_UpdateJoysticks();
        psp_platform_pump();
        CHECK(overlay_is_open(), "Guide opens it again");
        CHECK(buttons() == 0, "and nothing is held for the game (0x%X)", buttons());
    }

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

    if (joy) {
        SDL_CloseJoystick(joy);
        SDL_DetachVirtualJoystick(id);
    }
    psp_platform_shutdown();
    remove(path);
    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
