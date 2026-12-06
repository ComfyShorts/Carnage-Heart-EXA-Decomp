/* The portable install: the data folder beside the executable, and paths in
 * settings.ini relative to it. See portable.h. */
#include "portable.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#ifdef _WIN32
#define SEP '\\'
#define IS_WINDOWS true
#else
#define SEP '/'
#define IS_WINDOWS false
#endif

static bool is_sep(char c, bool windows) { return c == '/' || (windows && c == '\\'); }

static bool has_drive(const char *p) { return isalpha((unsigned char)p[0]) && p[1] == ':'; }

/* ---- pure path rules (tested in tests/portable_test.c) ---- */

char *portable_resolve_in(const char *base, bool windows, const char *path, char *buf, size_t size)
{
    if (!path || !*path) {
        snprintf(buf, size, "%s", path ? path : "");
        return buf;
    }
    if (windows) {
        if (has_drive(path) || (is_sep(path[0], true) && is_sep(path[1], true)))
            snprintf(buf, size, "%s", path); /* C:\x, \\server\share */
        else if (is_sep(path[0], true))
            snprintf(buf, size, "%.2s%s", has_drive(base) ? base : "", path); /* \x: the exe's drive */
        else
            snprintf(buf, size, "%s%s", base, path);
    } else {
        if (path[0] == '/')
            snprintf(buf, size, "%s", path);
        else
            snprintf(buf, size, "%s%s", base, path);
    }
    return buf;
}

char *portable_shorten_in(const char *base, bool windows, const char *path, char *buf, size_t size)
{
    if (!path || !*path) {
        snprintf(buf, size, "%s", path ? path : "");
        return buf;
    }
    /* Under the base folder (its trailing separator matches any separator). */
    size_t i = 0;
    for (; base[i] && path[i]; i++) {
        char a = base[i], b = path[i];
        if (is_sep(a, windows) && is_sep(b, windows))
            continue;
        if (windows ? tolower((unsigned char)a) != tolower((unsigned char)b) : a != b)
            break;
    }
    size_t bl = strlen(base);
    if (i == bl) {
        snprintf(buf, size, "%s", path[i] ? path + i : ".");
        return buf;
    }
    if (i + 1 == bl && !path[i] && is_sep(base[i], windows)) { /* the base folder itself */
        snprintf(buf, size, ".");
        return buf;
    }
    if (windows && has_drive(path) && has_drive(base) && tolower((unsigned char)path[0]) == tolower((unsigned char)base[0]) &&
        is_sep(path[2], true)) {
        snprintf(buf, size, "%s", path + 2); /* same drive: keep it off, the letter may change */
        return buf;
    }
    snprintf(buf, size, "%s", path);
    return buf;
}

/* ---- this executable ---- */

const char *portable_base_dir(void)
{
    const char *base = SDL_GetBasePath(); /* ends in a separator; SDL keeps it */
    return base && *base ? base : "./";
}

static char g_data[1024];
static bool g_data_made; /* made by this run */

/* The folder the port used before it was portable. */
static bool old_user_dir(char *buf, size_t size)
{
#if defined(_WIN32)
    const char *base = SDL_getenv("APPDATA");
    if (!base || !*base)
        return false;
    snprintf(buf, size, "%s\\chexa-pc\\", base);
#elif defined(__APPLE__)
    const char *home = SDL_getenv("HOME");
    if (!home || !*home)
        return false;
    snprintf(buf, size, "%s/Library/Application Support/chexa-pc/", home);
#else
    const char *xdg = SDL_getenv("XDG_CONFIG_HOME"), *home = SDL_getenv("HOME");
    if (xdg && *xdg)
        snprintf(buf, size, "%s/chexa-pc/", xdg);
    else if (home && *home)
        snprintf(buf, size, "%s/.config/chexa-pc/", home);
    else
        return false;
#endif
    return true;
}

