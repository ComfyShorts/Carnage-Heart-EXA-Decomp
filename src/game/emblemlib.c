/* The Emblem Library's files: see emblemlib.h. A PC port mod feature. */
#include "emblemlib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "portable.h"
#include "psp_shim.h"

#define HEADER 0x36
#define MARK0 'C' /* the file header's reserved bytes (offset 6): the port's own file */
#define MARK1 'H'

static char g_dir[1104];

void emblemlib_set_dir(const char *dir)
{
    if (!dir || !*dir) {
        g_dir[0] = 0;
        return;
    }
    size_t n = strlen(dir);
    bool sep = dir[n - 1] == '/' || dir[n - 1] == '\\';
    snprintf(g_dir, sizeof g_dir, "%s%s", dir, sep ? "" : "/");
}

const char *emblemlib_dir(void)
{
    if (g_dir[0])
        return g_dir;
    /* Not kept: a memory stick folder can be mounted after the first call. */
    static char dir[1104];
    char host[1100];
    if (psp_io_host_path("ms0:/PICTURE/CHE", host, sizeof host))
        snprintf(dir, sizeof dir, "%s/", host);
    else {
        portable_data_path("emblem-library", host, sizeof host);
        size_t n = strlen(host);
        bool sep = n && (host[n - 1] == '/' || host[n - 1] == '\\');
        snprintf(dir, sizeof dir, "%s%s", host, sep ? "" : "/");
    }
    return dir;
}

#define U16(o) ((uint32_t)f[o] | (uint32_t)f[(o) + 1] << 8)
#define U32(o) (U16(o) | U16((o) + 2) << 16)

bool emblemlib_parse(const uint8_t *f, size_t size, uint8_t *pix, uint8_t *pal)
{
    if (size < HEADER + EMBLEMLIB_COLORS * 4 || f[0] != 'B' || f[1] != 'M')
        return false;
    uint32_t bits = U32(10);
    if ((int32_t)U32(18) != EMBLEMLIB_W || (int32_t)U32(22) != EMBLEMLIB_W || U16(28) != 4 || U32(30) != 0 ||
        (size_t)bits + EMBLEMLIB_PIXELS > size)
        return false;
    bool ours = f[6] == MARK0 && f[7] == MARK1;
    for (int r = 0; r < EMBLEMLIB_W; r++)
        for (int b = 0; b < EMBLEMLIB_W / 2; b++) {
            uint8_t v = f[bits + (EMBLEMLIB_W - 1 - r) * 16 + b];
            pix[r * 16 + b] = (uint8_t)(v >> 4 | v << 4);
        }
    for (int i = 0; i < EMBLEMLIB_COLORS; i++) {
        pal[4 * i] = f[HEADER + 4 * i + 2];
        pal[4 * i + 1] = f[HEADER + 4 * i + 1];
        pal[4 * i + 2] = f[HEADER + 4 * i];
        pal[4 * i + 3] = ours ? f[HEADER + 4 * i + 3] : 0xFF;
    }
    return true;
}

#undef U16
#undef U32

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v);
    put16(p + 2, v >> 16);
}

void emblemlib_format(const uint8_t *pix, const uint8_t *pal, uint8_t *out)
{
    memset(out, 0, EMBLEMLIB_BMP_SIZE);
    uint32_t bits = HEADER + EMBLEMLIB_COLORS * 4;
    out[0] = 'B';
    out[1] = 'M';
    put32(out + 2, EMBLEMLIB_BMP_SIZE);
    out[6] = MARK0;
    out[7] = MARK1;
    put32(out + 10, bits);
    put32(out + 14, 40); /* BITMAPINFOHEADER */
    put32(out + 18, EMBLEMLIB_W);
    put32(out + 22, EMBLEMLIB_W);
    put16(out + 26, 1);
    put16(out + 28, 4);
    put32(out + 30, 0); /* BI_RGB */
    put32(out + 34, EMBLEMLIB_PIXELS);
    put32(out + 38, 2835); /* 72 dpi */
    put32(out + 42, 2835);
    put32(out + 46, EMBLEMLIB_COLORS);
    for (int i = 0; i < EMBLEMLIB_COLORS; i++) {
        out[HEADER + 4 * i] = pal[4 * i + 2];
        out[HEADER + 4 * i + 1] = pal[4 * i + 1];
        out[HEADER + 4 * i + 2] = pal[4 * i];
        out[HEADER + 4 * i + 3] = pal[4 * i + 3];
    }
    for (int r = 0; r < EMBLEMLIB_W; r++)
        for (int b = 0; b < EMBLEMLIB_W / 2; b++) {
            uint8_t v = pix[r * 16 + b];
            out[bits + (EMBLEMLIB_W - 1 - r) * 16 + b] = (uint8_t)(v >> 4 | v << 4);
        }
}

