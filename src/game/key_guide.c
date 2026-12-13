/* CKeyGuideWnd (Create FUN_08919ec8, SetText FUN_0891a118, CreateList FUN_0891b438,
 * draw FUN_0891a66c / FUN_0891b26c) and CKeyPicture (FUN_0891d2f4). See key_guide.h. */
#include "key_guide.h"

#include <string.h>

#include "gamedata.h"
#include "gu.h"
#include "key_prompt.h"
#include "ui.h"

#define KEY_RECTS 0x003F2698u /* 0x08bf6698: {u, v, w, h} bytes per key type */
#define KEY_PAIR_A 0x003F26A8u /* 0x08bf66a8 / 0x08bf66ac: the two pieces of type 13 */
#define KEY_PAIR_B 0x003F26ACu

int key_guide_type(char c)
{
    switch (c | 0x20) { /* both cases */
    case 'o': return KEY_CIRCLE;
    case 'x': return KEY_CROSS;
    case 't': return KEY_TRIANGLE;
    case 's': return KEY_SQUARE;
    case 'l': return KEY_L;
    case 'r': return KEY_R;
    case 'a': return KEY_ANALOG;
    case 'd': return KEY_DPAD;
    case 'k': return KEY_UP;
    case 'g': return KEY_DOWN;
    case 'h': return KEY_LEFT;
    case 'j': return KEY_RIGHT;
    case 'p': return KEY_START;
    case 'm': return KEY_SELECT2;
    default: return -1;
    }
}

static uint32_t rect_at(uint32_t addr)
{
    return gamedata_available() ? gamedata_word(addr, 0) : 0x15150000u; /* 21 x 21 */
}

/* FUN_0891d480 / FUN_0891d4e0: the key's width and height. */
static int key_w(int key)
{
    return key >= 0 && key < KEY_TYPES ? (int)(rect_at(KEY_RECTS + 4u * (uint32_t)key) >> 16 & 0xFF) : 0;
}

static int key_h(int key)
{
    return key >= 0 && key < KEY_TYPES ? (int)(rect_at(KEY_RECTS + 4u * (uint32_t)key) >> 24 & 0xFF) : 0;
}

/* One token of CKeyGuideParser: its keys, its text and whether the text is greyed. */
typedef struct Token {
    int keys[8], nkeys;
    const char *text;
    int len;
    bool greyed;
    bool mouse_at[8]; /* the port's prompts: the mouse picture after this key */
} Token;

/* Reads the token at s (up to end); returns where the next one starts. */
static const char *next_token(const char *s, const char *end, Token *t)
{
    memset(t, 0, sizeof *t);
    const char *stop = s + 1; /* FUN_08919b44 from the next character */
    while (stop < end && *stop != '#') {
        if ((uint8_t)*stop >= 0x81 && stop + 1 < end) /* a double-byte character */
            stop++;
        stop++;
    }
    if (stop > end)
        stop = end;
    if (*s == '#') {
        s++;
        if (s < stop && *s == '!') {
            t->greyed = true;
            s++;
        }
        int n = 1;
        if (s < stop && *s >= '0' && *s <= '9')
            n = *s++ - '0';
        for (int i = 0; i < n && s < stop; i++, s++) {
            int k = key_guide_type(*s);
            if (k >= 0 && t->nkeys < (int)(sizeof t->keys / sizeof t->keys[0]))
                t->keys[t->nkeys++] = k;
        }
    }
    t->text = s;
    t->len = (int)(stop - s);
    return stop;
}

static int text_width(const char *s, int len, const TextStyle *st)
{
    char buf[256];
    if (len <= 0)
        return 0;
    if (len >= (int)sizeof buf)
        len = (int)sizeof buf - 1;
    memcpy(buf, s, (size_t)len);
    buf[len] = 0;
    return ui_text_width(buf, st);
}

/* The port's keyboard and mouse prompts (key_prompt.h): a key cap in place of the
 * button picture, then a mouse picture where the mouse does the same. The buttons of a
 * group stand side by side, 1 px apart, and 3 px before their text. A key with
 * nothing bound to it keeps its PSP picture. The guides are menu prompts, so their
 * o and x go through key_prompt_menu (the English game's confirm swap). */
#define PC_GAP 1
#define PC_TEXT_GAP 3

static bool pc_key(int key)
{
    char l[48];
    return key_prompt_pc() && key_prompt_label(key_prompt_menu(key), l, sizeof l);
}

/* A key's height in the line: a key cap takes a circle button's slot. */
static int slot_h(int key)
{
    return pc_key(key) ? key_h(KEY_CIRCLE) : key_h(key);
}

static bool pc_mouse_at(const Token *t, int i, bool mouse)
{
    return mouse && t->mouse_at[i];
}

