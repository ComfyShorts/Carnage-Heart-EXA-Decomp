/* See font.h.
 *
 * gothic.tbl: "FTTH", then at +0x18 the offset of the single-byte table and at +0x1C
 * that of the double-byte table. Each table: +0x0C columns per sheet row, +0x18 rows
 * per sheet, +0x1C cell width (u8), +0x1D cell height (u8), +0x20 the code-to-glyph
 * map (u8 entries in the single-byte table, u16 in the double-byte one). Glyph g sits
 * at column g % columns of row g / columns, and rows run on from one sheet (GIM
 * frame) to the next. */
#include "font.h"

#include <stdbool.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gu.h"
#include "heap.h"
#include "picture.h"

typedef struct GlyphTable {
    int columns, rows_per_sheet, cell_w, cell_h;
    const uint8_t *map;
    int map_entries;
} GlyphTable;

static struct {
    uint8_t *tbl;
    GlyphTable single, wide;
    Picture *sheet8, *sheet16;
    int ready;
} g_font;

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int read_table(GlyphTable *t, uint32_t off, int32_t size, int entry_size)
{
    if (off + 0x20 > (uint32_t)size)
        return 0;
    const uint8_t *p = g_font.tbl + off;
    t->columns = (int)rd32(p + 0x0C);
    t->rows_per_sheet = (int)rd32(p + 0x18);
    t->cell_w = p[0x1C];
    t->cell_h = p[0x1D];
    t->map = p + 0x20;
    t->map_entries = (int)(((uint32_t)size - off - 0x20) / (uint32_t)entry_size);
    return t->columns > 0 && t->rows_per_sheet > 0;
}

TextStyle text_style(int font, int half_adv, int full_adv, int height, int space_x, int space_y,
                     uint32_t color, int mode)
{
    return (TextStyle){font, half_adv, full_adv, height, space_x, space_y, color, mode};
}

TextStyle text_style_native(int font, int space_x, int space_y, uint32_t color, int mode)
{
    font_init();
    int half = g_font.single.cell_w > 0 ? g_font.single.cell_w : 8;
    int full = g_font.wide.cell_w > 0 ? g_font.wide.cell_w : 16;
    int h = g_font.single.cell_h > 0 ? g_font.single.cell_h : 16;
    return text_style(font, half, full, h, space_x, space_y, color, mode);
}

int font_init(void)
{
    if (g_font.ready)
        return 1;
    int32_t size = fileio_file_size("font/gothic.tbl");
    if (size < 0x20) {
        SDL_Log("[font] font/gothic.tbl is not in an open file set");
        return 0;
    }
    g_font.tbl = heap_alloc(&g_default_heap, (uint32_t)size, 16, "font", 0);
    if (!g_font.tbl || fileio_read_file("font/gothic.tbl", g_font.tbl, (uint32_t)size) != size ||
        memcmp(g_font.tbl, "FTTH", 4) != 0 ||
        !read_table(&g_font.single, rd32(g_font.tbl + 0x18), size, 1) ||
        !read_table(&g_font.wide, rd32(g_font.tbl + 0x1C), size, 2)) {
        SDL_Log("[font] can't read font/gothic.tbl");
        return 0;
    }
    g_font.sheet8 = picture_load("font/gothic8.gim");
    if (!g_font.sheet8)
        return 0;
    g_font.sheet16 = picture_load("font/gothic16.gim"); /* FUN_08b15ae8(0, 1) */
    if (!g_font.sheet16)
        SDL_Log("[font] font/gothic16.gim is missing: two-byte characters won't be drawn");
    g_font.ready = 1;
    SDL_Log("[font] single-byte font: %dx%d cells, %d columns, %d rows per sheet", g_font.single.cell_w,
            g_font.single.cell_h, g_font.single.columns, g_font.single.rows_per_sheet);
    return 1;
}

/* FUN_08b17054 with FUN_08b0aa6c: 0 single-byte, 1 Shift-JIS lead byte, 3 CR, 4 LF,
 * 5 end; anything else (2) is skipped. */
static int char_class(uint8_t c)
{
    if ((c >= 0x20 && c <= 0x7F) || (c >= 0xA1 && c <= 0xDF))
        return 0;
    if ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC))
        return 1;
    if (c == '\r')
        return 3;
    if (c == '\n')
        return 4;
    if (c == 0)
        return 5;
    return 2;
}

/* text_layout's record of the characters' boxes, instead of drawing them. */
static struct {
    TextBox *box;
    int n, max;
    bool on;
} g_rec;