typedef struct {
    char (*names)[EMBLEMLIB_NAME_MAX];
    int max, n;
} ListJob;

static SDL_EnumerationResult found(void *ctx, const char *dir, const char *name)
{
    (void)dir;
    ListJob *j = ctx;
    size_t len = strlen(name);
    if (len < 5 || len >= EMBLEMLIB_NAME_MAX || SDL_strcasecmp(name + len - 4, ".bmp") != 0)
        return SDL_ENUM_CONTINUE;
    if (j->n >= j->max)
        return SDL_ENUM_SUCCESS;
    memcpy(j->names[j->n++], name, len + 1);
    return SDL_ENUM_CONTINUE;
}

static int by_name(const void *a, const void *b)
{
    return SDL_strcasecmp((const char *)a, (const char *)b);
}

int emblemlib_list(char (*names)[EMBLEMLIB_NAME_MAX], int max)
{
    ListJob j = {names, max, 0};
    const char *dir = emblemlib_dir();
    if (max < 1 || !SDL_GetPathInfo(dir, NULL))
        return 0;
    SDL_EnumerateDirectory(dir, found, &j);
    qsort(names, (size_t)j.n, EMBLEMLIB_NAME_MAX, by_name);
    return j.n;
}

bool emblemlib_read(const char *name, uint8_t *pix, uint8_t *pal)
{
    char path[1400];
    snprintf(path, sizeof path, "%s%s", emblemlib_dir(), name);
    size_t size = 0;
    uint8_t *f = SDL_LoadFile(path, &size);
    bool ok = f && size < 0x100000 && emblemlib_parse(f, size, pix, pal);
    if (!ok)
        SDL_Log("[emblem library] %s isn't a 32 x 32 16-colour BMP", path);
    SDL_free(f);
    return ok;
}

bool emblemlib_save(const uint8_t *pix, const uint8_t *pal, char *name_out, size_t name_size)
{
    const char *dir = emblemlib_dir();
    if (!SDL_GetPathInfo(dir, NULL) && !SDL_CreateDirectory(dir)) {
        SDL_Log("[emblem library] can't make the folder %s: %s", dir, SDL_GetError());
        return false;
    }
    char path[1400];
    for (int n = 1; n <= 9999; n++) {
        char name[32];
        snprintf(name, sizeof name, "emblem-%04d.bmp", n);
        snprintf(path, sizeof path, "%s%s", dir, name);
        if (SDL_GetPathInfo(path, NULL))
            continue;
        uint8_t buf[EMBLEMLIB_BMP_SIZE];
        emblemlib_format(pix, pal, buf);
        if (!SDL_SaveFile(path, buf, sizeof buf)) {
            SDL_Log("[emblem library] can't write %s: %s", path, SDL_GetError());
            return false;
        }
        SDL_Log("[emblem library] saved %s", path);
        if (name_out)
            snprintf(name_out, name_size, "%s", name);
        return true;
    }
    SDL_Log("[emblem library] %s is full (emblem-9999.bmp exists)", dir);
    return false;
}

