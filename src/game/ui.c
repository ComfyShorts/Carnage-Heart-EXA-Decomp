/* See ui.h. */
#include "ui.h"
#include "mouse.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "gu.h"
#include "key_prompt.h"
#include "lesson_guide.h"
#include "pad.h"
#include "scene.h"
#include "sound.h"
#include "psp_imports.h"
#include "psp_shim.h"

/* ---- parts cache (FUN_0888763c, FUN_08887834) ----
 *
 * The names come from the pointer table at 0x08c79468 (splat 0x00475468). Names
 * without a slash live in "parts/bf/". Without the EBOOT only the title's entries
 * are known. */

#define PARTS_NAME_TABLE 0x00475468u

static const struct { int index; const char *name; } k_title_parts[] = {
    {PART_TI_MENL0, "title/ti_menl0"}, {PART_TI_MENB0, "title/ti_menb0"},
    {PART_TI_BACK, "title/ti_back"},   {PART_TI_TITLE, "title/ti_title"},
    {PART_LOGO_A, "title/logo_a"},
};

static Picture *g_parts[PART_COUNT];
static bool g_parts_failed[PART_COUNT];

static const char *part_name(int index)
{
    uint32_t p = gamedata_word(PARTS_NAME_TABLE + 4u * (uint32_t)index, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    const char *name = p ? gamedata_string(p) : NULL;
    if (name && *name)
        return name;
    for (size_t i = 0; i < SDL_arraysize(k_title_parts); i++)
        if (k_title_parts[i].index == index)
            return k_title_parts[i].name;
    return NULL;
}

/* The file of interface picture `index` (FUN_088879ac: a name with no slash is in
 * "parts/bf/"); false without a name. */
static bool part_path(int index, char *path, size_t n)
{
    const char *name = index >= 0 && index < PART_COUNT ? part_name(index) : NULL;
    if (!name)
        return false;
    if (strchr(name, '/'))
        snprintf(path, n, "%s.gim", name);
    else
        snprintf(path, n, "parts/bf/%s.gim", name);
    return true;
}

Picture *ui_part_load(int index)
{
    char path[96];
    return part_path(index, path, sizeof path) ? picture_load(path) : NULL;
}

Picture *ui_part(int index)
{
    if (index < 0 || index >= PART_COUNT || g_parts_failed[index])
        return NULL;
    if (g_parts[index])
        return g_parts[index];
    const char *name = part_name(index);
    if (!name) {
        SDL_Log("[parts] no name for texture 0x%X (EBOOT not loaded?)", index);
        g_parts_failed[index] = true;
        return NULL;
    }
    char path[96];
    part_path(index, path, sizeof path);
    g_parts[index] = picture_load(path);
    if (!g_parts[index])
        g_parts_failed[index] = true;
    return g_parts[index];
}

/* ---- tweens ---- */

void tween_start(Tween *tw, float from, float to, float duration)
{
    *tw = (Tween){from, to, duration, 0.0f, true};
}

float tween_value(const Tween *tw)
{
    if (!tw->active || tw->from == tw->to || tw->t <= 0.0f)
        return tw->active && tw->t > 0.0f ? tw->to : tw->from;
    if (tw->t >= tw->duration)
        return tw->to;
    return (1.0f + expf(-4.0f) - expf(-4.0f * tw->t / tw->duration)) * (tw->to - tw->from) + tw->from;
}

bool tween_done(const Tween *tw)
{
    return !tw->active || tw->t >= tw->duration;
}

void tween_step(Tween *tw, float dt)
{
    if (tw->active && tw->t < tw->duration)
        tw->t += dt;
}

/* ---- drawing ---- */

typedef struct QuadVertex {
    int16_t u, v;
    uint32_t color;
    int16_t x, y, z, pad;
} QuadVertex;

void ui_quad(int x, int y, int w, int h, uint32_t color)
{
    QuadVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
    if (!v)
        return;
    v[0] = (QuadVertex){0, 0, color, (int16_t)x, (int16_t)y, 0, 0};
    v[1] = (QuadVertex){(int16_t)w, 0, color, (int16_t)(x + w), (int16_t)y, 0, 0};
    v[2] = (QuadVertex){0, (int16_t)h, color, (int16_t)x, (int16_t)(y + h), 0, 0};
    v[3] = (QuadVertex){(int16_t)w, (int16_t)h, color, (int16_t)(x + w), (int16_t)(y + h), 0, 0};
    sceGuDrawArray(GU_TRIANGLE_STRIP,
                   GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, NULL, v);
}

static uint32_t alpha_white(float alpha)
{
    int a = (int)(SDL_clamp(alpha, 0.0f, 1.0f) * 255.0f);
    return (uint32_t)a << 24 | 0xFFFFFF;
}

void ui_pic(Picture *p, int x, int y, float alpha, bool additive)
{
    if (p && alpha > 0.0f)
        picture_draw(p, x, y, 0, additive ? BLEND_ADD : BLEND_ALPHA, alpha_white(alpha), 0, 0);
}

void ui_frame(Picture *p, int x, int y, int w, int h, int b, float alpha)
{
    if (alpha > 0.0f)
        ui_frame_color(p, x, y, w, h, b, alpha_white(alpha));
}

void ui_frame_color(Picture *p, int x, int y, int w, int h, int b, uint32_t c)
{
    if (!p || (c >> 24) == 0)
        return;
    int pw = picture_width(p), ph = picture_height(p);
    int sx[3] = {0, b, pw - b}, sw[3] = {b, pw - 2 * b, b};
    int sy[3] = {0, b, ph - b}, sh[3] = {b, ph - 2 * b, b};
    int dx[3] = {x, x + b, x + w - b}, dw[3] = {b, w - 2 * b, b};
    int dy[3] = {y, y + b, y + h - b}, dh[3] = {b, h - 2 * b, b};
    for (int r = 0; r < 3; r++)
        for (int col = 0; col < 3; col++)
            if (dw[col] > 0 && dh[r] > 0)
                picture_draw_ex(p, dx[col], dy[r], 0, dw[col], dh[r], sx[col], sy[r], sw[col], sh[r], BLEND_ALPHA,
                                c, 0, 0, 0, 0);
}

/* CWnd's frame with its own borders (FUN_08ae2b28 / FUN_08ae4e78): left, top,
 * right and bottom kept from the picture's edges, the middle stretched. */
static void frame4_color(Picture *p, int x, int y, int w, int h, int l, int t, int r, int b, uint32_t color);

void ui_frame4(Picture *p, int x, int y, int w, int h, int l, int t, int r, int b)
{
    frame4_color(p, x, y, w, h, l, t, r, b, 0xFFFFFFFF);
}

static void frame4_color(Picture *p, int x, int y, int w, int h, int l, int t, int r, int b, uint32_t color)
{
    if (!p)
        return;
    int pw = picture_width(p), ph = picture_height(p);
    int xs[3] = {x, x + l, x + w - r}, ws[3] = {l, w - l - r, r};
    int ys[3] = {y, y + t, y + h - b}, hs[3] = {t, h - t - b, b};
    int us[3] = {0, l, pw - r}, uw[3] = {l, pw - l - r, r};
    int vs[3] = {0, t, ph - b}, vh[3] = {t, ph - t - b, b};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (ws[i] > 0 && hs[j] > 0)
                picture_draw_ex(p, xs[i], ys[j], 0, ws[i], hs[j], us[i], vs[j], uw[i], vh[j], BLEND_ALPHA,
                                color, 0, 0, 0, 0);
}

typedef struct ColorVertex {
    uint32_t color;
    int16_t x, y, z, pad;
} ColorVertex;

void ui_fill(int x, int y, int w, int h, uint32_t abgr)
{
    ColorVertex *v = sceGuGetMemory(2 * (int)sizeof *v);
    if (!v)
        return;
    abgr = draw_alpha_apply(abgr);
    v[0] = (ColorVertex){abgr, (int16_t)x, (int16_t)y, 0, 0};
    v[1] = (ColorVertex){abgr, (int16_t)(x + w), (int16_t)(y + h), 0, 0};
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
}

void ui_cell_box(int x, int y, int w, int h, bool turned)
{
    float *v = sceGuGetMemory(5 * 3 * (int)sizeof *v);
    if (!v)
        return;
    const int px[5] = {x, x + w - 1, x + w - 1, x, x}, py[5] = {y, y, y + h, y + h - 1, y + 1};
    for (int i = 0; i < 5; i++) {
        v[i * 3] = (float)px[i];
        v[i * 3 + 1] = (float)py[i];
        v[i * 3 + 2] = 0.0f;
    }
    sceGuDisable(GU_TEXTURE_2D);
    if (turned)
        sceGuBlendFunc(1, 10, 10, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuColor(0xFFFFFFFF);
    sceGuDrawArray(GU_LINE_STRIP, GU_VERTEX_32BITF | GU_TRANSFORM_2D, 5, NULL, v);
    if (turned)
        sceGuBlendFunc(0, 2, 3, 0xFFFFFFFF, 0xFFFFFFFF);
    sceGuEnable(GU_TEXTURE_2D);
}

void ui_line_box(int x, int y, int w, int h, uint32_t abgr)
{
    ColorVertex *v = sceGuGetMemory(8 * (int)sizeof *v);
    if (!v)
        return;
    const int16_t px[8] = {(int16_t)x, (int16_t)x, (int16_t)x, (int16_t)(x + w + 1),
                           (int16_t)(x + w), (int16_t)(x + w), (int16_t)(x + w), (int16_t)x};
    const int16_t py[8] = {(int16_t)y, (int16_t)(y + h), (int16_t)(y + h), (int16_t)(y + h),
                           (int16_t)(y + h + 1), (int16_t)y, (int16_t)y, (int16_t)y};
    for (int i = 0; i < 8; i++)
        v[i] = (ColorVertex){abgr, px[i], py[i], 0, 0};
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 8, NULL, v);
    sceGuEnable(GU_TEXTURE_2D);
}

int ui_text(const char *s, const TextStyle *st, int x, int y, float alpha)
{
    if (!s || alpha <= 0.0f)
        return 0;
    TextStyle t = *st;
    uint32_t a = (uint32_t)((float)(t.color >> 24) * SDL_clamp(alpha, 0.0f, 1.0f));
    t.color = (t.color & 0xFFFFFF) | a << 24;
    int w = 0, h = 0;
    text_draw(s, &t, x, y, 0, &w, &h);
    return w;
}

int ui_text_width(const char *s, const TextStyle *st)
{
    int w = 0, h = 0;
    if (s)
        text_measure(s, st, &w, &h);
    return w;
}

uint32_t ui_game_color(int index, int alpha)
{
    uint32_t a = 0x004440D0u + 3u * (uint32_t)index;
    uint8_t b[3];
    for (int i = 0; i < 3; i++)
        b[i] = (uint8_t)(gamedata_word((a + (uint32_t)i) & ~3u, 0) >> (8 * ((a + (uint32_t)i) & 3)));
    return (uint32_t)(alpha & 0xFF) << 24 | (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 | b[0];
}

#define BREATH_BASE 0.7f  /* +8, FUN_0888f454 */
#define BREATH_TIME 0.3f  /* 0x3e99999a */

static void breath_phase(UiBreath *b, int phase, float from, float to)
{
    b->phase = phase;
    b->from = from;
    b->to = to;
    b->t = 0.0f;
    b->time = BREATH_TIME;
}

void ui_breath_start(UiBreath *b)
{
    breath_phase(b, 2, 1.0f - BREATH_BASE, 1.0f);
}

void ui_breath_set(UiBreath *b, bool on)
{
    b->off = !on;
    if (on)
        ui_breath_start(b);
}

/* The current phase's value: the fall eases as (1 + e^-4 - e^(-4 t / T)) (FUN_08b48408
 * is exp), the rise as (sin(pi t / T - pi / 2) + 1) / 2 (FUN_08b47828). */
static float breath_raw(const UiBreath *b)
{
    if (b->from == b->to || b->t <= 0.0f)
        return b->from;
    if (b->t >= b->time)
        return b->to;
    float k = b->phase == 1
                  ? 1.0f + expf(-4.0f) - expf(-4.0f * b->t / b->time)
                  : (sinf(b->t / b->time * (float)M_PI - (float)M_PI / 2.0f) + 1.0f) * 0.5f;
    return b->from + (b->to - b->from) * k;
}

void ui_breath_step(UiBreath *b, float dt)
{
    if (b->phase == 0 || b->t >= b->time)
        return;
    b->t += dt;
    if (breath_raw(b) != b->to)
        return;
    if (b->phase == 1)
        breath_phase(b, 2, 0.0f, 1.0f);
    else
        breath_phase(b, 1, 1.0f, 0.0f);
}

uint32_t ui_breath_bar(const UiBreath *b, uint32_t color)
{
    return (uint32_t)(int)((float)(color >> 24) * ui_breath_value(b)) << 24 | (color & 0xFFFFFFu);
}

uint32_t ui_breath_tint(const UiBreath *b)
{
    float v = ui_breath_value(b);
    /* (v - (+0x160 - (1 - v) / 2)) x 255, +0x160 always 0 (FUN_088b3c6c) */
    uint32_t g = (uint32_t)(int)((v + (1.0f - v) * 0.5f) * 255.0f);
    return 0xFF000000u | g << 16 | g << 8 | g;
}

float ui_breath_value(const UiBreath *b)
{
    /* FUN_0888f870 also gives 1 on a flag of FUN_08bc2d40, an empty function in this
     * build (taken as never set). */
    if (b->off || b->phase == 0 || b->t >= b->time || scene_active())
        return 1.0f;
    float v = breath_raw(b) + BREATH_BASE;
    return v > 1.0f ? 1.0f : v;
}

float ui_breath_at(float t)
{
    UiBreath b;
    if (t < BREATH_TIME) {
        ui_breath_start(&b);
        b.t = t;
    } else {
        float u = fmodf(t - BREATH_TIME, 2.0f * BREATH_TIME);
        if (u < BREATH_TIME)
            breath_phase(&b, 1, 1.0f, 0.0f);
        else
            breath_phase(&b, 2, 0.0f, 1.0f);
        b.t = u < BREATH_TIME ? u : u - BREATH_TIME;
    }
    float v = breath_raw(&b) + BREATH_BASE;
    return v > 1.0f ? 1.0f : v;
}

static uint32_t g_clock_frame = 1;
static float g_clock_dt, g_clock;

void ui_clock_step(float dt)
{
    g_clock_frame++;
    g_clock_dt = dt;
    g_clock += dt;
}

float ui_clock(void)
{
    return g_clock;
}

#define CURSORS 24

const UiBreath *ui_cursor_breath(const void *cursor, bool keys)
{
    static struct {
        const void *key;
        uint32_t frame; /* the last one it was drawn in */
        UiBreath b;
    } all[CURSORS];
    int at = 0;
    for (int i = 0; i < CURSORS; i++) {
        if (all[i].key == cursor) {
            at = i;
            break;
        }
        if (all[i].frame < all[at].frame) /* else the one unused for longest */
            at = i;
    }
    bool shown = all[at].key == cursor && g_clock_frame - all[at].frame <= 1;
    UiBreath *b = &all[at].b;
    if (!shown || b->off == keys)
        ui_breath_set(b, keys);
    else if (all[at].frame != g_clock_frame)
        ui_breath_step(b, g_clock_dt);
    all[at].key = cursor;
    all[at].frame = g_clock_frame;
    return b;
}

void ui_cursor_frame(const void *cursor, bool keys, Picture *p, int x, int y, int w, int h, int border)
{
    ui_frame_color(p, x, y, w, h, border, ui_breath_tint(ui_cursor_breath(cursor, keys)));
}

uint32_t ui_cursor_bar(const void *cursor, bool keys, uint32_t color)
{
    return ui_breath_bar(ui_cursor_breath(cursor, keys), color);
}

/* ---- CTopMenuWnd ---- */

void ui_menu_init(UiMenu *m, int x, int y, int pitch, int text_x, TextStyle style)
{
    memset(m, 0, sizeof *m);
    m->x = x;
    m->y = y;
    m->pitch = pitch;
    m->text_x = text_x;
    m->style = style;
    m->selected_color = 0xFFFFFFFF;
    m->fade.from = 1.0f; /* drawn fully until opened */
    ui_breath_start(&m->breath); /* a button's create (FUN_08896314, FUN_08898b84) */
}

void ui_menu_init_root(UiMenu *m, int x, int y)
{
    ui_menu_init(m, x, y, 0x1B, 0x20, text_style(0, 7, 14, 14, 0, 0, 0xFFFFFFFF, 0));
    m->root = true;
}

UiMenuItem *ui_menu_add(UiMenu *m, const char *text, int id, int help, int button, int cursor)
{
    if (m->count >= UI_MENU_MAX)
        return NULL;
    UiMenuItem *it = &m->item[m->count++];
    *it = (UiMenuItem){text, id, help, button, cursor, false, false, NULL, 0};
    return it;
}

/* The game's opens, both over 1/12 s on the time-value ease while fading 0 -> 1:
 * CTopMenuWnd (FUN_08ad6f98) slides in from half its button picture's width to the
 * left (+0xa4, set in FUN_08ad62b0); CTopMenuWndRoot (FUN_08ad9630) from 0x78 to the
 * left. The port used to slide every menu 32 px over 1/6 s (a guess). */
void ui_menu_keep(UiMenu *m, const UiMenu *old)
{
    if (old->count <= 0)
        return;
    int id = old->item[old->cursor].id;
    for (int i = 0; i < m->count; i++)
        if (m->item[i].id == id)
            m->cursor = i;
    m->fade = old->fade;
    m->slide = old->slide;
    m->active = old->active;
    m->pulse_t = old->pulse_t;
    m->breath = old->breath;
}

void ui_menu_open(UiMenu *m)
{
    float from;
    if (m->root) {
        from = -120.0f;
    } else {
        Picture *button = m->count > 0 ? ui_part(m->item[0].button) : NULL;
        from = button ? -(float)(picture_width(button) / 2) : 0.0f;
    }
    tween_start(&m->fade, 0.0f, 1.0f, UI_OPEN_TIME);
    tween_start(&m->slide, from, 0.0f, UI_OPEN_TIME);
    m->pulse_t = 0.0f;
    ui_breath_set(&m->breath, true);
    m->active = true;
}

void ui_menu_close(UiMenu *m)
{
    tween_start(&m->fade, tween_value(&m->fade), 0.0f, UI_TWEEN_TIME);
    tween_start(&m->slide, tween_value(&m->slide), -32.0f, UI_TWEEN_TIME);
    m->active = false;
}

void ui_menu_update(UiMenu *m, float dt)
{
    tween_step(&m->fade, dt);
    tween_step(&m->slide, dt);
    m->pulse_t += dt;
    /* CBtnWnd's step (the end of FUN_08896aec): off when the window loses the keys, and
     * from the start again when it gets them back. Moving the cursor doesn't restart it:
     * every button has its own, all started together. A root button's only runs
     * (FUN_08898d30). */
    ui_breath_step(&m->breath, dt);
    if (!m->root && m->breath.off == m->active)
        ui_breath_set(&m->breath, m->active);
}

float ui_menu_breath(const UiMenu *m)
{
    return m->root || m->active ? ui_breath_value(&m->breath) : 1.0f;
}

/* FUN_08ad75ec */
bool ui_menu_input(UiMenu *m)
{
    if (!m->active || m->count <= 0)
        return false;
    int old = m->cursor, n = m->count;
    /* The port's mouse: the item under the pointer (mouse.h) */
    int hit;
    if ((mouse_click(m, &hit) || mouse_hover(m, &hit)) && hit < n)
        m->cursor = hit;
    if (pad_repeat(PSP_CTRL_UP)) {
        if (m->cursor > 0)
            m->cursor--;
        else if (pad_trigger(PSP_CTRL_UP))
            m->cursor = n - 1;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (m->cursor < n - 1)
            m->cursor++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            m->cursor = 0;
    }
    if (m->cursor != old) {
        m->pulse_t = 0.0f;
        sound_se(SE_CURSOR, 1.0f); /* CTopMenuWnd's move: sound 9 */
    }
    return m->cursor != old;
}

int ui_menu_id(const UiMenu *m)
{
    return m->count ? m->item[m->cursor].id : -1;
}

/* FUN_08ad77ec draws every button but the cursor's, then that one on top. A CBtnWnd
 * (FUN_08897248) draws its first picture with its text, tinted 0xCFCFCF when
 * disabled; once selected (FUN_088967c4 sets +0x3C) it draws the second picture
 * over the first, both growing over 0.1 s to 1/10 wider (to the right) and 2 pixels taller.
 * The second picture and the text have the breathing (ui_menu_breath) as alpha. */
#define UI_SELECT_TIME 0.1f
#define MENU_BUTTON_H 0x14 /* the part of a CBtnWnd's pictures that is stretched */

/* A CTopMenuWndRoot button (FUN_08898b84; draw FUN_08899078 with FUN_088999e4 and
 * FUN_08899e0c), drawn in list order (FUN_08ad99b8):
 *   unselected: the button picture at (x, y), tinted 0xAFAFAF when disabled, the text
 *     at (+0x20, +4);
 *   selected: g eases 0 -> 2 over 0.1 s; the button's top-left 0x9C x 0x19 is drawn
 *     stretched to (0x9C + g * 156 / 25 * 2) x (0x19 + 2 g) at (x - 2, y - g), the cursor
 *     picture the same way with the breathing (ui_menu_breath) as alpha, then the text 2 px larger
 *     at (+0x22, +3) with that alpha. */
static void root_button(const UiMenu *m, const UiMenuItem *it, int x, int y, bool selected, float alpha)
{
    Picture *button = ui_part(it->button), *sel = ui_part(it->cursor);
    TextStyle st = m->style;
    if (!selected) {
        if (button)
            picture_draw(button, x, y, 0, BLEND_ALPHA,
                         it->disabled ? (uint32_t)(alpha * 255.0f) << 24 | 0xAFAFAF : alpha_white(alpha), 0, 0);
        if (it->disabled)
            st.color = 0xFF808080;
        ui_text(it->text, &st, x + 0x20, y + 4, alpha);
        return;
    }
    float t = m->pulse_t, g = 2.0f;
    if (t < UI_SELECT_TIME)
        g = 2.0f * (1.0f + expf(-4.0f) - expf(-4.0f * t / UI_SELECT_TIME));
    int w = (int)(g * 156.0f / 25.0f * 2.0f) + 0x9C, h = (int)(g * 2.0f) + 0x19;
    float pulse = ui_menu_breath(m);
    if (button)
        picture_draw_ex(button, x - 2, y - (int)g, 0, w, h, 0, 0, 0x9C, 0x19, BLEND_ALPHA, alpha_white(alpha), 0, 0, 0,
                        0);
    if (sel)
        picture_draw_ex(sel, x - 2, y - (int)g, 0, w, h, 0, 0, 0x9C, 0x19, BLEND_ALPHA, alpha_white(alpha * pulse), 0,
                        0, 0, 0);
    st.full_adv += 2;
    st.height += 2;
    st.color = m->selected_color;
    ui_text(it->text, &st, x + 0x22, y + 3, alpha * pulse);
}

int ui_menu_text_y(int text_h, bool selected)
{
    return (0x12 - text_h) / 2 - selected;
}

void ui_menu_draw(const UiMenu *m)
{
    float alpha = tween_value(&m->fade);
    if (alpha <= 0.0f)
        return;
    if (m->root) {
        int x0 = m->x + (int)tween_value(&m->slide);
        sceGuDisable(GU_DITHER);
        for (int i = 0; i < m->count; i++) {
            root_button(m, &m->item[i], x0, m->y + i * m->pitch, i == m->cursor, alpha);
            if (m->active)
                mouse_target(m, i, x0, m->y + i * m->pitch, 0x9C, 0x19);
            if (m->item[i].is_new)
                ui_pic(ui_part(PART_BF_NEW00), x0 + 160 - 28, m->y + i * m->pitch - 4, alpha, false);
            if (m->item[i].guide && lesson_guide_word(m->item[i].guide - 1)) {
                /* FUN_08899078: the guide arrow at (+0xa0 + bob, -0xf), pushed right
                 * as the selected button grows */
                int gx = x0 + 0xa0 + lesson_guide_bob(15.0f, lesson_guide_time());
                if (i == m->cursor) {
                    float t = m->pulse_t, g = 2.0f;
                    if (t < UI_SELECT_TIME)
                        g = 2.0f * (1.0f + expf(-4.0f) - expf(-4.0f * t / UI_SELECT_TIME));
                    gx += (int)(g * 156.0f / 25.0f * 2.0f);
                }
                lesson_guide_arrow(false, gx, m->y + i * m->pitch - 0xF, alpha);
            }
        }
        sceGuEnable(GU_DITHER);
        return;
    }
    int x0 = m->x + (int)tween_value(&m->slide);
    float grow = 1.0f, breath = ui_menu_breath(m);
    if (m->pulse_t < UI_SELECT_TIME)
        grow = 1.0f + expf(-4.0f) - expf(-4.0f * m->pulse_t / UI_SELECT_TIME);
    sceGuDisable(GU_DITHER);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < m->count; i++) {
            if ((i == m->cursor) != (pass == 1))
                continue;
            const UiMenuItem *it = &m->item[i];
            /* The cursor's button stays selected while a popup or window over the menu has
             * the keys: nothing in the game clears it (+0x48, FUN_08ad6718 / FUN_08ad67b4). */
            bool selected = i == m->cursor;
            Picture *button = ui_part(it->button), *sel = ui_part(it->cursor);
            int y = m->y + i * m->pitch;
            int bh = button ? picture_height(button) : m->pitch;
            int bw = button ? picture_width(button) : 128;
            if (m->active) /* the port's mouse */
                mouse_target(m, i, x0, y, bw, bh);
            if (selected && sel) {
                int sw = picture_width(sel);
                int w = sw + (int)(grow * (float)sw / 20.0f * 2.0f), h = MENU_BUTTON_H + (int)(grow * 2.0f);
                if (button) /* under the cursor's picture, stretched the same way */
                    picture_draw_ex(button, x0, y - (int)grow, 0, w, h, 0, 0, sw, MENU_BUTTON_H, BLEND_ALPHA,
                                    alpha_white(alpha), 0, 0, 0, 0);
                picture_draw_ex(sel, x0, y - (int)grow, 0, w, h, 0, 0, sw, MENU_BUTTON_H, BLEND_ALPHA,
                                alpha_white(alpha * breath), 0, 0, 0, 0);
            } else if (button) {
                picture_draw(button, x0, y, 0, BLEND_ALPHA,
                             it->disabled ? (uint32_t)(alpha * 255.0f) << 24 | 0xCFCFCF : alpha_white(alpha), 0, 0);
            }
            /* FUN_08897248: a button that isn't selected (+0x3C clear) draws its text
             * in the game's colour 9 (7F7F7F), disabled or not; the selected one in
             * the style's colour */
            TextStyle st = m->style;
            st.color = selected ? m->selected_color : ui_game_color(9, 0xFF);
            /* The selected button's text is 1 larger and 1 to the right */
            int ty = y + ui_menu_text_y(st.height, false);
            TextStyle ts = st;
            if (selected) {
                ts.full_adv++;
                ts.height++;
            }
            ui_text(it->text, &ts, x0 + m->text_x + selected, y + ui_menu_text_y(st.height, selected),
                    selected ? alpha * breath : alpha);
            if (it->value && m->value_x) {
                TextStyle vs = m->style;
                ui_text(it->value, &vs, x0 + m->value_x, ty, alpha);
            } else if (it->value) {
                int w = ui_text_width(it->value, &st);
                ui_text(it->value, &st, x0 + bw - 10 - w, ty, alpha);
            }
            if (it->is_new)
                ui_pic(ui_part(PART_BF_NEW00), x0 + bw - 28, y - 4, alpha, false);
            if (it->guide && lesson_guide_word(it->guide - 1)) {
                /* FUN_08897248: the guide arrow at (+0x83 + bob, -0x12), pushed right
                 * as the selected button grows */
                int gx = x0 + 0x83 + lesson_guide_bob(15.0f, lesson_guide_time());
                if (selected)
                    gx += (int)(grow * 144.0f / 20.0f * 2.0f);
                lesson_guide_arrow(false, gx, y - 0x12, alpha);
            }
        }
    sceGuEnable(GU_DITHER);
}

/* ---- help window ----
 * FUN_088ffcac makes a full-screen window holding sd_wind0 and the text; its draw
 * (FUN_088ffec0) puts the text at the window's offset (8, 5) less 2. The panel's
 * place at the bottom of the screen is the port's. */

void ui_help_draw(const char *text)
{
    ui_help_draw_kind(text, UI_HELP_NORMAL);
}

/* FUN_088ffe94: the help text's colour from the two words at 0x08bf1028 (0xff3f3f3f
 * grey, 0xff5f5fff red). */
#define HELP_COLORS 0x003ED028u

void ui_help_draw_kind(const char *text, int kind)
{
    psp_help_text(text); /* the PC port lists the keys for the buttons it names */
    ui_frame(ui_part(PART_SD_WIND0), 0, UI_HELP_Y, 480, 272 - UI_HELP_Y, 8, 0.9f);
    if (!text)
        return;
    text = key_prompt_text(text); /* the port's keyboard prompts: "○ button" -> "Z key" */
    uint32_t color = gamedata_word(HELP_COLORS + 4u * (uint32_t)(kind == UI_HELP_ERROR), 0);
    if (!color)
        color = kind == UI_HELP_ERROR ? 0xFF5F5FFFu : 0xFF3F3F3Fu;
    TextStyle st = text_style_native(0, 0, 4, color, 0); /* FUN_08b15d98(.., 0, 0, 4, 0xff3f3f3f, 0) */
    /* FUN_088ffcac sets the text box: x 8, y 5, 0x1E0 - 2*8 wide, two lines; the draw
     * (FUN_088ffec0) clips the text into it, so a long help wraps onto the second line. */
    int lines_h = 2 * (st.height + st.space_y);
    text_draw_clip(text, &st, 8 - 2, UI_HELP_Y + 5, 0, 0x1E0 - 2 * 8, lines_h);
}

/* ---- Yes/No question ---- */

void ui_ask_open(UiAsk *a, const char *question, const char *yes, const char *no, int cursor)
{
    memset(a, 0, sizeof *a);
    a->question = question;
    a->yes = yes;
    a->no = no;
    a->cursor = cursor;
    a->open = true;
    tween_start(&a->fade, 0.0f, 1.0f, UI_TWEEN_TIME);
}

int ui_ask_update(UiAsk *a, float dt)
{
    if (!a->open)
        return -1;
    tween_step(&a->fade, dt);
    a->pulse_t += dt;
    if (!a->yes && !a->no)
        return -1; /* no buttons: the caller reads the pad */
    int hit; /* the port's mouse: Yes / No (OK is index 0) */
    if (mouse_click(a, &hit) || mouse_hover(a, &hit)) {
        if (a->no && hit != a->cursor) {
            a->cursor = hit;
            sound_se(SE_CURSOR, 1.0f);
        }
    }
    if (a->no && pad_repeat(PSP_CTRL_LEFT | PSP_CTRL_RIGHT | PSP_CTRL_UP | PSP_CTRL_DOWN)) {
        a->cursor ^= 1;
        sound_se(SE_CURSOR, 1.0f);
    }
    /* FUN_088d5eb8 and the other questions: yes plays 0xD, no and cross 0xB */
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        a->open = false;
        sound_se(a->cursor == 0 ? SE_OK : SE_CANCEL, 1.0f);
        return a->cursor == 0;
    }
    if (pad_pressed(PSP_CTRL_CROSS)) {
        a->open = false;
        sound_se(SE_CANCEL, 1.0f);
        return 0;
    }
    return -1;
}