static bool record(int x, int y, int w, int h, int corner)
{
    if (!g_rec.on)
        return false;
    if (g_rec.n < g_rec.max)
        g_rec.box[g_rec.n] = (TextBox){x, y, w, h, corner};
    g_rec.n++;
    return true;
}

static int layout_mode(const TextStyle *st)
{
    return st->mode >= 0 && st->mode <= 3 ? st->mode : 0; /* only 0-3 have table entries */
}

/* Where a character's sprite goes for each layout direction (FUN_08b173f8 /
 * FUN_08b17748, tables 0x08c8d1e4 / 0x08c8d1f4): (x, y) is the pen, adv the
 * character's width. The sprite is quarter-turned by sceGuSprite's corner (FUN_08b76808's
 * last argument, the mode), so its box on screen is height x adv for modes 1 and 3. */
static void char_box(const TextStyle *st, int adv, int *x, int *y, int *w, int *h)
{
    switch (layout_mode(st)) {
    case 1: *y -= adv; *w = st->height; *h = adv; break;
    case 2: *x -= adv; *y -= st->height; *w = adv; *h = st->height; break;
    case 3: *x -= st->height; *w = st->height; *h = adv; break;
    default: *w = adv; *h = st->height; break;
    }
}

/* CFontMngr::DrawChar for the single-byte sheet (FUN_08b156a8): nothing when the map
 * entry is 0 (the space). Codes run from the space: ASCII 0x20-0x7F become 0-0x5F and
 * half-width katakana 0xA1-0xDF become 0x60-0x9E. */
static void draw_single(uint8_t c, const TextStyle *st, int x, int y, int z)
{
    int w, h;
    char_box(st, st->half_adv, &x, &y, &w, &h);
    if (record(x, y, w, h, layout_mode(st)))
        return;
    const GlyphTable *t = &g_font.single;
    int code = c < 0x80 ? c - 0x20 : c - 0x41;
    if (code < 0 || code >= t->map_entries)
        return;
    int g = t->map[code];
    if (!g)
        return;
    int row = g / t->columns, col = g % t->columns;
    picture_set_frame(g_font.sheet8, row / t->rows_per_sheet);
    row %= t->rows_per_sheet;
    picture_bind(g_font.sheet8);
    sceGuSpriteSize(t->cell_w, t->cell_h, w, h);
    sceGuSprite(x, y, z, col * t->cell_w, row * t->cell_h, 0, layout_mode(st));
}

/* FUN_08b0aa28 (FUN_08b0ab28): a Shift-JIS pair to JIS, worked in bytes; then
 * FUN_08b14f20: the JIS row and cell to the double-byte table's index, rows 0x21-0x28
 * and 0x30 on packed together, 0x5E cells a row. */
static int wide_code(uint8_t s1, uint8_t s2)
{
    uint8_t j1, j2;
    if (s1 > 0xDF)
        s1 = (uint8_t)(s1 - 0x40);
    if (s2 >= 0x80)
        s2 = (uint8_t)(s2 - 1);
    if (s2 < 0x9E) {
        j1 = (uint8_t)(s1 * 2 + 0x1F);
        j2 = (uint8_t)(s2 - 0x1F);
    } else {
        j1 = (uint8_t)(s1 * 2 + 0x20);
        j2 = (uint8_t)(s2 + 0x83);
    }
    uint8_t row = (uint8_t)(j1 < 0x29 ? j1 - 0x21 : j1 - 0x28);
    return row * 0x5E + (uint8_t)(j2 - 0x21);
}

/* CFontMngr::DrawChar for the double-byte sheet (FUN_08b15798): nothing when the map
 * entry is 0. */
static void draw_wide(uint8_t s1, uint8_t s2, const TextStyle *st, int x, int y, int z)
{
    int w, h;
    char_box(st, st->full_adv, &x, &y, &w, &h);
    if (record(x, y, w, h, layout_mode(st)))
        return;
    const GlyphTable *t = &g_font.wide;
    int code = wide_code(s1, s2);
    if (!g_font.sheet16 || code < 0 || code >= t->map_entries)
        return;
    int g = t->map[2 * code] | t->map[2 * code + 1] << 8;
    if (!g)
        return;
    int row = g / t->columns, col = g % t->columns;
    picture_set_frame(g_font.sheet16, row / t->rows_per_sheet);
    row %= t->rows_per_sheet;
    picture_bind(g_font.sheet16);
    sceGuSpriteSize(t->cell_w, t->cell_h, w, h);
    sceGuSprite(x, y, z, col * t->cell_w, row * t->cell_h, 0, layout_mode(st));
}

