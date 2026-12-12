/* Checks Matchmaking's Transfer Match Data (src/game/match_export.c) and the MATCH /
 * RATE save kinds (src/game/savedata.c):
 *   chexa-match-transfer-test [SAVE_DIR] [--disc DIR] [--elf FILE]
 * Without the game's files: a Match Card with two teams (sharing an OKE card) is
 * exported, saved to ULJM05698MATCH, listed, read back and installed into a game whose
 * first slots are taken (status 3, members remapped), a file that doesn't fit is
 * refused, and deleting the installed card frees its teams and OKEs.
 * With the disc and EBOOT (CHEXA_DISC, orig/EBOOT.elf) it also checks Blowfish
 * against the standard test vector, the pack's key files, an encrypted (type 1) Match
 * file and the Export Results file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "blowfish.h"
#include "gamedata.h"
#include "match_export.h"
#include "psp_imports.h"
#include "psp_shim.h"
#include "savedata.h"

static int failures;

#define CHECK(cond, ...)                      \
    do {                                      \
        printf((cond) ? "ok    " : "FAIL  "); \
        if (!(cond))                          \
            failures++;                       \
        printf(__VA_ARGS__);                  \
        printf("\n");                         \
    } while (0)

static int32_t rd(const uint8_t *p)
{
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

static void wr(uint8_t *p, int32_t v)
{
    memcpy(p, &v, 4);
}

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

static void remove_tree(const char *root)
{
    if (SDL_GetPathInfo(root, NULL)) {
        SDL_EnumerateDirectory(root, remove_entry, NULL);
        SDL_RemovePath(root);
    }
}

static void make_card(int c, const char *name)
{
    OkeDataBase *k = &g_save.db.card[c];
    memset(k, 0, sizeof *k);
    wr(k->header, 1);
    snprintf((char *)k->header + 4, 0x1C, "%s", name);
    wr(k->hardware + 0x240, 0); /* body 0: weight 1 */
}

/* A Match Card of the player's with teams t0 and t1, battle order t1 then t0. */
static void make_match(int i, int t0, int t1)
{
    uint8_t *c = match_card(i);
    match_card_defaults(c);
    wr(c, 1);
    snprintf((char *)c + 4, 13, "Cup %d", i + 1);
    int teams[2] = {t0, t1};
    for (int e = 0; e < 2; e++) {
        wr(c + 0x24 + 0x1C * e, teams[e]);
        wr(c + 0x24 + 0x1C * e + 0x18, -1);
    }
    wr(c + 0x20, 2);
    wr(c + 0x1E4, 1);
    wr(c + 0x1E4 + 4, 0);
    wr(c + 0x224, 1);           /* Half-League */
    wr(c + 0x310 + 4 * 3, 1);   /* stage 3 */
    wr(c + 0x374, 1);
    wr(c + 0x378, 12345);
}

