/* The game's save data: CSaveMngr / CUtility / CSystemMngr's save paths, and the
 * CCarnageHeart blocks they store. See docs/screens.md ("Save data").
 *
 * Three kinds of save are ported:
 *   - System data: ULJM05698/DATA.BIN, the 0x7C-byte block at CCarnageHeart + 0x3AE00
 *     (sound volumes, options, the Story Mode flag, play time). Checked at start-up
 *     (CSaveMngr save type 4, exec type 3): loaded when it exists, created when not.
 *   - Battle Data: ULJM05698B/<NAME>.CHE, one file per save the player names:
 *     the version "0.0.44", the shared block (CCarnageHeart + 0x3AE80, 0x483A0 bytes:
 *     the 32 OKE cards first) and the Battle Mode block (+0x860F0, 0x431C bytes).
 *   - Story Data: ULJM05698S/<NAME>.CHE, the same with the Story Mode block
 *     (CScenarioModeDataBase, +0x83570, 0x2B80 bytes) in place of the Battle Mode one.
 *
 * The sequences run through sceUtilitySavedata* one call per frame, as the game's do;
 * their *_update functions return 1 while running and 0 when done. */
#ifndef GAME_SAVEDATA_H
#define GAME_SAVEDATA_H

#include <stdbool.h>
#include <stdint.h>

#include "okedb.h"
#include "psp_types.h"

#define SAVE_GAME_NAME "ULJM05698"
#define SAVE_VERSION "0.0.44"           /* CSystemMngr's data version (0x08c8b760..) */
#define SYSTEM_DATA_SIZE 0x7C           /* CSystemMngr::GetSaveSize (FUN_08ab8114), type 4 */
#define GAME_DB_SIZE 0x483A0            /* CCarnageHeart + 0x3AE80 */
#define BATTLE_DATA_SIZE 0x431C         /* CCarnageHeart + 0x860F0 */
#define BATTLE_SAVE_SIZE (6 + GAME_DB_SIZE + BATTLE_DATA_SIZE) /* strlen(version) + 0x4C6BC */
#define STORY_DATA_SIZE 0x2B80          /* CCarnageHeart + 0x83570 */
#define STORY_SAVE_SIZE (6 + GAME_DB_SIZE + STORY_DATA_SIZE)   /* strlen(version) + 0x4AF20 */
#define SAVE_CARDS 32                   /* FUN_0889ec18 */
#define SAVE_TEAMS 16
/* The game-common block's cards follow the saved ones (FUN_0889eaf8: card - 32 at
 * CCarnageHeart + 0x8A410, 0x42 in all, FUN_0889ec10). CCarnageHeart::Reinitialize
 * (FUN_0889f260) loads the two simulation OKEs, preset/oke_t01_1.bin and _2.bin,
 * into 32 + 6 and 32 + 7 on every start; they aren't saved. */
#define ALL_CARDS 0x42
#define SIM_CARD_FIRST (SAVE_CARDS + 6)
#define SIM_CARDS 2
/* The two battle teams (CGameCommonDataBase + 0x40, FUN_08ad34cc): team 0 the Test
 * Program's Enemy, team 1 its Friend. The team functions take them as these numbers. */
#define BATTLE_TEAM(side) (SAVE_TEAMS + (side))
#define TEAM_CARD_SIZE 0x340
#define SAVE_FILE_MAX 13                /* "NAMENAME.CHE" + NUL */
#define SAVE_LIST_MAX 0x400 /* the FILES buffer FUN_08a672f8 lists (0x14000 bytes of 0x50) */

/* The shared block (FUN_0889c92c): 32 COkeDataBase cards, 16 team cards, then the
 * rest (rankings, shop, matches...), kept as bytes. */
typedef struct GameDataBase {
    OkeDataBase card[SAVE_CARDS];                 /* 0x00000 */
    uint8_t team[SAVE_TEAMS][TEAM_CARD_SIZE];     /* 0x3D800 */
    uint8_t rest[GAME_DB_SIZE - 0x3D800 - SAVE_TEAMS * TEAM_CARD_SIZE]; /* 0x40C00 */
} GameDataBase;

_Static_assert(sizeof(GameDataBase) == GAME_DB_SIZE, "CCarnageHeart shared block");

