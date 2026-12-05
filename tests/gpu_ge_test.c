/* The GPU renderer, steps 2-3 (gpu.c + ge.c): primitives drawn into a displayed buffer
 * are drawn on the GPU too. Draws a scene of what they cover (clears, flat and Gouraud
 * triangles, sprites, blending, the depth test, culling, lines, points; textures in
 * every format, the texture functions, filtering, wrap and clamp, the alpha test, a
 * perspective-correct textured quad) through libgu and compares the GPU's picture with
 * VRAM's (the software GE's, unchanged), at 1x and at 2x. Then: fog (not on the GPU
 * yet) must hide the GPU picture until the next full clear, and a pixel the game writes itself must hide it too until the
 * next list copies VRAM up again.
 *   chexa-gpu-ge-test [--scale N] [--png FILE]
 * Skips (77) where there is no Vulkan device. In the cloud: Mesa's lavapipe. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "ge.h"
#include "gpu.h"
#include "gu.h"
#include "psp_imports.h"

static int failures;
static _Alignas(64) uint32_t g_list[0x4000];

#define CHECK(cond, ...)                         \
    do {                                         \
        int ok_ = (cond);                        \
        printf(ok_ ? "ok    " : "FAIL  ");       \
        if (!ok_) failures++;                    \
        printf(__VA_ARGS__);                     \
        printf("\n");                            \
    } while (0)

typedef struct { uint16_t u, v; uint32_t color; int16_t x, y, z; } TexVtx;
typedef struct { uint32_t color; int16_t x, y, z; } ColVtx;
typedef struct { uint32_t color; float x, y, z; } Col3D;

static uint32_t *vram32(void) { return (uint32_t *)psp_ge_vram(); }

static void begin(void)
{
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuDrawBuffer(GU_PSM_8888, 0, 512);
    sceGuDispBuffer(480, 272, 0x88000, 512);
    sceGuDepthBuffer(0x110000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuDepthRange(0xFFFF, 0);
    sceGuDisable(GU_SCISSOR_TEST);
    sceGuShadeModel(1);
}

static void end(void)
{
    sceGuFinish();
    sceGuSync(0, 0);
}

static void clear(uint32_t color)
{
    sceGuClearColor(color);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT | GU_FAST_CLEAR_BIT);
}

static void sprite(uint32_t color, int x0, int y0, int x1, int y1, int z)
{
    ColVtx *s = sceGuGetMemory(2 * sizeof *s);
    s[0] = (ColVtx){color, (int16_t)x0, (int16_t)y0, (int16_t)z};
    s[1] = (ColVtx){color, (int16_t)x1, (int16_t)y1, (int16_t)z};
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, s);
}

static void tex_sprite(uint32_t color, int x0, int y0, int x1, int y1, int u1, int v1)
{
    TexVtx *q = sceGuGetMemory(2 * sizeof *q);
    q[0] = (TexVtx){0, 0, color, (int16_t)x0, (int16_t)y0, 0};
    q[1] = (TexVtx){(uint16_t)u1, (uint16_t)v1, color, (int16_t)x1, (int16_t)y1, 0};
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, q);
}

/* Step 3: textures in every format the game uses, the texture functions, filtering,
 * the alpha test, and a perspective-correct textured 3D quad. */
