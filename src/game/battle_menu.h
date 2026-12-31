/* The Battle Mode screens between the title and a battle, as the game runs them:
 *
 *   CBattleModeFlow / CBattleModeMngr (FUN_08837654, FUN_08838aa0): the top menu
 *     (OKE Configuration, Team Formation, Battle, Shop, System Menu).
 *   CBattleSelectFlow / CBattleSelectMngr (FUN_088838f8): Test Program, Battle
 *     Arena, Matchmaking.
 *   CBattleTestMngr (FUN_08827c98, FUN_08828db8, FUN_088291cc): Select OKE to Test
 *     (Enemy and Friend teams from the OKE cards), Map (CStageSelectWnd, map size,
 *     barricade), Test Time, Start Test and its start-battle question.
 *   CBattleArenaMngr (FUN_0880a310, FUN_0880d424): Select Opponent (the 100
 *     opponents in the EBOOT, each with its own stage), Select Team, Start Battle
 *     Arena and the start-arena question.
 *
 * Text, opponents and stages are read from the user's EBOOT at run time; pictures are
 * the game's parts. What is a stand-in is listed in docs/screens.md. */
#ifndef GAME_BATTLE_MENU_H
#define GAME_BATTLE_MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "menu_title.h"

/* What the screens hand to the battle. */
#define SETUP_TEAM_MAX 3 /* CTeamDataBase's three members */

typedef struct BattleOke {
    int card;             /* a saved card (0-31), */
    char path[64];        /* or -1 and a record in the pack */
    char label[48];
    int spot;             /* formation spot 0-8 (CFormationDataBase +0x24), -1 by order */
} BattleOke;

typedef struct BattleSetup {
    BattleOke oke[2][SETUP_TEAM_MAX]; /* [0] the player's team, [1] the enemy's */
    int count[2];         /* members per team, 1-3 */
    char team_label[2][48];
    int stage;            /* CPresetStage index (0xAF entries) */
    int map;              /* land/mapNN */
    float time_limit;     /* seconds */
    float map_size;       /* metres: 180, 360 or 540 */
    int barricade;        /* 0 none, 1 normal, 2 damaging */
    bool arena;           /* from the Battle Arena (else the Test Program) */
    int kind;             /* CBattleParam +0x6c4 (BKIND_* in battle_pause.h): the battle menu's rows */
    /* Added after replay version 3 (replay.c reads setups without them as 0): */
    int condition;        /* CBattleParam +0: 0-6, see battle_decide */
    bool damage_off[4];   /* CBattleParam +0x18's switches, off (0 Knock Down ... 3 Obst. Dam.) */
    /* Added after the above (replay.c reads setups without them as 0, the file's seed): */
    bool land_seed_set;   /* the land generator's seed is land_seed, not the map file's */
    uint32_t land_seed;   /* CPresetStage::CreateLand (FUN_08a35844), see battle_menu.c */
    /* Added after the land seed (replay.c reads setups without it as 0): */
    bool battle_seed_set; /* the battle's random numbers start from battle_seed */
    uint32_t battle_seed; /* CBattleParam +0x6d0, see battle_menu.c resolve_stage */
    /* Added after the battle seed (replay.c reads setups without it as 0): */
    bool enemies_return;  /* CBattleParam +0x14 = 1: the Ally Survival missions */
    /* Added after the enemies' return (replay.c reads setups without it as 0, 1 s): */
    float off_map_limit;  /* CBattleParam +0xc: seconds an OKE may be off the map */
} BattleSetup;

void battle_menu_start(void);

/* The title bands the Battle Mode screens stand under, root first (menu_title.h);
 * OKE Configuration, Team Formation and the Shop push theirs on these. */
int battle_menu_titles(MenuTitle *out, int max);

/* CVictoryPointWnd at the top right: "Victory Points" and the save's points (the
 * Battle screen's and the Shop's, FUN_0885e0c4). */
void battle_menu_draw_vp(void);
/* Your team in a Battle Arena or mission battle (a team card 0-15), -1 none. */
int battle_menu_player_team(void);

/* Story Mode's briefing hub (CBriefingMngr, FUN_08892c1c): the same screens with the
 * hub's six items, Mission under Battle, and the scripts hidden on the screens. */
void battle_menu_start_story(void);
/* Network Play (netplay_battle.h): the Battle screen alone after a room, on every
 * PC; the host drives it and the clients follow. battle_menu_update returns 0 when
 * Network Play is over (back to the title). */
void battle_menu_start_net(bool story);
/* The battle has ended, as its result screen opens (CBattleSceneMngr FUN_088754d8):
 * a Matchmaking battle's result goes into the match (FUN_0887b758). */