bool emblemlib_delete(const char *name)
{
    if (!name || !*name || strchr(name, '/') || strchr(name, '\\') || strstr(name, ".."))
        return false;
    char path[1400];
    snprintf(path, sizeof path, "%s%s", emblemlib_dir(), name);
    if (!SDL_GetPathInfo(path, NULL)) { /* SDL_RemovePath calls a missing file removed */
        SDL_Log("[emblem library] can't delete %s: it isn't there", path);
        return false;
    }
    if (!SDL_RemovePath(path)) {
        SDL_Log("[emblem library] can't delete %s: %s", path, SDL_GetError());
        return false;
    }
    SDL_Log("[emblem library] deleted %s", path);
    return true;
}

/* ---- importing a picture from the PC (port feature) ---- */

typedef struct {
    int lo, hi; /* a range of the colour list */
} Box;

/* The colours' channel with the widest spread in [lo, hi). */
static int widest(const uint8_t (*c)[3], int lo, int hi, int *spread)
{
    int best = 0, bs = -1;
    for (int k = 0; k < 3; k++) {
        int mn = 255, mx = 0;
        for (int i = lo; i < hi; i++) {
            mn = c[i][k] < mn ? c[i][k] : mn;
            mx = c[i][k] > mx ? c[i][k] : mx;
        }
        if (mx - mn > bs)
            bs = mx - mn, best = k;
    }
    *spread = bs;
    return best;
}

static int g_sort_key;
static int by_channel(const void *a, const void *b)
{
    return ((const uint8_t *)a)[g_sort_key] - ((const uint8_t *)b)[g_sort_key];
}

/* Median cut: up to `want` boxes over the n colours (one per opaque pixel, so a colour
 * many pixels use weighs more), each box's average a palette colour. */
static int median_cut(uint8_t (*c)[3], int n, int want, uint8_t (*out)[3])
{
    Box boxes[EMBLEMLIB_COLORS];
    int nb = 1;
    boxes[0] = (Box){0, n};
    while (nb < want) {
        int pick = -1, ps = 0, pk = 0;
        for (int b = 0; b < nb; b++) {
            if (boxes[b].hi - boxes[b].lo < 2)
                continue;
            int s, k = widest((const uint8_t (*)[3])c, boxes[b].lo, boxes[b].hi, &s);
            if (s > ps)
                ps = s, pick = b, pk = k;
        }
        if (pick < 0)
            break;
        Box *bx = &boxes[pick];
        g_sort_key = pk;
        qsort(c + bx->lo, (size_t)(bx->hi - bx->lo), 3, by_channel);
        int mid = (bx->lo + bx->hi) / 2;
        boxes[nb++] = (Box){mid, bx->hi};
        bx->hi = mid;
    }
    for (int b = 0; b < nb; b++) {
        int sum[3] = {0, 0, 0}, cnt = boxes[b].hi - boxes[b].lo;
        for (int i = boxes[b].lo; i < boxes[b].hi; i++)
            for (int k = 0; k < 3; k++)
                sum[k] += c[i][k];
        for (int k = 0; k < 3; k++)
            out[b][k] = (uint8_t)((sum[k] + cnt / 2) / (cnt ? cnt : 1));
    }
    return nb;
}

