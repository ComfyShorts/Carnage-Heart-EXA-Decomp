/* Stands in for the settings overlay when the port is built without Dear ImGui
 * (cmake/imgui.cmake): F1 does nothing, settings.ini still works. */
#include "overlay.h"

bool overlay_available(void) { return false; }

bool overlay_init(SDL_Window *window, SDL_Renderer *renderer, const OverlayHost *host)
{
    (void)window;
    (void)renderer;
    (void)host;
    SDL_Log("[overlay] built without Dear ImGui: the F1 settings menu isn't available");
    return false;
}

void overlay_shutdown(void) {}
bool overlay_event(const SDL_Event *ev)
{
    (void)ev;
    return false;
}
bool overlay_is_open(void) { return false; }
void overlay_set_open(bool open) { (void)open; }
void overlay_render(unsigned game_frames) { (void)game_frames; }
void overlay_begin_rebind(int id, int slot, bool pad)
{
    (void)id;
    (void)slot;
    (void)pad;
}

bool overlay_open_page(const char *name)
{
    (void)name;
    return false;
}