typedef struct SaveState {
    uint8_t system[SYSTEM_DATA_SIZE];
    GameDataBase db;
    uint8_t battle[BATTLE_DATA_SIZE];
    uint8_t story[STORY_DATA_SIZE];
    char battle_file[SAVE_FILE_MAX]; /* the Battle Data file loaded or last saved, "" none */
    char story_file[SAVE_FILE_MAX];  /* the same for Story Data */
} SaveState;

/* The game-save kinds (CSystemMngr save types; save names "S" / "B" / "TEAM" from
 * 0x08c858f8). SAVE_TEAM is the Team Data folder of Team Formation's Team Trade Folder:
 * ULJM05698TEAM/TEAM<n>.CHE, one CExportTeamData each (TEAM_FILE_SIZE bytes).
 * SAVE_REPLAY is a Replay Data folder, ULJM05698REPLAY<n> ("REPLAY%d", the folder
 * number savedata_replay_folder()), with REPL<n>.CHE files: the port's own replays
 * (replay.h), of any size. */
/* SAVE_MATCH and SAVE_RATE are Matchmaking's Transfer Match Data folders (CSaveMngr
 * types 7 and 8, CMatchFileWnd): ULJM05698MATCH/<NAME>.CHE, one CExportMatchData each,
 * and ULJM05698RATE/<NAME>.CHE, one CExportRatingData each (match_export.h). */
typedef enum {
    SAVE_STORY = 1,
    SAVE_BATTLE = 2,
    SAVE_REPLAY = 3,
    SAVE_TEAM = 5,
    SAVE_MATCH = 7,
    SAVE_RATE = 8,
} SaveKind;
#define TEAM_FILE_SIZE 0x5FC0           /* FUN_08ab8114 type 5 */
#define MATCH_FILE_SIZE 0x40FF8         /* type 7: header 0x148 + CExportMatchDataInfo 0x40EB0 */
#define RATE_FILE_SIZE 0x1E0            /* type 8: header 0x28 + body 0x1B8 */

extern SaveState g_save;

/* CCarnageHeart::Reinitialize's blocks for a new game: blank cards, default teams.
 * The parts of the shared block the port doesn't use start zeroed (docs/screens.md). */
void savedata_new_game(void);
void savedata_new_system(void); /* FUN_0889c0c0 */

/* A card is in use when its first word is set (FUN_089eea0c clears it). */
bool savedata_card_used(int card);
/* A saved card, or a simulation OKE (SIM_CARD_FIRST.., read from the pack the first
 * time it's asked for); NULL for anything else. */
const OkeDataBase *savedata_card(int card);
/* The card's name (COkeDataBase + 4), "" when it has none. */
void savedata_card_name(int card, char *out, size_t n);
/* The card's first word (FUN_089eea18): 0 blank, 1 the player's, 2 / 3 installed
 * from others (FUN_089eea58: those can't be edited). */
int savedata_card_status(int card);
/* The card to change in place (OKE Configuration), NULL out of range. */
OkeDataBase *savedata_card_edit(int card);
/* CGameCommonDataBase::SetCurrentOkeIndex / its getter (FUN_0889cd3c / FUN_0889cdd0):
 * the card OKE Configuration works on, kept in the shared block at +0x40C00. */
int savedata_current_card(void);
void savedata_set_current_card(int card);
/* FUN_089eea80 (a blank card) and a whole-card copy, as Select OKE Card does. */
void savedata_card_clear(int card);
void savedata_card_copy(int from, int to);
/* System data +0x0 / +0x4 / +0x8 (FUN_0889c130 .. FUN_0889c158): the music, sound
 * effect and voice volumes, 0..1 (a new system block: 1, 1, 0; savedata_apply_volumes
 * makes that voice 0 a 1, the port's choice). `which` 0-2. */
#define SAVE_VOLUMES 3
float savedata_volume(int which);
void savedata_set_volume(int which, float volume);
/* The volumes into the sound categories, as the entrance does once the system data is
 * in (FUN_088d3a1c..) and Sound Levels does on each change (FUN_08aa38a0 ..). */
void savedata_apply_volume(int which);
void savedata_apply_volumes(void);
/* System data +0x74 (FUN_0889c400 / FUN_0889c408): Story Mode was completed. */
bool savedata_story_completed(void);
void savedata_set_story_completed(bool done);

