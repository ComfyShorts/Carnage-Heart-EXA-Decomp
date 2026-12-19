/* PSP shim core: stub logging and the SDL3 platform layer. */
#ifndef PSP_SHIM_H
#define PSP_SHIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Per-stub call record. Each PSP_STUB site owns one, registered on its first call. */
typedef struct PspStubSite {
    const char *library;
    const char *name;
    uint32_t nid;
    uint32_t calls;
    struct PspStubSite *next;
} PspStubSite;

void psp_stub_hit(PspStubSite *site);

/* Logs the first call of an unimplemented import (every call with PSP_SHIM_LOG=all). */
#define PSP_STUB(lib, nid_)                                                   \
    do {                                                                      \
        static PspStubSite psp_site_ = {(lib), __func__, (nid_), 0, 0};       \
        psp_stub_hit(&psp_site_);                                             \
    } while (0)

/* Log a call to an implemented import: its arguments (printf-style) and result.
 * The first call of each import is always logged; every call when tracing is on. */
void psp_trace(const char *name, int64_t result, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
#define PSP_TRACE(result, ...) psp_trace(__func__, (int64_t)(result), __VA_ARGS__)
/* The same for imports that return a pointer. */
void psp_trace_ptr(const char *name, const void *result, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
#define PSP_TRACE_PTR(result, ...) psp_trace_ptr(__func__, (result), __VA_ARGS__)
void psp_trace_enable(bool on);

/* Prints every import called so far (implemented and stubs), in first-call order. */
void psp_import_report(void);

/* File system (files.c): serve PSP device `device` (without the colon, e.g. "disc0")
 * from a host directory. disc0: is the disc root, the folder that holds PSP_GAME/. */
bool psp_io_mount(const char *device, const char *host_dir, bool writable);
/* The host path of "dev:/a/b" (false when the device isn't mounted). */
bool psp_io_host_path(const char *psp, char *out, size_t cap);
/* Mount disc0: from either the disc root or its PSP_GAME/USRDIR folder. */
bool psp_io_mount_disc(const char *dir);

/* Save data (savedata.c): the host folder that stands for the memory stick's
 * PSP/SAVEDATA, one directory per save. Default "saves". */
void psp_savedata_set_root(const char *dir);
const char *psp_savedata_root(void);
/* The PC port's own: stop at once every sceSas voice that plays from [data, data +
 * size), before that memory is freed (a key-off voice still reads its data while it
 * fades, which on the PC runs on another thread). */
void psp_sas_release_data(const void *data, size_t size);

/* Audio (audio.c): --mute keeps the sound code running without a device. */
void psp_audio_set_mute(bool mute);
bool psp_audio_muted(void);
void psp_audio_shutdown(void);
/* The settings menu: volumes in percent (master, music, effects) and mute, live. */
void psp_audio_set_levels(int master, int music, int effects, bool mute);
void psp_audio_set_paused(bool paused); /* the menu's pause: the device stops */ /* psp_platform_shutdown: before SDL goes */
/* --audio-driver: SDL's driver to use ("pulseaudio", "pipewire", "alsa", "dummy"...),
 * set before the device opens; NULL or "" lets SDL choose. */
void psp_audio_set_driver(const char *name);
const char *psp_audio_driver(void); /* the driver in use, NULL before the device opens */
void psp_audio_open(void);          /* open (and log) the device now rather than on first use */
/* Underruns since the last call (a playing channel's queue ran dry), for --perf. */
int psp_audio_take_underruns(void);
/* The replay movie's sound: while a capture runs, every channel's output (at its menu
 * level) is kept; read takes `frames` stereo samples of the mix (silence where none). */
bool psp_audio_capture_start(void);
void psp_audio_capture_stop(void);
void psp_audio_capture_read(int16_t *out, int frames);

/* Kernel (kernel.c). */
int psp_kernel_threads_alive(void);  /* PSP threads currently running */
void psp_kernel_request_exit(void);  /* the user quit: notify the game's exit callback */
bool psp_kernel_exit_called(void);   /* the game called sceKernelExitGame */
int psp_kernel_run_callbacks(void);  /* run the calling thread's notified callbacks (*CB waits) */

/* Platform layer (sdl_platform.c). The PSP screen is 480x272. */
/* Controller (input.c). Button bits as in sceCtrl. */
enum {
    PSP_CTRL_SELECT = 0x1, PSP_CTRL_START = 0x8, PSP_CTRL_UP = 0x10, PSP_CTRL_RIGHT = 0x20,
    PSP_CTRL_DOWN = 0x40, PSP_CTRL_LEFT = 0x80, PSP_CTRL_LTRIGGER = 0x100, PSP_CTRL_RTRIGGER = 0x200,
    PSP_CTRL_TRIANGLE = 0x1000, PSP_CTRL_CIRCLE = 0x2000, PSP_CTRL_CROSS = 0x4000, PSP_CTRL_SQUARE = 0x8000,
};
typedef struct SceCtrlData {
    uint32_t timestamp;
    uint32_t buttons;
    uint8_t lx, ly;
    uint8_t reserved[6];
} SceCtrlData;
/* input.c: the keyboard and gamepads as the PSP's pad (bindings in controls.c). */
void psp_ctrl_key_event(int scancode, bool down);        /* from the SDL event pump */
void psp_ctrl_release_all(void);                          /* the window lost focus */
void psp_ctrl_pad_added(uint32_t id);                     /* SDL_EVENT_GAMEPAD_ADDED */
void psp_ctrl_pad_removed(uint32_t id);                   /* SDL_EVENT_GAMEPAD_REMOVED */
void psp_ctrl_pads_poll(void);                            /* once per pump */
void psp_ctrl_set_blocked(bool blocked);                  /* the settings overlay is open */
bool psp_ctrl_take_menu_combo(void);                      /* gamepad START + SELECT pressed */
void psp_ctrl_pads_close(void);
int psp_ctrl_pad_count(void);
void psp_ctrl_script_press(uint32_t frame, uint32_t buttons); /* press on a displayed frame */
void psp_ctrl_script_hold(uint32_t frame, uint32_t frames, uint32_t buttons); /* held for `frames` */
/* hold the analog stick at (lx, ly) for `frames` displayed frames from `frame` */
void psp_ctrl_script_stick(uint32_t frame, uint32_t frames, uint8_t lx, uint8_t ly);
/* Typing on the PC keyboard into the text keyboard (osk.c). psp_text_input (game
 * thread) turns it on while the keyboard is open; the event pump then sends typed text
 * and Backspace / Enter / Escape (as '\b', '\r', 0x1B) to a queue instead of the PSP
 * buttons, and psp_text_take (game thread) empties it: the bytes, returns the count. */
void psp_text_input(bool on);
bool psp_text_input_on(void);
/* A multi-line text box is open (the Chip Grid Library's note, chiplib_screen.c): the
 * keyboard also sends Ctrl+Enter as 0x04, Delete as 0x7F, Home 0x01, End 0x05, Page
 * Up 0x0B, Page Down 0x0C, and Ctrl+V keeps the clipboard's line breaks (as '\n'). */
void psp_text_multiline(bool on);
bool psp_text_multiline_on(void);
void psp_text_push(const char *utf8);
int psp_text_take(char *buf, int size);
void psp_ctrl_script_type(uint32_t frame, const char *text); /* --type: queue text on a displayed frame */
void psp_ctrl_script_type_poll(void);                         /* once per pump */
/* The mouse (docs/mod-features/mouse-menus.md). The event pump passes the pointer in
 * PSP pixels (0-479, 0-271) and the buttons and wheel; the game thread reads them. The
 * counters only grow: the game compares them with the last ones it saw. */
typedef struct PspMouse {
    int x, y;          /* PSP pixels; meaningful once `seen` */
    bool seen, inside; /* moved over the window at least once; over the picture now */
    uint32_t moves;    /* motion events so far */
    uint32_t left, right, middle; /* button presses so far */
    bool left_held, right_held, middle_held;
    int wheel;         /* notches so far, up positive */
    int wheel_x;       /* sideways notches so far (a tilting wheel, Shift + wheel), right positive */
} PspMouse;
void psp_mouse_move(int x, int y, bool inside);  /* main thread */
void psp_mouse_button(int button, bool down);    /* 1 left, 2 middle, 3 right */
void psp_mouse_wheel(int notches);
void psp_mouse_wheel_x(int notches);
void psp_mouse_read(PspMouse *out);              /* game thread */
/* --mouse N X Y, --click N X Y BUTTON, --wheel N D: scripted, on displayed frames */
void psp_mouse_script(uint32_t frame, int kind, int x, int y, int value);
void psp_mouse_script_poll(void);
enum { MOUSE_SCRIPT_MOVE, MOUSE_SCRIPT_CLICK, MOUSE_SCRIPT_WHEEL, MOUSE_SCRIPT_DOWN, MOUSE_SCRIPT_UP };
struct Controls;
const struct Controls *psp_controls(void); /* the bindings in use (defaults + controls.ini) */
const char *psp_controls_status(void);     /* where they came from */
void psp_controls_replace(const struct Controls *c); /* the settings menu: new bindings, live */
bool psp_controls_save(void);              /* the bindings in use to controls.ini */
void psp_controls_log(void);               /* the short list, logged at start-up */
/* The game's help window text (ui_help_draw, game thread), and on the main thread the
 * keys for the buttons it names; true when that changed. */
void psp_help_init(void);
void psp_help_text(const char *text);
bool psp_help_hint(char *buf, size_t size);
uint32_t psp_display_frame_count(void);

#define PSP_SCREEN_W 480
#define PSP_SCREEN_H 272

bool psp_platform_init(const char *title, int scale);
bool psp_platform_pump(void);   /* handle window events; false once the user quits */
void psp_platform_present(void);
void psp_platform_shutdown(void);
void psp_platform_apply_display(void);
/* --software: this run draws with the CPU (the software GE) even if settings.ini picks
 * the GPU renderer; the setting itself is left as it is. Before psp_platform_init. */
void psp_platform_force_software(bool on);
void psp_platform_window_shot_at(uint32_t frame, const char *path); /* --window-shot */
/* --settings-menu: the menu doesn't pause the game this run (settings.ini is unchanged),
 * so scripted runs that count the game's frames (--frames, --window-shot) still end. */
void psp_platform_menu_pause_off(void);
/* --fast: vsync on for this run (settings.ini unchanged). With vsync off, --fast runs
 * could hang in the graphics driver (vkAcquireNextImageKHR never returned, NVIDIA,
 * 8 of 160 runs; 0 of 140 with vsync on). */
void psp_platform_force_vsync(void);
void psp_platform_set_window_pos(int x, int y); /* --window-pos, before psp_platform_init */ /* g_settings' fullscreen, filter, fit, vsync */
/* Starts the F1 settings overlay, with what this run uses (shown on its pages). */
void psp_platform_overlay_start(const char *disc, const char *saves, const char *elf, int raster_threads);

/* --perf (perf.c): per-frame timings, logged every 120 frames. PERF_BEGIN returns 0
 * when it is off, and psp_perf_end ignores a 0 start. */
enum { PERF_LOGIC, PERF_CHIPS, PERF_BUILD, PERF_GE, PERF_RASTER, PERF_WAIT, PERF_GPU, PERF_COUNT };
extern bool g_psp_perf;
uint64_t psp_perf_now(void);
#define PERF_BEGIN() (g_psp_perf ? psp_perf_now() : 0)
void psp_perf_enable(bool on);
void psp_perf_end(int part, uint64_t t0);
void psp_perf_frame(int vblanks, int interval); /* game thread, after each swap */
void psp_perf_present(uint64_t work_ns, uint64_t wait_ns); /* main thread, each present */

#endif
