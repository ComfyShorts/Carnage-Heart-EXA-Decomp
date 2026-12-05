/* The port's settings overlay (not the game's): a PC menu drawn over the game's
 * picture with Dear ImGui, opened with F1 or the gamepad's START + SELECT (held together). While
 * it is open the game sees no buttons; the game keeps running behind it.
 * docs/mod-features/settings-overlay.md says how to use it.
 *
 * Called from the main thread only (sdl_platform.c). Without Dear ImGui at build time
 * (cmake/imgui.cmake) overlay_none.c stands in and the overlay never opens. */
#ifndef OVERLAY_OVERLAY_H
#define OVERLAY_OVERLAY_H

#include <stdbool.h>

#include <SDL3/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What the overlay asks the platform layer to do. */
typedef struct OverlayHost {
    void (*apply_display)(void); /* g_settings' live graphics settings changed */
    void (*quit)(void);          /* the Quit button */
    const char *saves_dir;       /* the folders in use this run, for display */
    const char *disc_dir;
    const char *elf_path;
    int raster_threads;          /* in use this run */
    const char *renderer;        /* SDL's renderer in use */
} OverlayHost;

bool overlay_available(void); /* false when built without Dear ImGui */
bool overlay_init(SDL_Window *window, SDL_Renderer *renderer, const OverlayHost *host);
void overlay_shutdown(void);

/* Every SDL event, before the game's input sees it. True when the overlay used it (the
 * game must not see it). Opens and closes the overlay on F1 (START + SELECT: psp_platform_pump). */
bool overlay_event(const SDL_Event *ev);
bool overlay_is_open(void);
/* Opens the menu on a page by name ("general", "graphics", "controls", "folders",
 * "features"), for --settings-menu. False for an unknown name. */
bool overlay_open_page(const char *name);
/* Starts changing a binding on the Controls page, as pressing it does: control `id`
 * (ControlId), slot 0-3 (4 = add one), from the gamepad or the keyboard. The next key
 * or pad input becomes it. For the tests. */
void overlay_begin_rebind(int id, int slot, bool pad);
void overlay_set_open(bool open);

/* Draws the overlay (and the FPS counter, if on) over the frame, just before
 * SDL_RenderPresent. `game_frames` is the game's displayed-frame count. */
void overlay_render(unsigned game_frames);

#ifdef __cplusplus
}
#endif

#endif
