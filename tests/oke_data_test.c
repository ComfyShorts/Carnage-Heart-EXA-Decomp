/* OKE EDIT's OKE data (oke_data.c): reads every body file on the disc and writes it
 * back as WRITE does (FUN_0885baa4), then compares the text with the disc's. Needs the
 * EBOOT (orig/EBOOT.elf) and the disc (--disc or CHEXA_DISC); exits 77 without them.
 * With -v it prints each body's result and the first line that differs. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gamedata.h"
#include "heap.h"
#include "oke_data.h"
#include "oke_script.h"
#include "psp_shim.h"

static int fails;
static bool verbose;

static void check(bool ok, const char *what)
{
    if (!ok)
        fails++;
    if (!ok || verbose)
        printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

/* The next line of s (NUL-free text with "\n" ends) */
static const char *line_end(const char *s) { return s + strcspn(s, "\n"); }

/* Compares a and b line by line from "!BODY" on (some of the disc's files list six
 * WEAPON lines under !EQUIPMENT where the game writes five). Returns the line
 * number (1-based, in b) of the first difference, 0 when they match. */
static int compare_after_equipment(const char *a, const char *b, char *what, size_t cap)
{
    const char *pa = strstr(a, "!BODY\n"), *pb = strstr(b, "!BODY\n");
    if (!pa || !pb) {
        snprintf(what, cap, "no !BODY");
        return -1;
    }
    int line = 1;
    for (const char *c = b; c < pb; c++)
        line += *c == '\n';
    while (*pa || *pb) {
        const char *ea = line_end(pa), *eb = line_end(pb);
        if (ea - pa != eb - pb || memcmp(pa, pb, (size_t)(ea - pa))) {
            snprintf(what, cap, "line %d: written \"%.*s\", disc \"%.*s\"", line, (int)(ea - pa), pa, (int)(eb - pb), pb);
            return line;
        }
        pa = *ea ? ea + 1 : ea;
        pb = *eb ? eb + 1 : eb;
        line++;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *elf = "orig/EBOOT.elf", *disc = getenv("CHEXA_DISC");
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
        else if (!strcmp(argv[i], "--disc") && i + 1 < argc)
            disc = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = true;
    }
    if (!gamedata_open(elf)) {
        printf("skip  no EBOOT at %s\n", elf);
        return 77;
    }
    if (!disc || !psp_io_mount_disc(disc)) {
        printf("skip  no disc (--disc / CHEXA_DISC)\n");
        return 77;
    }
    static uint8_t heap_mem[8 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    OkeData *d = SDL_malloc(sizeof *d);
    static const int ones[5] = {1, 1, 1, 1, 1};
    int read = 0, same = 0, whole = 0;
    char what[512], msg[700];
    for (int body = 0; body <= 0x24; body++) {
        long size = 0;
        char *text = oke_file_text(body, &size);
        if (!text)
            continue;
        read++;
        char *copy = SDL_strdup(text);
        oke_data_reset(d, body, 0, 0xFF006464u, 0xFF640064u, 2, ones);
        oke_data_parse(d, copy);
        size_t len = 0;
        char *out = oke_data_write(d, &len);
        int diff = out ? compare_after_equipment(out, text, what, sizeof what) : -1;
        /* !PAINTCOLOR, before !EQUIPMENT, is written the same too */
        const char *ea = out ? strstr(out, "!EQUIPMENT\n") : NULL, *eb = strstr(text, "!EQUIPMENT\n");
        snprintf(msg, sizeof msg, "body %d: !PAINTCOLOR written the same", body);
        check(ea && eb && ea - out == eb - text && !memcmp(out, text, (size_t)(ea - out)), msg);
        if (out && len == (size_t)size && !memcmp(out, text, len))
            whole++;
        if (!diff)
            same++;
        snprintf(msg, sizeof msg, "body %d: written %zu bytes, disc %ld; from !BODY on %s", body, len, size,
                 diff ? what : "the same");
        check(diff == 0, msg);
        /* reading what was written gives the same data */
        if (out) {
            OkeData *e = SDL_malloc(sizeof *e);
            oke_data_reset(e, body, 0, 0, 0, 0, ones);
            oke_data_parse(e, out);
            size_t len2 = 0;
            char *out2 = oke_data_write(e, &len2);
            char *again = oke_data_write(d, NULL);
            snprintf(msg, sizeof msg, "body %d: reading the written text and writing again gives the same text", body);
            check(out2 && again && len2 == len && !memcmp(out2, again, len), msg);
            SDL_free(out2);
            SDL_free(again);
            SDL_free(e);
        }
        if (body == 0 && out) {
            check(d->main == 0xFF305858u && d->specular == 1 && d->weapons[0] == 4 && d->weapons[4] == 60,
                  "OT2: the paint and the first five weapons");
            check(d->b.n_parts > 0 && d->pose[0].n_bones > 0, "OT2: parts and a first pose");
        }
        SDL_free(out);
        SDL_free(copy);
        SDL_free(text);
    }
    check(read == 0x25, "all 37 body files read");
    printf("%d of %d body files written back the same from !BODY on, %d of them whole\n", same, read, whole);
    SDL_free(d);
    if (fails)
        printf("%d failed\n", fails);
    return fails ? 1 : 0;
}
