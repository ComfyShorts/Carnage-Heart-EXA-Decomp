/* PSP shim: controller input. The keyboard and any plugged-in gamepads stand in for
 * the PSP's buttons and analog stick (controls.c holds the bindings, read from the
 * user's controls.ini when there is one; docs/controls.md), and a script
 * (psp_ctrl_script_press) can press buttons on given displayed frames, for unattended
 * runs.
 *
 * The main thread's event pump keeps the keyboard and gamepad state; the game thread
 * reads it through sceCtrlPeekBufferPositive. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "controls.h"
#include "psp_imports.h"
#include "psp_shim.h"

static Controls g_controls;
static bool g_controls_ready;
static char g_config_status[256];

/* Each source's CtlState packed into one word: buttons (16 bits), lx, ly. */
static SDL_AtomicInt g_key_state, g_pad_state;

static int pack(CtlState s) { return (int)((s.buttons & 0xFFFFu) | (uint32_t)s.lx << 16 | (uint32_t)s.ly << 24); }

static CtlState unpack(int v)
{
    uint32_t u = (uint32_t)v;
    return (CtlState){u & 0xFFFFu, (uint8_t)(u >> 16), (uint8_t)(u >> 24)};
}

/* ---- the bindings ---- */

static void controls_ready(void)
{
    if (g_controls_ready)
        return;
    g_controls_ready = true;
    controls_defaults(&g_controls);
    SDL_SetAtomicInt(&g_key_state, pack((CtlState){0, 0x80, 0x80}));
    SDL_SetAtomicInt(&g_pad_state, pack((CtlState){0, 0x80, 0x80}));
    const char *path = controls_config_path();
    if (!path) {
        snprintf(g_config_status, sizeof g_config_status, "defaults (no config folder found)");
        return;
    }
    size_t size = 0;
    char *text = SDL_LoadFile(path, &size);
    if (!text) {
        snprintf(g_config_status, sizeof g_config_status, "defaults (%s not found)", path);
        return;
    }
    char err[200];
    int bad = controls_parse(&g_controls, text, err, sizeof err);
    SDL_free(text);
    if (bad)
        snprintf(g_config_status, sizeof g_config_status, "%s, %d line(s) ignored, first: %s", path, bad, err);
    else
        snprintf(g_config_status, sizeof g_config_status, "%s", path);
}

const Controls *psp_controls(void)
{
    controls_ready();
    return &g_controls;
}

static void keys_changed(void);

/* The settings menu's Controls page: new bindings, live (main thread, as the event
 * pump that reads them). */
void psp_controls_replace(const Controls *c)
{
    controls_ready();
    g_controls = *c;
    keys_changed();
}

/* Writes the bindings in use to controls.ini (making its folder). */
bool psp_controls_save(void)
{
    controls_ready();
    const char *path = controls_config_path();
    if (!path)
        return false;
    char dir[1024];
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/'), *bslash = strrchr(dir, '\\');
    if (bslash && (!slash || bslash > slash))
        slash = bslash;
    if (slash) {
        *slash = 0;
        SDL_CreateDirectory(dir);
    }
    static char buf[8192];
    size_t n = controls_write(&g_controls, buf, sizeof buf);
    if (n >= sizeof buf || !SDL_SaveFile(path, buf, n)) {
        SDL_Log("[input] can't write %s: %s", path, SDL_GetError());
        return false;
    }
    snprintf(g_config_status, sizeof g_config_status, "%s", path);
    SDL_Log("[input] controls saved to %s", path);
    return true;
}

const char *psp_controls_status(void)
{
    controls_ready();
    return g_config_status;
}

