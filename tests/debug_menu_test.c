/* chexa-debug-menu-test [--elf FILE] [-v]
 *
 * The game's debug menu (CDebugMenu, FUN_088b861c) as --debug-menu opens it: the top
 * menu's 13 items and the SYSTEM / LAND / SOUND TEST sub-menus with names read from the
 * EBOOT, up and down wrap, circle opens a sub-menu and cross goes back, cross on the top
 * menu leaves, an item the port doesn't run shows a note, and the 8 x 8 debug font
 * (lowest bit on the left). Needs the EBOOT (orig/EBOOT.elf); exits 77 without it. */
#include <stdio.h>
#include <string.h>

#include "debug_menu.h"
#include "gamedata.h"
#include "psp_shim.h"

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

static int press(unsigned b) { return debug_menu_step(1.0f / 60.0f, b); }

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
    debug_menu_start();
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 0, "starts on the top menu, first item");
    check(debug_menu_count() == 13, "the top menu has 13 items");
    if (verbose)
        for (int i = 0; i < debug_menu_count(); i++)
            printf("      %2d %s\n", i, debug_menu_name(i));
    check(!strcmp(debug_menu_name(0), "SYSTEM"), "item 0 is SYSTEM");
    check(!strcmp(debug_menu_name(2), "ENTRANCE"), "item 2 is ENTRANCE");
    check(!strcmp(debug_menu_name(4), "DESIGN"), "item 4 is DESIGN");
    check(strstr(debug_menu_name(8), "BATTLE") && strstr(debug_menu_name(8), "MODE"), "item 8 is BATTLE MODE");
    check(strstr(debug_menu_name(9), "SOUND") != NULL, "item 9 is SOUND TEST");

    press(PSP_CTRL_UP);
    check(debug_menu_cursor() == 12, "up from the first item wraps to the last");
    press(PSP_CTRL_DOWN);
    check(debug_menu_cursor() == 0, "down from the last wraps to the first");

    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_RUNNING && debug_menu_depth() == 2, "circle on SYSTEM opens it");
    check(debug_menu_count() == 11 && !strcmp(debug_menu_name(0), "MODEL"), "SYSTEM: 11 tools, MODEL first");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_note()[0] != 0 && debug_menu_depth() == 2, "MODEL isn't ported: a note, still in SYSTEM");
    press(PSP_CTRL_DOWN);
    check(debug_menu_note()[0] == 0, "moving clears the note");
    press(PSP_CTRL_CROSS);
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 0, "cross goes back to the top menu, cursor kept");

    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_depth() == 2 && debug_menu_count() == 2, "LAND: 2 tools");
    press(PSP_CTRL_CROSS);
    for (int i = 0; i < 8; i++)
        press(PSP_CTRL_DOWN);
    check(debug_menu_cursor() == 9, "cursor on SOUND TEST");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_depth() == 2 && debug_menu_count() == 3 && strstr(debug_menu_name(0), "BGM"),
          "SOUND TEST: BGM, SE, VOICE");
    press(PSP_CTRL_CROSS);

    for (int i = 0; i < 7; i++)
        press(PSP_CTRL_UP);
    check(debug_menu_cursor() == 2, "cursor on ENTRANCE");
    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_ENTRANCE, "ENTRANCE starts the game flow");

    debug_menu_start();
    for (int i = 0; i < 8; i++)
        press(PSP_CTRL_DOWN);
    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_BATTLE_MODE, "BATTLE MODE starts Battle Mode");
    debug_menu_resume();
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 8, "back from Battle Mode on the same item");
    check(press(PSP_CTRL_CROSS) == DEBUG_MENU_LEAVE, "cross on the top menu leaves");

    /* 'F': a top bar of five pixels, read with the lowest bit on the left */
    check(debug_font_row('F', 0) != 0, "the font has an F");
    unsigned r0 = debug_font_row('F', 0), r3 = debug_font_row('F', 3);
    check(__builtin_popcount(r0) >= 4 && __builtin_popcount(r3) < __builtin_popcount(r0),
          "F: a full top bar, a shorter middle");
    if (verbose)
        for (int r = 0; r < 8; r++) {
            printf("      ");
            for (int x = 0; x < 8; x++)
                putchar(debug_font_row('F', r) >> x & 1 ? '#' : '.');
            putchar('\n');
        }

    printf("%s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
