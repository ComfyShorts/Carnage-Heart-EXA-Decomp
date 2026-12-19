/* SDL3 window and frame loop backing the PSP display, and the hooks for the port's
 * settings overlay (src/overlay/, F1): its events come first, it is drawn last, and
 * the display settings in g_settings (settings.h) are applied here. */
#include "psp_shim.h"
#include "ge.h"
#include "gpu.h"
#include "overlay.h"
#include "settings.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

static SDL_Window *g_window;
static char g_title[128];
static SDL_Renderer *g_renderer;
static SDL_Texture *g_screen;
static bool g_quit_requested; /* the overlay's Quit button */
/* --fast: vsync on for the run (see psp_platform_force_vsync). */
static bool g_force_vsync;
void psp_platform_force_vsync(void) { g_force_vsync = true; }
static bool g_focused = true;  /* the window has the keyboard (for "mute in the background") */
static int g_logical_w = PSP_SCREEN_W, g_logical_h = PSP_SCREEN_H; /* the aspect setting's shape */

static void apply_audio(void)
{
    psp_audio_set_levels(g_settings.volume, g_settings.music, g_settings.effects,
                         g_settings.mute || (g_settings.mute_in_background && !g_focused));
}

static SDL_ScaleMode filter_mode(void)
{
    switch (g_settings.filter) {
    case FILTER_SMOOTH:
        return SDL_SCALEMODE_LINEAR;
#if SDL_VERSION_ATLEAST(3, 4, 0)
    case FILTER_PIXELART:
        return SDL_SCALEMODE_PIXELART;
#endif
    default:
        return SDL_SCALEMODE_NEAREST;
    }
}

static bool g_force_software;

void psp_platform_force_software(bool on) { g_force_software = on; }

/* The live settings: fullscreen, filter, fit, aspect, vsync, the GE's picture options
 * and the audio levels. Called at start and whenever the overlay changes one. The
 * defaults are what the port always did. */
void psp_platform_apply_display(void)
{
    psp_ge_set_enhancements(g_settings.texture_filter, g_settings.trilinear, g_settings.dither);
    psp_ge_set_anisotropy(g_settings.anisotropy);
    /* With the GPU renderer the GPU draws the large picture (gpu.c), anti-aliasing
     * included; the software GE draws VRAM's at 1x only. */
    int res, aa;
    settings_scale(&g_settings, psp_gpu_active(), &res, &aa);
    psp_ge_set_render_scale(psp_gpu_active() ? 1 : res * aa);
    psp_gpu_set_scale(res, aa);
    psp_gpu_set_effects_resolution(g_settings.effects_resolution);
    psp_gpu_set_post(g_settings.brightness, g_settings.contrast, g_settings.gamma, g_settings.saturation,
                     g_settings.sharpen, g_settings.fxaa);
    apply_audio();
    if (!g_window || !g_renderer)
        return;
    SDL_SetWindowFullscreen(g_window, g_settings.fullscreen);
    SDL_RendererLogicalPresentation fit = g_settings.fit == FIT_INTEGER   ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
                                          : g_settings.fit == FIT_STRETCH ? SDL_LOGICAL_PRESENTATION_STRETCH
                                                                          : SDL_LOGICAL_PRESENTATION_LETTERBOX;
    /* The PSP's 480 x 272 (very nearly 16:9), or the shape picked in the settings: the
     * picture is stretched to it. */
    g_logical_h = PSP_SCREEN_H;
    g_logical_w = g_settings.aspect == ASPECT_16_9    ? (PSP_SCREEN_H * 16 + 4) / 9
                  : g_settings.aspect == ASPECT_16_10 ? (PSP_SCREEN_H * 16 + 5) / 10
                  : g_settings.aspect == ASPECT_4_3   ? (PSP_SCREEN_H * 4 + 1) / 3
                                                      : PSP_SCREEN_W;
    SDL_SetRenderLogicalPresentation(g_renderer, g_logical_w, g_logical_h, fit);
    bool vsync = g_settings.vsync || g_force_vsync;
    SDL_SetRenderVSync(g_renderer, vsync ? 1 : 0);
    if (g_screen)
        SDL_SetTextureScaleMode(g_screen, filter_mode());
    SDL_Log("[platform] display: %s, filter %s, fit %s, aspect %s, vsync %s; internal resolution %dx, "
            "anti-aliasing %dx; textures %s%s, anisotropic %dx, dithering %s; effects %s, scanlines %d%%",
            g_settings.fullscreen ? "fullscreen" : "window", settings_filter_name(g_settings.filter),
            settings_fit_name(g_settings.fit), settings_aspect_name(g_settings.aspect),
            vsync ? (g_settings.vsync ? "on" : "on (--fast)") : "off",
            res, aa,
            settings_texfilter_name(g_settings.texture_filter), g_settings.trilinear ? " + trilinear" : "",
            g_settings.anisotropy, g_settings.dither ? "as the PSP" : "off",
            !settings_post_active(&g_settings) ? "off" : psp_gpu_active() ? "on" : "on (GPU only: not shown)",
            g_settings.scanlines);
}