#define LINE_TOKENS 24

/* One line's tokens. The mouse picture goes once a run of keys (up to the text that
 * follows them), after the run's last key the mouse does the same thing for: "#k#gMove"
 * shows Up, Down, then one wheel. */
static int line_tokens(const char *s, const char *end, Token *out, int max)
{
    int n = 0;
    while (s < end && n < max)
        s = next_token(s, end, &out[n++]);
    int run = 0; /* the first token of the run */
    for (int i = 0; i < n; i++) {
        if (out[i].len <= 0 && i + 1 < n)
            continue;
        /* tokens run..i are one run of keys */
        for (int a = run; a <= i; a++)
            for (int k = 0; k < out[a].nkeys; k++) {
                int kind = key_prompt_mouse(key_prompt_menu(out[a].keys[k]));
                bool later = false;
                for (int b = a; b <= i && !later; b++)
                    for (int m = b == a ? k + 1 : 0; m < out[b].nkeys; m++)
                        if (key_prompt_mouse(key_prompt_menu(out[b].keys[m])) == kind)
                            later = true;
                out[a].mouse_at[k] = kind != PROMPT_MOUSE_NONE && !later && pc_key(out[a].keys[k]);
            }
        run = i + 1;
    }
    return n;
}

/* A group's width and each key's x within it (PSP: the game's overlapping layout). */
static int group_width(const Token *t, bool mouse, int xs[8])
{
    if (!key_prompt_pc()) {
        int gw = 0;
        for (int i = 0; i < t->nkeys; i++)
            gw += i < t->nkeys - 1 ? key_w(t->keys[i]) * 2 / 3 : key_w(t->keys[i]);
        return gw;
    }
    int gw = 0;
    for (int i = 0; i < t->nkeys; i++) {
        xs[i] = gw;
        int k = t->keys[i];
        gw += pc_key(k) ? key_prompt_width(key_prompt_menu(k), pc_mouse_at(t, i, mouse)) : key_w(k);
        if (i < t->nkeys - 1)
            gw += PC_GAP;
    }
    if (t->nkeys && t->len > 0)
        gw += PC_TEXT_GAP;
    return gw;
}

/* GetGuideSize (FUN_0891a780) of one line: width and height. */
static void line_size(const char *s, const char *end, const TextStyle *st, bool mouse, int *w, int *h)
{
    *w = 0;
    *h = 0;
    Token toks[LINE_TOKENS];
    int nt = line_tokens(s, end, toks, LINE_TOKENS);
    for (int ti = 0; ti < nt; ti++) {
        const Token t = toks[ti];
        int xs[8];
        *w += group_width(&t, mouse, xs);
        for (int i = 0; i < t.nkeys; i++)
            if (slot_h(t.keys[i]) > *h)
                *h = slot_h(t.keys[i]);
        *w += text_width(t.text, t.len, st);
        int th = key_h(KEY_CIRCLE) / 2 + st->height / 2; /* FUN_0891aaf0 */
        if (th > *h)
            *h = th;
    }
}

static int widest(const char *text, const TextStyle *st, bool mouse)
{
    int best = 0;
    for (const char *line = text; line && *line;) {
        const char *end = strchr(line, '\n');
        if (!end)
            end = line + strlen(line);
        int w, h;
        line_size(line, end, st, mouse, &w, &h);
        if (w > best)
            best = w;
        line = *end ? end + 1 : end;
    }
    return best;
}

/* Mouse pictures only while the guide still fits on the screen from x with them. */
static bool use_mouse(const char *text, const TextStyle *st, int x)
{
    if (g_key_prompts != KEY_PROMPTS_MOUSE)
        return false;
    return x + widest(text, st, true) <= 480 - 1;
}