/* CDialogWnd (Create FUN_088c0ba0, size FUN_088c0ed0, draw FUN_088c1328): the
 * pictures of CDialogWndPicture (FUN_088c23fc...): the window bf_dlg_w, Yes off / on
 * bf_dlgb0 / bf_dlgl0, No off / on bf_dlgb1 / bf_dlgl1, OK off / on bf_dlak1 /
 * bf_dlak0; the buttons' words are in the pictures. The question is style (0, 8,
 * 16 x 16, spacing 1, 0) in the game's colour 8. The window is the window picture's
 * size, or the question's width + 0x20 and its height + 16 + 0x18 where those are
 * larger, centred on the screen, drawn in nine pieces with corners 0xF x 0x1C
 * (FUN_08ae4308). The question is centred across the screen and down the window
 * less its bottom 0x1C; the buttons stand in that bottom band, centred on
 * (0x20 - their height) / 2 - 0x1C up from the bottom: Yes about a third across
 * (x + w / 3 - its width / 2 + 2), No two thirds, OK in the middle. The chosen one
 * is its "on" picture with the breathing (+0x114) as alpha, the other its "off" one.
 * The window slides in from 0x1E to the right while fading (FUN_088c11f8): only the
 * fade is ported. The `yes` / `no` texts aren't drawn (the pictures carry them). */
