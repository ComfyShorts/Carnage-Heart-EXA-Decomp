/* sceDisplay: the frame buffer being shown, vertical blank timing, and the hand-off
 * to the SDL window (psp_display_snapshot) and the screenshot option. */
#include "ge.h"
#include "psp_imports.h"
#include "psp_shim.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#define VBLANK_NS 16683350ull /* 59.94 Hz */

static SDL_SpinLock g_lock;
static void *g_top;
static int g_bufw, g_psm;
static uint32_t g_frames;          /* sceDisplaySetFrameBuf calls with a buffer */
static uint64_t g_start_ns;
/* Paused by the settings menu (psp_display_set_paused): the vertical blanks stop, so
 * the game waits in sceDisplayWaitVblankStartCB and its clock doesn't jump after. */
static SDL_AtomicInt g_paused;
static uint64_t g_pause_from_ns, g_paused_ns; /* under g_lock */
static char g_shot_path[512];
static bool g_shot_done;
/* Port: --fast (docs/mod-features/fast-forward.md). The PSP clock is a counter that
 * moves one vertical blank each time the game waits for one, instead of real time, so
 * frames run as fast as they can be drawn and the game sees the same timing. */
static bool g_fast;
static uint64_t g_fast_ns;

static void init_once(void)
{
    if (!g_start_ns)
        g_start_ns = SDL_GetTicksNS();
}

/* Nanoseconds of PSP time since start: the paused stretches left out. */
static uint64_t clock_ns(void)
{
    init_once();
    if (g_fast) { /* under g_lock: 64-bit reads aren't atomic in the 32-bit build */
        SDL_LockSpinlock(&g_lock);
        uint64_t t = g_fast_ns;
        SDL_UnlockSpinlock(&g_lock);
        return t;
    }
    uint64_t now = SDL_GetTicksNS();
    SDL_LockSpinlock(&g_lock);
    uint64_t paused = g_paused_ns + (SDL_GetAtomicInt(&g_paused) ? now - g_pause_from_ns : 0);
    SDL_UnlockSpinlock(&g_lock);
    return now - g_start_ns - paused;
}

static uint32_t vcount(void)
{
    return (uint32_t)(clock_ns() / VBLANK_NS);
}

void psp_display_set_fast(bool fast)
{
    g_fast = fast;
}

void psp_display_set_paused(bool paused)
{
    init_once();
    uint64_t now = SDL_GetTicksNS();
    SDL_LockSpinlock(&g_lock);
    bool was = SDL_GetAtomicInt(&g_paused) != 0;
    if (paused && !was)
        g_pause_from_ns = now;
    else if (!paused && was)
        g_paused_ns += now - g_pause_from_ns;
    SDL_SetAtomicInt(&g_paused, paused);
    SDL_UnlockSpinlock(&g_lock);
}

bool psp_display_paused(void) { return SDL_GetAtomicInt(&g_paused) != 0; }

/* Pixel i of a buffer as RGBA (opaque: the display ignores alpha, it holds the stencil). */
static inline uint32_t pixel(const uint8_t *src, size_t i, int psm)
{
    if (psm == 3)
        return ((const uint32_t *)src)[i] | 0xFF000000u;
    uint16_t p = ((const uint16_t *)src)[i];
    uint32_t r, g, b;
    if (psm == 0) {
        r = p & 31; g = (p >> 5) & 63; b = p >> 11;
        r = r << 3 | r >> 2; g = g << 2 | g >> 4; b = b << 3 | b >> 2;
    } else if (psm == 1) {
        r = p & 31; g = (p >> 5) & 31; b = (p >> 10) & 31;
        r = r << 3 | r >> 2; g = g << 3 | g >> 2; b = b << 3 | b >> 2;
    } else {
        r = (p & 15) * 17; g = ((p >> 4) & 15) * 17; b = ((p >> 8) & 15) * 17;
    }
    return r | g << 8 | b << 16 | 0xFF000000u;
}

static void convert(uint32_t *rgba, const uint8_t *src, int bufw, int psm)
{
    for (int y = 0; y < PSP_SCREEN_H; y++)
        for (int x = 0; x < PSP_SCREEN_W; x++)
            rgba[y * PSP_SCREEN_W + x] = pixel(src, (size_t)y * bufw + x, psm);
}

bool psp_display_snapshot(uint32_t *rgba, uint32_t *frame_number)
{
    SDL_LockSpinlock(&g_lock);
    void *top = g_top;
    int bufw = g_bufw, psm = g_psm;
    uint32_t n = g_frames;
    SDL_UnlockSpinlock(&g_lock);
    if (frame_number)
        *frame_number = n;
    if (!top || bufw < PSP_SCREEN_W)
        return false;
    uintptr_t off = (uintptr_t)((uint8_t *)top - psp_ge_vram());
    if (off < PSP_EDRAM_SIZE)
        psp_ge_sync_vram((uint32_t)off, (uint32_t)(bufw * (psm == 3 ? 4 : 2) * PSP_SCREEN_H));
    convert(rgba, top, bufw, psm);
    return true;
}

