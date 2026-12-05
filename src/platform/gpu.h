/* The GPU renderer (docs/DESIGN.md, "Plan: a GPU renderer"). Step 1: a GPU device
 * (SDL_GPU, Vulkan), the window's SDL_Renderer made on the same device, and the
 * finished picture drawn through the port's own shader. The game is still drawn by the
 * software GE (ge.c); later steps move that drawing to the GPU. */
#ifndef PSP_GPU_H
#define PSP_GPU_H

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL.h>

/* Makes the GPU device and the window's renderer on it. False (and nothing made) when
 * the GPU can't start: the caller then makes the usual renderer (software path). */
bool psp_gpu_init(SDL_Window *window, SDL_Renderer **renderer);
void psp_gpu_shutdown(void);
bool psp_gpu_active(void);
/* The GPU API in use ("vulkan"), or NULL. */
const char *psp_gpu_driver(void);
/* Uploads a w x h RGBA picture (R in the low byte) and draws it through the present
 * shader into a GPU texture the renderer can show. NULL on failure. Main thread. */
SDL_Texture *psp_gpu_picture(const uint32_t *rgba, int w, int h);

/* ---- Step 2: the GE's primitives drawn on the GPU ----
 * ge.c, on the game thread, sends every primitive aimed at a buffer the game displays
 * also here, as screen-space triangles. The software GE keeps drawing VRAM as always;
 * the GPU's copy (at the internal resolution) is shown instead when everything since
 * the last full-screen clear was something the GPU can draw (psp_gpu_ge_shown). */

typedef struct GpuVtx {
    float x, y, z;  /* the buffer's 1x pixels; z 0..1 (the PSP's 0..65535) */
    uint32_t color; /* R in the low byte, A (the PSP's stencil) in the high byte */
} GpuVtx;

typedef struct GpuState {
    bool clear;                      /* clear mode */
    bool write_rgb, write_a, write_z; /* what it writes */
    bool ztest;
    uint8_t zfunc;                   /* the PSP's 0..7 */
    bool blend;
    uint8_t sf, df, op;              /* the PSP's ALPHA register fields */
    uint32_t sfix, dfix;
    int16_t x0, y0, x1, y1;          /* scissor, 1x pixels, inclusive */
} GpuState;

/* The GPU scale (the internal resolution; 1 = 480 x 272). From the next list on. */
void psp_gpu_set_scale(int n);
/* Selects the GPU copy of the displayed buffer at VRAM offset fbp (made at the first
 * draw; `vram` is that buffer in VRAM, read when the game wrote it itself). False if
 * there is none (the GPU renderer isn't running, or it couldn't be made). */
bool psp_gpu_ge_target(uint32_t fbp, int psm, int fbw, const uint8_t *vram);
/* Triangles (n a multiple of 3) for the selected target, with that state. */
void psp_gpu_ge_draw(const GpuState *s, const GpuVtx *v, int n);
/* The selected target got a primitive the GPU can't draw yet: its picture is not
 * shown until the next full-screen clear. `what` is logged the first time. */
void psp_gpu_ge_unsupported(const char *what);
/* VRAM offsets off..off+len-1 were written by a block transfer: targets there are
 * copied up again. */
void psp_gpu_ge_reload(uint32_t off, uint32_t len);
/* Submits what has been sent so far. */
void psp_gpu_ge_flush(void);
/* At the end of each display list, after the software GE has drawn it: submits, and
 * notes VRAM as the GE left it. */
void psp_gpu_ge_end_list(void);
/* Main thread: the GPU picture of the displayed buffer, if it is complete and VRAM
 * holds nothing the game wrote itself since; else NULL (show the software picture). */
SDL_Texture *psp_gpu_ge_shown(uint32_t fbp, int psm, int fbw);
/* Tests: the GPU copy's pixels (RGBA, scale x 480 by scale x 272). */
bool psp_gpu_ge_download(uint32_t fbp, uint32_t *rgba, int *w, int *h);

#endif
