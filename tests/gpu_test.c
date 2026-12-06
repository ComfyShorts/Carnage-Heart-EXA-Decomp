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
    psp_gpu_shutdown();
    CHECK(!psp_gpu_active(), "shut down");
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf(failures ? "FAILED\n" : "OK\n");
    return failures ? 1 : 0;
}
