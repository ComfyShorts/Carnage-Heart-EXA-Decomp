/* The PC port's own settings (not the game's): how the window shows the picture, the
 * folders the port reads, and the port's optional features. They are kept in
 * settings.ini, in the same folder as controls.ini, and edited in the settings overlay
 * (F1; src/overlay/, docs/mod-features/settings-overlay.md).
 *
 * The file is plain text, one "name = value" per line, in sections:
 *
 *   [graphics]
 *   fullscreen = no
 *   filter = sharp            # sharp, smooth or pixelart
 *   fit = keep_shape          # keep_shape, integer or stretch
 *   vsync = yes
 *   renderer = auto           # SDL's render driver: auto, direct3d11, opengl, ...
 *   backend = gpu             # gpu (the GPU renderer, the default) or software (the CPU; next start)
 *   raster_threads = 0        # 0 = all CPU threads (at most 8)
 *   window_scale = 2
 *   show_fps = no
 *   aspect = psp              # psp, 16:9, 16:10 or 4:3
 *   texture_filter = game     # game, nearest or linear
 *   trilinear = no
 *   anisotropy = 1            # anisotropic filtering: 1 (off), 2, 4, 8 or 16 samples
 *   resolution = 1            # internal resolution: 1 (the PSP's 480 x 272) to 4
 *   antialiasing = 1          # supersampling: 1 (off), 2 or 3 (drawn that much larger, averaged)
 *   dither = yes              # the PSP's dithering of 16-bit colour, when the game asks
 *   [audio]
 *   volume = 100              # master, percent
 *   music = 100
 *   effects = 100
 *   mute = no
 *   mute_in_background = no
 *   driver = auto             # SDL's audio driver (next start)
 *   [folders]
 *   disc = C:\psp\chexa     # relative paths are from the executable's folder
 *   saves =
 *   elf =
 *   [port]
 *   unlock_all = no
 *   unlock_shop = no
 *   battle_hints = no
 *   [menu]
 *   opacity = 85
 *   size = 100
 *   pause = yes               # the game stops while the menu is open
 *
 * Every default keeps the game as it is. A command-line option wins over the file for
 * that run and is never written back. Pure functions here, so the test needs no SDL
 * window; settings_config_path and the global live in settings.c too. */
#ifndef PLATFORM_SETTINGS_H
#define PLATFORM_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#define SETTINGS_PATH_MAX 512

enum { FILTER_SHARP, FILTER_SMOOTH, FILTER_PIXELART, FILTER_COUNT };
enum { FIT_KEEP_SHAPE, FIT_INTEGER, FIT_STRETCH, FIT_COUNT };
enum { ASPECT_PSP, ASPECT_16_9, ASPECT_16_10, ASPECT_4_3, ASPECT_COUNT };
enum { TEXFILTER_GAME, TEXFILTER_NEAREST, TEXFILTER_LINEAR, TEXFILTER_COUNT };

typedef struct Settings {
    /* [graphics] */
    bool fullscreen;
    int filter;         /* FILTER_* */
    int fit;            /* FIT_* */
    bool vsync;
    char renderer[32];  /* "" = SDL's choice; takes effect on the next start */
    bool gpu;           /* the GPU renderer (gpu.c) instead of the usual SDL renderer; next start */
    int raster_threads; /* 0 = auto; next start */
    int window_scale;   /* 1..8; next start */
    bool show_fps;
    int aspect;         /* ASPECT_*: the shape the picture is shown at */
    int texture_filter; /* TEXFILTER_*: the GE's texture filter, or the game's choice */
    bool trilinear;     /* blend between mipmap levels wherever a texture has them */
    int anisotropy;     /* anisotropic filtering's samples: 1 (off), 2, 4, 8, 16 */
    int resolution;     /* internal resolution, 1 (the PSP's) to 4 */
    int antialiasing;   /* supersampling factor, 1 (off) to 3; resolution x this is at most 8 */
    bool dither;        /* the PSP's dithering, where the game turns it on */
    /* [audio] (percent); live, except the driver */
    int volume, music, effects;
    bool mute, mute_in_background;
    char audio_driver[32]; /* "" = SDL's choice; next start */
    /* [folders] ("" = the port's default); next start */
    char disc[SETTINGS_PATH_MAX];
    char saves[SETTINGS_PATH_MAX];
    char elf[SETTINGS_PATH_MAX];
    /* [port]: the port's optional features; next start */
    bool unlock_all;
    bool unlock_shop; /* every Shop item owned (Battle Mode); off = the game's Shop */
    bool battle_hints;
    /* [menu]: the overlay itself */
    int menu_opacity; /* 30..100 percent */
    int menu_size;    /* 75..200 percent */
    bool menu_pause;  /* the game stops while the menu is open */
} Settings;

extern Settings g_settings;

void settings_defaults(Settings *s);
/* Applies a settings file's text over `s`. Returns the number of lines it couldn't
 * use; the first one is described in `err`. */
int settings_parse(Settings *s, const char *text, char *err, size_t err_size);
/* The settings file for `s`, with comments. Returns the length (as snprintf). */
size_t settings_write(const Settings *s, char *buf, size_t size);

const char *settings_filter_name(int filter); /* "sharp", ... */
const char *settings_fit_name(int fit);       /* "keep_shape", ... */
const char *settings_aspect_name(int aspect); /* "psp", "16:9", ... */
const char *settings_texfilter_name(int f);   /* "game", "nearest", "linear" */
/* The GE's drawing scale: resolution x antialiasing, at most 8 (antialiasing lowered to fit). */
int settings_draw_scale(const Settings *s);

/* CHEXA_SETTINGS, else settings.ini in the port's data folder beside the executable
 * (portable.h: data/settings.ini), next to controls.ini and the saves. */
const char *settings_config_path(void);
/* Loads g_settings from the file (defaults if it isn't there). Logs what it did. */
void settings_load(void);
/* Writes g_settings to the file, making the folder if needed. False on failure. */
bool settings_save(void);
/* What settings_load found: the path, or why the defaults are used. */
const char *settings_status(void);

#endif
