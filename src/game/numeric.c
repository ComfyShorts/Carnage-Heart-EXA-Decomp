/* See numeric.h. Written from CDrawNumeric's code in the export: Initialize
 * FUN_088c3fa4, the defaults FUN_088c3f5c, Draw FUN_088c4814, DrawUnit FUN_088c4610,
 * the digit count FUN_088c3e84. */
#include "numeric.h"

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gamedata.h"
#include "picture.h"
#include "ui.h"

#define PART_NUMERIC 0xDE          /* m_pPictureNumeric */
#define PART_NUMERIC_SELECTED 0xDF /* m_pPictureNumericSelected */
#define UNIT_FILE "parts/bf/sd_tani0.gim"
#define UNIT_TABLE 0x00476F50u /* 0x08c7af50: {u, v, w, h} per unit */
#define UNIT_COUNT 16
#define CELL_W 10
#define CELL_H 12
#define U_POINT 100
#define U_MARK 0x82

static Picture *g_unit, *g_unit_selected;
static bool g_unit_failed;

NumericStyle numeric_style(int digits, int decimals)
{
    return (NumericStyle){.digits = digits, .decimals = decimals, .color = 0xFFFFFFFFu};
}

/* FUN_088c3e84: how many decimal digits n has (1 for 0 and below). */
static int digit_count(int n)
{
    int c = 1;
    while ((n /= 10) >= 1)
        c++;
    return c;
}

static uint32_t with_alpha(uint32_t color, float alpha)
{
    float a = (float)(color >> 24) * alpha;
    if (a < 0.0f)
        a = 0.0f;
    if (a > 255.0f)
        a = 255.0f;
    return (uint32_t)a << 24 | (color & 0x00FFFFFFu);
}

static void cell(Picture *p, int x, int y, int u, uint32_t color)
{
    picture_draw_rect(p, x, y, 0, u, 0, CELL_W, CELL_H, BLEND_ALPHA, color, 0, 0);
}

/* The unit pictures. The game reads the file twice (createPicture FUN_088c420c), and
 * makes the second copy's first 15 palette entries white, keeping their alpha
 * (Initialize). picture_load shares one copy per name, so the white one is made from
 * the file's bytes. */
static void load_units(void)
{
    if (g_unit || g_unit_failed)
        return;
    g_unit = picture_load(UNIT_FILE);
    int32_t size = fileio_file_size(UNIT_FILE);
    uint8_t *bytes = size > 0 ? SDL_malloc((size_t)size) : NULL;
    if (bytes && fileio_read_file(UNIT_FILE, bytes, (uint32_t)size) == size)
        g_unit_selected = picture_from_memory(UNIT_FILE " (selected)", bytes, size);
    SDL_free(bytes);
    if (!g_unit || !g_unit_selected) {
        SDL_Log("[numeric] can't load %s", UNIT_FILE);
        g_unit_failed = true;
        return;
    }
    int n = 0;
    uint32_t *pal = picture_palette_entries(g_unit_selected, 0, &n);
    for (int i = 0; pal && i < n && i < 15; i++)
        pal[i] |= 0x00FFFFFFu;
}

bool numeric_unit_rect(int unit, int *u, int *v, int *w, int *h)
{
    if (unit < 0 || unit >= UNIT_COUNT || !gamedata_available())
        return false;
    uint32_t a = UNIT_TABLE + 16u * (uint32_t)unit;
    *u = (int)gamedata_word(a, 0);
    *v = (int)gamedata_word(a + 4, 0);
    *w = (int)gamedata_word(a + 8, 0);
    *h = (int)gamedata_word(a + 12, 0);
    return *w > 0 && *h > 0;
}

void numeric_draw_unit(int unit, bool selected, int x, int y, float alpha)
{
    int u, v, w, h;
    if (!numeric_unit_rect(unit, &u, &v, &w, &h))
        return;
    load_units();
    Picture *p = selected ? g_unit_selected : g_unit;
    if (!p)
        return;
    picture_draw_rect(p, x, y, 0, u, v, w, h, BLEND_ALPHA, with_alpha(0xFFFFFFFFu, alpha), 0, 0);
}

int numeric_unit_x(const NumericStyle *st, int x)
{
    return st->decimals < 1 ? x + st->digits * CELL_W : x + (st->digits + st->decimals) * CELL_W + CELL_W;
}

void numeric_draw(const NumericStyle *st, float value, int second, int unit, int x, int y, float alpha)
{
    Picture *p = ui_part(st->selected ? PART_NUMERIC_SELECTED : PART_NUMERIC);
    if (!p)
        return;
    uint32_t color = with_alpha(st->color, alpha);
    int n = st->digits, whole = (int)value, have = digit_count(whole);
    int mark = second > 0 ? digit_count(second) + 1 : 0;
    /* the whole part, right-aligned in the cells left of the second number; without
     * leading zeros it stops once every digit is drawn */
    int place = 1;
    for (int i = n - mark - 1, cx = x + i * CELL_W; i >= 0; i--, cx -= CELL_W, place *= 10) {
        cell(p, cx, y, (whole % (place * 10)) / place * CELL_W, color);
        if (!st->zeros && have <= n - i - mark)
            break;
    }
    if (st->decimals > 0) {
        cell(p, x + n * CELL_W, y, U_POINT, color);
        float scale = 10.0f;
        for (int j = 0; j < st->decimals; j++, scale *= 10.0f)
            cell(p, x + (n + j) * CELL_W + CELL_W, y, ((int)(scale * value) % 10) * CELL_W, color);
    }
    if (second > 0) {
        cell(p, x + (n - mark) * CELL_W + 1, y, U_MARK, color);
        place = 1;
        for (int i = n - 1, cx = x + i * CELL_W; i >= 0; i--, cx -= CELL_W, place *= 10) {
            cell(p, cx, y, (second % (place * 10)) / place * CELL_W, color);
            if (mark - 1 <= n - i)
                break;
        }
    }
    numeric_draw_unit(unit, st->selected, numeric_unit_x(st, x), y, alpha);
}

void numeric_release(void)
{
    picture_release(g_unit);
    picture_release(g_unit_selected);
    g_unit = g_unit_selected = NULL;
    g_unit_failed = false;
}
