/* See key_prompt.h. The port's own (no game function behind it). */
#include "key_prompt.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "controls.h"
#include "font.h"
#include "key_guide.h"
#include "psp_shim.h"
#include "ui.h"

int g_key_prompts = KEY_PROMPTS_MOUSE;

bool key_prompt_pc(void) { return g_key_prompts != KEY_PROMPTS_PSP; }

/* Shift-JIS arrows, which the game's font has (its own text uses them). */
#define SJ_UP "\x81\xaa"
#define SJ_DOWN "\x81\xab"
#define SJ_LEFT "\x81\xa9"
#define SJ_RIGHT "\x81\xa8"

static bool is_arrow(int sc)
{
    return sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT;
}

/* A short name for a key, in the game font's characters. */
static void scancode_label(int sc, char *buf, size_t size)
{
    const char *s = NULL;
    switch (sc) {
    case SDL_SCANCODE_UP: s = SJ_UP; break;
    case SDL_SCANCODE_DOWN: s = SJ_DOWN; break;
    case SDL_SCANCODE_LEFT: s = SJ_LEFT; break;
    case SDL_SCANCODE_RIGHT: s = SJ_RIGHT; break;
    case SDL_SCANCODE_RETURN: s = "Enter"; break;
    case SDL_SCANCODE_KP_ENTER: s = "Num Enter"; break;
    case SDL_SCANCODE_ESCAPE: s = "Esc"; break;
    case SDL_SCANCODE_BACKSPACE: s = "BkSp"; break;
    case SDL_SCANCODE_LSHIFT: s = "Shift"; break;
    case SDL_SCANCODE_RSHIFT: s = "RShift"; break;
    case SDL_SCANCODE_LCTRL: s = "Ctrl"; break;
    case SDL_SCANCODE_RCTRL: s = "RCtrl"; break;
    case SDL_SCANCODE_LALT: s = "Alt"; break;
    case SDL_SCANCODE_RALT: s = "RAlt"; break;
    case SDL_SCANCODE_PAGEUP: s = "PgUp"; break;
    case SDL_SCANCODE_PAGEDOWN: s = "PgDn"; break;
    case SDL_SCANCODE_DELETE: s = "Del"; break;
    case SDL_SCANCODE_INSERT: s = "Ins"; break;
    case SDL_SCANCODE_CAPSLOCK: s = "Caps"; break;
    case SDL_SCANCODE_GRAVE: s = "`"; break;
    default: break;
    }
    if (s) {
        snprintf(buf, size, "%s", s);
        return;
    }
    const char *n = SDL_GetScancodeName((SDL_Scancode)sc);
    if (!n || !*n) {
        snprintf(buf, size, "?");
        return;
    }
    if (!strncmp(n, "Keypad ", 7))
        snprintf(buf, size, "Num %s", n + 7);
    else
        snprintf(buf, size, "%s", n);
    /* only the font's printable ASCII */
    for (char *p = buf; *p; p++)
        if ((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7E)
            *p = '?';
}

static int first_key(ControlId id)
{
    return psp_controls()->keys[id][0];
}

static ControlId control_of(int key)
{
    switch (key) {
    case KEY_CIRCLE: return CTL_CIRCLE;
    case KEY_CROSS: return CTL_CROSS;
    case KEY_TRIANGLE: return CTL_TRIANGLE;
    case KEY_SQUARE: return CTL_SQUARE;
    case KEY_L: return CTL_L;
    case KEY_R: return CTL_R;
    case KEY_UP: return CTL_UP;
    case KEY_DOWN: return CTL_DOWN;
    case KEY_LEFT: return CTL_LEFT;
    case KEY_RIGHT: return CTL_RIGHT;
    case KEY_START: return CTL_START;
    case KEY_SELECT2: return CTL_SELECT;
    default: return CTL_COUNT;
    }
}

/* Four directions as one label: "IJKL" when each is one character (up, left, down,
 * right, as WASD reads), the arrows when they are the arrow keys, else "I/J/K/L". */
static bool four_label(ControlId up, char *buf, size_t size, bool words)
{
    static const int order[4] = {0, 2, 1, 3}; /* up, left, down, right from up, down, left, right */
    int sc[4];
    bool arrows = true, single = true;
    char l[4][24];
    for (int i = 0; i < 4; i++) {
        sc[i] = first_key((ControlId)(up + order[i]));
        if (!sc[i]) {
            buf[0] = 0;
            return false;
        }
        arrows = arrows && is_arrow(sc[i]);
        scancode_label(sc[i], l[i], sizeof l[i]);
        single = single && strlen(l[i]) == 1;
    }
    if (arrows)
        snprintf(buf, size, "%s", words ? "arrow" : SJ_UP SJ_DOWN SJ_LEFT SJ_RIGHT);
    else if (single)
        snprintf(buf, size, "%s%s%s%s", l[0], l[1], l[2], l[3]);
    else
        snprintf(buf, size, "%s/%s/%s/%s", l[0], l[1], l[2], l[3]);
    return true;
}

bool key_prompt_label(int key, char *buf, size_t size)
{
    if (key == KEY_DPAD)
        return four_label(CTL_UP, buf, size, false);
    if (key == KEY_ANALOG)
        return four_label(CTL_STICK_UP, buf, size, false);
    ControlId id = control_of(key);
    int sc = id < CTL_COUNT ? first_key(id) : 0;
    if (!sc) {
        buf[0] = 0;
        return false;
    }
    scancode_label(sc, buf, size);
    return true;
}

int key_prompt_menu(int key)
{
    return key == KEY_CIRCLE ? KEY_CROSS : key == KEY_CROSS ? KEY_CIRCLE : key;
}

/* Whether the ○ / × at `at` in `s` is the battle's (not swapped): held down, or doing
 * something an OKE does, in the same sentence. */
static bool battle_context(const char *s, const char *at)
{
    static const char *const k_after[] = {"fire", "attack", "jump", "execute", "held", "hold"};
    static const char *const k_before[] = {"hold", "Hold", "Keep", "keep", "holding"};
    const char *end = at;
    while (*end && *end != '.' && *end != '!' && end - at < 80)
        end++;
    for (size_t i = 0; i < sizeof k_after / sizeof k_after[0]; i++) {
        const char *f = strstr(at, k_after[i]);
        if (f && f < end)
            return true;
    }
    const char *start = at;
    while (start > s && start[-1] != '.' && start[-1] != '!' && at - start < 40)
        start--;
    for (size_t i = 0; i < sizeof k_before / sizeof k_before[0]; i++) {
        const char *f = strstr(start, k_before[i]);
        if (f && f < at)
            return true;
    }
    return false;
}

int key_prompt_mouse(int key)
{
    switch (key) {
    case KEY_CIRCLE: return PROMPT_MOUSE_LEFT;
    case KEY_CROSS: return PROMPT_MOUSE_RIGHT;
    case KEY_UP: case KEY_DOWN: case KEY_DPAD: return PROMPT_MOUSE_WHEEL;
    default: return PROMPT_MOUSE_NONE;
    }
}

/* ---- drawing ---- */

#define CAP_H 14
#define CAP_PAD 3 /* each side of the label */
#define MOUSE_W 9
#define MOUSE_H 13
#define MOUSE_GAP 2

static TextStyle cap_style(void) { return text_style(0, 6, 10, 11, 0, 0, 0xFFFFFFFFu, 0); }

static int label_width(const char *label)
{
    TextStyle st = cap_style();
    return ui_text_width(label, &st);
}

static int cap_width(int key)
{
    char l[48];
    if (!key_prompt_label(key, l, sizeof l))
        return 0;
    int w = label_width(l) + 2 * CAP_PAD;
    return w < CAP_H ? CAP_H : w;
}

int key_prompt_mouse_width(void) { return MOUSE_GAP + MOUSE_W; }

int key_prompt_width(int key, bool mouse)
{
    int w = cap_width(key);
    if (mouse && key_prompt_mouse(key) != PROMPT_MOUSE_NONE)
        w += w ? key_prompt_mouse_width() : MOUSE_W;
    return w;
}

static uint32_t with_alpha(uint32_t abgr, float alpha)
{
    uint32_t a = (uint32_t)((float)(abgr >> 24) * alpha) & 0xFF;
    return a << 24 | (abgr & 0xFFFFFF);
}

/* A box with its corners cut (one pixel), outline `line` over `fill`. */
static void rounded_box(int x, int y, int w, int h, uint32_t fill, uint32_t line, float alpha)
{
    ui_fill(x + 1, y + 1, w - 2, h - 2, with_alpha(fill, alpha));
    ui_fill(x + 1, y, w - 2, 1, with_alpha(line, alpha));
    ui_fill(x + 1, y + h - 1, w - 2, 1, with_alpha(line, alpha));
    ui_fill(x, y + 1, 1, h - 2, with_alpha(line, alpha));
    ui_fill(x + w - 1, y + 1, 1, h - 2, with_alpha(line, alpha));
}

/* The guide's light text colour (key_guide.c), ABGR, and a dark key face. */
#define FACE 0xE0281C14u
#define LINE 0xFFEFCFAFu
#define SHADOW 0xC0000000u
#define LIT 0xFF30B0FFu /* the pressed mouse button: orange */

static void draw_mouse(int kind, int x, int y, float alpha)
{
    ui_fill(x + 1, y + 1, MOUSE_W, MOUSE_H, with_alpha(SHADOW, alpha));
    rounded_box(x, y, MOUSE_W, MOUSE_H, FACE, LINE, alpha);
    int half = MOUSE_W / 2;
    ui_fill(x + 1, y + 5, MOUSE_W - 2, 1, with_alpha(LINE, alpha)); /* the buttons' bottom */
    ui_fill(x + half, y + 1, 1, 4, with_alpha(LINE, alpha));        /* between the buttons */
    if (kind == PROMPT_MOUSE_LEFT)
        ui_fill(x + 1, y + 1, half - 1, 4, with_alpha(LIT, alpha));
    else if (kind == PROMPT_MOUSE_RIGHT)
        ui_fill(x + half + 1, y + 1, MOUSE_W - half - 2, 4, with_alpha(LIT, alpha));
    else if (kind == PROMPT_MOUSE_WHEEL)
        ui_fill(x + half - 1, y + 1, 3, 5, with_alpha(LIT, alpha));
}

void key_prompt_draw(int key, bool mouse, int x, int y, int h, float alpha)
{
    char l[48];
    int cw = 0;
    if (key_prompt_label(key, l, sizeof l)) {
        cw = cap_width(key);
        int cy = y + (h - CAP_H) / 2;
        ui_fill(x + 1, cy + 1, cw, CAP_H, with_alpha(SHADOW, alpha));
        rounded_box(x, cy, cw, CAP_H, FACE, LINE, alpha);
        TextStyle st = cap_style();
        st.color = LINE;
        int lw = label_width(l);
        ui_text(l, &st, x + (cw - lw) / 2, cy + (CAP_H - st.height) / 2 + 1, alpha);
    }
    int kind = key_prompt_mouse(key);
    if (mouse && kind != PROMPT_MOUSE_NONE)
        draw_mouse(kind, x + (cw ? cw + MOUSE_GAP : 0), y + (h - MOUSE_H) / 2, alpha);
}

bool key_prompt_draw_fit(int key, int x, int y, int w, int h, float alpha)
{
    char l[48];
    if (!key_prompt_label(key, l, sizeof l))
        return false;
    for (;;) {
        int lw = label_width(l);
        size_t n = strlen(l);
        if (lw + 2 * CAP_PAD <= w || n <= 1)
            break;
        /* drop the last character (a Shift-JIS pair whole) */
        size_t cut = 0;
        for (size_t at = 0; at < n;) {
            size_t step = (unsigned char)l[at] >= 0x81 && at + 1 < n ? 2 : 1;
            cut = at;
            at += step;
        }
        l[cut] = 0;
        if (!cut)
            break;
    }
    int cw = label_width(l) + 2 * CAP_PAD;
    if (cw < CAP_H)
        cw = CAP_H;
    if (cw > w)
        cw = w;
    int cx = x + (w - cw) / 2, cy = y + (h - CAP_H) / 2;
    ui_fill(cx + 1, cy + 1, cw, CAP_H, with_alpha(SHADOW, alpha));
    rounded_box(cx, cy, cw, CAP_H, FACE, LINE, alpha);
    TextStyle st = cap_style();
    st.color = LINE;
    ui_text(l, &st, cx + (cw - label_width(l)) / 2, cy + (CAP_H - st.height) / 2 + 1, alpha);
    return true;
}

/* ---- text ---- */

/* Matches `pat` at s: a space in `pat` matches a run of spaces and line breaks, the
 * first letter either case. Returns the length matched (0 for none); gaps[] gets
 * whether each gap held a line break. */
static size_t match(const char *s, const char *pat, bool gaps[8])
{
    const char *p = s;
    int g = 0;
    for (const char *q = pat; *q; q++) {
        if (*q == ' ') {
            if (*p != ' ' && *p != '\n')
                return 0;
            bool nl = false;
            while (*p == ' ' || *p == '\n')
                nl |= *p++ == '\n';
            if (g < 8)
                gaps[g++] = nl;
            continue;
        }
        char c = *p, want = *q;
        if (q == pat && want >= 'a' && want <= 'z' && c == want - 0x20)
            c = want;
        if (c != want)
            return 0;
        p++;
    }
    /* whole words: "buttons" isn't cut, nor is "L button" inside "ALL button" */
    char after = *p;
    size_t pl = strlen(pat);
    bool singular = pl >= 6 && !strcmp(pat + pl - 6, "button");
    if (((after >= 'a' && after <= 'z') || (after >= 'A' && after <= 'Z')) && !(singular && after == 's'))
        return 0;
    return (size_t)(p - s);
}

/* The replacement for `pat`'s match, with its gaps made line breaks where the match's were. */
static void put(char *out, size_t size, size_t *n, const char *rep, const bool gaps[8], int ngaps)
{
    int g = 0;
    bool any = false;
    for (int i = 0; i < ngaps; i++)
        any |= gaps[i];
    int rep_gaps = 0;
    for (const char *r = rep; *r; r++)
        rep_gaps += *r == ' ';
    for (const char *r = rep; *r && *n + 1 < size; r++) {
        char c = *r;
        if (c == ' ') {
            bool nl = rep_gaps == ngaps ? gaps[g] : any && g == 0;
            if (nl)
                c = '\n';
            g++;
        }
        out[(*n)++] = c;
    }
}

static const char *prompt_text(const char *s, bool raw);

const char *key_prompt_text(const char *s) { return prompt_text(s, false); }
const char *key_prompt_text_raw(const char *s) { return prompt_text(s, true); }

static const char *prompt_text(const char *s, bool raw)
{
    if (!s || !key_prompt_pc())
        return s;
    /* the PSP names, as the game's English text has them (longest first). k2 >= 0: a
     * pair ("L and R buttons"); KEY_DPAD: "directional buttons"; word: the noun to use
     * (NULL: the label alone, for a bare symbol) */
    enum { NONE = -1 };
    static const struct {
        const char *pat;
        int k1, k2;
        const char *conj;
        bool plural, noun;
    } k_pats[] = {
        {"directional buttons", KEY_DPAD, NONE, NULL, true, true},
        {"directional button", KEY_DPAD, NONE, NULL, false, true},
        {"up and down buttons", KEY_UP, KEY_DOWN, "and", true, true},
        {"left and right buttons", KEY_LEFT, KEY_RIGHT, "and", true, true},
        {"right and left buttons", KEY_RIGHT, KEY_LEFT, "and", true, true},
        {"left or right button", KEY_LEFT, KEY_RIGHT, "or", false, true},
        {"right or left button", KEY_RIGHT, KEY_LEFT, "or", false, true},
        {"L and R buttons", KEY_L, KEY_R, "and", true, true},
        {"L or R button", KEY_L, KEY_R, "or", false, true},
        {"\x81\x9b button", KEY_CIRCLE, NONE, NULL, false, true},
        {"\x81\x7e button", KEY_CROSS, NONE, NULL, false, true},
        {"\x81\xa2 button", KEY_TRIANGLE, NONE, NULL, false, true},
        {"\x83\xa2 button", KEY_TRIANGLE, NONE, NULL, false, true}, /* a Greek delta in one lesson */
        {"\x81\xa0 button", KEY_SQUARE, NONE, NULL, false, true},
        {"START button", KEY_START, NONE, NULL, false, true},
        {"SELECT button", KEY_SELECT2, NONE, NULL, false, true},
        {"L button", KEY_L, NONE, NULL, false, true},
        {"R button", KEY_R, NONE, NULL, false, true},
        {"up button", KEY_UP, NONE, NULL, false, true},
        {"down button", KEY_DOWN, NONE, NULL, false, true},
        {"left button", KEY_LEFT, NONE, NULL, false, true},
        {"right button", KEY_RIGHT, NONE, NULL, false, true},
        /* bare symbols ("Press \x81\x9b to fire"); \x81\x7e only before " to", since it is also
         * the multiply sign */
        {"analog stick", KEY_ANALOG, NONE, "analog stick", false, false},
        {"\x81\x9b", KEY_CIRCLE, NONE, NULL, false, false},
        {"\x81\xa2", KEY_TRIANGLE, NONE, NULL, false, false},
        {"\x81\xa0", KEY_SQUARE, NONE, NULL, false, false},
        {"\x81\x7e to ", KEY_CROSS, NONE, "to ", false, false},
    };
    static char out[1024];
    size_t n = 0;
    bool changed = false;
    for (const char *p = s; *p && n + 1 < sizeof out;) {
        /* a word or symbol starts here (not inside a word; Shift-JIS pairs kept whole) */
        bool start = p == s || !((p[-1] >= 'A' && p[-1] <= 'Z') || (p[-1] >= 'a' && p[-1] <= 'z'));
        bool done = false;
        for (size_t i = 0; start && i < sizeof k_pats / sizeof k_pats[0] && !done; i++) {
            bool gaps[8] = {false};
            size_t len = match(p, k_pats[i].pat, gaps);
            if (!len)
                continue;
            int ngaps = 0;
            for (const char *q = k_pats[i].pat; *q; q++)
                ngaps += *q == ' ';
            char rep[128], a[48], b[48];
            bool plural = k_pats[i].plural || (k_pats[i].noun && p[len] == 's');
            bool ok;
            if (k_pats[i].k1 == KEY_DPAD) {
                ok = four_label(CTL_UP, a, sizeof a, true);
                snprintf(rep, sizeof rep, "%s %s", a, plural ? "keys" : "key");
            } else if (k_pats[i].k2 != NONE) {
                ok = key_prompt_label(k_pats[i].k1, a, sizeof a) && key_prompt_label(k_pats[i].k2, b, sizeof b);
                snprintf(rep, sizeof rep, "%s %s %s %s", a, k_pats[i].conj, b, plural ? "keys" : "key");
            } else {
                int k = k_pats[i].k1;
                if (!raw && (k == KEY_CIRCLE || k == KEY_CROSS) && !battle_context(s, p))
                    k = key_prompt_menu(k);
                ok = key_prompt_label(k, a, sizeof a);
                if (k_pats[i].noun)
                    snprintf(rep, sizeof rep, "%s %s", a, plural ? "keys" : "key");
                else if (k_pats[i].k1 == KEY_ANALOG) /* "analog stick (IJKL)": the words stay as written */
                    snprintf(rep, sizeof rep, "%.*s (%s)", (int)len, p, a);
                else
                    snprintf(rep, sizeof rep, "%s%s%s", a, k_pats[i].conj ? " " : "",
                             k_pats[i].conj ? k_pats[i].conj : "");
            }
            if (!ok)
                continue;
            if (k_pats[i].noun && !k_pats[i].plural && p[len] == 's')
                len++;
            if (k_pats[i].k1 == KEY_ANALOG) {
                for (const char *r = rep; *r && n + 1 < sizeof out; r++)
                    out[n++] = *r;
            } else {
                put(out, sizeof out, &n, rep, gaps, ngaps);
            }
            p += len;
            changed = done = true;
        }
        if (done)
            continue;
        if ((unsigned char)*p >= 0x81 && p[1] && n + 2 < sizeof out) /* a double-byte character */
            out[n++] = *p++;
        out[n++] = *p++;
    }
    out[n] = 0;
    return changed ? out : s;
}
