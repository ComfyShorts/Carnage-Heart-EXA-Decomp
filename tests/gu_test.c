/* Checks the GE software renderer through the libgu replacement: clears, flat and
 * textured sprites, a Gouraud triangle, a CLUT texture, alpha blending, the depth
 * test, a transformed (3D) triangle, a Bezier patch, mipmap levels picked by texel step, and drawing
 * into a buffer that is then read as a texture. Pixels are read back from video memory.
 *   chexa-gu-test [--threads N] [--scale N] [--png FILE]
 *     --threads N   rasterize on N threads (the queued path; default 1, drawn at once)
 *     --scale N     draw the displayed buffer N times larger alongside (internal
 *                   resolution) from the start: every VRAM check must still pass
 *     --png FILE    also save the result as a PNG */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "ge.h"
#include "gu.h"
#include "heap.h"
#include "picture.h"
#include "psp_imports.h"
#include "ui.h"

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

/* RGB of a pixel. A colour+depth clear leaves alpha (the stencil) alone, so alpha is
 * only meaningful where something was drawn; compare colours without it. */
static uint32_t px(int x, int y)
{
    return ((const uint32_t *)psp_ge_vram())[y * 512 + x] & 0xFFFFFF;
}

typedef struct { uint16_t u, v; uint32_t color; int16_t x, y, z; } TexVtx;
typedef struct { uint32_t color; int16_t x, y, z; } ColVtx;
typedef struct { uint32_t color; float x, y, z; } Col3D;

