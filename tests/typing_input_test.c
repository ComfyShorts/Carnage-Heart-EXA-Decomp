/* Typing on the PC keyboard into the text keyboard (docs/mod-features/keyboard-typing.md),
 * through the platform's real event pump (src/platform/sdl_platform.c) in SDL's offscreen
 * video driver:
 *   - with the text keyboard closed, Z is circle and Escape quits (as before);
 *   - with it open (psp_text_input), SDL's text input is on, typed text reaches the text
 *     queue and not the PSP buttons, Backspace / Enter / Escape are queued as '\b',
 *     '\r' and 0x1B (Escape doesn't quit), and the arrow keys still move the cursor;
 *   - the settings menu (F1) takes the keyboard while it's open, and typing comes back
 *     when it closes;
 *   - --type's text ("\b", "\r", "\e" written out) arrives on its frame.
 *
 *   chexa-typing-input-test
 *
 * Needs no game files. */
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

static void tap(SDL_Scancode sc, SDL_Keycode k)
{
    key(sc, k, true);
    key(sc, k, false);
}

static void text(const char *s)
{
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = SDL_EVENT_TEXT_INPUT;
    ev.text.text = s; /* static strings only: SDL keeps the pointer */
    SDL_PushEvent(&ev);
}

static uint32_t buttons(void)
{
    SceCtrlData d;
    sceCtrlPeekBufferPositive(&d, 1);
    return d.buttons;
}

/* Everything queued, as a string (control bytes kept). */
static const char *taken(void)
{
    static char buf[300];
    int n = psp_text_take(buf, (int)sizeof buf - 1);
    buf[n < 0 ? 0 : n] = 0;
    return buf;
}

int main(void)
{
    char path[512];
    snprintf(path, sizeof path, "%s/chexa-typing-test-%d.ini", SDL_GetCurrentDirectory(), (int)SDL_GetTicksNS());
    remove(path);
    SDL_setenv_unsafe("CHEXA_SETTINGS", path, 1);
    SDL_setenv_unsafe("SDL_VIDEO_DRIVER", "offscreen", 1);
    settings_load();
    g_settings.gpu = false;
    if (!psp_platform_init("typing test", 1)) {
        printf("skip: no window (%s)\n", SDL_GetError());
        return 77;
    }
    psp_platform_overlay_start("", "", "", 1);
    sceCtrlSetSamplingMode(1);

    /* Closed: the keys are the PSP's buttons. */
    key(SDL_SCANCODE_Z, SDLK_Z, true);
    CHECK(psp_platform_pump() && (buttons() & PSP_CTRL_CIRCLE), "keyboard closed: Z is circle (0x%X)", buttons());
    key(SDL_SCANCODE_Z, SDLK_Z, false);
    psp_platform_pump();
    CHECK(!psp_text_input_on(), "typing is off at start");

    /* Open: typing. */
    psp_text_input(true);
    psp_platform_pump();
    SDL_Window *win = SDL_GetKeyboardFocus();
    if (!win) {
        int n = 0;
        SDL_Window **all = SDL_GetWindows(&n);
        win = all && n ? all[0] : NULL;
        SDL_free(all);
    }
    CHECK(win && SDL_TextInputActive(win), "keyboard open: SDL's text input is on");
    key(SDL_SCANCODE_Z, SDLK_Z, true);
    text("Tank z");
    bool running = psp_platform_pump();
    CHECK(running && buttons() == 0, "keyboard open: Z presses no button (0x%X)", buttons());
    CHECK(!strcmp(taken(), "Tank z"), "typed text reaches the queue");
    key(SDL_SCANCODE_Z, SDLK_Z, false);
    psp_platform_pump();

    key(SDL_SCANCODE_DOWN, SDLK_DOWN, true);
    psp_platform_pump();
    CHECK(buttons() & PSP_CTRL_DOWN, "keyboard open: Down still moves the cursor (0x%X)", buttons());
    key(SDL_SCANCODE_DOWN, SDLK_DOWN, false);
    psp_platform_pump();
    CHECK(buttons() == 0, "and lets go (0x%X)", buttons());

    tap(SDL_SCANCODE_BACKSPACE, SDLK_BACKSPACE);
    tap(SDL_SCANCODE_RETURN, SDLK_RETURN);
    tap(SDL_SCANCODE_KP_ENTER, SDLK_KP_ENTER);
    tap(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE);
    running = psp_platform_pump();
    CHECK(running, "keyboard open: Escape doesn't quit");
    CHECK(!strcmp(taken(), "\b\r\r\x1b"), "Backspace, Enter, keypad Enter, Escape queued as \\b \\r \\r 0x1B");
    CHECK(buttons() == 0, "and they press no button (0x%X)", buttons());

    /* The settings menu takes the keyboard while it's open. */
    if (overlay_available()) {
        tap(SDL_SCANCODE_F1, SDLK_F1);
        psp_platform_pump();
        psp_platform_present();
        CHECK(overlay_is_open(), "F1 still opens the settings menu while typing");
        text("menu");
        tap(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE); /* closes the menu */
        running = psp_platform_pump();
        psp_platform_present();
        CHECK(running && !overlay_is_open(), "Escape closes the menu, doesn't quit");
        CHECK(!strcmp(taken(), ""), "nothing typed into the menu reached the game's keyboard");
        psp_platform_pump();
        CHECK(win && SDL_TextInputActive(win), "typing is on again after the menu");
    } else {
        printf("skip  settings menu checks (built without Dear ImGui)\n");
    }

    /* --type */
    psp_ctrl_script_type(0, "ab\\bc\\r\\e");
    psp_platform_pump();
    CHECK(!strcmp(taken(), "ab\bc\r\x1b"), "--type's text arrives with \\b \\r \\e turned into keys");

    /* Closed again: the old behaviour. */
    psp_text_input(false);
    psp_platform_pump();
    CHECK(win && !SDL_TextInputActive(win), "keyboard closed: SDL's text input is off");
    key(SDL_SCANCODE_Z, SDLK_Z, true);
    psp_platform_pump();
    CHECK(buttons() & PSP_CTRL_CIRCLE, "keyboard closed: Z is circle again (0x%X)", buttons());
    key(SDL_SCANCODE_Z, SDLK_Z, false);
    psp_platform_pump();
    key(SDL_SCANCODE_ESCAPE, SDLK_ESCAPE, true);
    CHECK(!psp_platform_pump(), "keyboard closed: Escape quits");

    psp_platform_shutdown();
    remove(path);
    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
