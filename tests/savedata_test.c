/* Checks the save-data path without the game's files: the sceUtilitySavedata shim
 * (src/platform/savedata.c) under the ported CSaveMngr sequences (src/game/savedata.c).
 *   chexa-savedata-test [DIR]   (default: a fresh folder under the build directory)
 * Start-up check on an empty folder creates the system data, the next one loads it;
 * a Battle Data save round-trips its cards; FILES lists it and tells broken files;
 * a Story Data save round-trips the Story Mode block in its own folder; Team
 * Formation's transfers (team_trade.c) export a team file, import it and install a
 * team of another save. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <sys/stat.h>
#include <unistd.h>

#include "psp_imports.h"
#include "psp_shim.h"
#include "savedata.h"
#include "sound.h"
#include "save_files.h"
#include "team_trade.h"

static int failures;

#define CHECK(cond, ...)                         \
    do {                                         \
        printf((cond) ? "ok    " : "FAIL  ");    \
        if (!(cond))                             \
            failures++;                          \
        printf(__VA_ARGS__);                     \
        printf("\n");                            \
    } while (0)

static long size_of(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

/* Deletes a folder and everything in it (SDL's file calls: Linux and Windows). */
static SDL_EnumerationResult remove_entry(void *userdata, const char *dir, const char *name)
{
    (void)userdata;
    char path[1024];
    snprintf(path, sizeof path, "%s%s", dir, name);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
        SDL_EnumerateDirectory(path, remove_entry, NULL);
    SDL_RemovePath(path);
    return SDL_ENUM_CONTINUE;
}

static bool remove_tree(const char *root)
{
    if (!SDL_GetPathInfo(root, NULL))
        return true;
    SDL_EnumerateDirectory(root, remove_entry, NULL);
    return SDL_RemovePath(root);
}