/* ---- the Story Mode block (CScenarioModeDataBase, 0x2B80 bytes) ----
 *   +0x0000 the current step (FUN_0889d498 / FUN_0889d4a0), -1 before the first
 *   +0x0088 0x34 lesson state bytes, +0x00BC 0x34 lesson-cleared words (FUN_0889d46c)
 *   +0x018C the lesson's mode (FUN_0889d534): 0 none, 1 a review, 2 a first time
 *   +0x0190 the lesson taken (its number, FUN_0889d544), -1 none
 *   +0x0198 the hidden scripts (CEventScriptField, FUN_0889d564)
 *   +0x2B28 set by script ops 0x2D / 0x2E (FUN_0889d574), -1 none
 *   +0x2B2C the current battle mission (FUN_0889d710), +0x2B30 the mission kept
 *           while a lesson is taken on a mission step (FUN_0889d720)
 *   +0x2B34 the briefing's script file, 0x40 bytes (FUN_0889d584)
 *   +0x2B74 / +0x2B78 the most OKE / team cards (2 / 4 at first)
 *   +0x2B7C a mission's briefing script has ended (FUN_0889d730) */
#define STORY_STEP_NONE (-1)
int savedata_story_step(void);
void savedata_set_story_step(int step);
int savedata_story_battle(void);
void savedata_story_set_2b28(int v); /* FUN_0889d574 */
int savedata_story_2b28(void);       /* FUN_0889d56c: the lesson guide's entry, -1 none */
/* Story Mode's usable OKE cards (+0x2B74, 2 on a new story) and teams (+0x2B78, 4):
 * the Shop's card items (Other types 0 / 1) add to them. */
int savedata_story_max_cards(void);
void savedata_set_story_max_cards(int n);
int savedata_story_max_teams(void);
void savedata_set_story_max_teams(int n);
/* The cards and teams the lists show: Story Mode's counts above, else all 32 / 16. */
int savedata_cards_shown(void);
int savedata_teams_shown(void);
void savedata_set_story_battle(int mission);
/* The lesson cards (CLectureCredit's 49 records): a state byte (bit 0 the lesson is
 * done) and an offered word (bit 0 the card is listed). */
int savedata_lesson_state(int card);
void savedata_set_lesson_state(int card, int state);
uint32_t savedata_lesson_offered(int card);
void savedata_set_lesson_offered(int card, uint32_t v);
int savedata_story_saved_battle(void);
void savedata_set_story_saved_battle(int mission);
bool savedata_story_briefed(void);
void savedata_set_story_briefed(bool seen);
int savedata_lesson_mode(void);
void savedata_set_lesson_mode(int mode);
int savedata_lesson_current(void);
/* +0x194 (FUN_0889d554 / FUN_0889d55c): this lesson's _fail script has played. */
bool savedata_lesson_fail_shown(void);
void savedata_set_lesson_fail_shown(bool shown);
void savedata_set_lesson_current(int lesson);
/* The briefing's script file (FUN_0889d584), "" none. */
const char *savedata_story_script(void);
void savedata_set_story_script(const char *path);
/* The hidden scripts (CEventScriptField at +0x198): 0x13 menus, each up to 8 script
 * ids by key. Hide stores one (FUN_088df4b0), Seek finds it (FUN_088df540, NULL
 * none), Clear removes it (FUN_088df5d4). */
#define STORY_FIELD_MENUS 0x13
bool savedata_story_field_hide(int menu, int key, const char *id);
const char *savedata_story_field_seek(int menu, int key);
void savedata_story_field_clear(int menu, int key);
bool savedata_story_field_exists(int menu, int key);
void savedata_story_field_reset(void);

/* A new Story Mode game: CScenarioModeDataBase's reset (FUN_0889d3dc), then
 * FUN_088d3d80 mode 0: the menu limits (FUN_0895ddd4), the stock (FUN_08918cb0), the
 * maps (FUN_0882f64c) and +0x2B28 = -1. CTutorialFlow::loadPreset's cards come after
 * (story.c, from the pack). */
void savedata_story_new(void);
/* CTutorialFlow::loadPreset (FUN_08ae1090): OKE cards 0 and 1 from
 * preset/lecture/oke_l00_1.bin / _2.bin, team card 0 from preset/lecture/team_f00.bin
 * (read from the pack), and the two battle teams' first members. False when a file
 * is missing. */