static void textured(void)
{
    static _Alignas(16) uint32_t check[8 * 8], grad[16 * 16], swz[16 * 16];
    static _Alignas(16) uint16_t t4444[16 * 16], t5551[16 * 16];
    static _Alignas(16) uint8_t t4[8 * 8 / 2], t8[16 * 16];
    static _Alignas(16) uint32_t clut[256];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            check[y * 8 + x] = ((x ^ y) & 1) ? 0xFFFFFFFF : 0xFF000000;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            grad[y * 16 + x] = 0xFF000000u | (uint32_t)(x * 16) | (uint32_t)(y * 16) << 8 | (uint32_t)((x ^ y) * 16) << 16;
            t4444[y * 16 + x] = (uint16_t)(x | (y << 4) | ((15 - x) << 8) | ((x + y) / 2) << 12);
            t5551[y * 16 + x] = (uint16_t)((x * 2) | (y * 2) << 5 | 31 << 10 | (((x + y) & 2) ? 0x8000 : 0));
            t8[y * 16 + x] = (uint8_t)(x * 16 + y);
            swz[y * 16 + x] = 0xFF000000u | (uint32_t)(y * 16 + x) * 0x010203u;
        }
    for (int i = 0; i < 4 * 8; i++)
        t4[i] = (uint8_t)(i * 7);
    for (int i = 0; i < 256; i++)
        clut[i] = 0xFF000000u | (uint32_t)i | (uint32_t)(255 - i) << 8 | (uint32_t)((i * 3) & 255) << 16;

    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexFilter(0, 0);
    sceGuTexWrap(0, 0);
    /* 8888 checkerboard, replace, 4x nearest. */
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 8, 8, 8, check);
    sceGuTexFunc(3, 1);
    tex_sprite(0xFFFFFFFF, 0, 236, 32, 268, 8, 8);
    /* CLUT4, modulated by the vertex colour. */
    sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
    sceGuClutLoad(32, clut);
    sceGuTexMode(GU_PSM_T4, 0, 0, 0);
    sceGuTexImage(0, 8, 8, 8, t4);
    sceGuTexFunc(0, 1);
    tex_sprite(0xFF80FF80, 36, 236, 68, 268, 8, 8);
    /* CLUT8, wrapped twice across, the blend function with the environment colour. */
    sceGuTexMode(GU_PSM_T8, 0, 0, 0);
    sceGuTexImage(0, 16, 16, 16, t8);
    sceGuTexEnvColor(0x0000FF);
    sceGuTexFunc(2, 0);
    tex_sprite(0xFF00FF00, 72, 236, 104, 268, 32, 32);
    /* 4444, bilinear, decal with its alpha, blended. */
    sceGuTexFilter(1, 1);
    sceGuTexMode(GU_PSM_4444, 0, 0, 0);
    sceGuTexImage(0, 16, 16, 16, t4444);
    sceGuTexFunc(1, 1);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(0, 2, 3, 0, 0);
    tex_sprite(0xFF4080C0, 108, 220, 156, 268, 16, 16);
    sceGuDisable(GU_BLEND);
    /* 5551 with holes: the alpha test drops them. */
    sceGuTexFilter(0, 0);
    sceGuTexMode(GU_PSM_5551, 0, 0, 0);
    sceGuTexImage(0, 16, 16, 16, t5551);
    sceGuTexFunc(3, 1);
    sceGuEnable(GU_ALPHA_TEST);
    sceGuAlphaFunc(6, 0, 0xFF); /* greater than 0 */
    tex_sprite(0xFFFFFFFF, 160, 236, 192, 268, 16, 16);
    sceGuDisable(GU_ALPHA_TEST);
    /* A swizzled 8888 texture, add, doubled colour off; clamped. */
    sceGuTexWrap(1, 1);
    sceGuTexMode(GU_PSM_8888, 0, 0, 1);
    sceGuTexImage(0, 16, 16, 16, swz);
    sceGuTexFunc(4, 0);
    tex_sprite(0xFF202020, 300, 236, 348, 268, 24, 24); /* past the edge: clamped */
    /* Minified (2 texels a pixel), bilinear: the sprite's minifying filter. */
    sceGuTexWrap(0, 0);
    sceGuTexFilter(1, 0);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 16, 16, 16, grad);
    sceGuTexFunc(3, 1);
    tex_sprite(0xFFFFFFFF, 352, 236, 360, 244, 16, 16);

    /* A perspective quad, bilinear, wrapped three times: perspective-correct coordinates. */
    sceGuTexFilter(1, 1);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(60.0f, 480.0f / 272.0f, 0.5f, 100.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 at = {1.6f, -0.2f, -3.0f};
    sceGumTranslate(&at);
    sceGumRotateX(-1.1f);
    sceGumUpdateMatrix();
    typedef struct { float u, v; uint32_t color; float x, y, z; } TexCol3D;
    TexCol3D *w = sceGuGetMemory(6 * sizeof *w);
    w[0] = (TexCol3D){0, 0, 0xFFFFFFFF, -0.6f, -0.8f, 0};
    w[1] = (TexCol3D){3, 0, 0xFFFFFFFF, 0.6f, -0.8f, 0};
    w[2] = (TexCol3D){3, 3, 0xFFFFFFFF, 0.6f, 0.8f, 0};
    w[3] = (TexCol3D){0, 0, 0xFFFFFFFF, -0.6f, -0.8f, 0};
    w[4] = (TexCol3D){3, 3, 0xFFFFFFFF, 0.6f, 0.8f, 0};
    w[5] = (TexCol3D){0, 3, 0xFFFFFFFF, -0.6f, 0.8f, 0};
    sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF, 6, NULL, w);
    sceGuDisable(GU_TEXTURE_2D);
}