static void overlay_quit(void) { g_quit_requested = true; }

static bool g_menu_pause_off; /* --settings-menu: see psp_platform_menu_pause_off */
void psp_platform_menu_pause_off(void) { g_menu_pause_off = true; }

/* --window-shot: the whole window as shown (the overlay included), unlike --shot,
 * which saves the game's own frame buffer. */
#define MAX_WINDOW_SHOTS 16
static struct { uint32_t frame; char path[512]; bool done; } g_wshots[MAX_WINDOW_SHOTS];
static int g_wshot_count;

void psp_platform_window_shot_at(uint32_t frame, const char *path)
{
    if (g_wshot_count < MAX_WINDOW_SHOTS) {
        g_wshots[g_wshot_count].frame = frame;
        snprintf(g_wshots[g_wshot_count].path, sizeof g_wshots[0].path, "%s", path);
        g_wshot_count++;
    }
}

static void window_shots(void)
{
    uint32_t now = psp_display_frame_count();
    for (int i = 0; i < g_wshot_count; i++) {
        if (g_wshots[i].done || now < g_wshots[i].frame)
            continue;
        g_wshots[i].done = true;
        SDL_Surface *s = SDL_RenderReadPixels(g_renderer, NULL);
        if (s && SDL_SavePNG(s, g_wshots[i].path))
            SDL_Log("[platform] window (frame %u) saved to %s", (unsigned)now, g_wshots[i].path);
        else
            SDL_Log("[platform] can't save the window to %s: %s", g_wshots[i].path, SDL_GetError());
        SDL_DestroySurface(s);
    }
}

void psp_platform_overlay_start(const char *disc, const char *saves, const char *elf, int raster_threads)
{
    OverlayHost host = {0};
    host.apply_display = psp_platform_apply_display;
    host.quit = overlay_quit;
    host.disc_dir = disc;
    host.saves_dir = saves;
    host.elf_path = elf;
    host.raster_threads = raster_threads;
    host.renderer = g_renderer ? SDL_GetRendererName(g_renderer) : NULL;
    if (g_window && g_renderer)
        overlay_init(g_window, g_renderer, &host);
}

/* Port: --window-pos X Y (docs/mod-features/window-position.md): where the window's
 * top-left corner goes on the desktop, for example on another monitor. */
static bool g_win_pos_set;
static int g_win_x, g_win_y;

void psp_platform_set_window_pos(int x, int y)
{
    g_win_pos_set = true;
    g_win_x = x;
    g_win_y = y;
}