int main(int argc, char **argv)
{
    const char *png = NULL;
    int threads = 1, scale = 1;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--png"))
            png = argv[++i];
        else if (!strcmp(argv[i], "--threads"))
            threads = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--scale"))
            scale = atoi(argv[++i]);
    }
    psp_ge_set_raster_threads(threads);

    CHECK(sceGuInit() == 0, "sceGuInit");
    if (scale > 1) {
        psp_ge_set_render_scale(scale);
        sceDisplaySetFrameBuf(psp_ge_vram(), 512, GU_PSM_8888, 0);
    }
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuDrawBuffer(GU_PSM_8888, 0, 512);
    sceGuDispBuffer(480, 272, 0x88000, 512);
    sceGuDepthBuffer(0x110000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuDepthRange(0xFFFF, 0);
    sceGuDisable(GU_SCISSOR_TEST);
    sceGuShadeModel(1);

    /* Clear to dark blue, depth 0. */
    sceGuClearColor(0xFF400000);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT | GU_FAST_CLEAR_BIT);

    /* A flat red sprite (2D). */
    ColVtx *s = sceGuGetMemory(2 * sizeof *s);
    s[0] = (ColVtx){0xFF0000FF, 10, 10, 0};
    s[1] = (ColVtx){0xFF0000FF, 60, 40, 0};
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, s);

    /* A Gouraud triangle: red, green, blue corners. */
    ColVtx *t = sceGuGetMemory(3 * sizeof *t);
    t[0] = (ColVtx){0xFF0000FF, 100, 10, 0};
    t[1] = (ColVtx){0xFF00FF00, 180, 90, 0};
    t[2] = (ColVtx){0xFFFF0000, 100, 90, 0};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 3, NULL, t);

    /* An 8x8 checkerboard texture (8888), drawn 4x magnified. */
    static _Alignas(16) uint32_t tex[8 * 8];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
            tex[y * 8 + x] = ((x ^ y) & 1) ? 0xFFFFFFFF : 0xFF000000;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, 8, 8, 8, tex);
    sceGuTexFunc(3, 1); /* replace */
    sceGuTexFilter(0, 0);
    TexVtx *q = sceGuGetMemory(2 * sizeof *q);
    q[0] = (TexVtx){0, 0, 0xFFFFFFFF, 200, 10, 0};
    q[1] = (TexVtx){8, 8, 0xFFFFFFFF, 232, 42, 0};
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, q);

    /* A 4-bit CLUT texture: index 1 is yellow, everything else magenta. */
    static _Alignas(16) uint8_t tex4[8 * 8 / 2];
    static _Alignas(16) uint32_t clut[16];
    memset(tex4, 0x11, sizeof tex4);
    for (int i = 0; i < 16; i++)
        clut[i] = i == 1 ? 0xFF00FFFF : 0xFFFF00FF;
    sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
    sceGuClutLoad(2, clut);
    sceGuTexMode(GU_PSM_T4, 0, 0, 0);
    sceGuTexImage(0, 8, 8, 8, tex4);
    q = sceGuGetMemory(2 * sizeof *q);
    q[0] = (TexVtx){0, 0, 0xFFFFFFFF, 250, 10, 0};
    q[1] = (TexVtx){8, 8, 0xFFFFFFFF, 266, 26, 0};
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, q);
    sceGuDisable(GU_TEXTURE_2D);

    /* 50% white blended over the red sprite. */
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(0, 2, 3, 0, 0);
    s = sceGuGetMemory(2 * sizeof *s);
    s[0] = (ColVtx){0x80FFFFFF, 30, 20, 0};
    s[1] = (ColVtx){0x80FFFFFF, 50, 30, 0};
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, s);
    sceGuDisable(GU_BLEND);

    /* The emblem editor's boxes (ui_cell_box): over the red sprite with the colours
     * turned round, and plain white over the background. */
    sceGuEnable(GU_BLEND);
    ui_cell_box(12, 12, 7, 7, true);
    ui_cell_box(70, 12, 9, 6, false);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_TEXTURE_2D);

    /* Depth test: a near green sprite, then a farther white one that must be hidden. */
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthFunc(7); /* GEQUAL: larger is nearer with this depth range */
    s = sceGuGetMemory(4 * sizeof *s);
    s[0] = (ColVtx){0xFF00FF00, 300, 10, 1000};
    s[1] = (ColVtx){0xFF00FF00, 340, 50, 1000};
    s[2] = (ColVtx){0xFFFFFFFF, 320, 30, 500};
    s[3] = (ColVtx){0xFFFFFFFF, 360, 70, 500};
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, NULL, s);
    sceGuDisable(GU_DEPTH_TEST);

    /* A transformed triangle through the matrix stack: orthographic projection of
     * the unit square onto the lower half of the screen. */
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
    Col3D *w = sceGuGetMemory(3 * sizeof *w);
    /* 0xAABBGGRR: cyan */
    w[0] = (Col3D){0xFFFFFF00, -0.2f, -0.2f, 0};
    w[1] = (Col3D){0xFFFFFF00, 0.2f, -0.2f, 0};
    w[2] = (Col3D){0xFFFFFF00, 0.0f, 0.2f, 0};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF, 3, NULL, w);

    /* Fog (the battle's stage fog): near 0, far 2, black. A white triangle at view z
     * -0.5 is (z + far) / (far - near) = 0.75 clear; one at z 0 isn't fogged. */
    sceGumLoadIdentity();
    ScePspFVector3 up = {0, 0.5f, 0};
    sceGumTranslate(&up);
    sceGumUpdateMatrix();
    sceGuFog(0.0f, 2.0f, 0xFF000000);
    sceGuEnable(GU_FOG);
    w = sceGuGetMemory(6 * sizeof *w);
    w[0] = (Col3D){0xFFFFFFFF, 0.6f, -0.2f, -0.5f};
    w[1] = (Col3D){0xFFFFFFFF, 0.95f, -0.2f, -0.5f};
    w[2] = (Col3D){0xFFFFFFFF, 0.775f, 0.2f, -0.5f};
    w[3] = (Col3D){0xFFFFFFFF, -0.15f, -0.2f, 0.0f};
    w[4] = (Col3D){0xFFFFFFFF, 0.15f, -0.2f, 0.0f};
    w[5] = (Col3D){0xFFFFFFFF, 0.0f, 0.2f, 0.0f};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF, 6, NULL, w);
    sceGuDisable(GU_FOG);

    int bytes = sceGuFinish();
    sceGuSync(0, 0);
    CHECK(bytes > 0, "list built and run: %d bytes", bytes);

    CHECK(px(15, 12) == 0xFFFF00 && px(12, 15) == 0xFFFF00 && px(18, 15) == 0xFFFF00 && px(14, 18) == 0xFFFF00,
          "emblem box: white minus the red under it (got %06X %06X %06X %06X)", px(15, 12), px(12, 15), px(18, 15),
          px(14, 18));
    CHECK(px(15, 15) == 0x0000FF && px(20, 15) == 0x0000FF, "emblem box: inside and outside untouched");
    CHECK(px(74, 12) == 0xFFFFFF && px(70, 14) == 0xFFFFFF && px(78, 14) == 0xFFFFFF && px(74, 14) == 0x400000,
          "palette box: plain white, open inside (got %06X %06X %06X %06X)", px(74, 12), px(70, 14), px(78, 14),
          px(74, 14));
    CHECK(px(5, 5) == 0x400000, "clear colour (got %08X)", px(5, 5));
    CHECK(px(479, 271) == 0x400000, "clear reaches the bottom-right corner (got %08X)", px(479, 271));
    CHECK(px(15, 15) == 0x0000FF && px(59, 39) == 0x0000FF && px(60, 40) == 0x400000,
          "sprite covers [10,60)x[10,40)");
    uint32_t mid = px(120, 70);
    CHECK((mid & 0xFF) > 20 && ((mid >> 8) & 0xFF) > 20 && ((mid >> 16) & 0xFF) > 20,
          "Gouraud triangle mixes all three colours (got %08X)", mid);
    CHECK(px(170, 20) == 0x400000, "outside the triangle untouched");
    CHECK(px(201, 11) == 0x000000 && px(205, 11) == 0xFFFFFF && px(201, 15) == 0xFFFFFF,
          "checkerboard texels are 4x4 pixels");
    CHECK(px(255, 15) == 0x00FFFF, "CLUT4 texture looks up index 1 (got %08X)", px(255, 15));
    uint32_t b = px(40, 25);
    CHECK((b & 0xFF) == 0xFF && ((b >> 8) & 0xFF) > 0x70 && ((b >> 8) & 0xFF) < 0x90,
          "50%% white over red blends (got %08X)", b);
    CHECK(px(335, 45) == 0x00FF00 && px(350, 60) == 0xFFFFFF, "depth test hides the farther sprite");
    CHECK(px(240, 204) == 0xFFFF00 && px(240, 150) == 0x400000,
          "transformed triangle drawn below the centre (got %08X)", px(240, 204));

    uint32_t fogged = px(426, 75), clear = px(240, 75);
    CHECK((fogged & 0xFF) >= 0xBC && (fogged & 0xFF) <= 0xC2 && fogged == (fogged & 0xFF) * 0x010101u &&
              clear == 0xFFFFFF,
          "fog mixes the far triangle 3/4 white, 1/4 fog colour, and leaves the near one (got %08X, %08X)", fogged,
          clear);

    /* sceGuCopyImage (the OKE card snapshot's read-back): the red sprite's corner out of
     * the frame buffer into RAM, 8888, 4 x 2 pixels from (58, 38). */
    static _Alignas(64) uint32_t copy[8 * 4];
    memset(copy, 0, sizeof copy);
    int psm = -1, fbw = 0;
    void *fb = psp_gu_frame_buffer(false, &psm, &fbw);
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuCopyImage(psm, 58, 38, 4, 2, fbw, fb, 1, 1, 8, copy);
    sceGuFinish();
    sceGuSync(0, 0);
    CHECK(psm == GU_PSM_8888 && fbw == 512 && (copy[8 + 1] & 0xFFFFFF) == 0x0000FF &&
              (copy[8 + 3] & 0xFFFFFF) == 0x400000 && (copy[2 * 8 + 2] & 0xFFFFFF) == 0x0000FF && (copy[2 * 8 + 4] & 0xFFFFFF) == 0x400000 &&
              copy[0] == 0 && copy[3 * 8 + 1] == 0,
          "sceGuCopyImage copies the frame buffer's pixels into RAM (got %08X %08X %08X %08X)", copy[9], copy[11], copy[18],
          copy[20]);

    /* Mipmaps: level 0 (16 x 16) red, level 1 (8 x 8) green, linear between levels when
     * shrinking (filter 7). Two triangles squeezing 16 texels into 4 pixels (a step of
     * 4, level 2, held to the last level) show green; stretching them over 32 pixels
     * (a step of 0.5) shows level 0's red. Level 0 alone (no level count) stays red. */
    static _Alignas(16) uint32_t lv0[16 * 16], lv1[8 * 8];
    for (int i = 0; i < 16 * 16; i++)
        lv0[i] = 0xFF0000FF;
    for (int i = 0; i < 8 * 8; i++)
        lv1[i] = 0xFF00FF00;
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 1, 0, 0);
    sceGuTexImage(0, 16, 16, 16, lv0);
    sceGuTexImage(1, 8, 8, 8, lv1);
    sceGuTexFilter(7, 1);
    sceGuTexFunc(3, 1);
    TexVtx *mq = sceGuGetMemory(12 * sizeof *mq);
    int qx[2] = {400, 410}, qs[2] = {4, 32};
    for (int k = 0; k < 2; k++) {
        int x0 = qx[k], y0 = 200, x1 = qx[k] + qs[k], y1 = 200 + qs[k];
        TexVtx *o = mq + 6 * k;
        o[0] = (TexVtx){0, 0, 0xFFFFFFFF, (int16_t)x0, (int16_t)y0, 0};
        o[1] = (TexVtx){16, 0, 0xFFFFFFFF, (int16_t)x1, (int16_t)y0, 0};
        o[2] = (TexVtx){0, 16, 0xFFFFFFFF, (int16_t)x0, (int16_t)y1, 0};
        o[3] = (TexVtx){16, 0, 0xFFFFFFFF, (int16_t)x1, (int16_t)y0, 0};
        o[4] = (TexVtx){16, 16, 0xFFFFFFFF, (int16_t)x1, (int16_t)y1, 0};
        o[5] = (TexVtx){0, 16, 0xFFFFFFFF, (int16_t)x0, (int16_t)y1, 0};
    }
    sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 12, NULL, mq);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    TexVtx *one = sceGuGetMemory(6 * sizeof *one);
    memcpy(one, mq, 6 * sizeof *one);
    for (int i = 0; i < 6; i++)
        one[i].y = (int16_t)(one[i].y + 40);
    sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 6, NULL, one);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuFinish();
    sceGuSync(0, 0);
    CHECK(px(401, 201) == 0x00FF00, "mipmap: 4 texels a pixel use the smaller level (got %08X)", px(401, 201));
    CHECK(px(420, 210) == 0x0000FF, "mipmap: stretched, level 0 (got %08X)", px(420, 210));
    CHECK(px(401, 241) == 0x0000FF, "mipmap: no level count, level 0 only (got %08X)", px(401, 241));

    /* A picture made from pixels (the OKE card pictures, picture_from_pixels) binds its
     * own data: it has no GIM level list, and binding no level 0 drew noise (PR 27). */
    static uint8_t heap_mem[1 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    static uint8_t idx[16 * 16];
    static uint32_t pal[256];
    memset(idx, 1, sizeof idx);
    pal[1] = 0xFF00FF00;
    Picture *made = picture_from_pixels("test card", 5, 16, 16, idx, pal);
    CHECK(made != NULL, "picture_from_pixels");
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuEnable(GU_TEXTURE_2D);
    picture_bind(made);
    sceGuTexFilter(0, 0);
    sceGuTexFunc(3, 1);
    TexVtx *pq = sceGuGetMemory(2 * sizeof *pq);
    pq[0] = (TexVtx){0, 0, 0xFFFFFFFF, 440, 200, 0};
    pq[1] = (TexVtx){16, 16, 0xFFFFFFFF, 456, 216, 0};
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, pq);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuFinish();
    sceGuSync(0, 0);
    CHECK(px(448, 208) == 0x00FF00, "a picture made from pixels draws its own texels (got %08X)", px(448, 208));

    /* Render to texture, in one list: green into a buffer at 0x160000, drawn on screen
     * as a texture, then red over it and drawn again. With several raster threads the
     * queue must be drawn before the texture is read and before it is drawn over, so
     * the first copy is green and the second red. */
    uint8_t *rtt = psp_ge_vram() + 0x160000;
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    ColVtx *rs = sceGuGetMemory(4 * sizeof *rs);
    rs[0] = (ColVtx){0xFF00FF00, 0, 0, 0};
    rs[1] = (ColVtx){0xFF00FF00, 16, 16, 0};
    rs[2] = (ColVtx){0xFF0000FF, 0, 0, 0};
    rs[3] = (ColVtx){0xFF0000FF, 16, 16, 0};
    TexVtx *rq = sceGuGetMemory(4 * sizeof *rq);
    rq[0] = (TexVtx){0, 0, 0xFFFFFFFF, 20, 250, 0};
    rq[1] = (TexVtx){16, 16, 0xFFFFFFFF, 36, 266, 0};
    rq[2] = (TexVtx){0, 0, 0xFFFFFFFF, 40, 250, 0};
    rq[3] = (TexVtx){16, 16, 0xFFFFFFFF, 56, 266, 0};
    for (int k = 0; k < 2; k++) {
        sceGuDrawBuffer(GU_PSM_8888, 0x160000, 512);
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, rs + 2 * k);
        sceGuDrawBuffer(GU_PSM_8888, 0, 512);
        sceGuEnable(GU_TEXTURE_2D);
        sceGuTexMode(GU_PSM_8888, 0, 0, 0);
        sceGuTexImage(0, 16, 16, 512, rtt);
        sceGuTexFilter(0, 0);
        sceGuTexFunc(3, 1);
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL,
                       rq + 2 * k);
    }
    sceGuDisable(GU_TEXTURE_2D);
    sceGuFinish();
    sceGuSync(0, 0);
    CHECK(px(28, 258) == 0x00FF00 && px(48, 258) == 0x0000FF,
          "a buffer drawn into, then read as a texture, then drawn over (got %08X, %08X)", px(28, 258), px(48, 258));

    /* Lighting (the OKE viewer's polish, oke_view.c): global ambient white times a grey
     * material ambient 0x40, one directional light from +z with black ambient, no
     * diffuse and white specular, material specular 0x80, power 50, the separate
     * specular mode. A square facing the light gets 0x40 + 0x80 (N.H = 1); one facing
     * away keeps 0x40 (the specular needs N.L >= 0). Non-separate, the specular joins
     * the colour the same way untextured. */
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDisable(GU_DEPTH_TEST);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumOrtho(-1, 1, -1, 1, -1, 1);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumUpdateMatrix();
    sceGuEnable(GU_LIGHTING);
    sceGuEnable(GU_LIGHT0);
    sceGuAmbient(0xFFFFFFFF);
    sceGuColorMaterial(0);
    ScePspFVector3 ldir = {0, 0, 1};
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &ldir);
    sceGuLightColor(0, GU_AMBIENT, 0xFF000000u);
    sceGuLightColor(0, GU_DIFFUSE, 0xFF000000u);
    sceGuLightColor(0, GU_SPECULAR, 0xFFFFFFFFu);
    sceGuModelColor(0xFF000000u, 0xFF404040u, 0xFF404040u, 0xFF808080u);
    sceGuMaterial(GU_AMBIENT, 0xFF404040u);
    sceGuSpecular(50.0f);
    typedef struct { float nx, ny, nz, x, y, z; } NrmVtx;
    NrmVtx *lv = sceGuGetMemory(18 * sizeof *lv);
    for (int k = 0; k < 3; k++) {
        float nz = k == 1 ? -1.0f : 1.0f, x0 = 0.1f + 0.3f * (float)k; /* 72 px apart */
        lv[6 * k + 0] = (NrmVtx){0, 0, nz, x0, -0.98f, 0};
        lv[6 * k + 1] = (NrmVtx){0, 0, nz, x0 + 0.2f, -0.98f, 0};
        lv[6 * k + 2] = (NrmVtx){0, 0, nz, x0 + 0.2f, -0.88f, 0};
        lv[6 * k + 3] = (NrmVtx){0, 0, nz, x0, -0.98f, 0};
        lv[6 * k + 4] = (NrmVtx){0, 0, nz, x0 + 0.2f, -0.88f, 0};
        lv[6 * k + 5] = (NrmVtx){0, 0, nz, x0, -0.88f, 0};
    }
    sceGuLightMode(1);
    sceGuDrawArray(GU_TRIANGLES, GU_NORMAL_32BITF | GU_VERTEX_32BITF, 12, NULL, lv);
    sceGuLightMode(0);
    sceGuDrawArray(GU_TRIANGLES, GU_NORMAL_32BITF | GU_VERTEX_32BITF, 6, NULL, lv + 12);
    sceGuDisable(GU_LIGHT0);
    sceGuDisable(GU_LIGHTING);
    sceGuFinish();
    sceGuSync(0, 0);
    /* x0 0.1 / 0.4 / 0.7 + 0.1 -> pixels 288 / 360 / 432, y -0.93 -> 262. */
    CHECK(px(288, 262) == 0xC0C0C0 && px(360, 262) == 0x404040 && px(432, 262) == 0xC0C0C0,
          "lighting: ambient 0x40 + specular 0x80 facing the light, 0x40 facing away, the same "
          "non-separate (got %08X, %08X, %08X)",
          px(288, 262), px(360, 262), px(432, 262));

    /* A Bezier patch (sceGuDrawBezier, the debug menu's PRIM shapes), drawn off screen
     * into a 128-wide buffer at 0x1D0000: a 4 x 4 grid over pixels x 20..60, y 10..50
     * (orthographic, so screen x = (X + 1) * 240, y = (1 - Y) * 136), cut 4 x 4, with
     * the left column's two middle control points pulled to x 0. The left edge is
     * then the cubic 20 (w0 + w3): x 5 at the middle (y 30), not the control
     * polygon's 0. */
    {
        const uint32_t *pb = (const uint32_t *)(psp_ge_vram() + 0x1D0000);
        sceGuStart(GU_DIRECT, g_list, sizeof g_list);
        sceGuDrawBuffer(GU_PSM_8888, 0x1D0000, 128);
        sceGuScissor(0, 0, 128, 64);
        sceGuEnable(GU_SCISSOR_TEST);
        sceGuClearColor(0xFF000000);
        sceGuClear(GU_COLOR_BUFFER_BIT);
        sceGuDisable(GU_DEPTH_TEST);
        sceGuDisable(GU_TEXTURE_2D);
        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumOrtho(-1, 1, -1, 1, -1, 1);
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumUpdateMatrix();
        typedef struct { float x, y, z; } P3;
        P3 *cp = sceGuGetMemory(16 * sizeof *cp);
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++) {
                float sx = 20.0f + 40.0f * (float)i / 3.0f, sy = 10.0f + 40.0f * (float)j / 3.0f;
                if (i == 0 && (j == 1 || j == 2))
                    sx = 0.0f;
                cp[j * 4 + i] = (P3){sx / 240.0f - 1.0f, 1.0f - sy / 136.0f, 0.0f};
            }
        sceGuColor(0xFF00FF00);
        sceGuPatchDivision(4, 4);
        sceGuDrawBezier(GU_VERTEX_32BITF, 4, 4, NULL, cp);
        sceGuDisable(GU_SCISSOR_TEST);
        sceGuScissor(0, 0, 480, 272);
        sceGuDrawBuffer(GU_PSM_8888, 0, 512);
        sceGuFinish();
        sceGuSync(0, 0);
        uint32_t in = pb[30 * 128 + 40] & 0xFFFFFF, edge = pb[30 * 128 + 8] & 0xFFFFFF;
        uint32_t hull = pb[30 * 128 + 2] & 0xFFFFFF, right = pb[30 * 128 + 64] & 0xFFFFFF;
        CHECK(in == 0x00FF00 && edge == 0x00FF00 && hull == 0 && right == 0,
              "Bezier patch: filled inside and to the curve (x 8), empty at x 2 (inside the control "
              "polygon, outside the curve) and right of it (got %06X %06X %06X %06X)",
              in, edge, hull, right);
    }

    /* The settings menu's picture options (psp_ge_set_enhancements), drawn off screen
     * into a buffer at 0x170000 (8888) and one at 0x180000 (5551, 16-bit). */
    {
        const uint32_t *off = (const uint32_t *)(psp_ge_vram() + 0x170000);
        /* Texture filtering: a 2 x 2 texture, left column black, right white,
         * stretched over 16 pixels. Pixel 6 (u 0.81) is black with nearest and
         * grey-ish with bilinear (u - 0.5 = 0.31 into the white texel). */
        static _Alignas(16) uint32_t bw[2 * 2] = {0xFF000000, 0xFFFFFFFF, 0xFF000000, 0xFFFFFFFF};
        const int filt[3][3] = {{0, 0, 0}, {2, 0, 0}, {1, 1, 1}}; /* setting, game min, game mag */
        uint32_t got[3];
        for (int k = 0; k < 3; k++) {
            psp_ge_set_enhancements(filt[k][0], false, true);
            sceGuStart(GU_DIRECT, g_list, sizeof g_list);
            sceGuDrawBuffer(GU_PSM_8888, 0x170000, 512);
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_8888, 0, 0, 0);
            sceGuTexImage(0, 2, 2, 2, bw);
            sceGuTexFilter(filt[k][1], filt[k][2]);
            sceGuTexFunc(3, 1);
            TexVtx *fq = sceGuGetMemory(2 * sizeof *fq);
            fq[0] = (TexVtx){0, 0, 0xFFFFFFFF, 0, (int16_t)(4 * k), 0};
            fq[1] = (TexVtx){2, 2, 0xFFFFFFFF, 16, (int16_t)(4 * k + 16), 0};
            sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2,
                           NULL, fq);
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawBuffer(GU_PSM_8888, 0, 512);
            sceGuFinish();
            sceGuSync(0, 0);
            got[k] = off[(4 * k) * 512 + 6] & 0xFFFFFF;
        }
        uint32_t g = got[1] & 0xFF;
        CHECK(got[0] == 0 && g > 0x30 && g < 0xC0 && got[2] == 0,
              "texture filter: the game's nearest black, forced bilinear grey, forced nearest over the game's "
              "bilinear black (got %06X, %06X, %06X)",
              got[0], got[1], got[2]);

        /* Trilinear: the mipmap texture above (level 0 red, level 1 green), 16 texels
         * over 11 pixels (level 0.54), with nearest-mipmap-nearest (filter 4). The
         * game's setting picks level 1, green; trilinear blends red and green. */
        for (int k = 0; k < 2; k++) {
            psp_ge_set_enhancements(0, k == 1, true);
            sceGuStart(GU_DIRECT, g_list, sizeof g_list);
            sceGuDrawBuffer(GU_PSM_8888, 0x170000, 512);
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_8888, 1, 0, 0);
            sceGuTexImage(0, 16, 16, 16, lv0);
            sceGuTexImage(1, 8, 8, 8, lv1);
            sceGuTexFilter(4, 1);
            sceGuTexFunc(3, 1);
            TexVtx *tq = sceGuGetMemory(2 * sizeof *tq);
            tq[0] = (TexVtx){0, 0, 0xFFFFFFFF, 40, (int16_t)(20 * k), 0};
            tq[1] = (TexVtx){16, 16, 0xFFFFFFFF, 51, (int16_t)(20 * k + 11), 0};
            sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2,
                           NULL, tq);
            sceGuTexMode(GU_PSM_8888, 0, 0, 0);
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawBuffer(GU_PSM_8888, 0, 512);
            sceGuFinish();
            sceGuSync(0, 0);
            got[k] = off[(20 * k + 5) * 512 + 45] & 0xFFFFFF;
        }
        uint32_t r = got[1] & 0xFF, gr = (got[1] >> 8) & 0xFF;
        CHECK(got[0] == 0x00FF00 && r > 0x20 && gr > 0x20,
              "trilinear: off picks level 1 (green), on blends red and green (got %06X, %06X)", got[0], got[1]);
        psp_ge_set_enhancements(0, false, true);

        /* Anisotropic filtering: level 0 has black and white columns, level 1 is grey.
         * 16 texels go into 16 pixels across but only 2 down (a slant): one sample
         * takes level 1 (the long axis's step, 8), grey; with anisotropy the samples
         * run down the long axis at level 0, so the columns stay black and white. */
        static _Alignas(16) uint32_t col0[16 * 16], grey1[8 * 8];
        for (int i = 0; i < 16 * 16; i++)
            col0[i] = (i & 1) ? 0xFFFFFFFF : 0xFF000000;
        for (int i = 0; i < 8 * 8; i++)
            grey1[i] = 0xFF808080;
        for (int k = 0; k < 2; k++) {
            psp_ge_set_anisotropy(k ? 16 : 1);
            sceGuStart(GU_DIRECT, g_list, sizeof g_list);
            sceGuDrawBuffer(GU_PSM_8888, 0x170000, 512);
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_8888, 1, 0, 0);
            sceGuTexImage(0, 16, 16, 16, col0);
            sceGuTexImage(1, 8, 8, 8, grey1);
            sceGuTexFilter(4, 0);
            sceGuTexFunc(3, 1);
            TexVtx *aq = sceGuGetMemory(6 * sizeof *aq);
            int16_t x0 = 80, y0 = (int16_t)(40 + 8 * k), x1 = 96, y1 = (int16_t)(y0 + 2);
            aq[0] = (TexVtx){0, 0, 0xFFFFFFFF, x0, y0, 0};
            aq[1] = (TexVtx){16, 0, 0xFFFFFFFF, x1, y0, 0};
            aq[2] = (TexVtx){0, 16, 0xFFFFFFFF, x0, y1, 0};
            aq[3] = (TexVtx){16, 0, 0xFFFFFFFF, x1, y0, 0};
            aq[4] = (TexVtx){16, 16, 0xFFFFFFFF, x1, y1, 0};
            aq[5] = (TexVtx){0, 16, 0xFFFFFFFF, x0, y1, 0};
            sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 6,
                           NULL, aq);
            sceGuTexMode(GU_PSM_8888, 0, 0, 0);
            sceGuDisable(GU_TEXTURE_2D);
            sceGuDrawBuffer(GU_PSM_8888, 0, 512);
            sceGuFinish();
            sceGuSync(0, 0);
        }
        psp_ge_set_anisotropy(1);
        uint32_t a0 = off[40 * 512 + 84] & 0xFFFFFF, a1 = off[48 * 512 + 84] & 0xFFFFFF,
                 a2 = off[48 * 512 + 85] & 0xFFFFFF;
        CHECK(a0 == 0x808080 && ((a1 == 0 && a2 == 0xFFFFFF) || (a1 == 0xFFFFFF && a2 == 0)),
              "anisotropic: off takes the grey level, 16x keeps level 0's columns (got %06X; %06X %06X)", a0, a1,
              a2);

        /* Dithering: flat 0x808080 into a 16-bit (5551) buffer with GU_DITHER on.
         * The PSP's matrix (-4..3) moves some pixels to the next 5-bit step, so a 4 x 4
         * block holds two values; with dithering off in the menu it is one value. */
        const uint16_t *fb16 = (const uint16_t *)(psp_ge_vram() + 0x180000);
        int kinds[2];
        for (int k = 0; k < 2; k++) {
            psp_ge_set_enhancements(0, false, k == 0);
            sceGuStart(GU_DIRECT, g_list, sizeof g_list);
            sceGuDrawBuffer(GU_PSM_5551, 0x180000, 512);
            sceGuEnable(GU_DITHER);
            ColVtx *dq = sceGuGetMemory(2 * sizeof *dq);
            dq[0] = (ColVtx){0xFF808080, 0, (int16_t)(8 * k), 0};
            dq[1] = (ColVtx){0xFF808080, 8, (int16_t)(8 * k + 8), 0};
            sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, dq);
            sceGuDisable(GU_DITHER);
            sceGuDrawBuffer(GU_PSM_8888, 0, 512);
            sceGuFinish();
            sceGuSync(0, 0);
            uint16_t a = fb16[(8 * k) * 512] & 0x7FFF;
            kinds[k] = 1;
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 4; x++)
                    if ((fb16[(8 * k + y) * 512 + x] & 0x7FFF) != a)
                        kinds[k] = 2;
        }
        CHECK(kinds[0] == 2 && kinds[1] == 1, "dithering: on varies a flat colour, off leaves it flat (%d, %d values)",
              kinds[0], kinds[1]);
        psp_ge_set_enhancements(0, false, true);
    }

    /* The display path: show the buffer and read it back as the window would. */
    static uint32_t shown[480 * 272];
    sceDisplaySetFrameBuf(psp_ge_vram(), 512, GU_PSM_8888, 0);
    CHECK(psp_display_snapshot(shown, NULL) && shown[15 * 480 + 15] == 0xFF0000FF,
          "display snapshot shows the frame buffer (got %08X)", shown[15 * 480 + 15]);

    /* Internal resolution (psp_ge_set_render_scale): a displayed buffer is also drawn
     * N times larger. VRAM must come out exactly as at 1x; the large picture has
     * detail inside the PSP's pixels along a slanted edge; a row the game writes itself
     * shows VRAM's pixels; supersampling averages edges into in-between colours. */
    {
        static uint32_t ref[512 * 272], hi[480 * 272 * 4];
        uint32_t *vram32 = (uint32_t *)psp_ge_vram();
        sceDisplaySetFrameBuf(psp_ge_vram(), 512, GU_PSM_8888, 0);
        for (int pass = 0; pass < 3; pass++) {
            psp_ge_set_render_scale(pass == 0 ? 1 : pass == 1 ? 2 : 4);
            sceGuStart(GU_DIRECT, g_list, sizeof g_list);
            sceGuDrawBuffer(GU_PSM_8888, 0, 512);
            sceGuDisable(GU_DEPTH_TEST);
            sceGuDisable(GU_TEXTURE_2D);
            sceGuScissor(0, 0, 480, 272);
            sceGuClearColor(0xFF000000);
            sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
            ColVtx *e = sceGuGetMemory(5 * sizeof *e);
            e[0] = (ColVtx){0xFFFFFFFF, 10, 10, 0};  /* a white triangle with a slanted edge */
            e[1] = (ColVtx){0xFFFFFFFF, 210, 60, 0};
            e[2] = (ColVtx){0xFFFFFFFF, 10, 110, 0};
            e[3] = (ColVtx){0xFF00FF00, 300, 20, 0}; /* a green sprite */
            e[4] = (ColVtx){0xFF00FF00, 340, 60, 0};
            sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 3, NULL, e);
            sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, e + 3);
            sceGuFinish();
            sceGuSync(0, 0);
            if (pass == 0) {
                memcpy(ref, vram32, sizeof ref);
                continue;
            }
            int diff = -1;
            for (int i = 0; i < 512 * 272 && diff < 0; i++)
                if (ref[i] != vram32[i])
                    diff = i;
            CHECK(diff < 0, "internal resolution %dx: VRAM is exactly the 1x picture (first difference at %d, %d)",
                  pass == 1 ? 2 : 4, diff % 512, diff / 512);
            int w = 0, h = 0;
            if (pass == 1) {
                CHECK(psp_display_snapshot_hi(hi, 2, 1, &w, &h) && w == 960 && h == 544,
                      "internal resolution 2x: the window's picture is 960 x 544 (got %d x %d)", w, h);
                /* Along the edge (y = 10 + x / 4 at 1x), some 2 x 2 block is split. */
                int split = 0;
                for (int y = 20; y < 100; y++)
                    for (int x = 20; x < 200; x++) {
                        uint32_t a = hi[(2 * y) * 960 + 2 * x], b = hi[(2 * y) * 960 + 2 * x + 1],
                                 c = hi[(2 * y + 1) * 960 + 2 * x], d = hi[(2 * y + 1) * 960 + 2 * x + 1];
                        split += !(a == b && b == c && c == d);
                    }
                CHECK(split > 20 && hi[(2 * 40 + 1) * 960 + 2 * 320] == 0xFF00FF00,
                      "internal resolution 2x: the slanted edge has detail inside the PSP's pixels (%d split), "
                      "flat colour stays (%08X)",
                      split, hi[(2 * 40 + 1) * 960 + 2 * 320]);
                for (int x = 0; x < 480; x++)
                    vram32[200 * 512 + x] = 0xFF0000FF; /* the game writes a row itself */
                psp_display_snapshot_hi(hi, 2, 1, &w, &h);
                CHECK(hi[(2 * 200 + 1) * 960 + 101] == 0xFF0000FF,
                      "internal resolution: a row the game wrote itself shows VRAM's pixels (got %08X)",
                      hi[(2 * 200 + 1) * 960 + 101]);
                memcpy(vram32 + 200 * 512, ref + 200 * 512, 512 * 4); /* the clear keeps alpha (stencil) */
            } else {
                CHECK(psp_display_snapshot_hi(hi, 2, 2, &w, &h) && w == 960 && h == 544,
                      "anti-aliasing 2x at 2x: drawn at 4x, shown at 960 x 544 (got %d x %d)", w, h);
                int mid = 0;
                for (int i = 0; i < 960 * 544; i++) {
                    uint32_t g = (hi[i] >> 8) & 255, r = hi[i] & 255;
                    mid += r == g && g > 0x10 && g < 0xF0;
                }
                CHECK(mid > 50, "anti-aliasing: grey in-between pixels along the edge (%d)", mid);
            }
        }
        psp_ge_set_render_scale(1);
    }

    if (png) {
        SDL_Surface *surf = SDL_CreateSurface(480, 272, SDL_PIXELFORMAT_ABGR8888);
        for (int y = 0; y < 272; y++)
            for (int x = 0; x < 480; x++)
                ((uint32_t *)((uint8_t *)surf->pixels + y * surf->pitch))[x] = ((uint32_t *)psp_ge_vram())[y * 512 + x] | 0xFF000000u;
        printf("%s %s\n", SDL_SavePNG(surf, png) ? "saved" : "couldn't save", png);
        SDL_DestroySurface(surf);
    }
    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