bool savedata_story_preset(void);
/* port, for tests: --story-oke PATH (up to three): designs from the disc's pack
 * (preset/...) put on cards 2 to 4 and into team 1, after --mission's preset or the
 * scenes --story-step applies. */
extern const char *g_story_oke[3];
extern int g_story_okes;
/* With NN in the path, the lesson's own design each time the Mission screen opens. */
void savedata_story_test_lesson(int lesson);
void savedata_story_test_team(void);

/* ---- the team cards (CTeamDataBase, 0x340 bytes; FUN_0889cb10) ----
 *   +0x000 status: 0 unused, 1 the player's, 2 / 3 installed from others (FUN_089eea18)
 *   +0x010 emblem: 32 x 32 4-bit pixels, then 16 palette words (0x240 bytes)
 *   +0x250 team name; +0x269 the owner's name
 *   +0x290 three CFormationDataBase entries of 0x30: two vectors, +0x20 the member's
 *          OKE card (-1 none, FUN_08ad3204), +0x24 its formation spot (FUN_08ad320c)
 *   +0x320 the date it was made; +0x330, +0x334 counters; +0x338 1000 */
#define TEAM_MEMBERS 3
#define TEAM_NAME_MAX 0x19

/* Network Play's teams (the port's own place for them, not saved): the team each
 * player of a room registered, one per room slot, as NET_TEAM(slot), its OKE cards as
 * NET_CARD(slot, 0..2). The game keeps them in the game-common block's teams from
 * ExtTeamStart + ms_iNetPlayTeamStartOfs (values not traced); the port keeps them
 * after the battle teams and the common cards so nothing saved can point at them. */
#define NET_TEAMS 6
#define NET_TEAM(slot) (BATTLE_TEAM(2) + (slot))
#define NET_CARD(slot, k) (ALL_CARDS + (slot) * TEAM_MEMBERS + (k))
#define NET_CARD_END NET_CARD(NET_TEAMS, 0)
/* The slot's team card and its three OKE cards to fill (NULL out of range); the team's
 * members point at NET_CARD(slot, k) or -1. */
uint8_t *savedata_net_team(int slot);
OkeDataBase *savedata_net_card(int slot, int k);
/* Empties the slot's team and cards. */
void savedata_net_team_clear(int slot);
/* Makes the slot's team a new team card (status 1) named `name`, no members. */
void savedata_net_team_make(int slot, const char *name);
/* Member m of the slot's team: `card` copied to NET_CARD(slot, m) on formation spot
 * `spot` (0-8), or NULL to empty it. */
void savedata_net_team_set_member(int slot, int m, const OkeDataBase *card, int spot);
/* The room player (slot) who brought NET_CARD(slot, k) (the game's user records +0x28
 * list, FUN_089815fc), set by the rooms at the hand-over; -1 none or a blank card. */
void savedata_net_card_set_owner(int slot, int k, int player);
int savedata_net_card_owner(int card);
/* Network Play's Test Program works on the save's battle teams and CBattleParam: they
 * are kept (restore false) when it starts and put back (true) when it ends, so the
 * save never points at the room's cards nor takes the host's settings. */
void savedata_test_keep(bool restore);

int savedata_team_status(int team);
int savedata_team_member(int team, int m);
int savedata_team_spot(int team, int m);
int savedata_team_count(int team); /* registered members */
void savedata_team_name(int team, char *out, size_t n);
const uint8_t *savedata_team_emblem(int team);
/* The owner's name (+0x269). */
void savedata_team_owner(int team, char *out, size_t n);
/* A word of the card: +0x330 the battles (FUN_08ad3494, "Battles No."), +0x334
 * (FUN_08ad34a4), +0x338 the rating (FUN_08ad34b4). */