bool psp_platform_init(const char *title, int scale)
{
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        SDL_Log("[platform] SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    /* Gamepads: already connected ones arrive as SDL_EVENT_GAMEPAD_ADDED too. */
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        SDL_Log("[platform] no gamepad support: %s", SDL_GetError());
    snprintf(g_title, sizeof g_title, "%s", title);
    psp_help_init();
    psp_controls_log();
    if (scale < 1)
        scale = 1;
    /* The GPU renderer (settings.ini backend = gpu): the window's renderer is made on
     * its GPU device. If the GPU can't start, the usual renderer below. */
    if (g_settings.gpu && !g_force_software) {
        g_window = SDL_CreateWindow(title, PSP_SCREEN_W * scale, PSP_SCREEN_H * scale, SDL_WINDOW_RESIZABLE);
        if (g_window && !psp_gpu_init(g_window, &g_renderer)) {
            /* A new window, made as without the GPU renderer ("Present with" applies). */
            SDL_Log("[platform] the GPU renderer can't start: drawing with the CPU (software)");
            SDL_DestroyWindow(g_window);
            g_window = NULL;
            g_renderer = NULL;
        }
    } else if (g_settings.gpu) {
        SDL_Log("[platform] --software: drawing with the CPU this run (settings.ini picks the GPU)");
    }
    /* The settings' renderer (settings.ini, "Present with"); "" = SDL's choice. */
    if (!g_window && g_settings.renderer[0])
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, g_settings.renderer);
    if (!g_window &&
        !SDL_CreateWindowAndRenderer(title, PSP_SCREEN_W * scale, PSP_SCREEN_H * scale, SDL_WINDOW_RESIZABLE,
                                     &g_window, &g_renderer) &&
        g_settings.renderer[0]) {
        SDL_Log("[platform] renderer %s failed (%s): trying SDL's choice", g_settings.renderer, SDL_GetError());
        SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
        g_window = NULL;
        g_renderer = NULL;
    }
    if (!g_window && !SDL_CreateWindowAndRenderer(title, PSP_SCREEN_W * scale, PSP_SCREEN_H * scale,
                                                  SDL_WINDOW_RESIZABLE, &g_window, &g_renderer)) {
        SDL_Log("[platform] window creation failed: %s", SDL_GetError());
        SDL_Quit();
        return false;
    }
    if (g_win_pos_set && !SDL_SetWindowPosition(g_window, g_win_x, g_win_y))
        SDL_Log("[platform] --window-pos %d %d: %s", g_win_x, g_win_y, SDL_GetError());
    psp_ge_set_gpu(psp_gpu_active());
    psp_platform_apply_display();
    SDL_Log("[platform] SDL %d.%d.%d, video driver %s, renderer %s, window %dx%d",
            SDL_VERSIONNUM_MAJOR(SDL_GetVersion()), SDL_VERSIONNUM_MINOR(SDL_GetVersion()),
            SDL_VERSIONNUM_MICRO(SDL_GetVersion()), SDL_GetCurrentVideoDriver(),
            SDL_GetRendererName(g_renderer), PSP_SCREEN_W * scale, PSP_SCREEN_H * scale);
    return true;
}

/* ---- typing into the text keyboard (osk.c; docs/mod-features/keyboard-typing.md) ----
 * While the game's text keyboard is open (psp_text_input) and the settings menu is
 * closed, SDL's text input is on: typed characters go to the text queue (input.c), and
 * so do Backspace, Enter and Escape, as '\b', '\r' and 0x1B. Ctrl+V pastes. The arrow
 * keys still move the keyboard's cursor; other keys press no PSP button. */
static bool g_typing; /* text input is on (as last set here) */

static bool typing_update(void)
{
    bool want = psp_text_input_on() && !overlay_is_open() && g_window;
    if (want != g_typing) {
        g_typing = want;
        psp_ctrl_release_all(); /* no button stays held across the switch */
        SDL_Log("[platform] text input %s", want ? "on" : "off");
    }
    /* Started again each pump while wanted: the settings menu (Dear ImGui) stops SDL's
     * text input when it no longer needs it. While the settings menu is open it owns
     * SDL's text input (its text boxes start it), so it is left alone then: stopping it
     * every pump let the boxes take Backspace but no letters. */
    if (g_window && !overlay_is_open() && want != SDL_TextInputActive(g_window)) {
        if (want)
            SDL_StartTextInput(g_window);
        else
            SDL_StopTextInput(g_window);
    }
    return want;
}