static void game_saves(void)
{
    static uint8_t file[MATCH_FILE_SIZE];
    savedata_new_game();
    /* teams 1 and 2: team 1 on cards 3 and 5, team 2 on card 5 only */
    make_card(3, "Three");
    make_card(5, "Five");
    savedata_team_create(0, "Red", "Me");
    savedata_team_set_member(0, 0, 3, 1);
    savedata_team_set_member(0, 1, 5, 2);
    savedata_team_create(1, "Blue", "Me");
    savedata_team_set_member(1, 0, 5, 0);
    make_match(2, 0, 1);

    bool built = match_export_build(2, file);
    CHECK(built, "card 3 exported");
    CHECK(!memcmp(file, "CEMD", 4) && rd(file + 4) == 0x148 && !strcmp((char *)file + 8, SAVE_VERSION) &&
              rd(file + 0x10) == 0,
          "header: CEMD, 0x148, version \"%s\", plain", (char *)file + 8);
    int teams = 0, okes = 0;
    CHECK(match_export_header_ok(file, MATCH_FILE_SIZE, &teams, &okes) && teams == 2 && okes == 2,
          "header counts: 2 teams, 2 different OKE cards (%d, %d)", teams, okes);
    const uint8_t *info = file + 0x148;
    const uint8_t *first = info + 0x144, *second = first + TEAM_CARD_SIZE;
    CHECK(!strcmp((char *)first + 0x250, "Blue") && !strcmp((char *)second + 0x250, "Red"),
          "teams in battle order: Blue then Red");
    CHECK(rd(first + 0x290 + 0x20) == 0 && rd(second + 0x290 + 0x20) == 1 && rd(second + 0x290 + 0x30 + 0x20) == 0,
          "members point at the file's cards (Blue 0, Red 1 and 0)");
    CHECK(!strcmp((char *)info + 0x3544 + 4, "Five") && !strcmp((char *)info + 0x3544 + 0x1EC0 + 4, "Three"),
          "each OKE card once, in the order met");
    CHECK(rd(info + 0x40D44) == 1 && rd(info + 0x40E30 + 12) == 1 && rd(info + 0x40E94) == 1 &&
              rd(info + 0x40E98) == 12345 && rd(info + 0x40EAC) == 0,
          "style, stages, fixed and seed copied; not rated");

    /* a card with one team isn't exported (2-16 teams) */
    make_match(4, 0, 1);
    wr(match_card(4) + 0x20, 1);
    static uint8_t bad[MATCH_FILE_SIZE];
    CHECK(!match_export_build(4, bad), "a card with one team is refused");

    /* the MATCH folder */
    savedata_transfer_file_set(SAVE_MATCH, file);
    savedata_save_start(SAVE_MATCH, "MATC1.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "MATC1.CHE saved");
    savedata_list_start(SAVE_MATCH);
    savedata_run(savedata_list_update);
    const SaveListEntry *list;
    int n = savedata_list(&list);
    CHECK(n == 1 && !strcmp(list[0].file, "MATC1.CHE") && !list[0].broken, "the MATCH list has MATC1.CHE");

    /* another game: card slots 0-1, team 0 taken */
    savedata_new_game();
    make_card(0, "Mine");
    make_card(1, "Mine2");
    savedata_team_create(0, "Mine", "Me");
    savedata_team_set_member(0, 0, 0, 0);
    make_match(0, 0, 0);
    savedata_load_start(SAVE_MATCH, "MATC1.CHE");
    CHECK(savedata_run(savedata_io_update) == 0, "MATC1.CHE read");
    memcpy(file, savedata_transfer_file(), MATCH_FILE_SIZE);
    CHECK(match_export_room(file) < 0, "it fits");
    int card = match_export_import(file, MATCH_FILE_SIZE);
    const uint8_t *c = card >= 0 ? match_card(card) : NULL;
    CHECK(card == 1 && rd(c) == 3 && !strcmp((char *)c + 4, "Cup 3"), "installed on card 2, status 3");
    CHECK(c && rd(c + 0x20) == 2 && rd(c + 0x24) == 1 && rd(c + 0x24 + 0x1C) == 2 && rd(c + 0x24 + 0x18) == 0 &&
              rd(c + 0x38C) == 0 && rd(c + 0x390) == 0,
          "entries: teams 2 and 3, flag 0");
    CHECK(savedata_team_status(1) == 3 && savedata_team_status(2) == 3 && savedata_card_status(2) == 3 &&
              savedata_card_status(3) == 3,
          "teams 2-3 and cards 3-4 installed (status 3)");
    CHECK(savedata_team_member(1, 0) == 2 && savedata_team_member(2, 0) == 3 && savedata_team_member(2, 1) == 2,
          "members remapped to cards 3 and 4 (%d; %d %d)", savedata_team_member(1, 0), savedata_team_member(2, 0),
          savedata_team_member(2, 1));
    CHECK(c && rd(c + 0x224) == 1 && rd(c + 0x374) == 1 && rd(c + 0x378) == 12345, "rules kept");

    /* room: fill the team slots */
    for (int t = 3; t < SAVE_TEAMS; t++)
        savedata_team_create(t, "Full", "Me");
    CHECK(match_export_room(file) == 0x23, "no team room -> help 0x23 (%d)", match_export_room(file));
    CHECK(match_export_import(file, MATCH_FILE_SIZE) < 0 && rd(match_card(2)) == 0, "and nothing is installed");
    for (int t = 3; t < SAVE_TEAMS; t++)
        savedata_team_delete(t);

    /* a damaged file */
    file[0x148 + 0x3C] = 1;
    CHECK(match_export_import(file, MATCH_FILE_SIZE) < 0, "a file with one team in its info is refused");

    /* delete: the installed card takes teams 2-3 and cards 3-4 along, not the player's */
    match_export_delete(1);
    CHECK(rd(match_card(1)) == 0 && savedata_team_status(1) == 0 && savedata_team_status(2) == 0 &&
              savedata_card_status(2) == 0 && savedata_card_status(3) == 0,
          "installed card deleted with its teams and OKEs");
    CHECK(savedata_team_status(0) == 1 && savedata_card_status(0) == 1 && rd(match_card(0)) == 1,
          "the player's own team, card and Match Card stay");
}

/* With the EBOOT and the disc: Blowfish, the keys, type 1 files and results. */
static void encrypted(void)
{
    Blowfish *bf = SDL_malloc(sizeof *bf);
    static const uint8_t zero_key[8];
    bool init = blowfish_init(bf, zero_key, 8);
    uint32_t l = 0, r = 0;
    blowfish_encrypt_block(bf, &l, &r);
    CHECK(init && l == 0x4EF99745u && r == 0x6198DD78u, "Blowfish: the standard zero-key vector (%08X %08X)", l, r);
    blowfish_decrypt_block(bf, &l, &r);
    CHECK(l == 0 && r == 0, "and back");

    uint8_t key[BLOWFISH_KEY_MAX];
    int km = blowfish_pack_key("key/match.dat", key), kr = blowfish_pack_key("key/rating.dat", key);
    CHECK(km > 0 && kr > 0, "the pack has key/match.dat (%d bytes) and key/rating.dat (%d bytes)", km, kr);

    /* a type 1 file: the info encrypted with key/match.dat */
    static uint8_t file[MATCH_FILE_SIZE];
    savedata_new_game();
    make_card(3, "Three");
    make_card(5, "Five");
    savedata_team_create(0, "Red", "Me");
    savedata_team_set_member(0, 0, 3, 1);
    savedata_team_create(1, "Blue", "Me");
    savedata_team_set_member(1, 0, 5, 0);
    make_match(2, 0, 1);
    CHECK(match_export_build(2, file), "card exported (with the EBOOT's OKE weights)");
    /* make it a rated file: ids for the card and each team, flag 1 */
    uint8_t *info = file + 0x148;
    for (int t = 0; t < 2; t++)
        memset(info + 0x44 + 0x10 * t, 0x30 + t, 0x10);
    memset(info + 0x40E9C, 0x55, 0x10);
    wr(info + 0x40EAC, 1);
    blowfish_pack_key("key/match.dat", key);
    blowfish_init(bf, key, (size_t)km);
    blowfish_encrypt(bf, info, info, 0x40EB0);
    wr(file + 0x10, 1);
    savedata_new_game();
    int card = match_export_import(file, MATCH_FILE_SIZE);
    const uint8_t *c = card >= 0 ? match_card(card) : NULL;
    CHECK(card == 0 && rd(c) == 3 && rd(c + 0x38C) == 1 && c[0x37C] == 0x55 && c[0x24 + 4] == 0x30 &&
              rd(c + 0x24 + 0x18) == 1,
          "an encrypted, rated file is installed (card id, team ids, flag 1)");

    /* Export Results: refused until the card is installed with ids; then encrypted */
    static uint8_t rate[RATE_FILE_SIZE];
    CHECK(!match_export_rating(1, rate), "an unused card has no results");
    wr((uint8_t *)match_card(0) + 0x24 + 0x14, 7);
    bool rated = match_export_rating(0, rate);
    CHECK(rated && !memcmp(rate, "CERD", 4) && rd(rate + 4) == 0x28 && rd(rate + 0x10) == 1, "results file: CERD, type 1");
    blowfish_pack_key("key/rating.dat", key);
    blowfish_init(bf, key, (size_t)kr);
    uint8_t body[0x1B8];
    blowfish_decrypt(bf, rate + 0x28, body, sizeof body);
    CHECK(rd(body) == 0x20 && body[0x20] == 0x55 && rd(body + 0x30) == 2 && body[0x34] == 0x30 && rd(body + 0x44) == 7,
          "decrypted: card id, 2 entries, first team's id and rating");
    SDL_free(bf);
}

int main(int argc, char **argv)
{
    const char *root = "match-transfer-test", *disc = getenv("CHEXA_DISC"), *elf = "orig/EBOOT.elf";
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc)
            disc = argv[++i];
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
        else
            root = argv[i];
    }
    remove_tree(root);
    psp_savedata_set_root(root);
    game_saves();
    if (psp_io_mount_disc(disc) && gamedata_open(elf))
        encrypted();
    else
        printf("skip  the encrypted checks: no disc at %s or no EBOOT at %s\n", disc, elf);
    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
