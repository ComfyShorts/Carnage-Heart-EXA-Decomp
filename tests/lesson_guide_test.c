/* chexa-lesson-guide-test [--elf FILE] [-v]
 *
 * Checks lesson_guide.c against the game's rules (FUN_0893c16c, FUN_0895ea0c) on
 * entries of the EBOOT's guide table: which menu items get the arrow and which
 * screens show the "go back" mark. Needs the EBOOT (orig/EBOOT.elf); exits 77
 * without it. */
#include <stdio.h>
#include <string.h>

#include "gamedata.h"
#include "lesson_guide.h"
#include "savedata.h"

static int fails;
static bool verbose;

static void check(bool ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    } else if (verbose) {
        printf("ok    %s\n", what);
    }
}

int main(int argc, char **argv)
{
    const char *elf = "orig/EBOOT.elf";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = true;
    }
    if (!gamedata_open(elf)) {
        printf("skip  no EBOOT at %s\n", elf);
        return 77;
    }
    savedata_new_game(); /* the story data's +0x2B28 starts at -1 */

    int g = 0, v = 0;
    check(lesson_guide_entry() == -1, "a new game has no guide entry");
    check(!lesson_guide_item(0, 1) && !lesson_guide_back(GUIDE_SCREEN_TEST, 0), "no entry: no marks");

    /* The table: entry 0 = hub item 0, 26 = Hardware item 1, 61 = Battle item 1,
     * 6 = none, 120 = Battle item 4 (Test Program's first). */
    check(lesson_guide_pair(0, &g, &v) && g == 0 && v == 0, "entry 0 is (0, 0)");
    check(lesson_guide_pair(26, &g, &v) && g == 2 && v == 1, "entry 26 is (2, 1)");
    check(lesson_guide_pair(61, &g, &v) && g == 5 && v == 1, "entry 61 is (5, 1)");
    check(!lesson_guide_pair(6, &g, &v), "entry 6 is empty");
    check(lesson_guide_pair(120, &g, &v) && g == 5 && v == 4, "entry 120 is (5, 4)");

    /* Hardware's item 1 (CPU): the hub's OKE Configuration, its Hardware and the item. */
    savedata_story_set_2b28(26);
    check(lesson_guide_item(0, 1), "Hardware target: hub item 1 guided");
    check(lesson_guide_item(1, 1), "Hardware target: OKE Configuration's Hardware guided");
    check(lesson_guide_item(2, 1) && lesson_guide_word(0x13 + 1), "Hardware target: the item itself guided");
    check(!lesson_guide_item(1, 2) && !lesson_guide_item(2, 0) && !lesson_guide_item(0, 3), "others not guided");
    check(!lesson_guide_back(GUIDE_SCREEN_OKE_CONFIG, 0), "OKE Configuration: no back mark");
    check(!lesson_guide_back(GUIDE_SCREEN_HARDWARE, -1), "Hardware categories: no back mark");
    check(!lesson_guide_back(GUIDE_SCREEN_HARDWARE, 1), "Hardware on CPU: no back mark");
    check(lesson_guide_back(GUIDE_SCREEN_HARDWARE, 4), "Hardware on another category: back mark");
    check(lesson_guide_back(GUIDE_SCREEN_SOFTWARE, 0), "Software: back mark");
    check(lesson_guide_back(GUIDE_SCREEN_SHOP, 0), "Shop: back mark");
    check(!lesson_guide_back(GUIDE_SCREEN_HUB, 0), "the hub never shows it");

    /* Battle's Mission (5, 1): hub Battle, then Mission. */
    savedata_story_set_2b28(61);
    check(lesson_guide_item(0, 3) && lesson_guide_item(5, 1), "Mission target: hub Battle and Mission guided");
    check(!lesson_guide_item(5, 0), "Mission target: Test Program not guided");
    check(!lesson_guide_back(GUIDE_SCREEN_BATTLE, 0) && !lesson_guide_back(GUIDE_SCREEN_MISSION, 0),
          "Mission target: Battle and Mission show no back mark");
    check(lesson_guide_back(GUIDE_SCREEN_TEST, 0), "Mission target: Test Program shows it");

    /* Test Program's first item (5, 4): Battle's Test Program leads there. */
    savedata_story_set_2b28(120);
    check(lesson_guide_item(5, 0) && lesson_guide_item(0, 3) && lesson_guide_word(0x35 + 4),
          "Test Program item: Battle's Test Program, the hub's Battle and the item guided");
    check(!lesson_guide_back(GUIDE_SCREEN_TEST, 0), "Test Program item: no back mark there");

    /* The bob eases from its start to 0 in 0.4 s, then again. */
    check(lesson_guide_bob(15.0f, 0.0f) == 15 && lesson_guide_bob(15.0f, 0.39f) == 0 &&
              lesson_guide_bob(15.0f, 0.402f) >= 14 && lesson_guide_bob(15.0f, 0.1f) < 15,
          "bob 15 -> 0 over 0.4 s, repeating");

    savedata_story_set_2b28(-1);
    printf("lesson_guide: %d failures\n", fails);
    return fails ? 1 : 0;
}