/* One event while typing; true when it was used here. */
static bool typing_key(const SDL_Event *ev)
{
    if (ev->type == SDL_EVENT_TEXT_INPUT) {
        psp_text_push(ev->text.text);
        return true;
    }
    if (ev->type == SDL_EVENT_KEY_UP)
        return false; /* releases still reach the buttons */
    if (ev->type != SDL_EVENT_KEY_DOWN)
        return false;
    SDL_Keycode k = ev->key.key;
    if (k == SDLK_UP || k == SDLK_DOWN || k == SDLK_LEFT || k == SDLK_RIGHT)
        return false; /* move the keyboard's cursor as before */
    bool multi = psp_text_multiline_on();
    if (k == SDLK_BACKSPACE)
        psp_text_push("\b"); /* held: repeats */
    else if (multi && (k == SDLK_RETURN || k == SDLK_KP_ENTER) && (ev->key.mod & SDL_KMOD_CTRL))
        psp_text_push(ev->key.repeat ? "" : "\x04"); /* Ctrl+Enter: the note is done */
    else if (multi && (k == SDLK_RETURN || k == SDLK_KP_ENTER))
        psp_text_push("\r"); /* a new line: held, repeats */
    else if (multi && k == SDLK_DELETE)
        psp_text_push("\x7f");
    else if (multi && (k == SDLK_HOME || k == SDLK_END || k == SDLK_PAGEUP || k == SDLK_PAGEDOWN))
        psp_text_push(k == SDLK_HOME ? "\x01" : k == SDLK_END ? "\x05" : k == SDLK_PAGEUP ? "\x0b" : "\x0c");
    else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && !ev->key.repeat)
        psp_text_push("\r");
    else if (k == SDLK_ESCAPE && !ev->key.repeat)
        psp_text_push("\x1b");
    else if (k == SDLK_V && (ev->key.mod & SDL_KMOD_CTRL) && !ev->key.repeat) {
        char *clip = SDL_GetClipboardText();
        if (clip) {
            if (multi) { /* every line, breaks as '\n' ("\r\n" and "\r" too) */
                char *o = clip;
                for (const char *c = clip; *c; c++)
                    if (*c == '\r')
                        *o++ = '\n', c += c[1] == '\n';
                    else
                        *o++ = *c;
                *o = 0;
            } else { /* one line: stop at the first line break */
                clip[strcspn(clip, "\r\n")] = 0;
            }
            psp_text_push(clip);
        }
        SDL_free(clip);
    }
    return true;
}

/* ---- the mouse (docs/mod-features/mouse-menus.md) ----
 * The pointer goes to the game in PSP pixels: SDL turns the window's position into the
 * renderer's logical screen (g_logical_w x 272, letterboxed, maybe stretched by the
 * aspect setting), and x is scaled back to 480. The system pointer shows while the
 * mouse is used and hides after MOUSE_HIDE_MS without moving, or at once when a key or
 * the gamepad is pressed, so pad play looks as before. The settings menu gets the mouse
 * (and the pointer) while it is open. */
#define MOUSE_HIDE_MS 3000
static uint64_t g_mouse_moved_at;
static bool g_pointer_shown = true;

static void pointer_show(bool show)
{
    if (show == g_pointer_shown)
        return;
    g_pointer_shown = show;
    if (show)
        SDL_ShowCursor();
    else
        SDL_HideCursor();
}

static void mouse_event(SDL_Event *ev)
{
    if (!g_renderer)
        return;
    switch (ev->type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        SDL_ConvertEventToRenderCoordinates(g_renderer, ev);
        float fx = ev->type == SDL_EVENT_MOUSE_MOTION ? ev->motion.x : ev->button.x;
        float fy = ev->type == SDL_EVENT_MOUSE_MOTION ? ev->motion.y : ev->button.y;
        float px = fx * (float)PSP_SCREEN_W / (float)g_logical_w;
        int x = (int)SDL_floorf(px), y = (int)SDL_floorf(fy);
        bool inside = x >= 0 && y >= 0 && x < PSP_SCREEN_W && y < PSP_SCREEN_H;
        psp_mouse_move(SDL_clamp(x, 0, PSP_SCREEN_W - 1), SDL_clamp(y, 0, PSP_SCREEN_H - 1), inside);
        if (ev->type != SDL_EVENT_MOUSE_MOTION)
            psp_mouse_button(ev->button.button, ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        g_mouse_moved_at = SDL_GetTicks();
        pointer_show(true);
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        /* whole notches; a touchpad's small steps add up. A sideways wheel (or a
         * touchpad's sideways swipe) and Shift + wheel are left / right: Shift with
         * the wheel turned down goes right, as in most programs. */
        static float rest, rest_x;
        float flip = ev->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
        float dy = ev->wheel.y * flip, dx = ev->wheel.x * flip;
        if (SDL_GetModState() & SDL_KMOD_SHIFT) {
            dx += -dy;
            dy = 0.0f;
        }
        rest += dy;
        rest_x += dx;
        int n = (int)rest, nx = (int)rest_x;
        rest -= (float)n;
        rest_x -= (float)nx;
        if (n)
            psp_mouse_wheel(n);
        if (nx)
            psp_mouse_wheel_x(nx);
        g_mouse_moved_at = SDL_GetTicks();
        pointer_show(true);
        break;
    }
    default:
        break;
    }
}

