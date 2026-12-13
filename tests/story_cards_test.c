/* chexa-story-cards-test [--elf FILE] [-v]
 *
 * Story Mode's own OKE cards and teams (story data +0x2B74 / +0x2B78): a new story
 * shows 2 cards and 4 teams (8 cards once Select OKE Card opens), the Shop's Other items 0-3 add 6 cards each and 4-6
 * add 4 teams each (FUN_08a721a8), and Battle Mode shows all 32 / 16. Needs the
 * EBOOT (orig/EBOOT.elf) for the Shop's table; exits 77 without it. */
#include <stdio.h>
#include <string.h>

#include "gamedata.h"
#include "savedata.h"
#include "shop_menu.h"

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
    savedata_new_game();
    savedata_set_play_mode(1);
    check(savedata_cards_shown() == 2 && savedata_teams_shown() == 4, "a new story: 2 cards, 4 teams");

    shop_apply_other(0); /* an OKE card item: +6 */
    check(savedata_story_max_cards() == 8 && savedata_cards_shown() == 8, "card item: 2 + 6 cards");
    /* a lesson opening Select OKE Card first makes 2 into 8 (FUN_088e15e0), so the
     * four items reach the 32 */
    savedata_set_story_max_cards(8);
    for (int i = 0; i < 4; i++)
        shop_apply_other(i);
    check(savedata_cards_shown() == 32, "8 + all four card items: 32 cards");

    shop_apply_other(4); /* a team item: +4 */
    check(savedata_teams_shown() == 8, "team item: 8 teams");
    shop_apply_other(5);
    shop_apply_other(6);
    check(savedata_teams_shown() == 16, "all three team items: 16 teams");

    savedata_set_story_max_cards(0);
    savedata_set_story_max_teams(99);
    check(savedata_cards_shown() == 1 && savedata_teams_shown() == SAVE_TEAMS, "bad counts are kept in range");

    savedata_set_play_mode(0);
    check(savedata_cards_shown() == SAVE_CARDS && savedata_teams_shown() == SAVE_TEAMS, "Battle Mode: all 32 / 16");

    printf("story_cards: %d failures\n", fails);
    return fails ? 1 : 0;
}
