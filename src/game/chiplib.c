/* The Chip Grid Library's files: see chiplib.h. A PC port mod feature. */
#include "chiplib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "pgchip_edit.h"
#include "portable.h"

static char g_dir[1024];
static ChipLibEntry *g_list;
static int g_count, g_cap;

void chiplib_set_dir(const char *dir)
{
    if (!dir || !*dir) {
        g_dir[0] = 0;
        return;
    }
    size_t n = strlen(dir);
    bool sep = dir[n - 1] == '/' || dir[n - 1] == '\\';
    snprintf(g_dir, sizeof g_dir, "%s%s", dir, sep ? "" : "/");
}

const char *chiplib_dir(void)
{
    if (!g_dir[0]) {
        char buf[1000];
        portable_data_path("chip-library", buf, sizeof buf);
        chiplib_set_dir(buf);
    }
    return g_dir;
}

int chiplib_count(void) { return g_count; }

ChipLibEntry *chiplib_get(int i) { return i >= 0 && i < g_count ? &g_list[i] : NULL; }

int chiplib_index_of_number(int number)
{
    for (int i = 0; i < g_count; i++)
        if (g_list[i].number == number)
            return i;
    return -1;
}

int chiplib_capacity(const SoftwareDataBase *sw)
{
    switch (sw->width[0]) {
    case 4: return 16;
    case 6: return 36;
    case 10: return 100;
    case 15: return 323;
    default: return 0;
    }
}

int chiplib_count_chips(const SoftwareDataBase *sw, int counts[CHIPLIB_KINDS], bool *subs_used)
{
    int total = 0;
    bool subs = false;
    for (int k = 0; k < CHIPLIB_KINDS; k++)
        counts[k] = 0;
    for (int p = 0; p < PGCHIP_PROGRAM_MAX; p++) {
        PgChipArea a = pgchip_area((SoftwareDataBase *)sw, p);
        for (int i = 0; i < a.width * a.width; i++) {
            const PgChipCommand *c = &a.chips[i];
            if (!pgchip_is_chip(c))
                continue;
            int k = pgchip_kind(pgchip_type(c));
            if (k >= 0 && k < CHIPLIB_KINDS)
                counts[k]++;
            total++;
            if (p)
                subs = true;
        }
    }
    if (subs_used)
        *subs_used = subs;
    return total;
}

static void refresh(ChipLibEntry *e)
{
    e->capacity = chiplib_capacity(&e->sw);
    e->total = chiplib_count_chips(&e->sw, e->counts, &e->subs_used);
    if (!e->note)
        e->note = SDL_strdup("");
}

void chiplib_free_entry(ChipLibEntry *e)
{
    SDL_free(e->note);
    e->note = NULL;
}

/* ---- text ---- */

/* A growing string. */
typedef struct { char *s; size_t len, cap; } Str;

static void put(Str *b, const char *t, size_t n)
{
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (b->len + n + 1 > cap)
            cap *= 2;
        b->s = SDL_realloc(b->s, cap);
        b->cap = cap;
    }
    memcpy(b->s + b->len, t, n);
    b->len += n;
    b->s[b->len] = 0;
}

static void puts_(Str *b, const char *t) { put(b, t, strlen(t)); }

/* A one-line value: line breaks become spaces. */
static void put_value(Str *b, const char *key, const char *v)
{
    puts_(b, key);
    puts_(b, ": ");
    for (const char *p = v; *p; p++)
        put(b, *p == '\r' || *p == '\n' ? " " : p, 1);
    puts_(b, "\n");
}

