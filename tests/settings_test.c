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
    CHECK(s.test_oke_in_progress); /* the owner's choice: on by default */

    CHECK(s.aspect == ASPECT_PSP && s.texture_filter == TEXFILTER_GAME && !s.trilinear && s.dither);
    CHECK(s.effects_resolution == FXRES_AUTO);
    CHECK(s.anisotropy == 1 && s.gpu);
    CHECK(s.volume == 100 && s.music == 100 && s.effects == 100 && !s.mute && !s.mute_in_background);
    CHECK(s.menu_pause && !s.audio_driver[0]);
    CHECK(!strcmp(s.net_name, "Player") && s.net_port == 47100 && s.net_lan_port == 47101 && !s.net_last_address[0]);
    /* The picture effects and the new options: off, the picture as drawn. */
    CHECK(s.fps_corner == CORNER_TOP_LEFT && !s.brightness && s.contrast == 100 && s.gamma == 100);
    CHECK(s.saturation == 100 && !s.sharpen && !s.fxaa && !s.scanlines && !settings_post_active(&s));

    /* A file as a person might write it. */
    const char *text = "# comment\n"
                       "[graphics]\n"
                       "fullscreen = yes\n"
                       "filter = Smooth # comment after a value\n"
                       "fit = integer\n"
                       "vsync = off\n"
                       "renderer = opengl\n"
                       "backend = software\n"
                       "raster_threads = 4\n"
                       "window_scale = 3\n"
                       "show_fps = 1\n"
                       "aspect = 4:3\n"
                       "texture_filter = linear\n"
                       "trilinear = yes\n"
                       "anisotropy = 12\n"
                       "dither = no\n"
                       "resolution = 6\n"
                       "antialiasing = 4\n"
                       "effects_resolution = Half\n"
                       "fps_corner = bottom_right\n"
                       "brightness = -10\n"
                       "contrast = 120\n"
                       "gamma = 150\n"
                       "saturation = 0\n"
                       "sharpen = 40\n"
                       "fxaa = yes\n"
                       "scanlines = 30\n"
                       "[audio]\n"
                       "volume = 70\n"
                       "music = 40\n"
                       "effects = 0\n"
                       "mute = yes\n"
                       "mute_in_background = yes\n"
                       "driver = wasapi\n"
                       "[folders]\n"
                       "disc = C:\\psp\\chexa\n"
                       "saves = D:\\my #1 saves\n"
                       "[port]\n"
                       "unlock_all = true\n"
                       "unlock_shop = yes\n"
                       "battle_hints = yes\n"
                       "test_oke_in_progress = no\n"
                       "[menu]\n"
                       "opacity = 60\n"
                       "size = 150\r\n"
                       "pause = no\n"
                       "[network]\n"
                       "name = Brother #1\n"
                       "port = 50000\n"
                       "lan_port = 50001 # comment\n"
                       "last_address = 192.168.1.20\n";
    settings_defaults(&s);
    int bad = settings_parse(&s, text, err, sizeof err);
    CHECK(bad == 0);
    if (bad)
        fprintf(stderr, "  %s\n", err);
    CHECK(s.fullscreen && s.filter == FILTER_SMOOTH && s.fit == FIT_INTEGER && !s.vsync);
    CHECK(!s.gpu);
    CHECK(!strcmp(s.renderer, "opengl") && s.raster_threads == 4 && s.window_scale == 3 && s.show_fps);
    CHECK(!strcmp(s.disc, "C:\\psp\\chexa"));
    CHECK(!strcmp(s.saves, "D:\\my #1 saves")); /* " #" is kept in a path */
    CHECK(s.unlock_all && s.unlock_shop && s.battle_hints && !s.test_oke_in_progress);
    CHECK(s.menu_opacity == 60 && s.menu_size == 150 && !s.menu_pause);
    CHECK(!strcmp(s.net_name, "Brother #1")); /* " #" is kept in a name */
    CHECK(s.net_port == 50000 && s.net_lan_port == 50001 && !strcmp(s.net_last_address, "192.168.1.20"));
    CHECK(s.aspect == ASPECT_4_3 && s.texture_filter == TEXFILTER_LINEAR && s.trilinear && !s.dither);
    CHECK(s.anisotropy == 8); /* 12 rounds down to a power of two */
    CHECK(s.volume == 70 && s.music == 40 && s.effects == 0 && s.mute && s.mute_in_background);
    CHECK(!strcmp(s.audio_driver, "wasapi"));
    CHECK(s.resolution == 6 && s.antialiasing == 4 && s.fps_corner == CORNER_BOTTOM_RIGHT);
    CHECK(s.effects_resolution == FXRES_HALF);
    CHECK(s.brightness == -10 && s.contrast == 120 && s.gamma == 150 && s.saturation == 0);
    CHECK(s.sharpen == 40 && s.fxaa && s.scanlines == 30 && settings_post_active(&s));

    /* Internal resolution's limits: the GPU draws up to 8x, and 16x with anti-aliasing;
     * software up to 4x, and 8x. Anti-aliasing is lowered first. */
    {
        int r, a;
        settings_scale(&s, true, &r, &a); /* 6x, 4x aa asked */
        CHECK(r == 6 && a == 2);
        settings_scale(&s, false, &r, &a);
        CHECK(r == 4 && a == 2 && settings_draw_scale(&s) == 8);
        Settings t;
        settings_defaults(&t);
        t.resolution = 8;
        t.antialiasing = 3;
        settings_scale(&t, true, &r, &a);
        CHECK(r == 8 && a == 2);
        t.resolution = 4;
        t.antialiasing = 4;
        settings_scale(&t, true, &r, &a);
        CHECK(r == 4 && a == 4);
        settings_scale(&t, false, &r, &a);
        CHECK(r == 4 && a == 2);
        t.resolution = 3;
        t.antialiasing = 3;
        settings_scale(&t, false, &r, &a);
        CHECK(r == 3 && a == 2); /* 9 is over 8 */
        settings_defaults(&t);
        settings_scale(&t, true, &r, &a);
        CHECK(r == 1 && a == 1 && settings_draw_scale(&t) == 1);
    }
    /* Out of range values are refused. */
    {
        Settings t;
        settings_defaults(&t);
        CHECK(settings_parse(&t, "[graphics]\nresolution = 9\nantialiasing = 5\nbrightness = 51\n"
                                 "gamma = 40\nfps_corner = middle\n[network]\nport = 80\nname =\n", err, sizeof err) == 7);
        CHECK(t.net_port == 47100 && !strcmp(t.net_name, "Player"));
        CHECK(t.resolution == 1 && t.antialiasing == 1 && !t.brightness && t.gamma == 100);
    }
    /* Reset graphics: every [graphics] setting back to its default, fullscreen kept,
     * the other sections untouched. */
    {
        Settings t = s, d;
        settings_reset_graphics(&t);
        settings_defaults(&d);
        CHECK(t.fullscreen && t.volume == 70 && !strcmp(t.disc, "C:\\psp\\chexa") && t.menu_opacity == 60);
        d.fullscreen = true;
        d.volume = t.volume, d.music = t.music, d.effects = t.effects, d.mute = t.mute;
        d.mute_in_background = t.mute_in_background;
        memcpy(d.audio_driver, t.audio_driver, sizeof d.audio_driver);
        memcpy(d.disc, t.disc, sizeof d.disc);
        memcpy(d.saves, t.saves, sizeof d.saves);
        memcpy(d.elf, t.elf, sizeof d.elf);
        d.unlock_all = t.unlock_all, d.unlock_shop = t.unlock_shop, d.battle_hints = t.battle_hints;
        d.test_oke_in_progress = t.test_oke_in_progress;
        d.menu_opacity = t.menu_opacity, d.menu_size = t.menu_size, d.menu_pause = t.menu_pause;
        memcpy(d.net_name, t.net_name, sizeof d.net_name);
        memcpy(d.net_last_address, t.net_last_address, sizeof d.net_last_address);
        d.net_port = t.net_port, d.net_lan_port = t.net_lan_port;
        memcpy(d.net_id, t.net_id, sizeof d.net_id);
        CHECK(!memcmp(&t, &d, sizeof t));
    }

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
