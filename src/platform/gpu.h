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

#endif
