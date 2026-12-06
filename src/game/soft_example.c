/* See soft_example.h. Hand-written from CLectureSampleAnswers: the .conf reader's
 * callback FUN_08933064 (the section test FUN_089332dc: COMMON 0, ANSWER 1; [COMMON]'s
 * path kept 0x40 long), the value copy FUN_0893338c (a value's "\n" becomes a line
 * break; Shift-JIS pairs are copied as they are) and the load FUN_08932f30 (path +
 * file, exactly 0x1EC0 bytes). */
#include "soft_example.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "packfile.h"

#define CONF "preset/lecture/answers.conf"

static struct {
    bool loaded;
    char path[0x41];
    SoftExample e[EXAMPLE_MAX];
    int n;
} g;

static bool sjis_lead(unsigned char c)
{
    return (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC);
}

/* FUN_0893338c: the value with "\n" as a line break, cut to cap - 1. */
static void copy_value(char *dst, size_t cap, const char *v, size_t len)
{
    size_t o = 0;
    for (size_t i = 0; i < len && o + 1 < cap; i++) {
        unsigned char c = (unsigned char)v[i];
        if (sjis_lead(c) && i + 1 < len) {
            if (o + 2 >= cap)
                break;
            dst[o++] = (char)c;
            dst[o++] = v[++i];
        } else if (c == '\\' && i + 1 < len && v[i + 1] == 'n') {
            dst[o++] = '\n';
            i++;
        } else {
            dst[o++] = (char)c;
        }
    }
    dst[o] = 0;
}

int soft_example_parse(const char *text, long len)
{
    g.n = 0;
    g.path[0] = 0;
    int section = -1; /* 0 COMMON, 1 ANSWER */
    SoftExample *cur = NULL;
    const char *p = text, *end = text + len;
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        const char *line_end = eol ? eol : end;
        const char *q = p;
        p = eol ? eol + 1 : end;
        while (q < line_end && (*q == ' ' || *q == '\t'))
            q++;
        const char *e = line_end;
        while (e > q && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t'))
            e--;
        if (q == e || *q == '#')
            continue;
        if (*q == '[') {
            const char *close = memchr(q, ']', (size_t)(e - q));
            size_t n = close ? (size_t)(close - q - 1) : 0;
            if (n == 6 && !memcmp(q + 1, "COMMON", 6))
                section = 0;
            else if (n == 6 && !memcmp(q + 1, "ANSWER", 6))
                section = 1;
            else
                section = -1;
            cur = NULL;
            if (section == 1 && g.n < EXAMPLE_MAX) { /* a new answer (FUN_08933508: -1s) */
                cur = &g.e[g.n++];
                memset(cur, 0, sizeof *cur);
                cur->lecture = -1;
                cur->copy_type = -1;
            }
            continue;
        }
        const char *eq = memchr(q, '=', (size_t)(e - q));
        if (!eq)
            continue;
        const char *ke = eq;
        while (ke > q && (ke[-1] == ' ' || ke[-1] == '\t'))
            ke--;
        const char *v = eq + 1;
        while (v < e && (*v == ' ' || *v == '\t'))
            v++;
        size_t klen = (size_t)(ke - q), vlen = (size_t)(e - v);
#define KEY(s) (klen == sizeof(s) - 1 && !memcmp(q, s, klen))
        if (section == 0 && KEY("path")) {
            copy_value(g.path, sizeof g.path, v, vlen);
        } else if (section == 1 && cur) {
            char num[16];
            copy_value(num, sizeof num, v, vlen);
            if (KEY("lecture"))
                cur->lecture = atoi(num);
            else if (KEY("copy_type"))
                cur->copy_type = atoi(num);
            else if (KEY("file"))
                copy_value(cur->file, sizeof cur->file, v, vlen);
            else if (KEY("comment"))
                copy_value(cur->comment, sizeof cur->comment, v, vlen);
        }
#undef KEY
    }
    g.loaded = true;
    return g.n;
}

static void load(void)
{
    if (g.loaded)
        return;
    g.loaded = true;
    Pack pack;
    if (pack_open(&pack, "disc0:/PSP_GAME/USRDIR") < 0) {
        SDL_Log("[example] can't open the pack");
        return;
    }
    const PackEntry *e = pack_find(&pack, CONF);
    static char text[0x4000];
    long n = e ? pack_read(&pack, e, text, sizeof text - 1) : -1;
    pack_close(&pack);
    if (n <= 0) {
        SDL_Log("[example] %s missing", CONF);
        return;
    }
    text[n] = 0;
    soft_example_parse(text, n);
    SDL_Log("[example] %s: %d answers in %s", CONF, g.n, g.path);
}

int soft_example_count(void)
{
    load();
    return g.n;
}

const SoftExample *soft_example_get(int i)
{
    load();
    return i >= 0 && i < g.n ? &g.e[i] : NULL;
}

bool soft_example_card(const SoftExample *e, OkeDataBase *out)
{
    load();
    /* FUN_08933668: the answer must be valid (FUN_08933630: lecture 0..0x33, copy
     * type 0..2); the path and file joined with a '/' unless the path ends in one */
    if (!e || e->lecture < 0 || e->lecture >= 0x34 || e->copy_type < 0 || e->copy_type > 2)
        return false;
    char path[0x101];
    size_t pl = strlen(g.path);
    snprintf(path, sizeof path, pl && g.path[pl - 1] == '/' ? "%s%s" : "%s/%s", g.path, e->file);
    Pack pack;
    if (pack_open(&pack, "disc0:/PSP_GAME/USRDIR") < 0)
        return false;
    const PackEntry *pe = pack_find(&pack, path);
    long n = pe ? pack_read(&pack, pe, out, sizeof *out) : -1;
    pack_close(&pack);
    if (n != (long)sizeof *out) {
        SDL_Log("[example] %s: can't be read", path);
        return false;
    }
    return true;
}