bool psp_platform_pump(void)
{
    SDL_Event ev;
    if (g_quit_requested)
        return false;
    bool was_open = overlay_is_open();
    bool typing = typing_update();
    psp_ctrl_script_type_poll();
    psp_mouse_script_poll();
    if (overlay_is_open())
        pointer_show(true); /* the settings menu uses the pointer */
    else if (g_pointer_shown && SDL_GetTicks() - g_mouse_moved_at > MOUSE_HIDE_MS)
        pointer_show(false);
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
            g_focused = ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
            apply_audio();
        }
        /* The settings overlay first: F1, and everything while it's open. */
        if (overlay_event(&ev))
            continue;
        if (ev.type == SDL_EVENT_QUIT)
            return false;
        /* The text keyboard is open: keys type (see typing_key). */
        if (typing && typing_key(&ev))
            continue;
        if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE)
            return false;
        if ((ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) && !ev.key.repeat)
            psp_ctrl_key_event((int)ev.key.scancode, ev.type == SDL_EVENT_KEY_DOWN);
        if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
            pointer_show(false);
        mouse_event(&ev);
        if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            psp_ctrl_release_all(); /* no key stays held while another window has them */
        if (ev.type == SDL_EVENT_GAMEPAD_ADDED)
            psp_ctrl_pad_added(ev.gdevice.which);
        if (ev.type == SDL_EVENT_GAMEPAD_REMOVED)
            psp_ctrl_pad_removed(ev.gdevice.which);
    }
    /* The gamepads: START + SELECT together opens and closes the overlay (input.c
     * keeps that press from the game). */
    psp_ctrl_set_blocked(overlay_is_open());
    psp_ctrl_pads_poll();
    if (psp_ctrl_take_menu_combo())
        overlay_set_open(!overlay_is_open());
    /* While the overlay is open the game sees no buttons at all. */
    if (overlay_is_open() != was_open || overlay_is_open())
        psp_ctrl_release_all();
    psp_ctrl_set_blocked(overlay_is_open());
    /* "Pause the game while this menu is open": no vertical blanks, no sound. */
    bool pause = overlay_is_open() && g_settings.menu_pause && !g_menu_pause_off;
    if (pause != psp_display_paused()) {
        psp_display_set_paused(pause);
        psp_audio_set_paused(pause);
        SDL_Log("[platform] game %s", pause ? "paused (settings menu open)" : "running");
    }
    /* The keys for the buttons the screen's help text names, in the title bar. */
    char hint[256], title[400];
    if (psp_help_hint(hint, sizeof hint) && g_window) {
        if (hint[0])
            snprintf(title, sizeof title, "%s  -  %s", g_title, hint);
        else
            snprintf(title, sizeof title, "%s", g_title);
        SDL_SetWindowTitle(g_window, title);
        if (hint[0])
            SDL_Log("[input] this screen's help names: %s", hint);
    }
    return true;
}

/* Scanlines (settings menu, off by default): the lower half of each of the PSP's 272
 * rows darkened, drawn over the picture in the 480 x 272 logical screen, so they follow
 * the window's scale (one dark line per PSP row, whatever the internal resolution). */
static void draw_scanlines(void)
{
    static SDL_FRect rows[PSP_SCREEN_H];
    for (int y = 0; y < PSP_SCREEN_H; y++)
        rows[y] = (SDL_FRect){0, (float)y + 0.5f, (float)g_logical_w, 0.5f};
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, (Uint8)(g_settings.scanlines * 255 / 100));
    SDL_RenderFillRects(g_renderer, rows, PSP_SCREEN_H);
    SDL_SetRenderDrawBlendMode(g_renderer, SDL_BLENDMODE_NONE);
}

static bool g_gpu_logged;
static uint32_t g_frames_gpu, g_frames_soft; /* GPU renderer: frames shown from each */