void psp_controls_log(void)
{
    controls_ready();
    const Controls *c = &g_controls;
    char k[CTL_COUNT][48];
    for (int i = 0; i < CTL_COUNT; i++) {
        snprintf(k[i], sizeof k[i], "%s", c->keys[i][0] ? SDL_GetScancodeName((SDL_Scancode)c->keys[i][0]) : "-");
    }
    SDL_Log("[input] controls (%s):", g_config_status);
    SDL_Log("[input]   keyboard: D-pad %s/%s/%s/%s, circle %s, cross %s, triangle %s, square %s, L %s, R %s, "
            "START %s, SELECT %s, stick %s/%s/%s/%s; Escape quits",
            k[CTL_UP], k[CTL_DOWN], k[CTL_LEFT], k[CTL_RIGHT], k[CTL_CIRCLE], k[CTL_CROSS], k[CTL_TRIANGLE],
            k[CTL_SQUARE], k[CTL_L], k[CTL_R], k[CTL_START], k[CTL_SELECT], k[CTL_STICK_UP], k[CTL_STICK_DOWN],
            k[CTL_STICK_LEFT], k[CTL_STICK_RIGHT]);
    char p[CTL_COUNT][48];
    for (int i = 0; i < CTL_COUNT; i++) {
        PadSource s = c->pad[i][0];
        const char *n = s.kind == PAD_BUTTON ? SDL_GetGamepadStringForButton((SDL_GamepadButton)s.code)
                        : s.kind != PAD_NONE ? SDL_GetGamepadStringForAxis((SDL_GamepadAxis)s.code)
                                             : NULL;
        snprintf(p[i], sizeof p[i], "%s%s", n ? n : "-",
                 s.kind == PAD_AXIS_NEG ? "-" : s.kind == PAD_AXIS_POS && i >= CTL_STICK_UP ? "+" : "");
    }
    SDL_Log("[input]   gamepad: D-pad %s/%s/%s/%s, circle %s, cross %s, triangle %s, square %s, L %s, R %s, "
            "START %s, SELECT %s, stick %s/%s/%s/%s%s (CarnageHeartEXA-PC --controls lists every input)",
            p[CTL_UP], p[CTL_DOWN], p[CTL_LEFT], p[CTL_RIGHT], p[CTL_CIRCLE], p[CTL_CROSS], p[CTL_TRIANGLE],
            p[CTL_SQUARE], p[CTL_L], p[CTL_R], p[CTL_START], p[CTL_SELECT], p[CTL_STICK_UP], p[CTL_STICK_DOWN],
            p[CTL_STICK_LEFT], p[CTL_STICK_RIGHT], c->stick_moves_dpad ? ", the stick also moves the D-pad" : "");
}

/* ---- keyboard ---- */

static bool g_down[CTL_SCANCODES];

static void keys_changed(void)
{
    SDL_SetAtomicInt(&g_key_state, pack(controls_from_keys(&g_controls, g_down)));
}

void psp_ctrl_key_event(int scancode, bool down)
{
    controls_ready();
    if (scancode <= 0 || scancode >= CTL_SCANCODES)
        return;
    g_down[scancode] = down;
    keys_changed();
}

void psp_ctrl_release_all(void)
{
    memset(g_down, 0, sizeof g_down);
    keys_changed();
}

/* ---- gamepads ---- */

#define MAX_PADS 8
static SDL_Gamepad *g_pads[MAX_PADS];

void psp_ctrl_pad_added(uint32_t id)
{
    controls_ready();
    for (int i = 0; i < MAX_PADS; i++)
        if (g_pads[i] && SDL_GetGamepadID(g_pads[i]) == id)
            return;
    for (int i = 0; i < MAX_PADS; i++)
        if (!g_pads[i]) {
            g_pads[i] = SDL_OpenGamepad(id);
            if (g_pads[i])
                SDL_Log("[input] gamepad connected: %s", SDL_GetGamepadName(g_pads[i]));
            else
                SDL_Log("[input] can't open gamepad %u: %s", (unsigned)id, SDL_GetError());
            return;
        }
}

void psp_ctrl_pad_removed(uint32_t id)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (g_pads[i] && SDL_GetGamepadID(g_pads[i]) == id) {
            SDL_Log("[input] gamepad disconnected: %s", SDL_GetGamepadName(g_pads[i]));
            SDL_CloseGamepad(g_pads[i]);
            g_pads[i] = NULL;
        }
}

int psp_ctrl_pad_count(void)
{
    int n = 0;
    for (int i = 0; i < MAX_PADS; i++)
        n += g_pads[i] != NULL;
    return n;
}

static bool g_blocked;

/* The settings overlay is open: the pads read as untouched (the keys don't reach
 * psp_ctrl_key_event then). */
void psp_ctrl_set_blocked(bool blocked) { g_blocked = blocked; }

static MenuCombo g_combo;
static bool g_combo_fired;

/* START + SELECT on a gamepad was pressed since the last call (controls_menu_combo). */
bool psp_ctrl_take_menu_combo(void)
{
    bool f = g_combo_fired;
    g_combo_fired = false;
    return f;
}

/* Once per pump: every connected pad's buttons and stick, merged. The pads are read
 * even while blocked, so START + SELECT can close the settings menu. */
