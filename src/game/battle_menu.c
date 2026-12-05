/* See battle_menu.h and docs/screens.md. Hand-written from the functions named
 * there; sound calls, the save data, the 3D scenes behind the menus, network play and
 * the screens not listed are left out and logged. */
#include "battle_menu.h"
#include "battle_pause.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "key_guide.h"
#include "lesson.h"
#include "pad.h"
#include "sound.h"
#include "music.h"
#include "numeric.h"
#include "psp_shim.h"
#include "savedata.h"
#include "save_files.h"
#include "scene.h"
#include "storydb.h"
#include "oke_menu.h"
#include "osk.h"
#include "matchmake.h"
#include "shop_menu.h"
#include "team_menu.h"
#include "team_card.h"
#include "team_members.h"
#include "ui.h"
#include "voice.h"

/* ---- data in the EBOOT (splat addresses) ---- */

#define STR_MODE 0x004766B0u    /* CBattleModeMngr's strings (FUN_088af824), 0x3F */
#define STR_SELECT 0x00475410u  /* CBattleSelectString (FUN_088861e4), 0x16 */
#define STR_TEST 0x00466D50u    /* CBattleTestString (FUN_0882bce4), 0x5A */
#define STR_ARENA 0x00465338u   /* CBattleArenaString (FUN_0880ff74), 0x33 */
#define SYSTEM_TITLE 0x004380F0u /* "System", CSystemMngr's title (0x08c3c0f0) */
#define STAGE_NAMES 0x004812F8u /* CPresetStage names (FUN_08a359dc), 0xAF */
#define STAGE_TABLE 0x0041D854u /* CPresetStage entries, 0x14 bytes: map, local type, ... */
#define STAGE_PART 0x00434FC4u  /* CStageSelectWnd: stage -> preview part (FUN_08aaf62c) */
#define STAGE_SHOWN 3 /* CStageSelectWnd shows three pictures and part of a fourth */
#define STAGE_ORDER 0x0043502Cu /* stage -> list position (FUN_08aaf678) */
#define MODE_ITEMS 0x00472BE0u  /* the top menu's item ids, 5 words */
#define ARENA_NAMES 0x0044D8F0u /* the opponents' names, 100 pointers */
#define ARENA_RECORDS 0x0044DC10u /* their CBattleSettingInfo records (FUN_08807dbc) */
#define ARENA_STRIDE 0x3C0u

/* Story Mode (docs/story.md, "The briefing hub" and "Battles"). */
#define STORY_ITEMS 0x003FA330u     /* 0x08bfe330: CBriefingMngr's item ids, 6 words */
#define MISSION_RECORDS 0x00467110u /* 0x08c6b110: CBattleMissionDataBase, 49 records */
#define MISSION_NAMES 0x00467040u   /* 0x08c6b040: "Battle Mission 1".. */
#define MISSION_STRIDE 0x3D0u
#define FIELD_HUB 0      /* CEventScriptField menu 10: the hub ("This is the Main Menu") */
#define FIELD_MISSION 13 /* menu 0x34: Battle, Mission (CBattleMissionMngr) */
/* The battles that move the story on (FUN_08818ff0): the missions' stages. */
#define MISSION_STAGE_FIRST 0x40
#define MISSION_STAGE_LAST 0x4A

#define ARENA_COUNT 100
#define STAGE_LIST 26 /* CStageSelectWnd: stages 0-24 and 25, "Select Randomly" */
#define STAGE_RANDOM 25

