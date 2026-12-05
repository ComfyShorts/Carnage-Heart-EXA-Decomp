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

extern "C" {
#include "controls.h"
#include "portable.h"
#include "settings.h"
const struct Controls *psp_controls(void);
const char *psp_controls_status(void);
}

namespace {

SDL_Window *g_window;
SDL_Renderer *g_renderer;
OverlayHost g_host;
bool g_ready, g_open, g_dirty;
int g_tab, g_page[2];
bool g_confirm_quit;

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
const char *const k_pages0[] = {"General", "Graphics", "Controls", "Folders"};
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
    ImGui::Spacing();
    ImGui::TextWrapped("Open and close this menu with F1, or START + SELECT together on the gamepad. Escape also closes "
                       "it. The game keeps running behind it but doesn't see your buttons.");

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
    help_marker("A small counter in the top-left corner: the frames a second the game shows.");

    ImGui::TableNextColumn();
    ImGui::SeparatorText("Renderer");
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g_window, &w, &h);
    ImGui::Text("Window: %d x %d", w, h);
    ImGui::Text("Game picture: 480 x 272 (the PSP's)");
    ImGui::Text("In use: %s, %d drawing thread%s", g_host.renderer ? g_host.renderer : "?", g_host.raster_threads,
                g_host.raster_threads == 1 ? "" : "s");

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
    ImGui::EndTable();
}

void pad_name(PadSource s, bool stick, char *buf, size_t size)
{
    const char *n = s.kind == PAD_BUTTON ? SDL_GetGamepadStringForButton((SDL_GamepadButton)s.code)
                    : s.kind != PAD_NONE ? SDL_GetGamepadStringForAxis((SDL_GamepadAxis)s.code)
                                         : NULL;
    snprintf(buf, size, "%s%s", n ? n : "",
             s.kind == PAD_AXIS_NEG ? "-" : s.kind == PAD_AXIS_POS && stick ? "+" : "");
}

void page_controls(void)
{
    const Controls *c = psp_controls();
    ImGui::SeparatorText("The game's buttons");
    ImGui::TextWrapped("From %s. To change them, edit controls.ini (docs/mod-features/controls-and-rebinding.md) "
                       "and restart. Changing them here is planned for a later version.",
                       psp_controls_status());
    if (ImGui::BeginTable("controls", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                             ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("PSP", 0, 1.0f);
        ImGui::TableSetupColumn("Keyboard", 0, 2.0f);
        ImGui::TableSetupColumn("Gamepad", 0, 2.0f);
        ImGui::TableHeadersRow();
        for (int id = 0; id < CTL_COUNT; id++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(controls_name((ControlId)id));
            char keys[160] = "", pads[160] = "";
            for (int k = 0; k < CTL_MAX_BINDS; k++) {
                if (c->keys[id][k]) {
                    size_t n = strlen(keys);
                    snprintf(keys + n, sizeof keys - n, "%s%s", n ? ", " : "",
                             SDL_GetScancodeName((SDL_Scancode)c->keys[id][k]));
                }
                if (c->pad[id][k].kind != PAD_NONE) {
                    char one[48];
                    pad_name(c->pad[id][k], id >= CTL_STICK_UP, one, sizeof one);
                    size_t n = strlen(pads);
                    snprintf(pads + n, sizeof pads - n, "%s%s", n ? ", " : "", one);
                }
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(keys[0] ? keys : "-");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(pads[0] ? pads : "-");
        }
        ImGui::EndTable();
    }
    ImGui::Text("The stick also moves the D-pad: %s. Deadzone: %d%%.", c->stick_moves_dpad ? "yes" : "no",
                c->deadzone);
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
    ImGui::TextWrapped("The port is portable: a folder inside chexa-pc's folder is kept as a relative path "
                       "(\"disc\"), one elsewhere on the same drive without its drive letter (\"\\psp\\chexa\"), "
                       "so it still works from a USB drive that gets another letter.");
    ImGui::Spacing();
    folder_row("Game files (the folder holding PSP_GAME)", g_settings.disc, g_host.disc_dir, false,
               "Your extracted disc. When this is empty: a folder named disc beside chexa-pc.exe if it holds "
               "PSP_GAME, else C:\\psp\\chexa (run.bat).");
    folder_row("Saves", g_settings.saves, g_host.saves_dir, false,
               "Where the game's save files go. Default: data\\saves beside chexa-pc.exe. Moving it doesn't "
               "copy your old saves: copy them yourself.");
    folder_row("Decrypted EBOOT.elf (the menus' text)", g_settings.elf, g_host.elf_path, true,
               "Default: EBOOT.elf beside chexa-pc.exe, else in the game files folder.");
}

/* ---- port features ---- */

void page_features(void)
{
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
    if (ImGui::Checkbox("Button hints for a manual OKE in battle", &g_settings.battle_hints))
        changed();
    next_start_note();
    help_marker("Same as --battle-hints.");
}

void draw_fps(void)
{
    ImGui::SetNextWindowPos(ImVec2(8, 8));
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
        case 2: page_controls(); break;
        case 3: page_folders(); break;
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
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    g_ready = false;
}

bool overlay_is_open(void) { return g_open; }

bool overlay_open_page(const char *name)
{
    static const struct { const char *name; int tab, page; } k[] = {
        {"general", 0, 0}, {"graphics", 0, 1}, {"controls", 0, 2}, {"folders", 0, 3}, {"features", 1, 0},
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
    if (!open && g_dirty) {
        settings_save();
        g_dirty = false;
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