int key_guide_layout(const char *text, const TextStyle *st, int x, int y, KeyGuideItem *out, int max)
{
    int n = 0;
    if (!text)
        return 0;
    bool mouse = use_mouse(text, st, x > 0 ? x : 0);
    const char *line = text;
    int ly = y;
    while (*line) {
        const char *end = strchr(line, '\n');
        if (!end)
            end = line + strlen(line);
        int lw, lh;
        line_size(line, end, st, mouse, &lw, &lh);
        int cx = x;
        Token toks[LINE_TOKENS];
        int nt = line_tokens(line, end, toks, LINE_TOKENS);
        for (int ti = 0; ti < nt; ti++) {
            const Token t = toks[ti];
            int xs[8];
            int gw = group_width(&t, mouse, xs);
            if (key_prompt_pc()) {
                for (int i = 0; i < t.nkeys && n < max; i++) {
                    int k = t.keys[i];
                    out[n++] = (KeyGuideItem){k, cx + xs[i], ly + lh - slot_h(k), NULL, 0, false, pc_key(k),
                                              pc_mouse_at(&t, i, mouse)};
                }
            } else {
                /* the last button first, at the group's right; each earlier one 2/3 of a
                 * button left, every other one raised by a tenth of its height */
                int off = 0;
                for (int j = 0; j < t.nkeys; j++) {
                    int k = t.keys[t.nkeys - 1 - j], kw = key_w(k), kh = key_h(k);
                    int lift = (j & 1) ? -(kh / 10) : 0;
                    if (n < max)
                        out[n++] = (KeyGuideItem){k, cx + off + gw - kw, ly + lift + lh - kh, NULL, 0, false, false,
                                                  false};
                    off -= kw * 2 / 3;
                }
            }
            cx += gw;
            if (t.len > 0 && n < max)
                out[n++] = (KeyGuideItem){-1, cx, ly + lh - key_h(KEY_CIRCLE) / 2 - st->height / 2, t.text, t.len,
                                          t.greyed, false, false};
            cx += text_width(t.text, t.len, st);
        }
        ly += lh + st->space_y;
        line = *end ? end + 1 : end;
    }
    return n;
}

int key_guide_width(const char *text, const TextStyle *st)
{
    return widest(text, st, use_mouse(text, st, 0));
}

static void draw_key(Picture *sheet, uint32_t rect, int x, int y, float alpha)
{
    int u = (int)(rect & 0xFF), v = (int)(rect >> 8 & 0xFF), w = (int)(rect >> 16 & 0xFF), h = (int)(rect >> 24);
    if (!sheet || w <= 0 || h <= 0)
        return;
    uint32_t a = (uint32_t)(alpha * 255.0f) & 0xFF;
    picture_draw_rect(sheet, x, y, 0, u, v, w, h, BLEND_ALPHA, a << 24 | 0xFFFFFF, 0, 0);
}

void key_guide_draw(const char *text, Picture *sheet, const TextStyle *st, int x, int y, float alpha)
{
    KeyGuideItem it[32];
    int n = key_guide_layout(text, st, x, y, it, 32);
    for (int i = 0; i < n; i++) {
        if (it[i].pc) { /* the port's key cap (and mouse picture) */
            key_prompt_draw(key_prompt_menu(it[i].key), it[i].mouse, it[i].x, it[i].y, key_h(KEY_CIRCLE), alpha);
        } else if (it[i].key == KEY_SELECT2) { /* FUN_0891d2f4: two pieces */
            draw_key(sheet, rect_at(KEY_PAIR_A), it[i].x, it[i].y + 1, alpha);
            draw_key(sheet, rect_at(KEY_PAIR_B), it[i].x + 0x12, it[i].y + 4, alpha);
        } else if (it[i].key >= 0) {
            draw_key(sheet, rect_at(KEY_RECTS + 4u * (uint32_t)it[i].key), it[i].x, it[i].y, alpha);
        } else {
            char buf[256];
            int len = it[i].len < (int)sizeof buf - 1 ? it[i].len : (int)sizeof buf - 1;
            memcpy(buf, it[i].text, (size_t)len);
            buf[len] = 0;
            TextStyle shadow = *st, face = *st;
            uint32_t sa = st->color >> 24;
            if (!it[i].greyed) {
                shadow.color = ui_game_color(1, (int)sa);
                face.color = (st->color & 0xFF000000u) | 0xEFCFAFu;
            } else {
                shadow.color = (st->color & 0xFF000000u) | 0x1F1F1Fu;
                face.color = ui_game_color(9, (int)sa);
            }
            ui_text(buf, &shadow, it[i].x + 1, it[i].y + 1, alpha);
            ui_text(buf, &face, it[i].x, it[i].y, alpha);
        }
    }
    sceGuEnable(GU_BLEND);
}

/* FUN_0891d2f4 for one key at (x, y): the PSP picture from `sheet`, or the port's key
 * cap when the prompts are the PC's. */
void key_guide_draw_key(int key, Picture *sheet, int x, int y, float alpha)
{
    if (key < 0 || key >= KEY_TYPES)
        return;
    if (pc_key(key)) {
        key_prompt_draw(key_prompt_menu(key), false, x, y, key_h(KEY_CIRCLE), alpha);
    } else if (key == KEY_SELECT2) {
        draw_key(sheet, rect_at(KEY_PAIR_A), x, y + 1, alpha);
        draw_key(sheet, rect_at(KEY_PAIR_B), x + 0x12, y + 4, alpha);
    } else {
        draw_key(sheet, rect_at(KEY_RECTS + 4u * (uint32_t)key), x, y, alpha);
    }
    sceGuEnable(GU_BLEND);
}
