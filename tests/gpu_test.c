/* The GPU renderer, step 1 (gpu.c): the GPU device, the window's renderer made on it,
 * and a picture drawn through the port's present shader must come out on the window
 * exactly as it went in, at the PSP's size and at 2x. Skips (77) where no Vulkan
 * device exists. In the cloud: Mesa's lavapipe (Vulkan on the CPU). */
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include "gpu.h"

static int failures;

#define CHECK(cond, ...)                         \
    do {                                         \
        int ok_ = (cond);                        \
        printf(ok_ ? "ok    " : "FAIL  ");       \
        if (!ok_) failures++;                    \
        printf(__VA_ARGS__);                     \
        printf("\n");                            \
    } while (0)

static int check_size(SDL_Window *win, SDL_Renderer *r, int w, int h)
{
    SDL_SetWindowSize(win, w, h);
    SDL_SyncWindow(win);
    uint32_t *pic = SDL_malloc(sizeof *pic * (size_t)w * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            pic[y * w + x] = 0xFF000000u | (uint32_t)(x & 255) | (uint32_t)(y & 255) << 8 | (uint32_t)((x ^ y) & 255) << 16;
    int bad = -1;
    for (int frame = 0; frame < 2; frame++) { /* twice: the second reuses the textures */
        SDL_Texture *t = psp_gpu_picture(pic, w, h);
        if (!t) {
            CHECK(0, "%d x %d: psp_gpu_picture (%s)", w, h, SDL_GetError());
            SDL_free(pic);
            return 1;
        }
        SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        SDL_RenderTexture(r, t, NULL, NULL);
        SDL_Surface *s = SDL_RenderReadPixels(r, NULL);
        SDL_Surface *c = s ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_ABGR8888) : NULL;
        if (c && c->w == w && c->h == h) {
            bad = -1;
            for (int y = 0; y < h && bad < 0; y++)
                for (int x = 0; x < w && bad < 0; x++)
                    if ((((const uint32_t *)((const uint8_t *)c->pixels + y * c->pitch))[x] | 0xFF000000u) !=
                        pic[y * w + x])
                        bad = y * w + x;
        } else {
            bad = 0;
        }
        SDL_DestroySurface(c);
        SDL_DestroySurface(s);
        SDL_RenderPresent(r);
    }
    CHECK(bad < 0, "%d x %d: the picture through the GPU shader is unchanged (first difference at %d, %d)", w, h,
          bad < 0 ? -1 : bad % w, bad < 0 ? -1 : bad / w);
    SDL_free(pic);
    return 0;
}

/* The picture through psp_gpu_picture and back from the window (480 x 272), as ABGR. */
static bool shown(SDL_Renderer *r, const uint32_t *pic, uint32_t *out)
{
    SDL_Texture *t = psp_gpu_picture(pic, 480, 272);
    if (!t)
        return false;
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST);
    SDL_RenderClear(r);
    SDL_RenderTexture(r, t, NULL, NULL);
    SDL_Surface *s = SDL_RenderReadPixels(r, NULL);
    SDL_Surface *c = s ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_ABGR8888) : NULL;
    bool ok = c && c->w == 480 && c->h == 272;
    for (int y = 0; ok && y < 272; y++)
        SDL_memcpy(out + y * 480, (const uint8_t *)c->pixels + y * c->pitch, 480 * 4);
    SDL_DestroySurface(c);
    SDL_DestroySurface(s);
    SDL_RenderPresent(r);
    return ok;
}

static int ch(uint32_t c, int i) { return (int)(c >> (8 * i)) & 255; }

/* The picture effects (post.frag): each against its formula, and the filters leaving a
 * flat picture alone. */