int savedata_team_word(int team, int offset);
/* One more in such a word (FUN_08ad349c / FUN_08ad34ac after a battle). */
void savedata_team_word_add(int team, int offset);
/* Sets such a word (Matchmaking's ReturnMatchTeam, FUN_08ad34bc / 349c / 34ac). */
void savedata_team_set_word(int team, int offset, int value);
uint8_t *savedata_team_emblem_edit(int team);
/* The player's name: the Battle Mode block's first bytes (CCarnageHeart + 0x860F0,
 * FUN_0889ead8), set with a strcpy (FUN_089ee9f0). Typed on the keyboard, up to 12
 * characters, in two places:
 *   - a new Battle Mode game (CEntranceMngr phase 7, FUN_088d497c / FUN_088d5a70):
 *     "Input Player name" on "Player"; only the block;
 *   - the System Menu's Change Player Name (CSystemMngr mode 9, FUN_08ab5ac4 /
 *     FUN_08ab7258): "Enter Player Name" on the name; also the owner's name (+0x269,
 *     FUN_08ad32a4) of every team card of the player's (status 1): `owners`. */
#define PLAYER_NAME_INPUT 12
void savedata_player_name(char *out, size_t n);
void savedata_set_player_name(const char *name, bool owners);
/* Team Formation's Enter Team Name: the name at +0x250 (up to 12 characters typed). */
void savedata_team_set_name(int team, const char *name);
/* CTeamFormationMngr::createTeam (FUN_08ac42f4 with FUN_089f38a0): a new team of the
 * player's, named `name`, owned by `owner`, with no members and the default emblem
 * (blank pixels, the palette at 0x08c83db8). */
void savedata_team_create(int team, const char *name, const char *owner);
void savedata_team_delete(int team);
/* Registers card (or -1 to unregister) as member m, on formation spot `spot`. */
void savedata_team_set_member(int team, int m, int card, int spot);
/* Member m's card only (FUN_08ad31fc: +0x20), the spot left as it is; -1 empties it. */
void savedata_team_set_card(int team, int m, int card);

/* ---- what the player owns (shared block; all saved with the Battle Data) ----
 * The parts stock (CCarnageHeart + 0x3AE80 + 0x47BBC, FUN_0889d288): a word per item,
 * 0 not offered, 1 for sale in the Shop, 2 owned (the OKE Configuration lists show
 * owned parts only). Groups and their words (FUN_08918bcc): */
enum {
    STOCK_BODY,      /* +0x000, 0x25 */
    STOCK_CPU,       /* +0x094, 8 */
    STOCK_ARMOR,     /* +0x0B4, 12 */
    STOCK_ADD_ARMOR, /* +0x0E4, 8 */
    STOCK_WEAPON,    /* +0x104, 0x3C */
    STOCK_OPTION,    /* +0x1F4, 11 */
    STOCK_CHIP,      /* +0x220, 0x36 */
    STOCK_OTHER,     /* +0x2F8, 0x1F: the Shop's "Other" items (0x08c8a570) */
    STOCK_GROUPS,
};
int savedata_stock(int group, int id);

/* The play mode (CCarnageHeart + 0x8A410, FUN_0889eae8; read by FUN_0889ddb8, set by
 * FUN_0889dc38): 1 Story Mode (FUN_0897d308 sets it as the story's flow starts), 2
 * Battle Mode, 3 set by FUN_088d4338. Not saved. */
enum { PLAY_STORY = 1, PLAY_BATTLE = 2, PLAY_OTHER = 3 };
int savedata_play_mode(void);
void savedata_set_play_mode(int mode);
/* FUN_0889ecdc: whether chip type t (1..0x34) is offered in the chip editor. In Story
 * Mode only the owned chips (stock 2, the story scripts' op 0x10 unlocks them); in the
 * other modes all of them. --unlock-all (savedata_unlock_all) offers all of them, and
 * every part in the parts lists (oke_parts.c), in every mode. */
bool savedata_chip_unlocked(int type);
extern bool savedata_unlock_all;
/* FUN_08919354: then FUN_08919694 keeps the "none" entries (no additional armour,
 * no weapon, no option, the first chip) owned. */
void savedata_set_stock(int group, int id, int value);

/* Victory Points (+0x48394, FUN_0889d2f8): add (FUN_0889d308, capped at 99999) and
 * spend (FUN_0889d338, floored at 0). */
int savedata_money(void);
void savedata_add_money(int amount);
void savedata_spend_money(int amount);

/* The battle records (+0x481F0, FUN_0889d2e8 through FUN_08885f58): words read by
 * the Battle screen's record window (CBattleSelectMngr, FUN_08821c18). */