static Picture *dialog_picture(int i)
{
    static const char *names[7] = {"bf_dlg_w", "bf_dlgb0", "bf_dlgl0", "bf_dlgb1", "bf_dlgl1", "bf_dlak1", "bf_dlak0"};
    static Picture *pic[7];
    static bool tried[7];
    if (!tried[i]) {
        char path[48];
        tried[i] = true;
        snprintf(path, sizeof path, "parts/bf/%s.gim", names[i]);
        pic[i] = picture_load(path);
    }
    return pic[i];
}

void ui_dialog_size(int pic_w, int pic_h, int text_w, int text_h, int line_h, int *w, int *h)
{
    *w = pic_w <= text_w ? text_w + 0x20 : pic_w;
    *h = pic_h <= text_h + line_h + 0x18 ? text_h + line_h + 0x18 : pic_h;
}

void ui_ask_draw(const UiAsk *a)
{
    if (!a->open)
        return;
    float alpha = tween_value(&a->fade);
    Picture *win = dialog_picture(0);
    TextStyle st = text_style(0, 8, 16, 16, 1, 0, ui_game_color(8, 0xFF), 0);
    int tw = 0, th = 0;
    text_measure(a->question, &st, &tw, &th);
    int w, h;
    ui_dialog_size(win ? picture_width(win) : 0, win ? picture_height(win) : 0, tw, th, st.height, &w, &h);
    int x = (0x1E0 - w) / 2, y = (0x110 - h) / 2;
    if (win)
        frame4_color(win, x, y, w, h, 0xF, 0x1C, 0xF, 0x1C, alpha_white(alpha));
    ui_text(a->question, &st, (0x1E0 - tw) / 2, y + (h - th - 0x1C) / 2, alpha);
    float pulse = ui_breath_at(a->pulse_t); /* started by the open (FUN_088c0ba0), not by a move */
    mouse_block(0, 0, 480, 272); /* a question takes the whole screen */
    if (!a->yes && !a->no) {
        /* CDialogWnd type 2: no buttons */
    } else if (a->no) {
        Picture *yes = dialog_picture(a->cursor == 0 ? 2 : 1), *no = dialog_picture(a->cursor == 0 ? 3 : 4);
        if (yes && no) {
            int by = y + h + (0x20 - picture_height(yes)) / 2 - 0x1C;
            mouse_target(a, 0, x + w / 3 - picture_width(yes) / 2 + 2, by, picture_width(yes), picture_height(yes));
            mouse_target(a, 1, x + w / 3 * 2 - picture_width(no) / 2 + 2, by, picture_width(no), picture_height(no));
            ui_pic(yes, x + w / 3 - picture_width(yes) / 2 + 2, by, alpha * (a->cursor == 0 ? pulse : 1.0f), false);
            ui_pic(no, x + w / 3 * 2 - picture_width(no) / 2 + 2, by, alpha * (a->cursor == 0 ? 1.0f : pulse), false);
        }
    } else {
        Picture *ok = dialog_picture(6);
        if (ok)
            mouse_target(a, 0, (0x1E0 - picture_width(ok)) / 2 + 2, y + h + (0x20 - picture_height(ok)) / 2 - 0x1C,
                         picture_width(ok), picture_height(ok));
        if (ok)
            ui_pic(ok, (0x1E0 - picture_width(ok)) / 2 + 2, y + h + (0x20 - picture_height(ok)) / 2 - 0x1C,
                   alpha * pulse, false);
    }
}