static void check_post(SDL_Window *win, SDL_Renderer *r)
{
    SDL_SetWindowSize(win, 480, 272);
    SDL_SyncWindow(win);
    uint32_t *pic = SDL_malloc(480 * 272 * 4), *out = SDL_malloc(480 * 272 * 4);
    for (int y = 0; y < 272; y++)
        for (int x = 0; x < 480; x++)
            pic[y * 480 + x] = 0xFF000000u | (uint32_t)(x * 255 / 479) | (uint32_t)(y * 255 / 271) << 8 |
                               (uint32_t)((x + y) * 255 / 750) << 16;
    int worst;
#define EACH(expr)                                                         \
    worst = 0;                                                             \
    for (int i = 0; i < 480 * 272; i += 7)                                 \
        for (int k = 0; k < 3; k++) {                                      \
            int want_ = (expr), d_ = abs(ch(out[i], k) - want_);           \
            if (d_ > worst)                                                \
                worst = d_;                                                \
        }

    psp_gpu_set_post(0, 100, 100, 0, 0, false); /* saturation 0: grey */
    bool ok = shown(r, pic, out);
    EACH((int)(0.299 * ch(pic[i], 0) + 0.587 * ch(pic[i], 1) + 0.114 * ch(pic[i], 2) + 0.5));
    CHECK(ok && worst <= 2, "effects: saturation 0%% gives grey (worst difference %d)", worst);

    psp_gpu_set_post(20, 100, 100, 100, 0, false); /* brightness +20 */
    ok = shown(r, pic, out);
    EACH(SDL_min(255, ch(pic[i], k) + 51));
    CHECK(ok && worst <= 2, "effects: brightness +20 adds 51 of 255 (worst difference %d)", worst);

    psp_gpu_set_post(0, 150, 100, 100, 0, false); /* contrast 150% */
    ok = shown(r, pic, out);
    EACH(SDL_clamp((int)((ch(pic[i], k) - 127.5) * 1.5 + 127.5 + 0.5), 0, 255));
    CHECK(ok && worst <= 2, "effects: contrast 150%% (worst difference %d)", worst);

    psp_gpu_set_post(0, 100, 200, 100, 0, false); /* gamma 200%: brighter mid tones */
    ok = shown(r, pic, out);
    EACH((int)(SDL_pow(ch(pic[i], k) / 255.0, 0.5) * 255.0 + 0.5));
    CHECK(ok && worst <= 2, "effects: gamma 200%% (worst difference %d)", worst);

    /* Sharpening and FXAA on a flat picture: nothing to change. */
    for (int i = 0; i < 480 * 272; i++)
        pic[i] = 0xFF406080u;
    psp_gpu_set_post(0, 100, 100, 100, 100, true);
    ok = shown(r, pic, out);
    EACH(ch(pic[i], k));
    CHECK(ok && worst <= 1, "effects: sharpening + FXAA leave a flat picture alone (worst difference %d)", worst);

    /* FXAA on a hard slanted edge: pixels along it get in-between colours. */
    for (int y = 0; y < 272; y++)
        for (int x = 0; x < 480; x++)
            pic[y * 480 + x] = x * 2 > y * 5 + 40 ? 0xFFFFFFFFu : 0xFF000000u;
    psp_gpu_set_post(0, 100, 100, 100, 0, true);
    ok = shown(r, pic, out);
    int mid = 0;
    for (int i = 0; i < 480 * 272; i++)
        mid += ch(out[i], 0) > 20 && ch(out[i], 0) < 235;
    CHECK(ok && mid > 200, "effects: FXAA blends along a stepped edge (%d in-between pixels)", mid);

    /* Sharpening on a soft edge: the dark side gets darker, the light side lighter. */
    for (int y = 0; y < 272; y++)
        for (int x = 0; x < 480; x++)
            pic[y * 480 + x] = 0xFF000000u | 0x010101u * (uint32_t)(x < 238 ? 80 : x < 242 ? 80 + (x - 237) * 20 : 180);
    psp_gpu_set_post(0, 100, 100, 100, 100, false);
    ok = shown(r, pic, out);
    /* The ramp runs 80 (x 237) to 180 (x 242): its ends bend further out, the flat parts
     * and the straight ramp between stay. */
    CHECK(ok && ch(out[100 * 480 + 237], 0) < 75 && ch(out[100 * 480 + 242], 0) > 182 &&
              ch(out[100 * 480 + 10], 0) == 80 && ch(out[100 * 480 + 400], 0) == 180,
          "effects: sharpening steepens a soft edge (%d %d, flat parts %d %d)", ch(out[100 * 480 + 237], 0),
          ch(out[100 * 480 + 242], 0), ch(out[100 * 480 + 10], 0), ch(out[100 * 480 + 400], 0));
#undef EACH
    psp_gpu_set_post(0, 100, 100, 100, 0, false); /* off again */
    SDL_free(pic);
    SDL_free(out);
}

int main(void)
{
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("skip: no video (%s)\n", SDL_GetError());
        return 77;
    }
    SDL_Window *win = SDL_CreateWindow("gpu test", 480, 272, 0);
    SDL_Renderer *r = NULL;
    if (!win || !psp_gpu_init(win, &r)) {
        printf("skip: no GPU device here\n");
        return 77;
    }
    CHECK(psp_gpu_active() && psp_gpu_driver(), "GPU device: %s, renderer %s", psp_gpu_driver(),
          SDL_GetRendererName(r));
    check_size(win, r, 480, 272);
    check_size(win, r, 960, 544);
    check_post(win, r);
    check_size(win, r, 480, 272); /* effects off: unchanged again */
    psp_gpu_shutdown();
    CHECK(!psp_gpu_active(), "shut down");
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf(failures ? "FAILED\n" : "OK\n");
    return failures ? 1 : 0;
}