enum {
    REC_TEST_RUNS = 0x000,     /* Test Programs Run (FUN_088234f8 adds one a test battle) */
    REC_BATTLES = 0x004,       /* Number of Battles (FUN_08947f38) */
    REC_ARENA = 0x008,         /* Battle Arena battles (FUN_08808f98), then 100 results */
    REC_MISSIONS = 0x19C,      /* Story Mode's mission battles (FUN_08818ff0) */
    REC_MISSIONS_DONE = 0x1A0, /* Completed Missions */
};
int savedata_record_word(int offset);
/* CBaseRecordDataBase::AddBattle (FUN_08821268 / FUN_08821238): one more, at most 99999. */
void savedata_record_add(int offset);
/* CBattleArenaRecordDataBase (FUN_08821540): how many of the 100 arena opponents
 * have result `result` (0 none, 1 bronze, 2 silver, 3 gold). */
int savedata_arena_result_count(int result);
/* FUN_088214a8: the medal won against arena opponent 0-99 (0 none, 1 bronze, 2 silver,
 * 3 gold). */
int savedata_arena_result(int opponent);
/* FUN_08821378: keeps the better of the two; true when `medal` is the new best. */
bool savedata_set_arena_result(int opponent, int medal);

/* The Test Program's settings, CBattleParam at +0x40C40 (reset FUN_0887e190, a new
 * game then sets the time to 120, FUN_0889c51c) and the stage at +0x41300
 * (FUN_0889c5c0 / FUN_0889c5c8, 25 "Select Randomly" for a new game). The setters
 * refuse what the game's do: map size 180-540 m (FUN_0887e2b8), test time 30-300 s
 * (FUN_0887e2f8), barricade 0-2 (FUN_0887e378). A value out of range (a save the
 * port wrote before it kept these) reads as the new game's. */
/* Saves the port wrote before it kept these have zeros there, which the game never
 * writes: an all-zero CBattleParam gets the new game's, and an all-zero member entry
 * of a battle team the constructor's (no card), not card 0. */
void savedata_test_repair(void);
int savedata_test_stage(void);
void savedata_set_test_stage(int stage);
int savedata_test_map_size(void); /* metres */
void savedata_set_test_map_size(int metres);
int savedata_test_time(void);     /* seconds */
void savedata_set_test_time(int seconds);
int savedata_test_off_map(void);  /* seconds an OKE may be off a map without a barricade, 1-10 */
void savedata_set_test_off_map(int seconds);
int savedata_test_barricade(void); /* 0 Off, 1 Normal, 2 Damage */
void savedata_set_test_barricade(int b);
/* The condition (CBattleParam +0): 0 Durability Left %, 1 Remaining OKEs, 2 OKEs &
 * Durability, 3 Defeat Leader. */
int savedata_test_condition(void);
void savedata_set_test_condition(int c);
/* The damage switches (CBattleParam +0x18): 0 Knock Down, 1 Weapon Dam., 2 Armor
 * Dam., 3 Obst. Dam.; on in a new game. */
bool savedata_test_damage(int i);
void savedata_set_test_damage(int i, bool on);

/* CMenuLimitDataBase (+0x479B0, FUN_0889d278): words of 0 / 1 that switch menu items
 * off and on. Word 6 + n is OKE Configuration's item n (FUN_0895e3c4), word 0x67 + n
 * the System Menu's (FUN_0895e8d4). */
#define LIMIT_DESIGN 6
#define LIMIT_SYSTEM 0x67
/* The team a mission fights with (+0x40C04, FUN_0889ce20): set by the mission screen's
 * Select Team (FUN_088847f8) and by the lessons' op 0x2C (to 0); -1 out of range. */
int savedata_mission_team(void);
void savedata_set_mission_team(int team);
int savedata_menu_limit(int word);
void savedata_set_menu_limit(int word, int value);
/* The item is listed (1, or 2 with the "new" mark). */
bool savedata_menu_on(int word);
/* The item was chosen: 2 ("new") becomes 1 (FUN_0893b748 .. FUN_0893c0b4). */
void savedata_menu_seen(int word);
/* The 12 words at +0x40C08 of the shared block (FUN_0889c420 clears them, word 11 = 1).
 * CIndicatorWnd reads words 1, 3, 4, 7-10 as the battle HUD's display settings
 * (FUN_08916cb8, getters FUN_0889c46c..FUN_0889c4fc). */