/* The text's size as the port measures it for GetDrawSize (FUN_08b15fb0), mode 0: the
 * widest line and the lines' heights, each with its spacing. */
static void measure(const char *s, const TextStyle *st, int *w, int *h)
{
    int x = 0, max_w = 0, lines_h = 0;
    const uint8_t *p = (const uint8_t *)s;
    for (;;) {
        int cls = char_class(*p);
        if (cls == 0) {
            x += st->half_adv + st->space_x;
            p++;
        } else if (cls == 1) {
            x += st->full_adv + st->space_x;
            p += p[1] ? 2 : 1;
        } else if (cls == 3 || cls == 4 || cls == 5) {
            if (x > max_w)
                max_w = x;
            if (cls == 5) {
                if (x != 0 || lines_h == 0)
                    lines_h += st->height + st->space_y;
                break;
            }
            lines_h += st->height + st->space_y;
            x = 0;
            p += cls == 3 && char_class(p[1]) == 4 ? 2 : 1; /* CR LF is one line (FUN_08b17168) */
        } else {
            p++;
        }
    }
    if (w)
        *w = max_w;
    if (h)
        *h = lines_h;
}

/* The four layout directions (stStyle +0x1C), each a column of the jump tables at
 * 0x08c8d148-0x08c8d1b8: 0 left to right with lines going down, 1 bottom to top with
 * lines going right, 2 right to left with lines going up (upside down), 3 top to bottom
 * with lines going left. (x, y) is the pen within the line, (lx, ly) the lines' offset. */

/* FUN_08b16990 / FUN_08b16a34: past a character of width adv. */
static void pen_advance(const TextStyle *st, int adv, int *x, int *y)
{
    int d = adv + st->space_x;
    switch (layout_mode(st)) {
    case 1: *y -= d; break;
    case 2: *x -= d; break;
    case 3: *y += d; break;
    default: *x += d; break;
    }
}

/* FUN_08b16ad8: to the next line. */
static void line_advance(const TextStyle *st, int *lx, int *ly)
{
    int d = st->height + st->space_y;
    switch (layout_mode(st)) {
    case 1: *lx += d; break;
    case 2: *ly -= d; break;
    case 3: *lx -= d; break;
    default: *ly += d; break;
    }
}

/* FUN_08b16be4 / FUN_08b16cf0: does a character of width adv still fit in the box (w, h
 * as clip_box turned them)? If so the pen moves past it. */
static int pen_fit(const TextStyle *st, int adv, int w, int h, int *x, int *y)
{
    int n;
    switch (layout_mode(st)) {
    case 1:
        n = *y - adv;
        if (n < h)
            return 0;
        *y = n - st->space_x;
        return 1;
    case 2:
        n = *x - adv;
        if (n < w)
            return 0;
        *x = n - st->space_x;
        return 1;
    case 3:
        n = *y + adv;
        if (h < n)
            return 0;
        *y = n + st->space_x;
        return 1;
    default:
        n = *x + adv;
        if (w < n)
            return 0;
        *x = n + st->space_x;
        return 1;
    }
}

/* FUN_08b16e04: does a next line still fit? If so the lines' offset moves to it. */
static int line_fit(const TextStyle *st, int w, int h, int *lx, int *ly)
{
    int d = st->height + st->space_y, n;
    switch (layout_mode(st)) {
    case 1:
        n = *lx + d;
        if (w < n + st->height)
            return 0;
        *lx = n;
        return 1;
    case 2:
        n = *ly - d;
        if (n - st->height < h)
            return 0;
        *ly = n;
        return 1;
    case 3:
        n = *lx - d;
        if (n - st->height < w)
            return 0;
        *lx = n;
        return 1;
    default:
        n = *ly + d;
        if (h < n + st->height)
            return 0;
        *ly = n;
        return 1;
    }
}

/* FUN_08b16fac: no box when it's smaller than one double-byte character; a size of 0 or
 * less means no limit; then the box is turned to the direction's axes. */
static int clip_box(const TextStyle *st, int *w, int *h)
{
    if (*w < 1)
        *w = 0x7FFFFFFF;
    else if (*w < st->full_adv)
        return 0;
    if (*h < 1)
        *h = 0x7FFFFFFF;
    else if (*h < st->height)
        return 0;
    int t;
    switch (layout_mode(st)) {
    case 1: t = *w; *w = *h; *h = -t; break;
    case 2: *w = -*w; *h = -*h; break;
    case 3: t = *w; *w = -*h; *h = t; break;
    default: break;
    }
    return 1;
}

