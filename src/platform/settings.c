/* The PC port's settings file (settings.h). Hand-written, in the same plain INI style
 * as controls.ini (controls.c). */
#include "settings.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "portable.h"

Settings g_settings;

static const char *const k_filters[FILTER_COUNT] = {"sharp", "smooth", "pixelart"};
static const char *const k_fits[FIT_COUNT] = {"keep_shape", "integer", "stretch"};
static const char *const k_aspects[ASPECT_COUNT] = {"psp", "16:9", "16:10", "4:3"};
static const char *const k_texfilters[TEXFILTER_COUNT] = {"game", "nearest", "linear"};
static const char *const k_fxres[FXRES_COUNT] = {"full", "auto", "half", "quarter"};

const char *settings_prompts_name(int prompts)
{
    return prompts == PROMPTS_PSP ? "psp" : prompts == PROMPTS_KEYBOARD ? "keyboard" : "keyboard_mouse";
}

int settings_prompts_parse(const char *s)
{
    if (!SDL_strcasecmp(s, "keyboard_mouse") || !SDL_strcasecmp(s, "keyboard+mouse") || !SDL_strcasecmp(s, "pc"))
        return PROMPTS_KEYBOARD_MOUSE;
    if (!SDL_strcasecmp(s, "keyboard") || !SDL_strcasecmp(s, "keys"))
        return PROMPTS_KEYBOARD;
    if (!SDL_strcasecmp(s, "psp"))
        return PROMPTS_PSP;
    return -1;
}

const char *settings_filter_name(int f) { return f >= 0 && f < FILTER_COUNT ? k_filters[f] : "?"; }
const char *settings_fit_name(int f) { return f >= 0 && f < FIT_COUNT ? k_fits[f] : "?"; }
const char *settings_aspect_name(int a) { return a >= 0 && a < ASPECT_COUNT ? k_aspects[a] : "?"; }
static const char *const k_corners[CORNER_COUNT] = {"top_left", "top_right", "bottom_left", "bottom_right"};
const char *settings_corner_name(int c) { return c >= 0 && c < CORNER_COUNT ? k_corners[c] : "?"; }

void settings_scale(const Settings *s, bool gpu, int *res, int *aa)
{
    int rmax = gpu ? SETTINGS_RES_MAX : SETTINGS_SW_RES_MAX;
    int amax = gpu ? SETTINGS_AA_MAX : 3;
    int smax = gpu ? SETTINGS_GPU_SCALE_MAX : SETTINGS_SW_SCALE_MAX;
    int r = s->resolution < 1 ? 1 : s->resolution > rmax ? rmax : s->resolution;
    int a = s->antialiasing < 1 ? 1 : s->antialiasing > amax ? amax : s->antialiasing;
    while (a > 1 && r * a > smax)
        a--;
    *res = r;
    *aa = a;
}

int settings_draw_scale(const Settings *s)
{
    int r, a;
    settings_scale(s, false, &r, &a);
    return r * a;
}

bool settings_post_active(const Settings *s)
{
    return s->brightness || s->contrast != 100 || s->gamma != 100 || s->saturation != 100 || s->sharpen || s->fxaa;
}

void settings_reset_graphics(Settings *s)
{
    Settings d;
    settings_defaults(&d);
    s->filter = d.filter;
    s->fit = d.fit;
    s->vsync = d.vsync;
    memcpy(s->renderer, d.renderer, sizeof s->renderer);
    s->gpu = d.gpu;
    s->raster_threads = d.raster_threads;
    s->window_scale = d.window_scale;
    s->show_fps = d.show_fps;
    s->aspect = d.aspect;
    s->texture_filter = d.texture_filter;
    s->trilinear = d.trilinear;
    s->anisotropy = d.anisotropy;
    s->resolution = d.resolution;
    s->antialiasing = d.antialiasing;
    s->effects_resolution = d.effects_resolution;
    s->dither = d.dither;
    s->fps_corner = d.fps_corner;
    s->brightness = d.brightness;
    s->contrast = d.contrast;
    s->gamma = d.gamma;
    s->saturation = d.saturation;
    s->sharpen = d.sharpen;
    s->fxaa = d.fxaa;
    s->scanlines = d.scanlines;
}