int savedata_display_setting(int i);
/* The battle menu's choices (CBattleDisplayMngr: word i is menu type i, 11 the speed). */
void savedata_set_display_setting(int i, int value);

/* CSoftwareSceneDataBase (+0x41370, FUN_0889ce8c; built by FUN_0889c724): the chip
 * editor's memory. A chip per type, the last one placed, which new chips of that
 * type copy (FUN_08a1cbd8 stores it); the chip list's page (+0x1B0, 4 = every chip)
 * and its cursor on each of the 5 pages (+0x1B4). Then the 8 macros (+0x1C8, 0x72C
 * each, PGCHIP::tagMACRO, FUN_0889c890): +0 1 when one is saved, +4 its chips (up to
 * 15 x 15, w x h, row after row), +0x70C w, +0x710 h, +0x714 its name (up to 0x14
 * bytes; "Macro1".. "Macro8" on a new game, FUN_08a0bce0). */
#define CHIP_PAGES 5
#define MACROS 8
#define MACRO_SIZE 0x72C
uint8_t *savedata_macro(int i);
const PgChipCommand *savedata_chip_default(int type);
void savedata_set_chip_default(const PgChipCommand *chip);
int savedata_chip_page(void);
void savedata_set_chip_page(int page);
int savedata_chip_page_cursor(int page);
void savedata_set_chip_page_cursor(int page, int index);

/* CCommentSceneDataBase (+0x45348): Notes' 8 template files (see savedata.c). A
 * template is NOTE_TEMPLATE_SIZE bytes: a card's notes block (OkeDataBase.comments,
 * 0x460 bytes), then 10 words "tag taken" at +0x460 and 10 words "text taken" at
 * +0x488. Names are up to 0x14 characters. */
#define NOTE_TEMPLATES 8
#define NOTE_TEMPLATE_SIZE 0x4B4
#define NOTE_TEMPLATE_NAME 0x15
uint8_t *savedata_note_template(int i);
const char *savedata_note_template_name(int i);
void savedata_set_note_template_name(int i, const char *name);
bool savedata_note_template_saved(int i);
void savedata_set_note_template_saved(int i, bool saved);

/* CBattleFieldStateDataBase (+0x47F30, FUN_0889d2b8): a word per stage, 1 when its map
 * can be chosen. FUN_0889ed84: available when 1, never stage 13. */
#define SAVE_STAGES 0xAF
/* The BGM Player settings (CGameCommonDataBase +0x44E98..): three lists, 0 the
 * menus, 1 the software designer, 2 battles, each a flag per BGM table row (99, all
 * off but row 20, 17 and 21 in a new game) and a play mode (+0x4533C..: 0 in order,
 * 1 shuffled, 2 at random). FUN_0889cf68 / FUN_0889d048 / FUN_0889d128, FUN_0889d208.. */
bool savedata_bgm_enabled(int list, int row);
int savedata_bgm_mode(int list);
void savedata_set_bgm_enabled(int list, int row, bool on);
void savedata_set_bgm_mode(int list, int mode);

int savedata_map_state(int stage);
void savedata_set_map_state(int stage, int value);
bool savedata_stage_available(int stage);

/* A new Battle Mode game (FUN_088d3d80 mode 1): the menu limits (FUN_0895de04), the
 * stock (FUN_08918d5c: everything owned but bodies 14 and 33 and the Other items
 * 0x14-0x1E, which are for sale) and the first 14 maps (FUN_0882f65c). */
void savedata_battle_mode_new(void);
/* The debug menu's BRIEFING set-up (0x08bb47e0): every menu word at 2 but a few
 * (FUN_0895df38), everything owned but the Other items 4-6, which are for sale
 * (FUN_08918de0), the first 14 maps (FUN_0882f680), Story Mode's step 0x55 (one past
 * the last, FUN_0889d4a0) and 32 OKE cards (FUN_0889d640). */
void savedata_debug_briefing_new(void);
/* A word of the system data block (CCarnageHeart + 0x3AE00, FUN_0889ea98), by byte
 * offset; 0 out of range. +0x10 (FUN_0889c178 / FUN_0889c170) and +0x18 (FUN_0889c180 /
 * FUN_0889c188) are written by ADV DEBUG FLAG; their meaning is unknown: the only readers
 * in the export copy them between saves (FUN_08a640b8: keep the larger +0x10, +0x18 once
 * 1 stays 1) or raise +0x10 to a story value (+0x83220 + 0x340) when system data is saved. */
