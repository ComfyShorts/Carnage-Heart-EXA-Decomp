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

static char g_dir[1100];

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
    static char dir[1100];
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