const char *settings_texfilter_name(int f) { return f >= 0 && f < TEXFILTER_COUNT ? k_texfilters[f] : "?"; }
const char *settings_fxres_name(int f) { return f >= 0 && f < FXRES_COUNT ? k_fxres[f] : "?"; }

void settings_defaults(Settings *s)
{
    memset(s, 0, sizeof *s);
    s->filter = FILTER_SHARP;
    s->fit = FIT_KEEP_SHAPE;
    s->vsync = true;
    s->window_scale = 2;
    s->menu_opacity = 85;
    s->menu_size = 100;
    s->menu_pause = true;
    snprintf(s->net_name, sizeof s->net_name, "Player");
    s->net_port = 47100;     /* PCNET_DEFAULT_PORT */
    s->net_lan_port = 47101; /* PCNET_DEFAULT_LAN_PORT */
    s->net_last_address[0] = 0;
    s->test_oke_in_progress = true; /* the owner asked for it always; off = the game's */
    s->aspect = ASPECT_PSP;
    s->texture_filter = TEXFILTER_GAME;
    s->dither = true;
    s->anisotropy = 1;
    s->resolution = 1;
    s->antialiasing = 1;
    s->effects_resolution = FXRES_AUTO;
    s->fps_corner = CORNER_TOP_LEFT;
    s->contrast = s->gamma = s->saturation = 100;
    s->gpu = true; /* the GPU renderer; software if the GPU can't start (sdl_platform.c) */
    s->volume = s->music = s->effects = 100;
}

static char *trim(char *s)
{
    while (*s && isspace((unsigned char)*s))
        s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

static bool parse_bool(const char *s, bool *out)
{
    if (!SDL_strcasecmp(s, "yes") || !SDL_strcasecmp(s, "true") || !strcmp(s, "1") || !SDL_strcasecmp(s, "on"))
        *out = true;
    else if (!SDL_strcasecmp(s, "no") || !SDL_strcasecmp(s, "false") || !strcmp(s, "0") || !SDL_strcasecmp(s, "off"))
        *out = false;
    else
        return false;
    return true;
}

static bool parse_int(const char *s, int lo, int hi, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end || v < lo || v > hi)
        return false;
    *out = (int)v;
    return true;
}

static int find_name(const char *s, const char *const *names, int count)
{
    for (int i = 0; i < count; i++)
        if (!SDL_strcasecmp(s, names[i]))
            return i;
    return -1;
}

enum { SEC_NONE, SEC_GRAPHICS, SEC_FOLDERS, SEC_PORT, SEC_MENU, SEC_AUDIO, SEC_NETWORK };

