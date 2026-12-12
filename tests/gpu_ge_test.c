/* The GPU renderer, steps 2-5 (gpu.c + ge.c): primitives drawn into a displayed buffer
 * are drawn on the GPU too. Draws a scene of what they cover (clears, flat and Gouraud
 * triangles, sprites, blending, the depth test, culling, lines, points; textures in
 * every format, the texture functions, filtering, wrap and clamp, the alpha test, a
 * perspective-correct textured quad) through libgu and compares the GPU's picture with
 * VRAM's (the software GE's, unchanged), at 1x and at 2x. Then: fog (not on the GPU
 * yet) must hide the GPU picture until the next full clear, and a pixel the game writes itself must hide it too until the
 * next list copies VRAM up again. Step 5: after 30 whole frames the CPU stops drawing the
 * buffer, and a block transfer or a display snapshot gets the GPU's picture copied back.
 *   chexa-gpu-ge-test [--scale N] [--aa A] [--aniso S] [--png FILE]
 * With --aa the GPU draws N x A times larger and averages A x A pixels when shown.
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

/* Pictures read back, up to the GPU's largest scale (16x: 7680 x 4352). */
#define MAX_PIC ((size_t)480 * 16 * 272 * 16)
static uint32_t *pic_buf(int i)
{
    static uint32_t *b[4];
    if (!b[i])
        b[i] = malloc(MAX_PIC * sizeof *b[i]);
    if (!b[i]) {
        printf("FAIL  out of memory for a picture\n");
        exit(1);
    }
    return b[i];
}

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

/* Step 4: fog, the separate specular colour, the stencil, pixel masks, mipmaps and a
 * textured line, on a frame of their own. */