void psp_platform_present(void)
{
    /* The frame buffer the game is displaying, or a dark placeholder with the screen
     * outline while the display is off. */
    static uint32_t *pixels;
    static int cap, tex_w, tex_h;
    int res, aa;
    settings_scale(&g_settings, false, &res, &aa);
    if (psp_gpu_active())
        res = aa = 1; /* the GPU draws the large picture; the software one is 1x */
    if (cap < PSP_SCREEN_W * PSP_SCREEN_H * res * res) {
        SDL_free(pixels);
        cap = PSP_SCREEN_W * PSP_SCREEN_H * res * res;
        pixels = SDL_malloc(sizeof *pixels * (size_t)cap);
        if (!pixels)
            cap = 0;
    }
    uint64_t t0 = PERF_BEGIN();
    SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
    SDL_RenderClear(g_renderer);
    int w = 0, h = 0;
    SDL_Texture *gpu_pic = NULL;
    uint32_t off;
    int bufw, psm;
    if (psp_gpu_active() && psp_display_buffer(&off, &bufw, &psm) &&
        (gpu_pic = psp_gpu_ge_shown(off, psm, bufw)) != NULL) {
        /* The GPU renderer drew this picture itself (everything in it was something
         * it can draw). */
        SDL_SetTextureScaleMode(gpu_pic, filter_mode());
        SDL_RenderTexture(g_renderer, gpu_pic, NULL, NULL);
        g_frames_gpu++;
        if (!g_gpu_logged) {
            g_gpu_logged = true;
            SDL_Log("[gpu] a frame drawn by the GPU is on screen");
        }
    } else if (psp_gpu_active() && pixels && psp_display_snapshot_hi(pixels, res, aa, &w, &h) &&
               (gpu_pic = psp_gpu_picture(pixels, w, h)) != NULL) {
        /* The software GE's picture, through the GPU's present shader. */
        SDL_SetTextureScaleMode(gpu_pic, filter_mode());
        SDL_SetTextureBlendMode(gpu_pic, SDL_BLENDMODE_NONE);
        SDL_RenderTexture(g_renderer, gpu_pic, NULL, NULL);
        g_frames_soft++;
    } else if (!psp_gpu_active() && pixels && psp_display_snapshot_hi(pixels, res, aa, &w, &h)) {
        if (g_screen && (w != tex_w || h != tex_h)) {
            SDL_DestroyTexture(g_screen);
            g_screen = NULL;
        }
        if (!g_screen) {
            /* The PSP's 480 x 272, or with the internal resolution that many times
             * larger; drawn into the same 480 x 272 logical screen. */
            g_screen = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            tex_w = w;
            tex_h = h;
            /* The PSP's display ignores the frame buffer's alpha (it holds the stencil),
             * so copy the picture without blending: correct, and the renderer's
             * cheapest path. */
            if (g_screen) {
                SDL_SetTextureScaleMode(g_screen, filter_mode());
                SDL_SetTextureBlendMode(g_screen, SDL_BLENDMODE_NONE);
            }
        }
        if (g_screen) {
            SDL_UpdateTexture(g_screen, NULL, pixels, w * 4);
            SDL_RenderTexture(g_renderer, g_screen, NULL, NULL);
        }
    } else {
        SDL_SetRenderDrawColor(g_renderer, 24, 32, 48, 255);
        SDL_FRect screen = {0, 0, (float)g_logical_w, (float)g_logical_h};
        SDL_RenderFillRect(g_renderer, &screen);
        SDL_SetRenderDrawColor(g_renderer, 90, 120, 170, 255);
        SDL_RenderRect(g_renderer, &screen);
    }
    if (g_settings.scanlines > 0)
        draw_scanlines();
    overlay_render(psp_display_frame_count());
    if (g_wshot_count)
        window_shots();
    uint64_t t1 = PERF_BEGIN();
    SDL_RenderPresent(g_renderer);
    if (t0)
        psp_perf_present(t1 - t0, psp_perf_now() - t1);
}

void psp_platform_shutdown(void)
{
    overlay_shutdown();
    psp_audio_shutdown();
    psp_ctrl_pads_close();
    if (g_screen)
        SDL_DestroyTexture(g_screen);
    g_screen = NULL;
    if (psp_gpu_active()) {
        SDL_Log("[gpu] frames shown: %u drawn by the GPU, %u from the software GE (what the GPU can't draw yet)",
                (unsigned)g_frames_gpu, (unsigned)g_frames_soft);
        uint32_t only, both, cb;
        psp_gpu_ge_stats(&only, &both, &cb);
        SDL_Log("[gpu] frames the CPU didn't draw (GPU only): %u, drawn by both: %u; pictures copied back to VRAM: %u",
                (unsigned)only, (unsigned)both, (unsigned)cb);
        psp_gpu_shutdown(); /* its renderer, then its device */
    }
    else
        SDL_DestroyRenderer(g_renderer);
    SDL_DestroyWindow(g_window);
    g_renderer = NULL;
    g_window = NULL;
    SDL_Quit();
}