int settings_parse(Settings *s, const char *text, char *err, size_t err_size)
{
    int sec = SEC_NONE, errors = 0, line_no = 0;
    if (err && err_size)
        err[0] = 0;
#define BAD(...)                                                                 \
    do {                                                                         \
        if (!errors++ && err && err_size) {                                      \
            int k_ = snprintf(err, err_size, "line %d: ", line_no);              \
            if (k_ >= 0 && (size_t)k_ < err_size)                                \
                snprintf(err + k_, err_size - (size_t)k_, __VA_ARGS__);          \
        }                                                                        \
    } while (0)
    const char *p = text;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[SETTINGS_PATH_MAX + 64];
        line_no++;
        if (len >= sizeof line) {
            BAD("too long");
            p = nl ? nl + 1 : NULL;
            continue;
        }
        memcpy(line, p, len);
        line[len] = 0;
        p = nl ? nl + 1 : NULL;
        char *t = trim(line);
        if (!*t || *t == '#' || *t == ';')
            continue;
        if (*t == '[') {
            char *e = strchr(t, ']');
            if (!e) {
                BAD("unfinished section name");
                continue;
            }
            *e = 0;
            t = trim(t + 1);
            sec = !SDL_strcasecmp(t, "graphics") ? SEC_GRAPHICS
                  : !SDL_strcasecmp(t, "folders") ? SEC_FOLDERS
                  : !SDL_strcasecmp(t, "port")    ? SEC_PORT
                  : !SDL_strcasecmp(t, "menu")    ? SEC_MENU
                  : !SDL_strcasecmp(t, "audio")   ? SEC_AUDIO
                  : !SDL_strcasecmp(t, "network") ? SEC_NETWORK
                                                  : SEC_NONE;
            if (sec == SEC_NONE)
                BAD("unknown section [%s]", t);
            continue;
        }
        char *eq = strchr(t, '=');
        if (!eq) {
            BAD("no '='");
            continue;
        }
        *eq = 0;
        /* A comment after the value, except for folders: a path may hold " #". */
        char *hash = sec == SEC_FOLDERS || (sec == SEC_NETWORK && !SDL_strcasecmp(trim(t), "name")) ? NULL
                                                                                       : strstr(eq + 1, " #");
        if (hash)
            *hash = 0;
        char *key = trim(t), *v = trim(eq + 1);
        bool b;
        int n;
        bool ok = true, known = true;
        switch (sec) {
        case SEC_GRAPHICS:
            if (!SDL_strcasecmp(key, "fullscreen"))
                ok = parse_bool(v, &b) && (s->fullscreen = b, true);
            else if (!SDL_strcasecmp(key, "vsync"))
                ok = parse_bool(v, &b) && (s->vsync = b, true);
            else if (!SDL_strcasecmp(key, "show_fps"))
                ok = parse_bool(v, &b) && (s->show_fps = b, true);
            else if (!SDL_strcasecmp(key, "filter"))
                ok = (n = find_name(v, k_filters, FILTER_COUNT)) >= 0 && (s->filter = n, true);
            else if (!SDL_strcasecmp(key, "fit"))
                ok = (n = find_name(v, k_fits, FIT_COUNT)) >= 0 && (s->fit = n, true);
            else if (!SDL_strcasecmp(key, "aspect"))
                ok = (n = find_name(v, k_aspects, ASPECT_COUNT)) >= 0 && (s->aspect = n, true);
            else if (!SDL_strcasecmp(key, "texture_filter"))
                ok = (n = find_name(v, k_texfilters, TEXFILTER_COUNT)) >= 0 && (s->texture_filter = n, true);
            else if (!SDL_strcasecmp(key, "trilinear"))
                ok = parse_bool(v, &b) && (s->trilinear = b, true);
            else if (!SDL_strcasecmp(key, "resolution"))
                ok = parse_int(v, 1, SETTINGS_RES_MAX, &s->resolution);
            else if (!SDL_strcasecmp(key, "antialiasing"))
                ok = parse_int(v, 1, SETTINGS_AA_MAX, &s->antialiasing);
            else if (!SDL_strcasecmp(key, "effects_resolution"))
                ok = (n = find_name(v, k_fxres, FXRES_COUNT)) >= 0 && (s->effects_resolution = n, true);
            else if (!SDL_strcasecmp(key, "fps_corner"))
                ok = (n = find_name(v, k_corners, CORNER_COUNT)) >= 0 && (s->fps_corner = n, true);
            else if (!SDL_strcasecmp(key, "brightness"))
                ok = parse_int(v, -50, 50, &s->brightness);
            else if (!SDL_strcasecmp(key, "contrast"))
                ok = parse_int(v, 50, 150, &s->contrast);
            else if (!SDL_strcasecmp(key, "gamma"))
                ok = parse_int(v, 50, 200, &s->gamma);
            else if (!SDL_strcasecmp(key, "saturation"))
                ok = parse_int(v, 0, 200, &s->saturation);
            else if (!SDL_strcasecmp(key, "sharpen"))
                ok = parse_int(v, 0, 100, &s->sharpen);
            else if (!SDL_strcasecmp(key, "fxaa"))
                ok = parse_bool(v, &b) && (s->fxaa = b, true);
            else if (!SDL_strcasecmp(key, "scanlines"))
                ok = parse_int(v, 0, 100, &s->scanlines);
            else if (!SDL_strcasecmp(key, "anisotropy")) {
                ok = parse_int(v, 1, 16, &n);
                if (ok) { /* to the power of two at or below */
                    int p2 = 1;
                    while (p2 * 2 <= n)
                        p2 *= 2;
                    s->anisotropy = p2;
                }
            }
            else if (!SDL_strcasecmp(key, "dither"))
                ok = parse_bool(v, &b) && (s->dither = b, true);
            else if (!SDL_strcasecmp(key, "raster_threads"))
                ok = parse_int(v, 0, 8, &s->raster_threads);
            else if (!SDL_strcasecmp(key, "window_scale"))
                ok = parse_int(v, 1, 8, &s->window_scale);
            else if (!SDL_strcasecmp(key, "backend")) {
                ok = !SDL_strcasecmp(v, "gpu") || !SDL_strcasecmp(v, "software");
                if (ok)
                    s->gpu = !SDL_strcasecmp(v, "gpu");
            } else if (!SDL_strcasecmp(key, "renderer")) {
                ok = strlen(v) < sizeof s->renderer;
                if (ok)
                    snprintf(s->renderer, sizeof s->renderer, "%s", SDL_strcasecmp(v, "auto") ? v : "");
            } else
                known = false;
            break;
        case SEC_FOLDERS: {
            char *dst = !SDL_strcasecmp(key, "disc")    ? s->disc
                        : !SDL_strcasecmp(key, "saves") ? s->saves
                        : !SDL_strcasecmp(key, "elf")   ? s->elf
                                                        : NULL;
            if (dst)
                snprintf(dst, SETTINGS_PATH_MAX, "%s", v);
            else
                known = false;
            break;
        }
        case SEC_PORT:
            if (!SDL_strcasecmp(key, "unlock_all"))
                ok = parse_bool(v, &b) && (s->unlock_all = b, true);
            else if (!SDL_strcasecmp(key, "unlock_shop"))
                ok = parse_bool(v, &b) && (s->unlock_shop = b, true);
            else if (!SDL_strcasecmp(key, "all_paint_patterns"))
                ok = parse_bool(v, &b) && (s->all_paint_patterns = b, true);
            else if (!SDL_strcasecmp(key, "shop_locked"))
                ok = parse_bool(v, &b); /* older files: the Shop is locked by default now */
            else if (!SDL_strcasecmp(key, "battle_hints"))
                ok = parse_bool(v, &b) && (s->battle_hints = b, true);
            else if (!SDL_strcasecmp(key, "test_oke_in_progress"))
                ok = parse_bool(v, &b) && (s->test_oke_in_progress = b, true);
            else if (!SDL_strcasecmp(key, "button_prompts")) {
                int p = settings_prompts_parse(v);
                ok = p >= 0 && (s->button_prompts = p, true);
            }
            else
                known = false;
            break;
        case SEC_MENU:
            if (!SDL_strcasecmp(key, "opacity"))
                ok = parse_int(v, 30, 100, &s->menu_opacity);
            else if (!SDL_strcasecmp(key, "size"))
                ok = parse_int(v, 75, 200, &s->menu_size);
            else if (!SDL_strcasecmp(key, "pause"))
                ok = parse_bool(v, &b) && (s->menu_pause = b, true);
            else
                known = false;
            break;
        case SEC_AUDIO:
            if (!SDL_strcasecmp(key, "volume"))
                ok = parse_int(v, 0, 100, &s->volume);
            else if (!SDL_strcasecmp(key, "music"))
                ok = parse_int(v, 0, 100, &s->music);
            else if (!SDL_strcasecmp(key, "effects"))
                ok = parse_int(v, 0, 100, &s->effects);
            else if (!SDL_strcasecmp(key, "mute"))
                ok = parse_bool(v, &b) && (s->mute = b, true);
            else if (!SDL_strcasecmp(key, "mute_in_background"))
                ok = parse_bool(v, &b) && (s->mute_in_background = b, true);
            else if (!SDL_strcasecmp(key, "driver")) {
                ok = strlen(v) < sizeof s->audio_driver;
                if (ok)
                    snprintf(s->audio_driver, sizeof s->audio_driver, "%s", SDL_strcasecmp(v, "auto") ? v : "");
            } else
                known = false;
            break;
        case SEC_NETWORK:
            if (!SDL_strcasecmp(key, "name")) {
                ok = *v && strlen(v) < sizeof s->net_name;
                if (ok)
                    snprintf(s->net_name, sizeof s->net_name, "%s", v);
            } else if (!SDL_strcasecmp(key, "port"))
                ok = parse_int(v, 1024, 65535, &s->net_port);
            else if (!SDL_strcasecmp(key, "lan_port"))
                ok = parse_int(v, 1024, 65535, &s->net_lan_port);
            else if (!SDL_strcasecmp(key, "id")) {
                ok = strlen(v) < sizeof s->net_id;
                if (ok)
                    snprintf(s->net_id, sizeof s->net_id, "%s", v);
            } else if (!SDL_strcasecmp(key, "last_address")) {
                ok = strlen(v) < sizeof s->net_last_address;
                if (ok)
                    snprintf(s->net_last_address, sizeof s->net_last_address, "%s", v);
            } else
                known = false;
            break;
        default:
            BAD("\"%s\" is outside a section", key);
            continue;
        }
        if (!known)
            BAD("unknown setting \"%s\"", key);
        else if (!ok)
            BAD("%s: can't use \"%s\"", key, v);
    }