struct Battle;
void battle_menu_battle_ended(const struct Battle *b);
/* After a battle: a won mission moves the story on (FUN_08818ff0). */
void battle_menu_battle_over(int result);
/* The hub has ended because the step is done (battle_menu_update returned 0). */
bool battle_menu_story_advanced(void);
/* The screens are Story Mode's briefing hub (not Battle Mode's menu). */
bool battle_menu_is_story(void);
/* Story Mode: the script hidden on a screen (CEventScriptField menu `menu`, as ops
 * 0x1F / 0x20 number them, and key) plays over it once, as the screen opens. False
 * when there's none. */
bool battle_menu_field(int menu, int key);
/* The same script over a screen battle_menu_update doesn't run (the result screen's
 * replay camera editor): a step, true while it plays, and its picture. */
bool battle_menu_field_update(float dt);
void battle_menu_field_draw(void);

/* One step. Returns 1 while the menus run, 2 when a battle should start
 * (battle_menu_setup() has it), 3 when the System Menu's Play Replay read a replay to
 * play (replay_files_loaded()), 0 when the player backs out to the title (Story
 * Mode: when the step is done). */
int battle_menu_update(float dt);
/* Opens the Battle screen (CBattleSelectFlow) as the hub's Battle item does: its menu is
 * built from the save as it is now. Also for tests. */
void battle_menu_open_select(void);
/* The Battle screen's item `id` (0 Test Program, 1 Mission, 2 Battle Arena,
 * 3 Matchmaking): -1 not listed, 0 listed, 1 listed but greyed. */
int battle_menu_select_state(int id);

void battle_menu_draw(void);

/* Shared with Matchmaking (matchmake.c): CStageInfoWnd (mode 1 adds the "FIELD" top)
 * for `stage` with the given map size and barricade (0-2); a stage's preview part, its
 * name, its place in CStageSelectWnd's order (FUN_08aaf678); CBattleTestString `id`. */
void battle_menu_draw_stage_info(int x, int y, int stage, bool mode1, int metres, int barricade);
int battle_menu_stage_part(int stage);
const char *battle_menu_stage_name(int stage);
int battle_menu_stage_place(int stage);
const char *battle_menu_test_string(int id);
/* Software Setup's Start Test Program: the card is in a test team (FUN_08a80fd0), and
 * the Test Program screen's message when a team is empty (NULL: both have members).
 * The port's option g_test_oke_in_progress (default on, settings.ini [port]
 * test_oke_in_progress; docs/mod-features/test-program-oke-in-progress.md) puts the OKE
 * in progress on the Friend team: then battle_menu_test_uses_card is true for any card,
 * an empty Friend team is fine, and battle_menu_test_from_soft(card) (called at Yes)
 * makes the next test battle use that card as Friend 1. */
extern bool g_test_oke_in_progress;
bool battle_menu_test_has_card(int card);
bool battle_menu_test_uses_card(int card);
const char *battle_menu_test_missing(int card);
void battle_menu_test_from_soft(int card);


/* The System Menu's Load Game read a file: its kind (SAVE_STORY / SAVE_BATTLE), once,
 * after battle_menu_update returned 0 for it; else -1. The caller starts that mode
 * with the loaded data, as the game's CSystemMngr result 1 does. */
int battle_menu_take_loaded(void);
/* After a movie conversion (replay_movie.h): its closing message for `status`. */
void battle_menu_movie_message(int status);

const BattleSetup *battle_menu_setup(void);

/* After the battle: back to the screen it was started from. */
void battle_menu_resume(void);
/* Network Play (PR 7a): the Battle screen is a network one; the player port of the
 * setup's OKE (side, member) for a manual OKE (-1 when not in Network Play); a network
 * battle ended early: back on the Battle screen, `notice` shows (the session's). */
bool battle_menu_is_net(void);
int battle_menu_net_port(int side, int m);
void battle_menu_net_battle_over(const char *notice);

/* CBattleMissionDataBase's record count (49 at 0x08c6b110). */
#define MISSION_COUNT 49

/* For --mission N: the screens' state as Story Mode's, and the battle of mission
 * record N (0 to MISSION_COUNT - 1; 0-37 are the lessons') with team 0. */
void battle_menu_direct_mission(int rec);

/* Select Map's cursor arrows (sd_arro1 turned, FUN_08ab0be0) beside the picture at
 * (cx, y), pw x ph: left when there is a stage before it, right when one after. */
void battle_menu_draw_stage_arrows(int cx, int y, int pw, int ph, bool before, bool after);

#endif
