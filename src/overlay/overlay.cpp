/* The port's settings overlay (overlay.h), drawn with Dear ImGui over the game's
 * picture. Not in the original game: docs/mod-features/settings-overlay.md.
 *
 * Layout (after the PC ports the owner asked for): a full-window dark, see-through
 * panel; a row of tabs along the top with Close and Quit on the right; a list of pages
 * down the left; the page's settings in titled sections on the right. Every setting
 * lives in g_settings (settings.h) and is saved to settings.ini when the menu closes.
 *
 * This file is port code only: nothing in it comes from the game. */
#include <stdio.h>
#include <string.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include "overlay.h"
#include "gen/psp_button_icons.h" /* tools/build_button_icons.sh, from res/psp-buttons/ */

extern "C" {
#include "controls.h"
#include "key_prompt.h"
#include "gpu.h"
#include "portable.h"
#include "rom_setup.h"
#include "settings.h"
#include "pcnet.h"
#include "net_check.h"
extern bool paint_patterns_enabled; /* paint_patterns.c */
const struct Controls *psp_controls(void);
const char *psp_controls_status(void);
void psp_controls_replace(const struct Controls *c);
bool psp_controls_save(void);
}

namespace {

SDL_Window *g_window;
SDL_Renderer *g_renderer;
OverlayHost g_host;
bool g_ready, g_open, g_dirty;
int g_tab, g_page[2];
bool g_confirm_quit;

/* Pictures of the PSP's buttons for the Controls page's left column, one per ControlId
 * (docs/mod-features/controls-button-icons.md). NULL = draw the button's name instead. */
SDL_Texture *g_button_icon[CTL_COUNT];

/* The folder picker answers on another thread. */
SDL_Mutex *g_pick_lock;
char g_pick_path[SETTINGS_PATH_MAX];
char *g_pick_target; /* which g_settings field the answer goes to */
bool g_pick_ready;

/* The FPS counter: the game's shown frames over the last half second. */
Uint64 g_fps_t0;
unsigned g_fps_f0;
float g_fps;

const char *const k_tabs[] = {"Settings", "Port features"};
const char *const k_pages0[] = {"General", "Graphics", "Picture effects", "Audio", "Controls", "Folders", "Network"};
const char *const k_pages1[] = {"Features"};

/* Blue on near-black, like the reference ports' menus. */
void apply_style(void)
{
    ImGuiStyle &st = ImGui::GetStyle();
    ImGui::StyleColorsDark(&st);
    st.WindowRounding = 0;
    st.FrameRounding = 3;
    st.GrabRounding = 3;
    st.FramePadding = ImVec2(8, 5);
    st.ItemSpacing = ImVec2(10, 8);
    st.WindowBorderSize = 0;
    ImVec4 *c = st.Colors;
    const ImVec4 blue(0.08f, 0.22f, 0.85f, 1.0f), blue_hi(0.20f, 0.38f, 1.0f, 1.0f), blue_dim(0.06f, 0.16f, 0.55f, 1.0f);
    c[ImGuiCol_Button] = blue;
    c[ImGuiCol_ButtonHovered] = blue_hi;
    c[ImGuiCol_ButtonActive] = blue_dim;
    c[ImGuiCol_FrameBg] = blue_dim;
    c[ImGuiCol_FrameBgHovered] = blue;
    c[ImGuiCol_FrameBgActive] = blue_hi;
    c[ImGuiCol_CheckMark] = ImVec4(1, 1, 1, 1);
    c[ImGuiCol_SliderGrab] = ImVec4(0.55f, 0.65f, 1.0f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(1, 1, 1, 1);
    c[ImGuiCol_Header] = blue;
    c[ImGuiCol_HeaderHovered] = blue_hi;
    c[ImGuiCol_HeaderActive] = blue_dim;
    c[ImGuiCol_Separator] = ImVec4(0.6f, 0.6f, 0.65f, 1.0f);
    c[ImGuiCol_PopupBg] = ImVec4(0.05f, 0.06f, 0.10f, 0.97f);
    c[ImGuiCol_NavCursor] = ImVec4(1, 0.85f, 0.2f, 1);
}

/* A TrueType font from the system if there is one (nothing is shipped), else ImGui's
 * own small pixel font. */
void load_font(void)
{
    ImGuiIO &io = ImGui::GetIO();
    static const char *const candidates[] = {
#ifdef _WIN32
        "C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\arial.ttf",
#else
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
#endif
    };
    for (const char *path : candidates)
        if (SDL_GetPathInfo(path, NULL) && io.Fonts->AddFontFromFileTTF(path, 18.0f)) {
            SDL_Log("[overlay] font %s", path);
            return;
        }
    io.Fonts->AddFontDefault();
    SDL_Log("[overlay] no system font found: using Dear ImGui's built-in font");
}

void changed(void) { g_dirty = true; }

void apply_display(void)
{
    changed();
    if (g_host.apply_display)
        g_host.apply_display();
}

/* "(next start)" in grey after a label. */
void next_start_note(void)
{
    ImGui::SameLine();
    ImGui::TextDisabled("(next start)");
}

void help_marker(const char *text)
{
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

/* A slider with - and + buttons either side, as in the reference menus. */
bool stepper_int(const char *id, int *v, int lo, int hi, const char *fmt)
{
    bool ch = false;
    ImGui::PushID(id);
    float w = ImGui::GetContentRegionAvail().x, b = ImGui::GetFrameHeight();
    if (ImGui::Button("-", ImVec2(b, b)) && *v > lo) {
        (*v)--;
        ch = true;
    }
    ImGui::SameLine(0, 4);
    ImGui::SetNextItemWidth(w - 2 * b - 8);
    ch |= ImGui::SliderInt("##v", v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine(0, 4);
    if (ImGui::Button("+", ImVec2(b, b)) && *v < hi) {
        (*v)++;
        ch = true;
    }
    ImGui::PopID();
    return ch;
}

bool combo(const char *label, int *v, const char *const *items, int count)
{
    ImGui::TextUnformatted(label);
    ImGui::SetNextItemWidth(-1);
    bool ch = false;
    ImGui::PushID(label);
    if (ImGui::BeginCombo("##c", items[*v])) {
        for (int i = 0; i < count; i++) {
            bool sel = i == *v;
            if (ImGui::Selectable(items[i], sel)) {
                ch = *v != i;
                *v = i;
            }
            if (sel)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::PopID();
    return ch;
}

/* Two columns side by side, as the reference menus lay out their sections. */
bool begin_columns(void)
{
    return ImGui::BeginTable("cols", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX);
}

/* ---- the pages ---- */

void page_general(void)
{
    if (!begin_columns())
        return;
    ImGui::TableNextColumn();
    ImGui::SeparatorText("This menu");
    ImGui::TextUnformatted("Background opacity");
    if (stepper_int("opacity", &g_settings.menu_opacity, 30, 100, "%d%%"))
        changed();
    ImGui::TextUnformatted("Menu size");
    if (stepper_int("size", &g_settings.menu_size, 75, 200, "%d%%"))
        changed();
    if (ImGui::Checkbox("Pause the game while this menu is open", &g_settings.menu_pause))
        changed();
    help_marker("On (default): the game, its music and its clock stop until you close the menu. Off: the game "
                "keeps running behind the menu (a battle carries on), but never sees your buttons.");
    ImGui::Spacing();
    ImGui::TextWrapped("Open and close this menu with F1, or START + SELECT together on the gamepad. Escape also closes "
                       "it. While it's open the game doesn't see your buttons.");

    ImGui::SeparatorText("Settings file");
    const char *path = settings_config_path();
    ImGui::TextWrapped("%s", path ? path : "(no config folder found)");
    ImGui::TextDisabled("Saved when you close this menu.");
    if (path && ImGui::Button("Open the settings folder", ImVec2(-1, 0))) {
        char dir[1024], url[1100];
        snprintf(dir, sizeof dir, "%s", path);
        char *slash = strrchr(dir, '/'), *bslash = strrchr(dir, '\\');
        if (bslash && (!slash || bslash > slash))
            slash = bslash;
        if (slash)
            *slash = 0;
        SDL_CreateDirectory(dir);
        for (char *p = dir; *p; p++)
            if (*p == '\\')
                *p = '/';
        snprintf(url, sizeof url, "file://%s%s", dir[0] == '/' ? "" : "/", dir);
        if (!SDL_OpenURL(url))
            SDL_Log("[overlay] can't open %s: %s", url, SDL_GetError());
    }

    ImGui::TableNextColumn();
    ImGui::SeparatorText("About");
    ImGui::TextWrapped("Carnage Heart EXA PC port. This menu is the port's own, not part of the PSP game. Its "
                       "defaults keep the game looking and playing as on the PSP.");
    int v = SDL_GetVersion();
    ImGui::Text("SDL %d.%d.%d, Dear ImGui %s", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v),
                SDL_VERSIONNUM_MICRO(v), IMGUI_VERSION);
    ImGui::Text("Renderer: %s", g_host.renderer ? g_host.renderer : "?");
    ImGui::Text("Settings: %s", settings_status());
    ImGui::EndTable();
}

void page_graphics(void)
{
    if (!begin_columns())
        return;
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Graphics options");
    if (ImGui::Button("Toggle fullscreen", ImVec2(-1, 0))) {
        g_settings.fullscreen = !g_settings.fullscreen;
        apply_display();
    }
    ImGui::TextDisabled("F11 also toggles it, with or without this menu.");

    static const char *const filters[FILTER_COUNT] = {"Sharp pixels (as on the PSP)", "Smooth (blurred)",
                                                      "Pixel art (sharp, soft edges)"};
    if (combo("Picture filter", &g_settings.filter, filters, FILTER_COUNT))
        apply_display();
    help_marker("How the PSP's 480 x 272 picture is enlarged to the window. The game is still drawn at "
                "480 x 272; this only changes the scaling.");

    static const char *const fits[FIT_COUNT] = {"Keep the PSP's shape (black bars)",
                                                "Whole-number scale only (sharpest)", "Stretch to fill the window"};
    if (combo("Fit to window", &g_settings.fit, fits, FIT_COUNT))
        apply_display();

    if (ImGui::Checkbox("Vsync", &g_settings.vsync))
        apply_display();
    help_marker("Waits for the monitor before showing each frame (no tearing). The game's own speed is "
                "always the PSP's 60 frames a second either way.");
    if (ImGui::Checkbox("Show the frame rate", &g_settings.show_fps))
        changed();
    help_marker("A small counter in a corner of the window: the frames a second the game shows (the PSP's is "
                "60).");
    if (g_settings.show_fps) {
        static const char *const corners[CORNER_COUNT] = {"Top left", "Top right", "Bottom left", "Bottom right"};
        ImGui::Indent();
        if (combo("Frame rate corner", &g_settings.fps_corner, corners, CORNER_COUNT))
            changed();
        ImGui::Unindent();
    }

    static const char *const aspects[ASPECT_COUNT] = {"The PSP's (480 x 272, about 16:9)", "16:9", "16:10",
                                                      "4:3 (squeezed)"};
    if (combo("Aspect ratio", &g_settings.aspect, aspects, ASPECT_COUNT))
        apply_display();
    help_marker("The shape the picture is shown at. The PSP's screen is already almost exactly 16:9, so there is "
                "no extra picture to show: other shapes stretch or squeeze the same picture. \"Stretch to fill "
                "the window\" above ignores this.");

    ImGui::SeparatorText("Textures");
    static const char *const texf[TEXFILTER_COUNT] = {"The game's choice (as on the PSP)", "Always sharp (nearest)",
                                                      "Always smooth (bilinear)"};
    if (combo("Texture filtering", &g_settings.texture_filter, texf, TEXFILTER_COUNT))
        apply_display();
    help_marker("How textures on the 3D models, maps and menus are sampled. The game picks sharp or smooth for "
                "each texture; this can force one everywhere. Forcing smooth can blur text and pixel art.");
    if (ImGui::Checkbox("Trilinear filtering", &g_settings.trilinear))
        apply_display();
    help_marker("Wherever a texture has smaller copies (mipmaps), blend smoothly between them, so distant ground "
                "doesn't shimmer or show seams between detail levels. Off = the game's own choice.");
    {
        static const char *const an[] = {"Off (as on the PSP)", "2x", "4x", "8x", "16x"};
        int idx = 0;
        while (idx < 4 && (1 << idx) < g_settings.anisotropy)
            idx++;
        if (combo("Anisotropic filtering", &idx, an, 5)) {
            g_settings.anisotropy = 1 << idx;
            apply_display();
        }
        help_marker("Keeps textures sharp on surfaces seen at a low angle, like the battle ground stretching "
                    "into the distance, by taking several samples along the slant. With Software it costs CPU "
                    "time on the ground: try 4x first and watch the frame rate in big battles.");
    }
    if (ImGui::Checkbox("PSP dithering", &g_settings.dither))
        apply_display();
    help_marker("The game draws in 16-bit colour. Where it turns dithering on, the PSP adds a fine 4 x 4 pattern "
                "that hides colour banding; this does the same (on = as the PSP). Off = flat bands of colour, "
                "a little cleaner up close.");

    ImGui::TableNextColumn();
    ImGui::SeparatorText("Resolution");
    {
        /* The GPU renderer goes to 8x (16x with anti-aliasing); software to 4x (8x). */
        bool gpu = psp_gpu_active();
        static const char *const res_gpu[] = {"1x (480 x 272, the PSP's)", "2x (960 x 544)", "3x (1440 x 816)",
                                              "4x (1920 x 1088)", "5x (2400 x 1360)", "6x (2880 x 1632)",
                                              "7x (3360 x 1904)", "8x (3840 x 2176)"};
        static const char *const res_sw[] = {"1x (480 x 272, the PSP's)", "2x (960 x 544)", "3x (1440 x 816)",
                                             "4x (1920 x 1088)", "5x (GPU only: 4x here)", "6x (GPU only: 4x here)",
                                             "7x (GPU only: 4x here)", "8x (GPU only: 4x here)"};
        int r = g_settings.resolution - 1;
        if (combo("Internal resolution", &r, gpu ? res_gpu : res_sw, SETTINGS_RES_MAX)) {
            g_settings.resolution = r + 1;
            apply_display();
        }
        help_marker("Draws the game's 3D and menus at a larger size, so edges and textures are sharper in a big "
                    "window. With the GPU renderer the graphics card does it, up to 8x (3840 x 2176, a 4K "
                    "screen). With Software the CPU draws every pixel, up to 4x: 2x is about 4 times the drawing "
                    "work and 3x 9 times, so watch the frame rate (Show the frame rate) in big battles. More "
                    "than your window shows is wasted: use Anti-aliasing for smoother edges instead. The game's "
                    "own picture is still kept at 480 x 272, as before.");
        static const char *const ss[] = {"Off", "2x (supersampling)", "3x (supersampling)", "4x (supersampling)"};
        int a = g_settings.antialiasing - 1;
        if (combo("Anti-aliasing", &a, ss, SETTINGS_AA_MAX)) {
            g_settings.antialiasing = a + 1;
            apply_display();
        }
        help_marker("Smooths jagged edges by drawing the picture 2, 3 or 4 times larger still and averaging it "
                    "down (supersampling). Costs the same as that much more internal resolution: 2x is 4 times "
                    "the drawing work. GPU: internal resolution x anti-aliasing is at most 16 (8x with 2x). "
                    "Software: at most 8, and 3x anti-aliasing at most. Anti-aliasing is lowered to fit.");
        if (gpu) {
            static const char *const fxr[FXRES_COUNT] = {"Full size (as the rest)", "Internal resolution (default)",
                                                         "Half", "Quarter"};
            if (combo("Big see-through effects", &g_settings.effects_resolution, fxr, FXRES_COUNT))
                apply_display();
            help_marker("Glows, smoke and blasts that cover the screen many times over (the map's barrier when "
                        "an OKE pushes into it) are drawn smaller and laid over the picture, which is much "
                        "faster at high settings. Internal resolution: drawn at the resolution picked above, "
                        "only without the anti-aliasing's extra size (no change without anti-aliasing). Half and "
                        "Quarter: smaller still, for a slower graphics card. Full size: the old way.");
        }
        int ur, ua;
        settings_scale(&g_settings, gpu, &ur, &ua);
        int scale = ur * ua;
        if (ur != g_settings.resolution || ua != g_settings.antialiasing)
            ImGui::TextDisabled("In use: %dx with %s anti-aliasing (the most %s can do)", ur,
                                ua > 1 ? (ua == 2 ? "2x" : ua == 3 ? "3x" : "4x") : "no", gpu ? "the GPU" : "Software");
        if (scale > 1)
            ImGui::TextDisabled("Drawn at %d x %d, shown at %d x %d", 480 * scale, 272 * scale, 480 * ur, 272 * ur);
        if (gpu && scale > 1) {
            /* The game shows two buffers in turn: each has a colour and a depth picture
             * at the drawing size (4 + 4 bytes a pixel), the averaged one at the shown
             * size with anti-aliasing, and the picture effects' copy. A guess at the
             * total, not a measurement. */
            double px_draw = 480.0 * scale * 272.0 * scale, px_shown = 480.0 * ur * 272.0 * ur;
            double mb = (2 * (px_draw * 8 + (ua > 1 ? px_shown * 4 : 0)) + px_shown * 4) / (1024.0 * 1024.0);
            if (mb >= 1024)
                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f),
                                   "About %.1f GB of graphics memory. Heavy: fine on an 8 GB card or more; lower it "
                                   "if the game stutters or the picture drops to 1x.", mb / 1024.0);
            else
                ImGui::TextDisabled("About %.0f MB of graphics memory", mb);
        }
        int failed = psp_gpu_failed_scale();
        if (gpu && failed > 1)
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                               "The graphics card couldn't make a %d x %d picture (out of memory?): the game is "
                               "shown at 1x. Lower the internal resolution or anti-aliasing.",
                               480 * failed, 272 * failed);
    }

    ImGui::SeparatorText("Renderer");
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g_window, &w, &h);
    ImGui::Text("Window: %d x %d", w, h);
    ImGui::Text("In use: %s, %d drawing thread%s", g_host.renderer ? g_host.renderer : "?", g_host.raster_threads,
                g_host.raster_threads == 1 ? "" : "s");

    {
        static const char *const be[] = {"Software (the CPU, exact)", "GPU (the graphics card, default)"};
        int v = g_settings.gpu ? 1 : 0;
        ImGui::TextUnformatted("Drawing");
        next_start_note();
        help_marker("GPU (the default): the graphics card (Vulkan) draws the game, with Internal resolution, "
                    "Anti-aliasing and Anisotropic filtering, and the CPU skips drawing what it draws. A frame "
                    "it can't draw is shown from the CPU's picture at 1x. No PSP dithering on the GPU. If the "
                    "GPU can't start, the port uses software and the log says why. Present with doesn't apply "
                    "to GPU. Software: the CPU draws everything, the exact picture, but large resolutions are "
                    "slow.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##backend", &v, be, 2)) {
            g_settings.gpu = v == 1;
            changed();
        }
    }
    /* SDL's render drivers, by name; "" is SDL's own choice. */
    ImGui::TextUnformatted("Present with");
    next_start_note();
    help_marker("Which SDL renderer puts the finished picture on screen (Direct3D, OpenGL, Vulkan, software). "
                "The game itself is always drawn by the port's own software GE.");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##renderer", g_settings.renderer[0] ? g_settings.renderer : "Automatic")) {
        if (ImGui::Selectable("Automatic", !g_settings.renderer[0])) {
            g_settings.renderer[0] = 0;
            changed();
        }
        for (int i = 0; i < SDL_GetNumRenderDrivers(); i++) {
            const char *n = SDL_GetRenderDriver(i);
            if (n && ImGui::Selectable(n, !strcmp(n, g_settings.renderer))) {
                snprintf(g_settings.renderer, sizeof g_settings.renderer, "%s", n);
                changed();
            }
        }
        ImGui::EndCombo();
    }

    ImGui::TextUnformatted("Drawing threads");
    next_start_note();
    help_marker("How many CPU threads draw the game's picture. 0 = all (at most 8). 1 is the old one-thread "
                "drawing. The picture is the same either way; more threads make busy battles faster. "
                "--raster-threads on the command line wins.");
    if (stepper_int("threads", &g_settings.raster_threads, 0, 8, g_settings.raster_threads ? "%d" : "Automatic"))
        changed();

    ImGui::TextUnformatted("Window size at start");
    next_start_note();
    char fmt[64];
    snprintf(fmt, sizeof fmt, "%%dx (%d x %d)", 480 * g_settings.window_scale, 272 * g_settings.window_scale);
    if (stepper_int("scale", &g_settings.window_scale, 1, 8, fmt))
        changed();

    ImGui::SeparatorText("Defaults");
    if (ImGui::Button("Reset all graphics settings", ImVec2(-1, 0)))
        ImGui::OpenPopup("Reset graphics?");
    help_marker("Every setting on this page back to the port's default (the PSP's look, GPU drawing, 2x "
                "window). Fullscreen stays as it is. Drawing, Present with, Drawing threads and Window size "
                "take effect at the next start.");
    if (ImGui::BeginPopupModal("Reset graphics?", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Put every graphics setting back to its default?");
        if (ImGui::Button("Reset", ImVec2(120, 0))) {
            settings_reset_graphics(&g_settings);
            apply_display();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::EndTable();
}

void page_effects(void)
{
    if (!begin_columns())
        return;
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Colour");
    {
        bool gpu = psp_gpu_active();
        if (!gpu)
            ImGui::TextDisabled("GPU renderer only (Graphics > Drawing), except Scanlines.");
        ImGui::BeginDisabled(!gpu);
        ImGui::TextUnformatted("Brightness");
        help_marker("Adds to (or takes from) every colour. 0 = as the game draws it.");
        if (stepper_int("bright", &g_settings.brightness, -50, 50, "%d"))
            apply_display();
        ImGui::TextUnformatted("Contrast");
        help_marker("Spreads the colours away from (or towards) mid grey. 100% = as the game draws it.");
        if (stepper_int("contrast", &g_settings.contrast, 50, 150, "%d%%"))
            apply_display();
        ImGui::TextUnformatted("Gamma");
        help_marker("Brightens (above 100%) or darkens (below) the mid tones while black and white stay as they "
                    "are: useful when dark maps look too dark on your screen. 100% = as the game draws it.");
        if (stepper_int("gamma", &g_settings.gamma, 50, 200, "%d%%"))
            apply_display();
        ImGui::TextUnformatted("Colour saturation");
        help_marker("How strong the colours are: 0% is black and white, 200% twice as vivid. 100% = as the game "
                    "draws it.");
        if (stepper_int("sat", &g_settings.saturation, 0, 200, "%d%%"))
            apply_display();
        ImGui::EndDisabled();
        ImGui::TableNextColumn();
        ImGui::SeparatorText("Sharpness and edges");
        ImGui::BeginDisabled(!gpu);
        ImGui::TextUnformatted("Sharpening");
        help_marker("Makes edges and texture detail crisper, more where the picture is soft and less where it "
                    "already has strong contrast, so edges don't get bright halos. Good with Smooth textures or "
                    "an internal resolution below your window's. 0% = off.");
        if (stepper_int("sharp", &g_settings.sharpen, 0, 100, "%d%%"))
            apply_display();
        if (ImGui::Checkbox("FXAA (smooth jagged edges, cheap)", &g_settings.fxaa))
            apply_display();
        help_marker("A filter that finds stair-stepped edges in the finished picture and blends along them. Much "
                    "cheaper than Anti-aliasing (supersampling) but softer: it can blur small text and the "
                    "game's pixel art a little. Works best with a high internal resolution.");
        ImGui::EndDisabled();
        ImGui::SeparatorText("Retro");
        ImGui::TextUnformatted("Scanlines");
        help_marker("Darkens a thin line between each of the PSP's 272 rows, like an old TV or a CRT monitor. "
                    "They follow the window's size, so they look most even with Fit to window: Whole-number "
                    "scale only, and need a window at least 2x (960 x 544). 0% = off. Works with both "
                    "renderers.");
        if (stepper_int("scan", &g_settings.scanlines, 0, 100, "%d%%"))
            apply_display();
        ImGui::SeparatorText("Defaults");
        ImGui::BeginDisabled(!settings_post_active(&g_settings) && !g_settings.scanlines);
        {
            if (ImGui::Button("Reset the picture effects", ImVec2(-1, 0))) {
                g_settings.brightness = g_settings.sharpen = g_settings.scanlines = 0;
                g_settings.contrast = g_settings.gamma = g_settings.saturation = 100;
                g_settings.fxaa = false;
                apply_display();
            }
        }
        ImGui::EndDisabled();
        ImGui::TextWrapped("These are the port's own, not the PSP's. All are off by default, so the game looks "
                           "as on the PSP. They change the finished picture only.");
    }
    ImGui::EndTable();
}

void page_audio(void)
{
    if (!begin_columns())
        return;
    ImGui::TableNextColumn();
    ImGui::SeparatorText("Volume");
    ImGui::TextUnformatted("Master volume");
    if (stepper_int("volume", &g_settings.volume, 0, 100, "%d%%"))
        apply_display();
    ImGui::TextUnformatted("Music");
    if (stepper_int("music", &g_settings.music, 0, 100, "%d%%"))
        apply_display();
    help_marker("The background music and the opening movie's sound.");
    ImGui::TextUnformatted("Sound effects");
    if (stepper_int("effects", &g_settings.effects, 0, 100, "%d%%"))
        apply_display();
    help_marker("The menus' sounds, gunfire, explosions and the other effects.");
    if (ImGui::Checkbox("Mute", &g_settings.mute))
        apply_display();
    if (ImGui::Checkbox("Mute while the game window is in the background", &g_settings.mute_in_background))
        apply_display();
    ImGui::Spacing();
    ImGui::TextWrapped("These act on top of the game's own Sound Levels (System Menu), which stay as they are "
                       "in your save.");

    ImGui::TableNextColumn();
    ImGui::SeparatorText("Device");
    const char *drv = SDL_GetCurrentAudioDriver();
    ImGui::Text("In use: %s", drv ? drv : "(no sound)");
    ImGui::TextUnformatted("Audio driver");
    next_start_note();
    help_marker("SDL's way of reaching the sound card (Windows: wasapi or directsound). Automatic is almost always "
                "right. --audio-driver on the command line wins.");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##audiodrv", g_settings.audio_driver[0] ? g_settings.audio_driver : "Automatic")) {
        if (ImGui::Selectable("Automatic", !g_settings.audio_driver[0])) {
            g_settings.audio_driver[0] = 0;
            changed();
        }
        for (int i = 0; i < SDL_GetNumAudioDrivers(); i++) {
            const char *n = SDL_GetAudioDriver(i);
            if (n && ImGui::Selectable(n, !strcmp(n, g_settings.audio_driver))) {
                snprintf(g_settings.audio_driver, sizeof g_settings.audio_driver, "%s", n);
                changed();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::EndTable();
}

/* ---- controls: the bindings, changed by pressing the new key or button ---- */

Controls g_edit;         /* the bindings being edited (a copy of the ones in use) */
bool g_controls_dirty;   /* controls.ini needs writing when the menu closes */
bool g_cap;              /* waiting for a key or pad input */
bool g_cap_pad;          /* ... from the gamepad (else the keyboard) */
int g_cap_id, g_cap_slot; /* the control, and its slot (CTL_MAX_BINDS = a new one) */
bool g_cap_open_popup;
char g_cap_note[160];

void pad_name(PadSource s, bool stick, char *buf, size_t size)
{
    const char *n = s.kind == PAD_BUTTON ? SDL_GetGamepadStringForButton((SDL_GamepadButton)s.code)
                    : s.kind != PAD_NONE ? SDL_GetGamepadStringForAxis((SDL_GamepadAxis)s.code)
                                         : NULL;
    snprintf(buf, size, "%s%s", n ? n : "",
             s.kind == PAD_AXIS_NEG ? "-" : s.kind == PAD_AXIS_POS && stick ? "+" : "");
}

void controls_apply(void)
{
    psp_controls_replace(&g_edit);
    g_controls_dirty = true;
}

/* Slot k of a control's keys or pad inputs taken out, the rest moved up. */
void unbind(int id, int k, bool pad)
{
    for (int i = k; i < CTL_MAX_BINDS - 1; i++) {
        if (pad)
            g_edit.pad[id][i] = g_edit.pad[id][i + 1];
        else
            g_edit.keys[id][i] = g_edit.keys[id][i + 1];
    }
    if (pad)
        g_edit.pad[id][CTL_MAX_BINDS - 1] = PadSource{PAD_NONE, 0};
    else
        g_edit.keys[id][CTL_MAX_BINDS - 1] = 0;
    controls_apply();
}

int bind_count(int id, bool pad)
{
    int n = 0;
    while (n < CTL_MAX_BINDS && (pad ? g_edit.pad[id][n].kind != PAD_NONE : g_edit.keys[id][n] != 0))
        n++;
    return n;
}

void start_capture(int id, int slot, bool pad)
{
    g_cap = true;
    g_cap_pad = pad;
    g_cap_id = id;
    g_cap_slot = slot;
    g_cap_open_popup = true;
    g_cap_note[0] = 0;
}

void finish_capture_key(int scancode)
{
    int id = g_cap_id, n = bind_count(id, false);
    int slot = g_cap_slot < n ? g_cap_slot : n;
    if (slot >= CTL_MAX_BINDS)
        slot = CTL_MAX_BINDS - 1;
    g_edit.keys[id][slot] = scancode;
    g_cap = false;
    controls_apply();
}

void finish_capture_pad(PadSource src)
{
    int id = g_cap_id, n = bind_count(id, true);
    int slot = g_cap_slot < n ? g_cap_slot : n;
    if (slot >= CTL_MAX_BINDS)
        slot = CTL_MAX_BINDS - 1;
    g_edit.pad[id][slot] = src;
    g_cap = false;
    controls_apply();
}

/* One cell: a button per binding (press it to change that one) and + to add one. */
void bind_cell(int id, bool pad)
{
    ImGui::PushID(pad ? 1000 + id : id);
    int n = bind_count(id, pad);
    for (int k = 0; k < n; k++) {
        char label[64];
        if (pad)
            pad_name(g_edit.pad[id][k], id >= CTL_STICK_UP, label, sizeof label);
        else
            snprintf(label, sizeof label, "%s", SDL_GetScancodeName((SDL_Scancode)g_edit.keys[id][k]));
        ImGui::PushID(k);
        if (ImGui::SmallButton(label[0] ? label : "?"))
            start_capture(id, k, pad);
        ImGui::PopID();
        ImGui::SameLine();
    }
    if (n < CTL_MAX_BINDS) {
        if (ImGui::SmallButton("+"))
            start_capture(id, CTL_MAX_BINDS, pad);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Add a %s", pad ? "gamepad input" : "key");
    } else {
        ImGui::NewLine();
    }
    ImGui::PopID();
}

void capture_popup(void)
{
    if (g_cap_open_popup) {
        ImGui::OpenPopup("Change a binding");
        g_cap_open_popup = false;
    }
    if (!ImGui::BeginPopupModal("Change a binding", NULL, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (!g_cap) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    ImGui::Text("%s for: %s", g_cap_pad ? "Press a gamepad button, or push a stick or trigger" : "Press a key",
                controls_name((ControlId)g_cap_id));
    ImGui::TextDisabled("Escape cancels. F1, F11 and Escape can't be bound.");
    if (g_cap_note[0])
        ImGui::TextColored(ImVec4(1, 0.8f, 0.3f, 1), "%s", g_cap_note);
    bool exists = g_cap_slot < bind_count(g_cap_id, g_cap_pad);
    if (exists && ImGui::Button("Remove this binding")) {
        unbind(g_cap_id, g_cap_slot, g_cap_pad);
        g_cap = false;
    }
    if (exists)
        ImGui::SameLine();
    if (ImGui::Button("Cancel"))
        g_cap = false;
    if (!g_cap)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

/* While capturing: the next key or pad input becomes the binding. True when used. */
bool capture_event(const SDL_Event *ev)
{
    if (!g_cap)
        return false;
    if (ev->type == SDL_EVENT_KEY_DOWN) {
        if (ev->key.repeat)
            return true;
        if (ev->key.key == SDLK_ESCAPE) {
            g_cap = false;
            return true;
        }
        if (g_cap_pad)
            return true;
        if (ev->key.key == SDLK_F1 || ev->key.key == SDLK_F11) {
            snprintf(g_cap_note, sizeof g_cap_note, "%s is the port's own key: pick another.",
                     ev->key.key == SDLK_F1 ? "F1" : "F11");
            return true;
        }
        if (ev->key.scancode > 0 && ev->key.scancode < CTL_SCANCODES)
            finish_capture_key((int)ev->key.scancode);
        return true;
    }
    if (ev->type == SDL_EVENT_KEY_UP)
        return true;
    if (!g_cap_pad)
        return ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev->type == SDL_EVENT_GAMEPAD_AXIS_MOTION ||
               ev->type == SDL_EVENT_GAMEPAD_BUTTON_UP;
    if (ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (ev->gbutton.button < CTL_PAD_BUTTONS)
            finish_capture_pad(PadSource{PAD_BUTTON, ev->gbutton.button});
        return true;
    }
    if (ev->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        int v = ev->gaxis.value;
        bool trigger = ev->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ev->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        if (ev->gaxis.axis < CTL_PAD_AXES && (v > 24000 || (!trigger && v < -24000)))
            finish_capture_pad(PadSource{v > 0 ? PAD_AXIS_POS : PAD_AXIS_NEG, ev->gaxis.axis});
        return true;
    }
    return ev->type == SDL_EVENT_GAMEPAD_BUTTON_UP;
}

/* Reads the PNG pictures of the PSP buttons (gen/psp_button_icons.h) into textures.
 * A picture that fails to load just leaves that row's name in words. */
void load_button_icons(void)
{
    static_assert(sizeof k_psp_button_icons / sizeof k_psp_button_icons[0] == CTL_COUNT,
                  "one button icon per ControlId");
    int loaded = 0;
    for (int id = 0; id < CTL_COUNT; id++) {
        SDL_IOStream *io = SDL_IOFromConstMem(k_psp_button_icons[id].png, k_psp_button_icons[id].size);
        SDL_Surface *s = io ? SDL_LoadPNG_IO(io, true) : NULL;
        if (s) {
            g_button_icon[id] = SDL_CreateTextureFromSurface(g_renderer, s);
            SDL_DestroySurface(s);
        }
        if (g_button_icon[id]) {
            SDL_SetTextureScaleMode(g_button_icon[id], SDL_SCALEMODE_LINEAR);
            loaded++;
        }
    }
    if (loaded != CTL_COUNT)
        SDL_Log("[overlay] %d of %d PSP button icons loaded: %s", loaded, CTL_COUNT, SDL_GetError());
}

void free_button_icons(void)
{
    for (int id = 0; id < CTL_COUNT; id++) {
        if (g_button_icon[id])
            SDL_DestroyTexture(g_button_icon[id]);
        g_button_icon[id] = NULL;
    }
}

/* The Controls table's left cell: the PSP button's picture, as tall as a binding button,
 * with its name when the mouse is over it. */
void button_icon_cell(int id)
{
    SDL_Texture *t = g_button_icon[id];
    float w, h;
    if (!t || !SDL_GetTextureSize(t, &w, &h) || h <= 0.0f) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(controls_name((ControlId)id));
        return;
    }
    float size = ImGui::GetFrameHeight();
    ImGui::Image((ImTextureID)(intptr_t)t, ImVec2(size * w / h, size));
    ImGui::SetItemTooltip("%s", controls_symbol((ControlId)id)[0] & 0x80 ? controls_name((ControlId)id)
                                                                         : controls_symbol((ControlId)id));
}

void page_controls(void)
{
    if (!g_controls_dirty && !g_cap)
        g_edit = *psp_controls();
    ImGui::SeparatorText("The game's buttons");
    ImGui::TextWrapped("Press a binding to change it (or remove it), + to add one; up to %d each. Changes work at "
                       "once and are saved to controls.ini when you close this menu.",
                       CTL_MAX_BINDS);
    ImGui::TextDisabled("From %s", psp_controls_status());
    if (ImGui::BeginTable("controls", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                             ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("PSP", 0, 1.0f);
        ImGui::TableSetupColumn("Keyboard", 0, 2.0f);
        ImGui::TableSetupColumn("Gamepad", 0, 2.0f);
        ImGui::TableHeadersRow();
        for (int id = 0; id < CTL_COUNT; id++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            button_icon_cell(id);
            ImGui::TableNextColumn();
            bind_cell(id, false);
            ImGui::TableNextColumn();
            bind_cell(id, true);
        }
        ImGui::EndTable();
    }
    capture_popup();
    if (ImGui::Checkbox("The left stick also moves the D-pad", &g_edit.stick_moves_dpad))
        controls_apply();
    help_marker("So the stick works in the menus. On the PSP the menus read only the D-pad.");
    ImGui::TextUnformatted("Stick deadzone");
    if (stepper_int("deadzone", &g_edit.deadzone, 1, 99, "%d%%"))
        controls_apply();
    help_marker("How far a stick or trigger must go to count. 50% is the game's own centre zone.");
    if (ImGui::Button("Restore the default controls")) {
        controls_defaults(&g_edit);
        controls_apply();
    }
    ImGui::SeparatorText("The port's own keys");
    ImGui::BulletText("F1, or START + SELECT together on the gamepad: open or close this menu");
    ImGui::BulletText("F11: fullscreen on or off");
    ImGui::BulletText("Escape: close this menu; with the menu closed, quit the game (no save)");
    ImGui::BulletText("In this menu: mouse, or arrows + Enter, or the gamepad's D-pad + A / Cross (B / Circle backs out)");
}

/* ---- folders ---- */

void SDLCALL folder_picked(void *userdata, const char *const *files, int filter)
{
    (void)filter;
    SDL_LockMutex(g_pick_lock);
    if (files && files[0]) {
        snprintf(g_pick_path, sizeof g_pick_path, "%s", files[0]);
        g_pick_target = (char *)userdata;
        g_pick_ready = true;
    }
    SDL_UnlockMutex(g_pick_lock);
}

void take_pick(void)
{
    SDL_LockMutex(g_pick_lock);
    if (g_pick_ready && g_pick_target) {
        /* Kept relative to chexa-pc's folder where it can be (portable.h), so the
         * install still works when its drive letter changes. */
        portable_shorten(g_pick_path, g_pick_target, SETTINGS_PATH_MAX);
        changed();
    }
    g_pick_ready = false;
    SDL_UnlockMutex(g_pick_lock);
}

void folder_row(const char *label, char *value, const char *in_use, bool file, const char *help)
{
    ImGui::PushID(label);
    ImGui::TextUnformatted(label);
    next_start_note();
    help_marker(help);
    float bw = ImGui::CalcTextSize("Browse...").x + ImGui::GetStyle().FramePadding.x * 2;
    float dw = ImGui::CalcTextSize("Default").x + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - dw - 2 * ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::InputTextWithHint("##path", "(the port's default)", value, SETTINGS_PATH_MAX))
        changed();
    ImGui::SameLine();
    if (ImGui::Button("Browse...")) {
        static char resolved[1100];
        const char *start = value[0] ? portable_resolve(value, resolved, sizeof resolved) : NULL;
        if (file) {
            static const SDL_DialogFileFilter elf_filter[] = {{"EBOOT.elf", "elf"}, {"All files", "*"}};
            SDL_ShowOpenFileDialog(folder_picked, value, g_window, elf_filter, 2, start, false);
        } else {
            SDL_ShowOpenFolderDialog(folder_picked, value, g_window, start, false);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Default")) {
        value[0] = 0;
        changed();
    }
    ImGui::TextDisabled("In use now: %s", in_use && *in_use ? in_use : "(none)");
    ImGui::Spacing();
    ImGui::PopID();
}

void page_folders(void)
{
    take_pick();
    ImGui::SeparatorText("Folders and files");
    ImGui::TextWrapped("Empty means the port's default. These take effect when you restart the game. A folder given "
                       "on the command line (--disc, --saves, --elf) wins over these for that run.");
    ImGui::TextWrapped("The port is portable: a folder inside the port's folder is kept as a relative path "
                       "(\"disc\"), one elsewhere on the same drive without its drive letter (\"\\Games\\MyDisc\"), "
                       "so it still works from a USB drive that gets another letter.");
    ImGui::Spacing();
    folder_row("Game files (the folder holding PSP_GAME)", g_settings.disc, g_host.disc_dir, false,
               "Your extracted disc. When this is empty: a folder named disc beside CarnageHeartEXA-PC.exe if it holds "
               "PSP_GAME, else data\\game (the ISO setup's copy).");
    folder_row("Saves", g_settings.saves, g_host.saves_dir, false,
               "Where the game's save files go. Default: data\\saves beside CarnageHeartEXA-PC.exe. Moving it doesn't "
               "copy your old saves: copy them yourself.");
    folder_row("Decrypted EBOOT.elf (the menus' text)", g_settings.elf, g_host.elf_path, true,
               "Default: EBOOT.elf beside CarnageHeartEXA-PC.exe, else in the game files folder.");

    ImGui::SeparatorText("Game files from your ISO");
    ImGui::TextWrapped("The port's own setup copies the game files out of your ISO into data\\game and asks "
                       "for the decrypted EBOOT that PPSSPP dumps (docs/mod-features/rom-setup.md).");
    if (rom_setup_redo_requested()) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f),
                           "The setup window opens when you next start the game.");
        if (ImGui::Button("Cancel the new setup"))
            rom_setup_clear_redo();
    } else if (ImGui::Button("Set up the game files again from an ISO")) {
        rom_setup_request_redo();
    }
    next_start_note();
    help_marker("Same as --reset-iso. At the next start the setup window asks for your ISO again (and the EBOOT, "
                "unless the one already set up still checks out). The old copy in data\\game is kept until the "
                "new one is complete. Saves and settings aren't touched.");
}

/* ---- network: Network Play between PCs (docs/mod-features/network-play-pc.md) ---- */

bool port_field(const char *label, int *v, const char *help)
{
    ImGui::TextUnformatted(label);
    help_marker(help);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushID(label);
    int n = *v;
    bool ch = ImGui::InputInt("##p", &n, 1, 100);
    ImGui::PopID();
    if (ch) {
        n = n < 1024 ? 1024 : n > 65535 ? 65535 : n;
        ch = n != *v;
        *v = n;
    }
    return ch;
}

void page_network(void)
{
    net_check_update(); /* the connection check runs while this page is drawn */
    if (!begin_columns())
        return;
    ImGui::TableNextColumn();
    ImGui::SeparatorText("You");
    ImGui::TextUnformatted("Player name");
    help_marker("The name the other players see. The game's Network Play screens arrive in a later update of the "
                "port; this page's settings are already saved and used by the connection check.");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##netname", g_settings.net_name, sizeof g_settings.net_name)) {
        if (!g_settings.net_name[0])
            snprintf(g_settings.net_name, sizeof g_settings.net_name, "Player");
        changed();
    }
    static char s_local[PCNET_ADDRESS_MAX];
    static bool s_local_done;
    if (!s_local_done) {
        pcnet_local_address(s_local, sizeof s_local);
        s_local_done = true;
    }
    ImGui::Text("This PC's address on your network: %s", s_local[0] ? s_local : "(not found)");
    help_marker("What a friend on the same network (or the same virtual LAN, such as ZeroTier or Radmin VPN) "
                "types to connect to you. Over the internet they need your public address instead, and you need "
                "to forward the game port on your router.");

    ImGui::SeparatorText("Ports (UDP)");
    if (port_field("Game port", &g_settings.net_port,
                   "Where the host receives the players. To play over the internet, the host forwards this UDP "
                   "port on the router to this PC. Default 47100."))
        changed();
    if (port_field("Finding games on the local network", &g_settings.net_lan_port,
                   "Every PC that hosts or looks for games uses it; all players must use the same number. "
                   "Default 47101."))
        changed();
    if (ImGui::Button("Default ports")) {
        g_settings.net_port = PCNET_DEFAULT_PORT;
        g_settings.net_lan_port = PCNET_DEFAULT_LAN_PORT;
        changed();
    }
    ImGui::Spacing();
    ImGui::TextWrapped("The first time the port uses the network, Windows Firewall asks: tick Private networks "
                       "and click Allow access.");

    ImGui::TableNextColumn();
    ImGui::SeparatorText("Connection check");
    if (!pcnet_available()) {
        ImGui::TextWrapped("This build has no network support (ENet couldn't be downloaded when it was built).");
        ImGui::EndTable();
        return;
    }
    ImGui::TextWrapped("Checks that two PCs reach each other. One PC hosts; the others find it below or type its "
                       "address. Keep this page open on every PC while checking.");
    int state = net_check_state();
    if (state == NET_CHECK_OFF) {
        if (ImGui::Button("Host"))
            net_check_host((uint16_t)g_settings.net_port, (uint16_t)g_settings.net_lan_port, g_settings.net_name);
        ImGui::SameLine();
        if (ImGui::Button("Find games on the local network"))
            net_check_find((uint16_t)g_settings.net_lan_port);
        ImGui::TextUnformatted("Connect by IP address");
        help_marker("The host's address: on the same network, the one its Network page shows; over the internet, "
                    "the host's public address (the host forwards the game port). Uses the game port above.");
        ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 6.0f);
        if (ImGui::InputText("##netaddr", g_settings.net_last_address, sizeof g_settings.net_last_address))
            changed();
        ImGui::SameLine();
        ImGui::BeginDisabled(!g_settings.net_last_address[0]);
        if (ImGui::Button("Connect", ImVec2(-1, 0)))
            net_check_connect(g_settings.net_last_address, (uint16_t)g_settings.net_port, g_settings.net_name);
        ImGui::EndDisabled();
    } else {
        static const char *const k_states[] = {"", "Hosting", "Looking for games", "Connecting", "Connected"};
        ImGui::Text("%s", k_states[state]);
        ImGui::SameLine();
        if (ImGui::Button("Stop"))
            net_check_stop();
    }
    if (net_check_state() == NET_CHECK_FINDING) {
        PcNetLanHost rooms[8];
        int n = net_check_rooms(rooms, 8);
        if (n == 0)
            ImGui::TextDisabled("No games heard yet (a host announces itself once a second).");
        for (int i = 0; i < n; i++) {
            char label[PCNET_LAN_PAYLOAD + PCNET_ADDRESS_MAX + 32];
            int len = (int)rooms[i].payload_size - 12; /* after "CHEXA-CHECK " */
            SDL_snprintf(label, sizeof label, "%.*s  (%s)##room%d", len > 0 ? len : 0, (const char *)rooms[i].payload + 12,
                     rooms[i].address, i);
            if (ImGui::Button(label, ImVec2(-1, 0))) {
                SDL_snprintf(g_settings.net_last_address, sizeof g_settings.net_last_address, "%s", rooms[i].address);
                changed();
                net_check_connect(rooms[i].address, rooms[i].port, g_settings.net_name);
                break;
            }
        }
    }
    char status[1024];
    net_check_status(status, sizeof status);
    if (status[0]) {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", status);
    }
    ImGui::EndTable();
}

/* ---- port features ---- */

void page_features(void)
{
    ImGui::SeparatorText("Button prompts");
    {
        static const char *const k_prompts[] = {"Keyboard and mouse", "Keyboard only", "PSP buttons (the game's own)"};
        int p = g_settings.button_prompts;
        if (p < 0 || p > 2)
            p = 0;
        if (ImGui::Combo("Button prompts", &p, k_prompts, 3)) {
            g_settings.button_prompts = p;
            g_key_prompts = p; /* live: the next frame draws them */
            changed();
        }
        help_marker("What the game's screens show for its buttons: the guide lines at the bottom, the help text "
                    "(\"Press the Z key\") and the Assign Button list. Keyboard and mouse (default) = your first key "
                    "for each button, from Settings > Controls, with a small mouse where a click or the wheel does the "
                    "same. PSP buttons = the game's own pictures. Takes effect at once. See "
                    "docs/mod-features/keyboard-mouse-prompts.md.");
    }
    ImGui::SeparatorText("The port's optional features");
    ImGui::TextWrapped("All take effect when you restart the game. Each has its own page in docs/mod-features/.");
    ImGui::Spacing();
    if (ImGui::Checkbox("Unlock every chip and part", &g_settings.unlock_all))
        changed();
    next_start_note();
    help_marker("Same as --unlock-all. Off = the game's own unlocking.");
    if (ImGui::Checkbox("Unlock all Shop items", &g_settings.unlock_shop))
        changed();
    next_start_note();
    help_marker("Same as --unlock-shop. On = Battle Mode owns everything the Shop sells (the extra maps, Customize "
                "Music, Snapshot, both OKE bodies), for free. Off (default) = the game's own Shop.");
    if (ImGui::Checkbox("All OKEs can use every unique paint pattern", &g_settings.all_paint_patterns)) {
        paint_patterns_enabled = g_settings.all_paint_patterns; /* live */
        changed();
    }
    help_marker("Takes effect at once. On = OKE Customization > Design pages through patterns 5, 6, 7...: every "
                "other body's own Paint Pattern 4, copied onto this body by shape (made by the port, so some look "
                "rough). Left / right or the arrows change the page. Off (default) = the game's patterns 1-4; an "
                "OKE that wears a borrowed pattern shows its own again. See docs/mod-features/all-paint-patterns.md.");
    if (ImGui::Checkbox("Button hints for a manual OKE in battle", &g_settings.battle_hints))
        changed();
    next_start_note();
    help_marker("Same as --battle-hints.");
    if (ImGui::Checkbox("Start Test Program uses the OKE in progress", &g_settings.test_oke_in_progress))
        changed();
    next_start_note();
    help_marker("On (default) = Software Setup's Start Test Program always puts the OKE you are editing on the "
                "Friend team (in member 1's place); the enemy, map, time and other settings still come from "
                "Battle > Test Program. Off = the game's own: only the OKEs registered there fight.");
}

void draw_fps(void)
{
    ImGuiViewport *vp = ImGui::GetMainViewport();
    int c = g_settings.fps_corner;
    bool right = c == CORNER_TOP_RIGHT || c == CORNER_BOTTOM_RIGHT;
    bool bottom = c == CORNER_BOTTOM_LEFT || c == CORNER_BOTTOM_RIGHT;
    ImGui::SetNextWindowPos(ImVec2(right ? vp->Pos.x + vp->Size.x - 8 : vp->Pos.x + 8,
                                   bottom ? vp->Pos.y + vp->Size.y - 8 : vp->Pos.y + 8),
                            ImGuiCond_Always, ImVec2(right ? 1.0f : 0.0f, bottom ? 1.0f : 0.0f));
    ImGui::SetNextWindowBgAlpha(0.6f);
    ImGui::Begin("##fps", NULL,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings);
    ImGui::Text("%.0f FPS", g_fps);
    ImGui::End();
}

void draw_menu(void)
{
    ImGuiViewport *vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::SetNextWindowBgAlpha(g_settings.menu_opacity / 100.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(vp->Size.x * 0.05f, vp->Size.y * 0.05f));
    ImGui::Begin("Settings##overlay", NULL,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();

    /* The top bar: tabs, then Close and Quit on the right. */
    for (int i = 0; i < 2; i++) {
        if (i)
            ImGui::SameLine();
        bool sel = g_tab == i;
        if (!sel)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        if (ImGui::Button(k_tabs[i]))
            g_tab = i;
        if (!sel)
            ImGui::PopStyleColor();
    }
    const ImGuiStyle &st = ImGui::GetStyle();
    float close_w = ImGui::CalcTextSize("Close (F1 / START+SELECT)").x + st.FramePadding.x * 2;
    float quit_w = ImGui::CalcTextSize("Quit game").x + st.FramePadding.x * 2;
    ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - close_w - quit_w - st.ItemSpacing.x);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.08f, 0.08f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.15f, 0.15f, 1));
    if (ImGui::Button("Quit game"))
        g_confirm_quit = true;
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.35f, 0.38f, 1));
    if (ImGui::Button("Close (F1 / START+SELECT)"))
        overlay_set_open(false);
    ImGui::PopStyleColor();
    ImGui::Separator();

    if (g_confirm_quit) {
        ImGui::OpenPopup("Quit the game?");
        g_confirm_quit = false;
    }
    if (ImGui::BeginPopupModal("Quit the game?", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Quit now? The game is not saved (as with Escape).");
        if (ImGui::Button("Quit")) {
            ImGui::CloseCurrentPopup();
            if (g_dirty)
                settings_save();
            g_dirty = false;
            if (g_host.quit)
                g_host.quit();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    /* The pages down the left. */
    const char *const *pages = g_tab == 0 ? k_pages0 : k_pages1;
    int count = g_tab == 0 ? (int)(sizeof k_pages0 / sizeof *k_pages0) : (int)(sizeof k_pages1 / sizeof *k_pages1);
    int &page = g_page[g_tab];
    float side = ImGui::GetFontSize() * 9.0f;
    ImGui::BeginChild("pages", ImVec2(side, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    for (int i = 0; i < count; i++) {
        bool sel = page == i;
        if (!sel)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        if (ImGui::Button(pages[i], ImVec2(-1, 0)))
            page = i;
        if (!sel)
            ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float hgt = ImGui::GetContentRegionAvail().y;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y), ImVec2(p.x, p.y + hgt),
                                            ImGui::GetColorU32(ImGuiCol_Separator), 2.0f);
        ImGui::Dummy(ImVec2(st.ItemSpacing.x, 0));
        ImGui::SameLine();
    }
    ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    if (g_tab == 0) {
        switch (page) {
        case 0: page_general(); break;
        case 1: page_graphics(); break;
        case 2: page_effects(); break;
        case 3: page_audio(); break;
        case 4: page_controls(); break;
        case 5: page_folders(); break;
        case 6: page_network(); break;
        }
    } else {
        page_features();
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace

extern "C" {

bool overlay_available(void) { return true; }

bool overlay_init(SDL_Window *window, SDL_Renderer *renderer, const OverlayHost *host)
{
    g_window = window;
    g_renderer = renderer;
    if (host)
        g_host = *host;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = NULL; /* no imgui.ini: the overlay's settings are in settings.ini */
    io.LogFilename = NULL;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    apply_style();
    load_font();
    if (!ImGui_ImplSDL3_InitForSDLRenderer(window, renderer) || !ImGui_ImplSDLRenderer3_Init(renderer)) {
        SDL_Log("[overlay] Dear ImGui's SDL3 backends failed to start");
        ImGui::DestroyContext();
        return false;
    }
    load_button_icons();
    g_pick_lock = SDL_CreateMutex();
    g_ready = true;
    SDL_Log("[overlay] settings menu ready (Dear ImGui %s): F1 or the gamepad's START + SELECT opens it", IMGUI_VERSION);
    return true;
}

void overlay_shutdown(void)
{
    if (!g_ready)
        return;
    if (g_dirty)
        settings_save();
    g_dirty = false;
    if (g_controls_dirty)
        psp_controls_save();
    g_controls_dirty = false;
    free_button_icons();
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    g_ready = false;
}

bool overlay_is_open(void) { return g_open; }

void overlay_begin_rebind(int id, int slot, bool pad)
{
    if (!g_controls_dirty)
        g_edit = *psp_controls();
    start_capture(id, slot, pad);
}

bool overlay_open_page(const char *name)
{
    static const struct { const char *name; int tab, page; } k[] = {
        {"general", 0, 0}, {"graphics", 0, 1}, {"effects", 0, 2}, {"audio", 0, 3}, {"controls", 0, 4},
        {"folders", 0, 5}, {"network", 0, 6},
        {"features", 1, 0},
    };
    for (const auto &e : k)
        if (!SDL_strcasecmp(name, e.name)) {
            g_tab = e.tab;
            g_page[e.tab] = e.page;
            overlay_set_open(true);
            return g_open;
        }
    return false;
}

void overlay_set_open(bool open)
{
    if (!g_ready || open == g_open)
        return;
    g_open = open;
    SDL_Log("[overlay] settings menu %s", open ? "opened" : "closed");
    if (!open)
        g_cap = false;
    if (!open && g_dirty) {
        settings_save();
        g_dirty = false;
    }
    if (!open && g_controls_dirty) {
        psp_controls_save();
        g_controls_dirty = false;
    }
}

bool overlay_event(const SDL_Event *ev)
{
    if (!g_ready)
        return false;
    /* F11: fullscreen, open or not. */
    if (ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && ev->key.key == SDLK_F11) {
        g_settings.fullscreen = !g_settings.fullscreen;
        if (g_host.apply_display)
            g_host.apply_display();
        if (!g_open)
            settings_save();
        else
            g_dirty = true;
        return true;
    }
    /* F1 here; the gamepad's START + SELECT in psp_platform_pump (input.c). */
    if (ev->type == SDL_EVENT_KEY_DOWN && !ev->key.repeat && ev->key.key == SDLK_F1) {
        overlay_set_open(!g_open);
        return true;
    }
    if (ev->type == SDL_EVENT_KEY_UP && (ev->key.key == SDLK_F1 || ev->key.key == SDLK_F11))
        return true;
    if (!g_open)
        return false;
    if (capture_event(ev))
        return true;
    /* Escape closes the menu (outside a popup) instead of quitting the game. */
    if (ev->type == SDL_EVENT_KEY_DOWN && ev->key.key == SDLK_ESCAPE && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
        overlay_set_open(false);
        return true;
    }
    ImGui_ImplSDL3_ProcessEvent(ev);
    /* The window's own events (close, focus, resize) still go to the platform. */
    switch (ev->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_REMOVED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        return false;
    default:
        return true;
    }
}

void overlay_render(unsigned game_frames)
{
    if (!g_ready)
        return;
    Uint64 now = SDL_GetTicksNS();
    if (!g_fps_t0) {
        g_fps_t0 = now;
        g_fps_f0 = game_frames;
    } else if (now - g_fps_t0 >= 500000000ull) {
        g_fps = (float)(game_frames - g_fps_f0) * 1e9f / (float)(now - g_fps_t0);
        g_fps_t0 = now;
        g_fps_f0 = game_frames;
    }
    if (!g_open && !g_settings.show_fps)
        return;

    /* Size the menu to the window: 18 px text at 720 lines, times the menu size. */
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g_window, &w, &h);
    ImGuiStyle &st = ImGui::GetStyle();
    float scale = (h > 0 ? h / 720.0f : 1.0f) * g_settings.menu_size / 100.0f;
    st.FontScaleMain = scale < 0.6f ? 0.6f : scale;

    /* With the menu closed (only the frame rate drawn) the game owns the mouse pointer:
     * Dear ImGui's SDL backend would show it again every frame, undoing the port's
     * hiding (sdl_platform.c, docs/mod-features/mouse-menus.md). */
    if (g_open)
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    else
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    if (g_open)
        draw_menu();
    else
        ImGui::GetIO().ClearInputKeys(); /* nothing held while the game has the keys */
    if (g_settings.show_fps)
        draw_fps();
    ImGui::Render();

    /* ImGui draws in window pixels: lift the PSP-sized logical presentation for it. */
    int lw = 0, lh = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    SDL_GetRenderLogicalPresentation(g_renderer, &lw, &lh, &mode);
    SDL_SetRenderLogicalPresentation(g_renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    float sx = 1, sy = 1;
    SDL_GetRenderScale(g_renderer, &sx, &sy);
    ImGuiIO &io = ImGui::GetIO();
    SDL_SetRenderScale(g_renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), g_renderer);
    SDL_SetRenderScale(g_renderer, sx, sy);
    SDL_SetRenderLogicalPresentation(g_renderer, lw, lh, mode);
}

} // extern "C"
