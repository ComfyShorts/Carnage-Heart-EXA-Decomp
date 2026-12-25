/* GE (graphics engine) emulation shared between ge.c, display.c, gu.c and the SDL layer.
 *
 * Display lists are executed synchronously by a software rasterizer as soon as they
 * are enqueued (and again each time the stall address moves). Video memory is a 2 MiB
 * host buffer.
 *
 * Host addressing: the PSP GE takes 28-bit physical addresses. This port runs in a
 * 32-bit process and its lists carry host pointers, so BASE (0x10), the TBWn/CBPH/
 * TRXSBW/TRXDBW high bytes and the list calls use 8 high address bits instead of 4.
 * Addresses in 0x04000000-0x041FFFFF mean video memory; the frame and depth buffers
 * (FBP, ZBP) are offsets into it. Everything else is a host pointer: on Windows, where
 * stacks and heap sit low, the VRAM window is reserved at start-up so no host memory is
 * there. Lists are produced by this port's own libgu (gu.c), which follows that rule. */
#ifndef PSP_GE_H
#define PSP_GE_H

#include <stdbool.h>
#include <stdint.h>

#define PSP_EDRAM_SIZE 0x200000

/* sceGeSetCallback's argument. */
typedef struct PspGeCallbackData {
    void (*signal_func)(int id, void *arg);
    void *signal_arg;
    void (*finish_func)(int id, void *arg);
    void *finish_arg;
} PspGeCallbackData;

uint8_t *psp_ge_vram(void);
/* A GE address (see above) as a host pointer. */
uint8_t *psp_ge_ptr(uint32_t addr);
/* Keeps host memory out of 0x04000000-0x041FFFFF (Windows; elsewhere nothing is mapped
 * there). Call before any big allocation. False if the range is already in use. */
bool psp_ge_reserve_vram_window(void);

/* Primitives drawn so far into the frame buffer at VRAM offset fb_offset. */
uint32_t psp_ge_prims_into(uint32_t fb_offset);

/* Totals since start, for --perf: primitives, and pixels that reached the per-pixel
 * tests (inside the scissor). */
uint32_t psp_ge_stats_prims(void);
uint32_t psp_ge_stats_pixels(void);

/* Rasterizer threads (--raster-threads): n <= 0 picks the CPU's thread count, at most
 * 8; 1 draws every primitive at once on the calling thread. Call once at start-up. */
void psp_ge_set_raster_threads(int n);
int psp_ge_raster_threads(void); /* the count in use */
/* The settings menu's picture options: tex_filter 0 = the game's choice, 1 = always
 * nearest, 2 = always bilinear; trilinear blends between mipmap levels wherever a
 * texture has them; dither = the PSP's dithering where the game turns it on. Safe to
 * call from any thread; taken from the next primitive on. */
void psp_ge_set_enhancements(int tex_filter, bool trilinear, bool dither);
/* Anisotropic filtering for the settings menu: at most `samples` texture samples a
 * pixel (1 = off, the PSP's; 2, 4, 8 or 16). Mipmapped textures in 3D only. */
void psp_ge_set_anisotropy(int samples);
/* Internal resolution for the settings menu: buffers the game displays are also drawn
 * n times larger (1 = off, at most 8), from the next display list on. The 1x picture
 * in VRAM stays exactly the PSP's. */
void psp_ge_set_render_scale(int n);
/* display.c: the buffer the game shows (VRAM offset, row length, format). */
void psp_ge_note_display(uint32_t off, int bufw, int psm);
/* A displayed buffer's large copy, for the display: px is stride x rows*scale pixels
 * in the buffer's format; mirror is the 1x rows as the GE left them (a 1x row that
 * differs in VRAM was written by the game itself: show VRAM's there). Hold it only
 * while reading; psp_ge_shadow_unlock after a true return. */
typedef struct PspGeShadow {
    const uint8_t *px, *mirror;
    int stride, scale, rows;
} PspGeShadow;
bool psp_ge_shadow_lock(uint32_t off, int bufw, int psm, PspGeShadow *out);
void psp_ge_shadow_unlock(void);

/* The GPU renderer (gpu.c) draws a copy of the displayed buffers. Call at start-up. */
void psp_ge_set_gpu(bool on);
/* Before reading VRAM offsets off..off+len-1 outside the GE (a snapshot, a screenshot):
 * the GPU renderer's picture of a buffer the CPU didn't draw is copied there first.
 * The game thread only. */
void psp_ge_sync_vram(uint32_t off, uint32_t len);
/* Rows 0..h-1, columns 0..w-1 of a buffer in a frame-buffer format (psm 0-3), as
 * RGBA8888 (R in the low byte; 565's alpha is 255). */
void psp_ge_decode_rows(const uint8_t *src, int psm, int fbw, int w, int h, uint32_t *rgba);

/* Log every GE command executed (with --gu-trace). */
void psp_ge_set_trace(bool on);

/* Display (display.c). Converts the displayed frame to RGBA8888 (R in the low byte),
 * 480x272. Returns false while the display is off. */
bool psp_display_snapshot(uint32_t *rgba, uint32_t *frame_number);
/* The picture for the window: with the internal resolution on, `res` times 480 x 272
 * (averaged down from the shadow's res * aa: supersampling); else 480 x 272. rgba
 * must hold 480 * 272 * res * res pixels. Sets *w, *h. */
bool psp_display_snapshot_hi(uint32_t *rgba, int res, int aa, int *w, int *h);
uint32_t psp_display_frame_count(void);
/* The displayed buffer as a VRAM offset; false while the display is off or shows
 * memory outside VRAM. */
bool psp_display_buffer(uint32_t *off, int *bufw, int *psm);
/* The settings menu's pause: while on, sceDisplayWaitVblankStartCB waits and the
 * vertical blank count stands still. */
void psp_display_set_paused(bool paused);
/* --fast: the vertical blanks come as soon as the game waits for them, and the PSP
 * clock counts them instead of real time (set before the game starts). */
void psp_display_set_fast(bool fast);
bool psp_display_paused(void);
/* Save the first frame the GE drew into, once it is shown, as PNG. */
void psp_display_request_screenshot(const char *path);
/* Save the frame shown as display frame number `frame` (counted from 1). */
void psp_display_request_screenshot_at(uint32_t frame, const char *path);
/* --shots-only: skip the drawing of every frame but those a --shot saves (and 8 before). */
extern bool g_psp_shots_only;
bool psp_display_draw_wanted(void);

#endif