#undef BAD
    return errors;
}

#define YN(b) ((b) ? "yes" : "no")

size_t settings_write(const Settings *s, char *buf, size_t size)
{
    return (size_t)snprintf(
        buf, size,
        "# Carnage Heart EXA PC port: the port's own settings (not the game's).\n"
        "# The F1 settings menu writes this file; you can also edit it while the game is closed.\n"
        "# A command-line option wins over this file for that run.\n"
        "# docs/mod-features/settings-overlay.md lists every setting.\n"
        "\n"
        "[graphics]\n"
        "fullscreen = %s\n"
        "filter = %s # sharp, smooth or pixelart\n"
        "fit = %s # keep_shape, integer or stretch\n"
        "vsync = %s\n"
        "renderer = %s # auto, or an SDL render driver (next start)\n"
        "backend = %s # gpu (the graphics card, the default) or software (the CPU, exact) (next start)\n"
        "raster_threads = %d # 0 = all CPU threads, at most 8 (next start)\n"
        "window_scale = %d # window size at start: 1 = 480 x 272\n"
        "show_fps = %s\n"
        "aspect = %s # psp, 16:9, 16:10 or 4:3\n"
        "texture_filter = %s # game, nearest or linear\n"
        "trilinear = %s\n"
        "anisotropy = %d # anisotropic filtering: 1 (off), 2, 4, 8 or 16 samples\n"
        "resolution = %d # internal resolution: 1 = the PSP's 480 x 272, up to 8 (software: 4)\n"
        "antialiasing = %d # supersampling: 1 = off, 2, 3 or 4 (lowered to fit the limits)\n"
        "effects_resolution = %s # big see-through effects: full, auto (internal resolution), half or quarter\n"
        "dither = %s # the PSP's dithering, where the game turns it on\n"
        "fps_corner = %s # top_left, top_right, bottom_left or bottom_right\n"
        "# Picture effects (GPU renderer only; these defaults leave the picture as drawn):\n"
        "brightness = %d # -50 to 50\n"
        "contrast = %d # percent, 50 to 150\n"
        "gamma = %d # percent, 50 to 200\n"
        "saturation = %d # percent, 0 (grey) to 200\n"
        "sharpen = %d # percent, 0 to 100\n"
        "fxaa = %s # edge smoothing filter\n"
        "scanlines = %d # percent, 0 to 100 (dark lines between the PSP's rows)\n"
        "\n"
        "[audio]\n"
        "volume = %d # percent, 0 to 100\n"
        "music = %d\n"
        "effects = %d\n"
        "mute = %s\n"
        "mute_in_background = %s\n"
        "driver = %s # auto, or an SDL audio driver (next start)\n"
        "\n"
        "[folders]\n"
        "# Empty = the port's default. Used at the next start, when the command line doesn't name one.\n"
        "# A relative path is from the port's folder; on Windows \\path is on the port's own drive.\n"
        "disc = %s\n"
        "saves = %s\n"
        "elf = %s\n"
        "\n"
        "[port]\n"
        "# The port's optional features (next start).\n"
        "unlock_all = %s\n"
        "unlock_shop = %s # every Shop item owned in Battle Mode\n"
        "all_paint_patterns = %s # every OKE can wear every OKE's unique Paint Pattern 4 (5, 6, 7...)\n"
        "battle_hints = %s\n"
        "test_oke_in_progress = %s # Software Setup's Start Test Program uses the OKE being edited\n"
        "button_prompts = %s # keyboard_mouse, keyboard or psp: the buttons the game's screens show\n"
        "\n"
        "[menu]\n"
        "opacity = %d # percent, 30 to 100\n"
        "size = %d # percent, 75 to 200\n"
        "pause = %s # the game stops while the menu is open\n"
        "\n"
        "[network]\n"
        "# Network Play between PCs (docs/mod-features/network-play-pc.md).\n"
        "name = %s\n"
        "port = %d # UDP port for game traffic; the host forwards it on the router to play over the internet\n"
        "lan_port = %d # UDP port for finding games on the local network\n"
        "last_address = %s # the last address typed for Connect by IP address\n"
        "id = %s # this install's player id, made the first time (don't copy it to another PC)\n",
        YN(s->fullscreen), settings_filter_name(s->filter), settings_fit_name(s->fit), YN(s->vsync),
        s->renderer[0] ? s->renderer : "auto", s->gpu ? "gpu" : "software", s->raster_threads, s->window_scale, YN(s->show_fps),
        settings_aspect_name(s->aspect), settings_texfilter_name(s->texture_filter), YN(s->trilinear), s->anisotropy, s->resolution, s->antialiasing,
        settings_fxres_name(s->effects_resolution), YN(s->dither),
        settings_corner_name(s->fps_corner), s->brightness, s->contrast, s->gamma, s->saturation, s->sharpen,
        YN(s->fxaa), s->scanlines,
        s->volume, s->music, s->effects, YN(s->mute), YN(s->mute_in_background),
        s->audio_driver[0] ? s->audio_driver : "auto", s->disc, s->saves, s->elf, YN(s->unlock_all),
        YN(s->unlock_shop), YN(s->all_paint_patterns), YN(s->battle_hints), YN(s->test_oke_in_progress),
        settings_prompts_name(s->button_prompts), s->menu_opacity, s->menu_size, YN(s->menu_pause),
        s->net_name, s->net_port, s->net_lan_port, s->net_last_address, s->net_id);
}