/* Everything steps 2 and 3 draw. */
static void scene(void)
{
    begin();
    clear(0xFF400000);
    sprite(0xFF0000FF, 10, 10, 60, 40, 0);

    ColVtx *t = sceGuGetMemory(6 * sizeof *t);
    t[0] = (ColVtx){0xFF0000FF, 100, 10, 0}; /* Gouraud */
    t[1] = (ColVtx){0xFF00FF00, 180, 90, 0};
    t[2] = (ColVtx){0xFFFF0000, 100, 90, 0};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 3, NULL, t);
    sceGuShadeModel(0);                       /* flat: the last vertex's colour */
    t = sceGuGetMemory(3 * sizeof *t);
    t[0] = (ColVtx){0xFF0000FF, 190, 10, 0};
    t[1] = (ColVtx){0xFF00FF00, 250, 70, 0};
    t[2] = (ColVtx){0xFF00FFFF, 195, 85, 0};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 3, NULL, t);
    sceGuShadeModel(1);

    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(0, 2, 3, 0, 0);            /* 50% white over the red sprite */
    sprite(0x80FFFFFF, 30, 20, 50, 30, 0);
    sceGuBlendFunc(0, 10, 10, 0x808080, 0xFFFFFF); /* add: half the source plus the buffer */
    sprite(0xFF00FF40, 10, 50, 60, 80, 0);
    sceGuBlendFunc(1, 10, 10, 0xFFFFFF, 0xFFFFFF); /* subtract the buffer from the source */
    sprite(0xFFFFFFFF, 10, 90, 60, 110, 0);
    sceGuBlendFunc(4, 10, 10, 0, 0);          /* max */
    sprite(0xFF20FF20, 10, 120, 60, 140, 0);
    sceGuDisable(GU_BLEND);

    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthFunc(7);                        /* GEQUAL: larger is nearer here */
    sprite(0xFF00FF00, 300, 10, 340, 50, 1000);
    sprite(0xFFFFFFFF, 320, 30, 360, 70, 500);
    t = sceGuGetMemory(3 * sizeof *t);        /* a slanted triangle through the sprite */
    t[0] = (ColVtx){0xFFFF00FF, 290, 20, 1500};
    t[1] = (ColVtx){0xFFFF00FF, 370, 40, 0};
    t[2] = (ColVtx){0xFFFF00FF, 290, 60, 1500};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 3, NULL, t);
    sceGuDisable(GU_DEPTH_TEST);

    /* Transformed triangles, one facing away and culled. */
    static ScePspFMatrix4 stack[16];
    sceGumSetMatrixStack(stack, 4, 4, 8, 0);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumOrtho(-1, 1, -1, 1, -1, 1);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    ScePspFVector3 move = {0, -0.5f, 0};
    sceGumTranslate(&move);
    sceGumUpdateMatrix();
    sceGuFrontFace(1); /* GU_CCW */
    sceGuEnable(GU_CULL_FACE);
    Col3D *w = sceGuGetMemory(6 * sizeof *w);
    w[0] = (Col3D){0xFFFFFF00, -0.2f, -0.2f, 0};
    w[1] = (Col3D){0xFFFFFF00, 0.2f, -0.2f, 0};
    w[2] = (Col3D){0xFFFFFF00, 0.0f, 0.2f, 0};
    w[3] = (Col3D){0xFF00FFFF, 0.4f, -0.2f, 0};
    w[4] = (Col3D){0xFF00FFFF, 0.5f, 0.2f, 0};
    w[5] = (Col3D){0xFF00FFFF, 0.6f, -0.2f, 0};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF, 6, NULL, w);
    sceGuDisable(GU_CULL_FACE);

    ColVtx *l = sceGuGetMemory(4 * sizeof *l); /* lines and points */
    l[0] = (ColVtx){0xFFFFFFFF, 400, 100, 0};
    l[1] = (ColVtx){0xFFFFFFFF, 460, 100, 0};
    l[2] = (ColVtx){0xFF00FF00, 400, 110, 0};
    l[3] = (ColVtx){0xFF00FF00, 400, 160, 0};
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, NULL, l);
    ColVtx *p = sceGuGetMemory(2 * sizeof *p);
    p[0] = (ColVtx){0xFF0000FF, 420, 130, 0};
    p[1] = (ColVtx){0xFFFF0000, 430, 130, 0};
    sceGuDrawArray(GU_POINTS, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, p);
    textured();
    end();
}