uint32_t savedata_system_word(int off);
void savedata_set_system_word(int off, uint32_t value);

/* ---- the sequences ---- */

/* The start-up check (CSystemMngr mode 0x17, CSaveMngr type 4 exec 3). */
void savedata_check_start(void);
int savedata_check_update(void);

/* A kind's files (FILES on ULJM05698S / ULJM05698B, the ".CHE" ones; FUN_08a672f8). */
typedef struct SaveListEntry {
    char file[SAVE_FILE_MAX];
    bool broken; /* not the kind's size (FUN_08ab8114(3, kind); the list's +0x30 flag) */
    ScePspDateTime mtime;
} SaveListEntry;
void savedata_list_start(SaveKind kind);
int savedata_list_update(void);
int savedata_list(const SaveListEntry **out); /* after the list is done */

/* Load or save one game file of the kind (READSECURE / MAKEDATA or WRITE). For
 * SAVE_TEAM, the load keeps the file's bytes (savedata_team_file) and the save writes
 * the bytes given to savedata_team_file_set first. */
void savedata_load_start(SaveKind kind, const char *file);
void savedata_save_start(SaveKind kind, const char *file);
/* Team Formation's From Save Data (CTeamFormationMngr mode 0xC, CSaveMngr exec 7): a
 * Story or Battle Data file read without loading it; its shared block (the teams and
 * OKE cards) is then savedata_peeked(). */
void savedata_peek_start(SaveKind kind, const char *file);
const GameDataBase *savedata_peeked(void);
const uint8_t *savedata_team_file(void);
void savedata_team_file_set(const uint8_t *data);
/* The same for every transfer kind (SAVE_TEAM, SAVE_MATCH, SAVE_RATE): the bytes a
 * save writes (the kind's size) and a load keeps. */
const uint8_t *savedata_transfer_file(void);
void savedata_transfer_file_set(SaveKind kind, const uint8_t *data);
/* SAVE_TEAM, SAVE_MATCH or SAVE_RATE. */
bool savedata_is_transfer(SaveKind kind);
int savedata_io_update(void);

/* Replay Data (CReplayFileWnd, CSaveMngr type 6). The folder number is the shared
 * block's +0x481EC (FUN_0889d2c8 / FUN_0889d2d8, 0 in a new game). A save writes the
 * bytes given to savedata_replay_file_set; a load keeps the file's bytes
 * (savedata_replay_file). savedata_list_found() says whether the last list found the
 * folder at all. The folder is made empty (its PARAM.SFO and icon only) by
 * savedata_replay_folder_start; savedata_erase_start deletes one file of a kind. */
#define REPLAY_FILE_MAX 0x200000
int savedata_replay_folder(void);
void savedata_set_replay_folder(int folder);
void savedata_replay_file_set(const uint8_t *data, size_t size);
const uint8_t *savedata_replay_file(size_t *size);
bool savedata_list_found(void);
void savedata_replay_folder_start(void);
/* CReplayFolderWnd's list: the folders REPLAY0..REPLAY9 there are, with their times
 * (savedata_replay_folders_start, run by savedata_list_update), and making folder n
 * without changing the folder number (CSaveMngr type 6, exec 9; run by
 * savedata_io_update). */
#define REPLAY_FOLDERS 10
typedef struct ReplayFolder {
    int number;
    ScePspDateTime mtime;
} ReplayFolder;
void savedata_replay_folders_start(void);
int savedata_replay_folders(const ReplayFolder **out);
void savedata_replay_folder_make_start(int folder);
void savedata_erase_start(SaveKind kind, const char *file);

/* The last sequence's outcome: 0 fine, else the sceUtility result (or -1). */
int32_t savedata_result(void);

/* Runs a started sequence to the end without waiting for frames (tools, tests). */
int32_t savedata_run(int (*update)(void));

/* --make-test-save: a Battle Data file named `file` whose first cards are shipped
 * preset OKEs (read from the pack at run time), on a new Battle Mode game with
 * TEST_SAVE_MONEY Victory Points and a few parts back on sale to try the Shop with
 * (see docs/screens.md). Returns false if it couldn't. */
#define TEST_SAVE_MONEY 5000
bool savedata_make_test_save(const char *file);

#endif