static void scene4(void)
{
    begin();
    sceGuClearColor(0xFF402000);
    sceGuClearDepth(0);
    sceGuClearStencil(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT | GU_STENCIL_BUFFER_BIT | GU_FAST_CLEAR_BIT);

    static ScePspFMatrix4 stack[16];
    sceGumSetMatrixStack(stack, 4, 4, 8, 0);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumOrtho(-1, 1, -1, 1, -1, 1);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();

    /* Fog across a triangle from no fog (z 0) to nearly all fog (z -0.9). */
    sceGuFog(0.0f, 1.0f, 0xFF2080FF);
    sceGuEnable(GU_FOG);
    Col3D *f = sceGuGetMemory(3 * sizeof *f);
    f[0] = (Col3D){0xFFFFFFFF, -0.95f, 0.95f, 0.0f};
    f[1] = (Col3D){0xFF00FF00, -0.45f, 0.95f, -0.9f};
    f[2] = (Col3D){0xFFFFFFFF, -0.95f, 0.45f, -0.45f};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF, 3, NULL, f);
    sceGuDisable(GU_FOG);

    /* The separate specular colour: a lit, textured quad (LMODE 1). */
    static _Alignas(16) uint32_t tex[16 * 16];
    for (int i = 0; i < 256; i++)
        tex[i] = 0xFF000000u | (uint32_t)((i & 15) * 8) | (uint32_t)((i >> 4) * 8) << 8 | 0x400000u;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 16, 16, 16, tex);
    sceGuTexFunc(0, 1);
    sceGuTexFilter(1, 1);
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_LIGHT0);
    sceGuLightMode(1);
    ScePspFVector3 dir = {0.3f, 0.2f, 1.0f};
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &dir);
    sceGuLightColor(0, GU_DIFFUSE, 0xFF808080);
    sceGuLightColor(0, GU_SPECULAR, 0xFFFFFFFF);
    sceGuAmbient(0xFF202020);
    sceGuSpecular(4.0f);
    sceGuColorMaterial(GU_AMBIENT | GU_DIFFUSE | GU_SPECULAR);
    typedef struct { float u, v; uint32_t color; float nx, ny, nz; float x, y, z; } LitVtx;
    LitVtx *lv = sceGuGetMemory(6 * sizeof *lv);
    lv[0] = (LitVtx){0, 0, 0xFFFFFFFF, -0.5f, 0.5f, 0.7f, -0.35f, 0.95f, 0};
    lv[1] = (LitVtx){1, 0, 0xFFFFFFFF, 0.5f, 0.5f, 0.7f, 0.05f, 0.95f, 0};
    lv[2] = (LitVtx){1, 1, 0xFFFFFFFF, 0.5f, -0.5f, 0.7f, 0.05f, 0.45f, 0};
    lv[3] = lv[0];
    lv[4] = lv[2];
    lv[5] = (LitVtx){0, 1, 0xFFFFFFFF, -0.5f, -0.5f, 0.7f, -0.35f, 0.45f, 0};
    sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_NORMAL_32BITF | GU_VERTEX_32BITF, 6, NULL,
                   lv);
    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_LIGHT0);
    sceGuLightMode(0);

    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 16, 16, 16, tex);
    sceGuTexFilter(0, 0);

    /* A textured line. */
    TexVtx *tl = sceGuGetMemory(2 * sizeof *tl);
    tl[0] = (TexVtx){0, 4, 0xFFFFFFFF, 250, 20, 0};
    tl[1] = (TexVtx){16, 4, 0xFFFFFFFF, 410, 20, 0};
    sceGuDrawArray(GU_LINES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, tl);
    sceGuDisable(GU_TEXTURE_2D);

    /* The stencil as the game uses it: zero a region, mark where a sprite passes the
     * depth test, then draw only where marked. */
    sceGuEnable(GU_STENCIL_TEST);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthFunc(7);
    sprite(0xFF000000, 250, 40, 400, 120, 2000);          /* depth 2000 in the left part */
    sceGuDepthFunc(1);
    sceGuStencilFunc(1, 0, 0xFF);                          /* always */
    sceGuStencilOp(1, 1, 1);                               /* zero */
    sprite(0x00000000, 250, 40, 400, 120, 0);
    sceGuDepthFunc(7);
    sceGuStencilFunc(1, 255, 0xFF);
    sceGuStencilOp(0, 0, 2);                               /* replace where depth passes */
    sceGuPixelMask(0xFFFFFFFF);                            /* writes nothing but the stencil */
    sprite(0xFFFFFFFF, 250, 40, 400, 120, 1000);
    sceGuPixelMask(0);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuStencilFunc(4, 0, 0xFF);                          /* 0 < stencil */
    sceGuStencilOp(0, 0, 0);
    sprite(0xFF00FFFF, 240, 30, 410, 130, 0);
    sceGuDisable(GU_STENCIL_TEST);

    /* Pixel masks: red kept, the rest written. */
    sceGuPixelMask(0x0000FF);
    sprite(0xFFFFFFFF, 300, 160, 400, 220, 0);
    sceGuPixelMask(0);
    end();
}

/* Step 4: mipmaps, a perspective floor with each level its own colour: nearest level
 * on the left, between two levels on the right. The GPU works out the level a little
 * differently from the software GE (the length of the texel step, where the software
 * GE takes its largest part), so the bands' edges move by a few pixels. */