/* The internal resolution's picture: each output pixel the average of aa x aa shadow
 * pixels; a row the game wrote itself (VRAM differs from the GE's mirror) shows VRAM's
 * pixels, enlarged. */
bool psp_display_snapshot_hi(uint32_t *rgba, int res, int aa, int *w, int *h)
{
    SDL_LockSpinlock(&g_lock);
    void *top = g_top;
    int bufw = g_bufw, psm = g_psm;
    SDL_UnlockSpinlock(&g_lock);
    if (!top || bufw < PSP_SCREEN_W)
        return false;
    PspGeShadow sh;
    uintptr_t off = (uintptr_t)((uint8_t *)top - psp_ge_vram());
    if (res < 1)
        res = 1;
    if (aa < 1)
        aa = 1;
    bool have = res * aa > 1 && off < PSP_EDRAM_SIZE && psp_ge_shadow_lock((uint32_t)off, bufw, psm, &sh);
    if (have && sh.scale != res * aa) {
        psp_ge_shadow_unlock();
        have = false;
    }
    if (!have) {
        /* No large copy (yet): VRAM's picture, enlarged so the size stays the same. */
        int ow = PSP_SCREEN_W * res;
        for (int y = 0; y < PSP_SCREEN_H * res; y++)
            for (int x = 0; x < ow; x++)
                rgba[(size_t)y * ow + x] = pixel(top, (size_t)(y / res) * bufw + x / res, psm);
        *w = ow;
        *h = PSP_SCREEN_H * res;
        return true;
    }
    int ow = PSP_SCREEN_W * res, n = sh.scale, bp = psm == 3 ? 4 : 2;
    size_t rb = (size_t)bufw * bp;
    float inv = 1.0f / (float)(aa * aa);
    for (int y = 0; y < PSP_SCREEN_H; y++) {
        const uint8_t *vrow = (const uint8_t *)top + y * rb;
        bool own = memcmp(vrow, sh.mirror + y * rb, (size_t)PSP_SCREEN_W * bp) != 0;
        for (int sy = 0; sy < res; sy++) {
            uint32_t *o = rgba + (size_t)(y * res + sy) * ow;
            if (own) {
                for (int x = 0; x < ow; x++)
                    o[x] = pixel(vrow, (size_t)(x / res), psm);
                continue;
            }
            size_t r0 = (size_t)(y * n + sy * aa) * sh.stride;
            if (aa == 1) {
                for (int x = 0; x < ow; x++)
                    o[x] = pixel(sh.px, r0 + x, psm);
                continue;
            }
            for (int x = 0; x < ow; x++) {
                uint32_t acc[3] = {0, 0, 0};
                for (int j = 0; j < aa; j++)
                    for (int i = 0; i < aa; i++) {
                        uint32_t c = pixel(sh.px, r0 + (size_t)j * sh.stride + (size_t)x * aa + i, psm);
                        acc[0] += c & 255;
                        acc[1] += (c >> 8) & 255;
                        acc[2] += (c >> 16) & 255;
                    }
                o[x] = (uint32_t)(acc[0] * inv + 0.5f) | (uint32_t)(acc[1] * inv + 0.5f) << 8 |
                       (uint32_t)(acc[2] * inv + 0.5f) << 16 | 0xFF000000u;
            }
        }
    }
    psp_ge_shadow_unlock();
    *w = ow;
    *h = PSP_SCREEN_H * res;
    return true;
}

bool psp_display_buffer(uint32_t *off, int *bufw, int *psm)
{
    SDL_LockSpinlock(&g_lock);
    void *top = g_top;
    *bufw = g_bufw;
    *psm = g_psm;
    SDL_UnlockSpinlock(&g_lock);
    if (!top)
        return false;
    uintptr_t o = (uintptr_t)((uint8_t *)top - psp_ge_vram());
    if (o >= PSP_EDRAM_SIZE)
        return false;
    *off = (uint32_t)o;
    return true;
}

uint32_t psp_display_frame_count(void)
{
    SDL_LockSpinlock(&g_lock);
    uint32_t n = g_frames;
    SDL_UnlockSpinlock(&g_lock);
    return n;
}

void psp_display_request_screenshot(const char *path)
{
    snprintf(g_shot_path, sizeof g_shot_path, "%s", path);
    g_shot_done = false;
}

#define MAX_SHOTS 64
static struct { uint32_t frame; char path[512]; } g_shots[MAX_SHOTS];
static int g_shot_count;

void psp_display_request_screenshot_at(uint32_t frame, const char *path)
{
    if (g_shot_count < MAX_SHOTS) {
        g_shots[g_shot_count].frame = frame;
        snprintf(g_shots[g_shot_count].path, sizeof g_shots[0].path, "%s", path);
        g_shot_count++;
    }
}