static int SDLCALL scene_thread(void *arg)
{
    (void)arg;
    scene();
    return 0;
}

static int diff(uint32_t a, uint32_t b)
{
    int m = 0;
    for (int ch = 0; ch < 24; ch += 8) {
        int d = abs((int)((a >> ch) & 255) - (int)((b >> ch) & 255));
        m = d > m ? d : m;
    }
    return m;
}

/* The GPU's picture against the software GE's at the same size: VRAM at 1x, and above
 * that the software GE's own internal-resolution copy (drawn alongside in this test). */
static void compare(int n, const char *png)
{
    static uint32_t gpu[480 * 4 * 272 * 4], ref[480 * 4 * 272 * 4];
    int w = 0, h = 0;
    bool got = psp_gpu_ge_download(0, gpu, &w, &h);
    CHECK(got && w == 480 * n && h == 272 * n, "%dx: GPU picture read back (%d x %d)", n, w, h);
    if (!got)
        return;
    if (n == 1) {
        for (int y = 0; y < 272; y++)
            memcpy(ref + y * 480, vram32() + y * 512, 480 * 4);
    } else {
        PspGeShadow sh;
        bool have = psp_ge_shadow_lock(0, 512, GU_PSM_8888, &sh);
        CHECK(have && sh.scale == n, "%dx: the software GE's %dx copy to compare with", n, n);
        if (!have)
            return;
        bool ok = sh.scale == n;
        for (int y = 0; ok && y < h; y++)
            memcpy(ref + (size_t)y * w, sh.px + (size_t)y * sh.stride * 4, (size_t)w * 4);
        psp_ge_shadow_unlock();
        if (!ok)
            return;
    }
    int bad = 0, fx = -1, fy = -1;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (diff(gpu[(size_t)y * w + x], ref[(size_t)y * w + x]) > 3) {
                if (!bad)
                    fx = x, fy = y;
                bad++;
            }
    /* Edges may fall on the other side of a pixel centre (other rounding). */
    int allowed = w * h / 200;
    CHECK(bad <= allowed, "%dx: GPU matches the software picture: %d of %d pixels differ by more than 3 "
          "(at most %d allowed; first at %d,%d)", n, bad, w * h, allowed, fx, fy);
    /* Inside shapes they must agree (1x coordinates). */
    static const int pts[][2] = {{5, 5},     {15, 15},  {40, 25},  {30, 60},  {30, 100}, {30, 130},
                                 {120, 70},  {200, 50}, {335, 45}, {350, 60}, {300, 40}, {240, 204},
                                 {420, 100}, {400, 130}, {420, 130}, {290, 204},
                                 /* step 3: textures */
                                 {5, 241},   {9, 241},  {45, 245}, {80, 250}, {130, 240}, {170, 250},
                                 {176, 250}, {320, 250}, {345, 265}, {380, 170}};
    /* (The minified sprite at 352,236 is only in the count above: at 3x its texel
     * coordinates fall exactly between texels at these points.) */
    for (size_t i = 0; i < SDL_arraysize(pts); i++) {
        size_t at = (size_t)(pts[i][1] * n + n / 2) * w + pts[i][0] * n + n / 2;
        CHECK(diff(gpu[at], ref[at]) <= 2, "%dx: pixel %d,%d GPU %06X software %06X", n, pts[i][0], pts[i][1],
              (unsigned)(gpu[at] & 0xFFFFFF), (unsigned)(ref[at] & 0xFFFFFF));
    }
    if (png) {
        SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ABGR8888, gpu, w * 4);
        if (s) {
            SDL_SaveBMP(s, png);
            SDL_DestroySurface(s);
        }
    }
}