void psp_ctrl_pads_poll(void)
{
    controls_ready();
    CtlState all = {0, 0x80, 0x80};
    for (int i = 0; i < MAX_PADS; i++) {
        if (!g_pads[i])
            continue;
        bool buttons[CTL_PAD_BUTTONS] = {false};
        int16_t axes[CTL_PAD_AXES] = {0};
        for (int b = 0; b < CTL_PAD_BUTTONS && b < SDL_GAMEPAD_BUTTON_COUNT; b++)
            buttons[b] = SDL_GetGamepadButton(g_pads[i], (SDL_GamepadButton)b);
        for (int a = 0; a < CTL_PAD_AXES && a < SDL_GAMEPAD_AXIS_COUNT; a++)
            axes[a] = SDL_GetGamepadAxis(g_pads[i], (SDL_GamepadAxis)a);
        all = controls_merge(all, controls_from_gamepad(&g_controls, buttons, axes));
    }
    bool fired = false;
    all.buttons = controls_menu_combo(&g_combo, all.buttons, SDL_GetTicks(), &fired);
    if (fired) {
        g_combo_fired = true;
        SDL_Log("[input] START + SELECT: the settings menu");
    }
    if (g_blocked || fired)
        all = (CtlState){0, 0x80, 0x80};
    SDL_SetAtomicInt(&g_pad_state, pack(all));
}

void psp_ctrl_pads_close(void)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (g_pads[i]) {
            SDL_CloseGamepad(g_pads[i]);
            g_pads[i] = NULL;
        }
}

/* ---- the help text: which buttons this screen uses ---- */

static SDL_Mutex *g_help_lock;
static char g_help[512];
static uint32_t g_help_frame;
static SDL_AtomicInt g_help_changed;

/* From the game thread (ui_help_draw), every frame a help window is drawn. */
void psp_help_text(const char *text)
{
    if (!g_help_lock)
        return;
    SDL_LockMutex(g_help_lock);
    if (strncmp(g_help, text ? text : "", sizeof g_help - 1)) {
        snprintf(g_help, sizeof g_help, "%s", text ? text : "");
        SDL_SetAtomicInt(&g_help_changed, 1);
    }
    g_help_frame = psp_display_frame_count();
    SDL_UnlockMutex(g_help_lock);
}

void psp_help_init(void)
{
    if (!g_help_lock)
        g_help_lock = SDL_CreateMutex();
}

/* On the main thread: the hint for the help text shown now, or "" (none named, or no
 * help window drawn for 10 frames). True when it changed since the last call. */
bool psp_help_hint(char *buf, size_t size)
{
    static char last[256];
    static bool stale;
    if (!g_help_lock)
        return false;
    char text[512];
    SDL_LockMutex(g_help_lock);
    bool changed = SDL_SetAtomicInt(&g_help_changed, 0) != 0;
    bool old = psp_display_frame_count() > g_help_frame + 10;
    snprintf(text, sizeof text, "%s", old ? "" : g_help);
    SDL_UnlockMutex(g_help_lock);
    if (old != stale) {
        stale = old;
        changed = true;
    }
    if (!changed)
        return false;
    char hint[256];
    controls_help_hint(psp_controls(), controls_help_buttons(text), psp_ctrl_pad_count() > 0, hint, sizeof hint);
    if (!strcmp(hint, last))
        return false;
    snprintf(last, sizeof last, "%s", hint);
    snprintf(buf, size, "%s", hint);
    return true;
}

/* ---- scripted presses ---- */

#define MAX_SCRIPT 256 /* --press entries (typing a name on the keyboard takes many) */
static struct { uint32_t frame, frames, buttons; } g_script[MAX_SCRIPT];
static int g_script_count;

/* Hold `buttons` for a few frames starting with displayed frame `frame`. */
void psp_ctrl_script_press(uint32_t frame, uint32_t buttons)
{
    psp_ctrl_script_hold(frame, 4, buttons);
}

/* --hold: the same for `frames` frames (square held for Pull / Drag). */
void psp_ctrl_script_hold(uint32_t frame, uint32_t frames, uint32_t buttons)
{
    if (g_script_count < MAX_SCRIPT)
        g_script[g_script_count++] = (typeof(g_script[0])){frame, frames, buttons};
}

static uint32_t scripted_buttons(void)
{
    uint32_t now = psp_display_frame_count(), b = 0;
    for (int i = 0; i < g_script_count; i++)
        if (now >= g_script[i].frame && now < g_script[i].frame + g_script[i].frames)
            b |= g_script[i].buttons;
    return b;
}