static const char *table_string(uint32_t table, int id, int count)
{
    if (id < 0 || id >= count)
        id = 1; /* "<<Error>>", as the getters do */
    uint32_t p = gamedata_word(table + 4u * (uint32_t)id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static const char *s_mode(int id) { return table_string(STR_MODE, id, 0x3F); }
static const char *s_select(int id) { return table_string(STR_SELECT, id, 0x16); }
static const char *s_test(int id) { return table_string(STR_TEST, id, 0x5A); }
static const char *s_arena(int id) { return table_string(STR_ARENA, id, 0x33); }
static const char *s_stage(int stage) { return table_string(STAGE_NAMES, stage, 0xAF); }

static int stage_map(int stage)
{
    return (int)gamedata_word(STAGE_TABLE + (uint32_t)stage * 0x14u, (uint32_t)(stage < 25 ? stage : -1));
}

/* CPresetStage::CreateLand (FUN_08a35844): a stage's +4, unless -1, replaces the map
 * size the battle asked for (0-2: 180 / 360 / 540 m). The prologue and lesson stages
 * (26 on) force 0, the smallest field. */
static float stage_size(int stage, int chosen)
{
    static const float k_size[3] = {180.0f, 360.0f, 540.0f};
    int forced = stage >= 0 && stage < 0xAF ? (int)gamedata_word(STAGE_TABLE + (uint32_t)stage * 0x14u + 4, 0xFFFFFFFFu) : -1;
    int i = forced != -1 ? forced : chosen;
    return k_size[SDL_clamp(i, 0, 2)];
}

static int stage_part(int stage)
{
    return (int)gamedata_word(STAGE_PART + 4u * (uint32_t)stage, (uint32_t)(PART_BF_MPI00 + stage));
}

static int arena_word(int i, uint32_t off, uint32_t fallback)
{
    return (int)gamedata_word(ARENA_RECORDS + (uint32_t)i * ARENA_STRIDE + off, fallback);
}

static float arena_float(int i, uint32_t off)
{
    uint32_t w = gamedata_word(ARENA_RECORDS + (uint32_t)i * ARENA_STRIDE + off, 0);
    float f;
    memcpy(&f, &w, sizeof f);
    return f;
}

/* CBattleSettingInfo::GetEnemyOke (FUN_08886384): the record's +0x14 + 0x40 n. */
static const char *arena_oke(int i, int n)
{
    return gamedata_string(ARENA_RECORDS + (uint32_t)i * ARENA_STRIDE + 0x14u + 0x40u * (uint32_t)n);
}

static const char *arena_name(int i)
{
    return table_string(ARENA_NAMES, i, ARENA_COUNT);
}

/* ---- the OKE cards ----
 * The player's 32 cards (FUN_0889ec18) are the save's (g_save, savedata.c): blank
 * for a new game (CCarnageHeart::Reinitialize, FUN_0889f260), or the ones of the
 * Battle Data loaded through Continue. After them come the two simulation OKEs the
 * game loads into cards 32 + 6 and 32 + 7 on every start (SIM_CARD_FIRST), which
 * aren't saved. */

#define PLAYER_CARDS SAVE_CARDS

/* The simulation OKEs' records in the pack; NULL for the player's cards. */
static const char *card_path(int card)
{
    if (card == SIM_CARD_FIRST)
        return "preset/oke_t01_1.bin";
    if (card == SIM_CARD_FIRST + 1)
        return "preset/oke_t01_2.bin";
    return NULL;
}

/* The card's line: number and name (COkeDataBase + 4). The list layout is the port's
 * (docs/screens.md); a card without a name shows "No Name". */
static void card_label(int card, char *out, size_t n)
{
    if (card >= SIM_CARD_FIRST) {
        char name[32];
        savedata_card_name(card, name, sizeof name);
        snprintf(out, n, "%s", name[0] ? name : "No Name");
    } else if (savedata_card_used(card)) {
        char name[32];
        savedata_card_name(card, name, sizeof name);
        snprintf(out, n, "%02d  %s", card + 1, name[0] ? name : "No Name");
    } else {
        snprintf(out, n, "%02d  -", card + 1);
    }
}

/* Hands a card to the battle as member m of a side: a saved card by index, a
 * simulation OKE by path. */
static void setup_card(BattleSetup *s, int side, int m, int card, int spot)
{
    BattleOke *o = &s->oke[side][m];
    o->card = card < PLAYER_CARDS ? card : -1;
    const char *path = card_path(card);
    snprintf(o->path, sizeof o->path, "%s", path ? path : "");
    card_label(card, o->label, sizeof o->label);
    o->spot = spot;
    if (s->count[side] < m + 1)
        s->count[side] = m + 1;
}

/* ---- screens ---- */

typedef enum {
    SCR_MODE,       /* CBattleModeMngr top menu */
    SCR_SELECT,     /* CBattleSelectMngr */
    SCR_TEST,       /* CBattleTestMngr top menu */
    SCR_TEST_SIDE,  /* the Enemy / Friend popup (CBattleTestMngr +0x78) */
    SCR_TEST_TEAM,  /* Select OKE to Test: Register Member on a battle team */
    SCR_FIELD,      /* the field menu: Select Map, Map Size, Barricade */
    SCR_FIELD_POPUP, /* Map Size / Barricade's popup (CBattleTestMngr +0x90 / +0x94) */
    SCR_STAGES,     /* CStageSelectWnd */
    SCR_ARENA,      /* CBattleArenaMngr top menu */
    SCR_OPPONENTS,  /* CBattleArenaSelectWnd */
    SCR_ASK,        /* the Yes/No before the battle */
    SCR_TEAMFORM,   /* Team Formation (team_menu.c) */
    SCR_TEAMS,      /* the arena's Select Team: the team cards */
    SCR_OKECONFIG,  /* OKE Configuration (oke_menu.c) */
    SCR_SHOP,       /* the Shop (shop_menu.c) */
    SCR_MATCHMAKE,  /* Matchmaking (matchmake.c) */
    SCR_SCENE,      /* Story Mode: a script hidden on the screen (scene.c) */
    SCR_LESSON,     /* Story Mode: the Lesson card screen (lesson.c) */
    SCR_SYSTEM,     /* the System Menu (CSystemMngr mode 1) */
    SCR_SOUND,      /* Sound Levels (mode 5, CSoundVolumeWnd) */
    SCR_LOAD_KIND,  /* Load Game: Story Data or Battle Data (the port's, see update_system) */
} ScreenId;

enum { TEAM_ENEMY, TEAM_FRIEND };
enum { LAUNCH_NONE, LAUNCH_TEST, LAUNCH_ARENA, LAUNCH_MISSION };

static struct {
    ScreenId stack[8];
    int depth;
    UiMenu mode, select, test, field, arena, sys;
    int team_side;          /* Select OKE to Test: 0 Enemy, 1 Friend */
    UiPopup side_popup;
    UiPopup field_popup;    /* Map Size or Barricade, whichever is open */
    int field_popup_id;     /* 1 Map Size, 2 Barricade */
    /* The teams and the settings are the save's (savedata_test_*, BATTLE_TEAM). */
    int stage_cursor, stage_scroll;
    int opponent, opp_scroll;
    int arena_team;         /* the arena team: a team card 0-15, -1 none */
    int team_cursor, team_scroll;
    UiAsk ask;
    int ask_kind;           /* what the question is for */
    bool saving;            /* the System Menu's save is running */
    bool picking;           /* the save's file list is open */
    bool naming;            /* Change Player Name: the keyboard is open */
    bool loading;           /* Load Game: the file is being read */
    int vol_cursor;         /* Sound Levels' row: 0 music, 1 effects, 2 voice */
    int vol_y;              /* its window's y (the item's row) */
    UiPopup load_popup;
    SaveFiles files;
    char save_msg[64];
    const char *message;    /* an error in the help window, until the next move */
    char value[4][24];
    BattleSetup setup;
    bool back_to_title;
    /* Story Mode: the hub (CBriefingMngr) instead of the Battle Mode top menu. */
    bool story;
    bool story_advance;     /* the step is done: back to CTutorialFlow */
    bool teams_for_mission; /* SCR_TEAMS chooses the mission's team */
    bool scene_then_teams;  /* after the scene: the mission's team */
    bool scene_then_save;   /* after the scene: the System Menu */
    int mission_rec;        /* the mission record of the battle built, -1 none */
    int launched;           /* LAUNCH_*: the flow that built the battle, for its record */
    char after_file[0x41], after_id[0x41]; /* its _succeed / _fail script, to play */
    bool overlay;           /* a hidden script plays over a screen drawn on its own */
} g;

static ScreenId top(void)
{
    return g.stack[g.depth - 1];
}

static void push(ScreenId s)
{
    if (g.depth < (int)SDL_arraysize(g.stack))
        g.stack[g.depth++] = s;
    g.message = NULL;
}

static void pop(void)
{
    if (g.depth > 1)
        g.depth--;
    else
        g.back_to_title = true;
    g.message = NULL;
}

static UiMenu *menu_of(ScreenId s)
{
    switch (s) {
    case SCR_MODE: return &g.mode;
    case SCR_SELECT: return &g.select;
    case SCR_TEST: return &g.test;
    case SCR_FIELD: return &g.field;
    case SCR_ARENA: return &g.arena;
    case SCR_SYSTEM: return &g.sys;
    default: return NULL;
    }
}

/* The CTopMenuWnd most menus use: bf_menb4 / bf_menl4 / bf_new00 at (0, 0x18 + 4),
 * buttons 24 high with spacing -5 (FUN_088838f8, FUN_08828db8); each button's text at
 * x + 8 (FUN_08ad6634; checked against PPSSPP, the port had 12). */
static void top_menu(UiMenu *m, int x)
{
    ui_menu_init(m, x, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
}

/* CBattleModeMngr::Initialize (FUN_08838aa0): five buttons from the ids at
 * 0x08c76be0 (1-5), pictures parts 0x87 + id and 0x8D + id (bf_scmb2-6, bf_scml2-6), text id + 4, help id + 0x10 - 1
 * (FUN_088387a4 shows string cursor + 0x10). Shop is disabled when FUN_0883892c
 * finds nothing to buy; nothing is for sale without save data, so it is. */
static void build_mode_menu(void)
{
    ui_menu_init_root(&g.mode, -8, 0x18 * 2); /* CTopMenuWndRoot at (-8, title height x 2) */
    for (int i = 0; i < 5; i++) {
        int id = (int)gamedata_word(MODE_ITEMS + 4u * (uint32_t)i, (uint32_t)(i + 1));
        ui_menu_add(&g.mode, s_mode(id + 4), id, i + 0x10, PART_BF_SCMB1 + id, PART_BF_SCML1 + id);
    }
    g.mode.cursor = 2; /* Battle */
}

/* CBriefingMngr's menu (FUN_08894664): the six items of 0x08bfe330 (Lesson, OKE
 * Configuration, Team Formation, Battle, Shop, System Menu) with the same pictures,
 * text id + 4 and help id + 10 (FUN_08894300). An item shows when its menu limit
 * (group 0, FUN_0895e2fc) is 1, and with the "new" mark when it is 2. */
static void build_story_menu(void)
{
    ui_menu_init_root(&g.mode, -8, 0x18 * 2); /* as Battle Mode's (FUN_08894664) */
    for (int i = 0; i < 6; i++) {
        int id = (int)gamedata_word(STORY_ITEMS + 4u * (uint32_t)i, (uint32_t)i);
        int state = savedata_menu_limit(i);
        if (state == 0)
            continue;
        ui_menu_add(&g.mode, s_mode(id + 4), id, id + 10, PART_BF_SCMB1 + id, PART_BF_SCML1 + id);
        g.mode.item[g.mode.count - 1].is_new = state == 2;
    }
    g.mode.cursor = 0;
    for (int i = 0; i < g.mode.count; i++)
        if (g.mode.item[i].id == 3)
            g.mode.cursor = i; /* Battle */
}

/* CBattleSelectMngr::setupTopMenu (FUN_088838f8): items 0-3 (Test Program, Mission,
 * Battle Arena, Matchmaking; ids at 0x08bfe404), text id + 3, help FUN_088832a0. An
 * item is listed when its menu word (FUN_0895e6e4: 0x35 + item) is 1, or 2 with the
 * "new" mark (FUN_0893adf0, FUN_08ad79a8); Story Mode (play mode 1) leaves out
 * Matchmaking, Battle Mode Mission. Mission is greyed, with help 0x15, while the
 * mission word is below 0 (FUN_08882d20). */
#define SELECT_LIMIT 0x35

static void build_select_menu(void)
{
    top_menu(&g.select, 0);
    static const int k_help[4] = {0x10, 0x11, 0x12, 0x14};
    for (int id = 0; id < 4; id++) {
        if (id == (g.story ? 3 : 1))
            continue;
        int state = savedata_menu_limit(SELECT_LIMIT + id);
        if (state != 1 && state != 2)
            continue;
        ui_menu_add(&g.select, s_select(id + 3), id, k_help[id], PART_BF_MENB4, PART_BF_MENL4);
        UiMenuItem *it = &g.select.item[g.select.count - 1];
        it->is_new = state == 2;
        if (id == 1 && (savedata_story_battle() < 0 || savedata_story_battle() >= MISSION_COUNT)) {
            it->disabled = true;
            it->help = 0x15;
        }
    }
    if (g.select.count == 0) /* the game reports "not exist enable top menu" */
        SDL_Log("[battle-menu] Battle: no item's menu word is on");
}

/* The hub's Battle item and Battle Mode's (eTOP_MENU_TYPE 2): CBattleSelectFlow is
 * created anew each time, so setupTopMenu (FUN_088838f8) and the Mission check
 * (FUN_08882d20, the mission word FUN_0889d708) see the save as it is now. The menu
 * was built once with the hub, so a mission set on another screen (lessons 4 and 5
 * set it from OKE Configuration: tutorial04d, tutorial05c) left Mission greyed. */
void battle_menu_open_select(void)
{
    int cursor = g.select.cursor;
    build_select_menu();
    if (cursor >= 0 && cursor < g.select.count)
        g.select.cursor = cursor;
    push(SCR_SELECT);
    ui_menu_open(&g.select);
    battle_menu_field(0x32, 0);
}

int battle_menu_select_state(int id)
{
    for (int i = 0; i < g.select.count; i++)
        if (g.select.item[i].id == id)
            return g.select.item[i].disabled ? 1 : 0;
    return -1;
}

/* CBattleTestMngr::setupTopMenu (FUN_08828db8): Select OKE to Test, Map, Test Time,
 * Damage Settings, Conditions, Start Test; text id + 3, help id + 0x39. */
static void build_test_menu(void)
{
    top_menu(&g.test, 0);
    for (int id = 0; id < 6; id++)
        ui_menu_add(&g.test, s_test(id + 3), id, id + 0x39, PART_BF_MENB4, PART_BF_MENL4);
    ui_popup_init(&g.side_popup, 0x8C, 0x19 + 2, 0x50);
    ui_popup_add(&g.side_popup, s_test(9), 0x3F);
    ui_popup_add(&g.side_popup, s_test(10), 0x40);
}

/* setupFieldMenu (FUN_088291cc): Select Map, Map Size, Barricade; help 0x44-0x46. */
static void build_field_menu(void)
{
    top_menu(&g.field, 0);
    for (int i = 0; i < 3; i++)
        ui_menu_add(&g.field, s_test(11 + i), i, 0x44 + i, PART_BF_MENB4, PART_BF_MENL4);
}

/* CBattleArenaMngr::setupTopMenu (FUN_0880d424): Select Opponent, Select Team, Start
 * Battle Arena; help 0x2D-0x2F. */
static void build_arena_menu(void)
{
    top_menu(&g.arena, 0);
    for (int i = 0; i < 3; i++)
        ui_menu_add(&g.arena, s_arena(3 + i), i, 0x2D + i, PART_BF_MENB4, PART_BF_MENL4);
}

/* The test teams' members (the save's battle teams, BATTLE_TEAM): card or -1. */
static int test_member(int side, int m)
{
    return m < TEAM_MEMBERS ? savedata_team_member(BATTLE_TEAM(side), m) : -1;
}

/* Map Size's index for the field menu's strings 14-16: 180 / 360 / 540 m. */
static int map_size_index(void)
{
    return SDL_clamp(savedata_test_map_size() / 180 - 1, 0, 2);
}

/* Neither menu shows values: CBattleInfoWnd and CStageInfoWnd draw them. */
static void refresh_values(void)
{
}

static bool play_field(int field);
static bool stage_ok(int stage);
static int stage_index(int stage);

/* CBattleTestMngr::normalizeDataBase (FUN_08824084): a stage that can't be chosen
 * becomes stage 2. The port first repairs what older port saves left blank. */
static void normalize_test(void)
{
    savedata_test_repair();
    if (!savedata_stage_available(savedata_test_stage()))
        savedata_set_test_stage(2);
}

static void menu_start(bool story)
{
    memset(&g, 0, sizeof g);
    g.story = story;
    g.mission_rec = -1;
    savedata_set_play_mode(story ? PLAY_STORY : PLAY_BATTLE); /* FUN_0889dc38(1 / 2) */
    music_menu(); /* FUN_0888d2ac, from the Battle Mode screens and the hub */
    if (story)
        build_story_menu();
    else
        build_mode_menu();
    build_select_menu();
    build_test_menu();
    build_field_menu();
    build_arena_menu();
    g.arena_team = -1;
    g.opponent = 50;     /* the first three-OKE team */
    g.opp_scroll = 50 - 3;
    refresh_values();
    g.stack[0] = SCR_MODE;
    g.depth = 1;
    ui_menu_open(&g.mode);
    if (!story) {
        SDL_Log("[battle-menu] Battle Mode top menu (CBattleModeMngr)");
        return;
    }
    SDL_Log("[battle-menu] the briefing hub (CBriefingMngr), %d items", g.mode.count);
    play_field(FIELD_HUB); /* a lesson's first script, hidden on the hub */
}

void battle_menu_start(void) { menu_start(false); }
void battle_menu_start_story(void) { menu_start(true); }

bool battle_menu_story_advanced(void) { return g.story_advance; }
bool battle_menu_is_story(void) { return g.story; }

/* CBattleMissionFlow's result (FUN_08818ff0): a won battle on a mission's stage moves
 * the story on, unless the step is a lesson's (FUN_08a69a64). */
static const char *record_string(int rec, uint32_t off)
{
    uint32_t p = gamedata_word(MISSION_RECORDS + MISSION_STRIDE * (uint32_t)rec + off, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

void battle_menu_battle_over(int result)
{
    /* The battle records each flow adds one to after its battle, whatever the result:
     * CBattleTestFlow (FUN_088234f8), CBattleArenaFlow (FUN_08808f98), CBattleMissionFlow
     * (FUN_08818ff0). The arena's result and Victory Points (the rest of FUN_08808f98)
     * aren't ported. */
    if (g.launched == LAUNCH_TEST)
        savedata_record_add(REC_TEST_RUNS);
    else if (g.launched == LAUNCH_ARENA)
        savedata_record_add(REC_ARENA);
    else if (g.launched == LAUNCH_MISSION)
        savedata_record_add(REC_MISSIONS);
    g.launched = LAUNCH_NONE;
    if (!g.story)
        return;
    /* The record's script for a win (+0x3BC file, +0x3C0 name) or else (+0x3C4,
     * +0x3C8): the lesson battles' tutorialNN_succeed / _fail (FUN_08886e9c ..
     * FUN_088871a8 into the battle's settings), played on the way back. */
    int rec = g.mission_rec;
    g.after_file[0] = g.after_id[0] = 0;
    if (rec >= 0 && rec < MISSION_COUNT) {
        const char *file = record_string(rec, result == 0 ? 0x3BC : 0x3C4);
        const char *id = record_string(rec, result == 0 ? 0x3C0 : 0x3C8);
        if (file && id && *file && *id) {
            snprintf(g.after_file, sizeof g.after_file, "%s", file);
            snprintf(g.after_id, sizeof g.after_id, "%s", id);
        }
    }
    if (result != 0)
        return;
    int stage = g.setup.stage;
    if (stage >= MISSION_STAGE_FIRST && stage <= MISSION_STAGE_LAST &&
        !storydb_lecture_part(savedata_story_step())) {
        g.story_advance = true;
        SDL_Log("[battle-menu] mission won (stage %d): the story goes on", stage);
    }
}

/* A script hidden on a screen (CEventScriptField, ops 0x1F / 0x20) plays over it from
 * the briefing's script file, once. */
static bool play_field(int field)
{
    const char *hidden = savedata_story_field_seek(field, 0);
    if (!g.story || !hidden || !*hidden)
        return false;
    char id[0x41];
    snprintf(id, sizeof id, "%s", hidden);
    savedata_story_field_clear(field, 0);
    if (!scene_start(savedata_story_script(), id))
        return false;
    push(SCR_SCENE);
    return true;
}

/* CEventScriptField's menu numbers (ops 0x1F / 0x20) to the save's menus
 * (FUN_088df724). */
static int field_of(int menu)
{
    static const uint8_t k_menus[] = {10, 0x14, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x28, 0x29,
                                      0x2A, 0x32, 0x33, 0x34, 0x35, 0x3C, 0x46, 0x50, 0x5A};
    for (int i = 0; i < (int)sizeof k_menus; i++)
        if (k_menus[i] == menu)
            return i;
    return -1;
}

bool battle_menu_field(int menu, int key)
{
    int field = field_of(menu);
    const char *hidden = g.story && field >= 0 ? savedata_story_field_seek(field, key) : NULL;
    if (!hidden || !*hidden || g.overlay)
        return false;
    char id[0x41];
    snprintf(id, sizeof id, "%s", hidden);
    savedata_story_field_clear(field, key);
    if (!scene_start(savedata_story_script(), id))
        return false;
    g.overlay = true;
    return true;
}

const BattleSetup *battle_menu_setup(void)
{
    return &g.setup;
}

void battle_menu_resume(void)
{
    music_menu();
    g.message = NULL;
    if (g.after_id[0]) {
        if (scene_start(g.after_file, g.after_id))
            push(SCR_SCENE);
        g.after_file[0] = g.after_id[0] = 0;
    }
    if (g.story) { /* Mission's state */
        int cursor = g.select.cursor;
        build_select_menu();
        g.select.cursor = cursor;
    }
    UiMenu *m = menu_of(top());
    if (m)
        ui_menu_open(m);
}

/* ---- building the battle (CBattleTestFlow::buildBattle FUN_08823774,
 * CBattleArenaFlow::CImpl::buildBattle FUN_088098e0) ---- */

static int resolve_map(int stage)
{
    int map = stage_map(stage);
    if (map < 0) { /* "Select Randomly": one of the available stages */
        int ok[STAGE_LIST], n = 0;
        for (int st = 0; st < STAGE_LIST - 1; st++)
            if (savedata_stage_available(st))
                ok[n++] = st;
        map = n ? stage_map(ok[SDL_GetTicks() % (unsigned)n]) : (int)(SDL_GetTicks() % 25);
    }
    return map;
}

static void build_test_battle(void)
{
    BattleSetup *s = &g.setup;
    memset(s, 0, sizeof *s);
    g.launched = LAUNCH_TEST;
    /* CTeamDataBase2Use: the Friend team fights as yours, the Enemy team against it;
     * the members take the free spots in order (FUN_08ac8eec). */
    static const int k_team[2] = {TEAM_FRIEND, TEAM_ENEMY};
    for (int side = 0; side < 2; side++) {
        for (int m = 0; m < SETUP_TEAM_MAX; m++)
            if (test_member(k_team[side], m) >= 0)
                setup_card(s, side, s->count[side], test_member(k_team[side], m),
                           savedata_team_spot(BATTLE_TEAM(k_team[side]), m));
        if (s->count[side] == 1)
            snprintf(s->team_label[side], sizeof s->team_label[side], "%s", s->oke[side][0].label);
        else
            snprintf(s->team_label[side], sizeof s->team_label[side], "%s", s_test(k_team[side] == TEAM_ENEMY ? 9 : 10));
    }
    int stage = savedata_test_stage();
    s->stage = stage;
    s->map = resolve_map(stage);
    s->time_limit = (float)savedata_test_time();
    s->map_size = stage_size(stage, map_size_index());
    s->barricade = savedata_test_barricade();
    s->kind = BKIND_TEST; /* FUN_08823774 */
    SDL_Log("[battle-menu] Test Program: %s (%d) vs %s (%d) on stage %d (map %02d), %d s", s->team_label[0],
            s->count[0], s->team_label[1], s->count[1], s->stage, s->map, savedata_test_time());
}

/* The arena: your team card's members on their formation spots, against the
 * opponent's OKEs (CBattleSettingInfo: the count at +4, the records at +0x14 + 0x40 n,
 * GetEnemyOke FUN_08886384, and their spots at +0xD4 + 4 n). */
static void build_arena_battle(void)
{
    BattleSetup *s = &g.setup;
    memset(s, 0, sizeof *s);
    g.launched = LAUNCH_ARENA;
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int card = savedata_team_member(g.arena_team, m);
        if (card >= 0)
            setup_card(s, 0, s->count[0], card, savedata_team_spot(g.arena_team, m));
    }
    savedata_team_name(g.arena_team, s->team_label[0], sizeof s->team_label[0]);
    const char *name = arena_name(g.opponent);
    snprintf(s->team_label[1], sizeof s->team_label[1], "%s", name ? name : "?");
    int n = SDL_clamp(arena_word(g.opponent, 4, 1), 1, SETUP_TEAM_MAX);
    for (int m = 0; m < n; m++) {
        BattleOke *o = &s->oke[1][s->count[1]];
        const char *oke = arena_oke(g.opponent, m);
        if (!oke || !*oke)
            continue;
        o->card = -1;
        snprintf(o->path, sizeof o->path, "%s", oke);
        if (n > 1)
            snprintf(o->label, sizeof o->label, "%.40s %c", name ? name : "?", '1' + m);
        else
            snprintf(o->label, sizeof o->label, "%.40s", name ? name : "?");
        int spot = arena_word(g.opponent, 0xD4u + 4u * (uint32_t)m, (uint32_t)-1);
        o->spot = spot >= 0 && spot < 9 ? spot : -1;
        s->count[1]++;
    }
    s->stage = arena_word(g.opponent, 0, 75);
    s->map = resolve_map(s->stage);
    float t = arena_float(g.opponent, 0x114); /* -> CBattleParam +8 (FUN_0887e2f8: 30-300) */
    s->time_limit = t >= 30.0f && t <= 300.0f ? t : 30.0f;
    s->map_size = stage_size(s->stage, 2);
    s->barricade = 1;
    s->arena = true;
    s->kind = BKIND_ARENA; /* FUN_088098e0 */
    SDL_Log("[battle-menu] Battle Arena: %s (%d) vs %s (%d) on stage %d (map %02d), %.0f s", s->team_label[0],
            s->count[0], s->team_label[1], s->count[1], s->stage, s->map, s->time_limit);
}

/* CBattleMissionFlow::buildBattle (FUN_08819478) from CBattleMissionDataBase
 * (FUN_08836ed4): the record of the save's current mission: stage at +0, enemy count
 * at +8, their designs at +0xC + 0x40 n with spots at +0xCC + 4 n, the time limit at
 * +0x114. The player's side is the team card chosen on the mission screen. */
static void build_mission_record(int rec);

static void build_mission_battle(void)
{
    build_mission_record(savedata_story_battle());
}

void battle_menu_direct_mission(int rec)
{
    memset(&g, 0, sizeof g); /* not menu_start: no hub, no hidden script */
    g.story = true;
    savedata_set_play_mode(PLAY_STORY);
    g.mission_rec = rec;
    g.arena_team = 0; /* the story preset's team (savedata_story_preset) */
    build_mission_record(rec);
}

static void build_mission_record(int rec)
{
    BattleSetup *s = &g.setup;
    memset(s, 0, sizeof *s);
    g.mission_rec = rec;
    g.launched = LAUNCH_MISSION;
    uint32_t base = MISSION_RECORDS + MISSION_STRIDE * (uint32_t)rec;
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int card = savedata_team_member(g.arena_team, m);
        if (card >= 0)
            setup_card(s, 0, s->count[0], card, savedata_team_spot(g.arena_team, m));
    }
    savedata_team_name(g.arena_team, s->team_label[0], sizeof s->team_label[0]);
    const char *name = table_string(MISSION_NAMES, rec, MISSION_COUNT);
    snprintf(s->team_label[1], sizeof s->team_label[1], "%s", name ? name : "?");
    int n = SDL_clamp((int)gamedata_word(base + 8, 1), 1, SETUP_TEAM_MAX);
    for (int m = 0; m < n; m++) {
        uint32_t at = base + 0xC + 0x40u * (uint32_t)m;
        const char *oke = gamedata_string(at);
        if (!oke || !*oke)
            continue;
        BattleOke *o = &s->oke[1][s->count[1]];
        o->card = -1;
        snprintf(o->path, sizeof o->path, "%s", oke);
        snprintf(o->label, sizeof o->label, "%.40s %c", name ? name : "?", '1' + m);
        int spot = (int)gamedata_word(base + 0xCC + 4u * (uint32_t)m, 0xFFFFFFFFu);
        o->spot = spot >= 0 && spot < 9 ? spot : -1;
        s->count[1]++;
    }
    s->stage = (int)gamedata_word(base, 64);
    s->map = resolve_map(s->stage);
    uint32_t tw = gamedata_word(base + 0x114, 0);
    float t;
    memcpy(&t, &tw, sizeof t);
    s->time_limit = t >= 30.0f && t <= 300.0f ? t : 300.0f;
    s->map_size = stage_size(s->stage, 2);
    s->barricade = 1;
    s->arena = true;
    /* CBattleMissionFlow sets kind 6 (FUN_08819478), whose menu has Quit. The owner's
     * PPSSPP screenshot of a Story Mode battle shows Restart and End Battle, kind 1's
     * rows: Story Mode's battles take that (the flow that sets it isn't traced). */
    s->kind = g.story ? BKIND_TEST : BKIND_MISSION;
    SDL_Log("[battle-menu] %s: %s (%d) vs %d OKEs on stage %d (map %02d, %.0f m), %.0f s", name ? name : "Mission",
            s->team_label[0], s->count[0], s->count[1], s->stage, s->map, s->map_size, s->time_limit);
}

/* The mission screen (CBattleMissionMngr, FUN_0881a26c): the briefing hidden on it
 * plays, then the team list (FUN_0881a428), then "Start battle?". */
static void open_mission(void)
{
    g.teams_for_mission = true;
    g.team_cursor = g.arena_team >= 0 ? g.arena_team : SDL_max(team_menu_selected(), 0);
    if (play_field(FIELD_MISSION))
        g.scene_then_teams = true;
    else
        push(SCR_TEAMS);
}

/* ---- per-screen input ---- */

static void open_system_menu(void);

static int update_mode(void)
{
    UiMenu *m = &g.mode;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        UiMenuItem *it = &m->item[m->cursor];
        if (g.story && it->is_new && !it->disabled) { /* FUN_0893b748: seen */
            for (int i = 0; i < 6; i++)
                if ((int)gamedata_word(STORY_ITEMS + 4u * (uint32_t)i, (uint32_t)i) == it->id &&
                    savedata_menu_limit(i) == 2)
                    savedata_set_menu_limit(i, 1);
            it->is_new = false;
        }
        if (it->disabled) {
            g.message = s_mode(0x16);
        } else if (it->id == 3) { /* eTOP_MENU_TYPE 2: CBattleSelectFlow */
            battle_menu_open_select();
        } else if (it->id == 5) {
            if (play_field(field_of(0x46))) /* the System Menu's lesson script first */
                g.scene_then_save = true;
            else
                open_system_menu();
        } else if (it->id == 2) { /* eTOP_MENU_TYPE 1: CTeamFormationFlow */
            team_menu_open();
            push(SCR_TEAMFORM);
            battle_menu_field(0x28, 0);
        } else if (it->id == 1) { /* eTOP_MENU_TYPE 0: CDesignFlow */
            oke_menu_open();
            push(SCR_OKECONFIG);
            battle_menu_field(0x1E, 0);
        } else if (it->id == 4) { /* eTOP_MENU_TYPE 3: CShopFlow */
            shop_menu_open();
            push(SCR_SHOP);
            battle_menu_field(0x3C, 0);
        } else if (g.story && it->id == 0) { /* CLectureFlow */
            lesson_screen_open();
            push(SCR_LESSON);
        } else {
            SDL_Log("[battle-menu] \"%s\" chosen: that flow isn't ported", it->text ? it->text : "?");
            g.message = it->text;
        }
    } else if (pad_pressed(PSP_CTRL_CROSS) && !g.story) { /* the hub has no way back */
        sound_se(SE_CANCEL, 1.0f);
        /* The game asks whether to go back to the title (CSystemMngr); the port
         * goes back at once. */
        pop();
    }
    return 1;
}

static int update_select(void)
{
    UiMenu *m = &g.select;
    if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        UiMenuItem *it = &m->item[m->cursor];
        if (it->is_new && !it->disabled) { /* FUN_0893bb9c: seen */
            if (savedata_menu_limit(SELECT_LIMIT + it->id) == 2)
                savedata_set_menu_limit(SELECT_LIMIT + it->id, 1);
            it->is_new = false;
        }
        switch (ui_menu_id(m)) {
        case 0: /* CBattleTestFlow */
            normalize_test();
            push(SCR_TEST);
            ui_menu_open(&g.test);
            battle_menu_field(0x33, 0);
            break;
        case 2: /* CBattleArenaFlow */
            push(SCR_ARENA);
            ui_menu_open(&g.arena);
            battle_menu_field(0x35, 0);
            break;
        case 1: /* CBattleMissionFlow (FUN_08880bc4 kind 4) */
            if (m->item[m->cursor].disabled)
                g.message = s_mode(0x16);
            else
                open_mission();
            break;
        default: /* CMatchMakeFlow: an offline tournament/league organiser */
            matchmake_open();
            push(SCR_MATCHMAKE);
            break;
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
        ui_menu_open(&g.mode);
    }
    return 1;
}

enum { ASK_TEST, ASK_ARENA, ASK_TITLE, ASK_MISSION };

static void open_ask(bool arena)
{
    g.ask_kind = arena ? ASK_ARENA : ASK_TEST;
    ui_ask_open(&g.ask, arena ? s_arena(36) : s_test(33), s_test(31), s_test(32), 0);
    push(SCR_ASK);
}

/* System Menu (top menu id 5): CSystemMngr (src/product/systemmngr.cpp). Its
 * Initialize (FUN_08ab9e50) builds a CTopMenuWnd at (0, 0x1C) from the nine ids at
 * 0x08bfe4cc (0-8, FUN_0893b54c); an item shows when its menu limit word 0x67 + id
 * (CMenuLimitDataBase + 0x19C, FUN_0895e874) isn't 0. Text: design string 0xA7 + id;
 * help 0xB8 + id. Mode 1's input (FUN_08ab6420) on circle:
 *   0 Save Game: mode 0x18 (FUN_08ab60bc), CSaveMngr's save list at once (exec 5);
 *   1: mode 4, 2: mode 5, 3: mode 6, 4: mode 0x13, 5: mode 8 (not ported);
 *   6 Change Player Name: mode 9 (FUN_08ab5ac4), the keyboard on the name;
 *   8: mode 2 (FUN_08ab5224), the question design string 0x6A; yes ends the
 *      System Menu with 8 (FUN_08ab6908), which its caller takes as back to the title.
 * Cross leaves the System Menu (result 9). */
#define SYS_ITEMS 9
/* Backlight (id 5) sets the PSP screen's backlight time, which a PC doesn't have: the
 * port leaves it out of the menu (not native, docs/mod-features/no-backlight-item.md). */
#define SYS_BACKLIGHT 5
#define SYS_LIMIT LIMIT_SYSTEM
#define STR_ENTER_PLAYER_NAME 0x00437B1Cu /* "Enter Player Name" (0x08c3bb1c) */

static void build_system_menu(void)
{
    top_menu(&g.sys, 0);
    for (int id = 0; id < SYS_ITEMS; id++) {
        int state = savedata_menu_limit(SYS_LIMIT + id);
        if (!state || id == SYS_BACKLIGHT)
            continue;
        UiMenuItem *it = ui_menu_add(&g.sys, design_string(0xA7 + id, 1), id, 0xB8 + id, PART_BF_MENB4, PART_BF_MENL4);
        if (it)
            it->is_new = state == 2;
    }
}

static void open_system_menu(void)
{
    build_system_menu();
    if (g.sys.count == 0) {
        SDL_Log("[battle-menu] System Menu: every item's menu limit (words 0x67-0x6F) is off");
        g.message = s_mode(0x16);
        return;
    }
    push(SCR_SYSTEM);
    ui_menu_open(&g.sys);
}

static int g_loaded_kind = -1; /* Load Game's kind once its file is in, else -1 */

int battle_menu_take_loaded(void)
{
    int k = g_loaded_kind;
    g_loaded_kind = -1;
    return k;
}

/* Load Game (mode 4, FUN_08abb0b8): the game opens the PSP's own load list
 * (CUtility::InitStartListLoad FUN_08b23e4c) on the Story Data and Battle Data
 * names together (FUN_08a61820, types 1 / 2: two name filters); once a file is in it
 * sets the game mode from the file's kind (FUN_0889ddb0: 1 Story, 2 Battle) and
 * ends the System Menu, which restarts that mode with the loaded data. The port has
 * no PSP list: as its Continue does, it asks Story Data or Battle Data first (the
 * entrance's two strings), then lists that kind's files (save_files.c). */
#define STR_STORY_DATA 0x00437D58u
#define STR_BATTLE_DATA 0x00437D64u

static void open_load_kind(void)
{
    ui_popup_init(&g.load_popup, 0x8C, g.sys.cursor * 0x13 + 0x1A, 0x6E);
    ui_popup_add(&g.load_popup, gamedata_string(STR_STORY_DATA), 0xB9);
    ui_popup_add(&g.load_popup, gamedata_string(STR_BATTLE_DATA), 0xB9);
    g.load_popup.cursor = g.story ? 0 : 1;
    push(SCR_LOAD_KIND);
}

static int update_load_kind(void)
{
    int r = ui_popup_update(&g.load_popup);
    if (r >= 0) {
        sound_se(SE_DECIDE, 1.0f);
        save_files_open(&g.files, r == 0 ? SAVE_STORY : SAVE_BATTLE, false);
        g.picking = true;
    } else if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
}

static void update_load(void)
{
    if (savedata_io_update())
        return;
    g.loading = false;
    if (savedata_result() == 0) {
        g_loaded_kind = g.files.kind;
        SDL_Log("[battle-menu] Load Game: %s %s loaded: restarting that mode",
                g.files.kind == SAVE_STORY ? "Story Data" : "Battle Data", g.files.chosen);
    } else {
        g.files.msg = "The save data couldn't be read.";
        g.picking = true; /* back to the list */
    }
}

/* Sound Levels (mode 5): CSoundVolumeWnd (ctor FUN_08aa2e6c, Create FUN_08aa3004 at
 * (0x8C, the item's row x 0x13 + 0x1A), 0x109 x 0x3D; input FUN_08aa3bf8, draw
 * FUN_08aa4270). Three rows 0x11 apart: music, sound effects, voice, each a value
 * 0..0x80 (the system data's volume x 128, FUN_08aa3784). Up / down move (a fresh
 * press past either end wraps), left / right change the value by one (held repeats;
 * a fresh press past either end wraps 0 <-> 0x80), each change goes into the system
 * data and the sound category at once (FUN_08aa37f0) with sound 0x10; triangle on
 * the voice row plays the sample voice (FUN_08b3761c, "voice/til/til0023380.at3",
 * key guide design string 0x105); cross stops it and closes the window (sound 0xB).
 * The help line is design string 0xCB + row. */
#define VOL_X 0x8C
#define VOL_W 0x109
#define VOL_H 0x3D
#define SAMPLE_VOICE 0x00433C08u /* 0x08c37c08 "voice/til/til0023380.at3" */

static int vol_value(int row)
{
    return (int)(savedata_volume(row) * 128.0f);
}

static void vol_set(int row, int v)
{
    savedata_set_volume(row, (float)v * (1.0f / 128.0f));
    savedata_apply_volume(row);
}

static int update_sound(void)
{
    int row = g.vol_cursor, before = vol_value(row);
    if (pad_pressed(PSP_CTRL_TRIANGLE) && row == 2) {
        voice_play(gamedata_string(SAMPLE_VOICE));
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        voice_stop();
        sound_se(SE_CANCEL, 1.0f);
        pop();
        return 1;
    } else if (pad_repeat(PSP_CTRL_UP)) {
        if (row > 0)
            g.vol_cursor--;
        else if (pad_trigger(PSP_CTRL_UP))
            g.vol_cursor = 2;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (row < 2)
            g.vol_cursor++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            g.vol_cursor = 0;
    } else if (pad_repeat(PSP_CTRL_LEFT)) {
        int v = before;
        if (v > 0)
            v--;
        else if (pad_trigger(PSP_CTRL_LEFT))
            v = 0x80;
        vol_set(row, v);
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        int v = before;
        if (v < 0x80)
            v++;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            v = 0;
        vol_set(row, v);
    }
    if (g.vol_cursor != row)
        sound_se(SE_CURSOR, 1.0f);
    else if (vol_value(row) != before)
        sound_se(0x10, 1.0f);
    return 1;
}

/* FUN_08aa4270: the frame (part 0x9D, 12-pixel borders); the cursor bar at (8, row x
 * 0x11 + 6), 0xFD x 0xD (FUN_088b3d78); each row's name picture (0x45 / 0x47 / 0x49)
 * at (0xE, +6) and the track (0x43) at (0x43, centred in 0xD), the cursor's row with
 * the lit pictures (0x46 / 0x48 / 0x4A, 0x44: the game draws them through a stencil
 * of the cursor bar); then the row's bar (0x3F + row) at (0x60, centred) stretched
 * to the value's width; the key guide on the voice row. The bar's colour and its
 * slide between rows are the port's guesses (the cursor class isn't traced). */
static void draw_sound(void)
{
    int x = VOL_X, y = g.vol_y;
    ui_frame(ui_part(0x9D), x, y, VOL_W, VOL_H, 12, 1.0f);
    ui_fill(x + 8, y + g.vol_cursor * 0x11 + 6, 0xFD, 0xD, 0xFF6D6D6D);
    for (int row = 0; row < 3; row++) {
        bool on = row == g.vol_cursor;
        int ry = y + row * 0x11;
        ui_pic(ui_part(0x45 + 2 * row + (on ? 1 : 0)), x + 0xE, ry + 6, 1.0f, false);
        Picture *track = ui_part(on ? 0x44 : 0x43);
        int th = track ? picture_height(track) : 0xD;
        ui_pic(track, x + 0x43, ry + (0xD - th) / 2 + 6, 1.0f, false);
        Picture *bar = ui_part(0x3F + row);
        if (bar) {
            int bw = picture_width(bar), bh = picture_height(bar), v = vol_value(row);
            if (v > 0)
                picture_draw_ex(bar, x + 0x60, ry + (0xD - bh) / 2 + 6, 0, v, bh, 0, 0, bw, bh, BLEND_ALPHA,
                                0xFFFFFFFF, 0, 0, 0, 0);
        }
    }
    if (g.vol_cursor == 2) {
        TextStyle st = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
        key_guide_draw(design_string(0x105, 1), ui_part(0xE0), &st, 1, 0xCE, 1.0f);
    }
}

static int update_system(void)
{
    UiMenu *m = &g.sys;
    if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        UiMenuItem *it = &m->item[m->cursor];
        if (it->is_new) { /* seen */
            if (savedata_menu_limit(SYS_LIMIT + it->id) == 2)
                savedata_set_menu_limit(SYS_LIMIT + it->id, 1);
            it->is_new = false;
        }
        switch (it->id) {
        case 0: /* Save Game: the file list, a file to save over or New Data */
            save_files_open(&g.files, g.story ? SAVE_STORY : SAVE_BATTLE, true);
            g.picking = true;
            break;
        case 1: /* Load Game: mode 4 */
            open_load_kind();
            break;
        case 2: /* Sound Levels: mode 5 (FUN_08ab5450) */
            g.vol_cursor = 0;
            g.vol_y = m->cursor * 0x13 + 0x1A;
            push(SCR_SOUND);
            break;
        case 6: { /* Change Player Name */
            char name[PLAYER_NAME_INPUT + 1];
            savedata_player_name(name, sizeof name);
            osk_open(gamedata_string(STR_ENTER_PLAYER_NAME), name, PLAYER_NAME_INPUT);
            g.naming = true;
            break;
        }
        case 8:
            g.ask_kind = ASK_TITLE;
            ui_ask_open(&g.ask, design_string(0x6A, 1), design_string(5, 1), s_test(32), 1);
            push(SCR_ASK);
            break;
        default:
            SDL_Log("[battle-menu] System Menu: \"%s\" isn't ported", it->text ? it->text : "?");
            g.message = it->text;
            break;
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
        ui_menu_open(&g.mode);
    }
    return 1;
}

/* FUN_08ab7258: on OK the name goes in (and to the player's team cards); either way
 * back to the System Menu. */
static void update_naming(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    g.naming = false;
    if (r == OSK_OK) {
        savedata_set_player_name(osk_text(), true);
        SDL_Log("[battle-menu] player name \"%s\"", osk_text());
    }
}

static void update_save(void)
{
    if (savedata_io_update())
        return;
    g.saving = false;
    if (savedata_result() == 0)
        snprintf(g.save_msg, sizeof g.save_msg, "Saved as %s.", g.story ? g_save.story_file : g_save.battle_file);
    else
        snprintf(g.save_msg, sizeof g.save_msg, "The save failed (0x%08X).", (unsigned)savedata_result());
    g.message = g.save_msg;
}

static int update_test(void)
{
    UiMenu *m = &g.test;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        switch (ui_menu_id(m)) {
        case 0: /* FUN_08824970: the Enemy / Friend popup */
            g.side_popup.cursor = g.team_side;
            memset(g.side_popup.mark, 0, sizeof g.side_popup.mark);
            g.side_popup.mark[g.team_side] = true;
            push(SCR_TEST_SIDE);
            break;
        case 1:
            push(SCR_FIELD);
            ui_menu_open(&g.field);
            break;
        case 5: /* Start Test: the checks of procPopUiSynchronizerMode, then the question */
            if (test_member(TEAM_ENEMY, 0) < 0)
                g.message = s_test(84);
            else if (test_member(TEAM_FRIEND, 0) < 0)
                g.message = s_test(85);
            else
                open_ask(false);
            break;
        case 2:
            g.message = s_test(0x3B);
            break;
        default:
            SDL_Log("[battle-menu] \"%s\" isn't ported", m->item[m->cursor].text ? m->item[m->cursor].text : "?");
            g.message = m->item[m->cursor].text;
            break;
        }
    } else if (ui_menu_id(m) == 2 && pad_repeat(PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
        /* Test Time: the game takes a number (string 52 "Start Inputting Value");
         * the port steps it by 10 s within CBattleParam's 30-300. */
        int t = savedata_test_time() + (pad_repeat(PSP_CTRL_RIGHT) ? 10 : -10);
        savedata_set_test_time(SDL_clamp(t, 30, 300));
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
        ui_menu_open(&g.select);
    }
    return 1;
}

/* Select OKE to Test's strings (CBattleTestString): guide 0x2F / 0x30 with "Change
 * Team", help 0x41 / 0x43 / 0x42, "Unregister OKE?" 0x25, the blank card 0x2C. */
static const char *s_test_id(int id) { return s_test(id); }
static const TeamMembersText k_test_members = {
    s_test_id, 0x2F, 0x30, 0x41, 0x43, 0x42, 0x25, 0x2C,
};

/* The popup (CPopupMenu at +0x78, made in FUN_08827c98: x 0x8C, 0x50 wide, Enemy and
 * Friend, strings 9 / 10, help 0x3F / 0x40). Its y is the title's height + 2
 * (FUN_0895ef4c); 0x19 + 2 matches the owner's PPSSPP shot. */
static int update_test_side(void)
{
    int r = ui_popup_update(&g.side_popup);
    if (r >= 0) {
        sound_se(SE_DECIDE, 1.0f);
        g.team_side = r; /* beginModeMember (FUN_08829970) on that team */
        team_members_open(BATTLE_TEAM(r), true, &k_test_members);
        g.depth--; /* the popup closes */
        push(SCR_TEST_TEAM);
    } else if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
}

static int update_test_team(void)
{
    int r = team_members_update(1.0f / 60.0f);
    if (r == 0) {
        pop();
        ui_menu_open(&g.test);
    } else if (r == 2) { /* "Change Team" */
        g.team_side ^= 1;
        team_members_set_team(BATTLE_TEAM(g.team_side));
    }
    return 1;
}

static int update_field(void)
{
    UiMenu *m = &g.field;
    int id = ui_menu_id(m);
    if (pad_pressed(PSP_CTRL_CIRCLE) && id == 0) {
        sound_se(SE_DECIDE, 1.0f);
        int st = savedata_test_stage();
        g.stage_cursor = stage_index(st);
        g.stage_scroll = SDL_max(0, g.stage_cursor - STAGE_SHOWN + 1);
        push(SCR_STAGES);
    } else if (pad_pressed(PSP_CTRL_CIRCLE) && id > 0) {
        /* FUN_08827c98's popups: Map Size (+0x90) at (0x8C, title + 0x15), 0x50 wide,
         * strings 14-16 (180 / 360 / 540 m, 0x08bd89d8); Barricade (+0x94) at (0x8C,
         * title + 0x28), 0x9E wide, strings 17-19. Each opens on the current value. */
        sound_se(SE_DECIDE, 1.0f);
        g.field_popup_id = id;
        if (id == 1) {
            ui_popup_init(&g.field_popup, 0x8C, 0x19 + 0x15, 0x50);
            for (int i = 0; i < 3; i++)
                ui_popup_add(&g.field_popup, s_test(14 + i), 0x45);
            g.field_popup.cursor = map_size_index();
            g.field_popup.mark[g.field_popup.cursor] = true;
        } else {
            ui_popup_init(&g.field_popup, 0x8C, 0x19 + 0x28, 0x9E);
            for (int i = 0; i < 3; i++)
                ui_popup_add(&g.field_popup, s_test(17 + i), 0x46);
            g.field_popup.cursor = savedata_test_barricade();
            g.field_popup.mark[g.field_popup.cursor] = true;
        }
        push(SCR_FIELD_POPUP);
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
        ui_menu_open(&g.test);
    }
    return 1;
}

static int update_field_popup(void)
{
    int r = ui_popup_update(&g.field_popup);
    if (r >= 0) {
        sound_se(SE_DECIDE, 1.0f);
        if (g.field_popup_id == 1)
            savedata_set_test_map_size((r + 1) * 180); /* FUN_0887e2b8 */
        else
            savedata_set_test_barricade(r);             /* FUN_0887e378 */
        pop();
    } else if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
}

/* The stage at a list position: the inverse of the order table. */
static int stage_at(int pos)
{
    for (int s = 0; s < STAGE_LIST; s++)
        if ((int)gamedata_word(STAGE_ORDER + 4u * (uint32_t)s, (uint32_t)s) == pos)
            return s;
    return pos;
}

/* CStageSelectWnd's entries are switched on by FUN_08827c98 for the stages the save
 * makes available (FUN_0889ed84: map state 1, never 13; the Shop's map items add
 * more). "Select Randomly" is kept on. */
static bool stage_ok(int stage)
{
    return stage == STAGE_LIST - 1 || savedata_stage_available(stage);
}

/* The places whose stage is switched on, in place order. The game's list relayout
 * (FUN_08aaf7a4) puts only the switched-on entries in the row, one after another, so
 * a stage the save doesn't have is left out, not shown locked; the cursor's next /
 * previous (FUN_08aaf430 / FUN_08aaf364) step over the others the same way. */
static int stage_list(int out[STAGE_LIST])
{
    int n = 0;
    for (int pos = 0; pos < STAGE_LIST; pos++)
        if (stage_ok(stage_at(pos)))
            out[n++] = stage_at(pos);
    return n;
}

/* The row index of a stage, or 0 (the first entry) when the stage isn't listed. */
static int stage_index(int stage)
{
    int list[STAGE_LIST], n = stage_list(list);
    for (int i = 0; i < n; i++)
        if (list[i] == stage)
            return i;
    return 0;
}

/* CStageSelectWnd (Create FUN_08aae130 at (0, 0x50)): the stage pictures in a row
 * from x (0x1D0 - 3 x width) / 2, a picture's width + 8 apart (the cursor window is
 * 3 x width + 0x10), the name window (bf_mpwind, FUN_08aafd10) at (0, 0x54) under
 * them, 0x1E0 wide, the name centred in white (FUN_08aaff5c). Left / right move;
 * triangle is "Select Randomly" (string 54). The game's random choice marks several
 * stages (CBattleParam +0x6C4); the port's stands for it with stage 25. */
static int update_stages(void)
{
    int list[STAGE_LIST], n = stage_list(list); /* place 0 is "Select Randomly" (stage 25) */
    int old_cursor = g.stage_cursor;
    if (g.stage_cursor >= n)
        g.stage_cursor = 0;
    /* FUN_08ab00d0: a held key stops at either end; a fresh press there goes round to
     * the other end. */
    if (pad_repeat(PSP_CTRL_LEFT)) {
        if (g.stage_cursor > 0)
            g.stage_cursor--;
        else if (pad_trigger(PSP_CTRL_LEFT))
            g.stage_cursor = n - 1;
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        if (g.stage_cursor < n - 1)
            g.stage_cursor++;
        else if (pad_trigger(PSP_CTRL_RIGHT))
            g.stage_cursor = 0;
    }
    if (g.stage_cursor != old_cursor)
        sound_se(SE_CURSOR, 1.0f);
    if (g.stage_cursor < g.stage_scroll)
        g.stage_scroll = g.stage_cursor;
    if (g.stage_cursor >= g.stage_scroll + STAGE_SHOWN)
        g.stage_scroll = g.stage_cursor - STAGE_SHOWN + 1;
    if (pad_pressed(PSP_CTRL_CIRCLE) && n > 0) {
        sound_se(SE_DECIDE, 1.0f);
        savedata_set_test_stage(list[g.stage_cursor]);
        pop();
    } else if (pad_pressed(PSP_CTRL_TRIANGLE)) {
        sound_se(SE_DECIDE, 1.0f);
        savedata_set_test_stage(STAGE_RANDOM);
        pop();
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
}

static int update_arena(void)
{
    UiMenu *m = &g.arena;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        switch (ui_menu_id(m)) {
        case 0:
            push(SCR_OPPONENTS);
            break;
        case 1: /* the Team Formation teams */
            g.team_cursor = g.arena_team >= 0 ? g.arena_team : SDL_max(team_menu_selected(), 0);
            push(SCR_TEAMS);
            break;
        default:
            if (g.arena_team < 0 || savedata_team_count(g.arena_team) == 0)
                g.message = s_arena(48);
            else
                open_ask(true);
            break;
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
        ui_menu_open(&g.select);
    }
    return 1;
}

#define TEAM_ROWS 8

/* The arena's Select Team: the 16 team cards. A team must be the player's (status
 * 1) and have an OKE registered (team strings 0x1F and 0x49). */
static int update_teams(void)
{
    int old_cursor = g.team_cursor;
    if (pad_repeat(PSP_CTRL_UP)) {
        g.team_cursor = g.team_cursor > 0 ? g.team_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? SAVE_TEAMS - 1 : 0;
        g.message = NULL;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        g.team_cursor = g.team_cursor < SAVE_TEAMS - 1 ? g.team_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.team_cursor;
        g.message = NULL;
    }
    if (g.team_cursor != old_cursor)
        sound_se(SE_CURSOR, 1.0f);
    if (g.team_cursor < g.team_scroll)
        g.team_scroll = g.team_cursor;
    if (g.team_cursor >= g.team_scroll + TEAM_ROWS)
        g.team_scroll = g.team_cursor - TEAM_ROWS + 1;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        int status = savedata_team_status(g.team_cursor);
        if (status != 1)
            g.message = status == 0 ? s_arena(37) : team_string(0x1F);
        else if (savedata_team_count(g.team_cursor) == 0)
            g.message = team_string(0x49);
        else {
            g.arena_team = g.team_cursor;
            pop();
            if (g.teams_for_mission) {
                g.teams_for_mission = false;
                g.ask_kind = ASK_MISSION;
                ui_ask_open(&g.ask, s_test(33), s_test(31), s_test(32), 0);
                push(SCR_ASK);
            }
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.teams_for_mission = false;
        pop();
    }
    return 1;
}

#define OPP_ROWS 9

static int update_opponents(void)
{
    int old_cursor = g.opponent;
    if (pad_repeat(PSP_CTRL_UP)) {
        if (g.opponent > 0)
            g.opponent--;
        else if (pad_trigger(PSP_CTRL_UP))
            g.opponent = ARENA_COUNT - 1;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (g.opponent < ARENA_COUNT - 1)
            g.opponent++;
        else if (pad_trigger(PSP_CTRL_DOWN))
            g.opponent = 0;
    } else if (pad_repeat(PSP_CTRL_LEFT)) {
        g.opponent = SDL_max(g.opponent - OPP_ROWS, 0);
    } else if (pad_repeat(PSP_CTRL_RIGHT)) {
        g.opponent = SDL_min(g.opponent + OPP_ROWS, ARENA_COUNT - 1);
    }
    if (g.opponent != old_cursor)
        sound_se(SE_CURSOR, 1.0f);
    if (g.opponent < g.opp_scroll)
        g.opp_scroll = g.opponent;
    if (g.opponent >= g.opp_scroll + OPP_ROWS)
        g.opp_scroll = g.opponent - OPP_ROWS + 1;
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        refresh_values();
        pop();
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
}

static int update_ask(float dt)
{
    int r = ui_ask_update(&g.ask, dt);
    if (r < 0)
        return 1;
    pop();
    if (r == 0)
        return 1;
    if (g.ask_kind == ASK_MISSION) {
        build_mission_battle();
        return 2;
    }
    if (g.ask_kind == ASK_TITLE) { /* the System Menu's item 8 */
        SDL_Log("[battle-menu] System Menu: back to the title");
        g.back_to_title = true;
        return 1;
    }
    if (g.ask_kind == ASK_ARENA)
        build_arena_battle();
    else
        build_test_battle();
    return 2;
}

int battle_menu_update(float dt)
{
    if (g.saving) {
        update_save();
        return 1;
    }
    if (g.naming) {
        update_naming();
        return 1;
    }
    if (g.loading) {
        update_load();
        return g_loaded_kind >= 0 ? 0 : 1;
    }
    if (g.picking) {
        int r = save_files_update(&g.files, dt);
        if (r != SAVE_FILES_RUNNING)
            g.picking = false;
        if (r == SAVE_FILES_CHOSEN && !g.files.saving) { /* Load Game */
            savedata_load_start(g.files.kind, g.files.chosen);
            g.loading = true;
        } else if (r == SAVE_FILES_CHOSEN) {
            savedata_save_start(g.files.kind, g.files.chosen);
            g.saving = true;
            snprintf(g.save_msg, sizeof g.save_msg, "Saving...");
            g.message = g.save_msg;
        }
        return 1;
    }
    if (g.overlay) { /* a screen's hidden script (battle_menu_field) takes the input */
        if (!scene_update(dt)) {
            scene_stop();
            g.overlay = false;
            if (g.story && top() == SCR_SELECT) { /* the script may have set the mission */
                int cursor = g.select.cursor;
                build_select_menu();
                g.select.cursor = cursor;
                ui_menu_open(&g.select);
            }
        }
        return 1;
    }
    for (int i = 0; i < g.depth; i++) {
        UiMenu *m = menu_of(g.stack[i]);
        if (m)
            ui_menu_update(m, dt);
    }
    UiMenu *m = menu_of(top());
    if (m) {
        m->active = true;
        if (ui_menu_input(m))
            g.message = NULL;
    }
    int r = 1;
    switch (top()) {
    case SCR_MODE: r = update_mode(); break;
    case SCR_SELECT: r = update_select(); break;
    case SCR_TEST: r = update_test(); break;
    case SCR_TEST_SIDE: r = update_test_side(); break;
    case SCR_TEST_TEAM: r = update_test_team(); break;
    case SCR_FIELD: r = update_field(); break;
    case SCR_FIELD_POPUP: r = update_field_popup(); break;
    case SCR_STAGES: r = update_stages(); break;
    case SCR_ARENA: r = update_arena(); break;
    case SCR_OPPONENTS: r = update_opponents(); break;
    case SCR_ASK: r = update_ask(dt); break;
    case SCR_SYSTEM: r = update_system(); break;
    case SCR_SOUND: r = update_sound(); break;
    case SCR_LOAD_KIND: r = update_load_kind(); break;
    case SCR_TEAMS: r = update_teams(); break;
    case SCR_TEAMFORM:
        if (!team_menu_update(dt)) {
            pop();
            ui_menu_open(&g.mode);
        }
        break;
    case SCR_OKECONFIG:
        if (!oke_menu_update(dt)) {
            pop();
            ui_menu_open(&g.mode);
        }
        break;
    case SCR_SHOP:
        if (!shop_menu_update(dt)) {
            pop();
            ui_menu_open(&g.mode);
        }
        break;
    case SCR_MATCHMAKE:
        if (!matchmake_update(dt)) {
            pop();
            ui_menu_open(&g.select);
        }
        break;
    case SCR_LESSON:
        if (!lesson_screen_update(dt)) {
            pop();
            int id = ui_menu_id(&g.mode);
            build_story_menu(); /* the lessons add items */
            for (int i = 0; i < g.mode.count; i++)
                if (g.mode.item[i].id == id)
                    g.mode.cursor = i;
            ui_menu_open(&g.mode);
        }
        break;
    case SCR_SCENE:
        if (!scene_update(dt)) {
            scene_stop();
            pop();
            if (g.scene_then_teams) {
                g.scene_then_teams = false;
                push(SCR_TEAMS);
            }
            if (g.scene_then_save) {
                g.scene_then_save = false;
                open_system_menu();
            }
        }
        break;
    }
    if (g.story && top() != SCR_SCENE && top() != SCR_LESSON && lesson_take_day_done())
        g.story_advance = true; /* CLectureCredit::ReportEnd: the day's lessons are done */
    if (g.story_advance) {
        SDL_Log("[battle-menu] the briefing ends: next step");
        return 0;
    }
    for (int i = 0; i < g.depth - 1; i++) { /* only the top menu takes input */
        UiMenu *under = menu_of(g.stack[i]);
        if (under && under != menu_of(top()))
            under->active = false;
    }
    if (g.back_to_title) {
        SDL_Log("[battle-menu] back to the title");
        return 0;
    }
    return r;
}

/* ---- drawing ---- */

static const TextStyle *style_dark(void)
{
    static TextStyle st;
    st = text_style(0, 6, 12, 12, 0, 4, 0xFF303030, 0);
    return &st;
}

/* The title bands (menu_title.c). The root is pushed after a clear: "Story Mode"
 * with colour 0 (CBriefingMngr FUN_08892c1c / FUN_08894c60) or "Battle Mode" with
 * colour 7, the trophy band (FUN_08838468). The sub-menus are pushed on it by
 * pushMenuTitle (CBattleTestMngr FUN_08826ad0, CBattleSelectMngr FUN_08883d90,
 * CBattleArenaMngr's own: colour 4, the fist band,
 * popping back when the title is already in the stack); the System Menu pushes
 * "System" with colour 6 (CSystemMngr FUN_08abaa14). */
int battle_menu_titles(MenuTitle *out, int max)
{
    int n = 0;
    if (max <= 0)
        return 0;
    out[n++] = (MenuTitle){s_mode(g.story ? 2 : 3), g.story ? MTW_COLOR_ROOT : MTW_COLOR_ROOT_BATTLE};
    for (int i = 0; i < g.depth && n < max; i++) {
        switch (g.stack[i]) {
        case SCR_SELECT: out[n++] = (MenuTitle){s_select(2), MTW_COLOR_BATTLE}; break;
        case SCR_TEST: out[n++] = (MenuTitle){s_test(2), MTW_COLOR_BATTLE}; break;
        case SCR_TEST_TEAM: out[n++] = (MenuTitle){s_test(3), MTW_COLOR_BATTLE}; break; /* FUN_08826a98(3) */
        case SCR_FIELD: out[n++] = (MenuTitle){s_test(4), MTW_COLOR_BATTLE}; break;
        case SCR_STAGES: out[n++] = (MenuTitle){s_test(11), MTW_COLOR_BATTLE}; break;
        case SCR_ARENA: out[n++] = (MenuTitle){s_arena(2), MTW_COLOR_BATTLE}; break;
        case SCR_SYSTEM: out[n++] = (MenuTitle){gamedata_string(SYSTEM_TITLE), MTW_COLOR_LOUNGE}; break;
        default: break;
        }
    }
    return n;
}

static const char *help_text(void)
{
    if (g.message)
        return g.message;
    switch (top()) {
    case SCR_MODE: return s_mode(g.mode.item[g.mode.cursor].help);
    case SCR_SELECT: return g.select.count ? s_select(g.select.item[g.select.cursor].help) : NULL;
    case SCR_TEST: return s_test(g.test.item[g.test.cursor].help);
    case SCR_FIELD: return s_test(g.field.item[g.field.cursor].help);
    case SCR_ARENA: return s_arena(g.arena.item[g.arena.cursor].help);
    case SCR_TEST_SIDE: return s_test(g.side_popup.help[g.side_popup.cursor]);
    case SCR_TEST_TEAM: return team_members_help();
    case SCR_STAGES: return s_test(68);
    case SCR_FIELD_POPUP: return s_test(g.field_popup.help[g.field_popup.cursor]);
    case SCR_OPPONENTS: return s_arena(45);
    case SCR_TEAMS: return team_string(0x41);
    case SCR_SYSTEM: return design_string(g.sys.item[g.sys.cursor].help, 1);
    case SCR_SOUND: return design_string(0xCB + g.vol_cursor, 1);
    case SCR_LOAD_KIND: return design_string(0xB9, 1);
    case SCR_SCENE: return NULL;
    case SCR_LESSON: return NULL;
    default: return NULL;
    }
}

/* CStageSelectWnd's preview (the stage's bf_mpi picture) with its name window
 * (CNameWnd, bf_mpwind behind the name centred, FUN_08aaff5c). Placement is the
 * port's. */
static void draw_stage_panel(int x, int y, int stage, const char *caption)
{
    /* Stages past the list (the arena's 75-174, named for the developers) show as
     * the list stage of their map, CPresetStage's first field. */
    if (stage >= STAGE_LIST) {
        int map = stage_map(stage);
        stage = map >= 0 && map < STAGE_RANDOM ? map : STAGE_RANDOM;
    }
    Picture *pic = ui_part(stage_part(stage));
    int pw = pic ? picture_width(pic) : 128, ph = pic ? picture_height(pic) : 72;
    ui_fill(x - 2, y - 2, pw + 4, ph + 4, 0xFF303030);
    ui_pic(pic, x, y, 1.0f, false);
    Picture *bar = ui_part(PART_BF_MPWIND);
    if (bar)
        picture_draw_ex(bar, x, y + ph - 16, 0, pw, 16, 0, 0, picture_width(bar), picture_height(bar),
                        BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    const char *name = s_stage(stage);
    TextStyle st = text_style(0, 5, 10, 10, 0, 0, 0xFFFFFFFF, 0);
    int w = ui_text_width(name, &st);
    ui_text(name, &st, x + pw / 2 - w / 2, y + ph - 14, 1.0f);
    if (caption)
        ui_text(caption, style_dark(), x, y - 16, 1.0f);
}

/* CStageInfoWnd mode 0 (size FUN_08aa8d00, frame FUN_08aa97d4, draw FUN_08aa8f2c,
 * values set by FUN_08aa887c): the stage's picture at (+4, +4), then "Map", the map
 * size, "Air Temp.", the stage's temperature and "Barricade" with its setting, in
 * rows 12 apart; the labels at the picture's right + 8, the values right-aligned at
 * the window's right - 6. The frame is parts 0x2E7 / 0x2E8 on top (9 high), rows of
 * 0x2E9 / 0x2EA stripes 4 high, and 0x2EB / 0x2EC at the bottom (10 high), each
 * with 10-pixel ends and a stretched middle. */
#define STAGE_LABELS 0x004876B8u /* 0x08c8b6b8: "Map", "Air Temp.", "Barricade", the units, ... */
#define STAGE_TEMPS 0x00435140u  /* 0x08c39140: a stage's air temperature, 0x10 apart (FUN_08ab149c) */

static const char *info_label(int i)
{
    uint32_t p = gamedata_word(STAGE_LABELS + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : "";
}

static void frame_row(int left, int right, int x, int y, int w, int v, int h)
{
    Picture *l = ui_part(left), *r = ui_part(right);
    if (l) {
        picture_draw_rect(l, x, y, 0, 0, v, 10, h, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
        picture_draw_ex(l, x + 10, y, 0, w - 20, h, 10, v, 10, h, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    }
    if (r)
        picture_draw_rect(r, x + w - 10, y, 0, right == 0x2EA ? 0x36 : picture_width(r) - 10, v, 10, h,
                          BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

/* Mode 1 (the Map menu) puts a 0x1E-high top over it, part 0x2ED with both ends
 * from the one picture: "FIELD%02d" (the stage's list place, FUN_08aae854) and the stage's
 * name in white at (+4, +2) and (+4, +0x11), "RANDOM" and stage 0x19's name for a
 * random stage (FUN_08aa8f2c); the picture and the rows start at +0x21. */
#define STAGE_FIELD_FMT 0x0043485Cu /* 0x08c3885c "FIELD%02d" */
#define STAGE_RANDOM_STR 0x00434868u /* 0x08c38868 "RANDOM" */

static void draw_info_top(int x, int y, int w)
{
    Picture *t = ui_part(0x2ED);
    if (!t)
        return;
    int tw = picture_width(t);
    picture_draw_rect(t, x, y, 0, 0, 0, 10, 0x1E, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    picture_draw_ex(t, x + 10, y, 0, w - 20, 0x1E, 10, 0, 10, 0x1E, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_rect(t, x + w - 10, y, 0, tw - 10, 0, 10, 0x1E, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
}

static void draw_stage_info_with(int x, int y, int stage, bool mode1, int metres, int barricade)
{
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF404040, 0); /* FUN_08aa8b68 / FUN_08aa8bd0 */
    Picture *size_pic = ui_part(stage_part(STAGE_RANDOM));        /* the size comes from 0x19's */
    int pw = size_pic ? picture_width(size_pic) : 128, ph = size_pic ? picture_height(size_pic) : 72;
    int w = pw + ui_text_width(info_label(2), &st) + 0xE;
    int top = mode1 ? 0x1E : 9, py = mode1 ? 0x21 : 4;
    int rows = mode1 ? (ph - 3 + 3) / 4 : (ph - 0xB + 3) / 4;
    if (mode1) {
        draw_info_top(x, y, w);
        TextStyle white = text_style(0, 6, 12, 12, 0, 0, 0xFFFFFFFF, 0);
        char field[16];
        if (stage == STAGE_RANDOM)
            snprintf(field, sizeof field, "%s", gamedata_string(STAGE_RANDOM_STR));
        else
            snprintf(field, sizeof field, gamedata_string(STAGE_FIELD_FMT),
                     (int)gamedata_word(STAGE_ORDER + 4u * (uint32_t)stage, (uint32_t)stage));
        ui_text(field, &white, x + 4, y + 2, 1.0f);
        const char *name = s_stage(stage);
        ui_text(name ? name : "", &white, x + 4, y + 0x11, 1.0f);
    } else {
        frame_row(0x2E7, 0x2E8, x, y, w, 0, 9);
    }
    for (int i = 0; i < rows; i++)
        frame_row(0x2E9, 0x2EA, x, y + top + 4 * i, w, 0, 4);
    frame_row(0x2EB, 0x2EC, x, y + top + 4 * rows, w, 2, 10);
    ui_pic(ui_part(stage_part(stage)), x + 4, y + py, 1.0f, false);
    char size[16], temp[16];
    snprintf(size, sizeof size, "%d%s", metres, info_label(3));
    if (stage == STAGE_RANDOM)
        snprintf(temp, sizeof temp, "%s", info_label(8));
    else
        snprintf(temp, sizeof temp, "%d%s", (int)gamedata_word(STAGE_TEMPS + 0x10u * (uint32_t)stage, 0), info_label(4));
    const char *text[6] = {info_label(0), size, info_label(1), temp, info_label(2),
                           info_label(5 + SDL_clamp(barricade, 0, 2))};
    int lx = x + pw + 8, rx = x + w - 6, ty = y + py;
    for (int i = 0; i < 6; i++, ty += 12) {
        int tx = i & 1 ? rx - ui_text_width(text[i], &st) : lx;
        ui_text(text[i], &st, tx, ty, 1.0f);
    }
}

static void draw_stage_info(int x, int y, int stage, bool mode1)
{
    draw_stage_info_with(x, y, stage, mode1, savedata_test_map_size(), savedata_test_barricade());
}

void battle_menu_draw_stage_info(int x, int y, int stage, bool mode1, int metres, int barricade)
{
    draw_stage_info_with(x, y, stage, mode1, metres, barricade);
}

int battle_menu_stage_part(int stage)
{
    return stage_part(stage);
}

const char *battle_menu_stage_name(int stage)
{
    return s_stage(stage);
}

int battle_menu_stage_place(int stage)
{
    return (int)gamedata_word(STAGE_ORDER + 4u * (uint32_t)stage, (uint32_t)stage);
}

const char *battle_menu_test_string(int id)
{
    return s_test(id);
}

/* CBattleInfoWnd mode 0 (FUN_08830e0c, places from the tables at 0x08bcf514): the
 * Enemy and Friend cards (type 8) at (205, 12) and (205, 130), VS (part 0x3E) at
 * (324, 108), "Test time" (dark, 6 / 12 x 12) at (362, 108) and the time in part
 * 0x54's 10 x 12 digits, three places 9 apart from the text's end + 5 with the
 * leading zeros left out, then the unit, CUnitPicture 0xB of part 0x55, both in the
 * text style's colour (+0x80 is its colour word, 0xFF404040) (FUN_08831168);
 * the stage window (CStageInfoWnd) at (2, 146). */
#define UNIT_PICTURES 0x0043CC60u /* 0x08c40c60: u, v, w, h bytes per unit */
#define TEST_TIME_LABEL 0x00467038u /* PTR_s_Test_time_08c6b038 */

static const char *s_test_time_label(void)
{
    uint32_t p = gamedata_word(TEST_TIME_LABEL, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : "";
}

static void draw_test_info(void)
{
    team_card_draw_battle(TEAM_ENEMY, 205, 12);
    team_card_draw_battle(TEAM_FRIEND, 205, 130);
    ui_pic(ui_part(0x3E), 324, 108, 1.0f, false);
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF404040, 0);
    const char *label = s_test_time_label();
    int x = 362 + ui_text_width(label, &st) + 5, y = 108;
    ui_text(label, &st, 362, y, 1.0f);
    int t = savedata_test_time();
    Picture *digits = ui_part(0x54);
    bool started = false;
    for (int place = 2, p = 100; place >= 0; place--, p /= 10, x += 9) {
        int d = t / p % 10;
        if (started || d > 0 || place == 0) {
            if (digits)
                picture_draw_rect(digits, x, y + 1, 0, d * 10, 0, 10, 12, BLEND_ALPHA, 0xFF404040, 0, 0);
            started = true;
        }
    }
    uint32_t r = gamedata_word(UNIT_PICTURES + 4u * 0xBu, 0);
    Picture *unit = ui_part(0x55);
    if (unit && (r >> 16 & 0xFF))
        picture_draw_rect(unit, x, y, 0, (int)(r & 0xFF), (int)(r >> 8 & 0xFF), (int)(r >> 16 & 0xFF), (int)(r >> 24),
                          BLEND_ALPHA, 0xFF404040, 0, 0);
    draw_stage_info(2, 146, savedata_test_stage(), false);
}

static void draw_test_side(void)
{
    draw_test_info();
}

/* Select OKE to Test's card: CTeamDataWnd type 10 at (0xCD, 0xC) (FUN_08827c98),
 * drawn as type 8 with the side's frame and header; the formation window goes over
 * its grid. */
static void test_team_card(int team)
{
    team_card_draw_battle(team - BATTLE_TEAM(0), 0xCD, 0xC);
}

/* `enabled` (NULL: all) greys the rows that can't be chosen. */
static void draw_list_window(int x, int y, int w, int rows, int first, int count, int cursor,
                             void (*label)(int, char *, size_t), const char *title, bool (*enabled)(int))
{
    TextStyle grey = text_style(0, 6, 12, 12, 0, 4, 0xFF909090, 0);
    ui_frame(ui_part(PART_BF_SWND4), x, y, w, rows * 18 + 30, 8, 1.0f);
    if (title)
        ui_text(title, style_dark(), x + 10, y + 6, 1.0f);
    for (int r = 0; r < rows && first + r < count; r++) {
        int i = first + r, ry = y + 24 + r * 18;
        if (i == cursor)
            ui_frame(ui_part(PART_BF_CUR0), x + 4, ry - 3, w - 8, 18, 6, ui_pulse(SDL_GetTicks() / 1000.0f));
        char text[64];
        label(i, text, sizeof text);
        ui_text(text, !enabled || enabled(i) ? style_dark() : &grey, x + 12, ry, 1.0f);
    }
}

/* sd_arro1's 32 x 16 picture (a triangle pointing up in its top half) turned a
 * quarter to point left or right, into a 16 x 32 box at (x, y). The PSP turns a
 * sprite by giving its corners in another order; the port's sprites don't, so this
 * draws it as a textured strip. */
typedef struct TurnVertex {
    int16_t u, v, x, y, z;
} TurnVertex;

static void draw_turned(Picture *p, int x, int y, bool left)
{
    TurnVertex *v = sceGuGetMemory(4 * (int)sizeof *v);
    if (!p || !v)
        return;
    int16_t a = left ? 0 : 16, b = left ? 16 : 0;
    v[0] = (TurnVertex){0, a, (int16_t)x, (int16_t)y, 0};
    v[1] = (TurnVertex){0, b, (int16_t)(x + 16), (int16_t)y, 0};
    v[2] = (TurnVertex){32, a, (int16_t)x, (int16_t)(y + 32), 0};
    v[3] = (TurnVertex){32, b, (int16_t)(x + 16), (int16_t)(y + 32), 0};
    sceGuEnable(GU_TEXTURE_2D);
    sceGuColor(0xFFFFFFFF);
    picture_bind(p);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 4, NULL, v);
}

/* CStageSelectWnd's row (see update_stages): the listed stages' pictures from one
 * before the scroll place (cut by the screen's left edge) to one after the three
 * shown, each with a dark shadow 4 right and down (measured on PPSSPP, the shadow's
 * source isn't found); the cursor window's yellow arrows (part 0x56, FUN_08ab0be0)
 * at the cursor picture's left edge when there is an entry before it (+0x48) and at
 * its right edge when there is one after it (+0x4C); the name window across the
 * screen at y 164 with the cursor stage's name centred in white; the "Select
 * Randomly" key guide at (1, 0xCE). */
void battle_menu_draw_stage_arrows(int cx, int y, int pw, int ph, bool before, bool after)
{
    Picture *arrow = ui_part(0x56); /* sd_arro1, turned a quarter each way */
    if (!arrow)
        return;
    int ay = y + ph / 2 - 16;
    if (before)
        draw_turned(arrow, cx - 11, ay, true);
    if (after)
        draw_turned(arrow, cx + pw - 5, ay, false);
}

static void draw_stage_row(void)
{
    int list[STAGE_LIST], n = stage_list(list);
    if (n == 0)
        return;
    Picture *first = ui_part(stage_part(STAGE_RANDOM));
    int pw = first ? picture_width(first) : 128, ph = first ? picture_height(first) : 72;
    int x0 = (0x1D0 - 3 * pw) / 2, y = 0x50;
    for (int i = -1; i <= STAGE_SHOWN; i++) {
        int idx = g.stage_scroll + i, x = x0 + (pw + 8) * i;
        if (idx < 0 || idx >= n)
            continue;
        ui_fill(x + 4, y + 4, pw, ph, 0x5A000000);
        ui_pic(ui_part(stage_part(list[idx])), x, y, 1.0f, false);
    }
    int cx = x0 + (pw + 8) * (g.stage_cursor - g.stage_scroll);
    battle_menu_draw_stage_arrows(cx, y, pw, ph, g.stage_cursor > 0, g.stage_cursor < n - 1);
    Picture *bar = ui_part(PART_BF_MPWIND);
    if (bar)
        picture_draw_ex(bar, 0, 164, 0, 0x1E0, picture_height(bar), 0, 0, picture_width(bar), picture_height(bar),
                        BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    TextStyle white = text_style(0, 8, 16, 16, 0, 0, 0xFFFFFFFF, 0); /* measured on PPSSPP */
    const char *name = s_stage(list[SDL_min(g.stage_cursor, n - 1)]);
    if (name)
        ui_text(name, &white, 240 - ui_text_width(name, &white) / 2, 164 + (bar ? picture_height(bar) : 28) / 2 - 8,
                1.0f);
    TextStyle kst = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(s_test(54), ui_part(0xE0), &kst, 1, 0xCE, 1.0f);
}

static void opp_label(int i, char *out, size_t n)
{
    const char *s = arena_name(i);
    snprintf(out, n, "%3d  %s", i + 1, s ? s : "?");
}

static void draw_opponent_info(int x, int y)
{
    ui_frame(ui_part(PART_BF_SWND4), x, y, 170, 70, 8, 1.0f);
    ui_text(s_arena(15), style_dark(), x + 10, y + 6, 1.0f);
    const char *name = arena_name(g.opponent);
    char line[64];
    snprintf(line, sizeof line, "%s  %s", name ? name : "?", s_arena(22 + arena_word(g.opponent, 4, 1)));
    ui_text(line, style_dark(), x + 14, y + 24, 1.0f);
    if (g.arena_team >= 0) {
        team_label(g.arena_team, line, sizeof line);
        ui_text(line, style_dark(), x + 14, y + 44, 1.0f);
    } else {
        TextStyle small = text_style(0, 5, 10, 10, 0, 0, 0xFF303030, 0);
        ui_text(s_arena(48), &small, x + 10, y + 46, 1.0f);
    }
    draw_stage_panel(x + 20, y + 98, arena_word(g.opponent, 0, 75), s_arena(16));
}

/* ---- Battle (select): the Victory Points window and the record window ---- */

#define PART_SW0T0 0xCA        /* bf_sw0t0 .. bf_sw0b0: the VP window's stripes */
#define PART_BF_INF0 0xEC      /* a record row's frame */
#define PART_BF_MDL_INF0 0xED  /* the arena record's frame */
#define PART_MDL_GLD 0xEE      /* gold, silver, bronze medals */
#define RECORD_X 0x126         /* CBattleSelectMngr's record window (FUN_0888206c) */
#define RECORD_Y 0x22
#define VP_W 0xAA              /* CVictoryPointWnd (FUN_0885e254 / FUN_0885e25c) */
#define VP_H 0x1E
#define RECORD_BLUE 0xFFB2916Bu /* FUN_08822960's text colour */

/* The record window's two text styles (FUN_08822960). */
static TextStyle record_style(bool big)
{
    return big ? text_style(0, 8, 14, 14, -1, 2, RECORD_BLUE, 0) : text_style(0, 7, 13, 13, -1, 2, RECORD_BLUE, 0);
}

/* FUN_08822754: a count right-aligned on x in the bigger style. */
static void record_count(int value, int right, int y)
{
    char n[16];
    snprintf(n, sizeof n, "%d", value);
    TextStyle big = record_style(true);
    ui_text(n, &big, right - ui_text_width(n, &big), y, 1.0f);
}

/* A row with its frame: bf_inf0, the label at (+0x1F, +6), the count ending at +0xA0
 * (FUN_08821e6c, FUN_08822444, FUN_088225cc). */
static int record_row(int y, int label, int value)
{
    ui_pic(ui_part(PART_BF_INF0), RECORD_X, y, 1.0f, false);
    TextStyle small = record_style(false);
    ui_text(s_select(label), &small, RECORD_X + 0x1F, y + 6, 1.0f);
    record_count(value, RECORD_X + 0xA0, y + 5);
    return 0x1B;
}

/* The arena record (FUN_08821ff4): its frame and title, then a medal and its count for
 * each kind won, gold first, spread by how many kinds there are (FUN_08822178 ..
 * FUN_08822354, FUN_08822808: the count at (+0x1B, +0x10) from the medal). */
static int record_arena(int y)
{
    ui_pic(ui_part(PART_BF_MDL_INF0), RECORD_X, y, 1.0f, false);
    TextStyle small = record_style(false), big = record_style(true);
    ui_text(s_select(9), &small, RECORD_X + 0x1F, y + 3, 1.0f);
    int count[4], kinds = 0;
    for (int r = 1; r <= 3; r++)
        kinds += (count[r] = savedata_arena_result_count(r)) > 0;
    int x = RECORD_X + (kinds == 1 ? 0x4A : kinds == 2 ? 0x2B : 0x12), step = kinds == 2 ? 0x40 : 0x38;
    for (int r = 3; r >= 1 && kinds; r--) {
        if (count[r] <= 0)
            continue;
        ui_pic(ui_part(PART_MDL_GLD + 3 - r), x, y + 0x12, 1.0f, false);
        char n[16];
        snprintf(n, sizeof n, "%d", count[r]);
        ui_text(n, &big, x + 0x1B, y + 0x12 + 0x10, 1.0f);
        x += step;
    }
    return 0x3A;
}

static void draw_select_records(void)
{
    /* CVictoryPointWnd (FUN_0885e0c4, FUN_0885e1d8, draw FUN_0885e358): the stripe
     * window at (0x1E0 - 0xAA, 2), "Victory Points" (CBattleModeMngr string 0x28) at
     * (+10, +9), the points in 5 number cells with the P unit at (+0x60, +9). */
    int vx = 0x1E0 - VP_W, vy = 2;
    ui_five_piece(PART_SW0T0, vx, vy, VP_W, VP_H);
    TextStyle vp = text_style(0, 6, 12, 12, 0, 4, ui_game_color(8, 0xFF), 0);
    ui_text(s_mode(0x28), &vp, vx + 10, vy + 9, 1.0f);
    NumericStyle num = numeric_style(5, 0);
    numeric_draw(&num, (float)savedata_money(), 0, NUM_UNIT_P, vx + 0x60, vy + 9, 1.0f);
    /* The record window (FUN_08821a50): Battle Mode shows Test Programs Run, the arena
     * record and Number of Battles; Story Mode shows the rows of the hub's items that
     * are on its menu (Test Program, Battle Arena, Mission: Completed Missions). */
    int y = RECORD_Y;
    if (!g.story) {
        y += record_row(y, 8, savedata_record_word(REC_TEST_RUNS));
        y += record_arena(y);
        record_row(y, 7, savedata_record_word(REC_BATTLES));
        return;
    }
    if (battle_menu_select_state(0) >= 0)
        y += record_row(y, 8, savedata_record_word(REC_TEST_RUNS));
    if (battle_menu_select_state(2) >= 0)
        y += record_arena(y);
    if (battle_menu_select_state(1) >= 0)
        record_row(y, 10, savedata_record_word(REC_MISSIONS_DONE));
}

static void draw_screen(ScreenId s, bool is_top)
{
    switch (s) {
    case SCR_MODE: {
        /* The picture of the item under the cursor, bf_ttl(id + 1)_pic (FUN_08a609e8),
         * at (0x1D6 - its 0x120 width, 10) (FUN_08a604e8 from FUN_08838aa0 and
         * FUN_08894c60). Its rise from 1/10 lower over 0.25 s isn't ported. */
        int id = g.mode.item[g.mode.cursor].id;
        if (is_top)
            ui_pic(ui_part(PART_BF_TTL1_PIC + id), 0x1D6 - 0x120, 10, 1.0f, false);
        ui_menu_draw(&g.mode);
        break;
    }
    case SCR_SELECT:
        if (is_top)
            draw_select_records();
        ui_menu_draw(&g.select);
        break;
    case SCR_TEST:
        ui_menu_draw(&g.test);
        draw_test_side();
        break;
    case SCR_TEST_SIDE:
        ui_popup_draw(&g.side_popup);
        break;
    case SCR_TEST_TEAM:
        team_members_draw(test_team_card);
        break;
    case SCR_FIELD:
        ui_menu_draw(&g.field);
        draw_stage_info(210, 80, savedata_test_stage(), true); /* CBattleInfoWnd mode 1 */
        break;
    case SCR_FIELD_POPUP:
        ui_popup_draw(&g.field_popup);
        break;
    case SCR_STAGES:
        draw_stage_row();
        break;
    case SCR_ARENA:
        ui_menu_draw(&g.arena);
        draw_opponent_info(300, 30);
        break;
    case SCR_OPPONENTS:
        draw_list_window(130, 30, 170, OPP_ROWS, g.opp_scroll, ARENA_COUNT, g.opponent, opp_label, s_arena(3), NULL);
        break;
    case SCR_ASK:
        ui_ask_draw(&g.ask);
        break;
    case SCR_SYSTEM:
        ui_menu_draw(&g.sys);
        break;
    case SCR_SOUND:
        draw_sound();
        break;
    case SCR_LOAD_KIND:
        ui_popup_draw(&g.load_popup);
        break;
    case SCR_TEAMS:
        draw_list_window(130, 30, 170, TEAM_ROWS, g.team_scroll, SAVE_TEAMS, g.team_cursor, team_label, s_arena(4), NULL);
        break;
    case SCR_SCENE:
        scene_draw();
        break;
    case SCR_TEAMFORM:
    case SCR_OKECONFIG:
    case SCR_SHOP:
    case SCR_MATCHMAKE:
    case SCR_LESSON:
        break; /* drawn on their own */
    }
}

void battle_menu_draw(void)
{
    if (g.overlay) {
        g.overlay = false; /* the screen under it, then the script */
        battle_menu_draw();
        g.overlay = true;
        scene_draw();
        return;
    }
    if (top() == SCR_TEAMFORM) {
        team_menu_draw();
        return;
    }
    if (top() == SCR_OKECONFIG) {
        oke_menu_draw();
        return;
    }
    if (top() == SCR_SHOP) {
        shop_menu_draw();
        return;
    }
    if (top() == SCR_MATCHMAKE) {
        matchmake_draw();
        return;
    }
    if (top() == SCR_LESSON) {
        lesson_screen_draw();
        return;
    }
    sceGuEnable(GU_BLEND);
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    else
        ui_fill(0, 0, 480, 272, 0xFF404040);
    /* Only the latest titled screen and what's pushed on it are drawn. */
    int from = 0;
    for (int i = 0; i < g.depth; i++)
        if (g.stack[i] == SCR_MODE || g.stack[i] == SCR_SELECT || g.stack[i] == SCR_TEST ||
            g.stack[i] == SCR_ARENA || g.stack[i] == SCR_SYSTEM || g.stack[i] == SCR_TEST_TEAM ||
            g.stack[i] == SCR_FIELD || g.stack[i] == SCR_STAGES)
            from = i;
    for (int i = from; i < g.depth; i++)
        draw_screen(g.stack[i], i == g.depth - 1);
    if (top() != SCR_SCENE) {
        MenuTitle titles[MENU_TITLE_MAX];
        menu_title_draw(titles, battle_menu_titles(titles, MENU_TITLE_MAX));
    }
    if (g.naming)
        osk_draw(); /* over everything, as the system keyboard is */
    else if (g.picking)
        save_files_draw(&g.files);
    else if (top() != SCR_SCENE) /* the scene draws its own guide */
        ui_help_draw(help_text());
    sceGuEnable(GU_TEXTURE_2D);
}