char *chiplib_format(const ChipLibEntry *e)
{
    Str b = {0};
    char line[160];
    puts_(&b, "CHEXA CHIP GRID 1\n");
    snprintf(line, sizeof line, "number: %d\n", e->number);
    puts_(&b, line);
    put_value(&b, "name", e->name);
    put_value(&b, "saved", e->saved);
    put_value(&b, "source", e->source);
    snprintf(line, sizeof line, "capacity: %d\n", chiplib_capacity(&e->sw));
    puts_(&b, line);
    puts_(&b, "program:\n");
    const uint8_t *p = (const uint8_t *)&e->sw;
    for (size_t i = 0; i < sizeof e->sw; i += 32) {
        size_t n = sizeof e->sw - i < 32 ? sizeof e->sw - i : 32, k = 0;
        for (size_t j = 0; j < n; j++)
            k += (size_t)snprintf(line + k, sizeof line - k, "%02x", p[i + j]);
        line[k++] = '\n';
        put(&b, line, k);
    }
    puts_(&b, "note:\n");
    if (e->note)
        puts_(&b, e->note);
    return b.s;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

static void copy_value(char *out, size_t n, const char *v, size_t len)
{
    if (len >= n)
        len = n - 1;
    memcpy(out, v, len);
    out[len] = 0;
}

bool chiplib_parse(const char *text, ChipLibEntry *e)
{
    memset(e, 0, sizeof *e);
    if (strncmp(text, "CHEXA CHIP GRID", 15) != 0)
        return false;
    const char *s = strchr(text, '\n');
    bool program = false, have_program = false;
    size_t got = 0;
    uint8_t *dst = (uint8_t *)&e->sw;
    while (s && *s) {
        s++; /* past the '\n' */
        const char *end = strchr(s, '\n');
        size_t len = end ? (size_t)(end - s) : strlen(s);
        if (len && s[len - 1] == '\r')
            len--;
        if (len == 5 && !strncmp(s, "note:", 5)) {
            /* the rest of the file, "\r\n" made "\n" */
            const char *n = end ? end + 1 : s + len;
            Str b = {0};
            put(&b, "", 0);
            for (; *n; n++)
                if (*n != '\r')
                    put(&b, n, 1);
            e->note = b.s;
            break;
        }
        if (program) {
            const char *colon = memchr(s, ':', len);
            if (!colon) {
                for (size_t i = 0; i + 1 < len && got < sizeof e->sw; i += 2) {
                    int hi = hexval(s[i]), lo = hexval(s[i + 1]);
                    if (hi < 0 || lo < 0)
                        return false;
                    dst[got++] = (uint8_t)(hi << 4 | lo);
                }
                s = end;
                continue;
            }
            program = false;
        }
        const char *colon = memchr(s, ':', len);
        if (colon) {
            size_t klen = (size_t)(colon - s);
            const char *v = colon + 1;
            while (v < s + len && *v == ' ')
                v++;
            size_t vlen = (size_t)(s + len - v);
            if (klen == 6 && !strncmp(s, "number", 6))
                e->number = atoi(v);
            else if (klen == 4 && !strncmp(s, "name", 4))
                copy_value(e->name, sizeof e->name, v, vlen);
            else if (klen == 5 && !strncmp(s, "saved", 5))
                copy_value(e->saved, sizeof e->saved, v, vlen);
            else if (klen == 6 && !strncmp(s, "source", 6))
                copy_value(e->source, sizeof e->source, v, vlen);
            else if (klen == 7 && !strncmp(s, "program", 7))
                program = have_program = true;
        }
        s = end;
    }
    if (!have_program || got != sizeof e->sw || e->number <= 0) {
        chiplib_free_entry(e);
        return false;
    }
    pgchip_normalize(&e->sw);
    refresh(e);
    return true;
}

/* ---- files ---- */

static void file_path(int number, char *out, size_t n)
{
    snprintf(out, n, "%sgrid-%04d.txt", chiplib_dir(), number);
}

static bool make_dir(void)
{
    const char *d = chiplib_dir();
    char buf[1024];
    snprintf(buf, sizeof buf, "%s", d);
    size_t n = strlen(buf);
    if (n && (buf[n - 1] == '/' || buf[n - 1] == '\\'))
        buf[n - 1] = 0;
    SDL_PathInfo info;
    if (SDL_GetPathInfo(buf, &info))
        return info.type == SDL_PATHTYPE_DIRECTORY;
    if (!SDL_CreateDirectory(buf)) {
        SDL_Log("[chiplib] can't make %s: %s", buf, SDL_GetError());
        return false;
    }
    return true;
}

static int by_number(const void *a, const void *b)
{
    return ((const ChipLibEntry *)a)->number - ((const ChipLibEntry *)b)->number;
}

static ChipLibEntry *push(void)
{
    if (g_count == g_cap) {
        g_cap = g_cap ? g_cap * 2 : 32;
        g_list = SDL_realloc(g_list, (size_t)g_cap * sizeof *g_list);
    }
    return &g_list[g_count++];
}

static SDL_EnumerationResult SDLCALL found(void *user, const char *dir, const char *name)
{
    (void)user;
    int number;
    char tail[8];
    if (g_count >= CHIPLIB_MAX || sscanf(name, "grid-%d.%7s", &number, tail) != 2 || strcmp(tail, "txt") != 0)
        return SDL_ENUM_CONTINUE;
    char path[1200];
    snprintf(path, sizeof path, "%s%s", dir, name);
    size_t size = 0;
    char *text = SDL_LoadFile(path, &size);
    if (!text)
        return SDL_ENUM_CONTINUE;
    ChipLibEntry e;
    if (chiplib_parse(text, &e)) {
        if (chiplib_index_of_number(e.number) >= 0) {
            SDL_Log("[chiplib] %s: number %d is used twice, skipped", name, e.number);
            chiplib_free_entry(&e);
        } else {
            *push() = e;
        }
    } else {
        SDL_Log("[chiplib] %s isn't a chip grid file, skipped", name);
    }
    SDL_free(text);
    return SDL_ENUM_CONTINUE;
}

int chiplib_load(void)
{
    for (int i = 0; i < g_count; i++)
        chiplib_free_entry(&g_list[i]);
    g_count = 0;
    const char *d = chiplib_dir();
    SDL_PathInfo info;
    if (SDL_GetPathInfo(d, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
        SDL_EnumerateDirectory(d, found, NULL);
    qsort(g_list, (size_t)g_count, sizeof *g_list, by_number);
    SDL_Log("[chiplib] %d chip grid%s in %s", g_count, g_count == 1 ? "" : "s", d);
    return g_count;
}

bool chiplib_write(int i)
{
    ChipLibEntry *e = chiplib_get(i);
    if (!e || !make_dir())
        return false;
    char path[1200], tmp[1210];
    file_path(e->number, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.new", path);
    char *text = chiplib_format(e);
    bool ok = text && SDL_SaveFile(tmp, text, strlen(text));
    SDL_free(text);
    if (ok) { /* written whole before it replaces the old file */
        SDL_RemovePath(path);
        ok = SDL_RenamePath(tmp, path);
    }
    if (!ok)
        SDL_Log("[chiplib] can't write %s: %s", path, SDL_GetError());
    return ok;
}

static void stamp(ChipLibEntry *e, const char *source)
{
    SDL_Time now;
    SDL_DateTime dt;
    if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &dt, true))
        snprintf(e->saved, sizeof e->saved, "%04d-%02d-%02d %02d:%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute);
    else
        e->saved[0] = 0;
    snprintf(e->source, sizeof e->source, "%s", source ? source : "");
}

int chiplib_add(const SoftwareDataBase *sw, const char *name, const char *source)
{
    if (g_count >= CHIPLIB_MAX)
        return -1;
    int number = 1;
    for (int i = 0; i < g_count; i++)
        if (g_list[i].number >= number)
            number = g_list[i].number + 1;
    /* the next number after the highest; past any file of that name that wasn't read
     * (not a grid file, or past CHIPLIB_MAX), so nothing is overwritten */
    char path[1200];
    for (;;) {
        file_path(number, path, sizeof path);
        if (!SDL_GetPathInfo(path, NULL))
            break;
        number++;
    }
    ChipLibEntry *e = push();
    memset(e, 0, sizeof *e);
    e->number = number;
    snprintf(e->name, sizeof e->name, "%s", name);
    e->sw = *sw;
    stamp(e, source);
    refresh(e);
    int i = g_count - 1;
    if (!chiplib_write(i)) {
        chiplib_free_entry(e);
        g_count--;
        return -1;
    }
    SDL_Log("[chiplib] saved #%d \"%s\" (%dc, %d chips)", e->number, e->name, e->capacity, e->total);
    return i;
}

bool chiplib_overwrite(int i, const SoftwareDataBase *sw, const char *source)
{
    ChipLibEntry *e = chiplib_get(i);
    if (!e)
        return false;
    e->sw = *sw;
    stamp(e, source);
    refresh(e);
    return chiplib_write(i);
}

void chiplib_set_note(int i, const char *note)
{
    ChipLibEntry *e = chiplib_get(i);
    if (!e)
        return;
    SDL_free(e->note);
    e->note = SDL_strdup(note ? note : "");
}

void chiplib_set_name(int i, const char *name)
{
    ChipLibEntry *e = chiplib_get(i);
    if (e)
        snprintf(e->name, sizeof e->name, "%s", name ? name : "");
}

bool chiplib_remove(int i)
{
    ChipLibEntry *e = chiplib_get(i);
    if (!e)
        return false;
    char path[1200];
    file_path(e->number, path, sizeof path);
    if (!SDL_RemovePath(path)) {
        SDL_Log("[chiplib] can't delete %s: %s", path, SDL_GetError());
        return false;
    }
    SDL_Log("[chiplib] deleted #%d \"%s\"", e->number, e->name);
    chiplib_free_entry(e);
    memmove(&g_list[i], &g_list[i + 1], (size_t)(g_count - i - 1) * sizeof *g_list);
    g_count--;
    return true;
}