#define MAX_STICK 16
static struct { uint32_t frame, frames; uint8_t lx, ly; } g_stick[MAX_STICK];
static int g_stick_count;

void psp_ctrl_script_stick(uint32_t frame, uint32_t frames, uint8_t lx, uint8_t ly)
{
    if (g_stick_count < MAX_STICK)
        g_stick[g_stick_count++] = (typeof(g_stick[0])){frame, frames, lx, ly};
}

/* The scripted stick on this frame, if any. */
static bool scripted_stick(uint8_t *lx, uint8_t *ly)
{
    uint32_t now = psp_display_frame_count();
    for (int i = 0; i < g_stick_count; i++)
        if (now >= g_stick[i].frame && now < g_stick[i].frame + g_stick[i].frames) {
            *lx = g_stick[i].lx;
            *ly = g_stick[i].ly;
            return true;
        }
    return false;
}

/* ---- sceCtrl (2 imports) ---- */

static int g_sampling_mode; /* 0 digital, 1 analog */

int32_t sceCtrlSetSamplingMode(int mode)
{
    int32_t r = mode == 0 || mode == 1 ? g_sampling_mode : (int32_t)0x80000107;
    if (mode == 0 || mode == 1)
        g_sampling_mode = mode;
    PSP_TRACE(r, "%d", mode);
    return r;
}

int32_t sceCtrlPeekBufferPositive(SceCtrlData *data, int count)
{
    if (!data || count < 1)
        return (int32_t)0x80000104;
    controls_ready();
    CtlState s = controls_merge(unpack(SDL_GetAtomicInt(&g_key_state)), unpack(SDL_GetAtomicInt(&g_pad_state)));
    for (int i = 0; i < count; i++) {
        memset(&data[i], 0, sizeof data[i]);
        data[i].timestamp = (uint32_t)(SDL_GetTicksNS() / 1000);
        data[i].buttons = s.buttons | scripted_buttons();
        /* The stick in analog mode (the game sets it at start-up), centred otherwise. */
        data[i].lx = g_sampling_mode == 1 ? s.lx : 0x80;
        data[i].ly = g_sampling_mode == 1 ? s.ly : 0x80;
        if (g_sampling_mode == 1)
            scripted_stick(&data[i].lx, &data[i].ly);
    }
    PSP_TRACE(count, "%p, %d", (void *)data, count);
    return count;
}

/* ---- typing (the text keyboard, osk.c) ---- */

static SDL_AtomicInt g_typing, g_multiline;
static SDL_Mutex *g_text_lock;
static char g_text[8192]; /* a pasted note can be long */
static int g_text_len;

void psp_text_input(bool on)
{
    if (SDL_SetAtomicInt(&g_typing, on) != (int)on)
        SDL_Log("[input] typing on the keyboard %s", on ? "on (the text keyboard is open)" : "off");
}

bool psp_text_input_on(void) { return SDL_GetAtomicInt(&g_typing) != 0; }

void psp_text_multiline(bool on) { SDL_SetAtomicInt(&g_multiline, on); }
bool psp_text_multiline_on(void) { return SDL_GetAtomicInt(&g_multiline) != 0; }

/* Main thread (and --type): bytes for the game thread; dropped past the queue's end. */
void psp_text_push(const char *utf8)
{
    if (!utf8)
        return;
    if (!g_text_lock)
        g_text_lock = SDL_CreateMutex();
    SDL_LockMutex(g_text_lock);
    for (; *utf8 && g_text_len < (int)sizeof g_text; utf8++)
        g_text[g_text_len++] = *utf8;
    SDL_UnlockMutex(g_text_lock);
}

int psp_text_take(char *buf, int size)
{
    if (!g_text_lock || size <= 0)
        return 0;
    SDL_LockMutex(g_text_lock);
    int n = g_text_len < size ? g_text_len : size;
    memcpy(buf, g_text, (size_t)n);
    memmove(g_text, g_text + n, (size_t)(g_text_len - n));
    g_text_len -= n;
    SDL_UnlockMutex(g_text_lock);
    return n;
}

/* --type N TEXT: TEXT typed on displayed frame N (for unattended tests). "\b", "\r" and
 * "\e" in TEXT stand for Backspace, Enter and Escape; "\n" for a pasted line break and
 * "\d" for Ctrl+Enter (the multi-line editor's Done, see psp_text_multiline). */
#define MAX_TYPED 16
static struct { uint32_t frame; char text[128]; bool done; } g_typed[MAX_TYPED];
static int g_typed_count;