/* CStripeWnd (Initialize FUN_08ab2d60, rows FUN_08ab317c, draw FUN_08ab31cc): five
 * pictures top, center 1, center 2, center, bottom (parts 0xCA-0xCE, 0xCF-0xD3 or
 * 0xD4-0xD8). Rows: top 9, stripe 2 + 2, bottom margin 0xC; the stripe count is
 * ceil((h - 9 - 0xC - 2) / 4). Drawn: the top picture at y, the center picture at
 * y + 9 + 4 i for each stripe, center 1 at y + 9 + 4 n, the bottom picture 2 below that;
 * every picture at its own full height, cut in three across (16 px, the middle
 * stretched to w - 32, 16 px). Center 2 isn't drawn. */
static void stripe_row(Picture *p, int x, int y, int w, uint32_t colour)
{
    int pw = picture_width(p), ph = picture_height(p);
    picture_draw_ex(p, x, y, 0, 0x10, ph, 0, 0, 0x10, ph, BLEND_ALPHA, colour, 0, 0, 0, 0);
    picture_draw_ex(p, x + 0x10, y, 0, w - 0x20, ph, 0x10, 0, pw - 0x20, ph, BLEND_ALPHA, colour, 0, 0, 0, 0);
    picture_draw_ex(p, x + w - 0x10, y, 0, 0x10, ph, pw - 0x10, 0, 0x10, ph, BLEND_ALPHA, colour, 0, 0, 0, 0);
}