int main(int argc, char **argv)
{
    int scale = 1;
    const char *png = NULL;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--scale"))
            scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--png"))
            png = argv[++i];
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("skip: no video (%s)\n", SDL_GetError());
        return 77;
    }
    SDL_Window *win = SDL_CreateWindow("gpu ge test", 480, 272, 0);
    SDL_Renderer *r = NULL;
    if (!win || !psp_gpu_init(win, &r)) {
        printf("skip: no GPU device here\n");
        return 77;
    }
    psp_ge_set_gpu(true);
    psp_gpu_set_scale(scale);
    if (scale > 1)
        psp_ge_set_render_scale(scale); /* the software GE's copy at that size, to compare with */
    CHECK(sceGuInit() == 0, "sceGuInit");
    sceDisplaySetFrameBuf(psp_ge_vram(), 512, GU_PSM_8888, 0); /* buffer 0 is displayed */

    /* The game draws on its own thread, as here; the display reads on the main one. */
    SDL_Thread *th = SDL_CreateThread(scene_thread, "game", NULL);
    SDL_WaitThread(th, NULL);
    compare(scale, png);
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) != NULL, "the GPU picture is shown (everything was on the GPU)");

    /* Fog: not on the GPU yet, so the software picture is shown. */
    begin();
    static ScePspFMatrix4 st2[16];
    sceGumSetMatrixStack(st2, 4, 4, 8, 0);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumOrtho(-1, 1, -1, 1, -1, 1);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuFog(0.0f, 2.0f, 0xFF000000);
    sceGuEnable(GU_FOG);
    Col3D *f = sceGuGetMemory(3 * sizeof *f);
    f[0] = (Col3D){0xFFFFFFFF, 0.6f, -0.2f, -0.5f};
    f[1] = (Col3D){0xFFFFFFFF, 0.95f, -0.2f, -0.5f};
    f[2] = (Col3D){0xFFFFFFFF, 0.775f, 0.2f, -0.5f};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF, 3, NULL, f);
    sceGuDisable(GU_FOG);
    end();
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) == NULL, "fog (not on the GPU yet): the software picture is shown");

    /* The next full clear starts a picture the GPU can show again. */
    begin();
    clear(0xFF004000);
    sprite(0xFF0000FF, 10, 10, 60, 40, 0);
    end();
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) != NULL, "after a full clear the GPU picture is shown again");

    /* The game writes a pixel itself (as a movie does): software picture until the next
     * list, which copies VRAM up again. */
    vram32()[100 * 512 + 100] = 0xFF123456;
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) == NULL, "a pixel the game wrote: the software picture is shown");
    begin();
    sprite(0xFF0000FF, 10, 10, 20, 20, 0);
    end();
    static uint32_t gpu[480 * 4 * 272 * 4];
    int w = 0, h = 0;
    psp_gpu_ge_download(0, gpu, &w, &h);
    uint32_t got = w ? gpu[(size_t)(100 * scale + scale / 2) * w + 100 * scale + scale / 2] : 0;
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) != NULL && (got & 0xFFFFFF) == 0x123456,
          "the next list copies it up: GPU picture shown, with that pixel (%06X)", (unsigned)(got & 0xFFFFFF));

    psp_gpu_shutdown();
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