static bool is_dir(const char *path)
{
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

const char *portable_data_dir(void)
{
    if (g_data[0])
        return g_data;
    const char *env = SDL_getenv("CHEXA_DATA");
    if (env && *env) {
        snprintf(g_data, sizeof g_data, "%s", env);
        size_t n = strlen(g_data);
        if (!is_sep(g_data[n - 1], IS_WINDOWS) && n + 1 < sizeof g_data) {
            g_data[n] = SEP;
            g_data[n + 1] = 0;
        }
    } else {
        snprintf(g_data, sizeof g_data, "%sdata%c", portable_base_dir(), SEP);
    }
    if (!is_dir(g_data)) {
        if (SDL_CreateDirectory(g_data)) {
            g_data_made = true;
            SDL_Log("[data] made the data folder %s", g_data);
        } else {
            char old[1024];
            SDL_Log("[data] can't make %s (%s)", g_data, SDL_GetError());
            if (!(env && *env) && old_user_dir(old, sizeof old)) {
                snprintf(g_data, sizeof g_data, "%s", old);
                SDL_CreateDirectory(g_data);
                SDL_Log("[data] using %s instead: the install is not portable this run", g_data);
            }
        }
    }
    return g_data;
}

char *portable_data_path(const char *name, char *buf, size_t size)
{
    snprintf(buf, size, "%s%s", portable_data_dir(), name);
    return buf;
}

char *portable_resolve(const char *path, char *buf, size_t size)
{
    return portable_resolve_in(portable_base_dir(), IS_WINDOWS, path, buf, size);
}

char *portable_shorten(const char *path, char *buf, size_t size)
{
    return portable_shorten_in(portable_base_dir(), IS_WINDOWS, path, buf, size);
}

const char *portable_disc_dir(void)
{
    static char dir[1100];
    char test[1200];
    snprintf(dir, sizeof dir, "%sdisc", portable_base_dir());
    snprintf(test, sizeof test, "%s%cPSP_GAME", dir, SEP);
    return is_dir(test) ? dir : NULL;
}

/* ---- the one-time copy from the old per-user folder ---- */

typedef struct CopyJob {
    char src[1100], dst[1100];
    int depth, files;
} CopyJob;

static int copy_tree(const char *src, const char *dst, int depth);

static SDL_EnumerationResult SDLCALL copy_one(void *userdata, const char *dirname, const char *fname)
{
    CopyJob *job = userdata;
    char from[1200], to[1200];
    SDL_snprintf(from, sizeof from, "%s%s", dirname, fname);
    SDL_snprintf(to, sizeof to, "%s%c%s", job->dst, SEP, fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(from, &info))
        return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY)
        job->files += copy_tree(from, to, job->depth + 1);
    else if (info.type == SDL_PATHTYPE_FILE && !SDL_GetPathInfo(to, NULL)) {
        if (SDL_CopyFile(from, to))
            job->files++;
        else
            SDL_Log("[data] can't copy %s: %s", from, SDL_GetError());
    }
    return SDL_ENUM_CONTINUE;
}

/* Copies the files under `src` that `dst` doesn't have yet; never overwrites. */
static int copy_tree(const char *src, const char *dst, int depth)
{
    if (depth > 4 || !is_dir(src))
        return 0;
    CopyJob job;
    SDL_snprintf(job.src, sizeof job.src, "%s", src);
    SDL_snprintf(job.dst, sizeof job.dst, "%s", dst);
    job.depth = depth;
    job.files = 0;
    SDL_CreateDirectory(dst);
    SDL_EnumerateDirectory(src, copy_one, &job);
    return job.files;
}

int portable_copy_old_data(const char *old_dir, const char *new_dir)
{
    static const char *const k_files[] = {"settings.ini", "controls.ini"};
    int n = 0;
    char from[1100], to[1100];
    for (size_t i = 0; i < SDL_arraysize(k_files); i++) {
        SDL_snprintf(from, sizeof from, "%s%s", old_dir, k_files[i]);
        SDL_snprintf(to, sizeof to, "%s%s", new_dir, k_files[i]);
        if (SDL_GetPathInfo(from, NULL) && !SDL_GetPathInfo(to, NULL)) {
            if (SDL_CopyFile(from, to))
                n++;
            else
                SDL_Log("[data] can't copy %s: %s", from, SDL_GetError());
        }
    }
    SDL_snprintf(from, sizeof from, "%ssaves", old_dir);
    SDL_snprintf(to, sizeof to, "%ssaves", new_dir);
    n += copy_tree(from, to, 0);
    return n;
}

int portable_migrate_old_data(void)
{
#ifdef _WIN32
    const char *keys[] = {"CHEXA_DATA", "CHEXA_SETTINGS", "CHEXA_CONTROLS"};
    for (size_t i = 0; i < SDL_arraysize(keys); i++) {
        const char *v = SDL_getenv(keys[i]);
        if (v && *v)
            return 0;
    }
    const char *data = portable_data_dir();
    char old[1024];
    if (!g_data_made || !old_user_dir(old, sizeof old) || !is_dir(old) || !SDL_strcasecmp(old, data))
        return 0;
    int n = portable_copy_old_data(old, data);
    SDL_Log("[data] first start of this install: copied %d file(s) from %s into %s (the old folder is left "
            "as it was; you can delete it)", n, old, data);
    return n;
#else
    return 0;
#endif
}