/* port: --shots-only: the GE draws only the frames just before a --shot (and the shot's
 * own), so long scripted runs aren't held up by pictures nobody sees. */
bool g_psp_shots_only;

bool psp_display_draw_wanted(void)
{
    if (!g_psp_shots_only)
        return true;
    for (int i = 0; i < g_shot_count; i++)
        if (g_shots[i].frame >= g_frames && g_shots[i].frame - g_frames <= 8)
            return true;
    return false;
}

static void save_png(void *top, int bufw, int psm, const char *path, const char *what)
{
    SDL_Surface *s = SDL_CreateSurface(PSP_SCREEN_W, PSP_SCREEN_H, SDL_PIXELFORMAT_ABGR8888);
    if (!s)
        return;
    convert(s->pixels, top, bufw, psm);
    if (SDL_SavePNG(s, path))
        SDL_Log("[display] %s (#%u) saved to %s", what, (unsigned)g_frames, path);
    else
        SDL_Log("[display] can't save %s: %s", path, SDL_GetError());
    SDL_DestroySurface(s);
}

static void save_screenshot(void *top, int bufw, int psm)
{
    save_png(top, bufw, psm, g_shot_path, "first drawn frame");
}

/* ---- imports ---- */

int32_t sceDisplaySetMode(int mode, int width, int height)
{
    PSP_TRACE(0, "%d, %d, %d", mode, width, height);
    return 0;
}

int32_t sceDisplaySetFrameBuf(void *top, int bufw, int psm, int sync)
{
    SDL_LockSpinlock(&g_lock);
    g_top = top;
    g_bufw = bufw;
    g_psm = psm & 3;
    if (top)
        g_frames++;
    SDL_UnlockSpinlock(&g_lock);
    PSP_TRACE(0, "%p, %d, %d, %d", top, bufw, psm, sync);
    if (top) {
        uintptr_t off = (uintptr_t)((uint8_t *)top - psp_ge_vram());
        if (off < PSP_EDRAM_SIZE)
            psp_ge_note_display((uint32_t)off, bufw, psm & 3);
    }
    /* Screenshots read VRAM: the GPU renderer's picture goes there first (step 5), only
     * on a frame that takes one (a copy-back every frame would change the timing). */
    bool shot_due = g_shot_path[0] && !g_shot_done;
    for (int i = 0; i < g_shot_count; i++)
        shot_due |= g_shots[i].frame == g_frames;
    if (top && shot_due) {
        uintptr_t off = (uintptr_t)((uint8_t *)top - psp_ge_vram());
        if (off < PSP_EDRAM_SIZE)
            psp_ge_sync_vram((uint32_t)off, (uint32_t)(bufw * ((psm & 3) == 3 ? 4 : 2) * PSP_SCREEN_H));
    }
    /* The first frame shown that the GE has drawn into. */
    if (top && g_shot_path[0] && !g_shot_done) {
        uint32_t off = (uint32_t)((uint8_t *)top - psp_ge_vram());
        if (off < PSP_EDRAM_SIZE && psp_ge_prims_into(off) > 0) {
            g_shot_done = true;
            save_screenshot(top, bufw, psm & 3);
        }
    }
    for (int i = 0; top && i < g_shot_count; i++)
        if (g_shots[i].frame == g_frames)
            save_png(top, bufw, psm & 3, g_shots[i].path, "frame");
    return 0;
}

int32_t sceDisplayGetFrameBuf(void **top, int *bufw, int *psm, int sync)
{
    SDL_LockSpinlock(&g_lock);
    if (top) *top = g_top;
    if (bufw) *bufw = g_bufw;
    if (psm) *psm = g_psm;
    SDL_UnlockSpinlock(&g_lock);
    PSP_TRACE(0, "%d", sync);
    return 0;
}

int32_t sceDisplayGetVcount(void)
{
    int32_t r = (int32_t)vcount();
    PSP_TRACE(r, NULL);
    return r;
}

int32_t sceDisplayWaitVblankStartCB(void)
{
    init_once();
    /* The settings menu's pause: no vertical blank comes until it ends. */
    while (SDL_GetAtomicInt(&g_paused)) {
        psp_kernel_run_callbacks();
        SDL_Delay(5);
    }
    uint64_t now = clock_ns();
    uint64_t next = (now / VBLANK_NS + 1) * VBLANK_NS;
    psp_kernel_run_callbacks();
    if (g_fast) {
        SDL_LockSpinlock(&g_lock);
        g_fast_ns = next;
        SDL_UnlockSpinlock(&g_lock);
    } else
        SDL_DelayPrecise(next - now);
    psp_kernel_run_callbacks();
    PSP_TRACE(0, NULL);
    return 0;
}

float sceDisplayGetFramePerSec(void)
{
    PSP_TRACE(59, NULL);
    return 59.94f;
}