void ui_five_piece(int first, int x, int y, int w, int h)
{
    ui_five_piece_alpha(first, x, y, w, h, 1.0f);
}

void ui_five_piece_alpha(int first, int x, int y, int w, int h, float alpha)
{
    Picture *top = ui_part(first), *c1 = ui_part(first + 1), *center = ui_part(first + 3), *bot = ui_part(first + 4);
    uint32_t a = (uint32_t)(SDL_clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    if (!top || !c1 || !center || !bot) {
        ui_fill(x, y, w, h, (uint32_t)(0xC0 * a / 255) << 24 | 0xF0F0F0);
        return;
    }
    uint32_t colour = a << 24 | 0xFFFFFF;
    int rest = h - 9 - 0xC - 2, n = rest / 4 + (rest % 4 > 0);
    stripe_row(top, x, y, w, colour);
    for (int i = 0; i < n; i++)
        stripe_row(center, x, y + 9 + 4 * i, w, colour);
    stripe_row(c1, x, y + 9 + 4 * n, w, colour);
    stripe_row(bot, x, y + 9 + 4 * n + 2, w, colour);
}

/* CCtrlScrollBarList / ...Anim (FUN_088b2f00, the thumb FUN_088b2b7c): part 0x42's
 * top half and bottom half make the frame (as wide as the picture), a well in colour 8
 * at (+4, +4) (w - 0xB) x (h - 0xB), and a white thumb (w - 0xD) wide at x + 5:
 * (h - 0xD) x shown / count high (at least 1), at y + 5 + (h - 0xD) x top / count, or
 * at the bottom (h - its height - 8) once the end shows. Counts in rows or pixels. */
int ui_scroll_bar_width(void)
{
    Picture *p = ui_part(0x42);
    return p ? picture_width(p) : 0x10;
}

/* The thumb's y offset in the bar (from the bar's top) for the shown rows' top row. */
int ui_scroll_thumb_y(int h, int count, int shown, int top)
{
    int th = count > shown && count > 0 ? SDL_max(1, (h - 0xD) * shown / count) : h - 0xD;
    return count > 0 && top + shown < count ? 5 + (h - 0xD) * top / count : h - th - 8;
}

void ui_scroll_bar(int x, int y, int h, int count, int shown, int top)
{
    ui_scroll_bar_at(x, y, h, count, shown, ui_scroll_thumb_y(h, count, shown, top));
}

/* The bar with its thumb at `thumb_y` from the bar's top: CCtrlScrollBarListAnim slides
 * the thumb there (FUN_088b2b7c with 1 -> FUN_088b3f40) when its list scrolls a row. */
void ui_scroll_bar_at(int x, int y, int h, int count, int shown, int thumb_y)
{
    Picture *p = ui_part(0x42);
    int w = ui_scroll_bar_width();
    if (p) {
        int ph = picture_height(p), t = h / 2, b = h / 2 + (h & 1);
        picture_draw_ex(p, x, y, 0, w, t, 0, 0, picture_width(p), t, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        picture_draw_ex(p, x, y + t, 0, w, b, 0, ph - b, picture_width(p), b, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    }
    ui_fill(x + 4, y + 4, w - 0xB, h - 0xB, ui_game_color(8, 0xFF));
    int th = count > shown && count > 0 ? SDL_max(1, (h - 0xD) * shown / count) : h - 0xD;
    ui_fill(x + 5, y + thumb_y, w - 0xD, th, ui_game_color(0, 0xFF));
}


/* ---- CPopupMenu ---- */

#define POPUP_ROW 14 /* the style's 12 + (spacing 3 / 2) x 2 */
#define POPUP_GAP 1  /* spacing 3 & 1 */

int ui_popup_rows(const UiPopup *p)
{
    int n = p->count;
    if (p->max_h > 0)
        n = SDL_min(n, SDL_max(1, (p->max_h - 3) / (POPUP_ROW + POPUP_GAP))); /* 0xC6 holds 13, as PPSSPP shows */
    return n;
}

int ui_popup_window_h(const UiPopup *p)
{
    return (POPUP_ROW + POPUP_GAP) * ui_popup_rows(p) - POPUP_GAP + 10;
}

void ui_popup_init(UiPopup *p, int x, int y, int w)
{
    memset(p, 0, sizeof *p);
    p->x = x;
    p->y = y;
    p->w = w;
}

void ui_popup_add(UiPopup *p, const char *text, int help)
{
    if (p->count < UI_POPUP_MAX) {
        p->item[p->count] = text;
        p->help[p->count++] = help;
    }
}

int ui_popup_update(UiPopup *p)
{
    int old = p->cursor, hit;
    if ((mouse_click(p, &hit) || mouse_hover(p, &hit)) && hit < p->count) /* the port's mouse */
        p->cursor = hit;
    if (pad_repeat(PSP_CTRL_UP)) {
        if (p->cursor > 0)
            p->cursor--;
        else if (pad_trigger(PSP_CTRL_UP))
            p->cursor = p->count - 1;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (p->cursor < p->count - 1)
            p->cursor++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            p->cursor = 0;
    }
    if (p->cursor != old)
        sound_se(SE_CURSOR, 1.0f); /* FUN_08ae329c(9) */
    int shown = ui_popup_rows(p);
    if (p->cursor < p->top)
        p->top = p->cursor;
    if (p->cursor >= p->top + shown)
        p->top = p->cursor - shown + 1;
    if (pad_pressed(PSP_CTRL_CIRCLE))
        return p->cursor;
    if (pad_pressed(PSP_CTRL_CROSS))
        return -2;
    return -1;
}

void ui_popup_frame(int x, int y, int w, int h)
{
    ui_popup_frame_part(0x9B, x, y, w, h);
}

void ui_popup_frame_part(int part, int x, int y, int w, int h)
{
    Picture *frame = ui_part(part);
    if (frame) { /* left 12, top 4, right 6, bottom 6 kept, the middle stretched */
        int pw = picture_width(frame), ph = picture_height(frame);
        int l = 12, t = 4, r = 6, b = 6;
        int xs[3] = {x, x + l, x + w - r}, ws[3] = {l, w - l - r, r};
        int ys[3] = {y, y + t, y + h - b}, hs[3] = {t, h - t - b, b};
        int us[3] = {0, l, pw - r}, uw[3] = {l, pw - l - r, r};
        int vs[3] = {0, t, ph - b}, vh[3] = {t, ph - t - b, b};
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 3; i++)
                if (ws[i] > 0 && hs[j] > 0)
                    picture_draw_ex(frame, xs[i], ys[j], 0, ws[i], hs[j], us[i], vs[j], uw[i], vh[j], BLEND_ALPHA,
                                    0xFFFFFFFF, 0, 0, 0, 0);
    }
}

void ui_popup_draw(const UiPopup *p)
{
    int shown = ui_popup_rows(p), top = SDL_clamp(p->top, 0, SDL_max(0, p->count - shown));
    /* CPopupMenu (FUN_08a6fce8): the window's height, the rows from + 4 and their text at
     * + 5. The frame's picture ends in 4 rows of shadow, so 3 rows look 49 high in PPSSPP.
     * The white lists (part 0x99) keep the places they were compared at (not checked
     * against this since). */
    bool grey = !p->frame_part || p->frame_part == 0x9B;
    int h = grey ? ui_popup_window_h(p) : (POPUP_ROW + POPUP_GAP) * shown + 4;
    int row_y = p->y + (grey ? 4 : 2), text_dx = p->text_dx ? p->text_dx : grey ? 5 : 7;
    ui_popup_frame_part(p->frame_part ? p->frame_part : 0x9B, p->x, p->y, p->w, h);
    mouse_block(p->x, p->y, p->w, h);
    uint32_t mark = p->mark_color ? p->mark_color : 0xFF98A88A;
    /* The cursor's bar (FUN_08a6e844 / FUN_0893ed2c): 0x3F3F3F, its alpha breathing while
     * the list has the keys. Over a marked row (FUN_08a704dc) it is halfway between the
     * mark and 0x3F3F3F, drawn on the mark. */
    uint32_t bar = 0xFF3F3F3Fu, mark_on = 0xFF000000u;
    for (int sh = 0; sh < 24; sh += 8)
        mark_on |= ((mark >> sh & 0xFF) + 0x3F) / 2 << sh;
    if (!p->resting) {
        const void *key = p->cursor_key ? p->cursor_key : p;
        bar = ui_cursor_bar(key, !p->steady, bar);
        mark_on = ui_cursor_bar(key, !p->steady, mark_on);
    }
    /* The row under the cursor: the text white (see below); the others in the style's
     * colour, (0, 6, 12 x 12, spacing 3) 0xFF404040. */
    bool scrolls = shown < p->count;
    for (int r = 0; r < shown; r++) {
        int i = top + r, rx = p->x + 8, ry = row_y + r * (POPUP_ROW + POPUP_GAP);
        bool on = i == p->cursor;
        mouse_target(p, i, rx, ry, p->w - 12, POPUP_ROW + POPUP_GAP);
        if (p->slide) { /* the bar and its white text are drawn after the rows */
            if (p->mark[i])
                ui_fill(rx, ry, p->w - 12, POPUP_ROW, mark);
            on = false;
        } else {
            if (p->mark[i])
                ui_fill(rx, ry, p->w - 12, POPUP_ROW, mark);
            if (on && !p->resting)
                ui_fill(rx, ry, p->w - 12, POPUP_ROW, p->mark[i] ? mark_on : bar);
        }
        TextStyle st = text_style(0, 6, 12, 12, 0, 3, on ? 0xFFFFFFFF : 0xFF404040, 0);
        ui_text(p->item[i], &st, rx + text_dx, ry + 1, 1.0f);
    }
    if (p->slide && p->cursor >= 0 && p->cursor < p->count) {
        /* CListWnd's cursor window slides between rows (FUN_0893e2ac); the rows' text
         * under it is drawn white (FUN_0893e7f0 draws the rows next to the cursor a
         * second time through a mask, FUN_08b764a4(3)) */
        int rx = p->x + 8, by = row_y + (int)SDL_floorf(p->cursor_at * (float)(POPUP_ROW + POPUP_GAP) + 0.5f);
        ui_fill(rx, by, p->w - 12, POPUP_ROW, bar);
        sceGuScissor(rx, by, p->w - 12, POPUP_ROW);
        sceGuEnable(GU_SCISSOR_TEST);
        for (int r = 0; r < shown; r++)
            if (p->mark[top + r]) {
                ui_fill(rx, row_y + r * (POPUP_ROW + POPUP_GAP), p->w - 12, POPUP_ROW, mark);
                ui_fill(rx, row_y + r * (POPUP_ROW + POPUP_GAP), p->w - 12, POPUP_ROW, mark_on);
            }
        TextStyle st = text_style(0, 6, 12, 12, 0, 3, 0xFFFFFFFF, 0);
        for (int r = 0; r < shown; r++)
            ui_text(p->item[top + r], &st, rx + text_dx,
                    row_y + r * (POPUP_ROW + POPUP_GAP) + 1, 1.0f);
        sceGuScissor(0, 0, 480, 272);
        sceGuDisable(GU_SCISSOR_TEST);
    }
    if (scrolls) /* its own framed bar right of the window, as PPSSPP shows it */
        ui_scroll_bar(p->x + p->w, p->y, h, p->count, shown, top);
}

/* The carousel lists' 3D card stacks (CTeamCardList FUN_08aceeb4: camera FUN_08acef9c,
 * strips FUN_08acf2dc / FUN_08acf72c, sizes FUN_08ad1948; the Match Card list's copy
 * FUN_08940eb4 / FUN_08943358). The list's rows are flat 2D; the cards scrolled out
 * of it are sprites on a cylinder round the x axis, 3 degrees apart, seen through a
 * 45 degree perspective (aspect 480 / 272, near 1, far 1000) from (ex, ey + 0.5,
 * ez + 0.5) looking down -z, the viewport centred at (x + view_x - 0x710, 136).
 * World units are the card picture's width: a card spans x 0..1 and the picture's
 * height / width in y. With h the row height and y the window's top (bottom - rows h):
 *   above = ceil(y / h), below = (h - y - rows h + 0x10F) / h,
 *   r = (rows + above + below - 1) / 2 * h / W, y0 = (y / h - above) * h / W;
 * card k after the shown rows (k >= top + rows + below), angle a = 3 (k - top - rows
 * - below + 1): top edge y0 - r cos a, depth -r sin a, drawn from the last card on;
 * card k before them (k < top - above), a = 3 (top - above - k): top y0 + r cos a.
 * Both sprites are parallel to the screen, so each lands as a plain rectangle. The
 * scroll eases (+0x114 / +0x12C) and the slide-in (+0x174) are not ported. */
/* One hidden card's rectangle at angle a_deg; false when it lands off screen. */
static bool card_stack_one(const UiCardStack *s, float a_deg, bool after, float r, float y0, float d4, int cx,
                           int rect[4])
{
    float a = a_deg * 3.1415927f / 180.0f;
    float top = after ? y0 - r * SDL_cosf(a) : y0 + r * SDL_cosf(a);
    float z = -r * SDL_sinf(a);
    float d = s->eye_z + 0.5f - z;
    if (d <= 0.01f)
        return false;
    float k = (1.0f / SDL_tanf(3.1415927f / 8.0f)) * 136.0f / d; /* 240 / aspect = 136 */
    float ey = s->eye_y + 0.5f;
    int l = (int)SDL_floorf(cx + k * (0.0f - s->eye_x) + 0.5f), rr = (int)SDL_floorf(cx + k * (1.0f - s->eye_x) + 0.5f);
    int t = (int)SDL_floorf(136.0f - k * (top - ey) + 0.5f), b = (int)SDL_floorf(136.0f - k * (top - d4 - ey) + 0.5f);
    if (rr <= l || b <= t || t >= 272 || b <= 0)
        return false;
    rect[0] = l, rect[1] = t, rect[2] = rr - l, rect[3] = b - t;
    return true;
}

int ui_card_stack_rects(const UiCardStack *s, int pic_w, int pic_h, int count, int top, int rects[][4], int max)
{
    if (s->item_h <= 0 || pic_w <= 0)
        return 0;
    float w = (float)pic_w;
    int h = s->item_h, y = s->bottom - s->rows * h, n = 0;
    int above = (y + h - 1) / h, below = (h - y - s->rows * h + 0x10F) / h;
    float d0 = (float)h / w, d4 = (float)pic_h / w;
    float r = (float)(s->rows + above + below - 1) * 0.5f * d0;
    float y0 = ((float)(y - above * h) / (float)h) * d0;
    int cx = s->x + s->view_x - 0x710;
    for (int k = 0; k < top - above && n < max; k++) /* FUN_08acf2dc */
        if (card_stack_one(s, 3.0f * (float)(top - above - k), false, r, y0, d4, cx, rects[n]))
            n++;
    for (int k = count - 1; k >= top + s->rows + below && n < max; k--) /* FUN_08acf72c */
        if (card_stack_one(s, 3.0f * (float)(k - top - s->rows - below + 1), true, r, y0, d4, cx, rects[n]))
            n++;
    return n;
}

void ui_card_stack_draw(const UiCardStack *s, int count, int top)
{
    Picture *pic = ui_part(s->part);
    if (!pic)
        return;
    int rects[64][4];
    int n = ui_card_stack_rects(s, picture_width(pic), picture_height(pic), count, top, rects, 64);
    for (int i = 0; i < n; i++)
        picture_draw_ex(pic, rects[i][0], rects[i][1], 0, rects[i][2], rects[i][3], 0, 0, picture_width(pic),
                        picture_height(pic), BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}