static void scene5(void)
{
    begin();
    clear(0xFF402000);
    static ScePspFMatrix4 stack[16];
    sceGumSetMatrixStack(stack, 4, 4, 8, 0);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGuEnable(GU_TEXTURE_2D);
    /* Mipmaps: a perspective floor, each level its own colour, nearest level then
     * between two. */
    static _Alignas(16) uint32_t mip0[32 * 32], mip1[16 * 16], mip2[8 * 8], mip3[4 * 4];
    for (int i = 0; i < 32 * 32; i++) mip0[i] = (i ^ (i >> 5)) & 1 ? 0xFF0000FF : 0xFF0000C0;
    for (int i = 0; i < 16 * 16; i++) mip1[i] = 0xFF00C000;
    for (int i = 0; i < 8 * 8; i++) mip2[i] = 0xFFC00000;
    for (int i = 0; i < 4 * 4; i++) mip3[i] = 0xFFC0C0C0;
    sceGuTexMode(GU_PSM_8888, 3, 0, 0);
    sceGuTexImage(0, 32, 32, 32, mip0);
    sceGuTexImage(1, 16, 16, 16, mip1);
    sceGuTexImage(2, 8, 8, 8, mip2);
    sceGuTexImage(3, 4, 4, 4, mip3);
    sceGuTexFunc(3, 1);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(60.0f, 480.0f / 272.0f, 0.5f, 100.0f);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    typedef struct { float u, v; uint32_t color; float x, y, z; } TexCol3D;
    for (int pass = 0; pass < 2; pass++) {
        sceGuTexFilter(pass ? 7 : 4, 1); /* linear-mipmap-linear, or nearest-mipmap-nearest */
        sceGumLoadIdentity();
        ScePspFVector3 at = {pass ? 0.55f : -0.55f, -0.6f, -2.0f};
        sceGumTranslate(&at);
        sceGumRotateX(-1.35f);
        sceGumUpdateMatrix();
        TexCol3D *w = sceGuGetMemory(6 * sizeof *w);
        w[0] = (TexCol3D){0, 0, 0xFFFFFFFF, -0.45f, -0.2f, 0};
        w[1] = (TexCol3D){8, 0, 0xFFFFFFFF, 0.45f, -0.2f, 0};
        w[2] = (TexCol3D){8, 30, 0xFFFFFFFF, 0.45f, 6.0f, 0};
        w[3] = w[0];
        w[4] = w[2];
        w[5] = (TexCol3D){0, 30, 0xFFFFFFFF, -0.45f, 6.0f, 0};
        sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF, 6, NULL, w);
    }
    sceGuDisable(GU_TEXTURE_2D);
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

static const int k_pts1[][2] = {{5, 5},     {15, 15},  {40, 25},  {30, 60},  {30, 100}, {30, 130},
                                {120, 70},  {200, 50}, {335, 45}, {350, 60}, {300, 40}, {240, 204},
                                {420, 100}, {400, 130}, {420, 130}, {290, 204},
                             /* step 3: textures */
                                {5, 241},   {9, 241},  {45, 245}, {80, 250}, {130, 240}, {170, 250},
                                {176, 250}, {320, 250}, {345, 265}, {380, 170}};
/* (The minified sprite at 352,236 is only in the whole-picture count: at 3x its texel
 * coordinates fall exactly between texels at its centres.) */

/* The GPU's picture against the software GE's at the same size: VRAM at 1x, and above
 * that the software GE's own internal-resolution copy (drawn alongside in this test). */
static void compare(int n, const char *png, const int (*pts)[2], size_t npts, const char *what, int permille)
{
    uint32_t *gpu = pic_buf(0), *ref = pic_buf(1);
    int w = 0, h = 0;
    bool got = psp_gpu_ge_download(0, gpu, &w, &h);
    CHECK(got && w == 480 * n && h == 272 * n, "%dx %s: GPU picture read back (%d x %d)", n, what, w, h);
    if (!got)
        return;
    if (n == 1) {
        for (int y = 0; y < 272; y++)
            memcpy(ref + y * 480, vram32() + y * 512, 480 * 4);
    } else if (n > 8) {
        /* Larger than the software GE draws (8x): inside shapes the GPU's pixels must
         * match VRAM's 1x ones. */
        for (size_t i = 0; i < npts; i++) {
            uint32_t g = gpu[(size_t)(pts[i][1] * n + n / 2) * w + pts[i][0] * n + n / 2];
            uint32_t v = vram32()[pts[i][1] * 512 + pts[i][0]];
            CHECK(diff(g, v) <= 2, "%dx %s: pixel %d,%d GPU %06X VRAM %06X", n, what, pts[i][0], pts[i][1],
                  (unsigned)(g & 0xFFFFFF), (unsigned)(v & 0xFFFFFF));
        }
        return;
    } else {
        PspGeShadow sh;
        bool have = psp_ge_shadow_lock(0, 512, GU_PSM_8888, &sh);
        CHECK(have && sh.scale == n, "%dx %s: the software GE's %dx copy to compare with", n, what, n);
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
    int allowed = w * h / 1000 * permille;
    CHECK(bad <= allowed, "%dx %s: GPU matches the software picture: %d of %d pixels differ by more than 3 "
          "(at most %d allowed; first at %d,%d)", n, what, bad, w * h, allowed, fx, fy);
    /* Inside shapes they must agree (1x coordinates). */
    for (size_t i = 0; i < npts; i++) {
        size_t at = (size_t)(pts[i][1] * n + n / 2) * w + pts[i][0] * n + n / 2;
        CHECK(diff(gpu[at], ref[at]) <= 2, "%dx %s: pixel %d,%d GPU %06X software %06X", n, what, pts[i][0],
              pts[i][1],
              (unsigned)(gpu[at] & 0xFFFFFF), (unsigned)(ref[at] & 0xFFFFFF));
    }
    if (png) {
        SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ABGR8888, gpu, w * 4);
        if (s) {
            SDL_SaveBMP(s, png);
            SDL_DestroySurface(s);
        }
        char path[512];
        SDL_snprintf(path, sizeof path, "%s.software.bmp", png);
        s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ABGR8888, ref, w * 4);
        if (s) {
            SDL_SaveBMP(s, path);
            SDL_DestroySurface(s);
        }
    }
}

