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
    float w;        /* clip w, for perspective-correct texture coordinates (1: none) */
    float u, v;     /* texture coordinates, 0..1 across level 0 */
    uint32_t color; /* R in the low byte, A (the PSP's stencil) in the high byte */
    float fog;      /* 1 = no fog, 0 = all fog colour */
    uint32_t spec;  /* the separate specular colour (LMODE 1), RGB */
} GpuVtx;

typedef struct GpuState {
    bool clear;                      /* clear mode */
    uint8_t wmask;                   /* channels written: bit 0 R, 1 G, 2 B, 3 A */
    bool write_z;
    bool ztest;
    uint8_t zfunc;                   /* the PSP's 0..7 */
    bool blend;
    uint8_t sf, df, op;              /* the PSP's ALPHA register fields */
    uint32_t sfix, dfix;
    int16_t x0, y0, x1, y1;          /* scissor, 1x pixels, inclusive */
    int tex;                         /* a texture from psp_gpu_tex_find/add, or -1 */
    uint8_t tfunc;                   /* TFUNC: function 0-4 */
    bool trgba, tdbl;                /* its alpha-from-texture and colour-doubling bits */
    bool min_linear, mag_linear;     /* the sampler: bilinear when minifying, magnifying */
    bool clamp_u, clamp_v;           /* clamp (else wrap) */
    uint32_t tenv;                   /* TEC: the environment colour */
    bool atest;                      /* the alpha test */
    uint8_t at_func, at_ref, at_mask;
    /* Step 4 */
    uint8_t mip;                     /* mipmaps: 0 none, 1 nearest level, 2 between two */
    bool lod_const;                  /* TLEVEL constant: the level is lod_bias */
    float lod_bias;
    uint8_t aniso;                   /* anisotropic filtering's most samples (1 = off) */
    bool fog;                        /* fog towards fog_color */
    uint32_t fog_color;
    bool spec;                       /* add the separate specular colour */
    bool stencil;                    /* the stencil test and its operations (STE) */
    uint8_t st_func, st_ref, st_mask, sop_fail, sop_zfail, sop_zpass;
    bool st_write;                   /* without STE: the stencil takes st_ref where drawn
                                      * (clear mode, or alpha written: the PSP's stencil is
                                      * the buffer's alpha) */
} GpuState;

/* The GPU scale: the internal resolution (1 = 480 x 272, at most 8) and the
 * anti-aliasing factor (drawn that many times larger again, averaged down when shown;
 * resolution x aa is at most 16, aa lowered to fit). From the next list on. */
void psp_gpu_set_scale(int resolution, int aa);
/* Selects the GPU copy of the displayed buffer at VRAM offset fbp (made at the first
 * draw; `vram` is that buffer in VRAM, read when the game wrote it itself). False if
 * there is none (the GPU renderer isn't running, or it couldn't be made). */
bool psp_gpu_ge_target(uint32_t fbp, int psm, int fbw, const uint8_t *vram);
/* The scale the GPU copies are drawn at (game thread). */
int psp_gpu_ge_scale(void);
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
/* Step 3: textures, decoded to RGBA by ge.c and kept on the GPU by a key (ge.c's
 * hash of the texture's place, format, CLUT and bytes). -1 if there is none. Valid
 * until the end of the display list it was found in. */
int psp_gpu_tex_find(uint64_t key);
/* The texture is w x h RGBA (R in the low byte), with `levels` mipmap levels (each half
 * the size of the one before, at least 1 x 1), one after another in rgba; returns its
 * number, or -1. */
int psp_gpu_tex_add(uint64_t key, const uint32_t *rgba, int w, int h, int levels);

/* Step 5: true while the selected target is GPU-only: the software GE skips its
 * primitives (VRAM goes stale until copied back). */
bool psp_gpu_ge_owned(void);
/* VRAM offsets off..off+len-1 are about to be read (a texture, a CLUT, a block transfer,
 * a snapshot) or drawn by the software GE: GPU-only targets there are copied back. */
void psp_gpu_ge_sync_vram(uint32_t off, uint32_t len);
/* The game displayed this buffer: its next draw starts a new frame. */
void psp_gpu_ge_frame_end(uint32_t fbp, int psm, int fbw);
/* --gpu-both: the software GE draws every frame as well (never GPU-only). */
void psp_gpu_set_keep_software(bool on);
/* Frames shown GPU-only and with both renderers, and copy-backs so far. */
void psp_gpu_ge_stats(uint32_t *frames_only, uint32_t *frames_both, uint32_t *copybacks);

/* The picture effects (settings.h: brightness -50..50, contrast, gamma and saturation in
 * percent, sharpen 0..100, FXAA), applied to the finished picture on the GPU before it
 * is scaled to the window. The defaults (0, 100, 100, 100, 0, off) turn them off. */
void psp_gpu_set_post(int brightness, int contrast, int gamma, int saturation, int sharpen, bool fxaa);
/* See-through 3D effects (additive or alpha-blended, depth-tested, no depth writes)
 * that cover the picture many times over are drawn into a smaller picture and laid
 * over it (gpu.c fx_run). mode: 0 off (full size), 1 the anti-aliasing's factor smaller
 * (the internal resolution; the default), 2 twice that, 3 four times. From the next
 * flush. */
void psp_gpu_set_effects_resolution(int mode);
/* Runs drawn that way so far (tests). */
uint32_t psp_gpu_fx_runs(void);
/* The internal resolution x anti-aliasing the GPU last couldn't make its pictures at
 * (out of graphics memory, or too large for the card), or 0. The CPU's 1x picture is
 * shown meanwhile. */
int psp_gpu_failed_scale(void);

/* Main thread: the GPU picture of the displayed buffer, if it is complete and VRAM
 * holds nothing the game wrote itself since; else NULL (show the software picture). */
SDL_Texture *psp_gpu_ge_shown(uint32_t fbp, int psm, int fbw);
/* Tests: the GPU copy's pixels (RGBA, scale x 480 by scale x 272). */
bool psp_gpu_ge_download(uint32_t fbp, uint32_t *rgba, int *w, int *h);
/* Tests: with anti-aliasing, the averaged picture psp_gpu_ge_shown last made. */
bool psp_gpu_ge_download_shown(uint32_t fbp, uint32_t *rgba, int *w, int *h);

#endif
