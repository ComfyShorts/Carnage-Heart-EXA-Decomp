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
 *   resolution = 1            # internal resolution: 1 (the PSP's 480 x 272) to 8 (GPU; software 4)
 *   antialiasing = 1          # supersampling: 1 (off) to 4 (drawn that much larger, averaged)
 *   effects_resolution = auto # big see-through effects: full, auto, half or quarter (GPU)
 *   dither = yes              # the PSP's dithering of 16-bit colour, when the game asks
 *   fps_corner = top_left     # where Show the frame rate puts its counter
 *   brightness = 0            # picture effects (GPU renderer only; all off by default):
 *   contrast = 100            #   brightness -50..50, contrast 50..150 %, gamma 50..200 %
 *   gamma = 100               #   (100 = none), saturation 0..200 % (100 = as drawn)
 *   saturation = 100
 *   sharpen = 0               #   sharpening 0..100 %
 *   fxaa = no                 #   FXAA, an edge-smoothing filter
 *   scanlines = 0             # dark lines between the PSP's 272 rows, 0..100 % (both renderers)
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
 *   all_paint_patterns = no
 *   battle_hints = no
 *   test_oke_in_progress = yes  # the one default that isn't the game's (owner's choice)
 *   button_prompts = keyboard_mouse  # keyboard_mouse, keyboard or psp (owner's choice)
 *   [menu]
 *   opacity = 85
 *   size = 100
 *   pause = yes               # the game stops while the menu is open
 *   [network]                 # Network Play between PCs (docs/mod-features/network-play-pc.md)
 *   name = Player             # the name other players see
 *   port = 47100              # UDP port for game traffic (the host forwards it for the internet)
 *   lan_port = 47101          # UDP port for finding games on the local network
 *   last_address =            # the last address typed for Connect by IP address
 *   id =                      # this install's player id (12 hex digits), made the first time
 *
 * Every default keeps the game as it is, except test_oke_in_progress (the owner asked
 * for it). A command-line option wins over the file for that run and is never written
 * back. Pure functions here, so the test needs no SDL
 * window; settings_config_path and the global live in settings.c too. */
#ifndef PLATFORM_SETTINGS_H
#define PLATFORM_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>

#define SETTINGS_PATH_MAX 512
#define SETTINGS_NET_NAME 33    /* 32 bytes of UTF-8 + the end */
#define SETTINGS_NET_ADDRESS 64

enum { FILTER_SHARP, FILTER_SMOOTH, FILTER_PIXELART, FILTER_COUNT };
enum { FIT_KEEP_SHAPE, FIT_INTEGER, FIT_STRETCH, FIT_COUNT };
enum { ASPECT_PSP, ASPECT_16_9, ASPECT_16_10, ASPECT_4_3, ASPECT_COUNT };
enum { TEXFILTER_GAME, TEXFILTER_NEAREST, TEXFILTER_LINEAR, TEXFILTER_COUNT };
/* effects_resolution: big see-through 3D effects drawn at full size, at the internal
 * resolution (the anti-aliasing's extra size skipped; the default), or half or a
 * quarter of it (gpu.c fx_run, docs/mod-features/effects-resolution.md). */
enum { FXRES_FULL, FXRES_AUTO, FXRES_HALF, FXRES_QUARTER, FXRES_COUNT };
enum { CORNER_TOP_LEFT, CORNER_TOP_RIGHT, CORNER_BOTTOM_LEFT, CORNER_BOTTOM_RIGHT, CORNER_COUNT };

/* Internal resolution's limits. The GPU renderer draws up to 8x (3840 x 2176) and, with
 * anti-aliasing, up to 16x (7680 x 4352); the software renderer up to 4x and 8x. */
#define SETTINGS_RES_MAX 8
#define SETTINGS_AA_MAX 4
#define SETTINGS_GPU_SCALE_MAX 16
#define SETTINGS_SW_RES_MAX 4
#define SETTINGS_SW_SCALE_MAX 8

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
    int resolution;     /* internal resolution, 1 (the PSP's) to SETTINGS_RES_MAX */
    int antialiasing;   /* supersampling factor, 1 (off) to SETTINGS_AA_MAX (settings_scale) */
    int effects_resolution; /* FXRES_*: big see-through effects (GPU renderer) */
    bool dither;        /* the PSP's dithering, where the game turns it on */
    int fps_corner;     /* CORNER_*: where the frame rate counter goes */
    /* Picture effects on the finished picture (GPU renderer); the defaults change nothing. */
    int brightness;     /* -50..50: added, in percent of full white */
    int contrast;       /* 50..150 percent */
    int gamma;          /* 50..200: the picture's gamma x 100 (above 100 = brighter mid-tones) */
    int saturation;     /* 0..200 percent (0 = grey) */
    int sharpen;        /* 0..100 percent */
    bool fxaa;          /* FXAA edge smoothing */
    int scanlines;      /* 0..100 percent darkness of the lines between the PSP's rows */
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
    bool all_paint_patterns; /* every body's Paint Pattern 4 on every body (paint_patterns.c); live */
    bool battle_hints;
    bool test_oke_in_progress; /* Start Test Program uses the OKE in progress; on by default */
    int button_prompts;        /* PROMPTS_*: the button prompts the game's screens show; live */
    /* [menu]: the overlay itself */
    int menu_opacity; /* 30..100 percent */
    int menu_size;    /* 75..200 percent */
    bool menu_pause;  /* the game stops while the menu is open */
    /* [network]: Network Play between PCs (src/platform/net/pcnet.h) */
    char net_name[SETTINGS_NET_NAME];
    int net_port;      /* 1024..65535 */
    int net_lan_port;  /* 1024..65535 */
    char net_last_address[SETTINGS_NET_ADDRESS];
    char net_id[13];   /* 12 hex digits: this install's player id, made the first time */
} Settings;

/* button_prompts: the PC keys and mouse (default, the owner's choice), the keys only,
 * or the game's own PSP buttons. Same numbers as key_prompt.h's KEY_PROMPTS_*. */
enum { PROMPTS_KEYBOARD_MOUSE = 0, PROMPTS_KEYBOARD = 1, PROMPTS_PSP = 2 };
const char *settings_prompts_name(int prompts); /* "keyboard_mouse", ... */
int settings_prompts_parse(const char *s);      /* -1 when unknown */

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
const char *settings_fxres_name(int f);       /* "full", "auto", "half", "quarter" */
const char *settings_corner_name(int c);      /* "top_left", ... */
/* The internal resolution and anti-aliasing really used, for the GPU renderer (gpu =
 * true: resolution up to 8, resolution x aa up to 16) or the software one (resolution up
 * to 4, resolution x aa up to 8). Anti-aliasing is lowered first to fit. */
void settings_scale(const Settings *s, bool gpu, int *res, int *aa);
/* The software GE's drawing scale: settings_scale's res x aa for software. */
int settings_draw_scale(const Settings *s);
/* True when a picture effect (brightness ... fxaa) changes the picture. */
bool settings_post_active(const Settings *s);
/* Every [graphics] setting back to its default (the window's fullscreen state kept). */
void settings_reset_graphics(Settings *s);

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