/* Anti-aliasing: the shown picture is the drawn one with each aa x aa block averaged. */
static void check_aa(int res, int aa)
{
    uint32_t *big = pic_buf(2), *small = pic_buf(3);
    int bw = 0, bh = 0, sw = 0, sh = 0;
    bool got = psp_gpu_ge_download(0, big, &bw, &bh) && psp_gpu_ge_download_shown(0, small, &sw, &sh);
    CHECK(got && sw == 480 * res && sh == 272 * res && bw == sw * aa,
          "aa %d: the averaged picture is %d x %d (%d x %d drawn)", aa, sw, sh, bw, bh);
    if (!got || bw != sw * aa)
        return;
    int bad = 0, fx = -1, fy = -1, colours = 0;
    uint32_t first = small[0];
    for (int y = 0; y < sh; y++)
        for (int x = 0; x < sw; x++) {
            int acc[4] = {0, 0, 0, 0};
            for (int j = 0; j < aa; j++)
                for (int i = 0; i < aa; i++) {
                    uint32_t c = big[(size_t)(y * aa + j) * bw + x * aa + i];
                    for (int ch = 0; ch < 4; ch++)
                        acc[ch] += (int)((c >> (8 * ch)) & 255);
                }
            uint32_t want = 0;
            for (int ch = 0; ch < 4; ch++)
                want |= (uint32_t)((acc[ch] + aa * aa / 2) / (aa * aa)) << (8 * ch);
            if (diff(small[(size_t)y * sw + x], want) > 1 && !bad++)
                fx = x, fy = y;
            if (small[(size_t)y * sw + x] != first)
                colours = 1;
        }
    CHECK(bad == 0 && colours, "aa %d: each shown pixel is the average of the %d x %d drawn (%d differ, first "
          "at %d,%d)", aa, aa, aa, bad, fx, fy);
}

/* Big see-through effects (gpu.c fx_run): an opaque square with depth, then ten
 * overlapping additive squares and three alpha-blended ones, depth-tested against it
 * without writing depth, over most of the screen (the barrier's wall effect). */
static void fx_scene(void)
{
    begin();
    clear(0xFF203040);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthFunc(7); /* greater or equal: nearer is larger */
    sceGuDepthMask(0);
    sprite(0xFF808080, 180, 90, 300, 190, 40000); /* in front of the effects */
    sprite(0xFF406080, 20, 20, 120, 120, 10000);  /* behind them */
    sceGuDepthMask(1);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(0, 2, 10, 0, 0xFFFFFF); /* add, source alpha, FIX white */
    for (int k = 0; k < 10; k++)
        sprite(0x30102008u | (uint32_t)(k * 6) << 16, 10 + k * 3, 8 + k * 2, 470 - k * 4, 262 - k * 3, 20000);
    sceGuBlendFunc(0, 2, 3, 0, 0); /* the usual alpha blend */
    for (int k = 0; k < 3; k++)
        sprite(0x60000000u | 0x30A0E0u >> k, 40 + k * 10, 30 + k * 10, 440 - k * 10, 240 - k * 10, 20000);
    sceGuDisable(GU_BLEND);
    sceGuDepthMask(0);
    sceGuDisable(GU_DEPTH_TEST);
    end();
}

