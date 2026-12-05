/* The portable install (src/platform/portable.c): paths in settings.ini relative to the
 * executable's folder, picked folders stored that way, and the one-time copy of the
 * old per-user folder's files. No window, no game files.
 *
 *   chexa-portable-test */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "portable.h"

static int failures;

#define CHECK(cond, ...)          \
    do {                          \
        if (!(cond)) {            \
            printf("FAIL  ");     \
            failures++;           \
        } else {                  \
            printf("ok    ");     \
        }                         \
        printf(__VA_ARGS__);      \
        printf("\n");             \
    } while (0)

static void resolve(const char *base, bool win, const char *path, const char *want)
{
    char buf[512];
    portable_resolve_in(base, win, path, buf, sizeof buf);
    CHECK(!strcmp(buf, want), "resolve %s \"%s\" in %s: \"%s\" (want \"%s\")", win ? "win" : "posix", path, base, buf,
          want);
}

static void shorten(const char *base, bool win, const char *path, const char *want)
{
    char buf[512];
    portable_shorten_in(base, win, path, buf, sizeof buf);
    CHECK(!strcmp(buf, want), "shorten %s \"%s\" in %s: \"%s\" (want \"%s\")", win ? "win" : "posix", path, base, buf,
          want);
}

static bool write_file(const char *path, const char *text) { return SDL_SaveFile(path, text, strlen(text)); }

int main(void)
{
    const char *wb = "E:\\chexa-pc-windows\\";
    resolve(wb, true, "", "");
    resolve(wb, true, "disc", "E:\\chexa-pc-windows\\disc");
    resolve(wb, true, "data\\saves", "E:\\chexa-pc-windows\\data\\saves");
    resolve(wb, true, "\\psp\\chexa", "E:\\psp\\chexa");
    resolve(wb, true, "C:\\psp\\chexa", "C:\\psp\\chexa");
    resolve(wb, true, "c:/psp/chexa", "c:/psp/chexa");
    resolve(wb, true, "\\\\nas\\games", "\\\\nas\\games");
    resolve("/opt/chexa/", false, "disc", "/opt/chexa/disc");
    resolve("/opt/chexa/", false, "/mnt/c/psp/chexa", "/mnt/c/psp/chexa");

    shorten(wb, true, "E:\\chexa-pc-windows\\disc", "disc");
    shorten(wb, true, "e:/Chexa-PC-Windows/data/saves", "data/saves");
    shorten(wb, true, "E:\\chexa-pc-windows", ".");
    shorten(wb, true, "E:\\chexa-pc-windows\\", ".");
    shorten(wb, true, "E:\\psp\\chexa", "\\psp\\chexa");
    shorten(wb, true, "C:\\psp\\chexa", "C:\\psp\\chexa");
    shorten(wb, true, "E:\\chexa-pc-windows2\\disc", "\\chexa-pc-windows2\\disc");
    shorten("/opt/chexa/", false, "/opt/chexa/disc", "disc");
    shorten("/opt/chexa/", false, "/opt/chexa2/disc", "/opt/chexa2/disc");
    shorten("/opt/chexa/", false, "/OPT/chexa/disc", "/OPT/chexa/disc");

    /* Round trip: a shortened path resolves to the same place. */
    char a[512], b[512];
    portable_shorten_in(wb, true, "E:\\games\\chexa", a, sizeof a);
    portable_resolve_in(wb, true, a, b, sizeof b);
    CHECK(!strcmp(b, "E:\\games\\chexa"), "round trip: %s -> %s", a, b);
    /* The same install on another computer, where the drive is F: */
    portable_resolve_in("F:\\chexa-pc-windows\\", true, a, b, sizeof b);
    CHECK(!strcmp(b, "F:\\games\\chexa"), "drive letter changed: %s -> %s", a, b);

    /* The data folder is beside this executable unless CHEXA_DATA says otherwise. */
    const char *data = portable_data_dir();
    CHECK(data && strstr(data, "data") && !strncmp(data, portable_base_dir(), strlen(portable_base_dir())),
          "data folder beside the executable: %s", data ? data : "none");
    SDL_PathInfo info;
    CHECK(SDL_GetPathInfo(data, &info) && info.type == SDL_PATHTYPE_DIRECTORY, "and it exists");

    /* The one-time copy: settings, controls and the saves tree, never over a file. */
    char root[512], old_dir[600], new_dir[600], p[700];
    snprintf(root, sizeof root, "%sportable-test-%llu/", SDL_GetCurrentDirectory(),
             (unsigned long long)SDL_GetTicksNS());
    snprintf(old_dir, sizeof old_dir, "%sold/", root);
    snprintf(new_dir, sizeof new_dir, "%snew/", root);
    SDL_CreateDirectory(old_dir);
    SDL_CreateDirectory(new_dir);
    snprintf(p, sizeof p, "%ssettings.ini", old_dir);
    write_file(p, "old settings");
    snprintf(p, sizeof p, "%scontrols.ini", old_dir);
    write_file(p, "old controls");
    snprintf(p, sizeof p, "%ssaves/ULUS10527TESTDATA", old_dir);
    SDL_CreateDirectory(p);
    snprintf(p, sizeof p, "%ssaves/ULUS10527TESTDATA/TESTDATA.CHE", old_dir);
    write_file(p, "save bytes");
    snprintf(p, sizeof p, "%scontrols.ini", new_dir);
    write_file(p, "new controls");
    int n = portable_copy_old_data(old_dir, new_dir);
    CHECK(n == 2, "copied 2 files (settings.ini and the save; controls.ini was there): %d", n);
    size_t size = 0;
    snprintf(p, sizeof p, "%scontrols.ini", new_dir);
    char *t = SDL_LoadFile(p, &size);
    CHECK(t && !strcmp(t, "new controls"), "an existing file is never overwritten");
    SDL_free(t);
    snprintf(p, sizeof p, "%ssaves/ULUS10527TESTDATA/TESTDATA.CHE", new_dir);
    t = SDL_LoadFile(p, &size);
    CHECK(t && !strcmp(t, "save bytes"), "the save was copied with its folder");
    SDL_free(t);
    snprintf(p, sizeof p, "%ssaves/ULUS10527TESTDATA/TESTDATA.CHE", old_dir);
    CHECK(SDL_GetPathInfo(p, NULL), "the old folder is left as it was");
    CHECK(portable_copy_old_data(old_dir, new_dir) == 0, "a second run copies nothing");

    /* Clean up the temp tree. */
    const char *files[] = {"old/settings.ini", "old/controls.ini", "old/saves/ULUS10527TESTDATA/TESTDATA.CHE",
                           "new/settings.ini", "new/controls.ini", "new/saves/ULUS10527TESTDATA/TESTDATA.CHE",
                           "old/saves/ULUS10527TESTDATA", "new/saves/ULUS10527TESTDATA", "old/saves", "new/saves",
                           "old", "new", ""};
    for (size_t i = 0; i < SDL_arraysize(files); i++) {
        snprintf(p, sizeof p, "%s%s", root, files[i]);
        SDL_RemovePath(p);
    }

    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
