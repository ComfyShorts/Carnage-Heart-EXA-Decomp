/* settings.ini (src/platform/settings.c): defaults keep the game as it is, the file is
 * read as documented, bad lines are skipped and counted, and what the port writes
 * reads back the same. No window, no game files. */
#include <stdio.h>
#include <string.h>

#include "settings.h"

static int g_fail;

#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            g_fail++;                                                  \
        }                                                              \
    } while (0)

int main(void)
{
    Settings s;
    char err[200];

    /* Defaults: the game's own look and behaviour. */
    settings_defaults(&s);
    CHECK(!s.fullscreen && s.filter == FILTER_SHARP && s.fit == FIT_KEEP_SHAPE && s.vsync);
    CHECK(s.raster_threads == 0 && s.window_scale == 2 && !s.show_fps && !s.renderer[0]);
    CHECK(!s.disc[0] && !s.saves[0] && !s.elf[0]);
    CHECK(!s.unlock_all && !s.unlock_shop && !s.battle_hints); /* the Shop is the game's */

    /* A file as a person might write it. */
    const char *text = "# comment\n"
                       "[graphics]\n"
                       "fullscreen = yes\n"
                       "filter = Smooth # comment after a value\n"
                       "fit = integer\n"
                       "vsync = off\n"
                       "renderer = opengl\n"
                       "raster_threads = 4\n"
                       "window_scale = 3\n"
                       "show_fps = 1\n"
                       "[folders]\n"
                       "disc = C:\\psp\\chexa\n"
                       "saves = D:\\my #1 saves\n"
                       "[port]\n"
                       "unlock_all = true\n"
                       "unlock_shop = yes\n"
                       "battle_hints = yes\n"
                       "[menu]\n"
                       "opacity = 60\n"
                       "size = 150\r\n";
    settings_defaults(&s);
    int bad = settings_parse(&s, text, err, sizeof err);
    CHECK(bad == 0);
    if (bad)
        fprintf(stderr, "  %s\n", err);
    CHECK(s.fullscreen && s.filter == FILTER_SMOOTH && s.fit == FIT_INTEGER && !s.vsync);
    CHECK(!strcmp(s.renderer, "opengl") && s.raster_threads == 4 && s.window_scale == 3 && s.show_fps);
    CHECK(!strcmp(s.disc, "C:\\psp\\chexa"));
    CHECK(!strcmp(s.saves, "D:\\my #1 saves")); /* " #" is kept in a path */
    CHECK(s.unlock_all && s.unlock_shop && s.battle_hints);
    CHECK(s.menu_opacity == 60 && s.menu_size == 150);

    /* Bad lines are counted, the first is described, the rest of the file still works. */
    settings_defaults(&s);
    bad = settings_parse(&s,
                         "vsync = no\n"         /* outside a section */
                         "[graphics]\n"
                         "filter = blurry\n"    /* not a filter */
                         "raster_threads = 99\n" /* out of range */
                         "colour = red\n"        /* unknown */
                         "fit = stretch\n"
                         "[sound]\n"             /* unknown section */
                         "no equals sign\n",
                         err, sizeof err);
    CHECK(bad == 6);
    CHECK(!strncmp(err, "line 1:", 7));
    CHECK(s.vsync && s.filter == FILTER_SHARP && s.raster_threads == 0 && s.fit == FIT_STRETCH);

    /* An older file's "shop_locked" is accepted and does nothing: the Shop is locked
     * unless unlock_shop says otherwise. */
    settings_defaults(&s);
    CHECK(settings_parse(&s, "[port]\nshop_locked = no\n", err, sizeof err) == 0 && !s.unlock_shop);

    /* "renderer = auto" is SDL's choice. */
    settings_defaults(&s);
    CHECK(settings_parse(&s, "[graphics]\nrenderer = auto\n", err, sizeof err) == 0 && !s.renderer[0]);

    /* Write, read back: the same settings. */
    Settings a, b;
    settings_defaults(&a);
    settings_parse(&a, text, err, sizeof err);
    char buf[8192];
    size_t n = settings_write(&a, buf, sizeof buf);
    CHECK(n > 0 && n < sizeof buf);
    settings_defaults(&b);
    bad = settings_parse(&b, buf, err, sizeof err);
    CHECK(bad == 0);
    if (bad)
        fprintf(stderr, "  %s\n", err);
    CHECK(!memcmp(&a, &b, sizeof a));

    /* The defaults written and read back are still the defaults. */
    settings_defaults(&a);
    settings_write(&a, buf, sizeof buf);
    settings_defaults(&b);
    b.fullscreen = true;
    CHECK(settings_parse(&b, buf, err, sizeof err) == 0);
    CHECK(!memcmp(&a, &b, sizeof a));

    printf("settings_test: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail ? 1 : 0;
}
