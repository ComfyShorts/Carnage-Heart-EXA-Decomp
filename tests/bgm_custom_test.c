/* Customize Music (bgm_custom.c) against the disc's BGM table: the track list, the
 * ticks going into the save's BGM Player settings, the "none or one ticked keeps only
 * the cursor's track" rule, cancel, the play format cycle, and the lists music.c plays
 * from. Needs the game files (sound/sound_bgm_tbl.bin in the "boot" set); without them
 * it reports skipped (77).
 *   chexa-bgm-custom-test [--disc DIR] [-v] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "bgm_custom.h"
#include "fileio.h"
#include "heap.h"
#include "music.h"
#include "psp_imports.h"
#include "psp_shim.h"
#include "savedata.h"
#include "sound.h"

static int failures;
#define CHECK(cond, ...)                         \
    do {                                         \
        if (!(cond)) {                           \
            printf("FAIL: " __VA_ARGS__);        \
            printf("\n");                        \
            failures++;                          \
        } else if (verbose) {                    \
            printf("ok: " __VA_ARGS__);          \
            printf("\n");                        \
        }                                        \
    } while (0)

static void press(uint32_t b)
{
    bgm_custom_step(1.0f / 60.0f, b, 0);
}

static int ticked_rows(int list)
{
    int n = 0;
    for (int row = 0; row < 0x37; row++)
        n += savedata_bgm_enabled(list, row);
    return n;
}

int main(int argc, char **argv)
{
    const char *disc = getenv("CHEXA_DISC");
    int verbose = 0;
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc)
            disc = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = 1;
    }
    if (!psp_io_mount_disc(disc)) {
        printf("SKIP: game files not found at %s\n", disc);
        return 77;
    }
    psp_audio_set_mute(true);
    static uint8_t heap_mem[8 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx") || fileset_open("boot", &g_default_heap, 1, 0) < 0) {
        printf("SKIP: the pack index or the boot file set can't be read\n");
        return 77;
    }
    music_init();
    int tracks = music_track_count();
    if (tracks <= 0) {
        printf("SKIP: no BGM table\n");
        return 77;
    }
    CHECK(tracks > 12 && tracks <= 0x36, "%d tracks to pick from (rows 1-0x36 with a file)", tracks);
    int first = music_track_row(0);
    CHECK(first >= 1, "the first pickable track is BGM row %d", first);
    CHECK(music_track_row(tracks) == -1, "no track past the last");

    savedata_set_play_mode(PLAY_BATTLE);
    savedata_new_game();
    music_lists_build();
    CHECK(music_list_count(0) == 1 && music_list_row(0, 0) == 20, "a new game's menu list is row 20");
    CHECK(music_list_count(1) == 1 && music_list_row(1, 0) == 17, "OKE Configuration's is row 17");
    CHECK(music_list_count(2) == 1 && music_list_row(2, 0) == 21, "the battles' is row 21");

    bgm_custom_reset();
    bgm_custom_open();
    press(PSP_CTRL_TRIANGLE); /* one track: no format change */
    CHECK(savedata_bgm_mode(0) == 0, "triangle does nothing with one track");
    press(PSP_CTRL_UP); /* wraps to battles */
    CHECK(bgm_custom_list() == 2, "up from the first list wraps to the third");
    press(PSP_CTRL_DOWN);
    CHECK(bgm_custom_list() == 0, "and down wraps back");

    /* Open the menu list, tick the first two tracks besides row 20, keep them. */
    press(PSP_CTRL_CIRCLE);
    CHECK(bgm_custom_pane() == 1, "circle opens the track list");
    CHECK(bgm_custom_ticked(20), "the working copy starts with the save's ticks");
    press(PSP_CTRL_TRIANGLE);
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_TRIANGLE);
    CHECK(bgm_custom_ticked(music_track_row(0)) && bgm_custom_ticked(music_track_row(1)), "triangle ticks");
    press(PSP_CTRL_CIRCLE);
    CHECK(bgm_custom_pane() == 0, "circle goes back to the lists");
    CHECK(ticked_rows(0) == 3 && savedata_bgm_enabled(0, music_track_row(0)) &&
              savedata_bgm_enabled(0, music_track_row(1)) && savedata_bgm_enabled(0, 20),
          "the three ticks are in the save (%d)", ticked_rows(0));
    CHECK(music_list_count(0) == 3, "the menu list is rebuilt with 3 tracks (%d)", music_list_count(0));
    CHECK(!bgm_custom_ticked(20), "the working copy is cleared");

    /* The play format: Repeat -> Shuffle -> Random -> Repeat. */
    press(PSP_CTRL_TRIANGLE);
    CHECK(savedata_bgm_mode(0) == 1, "triangle: Shuffle");
    press(PSP_CTRL_TRIANGLE);
    CHECK(savedata_bgm_mode(0) == 2, "triangle: Random");
    press(PSP_CTRL_TRIANGLE);
    CHECK(savedata_bgm_mode(0) == 0, "triangle: Repeat again");
    press(PSP_CTRL_TRIANGLE);

    /* Cross throws changes away. */
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_TRIANGLE); /* untick the cursor's track */
    press(PSP_CTRL_CROSS);
    CHECK(bgm_custom_pane() == 0 && ticked_rows(0) == 3, "cross on the tracks keeps the save as it was");

    /* None ticked: only the cursor's track is kept, on Repeat. */
    press(PSP_CTRL_CIRCLE);
    for (int row = 0; row < 0x37; row++)
        if (bgm_custom_ticked(row)) {
            /* move the cursor onto it and untick it */
            while (music_track_row(bgm_custom_track()) != row)
                press(PSP_CTRL_DOWN);
            press(PSP_CTRL_TRIANGLE);
        }
    press(PSP_CTRL_DOWN);
    int cur = music_track_row(bgm_custom_track());
    press(PSP_CTRL_CIRCLE);
    CHECK(ticked_rows(0) == 1 && savedata_bgm_enabled(0, cur), "none ticked keeps the cursor's track (row %d)", cur);
    CHECK(savedata_bgm_mode(0) == 0, "and the format goes back to Repeat");

    /* One ticked, cursor elsewhere: the cursor's track wins (FUN_08888af8's 0-or-1 branch). */
    press(PSP_CTRL_DOWN); /* list 1 */
    press(PSP_CTRL_CIRCLE);
    while (bgm_custom_track() > 0)
        press(PSP_CTRL_UP);
    press(PSP_CTRL_UP); /* wraps to the last track */
    int last = music_track_row(bgm_custom_track());
    CHECK(bgm_custom_track() == tracks - 1 && bgm_custom_top() == tracks - 12, "up from the top wraps to the end");
    press(PSP_CTRL_CIRCLE);
    CHECK(ticked_rows(1) == 1 && savedata_bgm_enabled(1, last) && !savedata_bgm_enabled(1, 17),
          "one ticked (row 17) with the cursor on row %d keeps row %d", last, last);

    /* The slides (FUN_08888af8): the bar moves to its row over 1/12 s, the tracks
     * scroll 17 px, a wrap places everything at once. */
    CHECK(bgm_custom_pane() == 0 && bgm_custom_list() == 1, "back on list 1");
    press(PSP_CTRL_DOWN);
    bgm_custom_step(1.0f / 30.0f, 0, 0);
    float mid = bgm_custom_bar_y(0);
    CHECK(mid > 6 + 0x11 && mid < 6 + 2 * 0x11, "the list bar is between rows 1 and 2 (%.1f)", mid);
    bgm_custom_step(0.2f, 0, 0);
    CHECK(bgm_custom_bar_y(0) == 6 + 2 * 0x11, "and then on row 2 (%.1f)", bgm_custom_bar_y(0));
    press(PSP_CTRL_DOWN); /* wraps to list 0 */
    CHECK(bgm_custom_list() == 0 && bgm_custom_bar_y(0) == 6, "a wrap places the bar at once (%.1f)",
          bgm_custom_bar_y(0));
    press(PSP_CTRL_CIRCLE);
    while (bgm_custom_track() > 0)
        press(PSP_CTRL_UP);
    for (int i = 0; i < 11; i++)
        press(PSP_CTRL_DOWN);
    bgm_custom_step(0.2f, 0, 0);
    CHECK(bgm_custom_top() == 0 && bgm_custom_bar_y(1) == 6 + 11 * 0x10, "track bar on the 12th row (top %d, %.1f)",
          bgm_custom_top(), bgm_custom_bar_y(1));
    press(PSP_CTRL_DOWN);
    CHECK(bgm_custom_top() == 1 && bgm_custom_scroll() == 17.0f, "a scroll starts 17 px down (%.1f)",
          bgm_custom_scroll());
    bgm_custom_step(0.2f, 0, 0);
    CHECK(bgm_custom_scroll() == 0.0f, "and slides to 0");
    press(PSP_CTRL_CROSS);

    /* The breathing (FUN_088b4284 / FUN_0888f870): the bar of the pane taking input
     * loops between alpha 0.7 and 1 every 0.6 s, the other stays at 1. */
    press(PSP_CTRL_CIRCLE);
    float lo = 2.0f, hi = 0.0f, other = 1.0f;
    for (int i = 0; i < 72; i++) { /* 1.2 s */
        bgm_custom_step(1.0f / 60.0f, 0, 0);
        float a = bgm_custom_bar_alpha(1);
        lo = a < lo ? a : lo;
        hi = a > hi ? a : hi;
        other = bgm_custom_bar_alpha(0) < other ? bgm_custom_bar_alpha(0) : other;
    }
    CHECK(lo > 0.69f && lo < 0.72f && hi == 1.0f, "the tracks' bar breathes %.3f .. %.3f", lo, hi);
    CHECK(other == 1.0f, "the lists' bar doesn't (%.3f)", other);
    press(PSP_CTRL_CROSS);
    for (int i = 0; i < 27; i++) /* 0.45 s */
        bgm_custom_step(1.0f / 60.0f, 0, 0);
    CHECK(bgm_custom_bar_alpha(1) == 1.0f && bgm_custom_bar_alpha(0) < 1.0f,
          "back on the lists their bar breathes (%.3f) and the tracks' stops", bgm_custom_bar_alpha(0));

    /* Cross on the lists closes the window. */
    CHECK(!bgm_custom_step(0.0f, PSP_CTRL_CROSS, 0), "cross closes");
    music_shutdown();
    printf("%s (%d failure(s))\n", failures ? "FAIL" : "ok", failures);
    return failures ? 1 : 0;
}