void psp_ctrl_script_type(uint32_t frame, const char *text)
{
    if (g_typed_count >= MAX_TYPED)
        return;
    char *o = g_typed[g_typed_count].text;
    size_t n = 0, cap = sizeof g_typed[0].text - 1;
    for (const char *s = text; *s && n < cap; s++) {
        if (s[0] == '\\' && (s[1] == 'b' || s[1] == 'r' || s[1] == 'e' || s[1] == 'n' || s[1] == 'd')) {
            o[n++] = s[1] == 'b' ? '\b' : s[1] == 'r' ? '\r' : s[1] == 'n' ? '\n' : s[1] == 'd' ? 0x04 : 0x1B;
            s++;
        } else {
            o[n++] = *s;
        }
    }
    o[n] = 0;
    g_typed[g_typed_count++].frame = frame;
}

/* Once per pump: the --type entries that are due. */
void psp_ctrl_script_type_poll(void)
{
    uint32_t now = psp_display_frame_count();
    for (int i = 0; i < g_typed_count; i++)
        if (!g_typed[i].done && now >= g_typed[i].frame) {
            g_typed[i].done = true;
            psp_text_push(g_typed[i].text);
        }
}

/* ---- the mouse ---- */

static SDL_Mutex *g_mouse_lock;
static PspMouse g_mouse;

static void mouse_lock(void)
{
    if (!g_mouse_lock)
        g_mouse_lock = SDL_CreateMutex();
    SDL_LockMutex(g_mouse_lock);
}

void psp_mouse_move(int x, int y, bool inside)
{
    mouse_lock();
    g_mouse.x = x;
    g_mouse.y = y;
    g_mouse.inside = inside;
    g_mouse.seen = true;
    g_mouse.moves++;
    SDL_UnlockMutex(g_mouse_lock);
}

void psp_mouse_button(int button, bool down)
{
    mouse_lock();
    if (button == 1) {
        g_mouse.left += down && !g_mouse.left_held;
        g_mouse.left_held = down;
    } else if (button == 3) {
        g_mouse.right += down && !g_mouse.right_held;
        g_mouse.right_held = down;
    } else if (button == 2) {
        g_mouse.middle += down && !g_mouse.middle_held;
        g_mouse.middle_held = down;
    }
    SDL_UnlockMutex(g_mouse_lock);
}

void psp_mouse_wheel_x(int notches)
{
    mouse_lock();
    g_mouse.wheel_x += notches;
    SDL_UnlockMutex(g_mouse_lock);
}

void psp_mouse_wheel(int notches)
{
    mouse_lock();
    g_mouse.wheel += notches;
    SDL_UnlockMutex(g_mouse_lock);
}

void psp_mouse_read(PspMouse *out)
{
    mouse_lock();
    *out = g_mouse;
    SDL_UnlockMutex(g_mouse_lock);
}

#define MAX_MOUSE_SCRIPT 64
static struct { uint32_t frame; int kind, x, y, value; bool done; } g_mscript[MAX_MOUSE_SCRIPT];
static int g_mscript_count;

void psp_mouse_script(uint32_t frame, int kind, int x, int y, int value)
{
    if (g_mscript_count < MAX_MOUSE_SCRIPT)
        g_mscript[g_mscript_count++] = (typeof(g_mscript[0])){frame, kind, x, y, value, false};
}

/* Once per pump: a click is a move there, then the button down and (next pump) up. */
void psp_mouse_script_poll(void)
{
    static int release = 0; /* the button a scripted click left down */
    if (release) {
        psp_mouse_button(release, false);
        release = 0;
    }
    uint32_t now = psp_display_frame_count();
    for (int i = 0; i < g_mscript_count; i++) {
        if (g_mscript[i].done || now < g_mscript[i].frame)
            continue;
        g_mscript[i].done = true;
        if (g_mscript[i].kind == MOUSE_SCRIPT_WHEEL) {
            psp_mouse_wheel(g_mscript[i].value);
            continue;
        }
        psp_mouse_move(g_mscript[i].x, g_mscript[i].y, true);
        if (g_mscript[i].kind == MOUSE_SCRIPT_DOWN || g_mscript[i].kind == MOUSE_SCRIPT_UP) /* --drag */
            psp_mouse_button(g_mscript[i].value, g_mscript[i].kind == MOUSE_SCRIPT_DOWN);
        else if (g_mscript[i].kind == MOUSE_SCRIPT_CLICK && !release) {
            psp_mouse_button(g_mscript[i].value, true);
            release = g_mscript[i].value;
        }
    }
}