/* --fx: the effects scene drawn at full size and smaller must give the same picture,
 * apart from the depth edge of the opaque square (drawn at the smaller size there). */
static void check_fx(int scale, int aa)
{
    uint32_t *full = pic_buf(2), *small = pic_buf(3);
    int w = 0, h = 0, w2 = 0, h2 = 0;
    psp_gpu_set_effects_resolution(0);
    uint32_t runs0 = psp_gpu_fx_runs();
    uint64_t t0 = SDL_GetTicksNS();
    fx_scene();
    bool got = psp_gpu_ge_download(0, full, &w, &h);
    CHECK(got && psp_gpu_fx_runs() == runs0, "fx: full size, drawn the usual way (%u runs, %.1f ms with the "
          "read-back)", (unsigned)(psp_gpu_fx_runs() - runs0), (double)(SDL_GetTicksNS() - t0) / 1e6);
    for (int mode = 1; mode <= 3; mode++) {
        psp_gpu_set_effects_resolution(mode);
        runs0 = psp_gpu_fx_runs();
        t0 = SDL_GetTicksNS();
        fx_scene();
        got = psp_gpu_ge_download(0, small, &w2, &h2);
        uint64_t t1 = SDL_GetTicksNS();
        /* Mode 1 is the anti-aliasing's factor: nothing to do without anti-aliasing. */
        bool used = psp_gpu_fx_runs() > runs0, want = mode > 1 || aa > 1;
        CHECK(got && w2 == w && h2 == h && used == want, "fx mode %d: %s (%u runs, %.1f ms with the read-back)",
              mode, want ? "drawn smaller" : "drawn as usual (no anti-aliasing)",
              (unsigned)(psp_gpu_fx_runs() - runs0), (double)(t1 - t0) / 1e6);
        if (!got || w2 != w || h2 != h)
            continue;
        int bad = 0, edge = 0, fx = -1, fy = -1, worst = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int d = diff(full[(size_t)y * w + x], small[(size_t)y * w + x]);
                if (d <= 2)
                    continue;
                /* Within a few drawn pixels of the opaque squares' edges: the depth there
                 * is the smaller picture's. */
                int px = x / scale, py = y / scale;
                bool near = (abs(px - 180) <= 4 || abs(px - 300) <= 4 || abs(py - 90) <= 4 || abs(py - 190) <= 4 ||
                             abs(px - 20) <= 4 || abs(px - 120) <= 4 || abs(py - 20) <= 4 || abs(py - 120) <= 4);
                if (near) {
                    edge++;
                    continue;
                }
                if (!bad++)
                    fx = x, fy = y;
                worst = d > worst ? d : worst;
            }
        CHECK(bad == 0, "fx mode %d: the same picture as full size (%d pixels differ by more than 2, worst %d, "
              "first at %d,%d; %d at the squares' edges)", mode, bad, worst, fx, fy, edge);
        uint32_t mid = small[(size_t)(140 * scale) * w + 240 * scale], eff = small[(size_t)(200 * scale) * w + 400 * scale];
        CHECK((mid & 0xFFFFFF) == 0x808080 && (eff & 0xFFFFFF) != 0x403020,
              "fx mode %d: the square in front hides the effects (%06X), they show elsewhere (%06X)", mode,
              (unsigned)(mid & 0xFFFFFF), (unsigned)(eff & 0xFFFFFF));
    }
    psp_gpu_set_effects_resolution(1);
}