/* FUN_08b171bc: past the character of class cls (a CR with an LF after it counts as one). */
static const uint8_t *next_char(const uint8_t *p, int cls)
{
    switch (cls) {
    case 1: return p[1] ? p + 2 : p + 1; /* the game always steps 2 */
    case 3: return char_class(p[1]) == 4 ? p + 2 : p + 1;
    case 5: return p;
    default: return p + 1;
    }
}

/* FSTRING::Draw's walk (FUN_08b161d0). */
static void draw_walk(const char *s, const TextStyle *st, int x0, int y0, int z)
{
    int x = 0, y = 0, lx = 0, ly = 0;
    const uint8_t *p = (const uint8_t *)s;
    for (;;) {
        int cls = char_class(*p);
        if (cls == 1) {
            if (p[1])
                draw_wide(p[0], p[1], st, x0 + x + lx, y0 + y + ly, z);
            pen_advance(st, st->full_adv, &x, &y);
        } else if (cls == 0) {
            draw_single(*p, st, x0 + x + lx, y0 + y + ly, z);
            pen_advance(st, st->half_adv, &x, &y);
        } else if (cls == 3 || cls == 4 || cls == 5) {
            if (cls == 5)
                return;
            line_advance(st, &lx, &ly);
            x = y = 0;
        }
        p = next_char(p, cls);
    }
}

/* FSTRING::ClipDraw's walk (FUN_08b164c4): a character that doesn't fit starts a new line
 * and is tried again there, except the ideographic comma and full stop (0x8141, 0x8142,
 * FUN_08b1710c), which may hang past the edge; the text ends when a new line doesn't fit. */
static void clip_walk(const char *s, const TextStyle *st, int x0, int y0, int z, int w, int h)
{
    if (!clip_box(st, &w, &h))
        return;
    int x = 0, y = 0, lx = 0, ly = 0;
    const uint8_t *p = (const uint8_t *)s;
    int cls = char_class(*p);
    for (;;) {
        int fit = 1, px = x, py = y;
        if (cls == 1) {
            if (p[0] == 0x81 && (p[1] == 0x41 || p[1] == 0x42))
                pen_advance(st, st->full_adv, &x, &y);
            else
                fit = pen_fit(st, st->full_adv, w, h, &x, &y);
            if (fit && p[1])
                draw_wide(p[0], p[1], st, x0 + px + lx, y0 + py + ly, z);
        } else if (cls == 0) {
            fit = pen_fit(st, st->half_adv, w, h, &x, &y);
            if (fit)
                draw_single(*p, st, x0 + px + lx, y0 + py + ly, z);
        }
        if (!fit || cls == 3 || cls == 4 || cls == 5) {
            if (cls == 5 || !line_fit(st, w, h, &lx, &ly))
                return;
            x = y = 0;
        }
        if (fit) {
            p = next_char(p, cls);
            cls = char_class(*p);
        }
    }
}

void text_measure(const char *s, const TextStyle *st, int *w, int *h)
{
    if (!s) {
        *w = *h = 0;
        return;
    }
    measure(s, st, w, h);
}

void text_draw(const char *s, const TextStyle *st, int x, int y, int z, int *out_w, int *out_h)
{
    if (!s || !font_init())
        return;
    /* CFontMngr::BeginDraw: textures on, the style's colour. */
    sceGuEnable(GU_TEXTURE_2D);
    sceGuColor(draw_alpha_apply(st->color));
    sceGuTexWrap(1, 1);
    draw_walk(s, st, x, y, z);
    sceGuTexWrap(0, 0);
    /* the size as the port has always measured it (mode 0); the game's (FUN_08b16f18)
     * leaves out the last spacing: not compared */
    if (out_w || out_h)
        measure(s, st, out_w, out_h);
}

void text_draw_clip(const char *s, const TextStyle *st, int x, int y, int z, int w, int h)
{
    if (!s || !font_init())
        return;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuColor(draw_alpha_apply(st->color));
    sceGuTexWrap(1, 1);
    clip_walk(s, st, x, y, z, w, h);
    sceGuTexWrap(0, 0);
}

int text_layout(const char *s, const TextStyle *st, int x, int y, bool clip, int w, int h, TextBox *boxes, int max)
{
    if (!s)
        return 0;
    g_rec.box = boxes;
    g_rec.max = boxes ? max : 0;
    g_rec.n = 0;
    g_rec.on = true;
    if (clip)
        clip_walk(s, st, x, y, 0, w, h);
    else
        draw_walk(s, st, x, y, 0);
    g_rec.on = false;
    return g_rec.n;
}