void emblemlib_from_rgba(const uint8_t *rgba, int w, int h, uint8_t *pix, uint8_t *pal)
{
    enum { W = EMBLEMLIB_W, N = W * W };
    static uint8_t px[N][4]; /* the picture fitted to 32 x 32 */
    memset(px, 0, sizeof px);
    /* fit: the longer side to 32, the shape kept, centred; each target pixel the
     * average of the source area it covers (alpha-weighted colour) */
    int tw = w >= h ? W : (w * W + h / 2) / h, th = h >= w ? W : (h * W + w / 2) / w;
    tw = tw < 1 ? 1 : tw;
    th = th < 1 ? 1 : th;
    int ox = (W - tw) / 2, oy = (W - th) / 2;
    for (int y = 0; y < th; y++)
        for (int x = 0; x < tw; x++) {
            int x0 = x * w / tw, x1 = (x + 1) * w / tw, y0 = y * h / th, y1 = (y + 1) * h / th;
            x1 = x1 > x0 ? x1 : x0 + 1;
            y1 = y1 > y0 ? y1 : y0 + 1;
            double r = 0, g = 0, b = 0, a = 0;
            int cnt = 0;
            for (int sy = y0; sy < y1 && sy < h; sy++)
                for (int sx = x0; sx < x1 && sx < w; sx++) {
                    const uint8_t *s = rgba + 4 * ((size_t)sy * (size_t)w + (size_t)sx);
                    r += s[0] * (double)s[3];
                    g += s[1] * (double)s[3];
                    b += s[2] * (double)s[3];
                    a += s[3];
                    cnt++;
                }
            uint8_t *d = px[(oy + y) * W + ox + x];
            if (a > 0) {
                d[0] = (uint8_t)(r / a + 0.5);
                d[1] = (uint8_t)(g / a + 0.5);
                d[2] = (uint8_t)(b / a + 0.5);
            }
            d[3] = (uint8_t)(a / (cnt ? cnt : 1) + 0.5);
        }
    /* transparent pixels (alpha under half) share entry 0, clear; the rest get the
     * other entries (all 16 when nothing is clear) */
    static uint8_t cols[N][3];
    int n = 0;
    bool clear = false;
    for (int i = 0; i < N; i++) {
        if (px[i][3] < 0x80)
            clear = true;
        else
            memcpy(cols[n++], px[i], 3);
    }
    int first = clear ? 1 : 0, budget = EMBLEMLIB_COLORS - first;
    uint8_t found[EMBLEMLIB_COLORS][3];
    int nf = 0;
    bool exact = true;
    for (int i = 0; i < n && exact; i++) { /* few enough colours: kept as they are */
        int j = 0;
        while (j < nf && memcmp(found[j], cols[i], 3))
            j++;
        if (j == nf) {
            if (nf == budget)
                exact = false;
            else
                memcpy(found[nf++], cols[i], 3);
        }
    }
    if (!exact)
        nf = median_cut(cols, n, budget, found);
    memset(pal, 0, EMBLEMLIB_COLORS * 4);
    for (int j = 0; j < nf; j++) {
        memcpy(pal + 4 * (first + j), found[j], 3);
        pal[4 * (first + j) + 3] = 0xFF;
    }
    for (int j = first + nf; j < EMBLEMLIB_COLORS; j++) /* unused entries: solid black */
        pal[4 * j + 3] = 0xFF;
    memset(pix, 0, EMBLEMLIB_PIXELS);
    for (int i = 0; i < N; i++) {
        int best = 0;
        if (px[i][3] >= 0x80) {
            long bd = -1;
            for (int j = 0; j < nf; j++) {
                long dr = px[i][0] - found[j][0], dg = px[i][1] - found[j][1], db = px[i][2] - found[j][2];
                long d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                if (bd < 0 || d < bd)
                    bd = d, best = first + j;
            }
        }
        pix[i / 2] |= (uint8_t)(i & 1 ? best << 4 : best);
    }
}

bool emblemlib_import(const char *path, uint8_t *pix, uint8_t *pal)
{
    SDL_Surface *s = SDL_LoadSurface(path);
    if (!s) {
        SDL_Log("[emblem library] can't read %s: %s", path, SDL_GetError());
        return false;
    }
    SDL_Surface *c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(s);
    if (!c || c->w < 1 || c->h < 1 || c->w > 8192 || c->h > 8192) {
        SDL_Log("[emblem library] can't use %s", path);
        SDL_DestroySurface(c);
        return false;
    }
    uint8_t *rgba = SDL_malloc((size_t)c->w * (size_t)c->h * 4);
    for (int y = 0; y < c->h; y++)
        memcpy(rgba + (size_t)y * (size_t)c->w * 4, (const uint8_t *)c->pixels + (size_t)y * (size_t)c->pitch,
               (size_t)c->w * 4);
    SDL_Log("[emblem library] importing %s (%d x %d)", path, c->w, c->h);
    emblemlib_from_rgba(rgba, c->w, c->h, pix, pal);
    SDL_free(rgba);
    SDL_DestroySurface(c);
    return true;
}