int main(int argc, char **argv)
{
    int scale = 1, aa = 1;
    bool fx_only = false;
    const char *png = NULL, *png4 = NULL, *png5 = NULL;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--fx"))
            fx_only = true;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--scale"))
            scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--aa"))
            aa = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--aniso"))
            psp_ge_set_anisotropy(atoi(argv[++i])); /* both renderers */
        else if (!strcmp(argv[i], "--png"))
            png = argv[++i];
        else if (!strcmp(argv[i], "--png4"))
            png4 = argv[++i];
        else if (!strcmp(argv[i], "--png5"))
            png5 = argv[++i];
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
    psp_gpu_set_scale(scale, aa);
    int res = scale;
    scale *= aa; /* the GPU's drawing scale; the comparisons below are at that size */
    if (scale > 1)
        psp_ge_set_render_scale(scale); /* the software GE's copy at that size, to compare with */
    CHECK(sceGuInit() == 0, "sceGuInit");
    sceDisplaySetFrameBuf(psp_ge_vram(), 512, GU_PSM_8888, 0); /* buffer 0 is displayed */
    if (fx_only) {
        check_fx(scale, aa);
        psp_gpu_shutdown();
        SDL_DestroyWindow(win);
        SDL_Quit();
        printf("%s\n", failures ? "FAILED" : "all passed");
        return failures ? 1 : 0;
    }

    /* The game draws on its own thread, as here; the display reads on the main one. */
    SDL_Thread *th = SDL_CreateThread(scene_thread, "game", NULL);
    SDL_WaitThread(th, NULL);
    compare(scale, png, k_pts1, SDL_arraysize(k_pts1), "scene", 5);
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) != NULL, "the GPU picture is shown (everything was on the GPU)");
    {
        /* The picture effects on the GPU's picture (saturation 0: grey), as the window shows it. */
        psp_gpu_set_post(0, 100, 100, 0, 0, false);
        SDL_Texture *t = psp_gpu_ge_shown(0, GU_PSM_8888, 512);
        int coloured = 0, n = 0;
        if (t) {
            SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
            SDL_RenderClear(r);
            SDL_RenderTexture(r, t, NULL, NULL);
            SDL_Surface *sf = SDL_RenderReadPixels(r, NULL);
            SDL_Surface *c = sf ? SDL_ConvertSurface(sf, SDL_PIXELFORMAT_ABGR8888) : NULL;
            for (int y = 0; c && y < c->h; y += 3)
                for (int x = 0; x < c->w; x += 3) {
                    uint32_t p = ((const uint32_t *)((const uint8_t *)c->pixels + y * c->pitch))[x];
                    int r8 = p & 255, g8 = (p >> 8) & 255, b8 = (p >> 16) & 255;
                    coloured += abs(r8 - g8) > 2 || abs(g8 - b8) > 2;
                    n++;
                }
            SDL_DestroySurface(c);
            SDL_DestroySurface(sf);
            SDL_RenderPresent(r);
        }
        CHECK(t && n > 1000 && coloured == 0, "picture effects on the GPU picture: saturation 0%% is grey "
              "(%d of %d pixels coloured)", coloured, n);
        psp_gpu_set_post(0, 100, 100, 100, 0, false);
    }
    if (aa > 1)
        check_aa(res, aa);

    scene4();
    static const int k_pts4[][2] = {{20, 20},  {40, 25},  {80, 22},   {150, 22}, {170, 40}, {250, 20},
                                    {330, 20}, {260, 80}, {380, 80},  {245, 35}, {350, 190},
                                    {120, 250}, {360, 250}};
    compare(scale, png4, k_pts4, SDL_arraysize(k_pts4), "step 4", 5);
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) != NULL, "step 4: the GPU picture is shown");
    scene5();
    static const int k_pts5[][2] = {{120, 262}, {360, 262}, {120, 120}, {360, 120}};
    compare(scale, png5, k_pts5, SDL_arraysize(k_pts5), "mipmaps", 10);

    /* A logic op: not on the GPU, so the software picture is shown. */
    begin();
    sceGuEnable(GU_COLOR_LOGIC_OP);
    sceGuLogicalOp(6); /* xor */
    sprite(0xFFFFFFFF, 100, 100, 140, 140, 0);
    sceGuDisable(GU_COLOR_LOGIC_OP);
    end();
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) == NULL, "a logic op (not on the GPU): the software picture is shown");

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
    uint32_t *gpu = pic_buf(0);
    int w = 0, h = 0;
    psp_gpu_ge_download(0, gpu, &w, &h);
    uint32_t got = w ? gpu[(size_t)(100 * scale + scale / 2) * w + 100 * scale + scale / 2] : 0;
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) != NULL && (got & 0xFFFFFF) == 0x123456,
          "the next list copies it up: GPU picture shown, with that pixel (%06X)", (unsigned)(got & 0xFFFFFF));

    /* Step 5: after enough whole frames the CPU stops drawing the buffer (GPU-only), and
     * the GPU's picture is copied back into VRAM when something reads it. */
    for (int f = 0; f < 32; f++) {
        begin();
        clear(0xFF101010);
        sprite(0xFF808080, 300, 10, 320, 30, 0);
        end();
        sceDisplaySetFrameBuf(psp_ge_vram(), 512, GU_PSM_8888, 0); /* the frame ends */
    }
    begin();
    clear(0xFF202080);
    sprite(0xFF00FF00, 50, 50, 150, 150, 0);
    end();
    CHECK((vram32()[100 * 512 + 100] & 0xFFFFFF) != 0x00FF00,
          "GPU-only: the CPU didn't draw the frame (VRAM %06X)", (unsigned)(vram32()[100 * 512 + 100] & 0xFFFFFF));
    uint32_t only0, both0, cb0;
    psp_gpu_ge_stats(&only0, &both0, &cb0);
    /* The game copies a square out of the buffer (as the OKE Snapshot does). */
    begin();
    sceGuCopyImage(GU_PSM_8888, 90, 90, 20, 20, 512, psp_ge_vram(), 0, 0, 512, (uint8_t *)psp_ge_vram() + 0x154000);
    end();
    uint32_t copied = ((uint32_t *)((uint8_t *)psp_ge_vram() + 0x154000))[5 * 512 + 5];
    uint32_t only1, both1, cb1;
    psp_gpu_ge_stats(&only1, &both1, &cb1);
    CHECK((copied & 0xFFFFFF) == 0x00FF00 && cb1 == cb0 + 1,
          "a block transfer out of it: the GPU picture was copied back first (%06X, %u copy-back)",
          (unsigned)(copied & 0xFFFFFF), (unsigned)(cb1 - cb0));
    CHECK((vram32()[60 * 512 + 200] & 0xFFFFFF) == 0x202080, "copied back: the clear colour too (%06X)",
          (unsigned)(vram32()[60 * 512 + 200] & 0xFFFFFF));
    /* A snapshot of the display (the replay movie) after more GPU-only drawing. */
    begin();
    sprite(0xFF0000FF, 200, 200, 240, 240, 0);
    end();
    static uint32_t snap[480 * 272];
    CHECK(psp_display_snapshot(snap, NULL) && (snap[220 * 480 + 220] & 0xFFFFFF) == 0x0000FF,
          "a display snapshot gets the GPU's picture (%06X)", (unsigned)(snap[220 * 480 + 220] & 0xFFFFFF));
    /* A primitive the GPU can't draw in a GPU-only frame: left out, the GPU picture still
     * shown, and the next frame is drawn by both again. */
    begin();
    sceGuEnable(GU_COLOR_LOGIC_OP);
    sceGuLogicalOp(6);
    sprite(0xFFFFFFFF, 100, 100, 140, 140, 0);
    sceGuDisable(GU_COLOR_LOGIC_OP);
    end();
    CHECK(psp_gpu_ge_shown(0, GU_PSM_8888, 512) != NULL, "GPU-only, a logic op left out: the GPU picture is still shown");
    sceDisplaySetFrameBuf(psp_ge_vram(), 512, GU_PSM_8888, 0);
    begin();
    clear(0xFF303030);
    sprite(0xFFFF0000, 10, 200, 40, 230, 0);
    end();
    CHECK((vram32()[210 * 512 + 20] & 0xFFFFFF) == 0xFF0000 && (vram32()[100 * 512 + 100] & 0xFFFFFF) == 0x303030,
          "the next frame: the CPU draws again (%06X)", (unsigned)(vram32()[210 * 512 + 20] & 0xFFFFFF));

    psp_gpu_shutdown();
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