const char *settings_config_path(void)
{
    static char path[1100];
    const char *env = SDL_getenv("CHEXA_SETTINGS");
    if (env && *env)
        return env;
    return portable_data_path("settings.ini", path, sizeof path);
}

static char g_status[700];

const char *settings_status(void) { return g_status; }

void settings_load(void)
{
    settings_defaults(&g_settings);
    const char *path = settings_config_path();
    if (!path) {
        snprintf(g_status, sizeof g_status, "defaults (no config folder found)");
    } else {
        size_t size = 0;
        char *text = SDL_LoadFile(path, &size);
        if (!text) {
            snprintf(g_status, sizeof g_status, "defaults (%s not found yet)", path);
        } else {
            char err[200];
            int bad = settings_parse(&g_settings, text, err, sizeof err);
            SDL_free(text);
            if (bad)
                snprintf(g_status, sizeof g_status, "%s, %d line(s) ignored, first: %s", path, bad, err);
            else
                snprintf(g_status, sizeof g_status, "%s", path);
        }
    }
    SDL_Log("[settings] %s", g_status);
}

bool settings_save(void)
{
    const char *path = settings_config_path();
    if (!path) {
        SDL_Log("[settings] can't save: no config folder found (set CHEXA_SETTINGS)");
        return false;
    }
    char dir[1024];
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/'), *bslash = strrchr(dir, '\\');
    if (bslash && (!slash || bslash > slash))
        slash = bslash;
    if (slash) {
        *slash = 0;
        SDL_CreateDirectory(dir);
    }
    static char buf[8192];
    size_t n = settings_write(&g_settings, buf, sizeof buf);
    if (n >= sizeof buf || !SDL_SaveFile(path, buf, n)) {
        SDL_Log("[settings] can't write %s: %s", path, SDL_GetError());
        return false;
    }
    SDL_Log("[settings] saved %s", path);
    return true;
}