int main(int argc, char **argv)
{
    char root[512];
    snprintf(root, sizeof root, "%s", argc > 1 ? argv[1] : "savedata-test");
    if (!remove_tree(root)) {
        printf("FAIL: can't empty %s: %s\n", root, SDL_GetError());
        return 1;
    }
    psp_savedata_set_root(root);
    char path[700];

    /* Start-up check, first run: nothing there, so the system data is created. */
    savedata_check_start();
    CHECK(savedata_run(savedata_check_update) == 0, "start-up check on an empty folder");
    snprintf(path, sizeof path, "%s/ULJM05698/DATA.BIN", root);
    CHECK(size_of(path) == SYSTEM_DATA_SIZE, "%s is 0x7C bytes (%ld)", path, size_of(path));
    snprintf(path, sizeof path, "%s/ULJM05698/PARAM.SFO", root);
    CHECK(size_of(path) > 0, "PARAM.SFO written");

    /* Second run: loaded. Set the Story Mode flag (+0x74) in the file to see it come back. */
    snprintf(path, sizeof path, "%s/ULJM05698/DATA.BIN", root);
    FILE *sys = fopen(path, "r+b");
    if (sys) {
        fseek(sys, 0x74, SEEK_SET);
        fputc(1, sys);
        fclose(sys);
    }
    savedata_check_start(); /* resets the block to the defaults */
    CHECK(!savedata_story_completed(), "defaults before the check");
    CHECK(savedata_run(savedata_check_update) == 0, "start-up check with data");
    CHECK(savedata_story_completed(), "the saved block came back (Story Mode flag set)");

    /* Sound Levels' volumes: a new system block has music 1, effects 1, voice 0
     * (FUN_0889c0c0); a set value reads back and goes into the categories. */
    savedata_new_system();
    CHECK(savedata_volume(0) == 1.0f && savedata_volume(1) == 1.0f && savedata_volume(2) == 0.0f,
          "new system volumes 1 / 1 / 0");
    savedata_apply_volumes();
    CHECK(savedata_volume(2) == 1.0f && sound_category_volume(SOUND_CAT_VOICE) == 1.0f,
          "untouched defaults: the voice starts at full (port)");
    savedata_set_volume(0, 64.0f / 128.0f);
    savedata_set_volume(1, 32.0f / 128.0f);
    savedata_set_volume(2, 16.0f / 128.0f);
    savedata_apply_volumes();
    CHECK(savedata_volume(0) == 0.5f && sound_category_volume(SOUND_CAT_MUSIC) == 0.5f, "music volume 0.5 applied");
    CHECK(sound_category_volume(SOUND_CAT_SE) == 0.25f && sound_category_volume(SOUND_CATS - 1) == 0.25f,
          "effect volume 0.25 in every effect category");
    CHECK(sound_category_volume(SOUND_CAT_VOICE) == 0.125f, "voice volume 0.125 applied");

    /* Battle Data: two cards, saved, cleared, listed, loaded. */
    savedata_new_game();
    for (int i = 0; i < 2; i++) {
        OkeDataBase *c = &g_save.db.card[i * 5];
        c->header[0] = 1;
        snprintf((char *)c->header + 4, 0x1C, "Unit %d", i);
        c->software.width[0] = 7 + i;
    }
    memcpy(g_save.battle, "PLAYER", 6);
    /* A team card: team 3 with cards 6 and 1 on spots 4 and 0. */
    savedata_team_create(2, "Squad", "Owner");
    savedata_team_set_member(2, 0, 5, 4);
    savedata_team_set_member(2, 1, 0, 0);
    CHECK(savedata_team_status(2) == 1 && savedata_team_count(2) == 2, "team 3 made with two members");
    CHECK(savedata_team_member(2, 2) == -1 && savedata_team_spot(2, 2) == -1, "its third slot is empty");
    /* The player's name: the System Menu's Change Player Name also renames the owner
     * of the player's teams (FUN_08ab7258); a new Battle Mode game's only the block
     * (FUN_088d5a70). At most 12 characters, as the keyboard takes. */
    {
        char got[PLAYER_NAME_INPUT + 1];
        savedata_player_name(got, sizeof got);
        CHECK(!strcmp(got, "PLAYER"), "the player's name is read from the Battle Mode block (\"%s\")", got);
        uint8_t *team = (uint8_t *)g_save.db.team[2];
        savedata_set_player_name("NEWNAME", false);
        CHECK(!strcmp((char *)g_save.battle, "NEWNAME") && !strcmp((char *)team + 0x269, "Owner"),
              "a new game's name leaves the teams' owner alone");
        savedata_set_player_name("RENAMED", true);
        CHECK(!strcmp((char *)g_save.battle, "RENAMED") && !strcmp((char *)team + 0x269, "RENAMED"),
              "Change Player Name renames the owner of the player's team");
        savedata_set_player_name("ABCDEFGHIJKLMNOP", true);
        savedata_player_name(got, sizeof got);
        CHECK(!strcmp(got, "ABCDEFGHIJKL"), "names are cut to 12 characters (\"%s\")", got);
        memcpy(g_save.battle, "PLAYER\0", 7);
    }
    /* Notes' template files (CCommentSceneDataBase +0x45348): a new game names them
     * "Template File 1".. with none saved; one saved here must come back with the file. */
    CHECK(!strcmp(savedata_note_template_name(0), "Template File 1") &&
              !strcmp(savedata_note_template_name(7), "Template File 8"),
          "new game: templates named \"%s\" .. \"%s\"", savedata_note_template_name(0), savedata_note_template_name(7));
    CHECK(!savedata_note_template_saved(0) && !savedata_note_template_saved(7), "new game: no template saved");
    CHECK((uint8_t *)savedata_note_template(1) - (uint8_t *)&g_save.db == 0x45348 + NOTE_TEMPLATE_SIZE,
          "template 2 at +0x45348 + 0x4B4");
    savedata_set_note_template_name(2, "MY TACTICS");
    savedata_set_note_template_saved(2, true);
    savedata_note_template(2)[0] = 3; /* note 1's tag: a square */
    savedata_set_note_template_name(3, "123456789012345678901"); /* 21 characters: refused */
    CHECK(!strcmp(savedata_note_template_name(3), "Template File 4"), "a name over 0x14 characters is refused");
    savedata_save_start(SAVE_BATTLE, "UNIT.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "save UNIT.CHE (new: MAKEDATA)");
    snprintf(path, sizeof path, "%s/ULJM05698B/UNIT.CHE", root);
    CHECK(size_of(path) == BATTLE_SAVE_SIZE, "UNIT.CHE is 0x%X bytes (%ld)", BATTLE_SAVE_SIZE, size_of(path));
    savedata_save_start(SAVE_BATTLE, "UNIT.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "save UNIT.CHE again (existing: WRITE)");

    /* A file of the wrong size and one that isn't game data. */
    snprintf(path, sizeof path, "%s/ULJM05698B/SHORT.CHE", root);
    FILE *f = fopen(path, "wb");
    if (f) {
        fputs("0.0.44", f);
        fclose(f);
    }
    snprintf(path, sizeof path, "%s/ULJM05698B/NOTES.TXT", root);
    f = fopen(path, "wb");
    if (f)
        fclose(f);

    savedata_list_start(SAVE_BATTLE);
    savedata_run(savedata_list_update);
    const SaveListEntry *list;
    int n = savedata_list(&list);
    CHECK(n == 2, "the list holds the two .CHE files (%d)", n);
    int good = -1, bad = -1;
    for (int i = 0; i < n; i++) {
        if (!strcmp(list[i].file, "UNIT.CHE"))
            good = list[i].broken ? -2 : i;
        if (!strcmp(list[i].file, "SHORT.CHE"))
            bad = list[i].broken ? i : -2;
    }
    CHECK(good >= 0, "UNIT.CHE listed as good");
    CHECK(bad >= 0, "SHORT.CHE listed as broken");

    /* Several saves of a kind (CSaveMngr's list, FUN_08a672f8): each name its own
     * file, all of them listed, and the save list's New Data entry after them. */
    static const char *k_slots[] = {"SLOTA.CHE", "SLOTB.CHE", "SLOTC.CHE", "SLOTD.CHE", "SLOTE.CHE"};
    for (int i = 0; i < 5; i++) {
        g_save.battle[0x10] = (uint8_t)(0x40 + i);
        savedata_save_start(SAVE_BATTLE, k_slots[i]);
        CHECK(savedata_run(savedata_io_update) == 0, "save %s", k_slots[i]);
    }
    SaveFiles pick;
    save_files_open(&pick, SAVE_BATTLE, true);
    for (int i = 0; i < 10 && save_files_update(&pick, 1.0f / 60) == SAVE_FILES_RUNNING && pick.count == 0; i++)
        ;
    n = savedata_list(&list);
    CHECK(n == 7, "seven files listed, five slots and the two before (%d)", n);
    CHECK(pick.count == n + 1, "the save list adds New Data after them (%d entries)", pick.count);
    for (int i = 0; i < 5; i++) {
        bool found = false;
        for (int j = 0; j < n; j++)
            found |= !strcmp(list[j].file, k_slots[i]);
        CHECK(found, "%s listed", k_slots[i]);
    }
    save_files_open(&pick, SAVE_BATTLE, false);
    for (int i = 0; i < 10 && pick.count == 0; i++)
        save_files_update(&pick, 1.0f / 60);
    CHECK(pick.count == n, "the load list has no New Data (%d entries)", pick.count);
    savedata_load_start(SAVE_BATTLE, "SLOTC.CHE");
    CHECK(savedata_run(savedata_io_update) == 0 && g_save.battle[0x10] == 0x42, "SLOTC.CHE loads its own data");
    CHECK(save_files_name_ok("NEWDATA") && save_files_name_ok("A1"), "names of A-Z and 0-9 are taken");
    CHECK(!save_files_name_ok("ICONX") && !save_files_name_ok("PIC1") && !save_files_name_ok("SND") &&
              !save_files_name_ok("low") && !save_files_name_ok("TOOLONGNM") && !save_files_name_ok(""),
          "ICON / PIC / SND starts, lower case, over 8 and empty are refused");

    savedata_new_game();
    CHECK(!savedata_card_used(0), "new game: card 1 blank");
    savedata_load_start(SAVE_BATTLE, "UNIT.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "load UNIT.CHE");
    char name[32];
    savedata_card_name(5, name, sizeof name);
    CHECK(savedata_card_used(0) && savedata_card_used(5) && !savedata_card_used(1), "cards 1 and 6 in use");
    CHECK(!strcmp(name, "Unit 1"), "card 6 is named \"%s\"", name);
    CHECK(savedata_card(5)->software.width[0] == 8, "card 6's program came back");
    CHECK(!strcmp(g_save.battle_file, "UNIT.CHE"), "the loaded file is remembered");
    CHECK(savedata_note_template_saved(2) && !strcmp(savedata_note_template_name(2), "MY TACTICS") &&
              savedata_note_template(2)[0] == 3,
          "template 3 came back (\"%s\")", savedata_note_template_name(2));
    char team[TEAM_NAME_MAX + 1];
    savedata_team_name(2, team, sizeof team);
    CHECK(!strcmp(team, "Squad") && savedata_team_member(2, 0) == 5 && savedata_team_spot(2, 0) == 4 &&
              savedata_team_member(2, 1) == 0 && savedata_team_spot(2, 1) == 0,
          "team 3 came back (\"%s\", cards %d/%d)", team, savedata_team_member(2, 0), savedata_team_member(2, 1));
    CHECK(savedata_team_status(0) == 0, "team 1 still unused");
    savedata_team_set_member(2, 0, -1, 4);
    CHECK(savedata_team_member(2, 0) == -1 && savedata_team_spot(2, 0) == -1 && savedata_team_count(2) == 1,
          "unregistering clears the card and the spot");
    savedata_team_delete(2);
    CHECK(savedata_team_status(2) == 0, "a deleted team is unused");

    /* Battle Arena medals: opponent n's result is the record word at REC_ARENA + 4 + 4n
     * (FUN_088214a8), read by the opponent list and the info window. */
    for (int i = 0; i < 3; i++)
        savedata_record_add(REC_ARENA + 4 + 4 * 57);
    savedata_record_add(REC_ARENA + 4 + 4 * 99);
    CHECK(savedata_arena_result(57) == 3 && savedata_arena_result(99) == 1 && savedata_arena_result(0) == 0,
          "arena medals read back (gold %d, bronze %d)", savedata_arena_result(57), savedata_arena_result(99));
    CHECK(savedata_arena_result(-1) == 0 && savedata_arena_result(100) == 0, "out-of-range opponents read 0");
    CHECK(savedata_arena_result_count(3) >= 1, "the gold count includes opponent 57");

    savedata_load_start(SAVE_BATTLE, "SHORT.CHE");
    CHECK(savedata_run(savedata_io_update) != 0, "loading SHORT.CHE fails");
    savedata_load_start(SAVE_BATTLE, "NONE.CHE");
    CHECK(savedata_run(savedata_io_update) == SCE_UTILITY_SAVEDATA_ERROR_RW_FILE_NOT_FOUND,
          "loading a missing file gives RW_FILE_NOT_FOUND");

    /* Story Data: ULJM05698S, the shared block and the Story Mode block. */
    savedata_new_game();
    savedata_story_new();
    CHECK(savedata_story_step() == STORY_STEP_NONE, "new story: no step yet");
    savedata_set_story_step(0x30);
    savedata_set_story_battle(0x26);
    savedata_set_story_script("adv/mission01.chs");
    CHECK(savedata_story_field_hide(0xD, 0, "mission01") && savedata_story_field_hide(0xD, 3, "mission01b"),
          "two hidden scripts");
    savedata_story_field_clear(0xD, 0);
    savedata_save_start(SAVE_STORY, "STORY.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "save STORY.CHE");
    snprintf(path, sizeof path, "%s/%sS/STORY.CHE", root, SAVE_GAME_NAME);
    CHECK(size_of(path) == STORY_SAVE_SIZE, "STORY.CHE is 0x%X bytes (%ld)", STORY_SAVE_SIZE, size_of(path));
    savedata_new_game();
    CHECK(savedata_story_step() == STORY_STEP_NONE, "a new game clears the story");
    savedata_list_start(SAVE_STORY);
    savedata_run(savedata_list_update);
    n = savedata_list(&list);
    CHECK(n == 1 && !strcmp(list[0].file, "STORY.CHE") && !list[0].broken, "the Story Data list has STORY.CHE");
    savedata_load_start(SAVE_STORY, "STORY.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "load STORY.CHE");
    CHECK(savedata_story_step() == 0x30 && savedata_story_battle() == 0x26 &&
              !strcmp(savedata_story_script(), "adv/mission01.chs"),
          "the story came back (step %d, battle %d)", savedata_story_step(), savedata_story_battle());
    const char *hidden = savedata_story_field_seek(0xD, 3);
    CHECK(!savedata_story_field_exists(0xD, 0) && hidden && !strcmp(hidden, "mission01b"),
          "the hidden scripts came back");
    CHECK(!strcmp(g_save.story_file, "STORY.CHE"), "the loaded story file is remembered");
    savedata_load_start(SAVE_BATTLE, "STORY.CHE");
    CHECK(savedata_run(savedata_io_update) != 0, "STORY.CHE isn't Battle Data");

    /* Transfer Team Data: team 1 on cards 4, 1 and 4 again, exported, then imported
     * into a game whose cards 1-2 are taken. */
    savedata_new_game();
    for (int i = 0; i < 4; i++)
        g_save.db.card[i].header[0] = i == 0 || i == 3;
    snprintf((char *)g_save.db.card[3].header + 4, 0x1C, "Four");
    savedata_team_create(0, "Trade", "Owner");
    savedata_team_set_member(0, 0, 3, 4);
    savedata_team_set_member(0, 1, 0, 3);
    savedata_team_set_member(0, 2, 3, 5);
    static uint8_t file[TEAM_FILE_SIZE];
    bool exported = team_trade_export(0, file);
    CHECK(exported, "team 1 exported");
    uint32_t count, member0, member2;
    memcpy(&count, file + 8, 4);
    memcpy(&member0, file + 0x30 + 0x290 + 0x20, 4);
    memcpy(&member2, file + 0x30 + 0x290 + 0x60 + 0x20, 4);
    CHECK(!memcmp(file, "CETD", 4) && count == 2 && member0 == 0 && member2 == 0,
          "the file: CETD, 2 cards, the third member on the first's card (%u, %u, %u)", count, member0, member2);
    savedata_team_file_set(file);
    savedata_save_start(SAVE_TEAM, "TEAM1.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "save TEAM1.CHE");
    snprintf(path, sizeof path, "%s/%sTEAM/TEAM1.CHE", root, SAVE_GAME_NAME);
    CHECK(size_of(path) == TEAM_FILE_SIZE, "TEAM1.CHE is 0x%X bytes (%ld)", TEAM_FILE_SIZE, size_of(path));
    savedata_new_game();
    g_save.db.card[0].header[0] = g_save.db.card[1].header[0] = 1;
    savedata_team_create(0, "Mine", "Me");
    savedata_load_start(SAVE_TEAM, "TEAM1.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "load TEAM1.CHE");
    int t = team_trade_import(savedata_team_file());
    char card_name[32];
    savedata_card_name(2, card_name, sizeof card_name);
    CHECK(t == 1 && savedata_team_status(1) == 2 && savedata_team_count(1) == 3, "installed as team 2, status 2");
    CHECK(savedata_team_member(1, 0) == 2 && savedata_team_member(1, 2) == 2 && savedata_team_member(1, 1) == 3,
          "members on the new cards (%d, %d, %d)", savedata_team_member(1, 0), savedata_team_member(1, 1),
          savedata_team_member(1, 2));
    CHECK(savedata_card_status(2) == 2 && savedata_card_status(3) == 2 && !strcmp(card_name, "Four") &&
              team_trade_cards_used() == 4,
          "two cards installed, status 2 (\"%s\")", card_name);
    file[0x40] ^= 1;
    int bad_import = team_trade_import(file);
    CHECK(bad_import < 0 && team_trade_teams_used() == 2, "a file whose sum is off isn't installed");

    /* From Save Data: UNIT.CHE's team 3 (cards 6 and 1) read without loading it. */
    savedata_peek_start(SAVE_BATTLE, "UNIT.CHE");
    int32_t peeked = savedata_run(savedata_io_update);
    CHECK(peeked == 0 && savedata_team_count(1) == 3, "UNIT.CHE peeked, the game kept");
    bool unused = team_trade_install(savedata_peeked(), 0);
    CHECK(!unused, "an unused team isn't installed");
    bool installed = team_trade_install(savedata_peeked(), 2);
    CHECK(installed && savedata_team_status(2) == 2 &&
              savedata_team_member(2, 0) == 4 && savedata_team_member(2, 1) == 5 && team_trade_cards_used() == 6,
          "UNIT.CHE's team 3 installed as team 3 on cards 5 and 6");

    /* The battle records (+0x481F0): AddBattle adds one, at most 99999; the Victory
     * Points word follows them at +0x48394 (0x481F0 + 0x1A4). */
    int runs = savedata_record_word(REC_TEST_RUNS);
    savedata_record_add(REC_TEST_RUNS);
    int money = savedata_money();
    CHECK(savedata_record_word(REC_TEST_RUNS) == runs + 1 && savedata_money() == money,
          "Test Programs Run %d -> %d, Victory Points untouched (%d)", runs, savedata_record_word(REC_TEST_RUNS), money);
    savedata_record_add(REC_MISSIONS_DONE);
    CHECK(savedata_money() == money, "the last record word (+0x1A0) is below the Victory Points");
    CHECK(savedata_record_word(0x1A4) == 0 && savedata_record_word(2) == 0, "offsets outside the records read 0");

    /* The Test Program's settings (CBattleParam +0x40C40, stage +0x41300) and the
     * battle teams: a new game's, the setters' ranges, the repair of zeroed blocks. */
    savedata_new_game();
    CHECK(savedata_test_map_size() == 540 && savedata_test_time() == 120 && savedata_test_barricade() == 1 &&
              savedata_test_stage() == 0x19,
          "new game: 540 m, 120 s, barricade 1, stage 25 (%d, %d, %d, %d)", savedata_test_map_size(),
          savedata_test_time(), savedata_test_barricade(), savedata_test_stage());
    CHECK(savedata_team_member(BATTLE_TEAM(0), 0) == -1 && savedata_team_spot(BATTLE_TEAM(1), 2) == -1,
          "new game: the battle teams have no members");
    savedata_set_test_time(20);
    savedata_set_test_time(310);
    savedata_set_test_map_size(100);
    savedata_set_test_barricade(3);
    CHECK(savedata_test_time() == 120 && savedata_test_map_size() == 540 && savedata_test_barricade() == 1,
          "out-of-range settings are refused");
    savedata_set_test_time(90);
    savedata_set_test_map_size(360);
    CHECK(savedata_test_off_map() == 1, "new game: 1 s off the map (%d)", savedata_test_off_map());
    savedata_set_test_off_map(11);
    savedata_set_test_off_map(7);
    CHECK(savedata_test_off_map() == 7, "off the map: 11 refused, 7 kept (%d)", savedata_test_off_map());
    savedata_set_test_barricade(0);
    savedata_set_test_stage(4);
    {
        float f;
        memcpy(&f, (uint8_t *)&g_save.db + 0x40C40 + 8, 4);
        CHECK(savedata_test_time() == 90 && f == 90.0f && savedata_test_map_size() == 360 &&
                  savedata_test_barricade() == 0 && savedata_test_stage() == 4,
              "settings kept as the game keeps them (time %g at +8)", f);
    }
    savedata_team_set_member(BATTLE_TEAM(0), 0, SIM_CARD_FIRST, 4);
    savedata_team_set_member(SAVE_TEAMS - 1, 0, SIM_CARD_FIRST, 4);
    CHECK(savedata_team_member(BATTLE_TEAM(0), 0) == SIM_CARD_FIRST && savedata_team_spot(BATTLE_TEAM(0), 0) == 4,
          "a battle team takes a simulation OKE");
    CHECK(savedata_team_member(SAVE_TEAMS - 1, 0) == -1, "a team card doesn't");
    memset((uint8_t *)&g_save.db + 0x40C40, 0, 0x34);
    memset((uint8_t *)&g_save.db + 0x40C80 + TEAM_CARD_SIZE + 0x290, 0, 0x90);
    CHECK(savedata_team_member(BATTLE_TEAM(1), 0) == 0, "zeroed entries read as card 1 before the repair");
    savedata_test_repair();
    CHECK(savedata_test_time() == 120 && savedata_test_map_size() == 540 &&
              savedata_team_member(BATTLE_TEAM(1), 0) == -1 && savedata_team_member(BATTLE_TEAM(0), 0) == SIM_CARD_FIRST,
          "the repair restores the new game's settings and empties zeroed members only");

    /* Replay Data: the folder REPLAY<n> made empty, a file of any size saved, listed,
     * read back and deleted (replay_files.c's sequences). */
    savedata_set_replay_folder(3);
    savedata_list_start(SAVE_REPLAY);
    savedata_run(savedata_list_update);
    CHECK(!savedata_list_found(), "no REPLAY3 folder yet");
    savedata_replay_folder_start();
    int32_t made = savedata_run(savedata_io_update);
    snprintf(path, sizeof path, "%s/%sREPLAY3/PARAM.SFO", root, SAVE_GAME_NAME);
    CHECK(made == 0 && size_of(path) > 0, "REPLAY3 made with its PARAM.SFO");
    savedata_list_start(SAVE_REPLAY);
    savedata_run(savedata_list_update);
    const SaveListEntry *rl;
    CHECK(savedata_list_found() && savedata_list(&rl) == 0, "REPLAY3 found, empty");
    static uint8_t rbytes[5000];
    for (size_t i = 0; i < sizeof rbytes; i++)
        rbytes[i] = (uint8_t)(i * 7);
    savedata_replay_file_set(rbytes, sizeof rbytes);
    savedata_save_start(SAVE_REPLAY, "REPL1.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "REPL1.CHE saved");
    savedata_list_start(SAVE_REPLAY);
    savedata_run(savedata_list_update);
    CHECK(savedata_list(&rl) == 1 && !strcmp(rl[0].file, "REPL1.CHE") && !rl[0].broken, "REPL1.CHE listed");
    savedata_replay_file_set(rbytes, 10); /* to see the load replace it */
    savedata_load_start(SAVE_REPLAY, "REPL1.CHE");
    size_t rsize = 0;
    int32_t rread = savedata_run(savedata_io_update);
    const uint8_t *rdata = savedata_replay_file(&rsize);
    CHECK(rread == 0 && rsize == sizeof rbytes && !memcmp(rdata, rbytes, sizeof rbytes), "REPL1.CHE read back (%zu)",
          rsize);
    savedata_erase_start(SAVE_REPLAY, "REPL1.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "REPL1.CHE deleted");
    savedata_list_start(SAVE_REPLAY);
    savedata_run(savedata_list_update);
    CHECK(savedata_list_found() && savedata_list(&rl) == 0, "the folder stays, empty");
    /* Select Replay Folder: REPLAY7 made without changing the folder number, then both
     * folders listed (replay_folders.c). */
    savedata_replay_folder_make_start(7);
    CHECK(savedata_run(savedata_io_update) == 0 && savedata_replay_folder() == 3, "REPLAY7 made, folder still 3");
    savedata_replay_folders_start();
    CHECK(savedata_run(savedata_list_update) == 0, "folders listed");
    const ReplayFolder *rf;
    int nf = savedata_replay_folders(&rf), seen = 0;
    for (int i = 0; i < nf; i++)
        seen |= 1 << rf[i].number;
    CHECK(nf == 2 && seen == (1 << 3 | 1 << 7), "REPLAY3 and REPLAY7 listed");
    savedata_set_replay_folder(0);

    printf(failures ? "%d failure(s)\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
