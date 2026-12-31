/* See battle_menu.h and docs/screens.md. Hand-written from the functions named
 * there; sound calls, the save data, the 3D scenes behind the menus, network play and
 * the screens not listed are left out and logged. */
#include "battle_menu.h"
#include "battle_pause.h"
#include "battle_result.h"
#include "battle_sim.h"
#include "bgm_custom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "damage_wnd.h"
#include "key_guide.h"
#include "lesson.h"
#include "lesson_guide.h"
#include "mouse.h"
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
#include "match_progress.h"
#include "num_wnd.h"
#include "netplay_battle.h"
#include "netplay_lobby.h"
#include "shop_menu.h"
#include "team_menu.h"
#include "team_card.h"
#include "oke_card.h"
#include "team_members.h"
#include "team_rules.h"
#include "ui.h"
#include "fileio.h"
#include "heap.h"
#include "picture.h"
#include "voice.h"
#include "replay_files.h"
#include "replay_movie.h"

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
#define ARENA_HELP 0x0044DA80u  /* 0x08c51a80: an opponent's help text (FUN_08808048) */
#define ARENA_TITLE_S 0x00465318u /* 0x08c69318: "BATTLE ARENA S%02d", then "...B%02d" */
#define ARENA_INFO_STR 0x00465320u /* 0x08c69320: "Match Time", "%s seconds", "Victory Points", "%sp" */
#define MISSION_STR 0x00466C28u /* 0x08c6ac28: CBattleMissionString (FUN_0881e958), 0x32 */

/* Story Mode (docs/story.md, "The briefing hub" and "Battles"). */
#define STORY_ITEMS 0x003FA330u     /* 0x08bfe330: CBriefingMngr's item ids, 6 words */
#define MISSION_RECORDS 0x00467110u /* 0x08c6b110: CBattleMissionDataBase, 49 records */
#define MISSION_NAMES 0x00467040u   /* 0x08c6b040: "Battle Mission 1".. */
#define MISSION_STRIDE 0x3D0u
#define MISSION_TITLE 0x0047E630u   /* 0x08c82630: -> "MISSION%02d" (CMissionInfoWnd FUN_089626dc) */
#define MISSION_ITEMS 0x003FA438u   /* 0x08bfe438: the mission screen's two item ids */
#define MISSION_LIMIT (0x35 + 0xD)  /* their menu words: group 5 (0x35 on, FUN_0895e6e4) items 0xD, 0xE (FUN_0893aff0) */
#define WEAPON_NAMES 0x0047744Cu    /* 0x08c7b44c: CEquipmentName weapons (FUN_088d8c0c), 0x3C */
#define CPU_NAMES 0x004775C8u       /* 0x08c7b5c8: CPUs (FUN_088d8d7c), 8 */
#define CHIP_NAMES 0x00481100u      /* 0x08c85100: PGCHIP::GetCommandName (FUN_089fd570), 1-0x35 */
#define SETUP_NAMES 0x004810A4u     /* 0x08c850a4: "Auto", "Manual" (FUN_089f367c) */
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

static const char *arena_help(int i)
{
    return table_string(ARENA_HELP, i, ARENA_COUNT);
}

/* CBattleMissionString (FUN_0881e958): the info window's labels and values. */
static const char *s_mission(int id) { return table_string(MISSION_STR, id, 0x32); }

/* CBattleSettingInfo as FUN_08807dbc fills it from an opponent's record: the enemy
 * OKEs' kinds (+8 + 4 n, 0-0x24, -> +0x410), the map size (+0x110, a float the setter
 * FUN_0887e2b8 takes only in 180-540 m, so the arena's 0 keeps CBattleParam's 540),
 * the time (+0x114), the victory condition (+0x11C, 0-6), the barricade (+0x120) and
 * the Victory Points (+0x3B8, -> +0x41C). */
static int arena_kind(int i, int n) { return arena_word(i, 8u + 4u * (uint32_t)n, (uint32_t)-1); }
static int arena_condition(int i) { return SDL_clamp(arena_word(i, 0x11C, 4), 0, 6); }
static int arena_barricade(int i) { return SDL_clamp(arena_word(i, 0x120, 1), 0, 2); }
static int arena_points(int i) { return arena_word(i, 0x3B8, 0); }

static int arena_map_size(int i)
{
    float f = arena_float(i, 0x110);
    return f >= 180.0f && f <= 540.0f ? (int)f : 540;
}

static int arena_time(int i)
{
    float t = arena_float(i, 0x114);
    return t >= 30.0f && t <= 300.0f ? (int)t : 30;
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
    /* a saved card or (Network Play) a room's OKE by number; else a pack record */
    o->card = card < PLAYER_CARDS || (card >= NET_CARD(0, 0) && card < NET_CARD_END) ? card : -1;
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
    SCR_TEST_DAMAGE, /* Damage Settings: CDamageSettingWnd (CBattleTestMngr +0xA0, mode 0xF) */
    SCR_TEST_COND,  /* Conditions: the popup (CBattleTestMngr +0xA4, mode 0x10) */
    SCR_FIELD,      /* the field menu: Select Map, Map Size, Barricade */
    SCR_FIELD_POPUP, /* Map Size / Barricade's popup (CBattleTestMngr +0x90 / +0x94) */
    SCR_OFF_MAP,    /* the seconds off the map, over Barricade's popup (+0x98, mode 0xD) */
    SCR_TEST_TIME,  /* Test Time's number (+0x9C, mode 0xE) */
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
    SCR_MUSIC,      /* Customize Music (mode 6, CBgmCustomWnd, bgm_custom.c) */
    SCR_LOAD_KIND,  /* Load Game: Story Data or Battle Data (the port's, see update_system) */
    SCR_REPLAY,     /* Replay's popup (mode 0x13, FUN_08ab7734) */
    SCR_MISSION,    /* Battle > Mission: CBattleMissionMngr's screen */
} ScreenId;

enum { TEAM_ENEMY, TEAM_FRIEND };
enum { ASK_TEST, ASK_ARENA, ASK_TITLE, ASK_MISSION };

/* Network Play (netplay_battle.h): what the host's Battle screen shows, sent to the
 * clients whenever it changes. The game's synchroniser sends the screen's mode with a
 * 0x104-byte block (FUN_089d5290); the port's block is its own: the screen stack, the
 * cursors, the Test Program's settings and teams and the help line. */
enum { NET_ASK_NONE = 0, NET_ASK_END = 1, NET_ASK_PORT = 2, NET_ASK_START = 3 };

#define NET_HELP_MAX 160

typedef struct NetUi {
    uint8_t version;    /* NET_UI_VERSION */
    int8_t select_id;   /* the Battle menu item under the host's cursor (its id) */
    uint8_t ask;        /* NET_ASK_*: the host's own question or notice over the screens */
    int8_t ask_cursor;  /* its button (0 yes, 1 no) */
    int8_t port_item;   /* NET_ASK_PORT: the item chosen */
    /* the Test Program (PR 6b) */
    uint8_t depth, stack[8];
    int8_t test_cursor, field_cursor, team_side, side_cursor;
    int8_t cond_cursor, field_popup_id, field_popup_cursor, damage_row;
    uint8_t damage_on[4];
    int8_t stage_cursor, stage_scroll, screen_ask_cursor, ask_kind;
    uint32_t stages;    /* the stages the host's save has (bit per stage) */
    int8_t stage, barricade, off_map, condition;
    uint8_t damage_keep; /* the damage switches kept (bit per row) */
    int16_t map_size, time;
    int16_t number;     /* the number window's, while SCR_OFF_MAP / SCR_TEST_TIME is on top */
    int8_t member[2][3], spot[2][3];
    TeamMembersSync tm;
    char help[NET_HELP_MAX];
    char notice[NET_HELP_MAX];  /* Register Member's error dialog */
    /* the Battle Arena (6c) */
    int8_t arena_cursor, opponent, opp_first, opp_top, opp_row;
    int8_t arena_team, team_cursor, team_scroll; /* arena_team: a team card, -1 none */
} NetUi;
#define NET_UI_VERSION 5
_Static_assert(sizeof(NetUi) <= NETBATTLE_UI_MAX, "NetUi must fit the UI message");
enum { LAUNCH_NONE, LAUNCH_TEST, LAUNCH_ARENA, LAUNCH_MISSION, LAUNCH_MATCH };
#define NET_ARENA_TEAMS 2
static void arena_pics_close(void);
static void arena_pics_update(float dt);
static int net_arena_teams(int out[NET_ARENA_TEAMS]);

static struct {
    ScreenId stack[8];
    int depth;
    UiMenu mode, select, test, field, arena, sys;
    int team_side;          /* Select OKE to Test: 0 Enemy, 1 Friend */
    UiPopup side_popup;
    DamageWnd damage;       /* Damage Settings */
    UiPopup cond_popup;     /* Conditions */
    UiPopup field_popup;    /* Map Size or Barricade, whichever is open */
    int field_popup_id;     /* 1 Map Size, 2 Barricade */
    int off_map_start;      /* what choosing Off sets the seconds off the map to */
    NumWnd number;          /* the off-map seconds or Test Time, whichever is open */
    /* The teams and the settings are the save's (savedata_test_*, BATTLE_TEAM). */
    int stage_cursor, stage_scroll;
    int opponent;           /* the chosen opponent (FUN_088852cc), 0-99 */
    int opp_ids[ARENA_COUNT], opp_count; /* CBattleArenaSelectWnd's list (FUN_0880ed88) */
    int opp_row, opp_top;   /* its cursor row (+0x8C) and first row (+0x90) */
    UiBreath opp_breath;    /* the cursor bar's +0x114 (CBattleArenaSelectWnd +0x298) */
    /* The opponent's pictures (CBattleArenaMngr +0x64, see arena_pics_update). */
    int pic_set, pic_for;
    Picture *pic[3];
    int pic_count, pic_cur, pic_prev;
    float pic_time, pic_fade;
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
    UiPopup replay_popup;
    bool replay_files;      /* Load Replay Data is open (mode 0x12, CReplayFileWnd +0x84) */
    int movie_quality;      /* the Replay popup's Convert row (MOVIE_LOW..), -1 Play Replay */
    bool replay_loaded;     /* ... and read a replay: battle_menu_update returns 3 once */
    SaveFiles files;
    char save_msg[64];
    const char *message;    /* an error in the help window, until the next move */
    char value[4][24];
    BattleSetup setup;
    bool back_to_title;
    /* Network Play (netplay_battle.c): the Battle screen after a room. */
    bool net, net_host;
    NetUi net_ui;           /* host: what was sent; client: what it shows */
    UiAsk net_ask;          /* the question or notice over the screens */
    bool net_notice;        /* a session notice is open (each PC's own, net_ask) */
    bool net_notice_ends;   /* ... and Network Play is over when it closes */
    char net_text[160];
    bool net_over;          /* back to the title */
    bool net_starting;      /* a network battle is being handed to battle.c */
    /* Story Mode: the hub (CBriefingMngr) instead of the Battle Mode top menu. */
    bool story;
    bool story_advance;     /* the step is done: back to CTutorialFlow */
    bool teams_for_mission; /* SCR_TEAMS chooses the mission's team */
    bool scene_then_save;   /* after the scene: the System Menu */
    int mission_rec;        /* the mission record of the battle built, -1 none */
    int soft_card;          /* Start Test Program's OKE in progress (port option), -1 none */
    int launched;           /* LAUNCH_*: the flow that built the battle, for its record */
    int match_team;         /* Matchmaking: the home team (battle side 0), a team card */
    int okes_left;          /* yours still standing at the battle's end (FUN_0889df04) */
    UiAsk reward;           /* the points dialog after a won battle, then music and script */
    char reward_text[256];
    bool after_field;       /* a second loss: the script hidden on Mission instead */
    char after_file[0x41], after_id[0x41]; /* its _succeed / _fail script, to play */
    bool overlay;           /* a hidden script plays over a screen drawn on its own */
    /* The mission screen (CBattleMissionMngr, see open_mission). */
    UiMenu mission;         /* its menu (+0x4C): Select Team, Start Mission */
    int mis_rec;            /* the record its windows show, -1 none */
    int mis_kind[3], mis_kcount[3], mis_kinds; /* CMissionInfoWnd: the enemy kinds */
    struct {
        int label;          /* CBattleMissionString id of the group's label */
        int n;              /* its rows */
        const char *val[9];
    } mis_rule[5];          /* CMissionRegulationWnd: OKEs, weapons, CPUs, chips, setup */
    int mis_rule_rows;
    /* The mission's rule check (FUN_0881bb74 -> CTeamDataWnd FUN_08a41874 against the
     * CRegulationDataBase FUN_08886d0c builds) and Start Mission's state
     * (FUN_0881c25c): its help id, greyed, and the card's breach text (+0x118). */
    uint8_t mis_reg[REG_SIZE];
    TeamBreach mis_breach;
    int mis_start_help;
    bool mis_start_off;
    char mis_breach_text[0x200];
    int mis_pic_cur, mis_pic_prev, mis_pic_n; /* the stage pictures (+0x5C) */
    float mis_pic_time, mis_pic_fade;
    /* The top menu's item picture (+0x3C, FUN_08a60530 / FUN_08a605f8 / FUN_08a6070c):
     * which item it shows, how long since it started rising, and whether the menu
     * was on top last step (it starts again each time the menu comes back on top). */
    int mode_pic_id;
    float mode_pic_t;
    bool mode_pic_on_top;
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
    case SCR_MISSION: return &g.mission;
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
    UiMenu old = g.mode;
    ui_menu_init_root(&g.mode, -8, 0x18 * 2); /* as Battle Mode's (FUN_08894664) */
    for (int i = 0; i < 6; i++) {
        int id = (int)gamedata_word(STORY_ITEMS + 4u * (uint32_t)i, (uint32_t)i);
        int state = savedata_menu_limit(i);
        if (state == 0)
            continue;
        ui_menu_add(&g.mode, s_mode(id + 4), id, id + 10, PART_BF_SCMB1 + id, PART_BF_SCML1 + id);
        g.mode.item[g.mode.count - 1].is_new = state == 2;
        g.mode.item[g.mode.count - 1].guide = i + 1; /* FUN_0893a9fc: FUN_0893c16c(0, i) */
    }
    g.mode.cursor = 0;
    for (int i = 0; i < g.mode.count; i++)
        if (g.mode.item[i].id == 3)
            g.mode.cursor = i; /* Battle */
    ui_menu_keep(&g.mode, &old);
}

/* Back on the hub or the Battle Mode menu. A lesson can add an item on any screen
 * (lesson 27 adds the Shop from the Battle Arena), so Story Mode's is built again. */
static void open_mode_menu(void)
{
    if (g.story)
        build_story_menu();
    ui_menu_open(&g.mode);
}

/* CBattleSelectMngr::setupTopMenu (FUN_088838f8): items 0-3 (Test Program, Mission,
 * Battle Arena, Matchmaking; ids at 0x08bfe404), text id + 3, help FUN_088832a0. An
 * item is listed when its menu word (FUN_0895e6e4: 0x35 + item) is 1, or 2 with the
 * "new" mark (FUN_0893adf0, FUN_08ad79a8); Story Mode (play mode 1) leaves out
 * Matchmaking, Battle Mode Mission. Mission is greyed, with help 0x15, while the
 * mission word is below 0 (FUN_08882d20). */
#define SELECT_LIMIT 0x35
#define TEST_LIMIT (SELECT_LIMIT + 4)   /* FUN_0893ae98 */
#define FIELD_LIMIT (SELECT_LIMIT + 10) /* FUN_0893af44 */
#define ARENA_LIMIT (SELECT_LIMIT + 15) /* FUN_0893b09c */

static void build_select_menu(void)
{
    UiMenu old = g.select;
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
        it->guide = SELECT_LIMIT + id + 1; /* FUN_0893adf0: FUN_0893c16c(5, id) */
        if (id == 1 && (savedata_story_battle() < 0 || savedata_story_battle() >= MISSION_COUNT)) {
            it->disabled = true;
            it->help = 0x15;
        }
    }
    if (g.select.count == 0) /* the game reports "not exist enable top menu" */
        SDL_Log("[battle-menu] Battle: no item's menu word is on");
    ui_menu_keep(&g.select, &old);
}

/* Battle's menu again after one of its screens: a lesson's script hidden on it plays
 * then too (FUN_0888252c; lesson 8 hides one while the Test Program is open). */
static void back_to_select(void)
{
    if (g.story)
        build_select_menu();
    ui_menu_open(&g.select);
    battle_menu_field(0x32, 0);
}

/* The hub's Battle item and Battle Mode's (eTOP_MENU_TYPE 2): CBattleSelectFlow is
 * created anew each time, so setupTopMenu (FUN_088838f8) and the Mission check
 * (FUN_08882d20, the mission word FUN_0889d708) see the save as it is now. The menu
 * was built once with the hub, so a mission set on another screen (lessons 4 and 5
 * set it from OKE Configuration: tutorial04d, tutorial05c) left Mission greyed. */
void battle_menu_open_select(void)
{
    build_select_menu();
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

/* In Network Play every PC must list the same items, whatever its own save has open. */
static bool menu_listed(int word) { return g.net || savedata_menu_on(word); }

/* An item of Battle's menus: its menu word's guide arrow and "new" mark. */
static void limit_marks(UiMenuItem *it, int word)
{
    if (!it)
        return;
    it->guide = word + 1;
    it->is_new = !g.net && savedata_menu_limit(word) == 2;
}

/* The chosen item isn't new any more (FUN_0893bc54, FUN_0893bdcc). */
static void limit_seen(UiMenu *m, int word)
{
    if (g.net)
        return;
    savedata_menu_seen(word);
    m->item[m->cursor].is_new = false;
}

/* CBattleTestMngr::setupTopMenu (FUN_08828db8): Select OKE to Test, Map, Test Time,
 * Damage Settings, Conditions, Start Test; text id + 3, help id + 0x39. The menu words
 * (FUN_0893ae98) leave out Damage Settings and Conditions in Story Mode. */
static void build_test_menu(void)
{
    UiMenu old = g.test;
    top_menu(&g.test, 0);
    for (int id = 0; id < 6; id++) {
        if (!menu_listed(TEST_LIMIT + id))
            continue;
        UiMenuItem *it = ui_menu_add(&g.test, s_test(id + 3), id, id + 0x39, PART_BF_MENB4, PART_BF_MENL4);
        limit_marks(it, TEST_LIMIT + id);
    }
    ui_menu_keep(&g.test, &old);
    ui_popup_init(&g.side_popup, 0x8C, UI_TITLE_H + 2, 0x50);
    ui_popup_add(&g.side_popup, s_test(9), 0x3F);
    ui_popup_add(&g.side_popup, s_test(10), 0x40);
}

/* setupFieldMenu (FUN_088291cc): Select Map, Map Size, Barricade; help 0x44-0x46. */
static void build_field_menu(void)
{
    UiMenu old = g.field;
    top_menu(&g.field, 0);
    for (int i = 0; i < 3; i++) {
        if (!menu_listed(FIELD_LIMIT + i))
            continue;
        UiMenuItem *it = ui_menu_add(&g.field, s_test(11 + i), i, 0x44 + i, PART_BF_MENB4, PART_BF_MENL4);
        limit_marks(it, FIELD_LIMIT + i);
    }
    ui_menu_keep(&g.field, &old);
}

/* CBattleArenaMngr::setupTopMenu (FUN_0880d424): Select Opponent, Select Team, Start
 * Battle Arena; help 0x2D-0x2F. Story Mode has no Select Team before lesson 42
 * (FUN_0893b09c). */
static void build_arena_menu(void)
{
    UiMenu old = g.arena;
    top_menu(&g.arena, 0);
    for (int i = 0; i < 3; i++) {
        if (!menu_listed(ARENA_LIMIT + i))
            continue;
        UiMenuItem *it = ui_menu_add(&g.arena, s_arena(3 + i), i, 0x2D + i, PART_BF_MENB4, PART_BF_MENL4);
        limit_marks(it, ARENA_LIMIT + i);
    }
    ui_menu_keep(&g.arena, &old);
}

#define ARENA_LEVELS 0x003C51B8u /* 0x08bc91b8: each Story Mode opponent's level (FUN_08808060) */

/* FUN_0880ed88: Story Mode lists those of the first 50 opponents (S01-S50) that the
 * lessons have opened (lesson_arena_level), Battle Mode the other 50 (B01-B50). */
static void build_opponents(void)
{
    g.opp_count = 0;
    int level = g.story ? lesson_arena_level() : 0;
    for (int i = g.story ? 0 : 50; i < (g.story ? 50 : ARENA_COUNT); i++)
        if (!g.story || (int)gamedata_word(ARENA_LEVELS + 4u * (uint32_t)i, 0) <= level)
            g.opp_ids[g.opp_count++] = i;
}

static bool mission_oke_is_lesson(void);

/* FUN_088846f0 / FUN_0889ce9c: the team exists and has members, all on cards in use. */
static bool team_can_fight(int team)
{
    if (team < 0 || team >= savedata_teams_shown() || savedata_team_status(team) != 1)
        return false;
    for (int m = 0; m < TEAM_MEMBERS; m++) {
        int card = savedata_team_member(team, m);
        if (card >= 0 && !savedata_card_used(card))
            return false;
    }
    return savedata_team_count(team) > 0;
}

/* FUN_0880c0d8: Start Battle Arena is greyed, with help 0x30 (0x31 in the early
 * lessons), while the team can't be fielded (FUN_088846f0). Not done: the game also
 * greys it, with help 0x2F, for a team that breaks the opponent's rules (FUN_088911ac). */
static void arena_check(void)
{
    if (g.net)
        return; /* Network Play answers on the button (update_arena) */
    bool off = !team_can_fight(g.arena_team);
    for (int i = 0; i < g.arena.count; i++)
        if (g.arena.item[i].id == 2) {
            g.arena.item[i].disabled = off;
            g.arena.item[i].help = !off ? 0x2F : mission_oke_is_lesson() ? 0x31 : 0x30;
        }
}

/* CBattleArenaMngr (FUN_0880cdf0): the menu and the opponents as the save has them now,
 * and the team of the last visit or else the first (FUN_0880a51c). */
static void open_arena(void)
{
    build_arena_menu();
    if (!g.net) {
        build_opponents();
        if (g.arena_team < 0 || g.arena_team >= savedata_teams_shown())
            g.arena_team = 0;
    }
    arena_check();
    push(SCR_ARENA);
    ui_menu_open(&g.arena);
    battle_menu_field(0x35, 0);
}

/* The test teams' members (the save's battle teams, BATTLE_TEAM): card or -1. */
static int test_member(int side, int m)
{
    return m < TEAM_MEMBERS ? savedata_team_member(BATTLE_TEAM(side), m) : -1;
}

bool battle_menu_test_has_card(int card)
{
    /* FUN_08a80fd0: the card is one of the two test teams' members */
    for (int side = 0; side < 2; side++)
        for (int m = 0; m < TEAM_MEMBERS; m++)
            if (card >= 0 && test_member(side ? TEAM_FRIEND : TEAM_ENEMY, m) == card)
                return true;
    return false;
}

/* The port's option (docs/mod-features/test-program-oke-in-progress.md): Software
 * Setup's Start Test Program always puts the OKE in progress on the Friend team. */
bool g_test_oke_in_progress = true;

/* The card is one of the Friend test team's members. */
static bool friend_has_card(int card)
{
    for (int m = 0; m < TEAM_MEMBERS; m++)
        if (card >= 0 && test_member(TEAM_FRIEND, m) == card)
            return true;
    return false;
}

bool battle_menu_test_uses_card(int card)
{
    return (g_test_oke_in_progress && card >= 0) || battle_menu_test_has_card(card);
}

const char *battle_menu_test_missing(int card)
{
    if (test_member(TEAM_ENEMY, 0) < 0)
        return s_test(84);
    if (test_member(TEAM_FRIEND, 0) < 0 && !(g_test_oke_in_progress && card >= 0))
        return s_test(85);
    return NULL;
}

void battle_menu_test_from_soft(int card)
{
    g.soft_card = g_test_oke_in_progress ? card : -1;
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
static void build_mission_menu(void);
static void mission_check(void);
static bool stage_ok(int stage);
static int stage_index(int stage);

/* CBattleTestMngr::normalizeDataBase (FUN_08824084): both battle teams are marked in
 * use and trimmed to the default rules (FUN_08890f04, team_rules.c); a stage that
 * can't be chosen becomes stage 2. The port first repairs what older port saves left
 * blank. */
static void normalize_test(void)
{
    savedata_test_repair();
    for (int side = 0; side < 2; side++)
        team_rules_repair(BATTLE_TEAM(side), NULL);
    if (!savedata_stage_available(savedata_test_stage()))
        savedata_set_test_stage(2);
}

static void menu_start(bool story, bool net)
{
    memset(&g, 0, sizeof g);
    g.story = story;
    g.mission_rec = -1;
    g.soft_card = -1;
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
    build_opponents(); /* FUN_0880cdf0 starts on the first of them */
    g.opponent = story ? 0 : 50;
    g.pic_set = g.pic_for = -1;
    refresh_values();
    g.stack[0] = SCR_MODE;
    g.depth = 1;
    ui_menu_open(&g.mode);
    if (!story) {
        SDL_Log("[battle-menu] Battle Mode top menu (CBattleModeMngr)");
        return;
    }
    SDL_Log("[battle-menu] the briefing hub (CBriefingMngr), %d items", g.mode.count);
    if (!net)
        play_field(FIELD_HUB); /* a lesson's first script, hidden on the hub */
}

void battle_menu_start(void) { menu_start(false, false); }
void battle_menu_start_story(void) { menu_start(true, false); }

/* ---- Network Play: the Battle screen after a room ----
 *
 * CNetPlayGameFlow mode 2 (FUN_0897d308) sets Story or Battle play mode from the
 * player's save (FUN_08981324) and pushes CBattleSelectFlow: the Battle menu alone,
 * every PC with its own save's items. The host drives it; a client's buttons read as
 * released (pad_set_released, the NetPlayChildController) and its menu follows the
 * host's (the UI synchroniser, FUN_089d5174 / FUN_089d497c). Leaving it ends Network
 * Play and goes back to the title (CNetPlayFlow modes 9 -> 10 -> 0xB). */
static int update_stack(float dt);
static const char *help_text(void);
static void open_side_popup(void);
static void open_damage(void);
static void open_cond_popup(void);
static void open_field_popup(int id);
static void open_off_map(void);
static void open_test_time(void);
static void open_ask(bool arena);
static const TeamMembersText *test_members_text(void);

/* The room player who brought a card (the game's user records, FUN_089815fc): the
 * room's OKEs are their players'; anything else on the host is the host's own
 * (FUN_08981494, the host is room slot 0). */
static int net_card_owner(int card)
{
    if (card >= NET_CARD(0, 0) && card < NET_CARD_END)
        return savedata_net_card_owner(card);
    return card >= 0 ? 0 : -1;
}

/* Select OKE to Test's cards in Network Play. The game lists the host's 32 cards, the
 * six network cards (marked bf_neticon, COkeCardNumber +0x118) and the simulation
 * OKEs (COkeCardSelectMngr FUN_089e9618 with the network flag). How the host's own
 * cards would reach the other PCs isn't traced, so the port lists only what every PC
 * has: the room's OKEs and the simulation OKEs. */
static int net_test_cards(int *out, int max)
{
    int n = 0;
    for (int card = NET_CARD(0, 0); card < NET_CARD_END && n < max; card++)
        if (savedata_net_card_owner(card) >= 0)
            out[n++] = card;
    for (int k = 0; k < SIM_CARDS && n < max; k++)
        if (team_rules_card_status(SIM_CARD_FIRST + k) != 0)
            out[n++] = SIM_CARD_FIRST + k;
    return n;
}

void battle_menu_start_net(bool story)
{
    menu_start(story, true);
    g.net = true;
    g.net_host = netplay_battle_host();
    memset(&g.net_ui, 0, sizeof g.net_ui);
    g.net_ui.version = NET_UI_VERSION;
    g.net_ui.select_id = -1;
    g.net_ui.port_item = -1;
    g.stack[0] = SCR_SELECT;
    g.depth = 1;
    ui_menu_open(&g.select);
    /* The Test Program works on the room's OKEs: the save's battle teams and settings
     * are kept aside and come back when Network Play ends (net_finish). */
    savedata_test_keep(false);
    for (int side = 0; side < 2; side++)
        for (int m = 0; m < TEAM_MEMBERS; m++)
            savedata_team_set_member(BATTLE_TEAM(side), m, -1, -1);
    int cards[NET_TEAMS * TEAM_MEMBERS + SIM_CARDS];
    int n = net_test_cards(cards, (int)SDL_arraysize(cards));
    team_members_set_net(cards, n, net_card_owner);
    team_rules_set_owner(net_card_owner);
    oke_card_set_net(true);
    matchmake_net_begin(g.net_host); /* the save's match cards are kept aside too */
    if (g.net_host)
        for (int st = 0; st < STAGE_LIST - 1; st++)
            if (savedata_stage_available(st))
                g.net_ui.stages |= 1u << st;
    pad_set_released(!g.net_host);
    SDL_Log("[battle-menu] Network Play: the Battle screen (CBattleSelectFlow), %s, %s save, %d items, %d OKEs to test",
            g.net_host ? "host" : "client", story ? "Story" : "Battle", g.select.count, n);
}

static void net_finish(void)
{
    pad_set_released(false);
    netplay_battle_close();
    team_members_set_net(NULL, 0, NULL);
    team_rules_set_owner(NULL);
    oke_card_set_net(false);
    savedata_test_keep(true);
    matchmake_net_end();
    g.net_over = true;
    g.back_to_title = true;
}

static int net_select_index(int id)
{
    for (int i = 0; i < g.select.count; i++)
        if (g.select.item[i].id == id)
            return i;
    return -1;
}

/* FUN_08827008 in Network Play: a manual OKE's card on both teams, or two manual OKEs
 * of the same player, refuse Start Test with CBattleTestString 0x57. */
static const char *net_test_refusal(void)
{
    int cards[6], n = 0;
    for (int side = 0; side < 2; side++)
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            int c = test_member(side, m);
            if (c >= 0 && team_rules_card_status(c) != 0 && team_rules_manual(c))
                cards[n++] = c;
        }
    for (int i = 0; i < n; i++)
        for (int k = 0; k < i; k++)
            if (cards[k] == cards[i] || (net_card_owner(cards[i]) >= 0 && net_card_owner(cards[k]) == net_card_owner(cards[i])))
                return s_test(0x57);
    return NULL;
}

/* The question or notice the host has open, on any PC. "End network play and return
 * to Title Screen?" is CNetPlayString 0x11 (the battle menu asks it, FUN_08879f38;
 * that the Battle screen's cross asks it too is a guess). The port notices stand for
 * what later PRs network. */
static void net_open_ask(int ask, int item, int cursor)
{
    if (ask == NET_ASK_END) {
        ui_ask_open(&g.net_ask, netplay_string(0x11), battle_yes_no(true), battle_yes_no(false), cursor);
    } else if (ask == NET_ASK_PORT) {
        int i = net_select_index(item);
        SDL_snprintf(g.net_text, sizeof g.net_text, "%s in Network Play\nisn't in the PC port yet.",
                     i >= 0 ? g.select.item[i].text : "That screen");
        ui_ask_open(&g.net_ask, g.net_text, battle_yes_no(true), NULL, 0);
    } else if (ask == NET_ASK_START) {
        SDL_snprintf(g.net_text, sizeof g.net_text, "Battles in Network Play\naren't in the PC port yet.");
        ui_ask_open(&g.net_ask, g.net_text, battle_yes_no(true), NULL, 0);
    }
}

static void ask_fade(UiAsk *a, float dt)
{
    if (a->open) {
        tween_step(&a->fade, dt);
        a->pulse_t += dt;
    }
}

static void fade_menus(float dt)
{
    for (int i = 0; i < g.depth; i++) {
        UiMenu *m = menu_of(g.stack[i]);
        if (m)
            ui_menu_update(m, dt);
    }
}

/* The host's screens into the block the clients follow. */
static void net_fill_ui(void)
{
    NetUi *u = &g.net_ui;
    u->select_id = g.select.count > 0 ? (int8_t)g.select.item[g.select.cursor].id : -1;
    u->ask_cursor = (int8_t)g.net_ask.cursor;
    u->depth = (uint8_t)g.depth;
    for (int i = 0; i < 8; i++)
        u->stack[i] = (uint8_t)(i < g.depth ? g.stack[i] : 0);
    u->test_cursor = (int8_t)g.test.cursor;
    u->field_cursor = (int8_t)g.field.cursor;
    u->team_side = (int8_t)g.team_side;
    u->side_cursor = (int8_t)g.side_popup.cursor;
    u->cond_cursor = (int8_t)g.cond_popup.cursor;
    u->field_popup_id = (int8_t)g.field_popup_id;
    u->field_popup_cursor = (int8_t)g.field_popup.cursor;
    u->damage_row = (int8_t)g.damage.row;
    for (int d = 0; d < DAMAGE_ROWS; d++)
        u->damage_on[d] = g.damage.on[d];
    u->stage_cursor = (int8_t)g.stage_cursor;
    u->stage_scroll = (int8_t)g.stage_scroll;
    u->screen_ask_cursor = (int8_t)g.ask.cursor;
    u->ask_kind = (int8_t)g.ask_kind;
    u->stage = (int8_t)savedata_test_stage();
    u->barricade = (int8_t)savedata_test_barricade();
    u->off_map = (int8_t)savedata_test_off_map();
    u->condition = (int8_t)savedata_test_condition();
    u->map_size = (int16_t)savedata_test_map_size();
    u->time = (int16_t)savedata_test_time();
    u->number = (int16_t)g.number.value;
    for (int side = 0; side < 2; side++)
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            u->member[side][m] = (int8_t)savedata_team_member(BATTLE_TEAM(side), m);
            u->spot[side][m] = (int8_t)savedata_team_spot(BATTLE_TEAM(side), m);
        }
    /* the damage switches go with the save once circle keeps them */
    uint8_t keep = 0;
    for (int d = 0; d < DAMAGE_ROWS; d++)
        keep |= (uint8_t)(savedata_test_damage(d) << d);
    u->damage_keep = keep;
    if (top() == SCR_TEST_TEAM)
        team_members_get_sync(&u->tm);
    else
        memset(&u->tm, 0, sizeof u->tm);
    const char *notice = top() == SCR_TEST_TEAM ? team_members_notice_text() : NULL;
    SDL_strlcpy(u->notice, notice ? notice : "", sizeof u->notice);
    const char *help = top() != SCR_SELECT ? help_text() : NULL;
    SDL_strlcpy(u->help, help ? help : "", sizeof u->help);
    u->arena_cursor = (int8_t)g.arena.cursor;
    u->opponent = (int8_t)g.opponent;
    u->opp_first = (int8_t)(g.opp_count ? g.opp_ids[0] : 0);
    u->opp_top = (int8_t)g.opp_top;
    u->opp_row = (int8_t)g.opp_row;
    u->arena_team = (int8_t)g.arena_team;
    u->team_cursor = (int8_t)g.team_cursor;
    u->team_scroll = (int8_t)g.team_scroll;
}

/* Matchmaking's cards and screen, while the host is on it (matchmake.c). */
static void net_send_match(void)
{
    static uint8_t buf[NETBATTLE_MATCH_MAX];
    if (top() != SCR_MATCHMAKE)
        return;
    size_t n = matchmake_net_fill_cards(buf, sizeof buf); /* the cards first: the screen opens on them */
    if (n)
        netplay_battle_send_match(1, buf, n);
    n = matchmake_net_fill(buf, sizeof buf);
    if (n)
        netplay_battle_send_match(0, buf, n);
}

static int update_net_host(float dt)
{
    if (g.net_ui.ask != NET_ASK_NONE) {
        fade_menus(dt);
        if (menu_of(top()))
            menu_of(top())->active = false; /* the question has the keys */
        int r = ui_ask_update(&g.net_ask, dt);
        if (r >= 0) {
            sound_se(r ? SE_DECIDE : SE_CANCEL, 1.0f);
            if (g.net_ui.ask == NET_ASK_END && r == 1) {
                SDL_Log("[battle-menu] Network Play: the host ends it");
                netplay_battle_end_play();
                net_finish();
                return 1;
            }
            g.net_ui.ask = NET_ASK_NONE;
            g.net_ui.port_item = -1;
        }
    } else if (top() == SCR_SELECT) {
        UiMenu *m = &g.select;
        ui_menu_update(m, dt);
        m->active = true;
        if (ui_menu_input(m))
            g.message = NULL;
        if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0) {
            UiMenuItem *it = &m->item[m->cursor];
            if (it->disabled) {
                sound_se(SE_ERROR, 1.0f); /* only the sound (FUN_088829a0): the item's help stays */
            } else if (it->id == 0) { /* the Test Program (CBattleTestFlow) */
                sound_se(SE_DECIDE, 1.0f);
                normalize_test();
                push(SCR_TEST);
                ui_menu_open(&g.test);
                battle_menu_field(0x33, 0);
                SDL_Log("[battle-menu] Network Play: the host opens the Test Program");
            } else if (it->id == 2) { /* CBattleArenaFlow: the CPU opponents, the room's teams */
                sound_se(SE_DECIDE, 1.0f);
                open_arena();
                SDL_Log("[battle-menu] Network Play: the host opens the Battle Arena");
            } else if (it->id == 3) { /* CMatchMakeFlow: the room's teams (S3) */
                sound_se(SE_DECIDE, 1.0f);
                matchmake_open();
                push(SCR_MATCHMAKE);
                SDL_Log("[battle-menu] Network Play: the host opens Matchmaking");
            } else {
                sound_se(SE_DECIDE, 1.0f);
                g.net_ui.ask = NET_ASK_PORT;
                g.net_ui.port_item = (int8_t)it->id;
                net_open_ask(NET_ASK_PORT, it->id, 0);
            }
        } else if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            g.net_ui.ask = NET_ASK_END;
            net_open_ask(NET_ASK_END, -1, 1);
        }
    } else {
        int r = update_stack(dt); /* the Test Program's screens, as offline */
        if (r == 2 && g.net_starting) {
            net_fill_ui();
            netplay_battle_send_ui(&g.net_ui, sizeof g.net_ui);
            net_send_match();
            return 2;
        }
        for (int i = 0; i < g.depth - 1; i++) { /* only the top menu takes input */
            UiMenu *under = menu_of(g.stack[i]);
            if (under && under != menu_of(top()))
                under->active = false;
        }
    }
    net_fill_ui();
    netplay_battle_send_ui(&g.net_ui, sizeof g.net_ui);
    net_send_match();
    return 1;
}

/* A screen the host opened, opened the same way on a client. */
static void net_enter(ScreenId s, const NetUi *u)
{
    switch (s) {
    case SCR_TEST:
        ui_menu_open(&g.test);
        battle_menu_field(0x33, 0);
        break;
    case SCR_FIELD: ui_menu_open(&g.field); break;
    case SCR_TEST_SIDE: open_side_popup(); break;
    case SCR_TEST_DAMAGE: open_damage(); break;
    case SCR_TEST_COND: open_cond_popup(); break;
    case SCR_FIELD_POPUP: open_field_popup(u->field_popup_id); break;
    case SCR_OFF_MAP: open_off_map(); break;
    case SCR_TEST_TIME: open_test_time(); break;
    case SCR_TEST_TEAM:
        team_members_open(BATTLE_TEAM(u->team_side), true, test_members_text());
        break;
    case SCR_ASK:
        g.ask_kind = u->ask_kind;
        ui_ask_open(&g.ask, g.ask_kind == ASK_ARENA ? s_arena(36) : s_test(33), s_test(31), s_test(32),
                    u->screen_ask_cursor);
        break;
    case SCR_ARENA:
        arena_check();
        ui_menu_open(&g.arena);
        battle_menu_field(0x35, 0);
        break;
    case SCR_MATCHMAKE:
        matchmake_open();
        break;
    default:
        break;
    }
}

static bool net_screen_known(int s)
{
    return s == SCR_SELECT || s == SCR_TEST || s == SCR_TEST_SIDE || s == SCR_TEST_TEAM || s == SCR_TEST_DAMAGE ||
           s == SCR_TEST_COND || s == SCR_FIELD || s == SCR_FIELD_POPUP || s == SCR_OFF_MAP || s == SCR_TEST_TIME || s == SCR_STAGES || s == SCR_ASK ||
           s == SCR_ARENA || s == SCR_OPPONENTS || s == SCR_TEAMS || s == SCR_MATCHMAKE;
}

static void net_apply(const NetUi *u)
{
    const NetUi old = g.net_ui;
    bool sound = false;
    /* the settings and the teams first: the screens open on them */
    savedata_set_test_stage(u->stage);
    savedata_set_test_barricade(u->barricade);
    savedata_set_test_off_map(u->off_map);
    savedata_set_test_condition(u->condition);
    savedata_set_test_map_size(u->map_size);
    savedata_set_test_time(u->time);
    for (int d = 0; d < DAMAGE_ROWS; d++)
        savedata_set_test_damage(d, (u->damage_keep >> d) & 1);
    for (int side = 0; side < 2; side++)
        for (int m = 0; m < TEAM_MEMBERS; m++)
            savedata_team_set_member(BATTLE_TEAM(side), m, u->member[side][m], u->spot[side][m]);
    g.team_side = u->team_side;
    /* the arena: the host's list of opponents (its save's play mode), its choices */
    if (g.opp_count == 0 || g.opp_ids[0] != u->opp_first) {
        g.opp_count = 0;
        int first = u->opp_first == 0 ? 0 : 50;
        for (int k = first; k < (first ? ARENA_COUNT : 50); k++)
            g.opp_ids[g.opp_count++] = k;
    }
    if (u->opponent >= 0 && u->opponent < ARENA_COUNT && u->opponent != g.opponent) {
        g.opponent = u->opponent;
        refresh_values();
    }
    g.opp_top = u->opp_top;
    g.opp_row = u->opp_row;
    g.arena_team = u->arena_team;
    g.team_cursor = u->team_cursor;
    g.team_scroll = u->team_scroll;
    /* the screen stack */
    int depth = SDL_clamp(u->depth, 1, 8);
    bool ok = true;
    for (int i = 0; i < depth; i++)
        ok = ok && net_screen_known(u->stack[i]);
    if (ok) {
        int same = 0;
        while (same < depth && same < g.depth && g.stack[same] == u->stack[same])
            same++;
        if (depth != g.depth || same != depth) {
            sound_se(depth > same ? SE_DECIDE : SE_CANCEL, 1.0f);
            for (int i = same; i < depth; i++) {
                g.stack[i] = (ScreenId)u->stack[i];
                net_enter(g.stack[i], u);
            }
            g.depth = depth;
            if (top() == SCR_SELECT)
                ui_menu_open(&g.select);
            sound = true;
        }
    }
    /* the cursors */
    int i = net_select_index(u->select_id);
    if (i >= 0 && i != g.select.cursor) {
        g.select.cursor = i;
        if (!sound)
            sound_se(SE_CURSOR, 1.0f);
        sound = true;
    }
    if (u->test_cursor >= 0 && u->test_cursor < g.test.count)
        g.test.cursor = u->test_cursor;
    if (u->arena_cursor >= 0 && u->arena_cursor < g.arena.count)
        g.arena.cursor = u->arena_cursor;
    if (u->field_cursor >= 0 && u->field_cursor < g.field.count)
        g.field.cursor = u->field_cursor;
    g.side_popup.cursor = u->side_cursor;
    g.cond_popup.cursor = u->cond_cursor;
    g.field_popup.cursor = u->field_popup_cursor;
    if (top() != SCR_OFF_MAP)
        g.field_popup.resting = false;
    g.number.value = u->number;
    g.damage.row = u->damage_row;
    for (int d = 0; d < DAMAGE_ROWS; d++)
        g.damage.on[d] = u->damage_on[d] != 0;
    g.stage_cursor = u->stage_cursor;
    g.stage_scroll = u->stage_scroll;
    g.ask.cursor = u->screen_ask_cursor;
    if (top() == SCR_TEST_TEAM) {
        if (old.team_side != u->team_side)
            team_members_set_team(BATTLE_TEAM(u->team_side));
        team_members_set_sync(&u->tm, u->notice);
    }
    if (!sound && (old.test_cursor != u->test_cursor || old.field_cursor != u->field_cursor ||
                   old.side_cursor != u->side_cursor || old.cond_cursor != u->cond_cursor ||
                   old.field_popup_cursor != u->field_popup_cursor || old.damage_row != u->damage_row || old.number != u->number ||
                   memcmp(old.damage_on, u->damage_on, sizeof old.damage_on) != 0 ||
                   old.stage_cursor != u->stage_cursor || old.screen_ask_cursor != u->screen_ask_cursor ||
                   old.tm.slot != u->tm.slot || old.tm.spot != u->tm.spot || old.tm.grid_cursor != u->tm.grid_cursor ||
                   old.time != u->time || old.tm.ask_cursor != u->tm.ask_cursor ||
                   old.arena_cursor != u->arena_cursor || old.opp_top != u->opp_top || old.opp_row != u->opp_row ||
                   old.team_cursor != u->team_cursor))
        sound_se(SE_CURSOR, 1.0f);
    /* the host's own question or notice */
    if (u->ask != old.ask) {
        if (u->ask == NET_ASK_NONE)
            g.net_ask.open = false;
        else
            net_open_ask(u->ask, u->port_item, u->ask_cursor);
        sound_se(u->ask != NET_ASK_NONE ? SE_DECIDE : SE_CANCEL, 1.0f);
    }
    if (u->ask != NET_ASK_NONE)
        g.net_ask.cursor = u->ask_cursor;
    g.net_ui = *u;
}

static int update_net_client(float dt)
{
    NetUi u;
    if (netplay_battle_take_ui(&u, sizeof u) && u.version == NET_UI_VERSION)
        net_apply(&u);
    BattleSetup start;
    if (netplay_battle_take_start(&start, sizeof start)) {
        g.setup = start;
        g.launched = top() == SCR_MATCHMAKE ? LAUNCH_MATCH
                     : top() == SCR_ASK && g.ask_kind == ASK_ARENA ? LAUNCH_ARENA : LAUNCH_TEST;
        if (g.launched == LAUNCH_ARENA)
            arena_pics_close(); /* the battle needs the heap, as build_arena_battle */
        if (top() == SCR_ASK) /* the question closes as on the host */
            pop();
        SDL_Log("[battle-menu] Network Play: the host's battle starts here");
        g.net_starting = true;
        return 2;
    }
    fade_menus(dt);
    if (top() == SCR_OFF_MAP || top() == SCR_TEST_TIME)
        num_wnd_step(&g.number, dt);
    UiMenu *m = menu_of(top());
    if (m)
        m->active = g.net_ui.ask == NET_ASK_NONE;
    for (int i = 0; i < g.depth - 1; i++) {
        UiMenu *under = menu_of(g.stack[i]);
        if (under && under != m)
            under->active = false;
    }
    ask_fade(&g.net_ask, dt);
    if (top() == SCR_ASK)
        ask_fade(&g.ask, dt);
    if (top() == SCR_TEST_TEAM)
        team_members_tick(dt);
    if (top() == SCR_ARENA) /* the opponent's pictures, as update_arena */
        arena_pics_update(dt);
    if (top() == SCR_MATCHMAKE) { /* the host's cards and screen */
        static uint8_t buf[NETBATTLE_MATCH_MAX];
        size_t n = netplay_battle_take_match(1, buf, sizeof buf);
        if (n)
            matchmake_net_apply_cards(buf, n);
        n = netplay_battle_take_match(0, buf, sizeof buf);
        if (n)
            matchmake_net_apply(buf, n);
        matchmake_net_tick(dt);
    }
    return 1;
}

static int update_net(float dt)
{
    netplay_battle_update();
    bool ends = false;
    const char *text = netplay_battle_take_notice(&ends);
    if (text) {
        SDL_strlcpy(g.net_text, text, sizeof g.net_text);
        g.net_notice = true;
        g.net_notice_ends = g.net_notice_ends || ends;
        ui_ask_open(&g.net_ask, g.net_text, battle_yes_no(true), NULL, 0);
        pad_set_released(false); /* the PC's own dialog takes its own buttons */
    }
    if (g.net_notice) {
        fade_menus(dt);
        if (ui_ask_update(&g.net_ask, dt) >= 0) {
            sound_se(SE_CANCEL, 1.0f);
            g.net_notice = false;
            if (g.net_notice_ends) {
                net_finish();
            } else {
                pad_set_released(!g.net_host);
                if (g.net_ui.ask != NET_ASK_NONE)
                    net_open_ask(g.net_ui.ask, g.net_ui.port_item, g.net_ui.ask_cursor);
            }
        }
        return 1;
    }
    return g.net_host ? update_net_host(dt) : update_net_client(dt);
}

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

/* FUN_088754d8 fills the battle's figures per side (FUN_0885fa6c OKEs standing,
 * FUN_0885faf4 the average durability of the members, a wreck 0, FUN_08861f48 when
 * the leader fell), then FUN_0887b758 keeps the two sides' ratings around
 * MATCHMAKE::UpdateResult for the result screen. */
void battle_menu_battle_ended(const Battle *b)
{
    g.okes_left = b ? battle_team_alive(b, 0) : 0;
    if (g.launched != LAUNCH_MATCH || !b)
        return;
    MatchBattleResult r;
    memset(&r, 0, sizeof r);
    r.result = b->result < 0 ? 2 : b->result;
    for (int side = 0; side < 2; side++) {
        float sum = 0.0f;
        int n = 0;
        for (int i = 0; i < b->count; i++) {
            const Oke *o = &b->oke[i];
            if (o->side != side)
                continue;
            float hp = oke_alive(o) && o->hp_max > 0 ? (float)o->hp / (float)o->hp_max : 0.0f;
            sum += hp > 1.0f ? 1.0f : hp;
            n++;
            r.okes_left[side] += !o->wrecked;
        }
        r.durability[side] = n ? sum / (float)n * 100.0f : 0.0f;
        r.leader_down[side] = b->leader_down[side];
    }
    match_progress_result(&r);
    battle_result_set_ratings(r.rating_before, r.rating_after);
}

/* A game string with one %s and one %d, in that order (either may be missing), filled
 * without handing the disc's text to printf. */
static void fill_string(char *out, size_t cap, const char *fmt, const char *str, int number)
{
    size_t n = 0;
    out[0] = 0;
    while (fmt && *fmt && n + 1 < cap) {
        if (fmt[0] == '%' && (fmt[1] == 's' || fmt[1] == 'd')) {
            char num[16];
            SDL_snprintf(num, sizeof num, "%d", number);
            SDL_strlcpy(out + n, fmt[1] == 's' ? str ? str : "" : num, cap - n);
            n += strlen(out + n);
            fmt += 2;
        } else {
            out[n++] = *fmt++;
            out[n] = 0;
        }
    }
}

/* The dialog with one button (CDialogWnd type 1), opened by battle_menu_resume. */
#define TEAM_BATTLES 0x330 /* CTeamDataBase's battles and wins */
#define TEAM_WINS 0x334

/* CBattleArenaFlow's result (FUN_08808f98): a won battle gives gold with the whole
 * team standing, silver with one OKE lost and bronze with two, and a third of the
 * opponent's Victory Points for each step above the medal had before. The dialog
 * (FUN_0880da38, FUN_0880acec) shows the medal and the points; nothing when the medal
 * isn't better. */
static void arena_reward(int result)
{
    savedata_team_word_add(g.arena_team, TEAM_BATTLES);
    if (result != 0 || g.okes_left <= 0)
        return;
    savedata_team_word_add(g.arena_team, TEAM_WINS);
    int lost = g.setup.count[0] - g.okes_left;
    int medal = lost == 2 ? 1 : lost == 1 ? 2 : lost == 0 ? 3 : 0;
    int steps = medal - savedata_arena_result(g.opponent);
    if (medal == 0 || steps <= 0)
        return;
    int points = arena_points(g.opponent) / 3 * steps;
    savedata_add_money(points);
    savedata_set_arena_result(g.opponent, medal);
    fill_string(g.reward_text, sizeof g.reward_text, s_arena(0x27), s_arena(0x2C - medal), points);
    SDL_Log("[battle-menu] Battle Arena won: medal %d, %d Victory Points (now %d)", medal, points, savedata_money());
}

/* The hub's Shop item is on (FUN_0893a9fc's group 0, FUN_0893a7a0 with item 4). */
static int mission_word(int rec, uint32_t off, int fallback);
static bool hub_shop_on(void)
{
    for (int i = 0; i < 6; i++)
        if (gamedata_word(STORY_ITEMS + 4u * (uint32_t)i, (uint32_t)i) == 4)
            return savedata_menu_limit(i) != 0;
    return false;
}

/* FUN_0881da8c, as the mission screen opens after a won battle: a lesson not done yet
 * pays its record's Victory Points (+0x3CC, FUN_088873b8), and once the hub has the
 * Shop a dialog says so (FUN_0881b174). The story's missions have none. */
static void lesson_reward(int rec)
{
    if (rec < 0 || rec >= MISSION_COUNT || !lesson_battle_pays())
        return;
    int points = mission_word(rec, 0x3CC, 0);
    savedata_add_money(points);
    SDL_Log("[battle-menu] lesson battle won: %d Victory Points (now %d)", points, savedata_money());
    if (points > 0 && hub_shop_on())
        fill_string(g.reward_text, sizeof g.reward_text, s_mission(0x2B), NULL, points);
}

void battle_menu_battle_over(int result)
{
    g.reward_text[0] = 0;
    g.after_field = false;
    /* The battle records each flow adds one to after its battle, whatever the result:
     * CBattleTestFlow (FUN_088234f8), CBattleArenaFlow (FUN_08808f98), CBattleMissionFlow
     * (FUN_08818ff0). In Network Play the arena pays nothing here: the game's own
     * dialog says those points aren't saved (arena string 0x28). */
    if (g.launched == LAUNCH_TEST)
        savedata_record_add(REC_TEST_RUNS);
    else if (g.launched == LAUNCH_ARENA) {
        savedata_record_add(REC_ARENA);
        if (!g.net)
            arena_reward(result);
    } else if (g.launched == LAUNCH_MISSION) {
        savedata_record_add(REC_MISSIONS);
        savedata_team_word_add(g.arena_team, TEAM_BATTLES); /* FUN_08818ff0 */
        if (result == 0)
            savedata_team_word_add(g.arena_team, TEAM_WINS);
    }
    else if (g.launched == LAUNCH_MATCH) { /* CMatchMakeFlow mode 5 (FUN_08947f38), then mode 7 */
        savedata_record_add(REC_BATTLES);
        g.launched = LAUNCH_NONE;
        matchmake_battle_over(true);
        return;
    }
    bool mission = g.launched == LAUNCH_MISSION;
    g.launched = LAUNCH_NONE;
    if (!g.story || !mission)
        return;
    /* The record's script for a win (+0x3BC file, +0x3C0 name) or else (+0x3C4,
     * +0x3C8): the lesson battles' tutorialNN_succeed / _fail (FUN_08886e9c ..
     * FUN_088871a8 into the battle's settings), played on the way back. The _fail one
     * only the first time in a lesson (FUN_0889d554); after that the script hidden on
     * the mission screen, if there is one (FUN_0881da8c). */
    int rec = g.mission_rec;
    g.after_file[0] = g.after_id[0] = 0;
    if (result == 0)
        lesson_reward(rec);
    else if (savedata_lesson_fail_shown())
        g.after_field = true;
    else
        savedata_set_lesson_fail_shown(true);
    if (rec >= 0 && rec < MISSION_COUNT && !g.after_field) {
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

/* The script may have set the mission or switched menu items on (lesson 49 adds Energy to the open Hardware
 * menu, lesson 42 Enter Team Name to Team Formation). */
static void refresh_limits(void)
{
    if (!g.story)
        return;
    switch (top()) {
    case SCR_MODE: build_story_menu(); break;
    case SCR_MISSION: {
        UiMenu old = g.mission;
        build_mission_menu();
        ui_menu_keep(&g.mission, &old);
        mission_check();
        break;
    }
    case SCR_TEST: build_test_menu(); break;
    case SCR_ARENA:
        build_arena_menu();
        arena_check();
        break;
    case SCR_SELECT: build_select_menu(); break;
    case SCR_TEAMFORM: team_menu_refresh(); break;
    case SCR_OKECONFIG: oke_menu_refresh(); break;
    default: break;
    }
}

bool battle_menu_field_update(float dt)
{
    if (!g.overlay)
        return false;
    if (!scene_update(dt)) {
        scene_stop();
        g.overlay = false;
        refresh_limits();
    }
    return true;
}

void battle_menu_field_draw(void)
{
    if (g.overlay)
        scene_draw();
}

const BattleSetup *battle_menu_setup(void)
{
    return &g.setup;
}

/* The movie conversion's closing message (0x80 + status) over the System Menu. Where
 * the game shows it isn't traced. */
void battle_menu_movie_message(int status)
{
    replay_files_notice(replay_movie_string(0x80 + status));
    g.replay_files = true;
}

static void after_battle_script(void)
{
    if (g.after_id[0]) {
        if (scene_start(g.after_file, g.after_id))
            push(SCR_SCENE);
        g.after_file[0] = g.after_id[0] = 0;
    } else if (g.after_field) {
        play_field(FIELD_MISSION);
    }
    g.after_field = false;
}

void battle_menu_resume(void)
{
    if (g.launched == LAUNCH_MATCH) { /* ended from the battle menu: no result (FUN_0889dedc set) */
        savedata_record_add(REC_BATTLES);
        g.launched = LAUNCH_NONE;
        matchmake_battle_over(false);
    }
    if (g.reward_text[0]) { /* the music starts when it closes (FUN_0881b9c0, FUN_0880b720) */
        music_stop();
        sound_se(4, 1.0f);
        ui_ask_open(&g.reward, g.reward_text, battle_yes_no(true), NULL, 0);
    } else {
        music_menu();
        after_battle_script();
    }
    g.message = NULL;
    if (g.story) { /* Mission's state */
        int cursor = g.select.cursor;
        build_select_menu();
        g.select.cursor = cursor;
    }
    if (top() == SCR_OKECONFIG) /* back from Software Setup's test battle */
        oke_menu_resume();
    UiMenu *m = menu_of(top());
    if (m)
        ui_menu_open(m);
    if (g.net) { /* back from a network battle: the host drives again */
        pad_set_released(!g.net_host && !g.net_notice);
        g.net_starting = false;
    }
}

bool battle_menu_is_net(void)
{
    return g.net;
}

/* CBattleScene::ControllerSetup4NetworkPlay (FUN_088656cc): a manual OKE takes the
 * port of the player who brought it; one nobody brought, the host's (port 0). */
int battle_menu_net_port(int side, int m)
{
    if (!g.net || side < 0 || side > 1 || m < 0 || m >= g.setup.count[side])
        return -1;
    int card = g.setup.oke[side][m].card;
    if (card < 0) /* a simulation OKE (by path): the host's */
        return 0;
    int owner = net_card_owner(card);
    return owner >= 0 ? owner : 0;
}

void battle_menu_net_battle_over(const char *notice)
{
    if (!g.net || !notice)
        return;
    SDL_strlcpy(g.net_text, notice, sizeof g.net_text);
    g.net_notice = true;
    ui_ask_open(&g.net_ask, g.net_text, battle_yes_no(true), NULL, 0);
    pad_set_released(false);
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

/* CPresetStage::CreateLand (FUN_08a35844): the stage's +8 says which seed the land
 * generator gets in place of the map file's: 1 a new random one each battle (from the
 * system's random numbers, FUN_08a35a08 -> FUN_08b0474c), 2 the stage's own at +0xC
 * (the story's battles, many of them 0), else the file's. Every selectable map and
 * "Select Randomly" (stages 0-25) take 1, so the real game's rocks and buildings
 * differ from one battle to the next. The seed goes in the setup so a restart and a
 * replay build the same land. */
static void resolve_stage(BattleSetup *s)
{
    s->map = resolve_map(s->stage);
    uint32_t row = STAGE_TABLE + (uint32_t)s->stage * 0x14u;
    int mode = s->stage >= 0 && s->stage < 0xAF ? (int)gamedata_word(row + 8, 0) : 0;
    s->land_seed_set = mode == 1 || mode == 2;
    s->land_seed = mode == 1 ? (uint32_t)SDL_rand_bits() : mode == 2 ? gamedata_word(row + 0xC, 0) : 0;
    if (s->land_seed_set)
        SDL_Log("[battle-menu] stage %d: land seed 0x%08X (%s)", s->stage, (unsigned)s->land_seed,
                mode == 1 ? "random" : "the stage's");
    /* The battle's own seed (CBattleParam +0x6d0, FUN_0887e46c): every flow that
     * starts a battle sets it from the clock-based seed FUN_08b04698 (Battle Arena
     * FUN_088098e0, FUN_08819478, FUN_08823774, the Test Program's FUN_088754d8 ...),
     * and the battle seeds its random numbers (DAT_08ccd830, the knock-downs' and
     * flinches' dice) with it (FUN_0885ecd4). So no two battles roll the same. The
     * setup keeps it, so a restart, a replay and the other PCs of a network battle
     * roll the same numbers (the game's restart wasn't traced). */
    s->battle_seed_set = true;
    s->battle_seed = (uint32_t)SDL_rand_bits();
    SDL_Log("[battle-menu] battle seed 0x%08X", (unsigned)s->battle_seed);
}

/* `own`: the OKE in progress from Software Setup (the port's option), -1 none. When it
 * isn't already on the Friend team it takes member 1's place and spot there; members 2
 * and 3 stay. The game itself only uses the teams as they are. */
static void build_test_battle(int own)
{
    BattleSetup *s = &g.setup;
    memset(s, 0, sizeof *s);
    g.launched = LAUNCH_TEST;
    if (own >= 0 && friend_has_card(own))
        own = -1;
    if (own >= 0)
        SDL_Log("[battle-menu] Test Program: the OKE in progress (card %d) is Friend 1", own + 1);
    /* CTeamDataBase2Use: the Friend team fights as yours, the Enemy team against it;
     * the members take the free spots in order (FUN_08ac8eec). */
    static const int k_team[2] = {TEAM_FRIEND, TEAM_ENEMY};
    for (int side = 0; side < 2; side++) {
        for (int m = 0; m < SETUP_TEAM_MAX; m++) {
            int card = side == 0 && m == 0 && own >= 0 ? own : test_member(k_team[side], m);
            if (card >= 0)
                setup_card(s, side, s->count[side], card, savedata_team_spot(BATTLE_TEAM(k_team[side]), m));
        }
        if (s->count[side] == 1)
            snprintf(s->team_label[side], sizeof s->team_label[side], "%s", s->oke[side][0].label);
        else
            snprintf(s->team_label[side], sizeof s->team_label[side], "%s", s_test(k_team[side] == TEAM_ENEMY ? 9 : 10));
    }
    int stage = savedata_test_stage();
    s->stage = stage;
    resolve_stage(s);
    s->time_limit = (float)savedata_test_time();
    /* CBattleTestFlow (FUN_08823774) copies the whole CBattleParam, size included, so
     * a size the menu can't offer (an edited save's 900) reaches the battle as it is. */
    int saved_size = savedata_test_map_size();
    s->map_size = saved_size == 180 || saved_size == 360 || saved_size == 540 ? stage_size(stage, map_size_index())
                                                                               : (float)saved_size;
    s->barricade = savedata_test_barricade();
    s->off_map_limit = (float)savedata_test_off_map();
    s->condition = savedata_test_condition();
    for (int d = 0; d < DAMAGE_ROWS; d++)
        s->damage_off[d] = !savedata_test_damage(d);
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
    arena_pics_close(); /* the battle needs the heap; the pictures load again after it */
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
    resolve_stage(s);
    float t = arena_float(g.opponent, 0x114); /* -> CBattleParam +8 (FUN_0887e2f8: 30-300) */
    s->time_limit = t >= 30.0f && t <= 300.0f ? t : 30.0f;
    s->map_size = stage_size(s->stage, 2);
    s->condition = arena_condition(g.opponent); /* +0x11C (FUN_0887e1f4): 4 in every record */
    s->barricade = arena_barricade(g.opponent); /* +0x120 -> CBattleParam (FUN_0887e378) */
    s->off_map_limit = arena_float(g.opponent, 0x118); /* (FUN_0887e338: 1-10) */
    if (!(s->off_map_limit >= 1.0f && s->off_map_limit <= 10.0f))
        s->off_map_limit = 1.0f;
    s->arena = true;
    s->kind = BKIND_ARENA; /* FUN_088098e0 */
    SDL_Log("[battle-menu] Battle Arena: %s (%d) vs %s (%d) on stage %d (map %02d), %.0f s", s->team_label[0],
            s->count[0], s->team_label[1], s->count[1], s->stage, s->map, s->time_limit);
}

/* Matchmaking's battle (CMatchMakeFlow FUN_08948798 / FUN_08948e14 / FUN_0894901c):
 * the card's CBattleParam copied whole, kind 3, the away team in the battle's slot 0
 * and the home team in slot 1 (FUN_08ad34cc), that is the home team on the port's
 * side 0 (below on the result screen) and the away team on side 1,
 * the map and the land's seed handed to CPresetStage::CreateLand (FUN_08a35844).
 * The seed replaces the file's where the stage takes a seed (+8 == 1, every Select
 * Map stage); a stage with its own (+8 == 2) keeps it (guess: CreateLand's use of its
 * argument isn't traced). The battle's own seed (+0x6d0) is a new random one, as for every battle (resolve_stage). */
static void build_match_battle(const MatchBattle *mb)
{
    BattleSetup *s = &g.setup;
    memset(s, 0, sizeof *s);
    g.launched = LAUNCH_MATCH;
    g.match_team = mb->team[0];
    for (int side = 0; side < 2; side++) {
        int team = mb->team[side];
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            int card = savedata_team_member(team, m);
            if (card >= 0)
                setup_card(s, side, s->count[side], card, savedata_team_spot(team, m));
        }
        savedata_team_name(team, s->team_label[side], sizeof s->team_label[side]);
    }
    s->stage = mb->stage;
    resolve_stage(s);
    uint32_t row = STAGE_TABLE + (uint32_t)s->stage * 0x14u;
    if (s->stage >= 0 && s->stage < 0xAF && gamedata_word(row + 8, 0) == 1) {
        s->land_seed_set = true;
        s->land_seed = mb->seed;
    }
    s->time_limit = mb->time_limit;
    s->map_size = stage_size(s->stage, SDL_clamp((int)mb->map_size / 180 - 1, 0, 2));
    s->barricade = mb->barricade;
    s->off_map_limit = mb->off_map_limit;
    s->condition = mb->condition;
    for (int d = 0; d < DAMAGE_ROWS; d++)
        s->damage_off[d] = !mb->damage_on[d];
    s->kind = BKIND_MATCH;
    SDL_Log("[battle-menu] Matchmaking: %s (%d) vs %s (%d) on stage %d (map %02d), %.0f s", s->team_label[0],
            s->count[0], s->team_label[1], s->count[1], s->stage, s->map, s->time_limit);
}

/* CBattleMissionFlow::buildBattle (FUN_08819478) from CBattleMissionDataBase
 * (FUN_08836ed4): the record of the save's current mission: stage at +0, enemy count
 * at +8, their designs at +0xC + 0x40 n with spots at +0xCC + 4 n, the time limit at
 * +0x114. The player's side is the team card chosen on the mission screen. */
static void build_mission_record(int rec);

static void build_mission_battle(void)
{
    /* After a won lesson the script may have ended it (no mission, -1) with the screen
     * still open: the game fights the record it holds again (FUN_08885148; kind 7). */
    int rec = savedata_story_battle();
    build_mission_record(rec >= 0 && rec < MISSION_COUNT ? rec : g.mis_rec);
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
    resolve_stage(s);
    uint32_t tw = gamedata_word(base + 0x114, 0);
    float t;
    memcpy(&t, &tw, sizeof t);
    s->time_limit = t >= 30.0f && t <= 300.0f ? t : 300.0f;
    s->map_size = stage_size(s->stage, 2);
    s->condition = SDL_clamp((int)gamedata_word(base + 0x11C, 4), 0, 6); /* FUN_0887e1f4 */
    s->barricade = SDL_clamp((int)gamedata_word(base + 0x120, 1), 0, 2);
    tw = gamedata_word(base + 0x118, 0);
    memcpy(&t, &tw, sizeof t);
    s->off_map_limit = t >= 1.0f && t <= 10.0f ? t : 1.0f; /* FUN_0887e338 */
    s->enemies_return = gamedata_word(base + 0x124, 0) == 1; /* with FUN_0887e288's 30 s */
    s->arena = true;
    /* CBattleMissionFlow sets kind 6 (FUN_08819478), whose menu has Quit. The owner's
     * PPSSPP screenshot of a Story Mode battle shows Restart and End Battle, kind 1's
     * rows: Story Mode's battles take that (the flow that sets it isn't traced). */
    s->kind = g.story ? BKIND_TEST : BKIND_MISSION;
    SDL_Log("[battle-menu] %s: %s (%d) vs %d OKEs on stage %d (map %02d, %.0f m), %.0f s", name ? name : "Mission",
            s->team_label[0], s->count[0], s->count[1], s->stage, s->map, s->map_size, s->time_limit);
}

/* The mission screen (CBattleMissionMngr, Initialize FUN_0881d210, modes FUN_0881cb44 /
 * FUN_0881a9c4). Its windows: the title "Mission" (CBattleMissionString 2, pushed by
 * FUN_0881c754), the menu (+0x4C, CTopMenuWnd as Battle's: the two ids at 0x08bfe438,
 * text id + 3 "Select Team" / "Start Mission", help id + 0x2D, shown by their menu
 * words 0xD + item, FUN_0881d674), the team card (+0x50, CTeamDataWnd type 2 lit at
 * (0xCC, 3)), the rules (+0x54, CMissionRegulationWnd at x 7, bottom 0xE3, 0xED wide),
 * the mission's info (+0x58, CMissionInfoWnd at x 0xF4, bottom 0xE3, 0xED wide) and
 * the stage's pictures (+0x5C at (4, 0x48), 0x10C x 0x98). Mode 0 (FUN_0881aad4)
 * shows them all, mode 1 (FUN_0881da8c) the menu, and plays the script hidden on the
 * screen (menu 0x34) first (mode 3, FUN_0881ac54). Circle on Select Team is mode 2
 * (FUN_0881df0c): the team cards, with the card, the rules and the info hidden; on
 * Start Mission mode 6 (FUN_0881aff4): the start-mission question (string 0x27). Cross leaves
 * (mode 7). */
static void mission_screen_load(int rec);
static void mission_pics_update(float dt);

static void build_mission_menu(void)
{
    top_menu(&g.mission, 0);
    for (int i = 0; i < 2; i++) {
        int id = (int)gamedata_word(MISSION_ITEMS + 4u * (uint32_t)i, (uint32_t)i);
        int state = savedata_menu_limit(MISSION_LIMIT + i);
        if (state != 1 && state != 2)
            continue;
        ui_menu_add(&g.mission, s_mission(id + 3), id, id + 0x2D, PART_BF_MENB4, PART_BF_MENL4);
        g.mission.item[g.mission.count - 1].is_new = state == 2;
        g.mission.item[g.mission.count - 1].guide = MISSION_LIMIT + i + 1; /* FUN_0893aff0 */
    }
    if (g.mission.count == 0) /* "not exist enable top menu": the port lists both */
        for (int id = 0; id < 2; id++)
            ui_menu_add(&g.mission, s_mission(id + 3), id, id + 0x2D, PART_BF_MENB4, PART_BF_MENL4);
}

static int mission_word(int rec, uint32_t off, int fallback);
static const char *oke_kind_name(int kind);
static const char *name_at(uint32_t table, int i);

/* FUN_08886d0c on the CBattleSettingInfo FUN_08836ed4 fills from mission record
 * `rec` (the setting's fields are the record's + 0x44): the body kinds (+0x138), the
 * weapons (+0x1CC), the CPUs (+0x2C0) and chips 1-0x35 (+0x2E0) as the record has
 * them, chip 0x35 always, programs always and Manual by +0x3B8, the OKEs a team may
 * field by +0x2BC (1 when not above 0). Options keep the ctor's (FUN_08a40d10) "all". */
static void mission_regulation(int rec, uint8_t reg[REG_SIZE])
{
    memset(reg, 0, REG_SIZE);
    for (int i = 1; i <= 10; i++)
        reg[REG_OPTION + i] = 1;
    reg[REG_CHIP] = 1; /* chip 0 isn't written: the ctor's */
    for (int i = 0; i < 0x25; i++)
        reg[REG_BODY + i] = mission_word(rec, 0x138 + 4u * (uint32_t)i, 1) != 0;
    for (int i = 0; i < 0x3C; i++)
        reg[REG_WEAPON + i] = mission_word(rec, 0x1CC + 4u * (uint32_t)i, 1) != 0;
    for (int i = 0; i < 8; i++)
        reg[REG_CPU + i] = mission_word(rec, 0x2C0 + 4u * (uint32_t)i, 1) != 0;
    for (int i = 1; i < 0x36; i++)
        reg[REG_CHIP + i] = mission_word(rec, 0x2E0 + 4u * (uint32_t)i, 1) != 0;
    reg[REG_CHIP + 0x35] = 1;
    reg[REG_KIND] = 1;
    reg[REG_KIND + 1] = mission_word(rec, 0x3B8, 1) != 0;
    int okes = mission_word(rec, 0x2BC, 3);
    if (okes < 1)
        okes = 1;
    uint32_t o = (uint32_t)SDL_min(okes, 3);
    memcpy(reg + REG_OKES, &o, sizeof o);
}

/* FUN_08b7c5c0 / FUN_08b7c75c's test: Story Mode with the hub's item 2 (CBriefingMngr
 * ids at 0x08bfe330, FUN_0893a9fc) not open yet, the early lessons where the OKE is
 * the game's: their own lines 0x1D / 0x30. */
static bool mission_oke_is_lesson(void)
{
    if (!g.story)
        return false;
    for (int i = 0; i < 6; i++)
        if ((int)gamedata_word(STORY_ITEMS + 4u * (uint32_t)i, (uint32_t)i) == 2) {
            int st = savedata_menu_limit(i);
            return st != 1 && st != 2;
        }
    return false;
}

/* FUN_08b7c75c: the mission team card's text for what breaks the rules, in the
 * order the game tests: the team (0x1C / 0x1D unused, 0x1E too many OKEs with the
 * rule's number, 0x1F too heavy, 0x20 a second manual OKE), then each member: its
 * kind (0x21), a weapon (0x22), its CPU (0x23), a chip (0x24), overloaded (0x25), its
 * setup (0x26), with the member's number. An option breach has no line. */
static void mission_breach_text(const TeamBreach *r, bool lesson, char *out, size_t n)
{
    out[0] = 0;
    if (r->team[BREACH_UNUSED]) {
        SDL_snprintf(out, n, "%s", s_mission(lesson ? 0x1D : 0x1C));
        return;
    }
    if (r->team[BREACH_COUNT]) {
        char num[4];
        SDL_snprintf(num, sizeof num, "%d", r->okes);
        SDL_snprintf(out, n, s_mission(0x1E), num);
        return;
    }
    if (r->team[BREACH_WEIGHT]) {
        SDL_snprintf(out, n, "%s", s_mission(0x1F));
        return;
    }
    if (r->team[BREACH_MANUAL]) {
        SDL_snprintf(out, n, "%s", s_mission(0x20));
        return;
    }
    for (int m = 0; m < 3; m++) {
        char num[4];
        SDL_snprintf(num, sizeof num, "%d", m + 1);
        const int *b = r->oke[m];
        if (b[BREACH_BODY] >= 0)
            SDL_snprintf(out, n, s_mission(0x21), num, oke_kind_name(b[BREACH_BODY]));
        else if (b[BREACH_WEAPON] >= 0)
            SDL_snprintf(out, n, s_mission(0x22), num, name_at(WEAPON_NAMES, b[BREACH_WEAPON]));
        else if (b[BREACH_CPU] >= 0)
            SDL_snprintf(out, n, s_mission(0x23), num, name_at(CPU_NAMES, b[BREACH_CPU]));
        else if (b[BREACH_CHIP] >= 0)
            SDL_snprintf(out, n, s_mission(0x24), num, name_at(CHIP_NAMES, b[BREACH_CHIP]));
        else if (b[BREACH_LOAD] >= 0)
            SDL_snprintf(out, n, s_mission(0x25), num);
        else if (b[BREACH_KIND] >= 0)
            SDL_snprintf(out, n, s_mission(0x26), num, name_at(SETUP_NAMES, b[BREACH_KIND]));
        else
            continue;
        return;
    }
}

/* FUN_0881bb74 (the card checked against the mission's rules) and FUN_0881c25c
 * (Start Mission's state): no team, or one the player can't field (FUN_088846f0),
 * greys Start Mission with help 0x2F (0x30 in the early lessons); a team that breaks
 * the rules greys it with help 0x2E and the card's breach text on the help line;
 * else it is on, help 0x2E. Circle on it greyed only beeps (FUN_0881b328). */
static void mission_check(void)
{
    memset(&g.mis_breach, 0, sizeof g.mis_breach);
    g.mis_breach_text[0] = 0;
    bool lesson = mission_oke_is_lesson();
    bool breach = false;
    if (g.arena_team >= 0 && g.mis_rec >= 0) {
        breach = !team_rules_check_team(&g.mis_breach, g.arena_team, g.mis_reg);
        if (breach)
            mission_breach_text(&g.mis_breach, lesson, g.mis_breach_text, sizeof g.mis_breach_text);
    }
    if (g.arena_team < 0 || (breach && g.mis_breach.team[BREACH_UNUSED])) {
        g.mis_start_off = true;
        g.mis_start_help = lesson ? 0x30 : 0x2F;
    } else {
        g.mis_start_off = breach;
        g.mis_start_help = 0x2E;
    }
    for (int i = 0; i < g.mission.count; i++)
        if (g.mission.item[i].id == 1) {
            g.mission.item[i].disabled = g.mis_start_off;
            g.mission.item[i].help = g.mis_start_help;
        }
    static char last[0x240];
    char now[0x240];
    SDL_snprintf(now, sizeof now, "team %d, Start Mission %s (help 0x%X)%s%s", g.arena_team + 1,
                 g.mis_start_off ? "greyed" : "on", g.mis_start_help, g.mis_breach_text[0] ? ": " : "",
                 g.mis_breach_text);
    if (strcmp(now, last)) {
        SDL_strlcpy(last, now, sizeof last);
        for (char *c = now; *c; c++)
            if (*c == '\n')
                *c = ' ';
        SDL_Log("[battle-menu] mission rules: %s", now);
    }
}

static void open_mission(void)
{
    savedata_story_test_lesson(savedata_lesson_current()); /* the test option --story-oke */
    /* The card shows the save's mission team (FUN_08884880 -> +0x40C04) when it is a
     * team the player has (FUN_08884608); without Select Team on the menu (the
     * lessons' missions) Start Mission fights with it. */
    int t = savedata_mission_team();
    /* FUN_08884608: in Story Mode only its own teams count */
    g.arena_team = t >= 0 && t < savedata_teams_shown() && savedata_team_status(t) == 1 ? t : -1;
    g.team_cursor = g.arena_team >= 0 ? g.arena_team : 0;
    mission_screen_load(savedata_story_battle());
    if (g.mis_rec >= 0)
        mission_regulation(g.mis_rec, g.mis_reg);
    build_mission_menu();
    mission_check();
    push(SCR_MISSION);
    ui_menu_open(&g.mission);
    play_field(FIELD_MISSION);
}

static int update_mission(void)
{
    UiMenu *m = &g.mission;
    mission_check(); /* the team may have changed under Select Team */
    if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0 && m->item[m->cursor].disabled) {
        sound_se(SE_ERROR, 1.0f); /* FUN_0881b328: a greyed item (FUN_0881cd48(0xF)) */
    } else if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0) { /* FUN_0881b328 */
        sound_se(SE_DECIDE, 1.0f);
        UiMenuItem *it = &m->item[m->cursor];
        if (it->is_new) {
            for (int i = 0; i < 2; i++)
                if ((int)gamedata_word(MISSION_ITEMS + 4u * (uint32_t)i, (uint32_t)i) == it->id &&
                    savedata_menu_limit(MISSION_LIMIT + i) == 2)
                    savedata_set_menu_limit(MISSION_LIMIT + i, 1);
            it->is_new = false;
        }
        if (it->id == 0) { /* mode 2: the team cards */
            g.teams_for_mission = true;
            g.team_cursor = g.arena_team >= 0 ? g.arena_team : 0;
            push(SCR_TEAMS);
        } else { /* mode 6 (Start Mission is greyed while it can't start, mission_check) */
            g.ask_kind = ASK_MISSION;
            ui_ask_open(&g.ask, s_mission(0x27), s_test(31), s_test(32), 0);
            push(SCR_ASK);
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) { /* mode 7 */
        sound_se(SE_CANCEL, 1.0f);
        pop();
        back_to_select();
    }
    return 1;
}

/* CHelpWnd's colour (FUN_088ffe94): red for Start Mission's 0x2F-0x31 and the
 * breach text (FUN_0881e6f4). */
static int help_kind(void)
{
    if (top() == SCR_MISSION && g.mission.count && !g.message) {
        const UiMenuItem *it = &g.mission.item[g.mission.cursor];
        if (it->id == 1 && ((it->help >= 0x2F && it->help <= 0x31) || (it->help == 0x2E && g.mis_breach_text[0])))
            return UI_HELP_ERROR;
    }
    return UI_HELP_NORMAL;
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
            build_test_menu();
            build_field_menu();
            push(SCR_TEST);
            ui_menu_open(&g.test);
            battle_menu_field(0x33, 0);
            break;
        case 2: /* CBattleArenaFlow */
            open_arena();
            break;
        case 1: /* CBattleMissionFlow (FUN_08880bc4 kind 4) */
            if (m->item[m->cursor].disabled) /* only a sound (FUN_088829a0): the item's help stays */
                sound_se(SE_ERROR, 1.0f);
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
        open_mode_menu();
    }
    return 1;
}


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
 *   1: mode 4, 2: mode 5, 3: mode 6, 4: mode 0x13, 5: mode 8 and 7 (not ported, left out);
 *   6 Change Player Name: mode 9 (FUN_08ab5ac4), the keyboard on the name;
 *   8: mode 2 (FUN_08ab5224), the question design string 0x6A; yes ends the
 *      System Menu with 8 (FUN_08ab6908), which its caller takes as back to the title.
 * Cross leaves the System Menu (result 9). */
#define SYS_ITEMS 9
/* Backlight (id 5) sets the PSP screen's backlight time, which a PC doesn't have: the
 * port leaves it out of the menu (not native, docs/mod-features/no-backlight-item.md). */
#define SYS_BACKLIGHT 5
/* Installed Data (id 7, mode 0x16 on the PSP) copies the game's data to the memory
 * stick so it loads faster; the port reads the files from the PC's disk, so it is left
 * out too (the owner's choice, docs/mod-features/no-installed-data-item.md). */
#define SYS_INSTALLED_DATA 7
#define SYS_LIMIT LIMIT_SYSTEM
#define STR_ENTER_PLAYER_NAME 0x00437B1Cu /* "Enter Player Name" (0x08c3bb1c) */

static void build_system_menu(void)
{
    top_menu(&g.sys, 0);
    for (int id = 0; id < SYS_ITEMS; id++) {
        int state = savedata_menu_limit(SYS_LIMIT + id);
        if (!state || id == SYS_BACKLIGHT || id == SYS_INSTALLED_DATA)
            continue;
        UiMenuItem *it = ui_menu_add(&g.sys, design_string(0xA7 + id, 1), id, 0xB8 + id, PART_BF_MENB4, PART_BF_MENL4);
        if (it) {
            it->is_new = state == 2;
            it->guide = SYS_LIMIT + id + 1; /* FUN_0893b54c: FUN_0893c16c(7, id) */
        }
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
    bgm_custom_reset(); /* a new CSystemMngr */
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

/* Replay (mode 0x13, FUN_08ab7734): a popup beside the item (CPopupMenu at x 0x8C, the
 * item's row x 0x13 + 0x1A, 0x80 wide as the owner's PPSSPP shot measures it) with
 * Play Replay and the three movie conversions (design strings 0xD5-0xD8, help 0xD9 +
 * row). Play Replay opens Load Replay Data (mode 0x12, CReplayFileWnd); a replay it
 * reads plays at once (battle_menu_update returns 3) and the System Menu comes back
 * after it. The conversions (Convert to Low / S. / H. Res.) open the same list, then
 * the replay plays into a .avi movie (replay_movie.c). */
static void open_replay_popup(void)
{
    ui_popup_init(&g.replay_popup, 0x8C, g.sys.cursor * 0x13 + 0x1A, 0x80);
    for (int i = 0; i < 4; i++)
        ui_popup_add(&g.replay_popup, design_string(0xD5 + i, 1), 0xD9 + i);
    push(SCR_REPLAY);
}

static int update_replay_popup(void)
{
    int r = ui_popup_update(&g.replay_popup);
    if (r >= 0) {
        sound_se(SE_DECIDE, 1.0f);
        g.movie_quality = r - 1;
        if (r == 0)
            replay_files_open(false);
        else
            replay_files_open_convert();
        g.replay_files = true;
    } else if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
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

/* The port's mouse on the bars (docs/mod-features/mouse-menus.md). */
static int g_vol_bar;

static int update_sound(void)
{
    int row = g.vol_cursor, before = vol_value(row), hit, mx, my;
    if ((mouse_take(&g_vol_bar, &hit) || mouse_held(&g_vol_bar, false, &hit)) && hit < 3 && mouse_pos(&mx, &my)) {
        g.vol_cursor = hit; /* port: click or hold on a bar sets the value there */
        if (hit == row)
            vol_set(row, SDL_clamp(mx - (VOL_X + 0x60), 0, 0x80));
    } else if ((mouse_click(&g.vol_cursor, &hit) || mouse_hover(&g.vol_cursor, &hit)) && hit < 3) {
        g.vol_cursor = hit; /* port: point at a row */
    } else if (pad_pressed(PSP_CTRL_TRIANGLE) && row == 2) {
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
 * to the value's width; the key guide on the voice row. The bar is a
 * CCursorWnd without a picture (+0x84): colour 8, breathing. Its slide between rows
 * isn't ported. */
static void draw_sound(void)
{
    int x = VOL_X, y = g.vol_y;
    ui_frame(ui_part(0x9D), x, y, VOL_W, VOL_H, 12, 1.0f);
    ui_fill(x + 8, y + g.vol_cursor * 0x11 + 6, 0xFD, 0xD, ui_cursor_bar(&g.vol_cursor, true, ui_game_color(8, 0xFF)));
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
        mouse_target(&g.vol_cursor, row, x + 8, ry + 6, 0xFD, 0x11); /* port: mouse */
        mouse_target(&g_vol_bar, row, x + 0x5C, ry + 5, 0x88, 0xF);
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
        case 4: /* Replay: mode 0x13 */
            open_replay_popup();
            break;
        case 2: /* Sound Levels: mode 5 (FUN_08ab5450) */
            g.vol_cursor = 0;
            g.vol_y = m->cursor * 0x13 + 0x1A;
            push(SCR_SOUND);
            break;
        case 3: /* Customize Music: mode 6 (FUN_08ab54e0), Battle Mode only (help 0xCA) */
            bgm_custom_open();
            push(SCR_MUSIC);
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
        open_mode_menu();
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

/* The Test Program's popups and window, each opened on the current setting. */
static void open_side_popup(void)
{
    g.side_popup.cursor = 0; /* FUN_08824970: on Enemy, and no row marked */
    memset(g.side_popup.mark, 0, sizeof g.side_popup.mark);
}

static void open_damage(void)
{
    bool on[DAMAGE_ROWS]; /* FUN_088250cc: the window opens on CBattleParam's switches */
    for (int d = 0; d < DAMAGE_ROWS; d++)
        on[d] = savedata_test_damage(d);
    damage_wnd_open(&g.damage, 0x8C, UI_TITLE_H + 0x3B, on);
}

static void open_cond_popup(void)
{
    /* FUN_0882a5b8: the popup opens on the condition, marked */
    ui_popup_init(&g.cond_popup, 0x8C, UI_TITLE_H + 0x4E, 0x9E);
    for (int i = 0; i < 4; i++)
        ui_popup_add(&g.cond_popup, s_test(0x1B + i), 0x4B + i);
    g.cond_popup.cursor = savedata_test_condition();
    g.cond_popup.mark[g.cond_popup.cursor] = true;
}

/* FUN_08827c98's popups: Map Size (+0x90) at (0x8C, title + 0x15), 0x50 wide, strings
 * 14-16 (180 / 360 / 540 m, 0x08bd89d8); Barricade (+0x94) at (0x8C, title + 0x28),
 * 0x9E wide, strings 17-19. Each opens on the current value. */
static void open_field_popup(int id)
{
    g.field_popup_id = id;
    if (id == 1) {
        ui_popup_init(&g.field_popup, 0x8C, UI_TITLE_H + 0x15, 0x50);
        for (int i = 0; i < 3; i++)
            ui_popup_add(&g.field_popup, s_test(14 + i), 0x45);
        g.field_popup.cursor = map_size_index();
    } else {
        ui_popup_init(&g.field_popup, 0x8C, UI_TITLE_H + 0x28, 0x9E);
        for (int i = 0; i < 3; i++)
            ui_popup_add(&g.field_popup, s_test(17 + i), 0x46);
        g.field_popup.cursor = savedata_test_barricade();
        /* FUN_08829e58: the seconds the off-map window will open on, 5 when there is a
         * barricade now */
        g.off_map_start = num_wnd_off_map_start(g.field_popup.cursor, savedata_test_off_map());
    }
    g.field_popup.mark[g.field_popup.cursor] = true;
}

/* FUN_0882a0a0 (mode 0xD): the seconds a robot may stay off a map without a barricade,
 * 1-10 (0x08bd89ec / 0x08bd89f0), under the Barricade popup, which stays with Off lit. */
static void open_off_map(void)
{
    UiPopup *p = &g.field_popup;
    memset(p->mark, 0, sizeof p->mark);
    p->mark[0] = true;
    p->resting = true;
    num_wnd_open(&g.number, 0x8C, p->y + ui_popup_window_h(p) + 0xC, p->w, s_test(0x14), NUM_WND_UNIT_S, 1, 10, 1,
                 savedata_test_off_map());
}

/* FUN_0882a328 (mode 0xE): 30-300 s in tens (0x08bd89e4 / 0x08bd89e8). */
static void open_test_time(void)
{
    num_wnd_open(&g.number, 0x8C, UI_TITLE_H + 0x28, 0x50, NULL, NUM_WND_UNIT_S, 30, 300, 10, savedata_test_time());
}

static const char *net_test_refusal(void);

static int update_test(void)
{
    UiMenu *m = &g.test;
    if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        limit_seen(m, TEST_LIMIT + ui_menu_id(m));
        switch (ui_menu_id(m)) {
        case 0: /* FUN_08824970: the Enemy / Friend popup */
            open_side_popup();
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
            else if (g.net && net_test_refusal())
                g.message = net_test_refusal();
            else
                open_ask(false);
            break;
        case 2:
            open_test_time();
            push(SCR_TEST_TIME);
            break;
        case 3:
            open_damage();
            push(SCR_TEST_DAMAGE);
            break;
        case 4:
            open_cond_popup();
            push(SCR_TEST_COND);
            break;
        default:
            SDL_Log("[battle-menu] \"%s\" isn't ported", m->item[m->cursor].text ? m->item[m->cursor].text : "?");
            g.message = m->item[m->cursor].text;
            break;
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
        back_to_select();
    }
    return 1;
}

/* Select OKE to Test's strings (CBattleTestString): guide 0x2F / 0x30 with "Change
 * Team", help 0x41 / 0x43 / 0x42, the unregister question 0x25, the blank card 0x2C. */
static const char *s_test_id(int id) { return s_test(id); }
static const TeamMembersText k_test_members = {
    s_test_id, 0x2F, 0x30, 0x41, 0x43, 0x42, 0x25, 0x2C,
    0x26, 0x28, 0x29, 0x2B, 0x2D, 0x2E, 0x00466D38u, /* FUN_0882ae04 errors, FUN_0882a784 formats 0x26 (numbers 0x08c6ad38) */
};
/* Network Play (FUN_0882ae04 with FUN_089d297c): a second manual OKE of the same
 * player, on either team, is 0x2A. */
static const TeamMembersText k_test_members_net = {
    s_test_id, 0x2F, 0x30, 0x41, 0x43, 0x42, 0x25, 0x2C,
    0x26, 0x2A, 0x2A, 0x2B, 0x2D, 0x2E, 0x00466D38u,
};

static const TeamMembersText *test_members_text(void)
{
    return g.net ? &k_test_members_net : &k_test_members;
}

/* The popup (CPopupMenu at +0x78, made in FUN_08827c98: x 0x8C, 0x50 wide, Enemy and
 * Friend, strings 9 / 10, help 0x3F / 0x40). Its y is the title's height + 2
 * (FUN_0895ef4c). */
static int update_test_side(void)
{
    int r = ui_popup_update(&g.side_popup);
    if (r >= 0) {
        sound_se(SE_DECIDE, 1.0f);
        g.team_side = r; /* beginModeMember (FUN_08829970) on that team */
        team_members_open(BATTLE_TEAM(r), true, test_members_text());
        g.depth--; /* the popup closes */
        push(SCR_TEST_TEAM);
    } else if (r == -2) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
}

/* Mode 0xF (FUN_08826468): circle keeps the four switches in CBattleParam
 * (FUN_0887e23c), cross drops them. */
static int update_test_damage(float dt)
{
    int r = damage_wnd_update(&g.damage, dt);
    if (r == 1) {
        sound_se(SE_DECIDE, 1.0f);
        for (int d = 0; d < DAMAGE_ROWS; d++)
            savedata_set_test_damage(d, g.damage.on[d]);
        pop();
    } else if (r == 0) {
        sound_se(SE_CANCEL, 1.0f);
        pop();
    }
    return 1;
}

/* Mode 0xE (FUN_08826350): circle sets the test time (FUN_0887e2f8), cross drops it. */
static int update_test_time(float dt)
{
    int r = num_wnd_update(&g.number, dt);
    if (r < 0)
        return 1;
    sound_se(r ? SE_DECIDE : SE_CANCEL, 1.0f);
    if (r)
        savedata_set_test_time(g.number.value);
    pop();
    return 1;
}

/* Mode 0xD (FUN_08826238): circle sets the seconds (FUN_0887e338) and closes the popup
 * too; cross closes only this window, and the Barricade popup, now Off, is back. */
static int update_off_map(float dt)
{
    int r = num_wnd_update(&g.number, dt);
    if (r < 0)
        return 1;
    sound_se(r ? SE_DECIDE : SE_CANCEL, 1.0f);
    g.field_popup.resting = false;
    pop();
    if (r) {
        savedata_set_test_off_map(g.number.value);
        pop();
    }
    return 1;
}

/* Mode 0x10 (FUN_08826554): circle sets CBattleParam's condition (FUN_0887e1f4). */
static int update_test_cond(void)
{
    int r = ui_popup_update(&g.cond_popup);
    if (r >= 0) {
        sound_se(SE_DECIDE, 1.0f);
        savedata_set_test_condition(r);
        pop();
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
        sound_se(SE_DECIDE, 1.0f);
        open_field_popup(id);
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
        if (g.field_popup_id != 1 && r == 0) { /* Off: the seconds off the map */
            savedata_set_test_off_map(g.off_map_start); /* kept even if the window is left with cross */
            open_off_map();
            push(SCR_OFF_MAP);
            return 1;
        }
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
    if (g.net) /* Network Play: the host's save's stages, on every PC */
        return stage == STAGE_LIST - 1 || (g.net_ui.stages >> stage & 1u);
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
    /* port: a click on a picture moves the cursor to it; on the cursor's own picture
     * it chooses it (docs/mod-features/mouse-menus.md) */
    int hit;
    if (mouse_take(&g.stage_cursor, &hit) && hit < n) {
        if (hit == g.stage_cursor)
            mouse_confirm();
        else
            g.stage_cursor = hit;
    }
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

/* ---- the Battle Arena (CBattleArenaMngr, FUN_0880c944 / FUN_0880cdf0) ----
 * Its windows: the top menu (+0x54), the team card (+0x58, CTeamDataWnd type 2 lit at
 * (0xCC, 3)), the opponent's info (+0x60, CStageInfo-carrying CBattleArenaInfoWnd at x
 * 0xF4, bottom 0xE3, 0xED wide), the opponent's pictures (+0x64 at (4, 0x48), 0x10C x
 * 0x98), the opponent list (+0x68, CBattleArenaSelectWnd) and the team cards
 * (+0x6C). Mode 2 (FUN_0880da38) shows the menu, the card, the info and the pictures;
 * mode 3 (Select Opponent, FUN_0880df40) the list and the info in its tall form; mode
 * 4 (Select Team, FUN_0880e214) the team cards. */

static void arena_pics_close(void)
{
    for (int i = 0; i < 3; i++)
        if (g.pic[i]) {
            picture_release(g.pic[i]);
            g.pic[i] = NULL;
        }
    if (g.pic_set >= 0)
        fileset_close(g.pic_set);
    g.pic_set = g.pic_for = -1;
    g.pic_count = 0;
}

/* CBattleArenaFlow (FUN_08809e8c's loader) reads the file set "battlearena_b%02d"
 * ("_s%02d" for the Story Mode opponents) of the chosen opponent; its three
 * pictures, bar_NN_1..3 (sar_ for Story Mode), become the +0x64 window's slide show
 * (FUN_08964720 / FUN_089648a0 / FUN_08964bb4): the first fades in over 1/60 s, each
 * stays 3 s, then the next fades in over it in 1 s, round and round. The window is
 * shown once the set is in (FUN_0880a50c from the flow). */
static void arena_pics_update(float dt)
{
    if (g.pic_for != g.opponent) {
        arena_pics_close();
        bool b = g.opponent >= 50;
        int n = b ? g.opponent - 49 : g.opponent + 1;
        char name[32];
        snprintf(name, sizeof name, "battlearena_%c%02d", b ? 'b' : 's', n);
        g.pic_set = fileset_open(name, &g_default_heap, 0, 0);
        g.pic_for = g.opponent;
        if (g.pic_set < 0)
            SDL_Log("[battle-menu] OpenFileSet(\"%s\") failed: no opponent pictures", name);
        for (int i = 0; i < 3 && g.pic_set >= 0; i++) {
            char path[48];
            snprintf(path, sizeof path, "parts/bf/%car_%02d_%d.gim", b ? 'b' : 's', n, i + 1);
            if ((g.pic[g.pic_count] = picture_load(path)) != NULL)
                g.pic_count++;
        }
        g.pic_cur = 0;
        g.pic_prev = -1;
        g.pic_time = 0.0f;
        g.pic_fade = 1.0f / 60.0f;
        return;
    }
    if (g.pic_count == 0)
        return;
    g.pic_time += dt;
    if (g.pic_time >= g.pic_fade + 3.0f && g.pic_count > 1) {
        g.pic_prev = g.pic_cur;
        g.pic_cur = (g.pic_cur + 1) % g.pic_count;
        g.pic_time = 0.0f;
        g.pic_fade = 1.0f;
    }
}

static int update_arena(void)
{
    UiMenu *m = &g.arena;
    arena_pics_update(1.0f / 60.0f);
    if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0 && m->item[m->cursor].disabled) {
        sound_se(SE_ERROR, 1.0f); /* FUN_0880e414: only the sound */
    } else if (pad_pressed(PSP_CTRL_CIRCLE) && m->count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        limit_seen(m, ARENA_LIMIT + ui_menu_id(m));
        switch (ui_menu_id(m)) {
        case 0: { /* FUN_0880f1c8: the list opens on the chosen opponent */
            int at = 0, n = g.opp_count;
            for (int i = 0; i < n; i++)
                if (g.opp_ids[i] == g.opponent)
                    at = i;
            if (n < 13)
                g.opp_top = 0, g.opp_row = at;
            else if (at > n - 12)
                g.opp_top = n - 12, g.opp_row = at - (n - 12);
            else
                g.opp_top = at, g.opp_row = 0;
            ui_breath_set(&g.opp_breath, true); /* FUN_0880eb90: FUN_088b3cc0 starts it */
            push(SCR_OPPONENTS);
            break;
        }
        case 1: /* the Team Formation teams */
            if (g.net) { /* the room's teams (net_arena_teams) */
                int list[NET_ARENA_TEAMS], n = net_arena_teams(list);
                g.team_cursor = 0;
                for (int i = 0; i < n; i++)
                    if (list[i] == g.arena_team)
                        g.team_cursor = i;
                g.team_scroll = SDL_clamp(g.team_cursor, 0, SDL_max(n - TEAM_LIST_ROWS, 0));
                push(SCR_TEAMS);
                break;
            }
            g.team_cursor = g.arena_team >= 0 ? g.arena_team : SDL_max(team_menu_selected(), 0);
            if (g.team_cursor >= savedata_teams_shown())
                g.team_cursor = 0;
            g.team_scroll = SDL_clamp(g.team_cursor, 0, SDL_max(savedata_teams_shown() - TEAM_LIST_ROWS, 0));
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
        arena_pics_close();
        pop();
        back_to_select();
    }
    return 1;
}

#define TEAM_ROWS TEAM_LIST_ROWS

/* Network Play's Battle Arena: FUN_088845c4 / FUN_08884608 list the save's 16 teams
 * and then the two network teams (ExtTeamStart 0x10 + 0, + 1). The port lists only the
 * two room teams (NET_TEAM(0), NET_TEAM(1)), which every PC has; the host's own teams
 * live only on the host's PC (port choice, as the Test Program's cards in 6b). */
static int net_arena_teams(int out[NET_ARENA_TEAMS])
{
    for (int i = 0; i < NET_ARENA_TEAMS; i++)
        out[i] = NET_TEAM(i);
    return NET_ARENA_TEAMS;
}

/* The arena's Select Team: the 16 team cards (FUN_0880a51c lists every card the save
 * has in Battle Mode). A team must be the player's (status 1) and have an OKE
 * registered (team strings 0x1F and 0x49). */
static int update_teams(void)
{
    int list[NET_ARENA_TEAMS];
    const int *teams = g.net ? list : NULL;
    int count = g.net ? net_arena_teams(list) : savedata_teams_shown(); /* Story Mode: its own */
    int old_cursor = g.team_cursor;
    if (team_card_list_mouse_n(&g.team_cursor, count)) { /* the port's mouse */
        g.message = NULL;
    } else if (pad_repeat(PSP_CTRL_UP)) {
        g.team_cursor = g.team_cursor > 0 ? g.team_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? count - 1 : 0;
        g.message = NULL;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        g.team_cursor = g.team_cursor < count - 1 ? g.team_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.team_cursor;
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
        int team = teams ? teams[g.team_cursor] : g.team_cursor;
        int status = savedata_team_status(team);
        if (status != 1)
            g.message = status == 0 ? s_arena(37) : team_string(0x1F);
        else if (savedata_team_count(team) == 0)
            g.message = team_string(0x49);
        else {
            g.arena_team = team;
            if (g.teams_for_mission) /* FUN_088847f8: the save's mission team */
                savedata_set_mission_team(g.team_cursor);
            g.teams_for_mission = false; /* the mission's: back to its menu (FUN_0881b478) */
            arena_check();
            pop();
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.teams_for_mission = false;
        pop();
    }
    return 1;
}

/* CBattleArenaSelectWnd's input (FUN_0880f374): 12 rows in view; down moves the
 * cursor to row 11 and then scrolls, and from the last entry a fresh press goes back
 * to the first; up from the first a fresh press goes to the last. Circle chooses the
 * opponent under the cursor, cross leaves the chosen one as it was (FUN_0880b224). */
#define OPP_ROWS 12

static int opp_under_cursor(void)
{
    return g.opp_count ? g.opp_ids[g.opp_top + g.opp_row] : g.opponent;
}

static int update_opponents(void)
{
    ui_breath_step(&g.opp_breath, 1.0f / 60.0f);
    int old = g.opp_top + g.opp_row, n = g.opp_count, hit;
    if ((mouse_click(&g.opp_row, &hit) || mouse_hover(&g.opp_row, &hit)) && g.opp_top + hit < n) {
        g.opp_row = hit; /* the port's mouse: a row in view */
    } else if (pad_repeat(PSP_CTRL_UP)) {
        if (g.opp_top + g.opp_row < 1) {
            if (pad_trigger(PSP_CTRL_UP)) {
                int shown = SDL_min(OPP_ROWS, n);
                g.opp_row = shown - 1;
                g.opp_top = n - shown;
            }
        } else if (g.opp_row < 1)
            g.opp_top--;
        else
            g.opp_row--;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        if (g.opp_top + g.opp_row < n - 1) {
            if (g.opp_row > 10)
                g.opp_top++;
            else
                g.opp_row++;
        } else if (pad_trigger(PSP_CTRL_DOWN))
            g.opp_row = g.opp_top = 0;
    }
    if (g.opp_top + g.opp_row != old) {
        sound_se(SE_CURSOR, 1.0f);
        g.message = NULL;
    }
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        g.opponent = opp_under_cursor();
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
    if (g.net) { /* Network Play: the host's battle goes to every PC (PR 7a) */
        if (!g.net_host)
            return 1;
        if (g.ask_kind == ASK_ARENA)
            build_arena_battle();
        else
            build_test_battle(-1);
        netplay_battle_send_start(&g.setup, sizeof g.setup);
        SDL_Log("[battle-menu] Network Play: the host starts the battle");
        g.net_starting = true;
        return 2;
    }
    if (g.ask_kind == ASK_ARENA)
        build_arena_battle();
    else
        build_test_battle(-1);
    return 2;
}

/* The top menu's picture of the item under the cursor rises in (FUN_08a60530, from
 * FUN_08838468 when the menu comes on top and FUN_08838604 when the item changes):
 * over 0.25 s its height factor goes 0.9 -> 1 (it's drawn (1 - factor) x its height
 * lower) and its alpha 0.2 -> 1, both on the game's ease
 * start + (end - start) (1 + e^-k - e^(-k t / 0.25)), k = 8 for the height
 * (FUN_08a6070c) and 4 for the alpha (FUN_08805254). */
static float mode_pic_ease(float t, float from, float to, float k)
{
    const float len = 0.25f;
    if (t <= 0.0f)
        return from;
    if (t >= len)
        return to;
    return from + (to - from) * (1.0f + expf(-k) - expf(-k * t / len));
}

static void mode_pic_update(float dt)
{
    bool on_top = top() == SCR_MODE;
    if (on_top) {
        int id = g.mode.count > 0 ? g.mode.item[g.mode.cursor].id : -1;
        if (!g.mode_pic_on_top || id != g.mode_pic_id) {
            g.mode_pic_id = id;
            g.mode_pic_t = 0.0f;
        }
        g.mode_pic_t += dt; /* FUN_08a605f8 runs before the draw */
    }
    g.mode_pic_on_top = on_top;
}

/* The screen on top takes its step; every menu on the stack fades. */
static int update_stack(float dt)
{
    mode_pic_update(dt);
    for (int i = 0; i < g.depth; i++) {
        UiMenu *m = menu_of(g.stack[i]);
        if (m)
            ui_menu_update(m, dt);
        if (g.stack[i] == SCR_MISSION)
            mission_pics_update(dt);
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
    case SCR_TEST_DAMAGE: r = update_test_damage(dt); break;
    case SCR_TEST_COND: r = update_test_cond(); break;
    case SCR_FIELD: r = update_field(); break;
    case SCR_FIELD_POPUP: r = update_field_popup(); break;
    case SCR_OFF_MAP: r = update_off_map(dt); break;
    case SCR_TEST_TIME: r = update_test_time(dt); break;
    case SCR_STAGES: r = update_stages(); break;
    case SCR_ARENA: r = update_arena(); break;
    case SCR_OPPONENTS: r = update_opponents(); break;
    case SCR_ASK: r = update_ask(dt); break;
    case SCR_SYSTEM: r = update_system(); break;
    case SCR_SOUND: r = update_sound(); break;
    case SCR_MUSIC:
        if (!bgm_custom_update(dt))
            pop(); /* FUN_08ab6c4c: back to mode 1 */
        break;
    case SCR_LOAD_KIND: r = update_load_kind(); break;
    case SCR_REPLAY: r = update_replay_popup(); break;
    case SCR_TEAMS: r = update_teams(); break;
    case SCR_MISSION: r = update_mission(); break;
    case SCR_TEAMFORM:
        if (!team_menu_update(dt)) {
            pop();
            open_mode_menu();
        }
        break;
    case SCR_OKECONFIG: {
        int k = oke_menu_update(dt);
        if (k == 2) { /* Software Setup's Start Test Program: CSoftDesignFlow's own test */
            normalize_test();
            build_test_battle(g.soft_card);
            g.soft_card = -1;
            return 2;
        }
        if (!k) {
            pop();
            open_mode_menu();
        }
        break;
    }
    case SCR_SHOP:
        if (!shop_menu_update(dt)) {
            pop();
            open_mode_menu();
        }
        break;
    case SCR_MATCHMAKE: {
        int r = matchmake_update(dt);
        if (r == 2) { /* Start Match: the next battle (CMatchMakeFlow mode 3) */
            MatchBattle mb;
            if (match_progress_battle(&mb)) {
                build_match_battle(&mb);
                if (g.net && g.net_host) { /* every PC fights it (PR 7a's start) */
                    netplay_battle_send_start(&g.setup, sizeof g.setup);
                    SDL_Log("[battle-menu] Network Play: the host starts a Matchmaking battle");
                    g.net_starting = true;
                }
                return 2;
            }
            matchmake_battle_over(false); /* FUN_08949e6c failed: mode 5 goes on as stopped */
        } else if (!r) {
            pop();
            back_to_select();
        }
        break;
    }
    case SCR_LESSON:
        if (!lesson_screen_update(dt)) {
            pop();
            open_mode_menu(); /* the lessons add items */
        }
        break;
    case SCR_SCENE:
        if (!scene_update(dt)) {
            scene_stop();
            pop();
            if (g.scene_then_save) {
                g.scene_then_save = false;
                open_system_menu();
            }
            refresh_limits();
        }
        break;
    }
    return r;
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
    if (g.replay_files) {
        int r = replay_files_update(dt);
        if (r == REPLAY_FILES_RUNNING)
            return 1;
        g.replay_files = false;
        menu_title_reset(); /* the screen had its own band (FUN_0895ef54 with 1 clears) */
        if (r == REPLAY_FILES_LOADED && replay_files_loaded()) {
            replay_movie_choose(g.movie_quality, replay_files_hide_hud());
            g.movie_quality = -1;
            return 3;
        }
        return 1;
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
    if (g.reward.open) { /* the points dialog: circle or cross closes it */
        if (menu_of(top()))
            menu_of(top())->active = false; /* it has the keys */
        fade_menus(dt);
        if (pad_pressed(PSP_CTRL_CIRCLE) || pad_pressed(PSP_CTRL_CROSS)) {
            g.reward.open = false;
            sound_se(SE_CANCEL, 1.0f);
        } else {
            ui_ask_update(&g.reward, dt);
        }
        if (!g.reward.open) {
            g.reward_text[0] = 0;
            music_menu();
            after_battle_script();
        }
        return 1;
    }
    if (g.overlay) { /* a screen's hidden script (battle_menu_field) takes the input */
        battle_menu_field_update(dt);
        return 1;
    }
    if (g.net) {
        int r = update_net(dt);
        if (g.back_to_title) {
            SDL_Log("[battle-menu] Network Play over: back to the title");
            return 0;
        }
        if (r == 2)
            pad_set_released(false); /* in the battle every PC uses its own pad */
        return r == 2 ? 2 : 1;
    }
    int r = update_stack(dt);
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

/* The title bands (menu_title.c). The root is pushed after a clear: "Story Mode"
 * with colour 0 (CBriefingMngr FUN_08892c1c / FUN_08894c60) or "Battle Mode" with
 * colour 7, the trophy band (FUN_08838468). The sub-menus are pushed on it by
 * pushMenuTitle (CBattleTestMngr FUN_08826ad0, CBattleSelectMngr FUN_08883d90,
 * CBattleArenaMngr's own: colour 4, the fist band,
 * popping back when the title is already in the stack); the System Menu pushes
 * "System" with colour 6 (CSystemMngr FUN_08abaa14). */
/* The managers' FUN_0895ea0c screens (the lesson guide's "go back" mark): each sets
 * its own every frame it runs, whatever its sub-screen. */
static int guide_screen(void)
{
    int screen = GUIDE_SCREEN_HUB;
    for (int i = 0; i < g.depth; i++)
        switch (g.stack[i]) {
        case SCR_MODE: screen = GUIDE_SCREEN_HUB; break;            /* FUN_088938d4 */
        case SCR_SELECT: screen = GUIDE_SCREEN_BATTLE; break;       /* FUN_08882c34 */
        case SCR_TEST: screen = GUIDE_SCREEN_TEST; break;           /* FUN_0882b32c */
        case SCR_ARENA: screen = GUIDE_SCREEN_ARENA; break;         /* FUN_0880b888 */
        case SCR_MISSION: screen = GUIDE_SCREEN_MISSION; break;     /* FUN_0881ba4c */
        case SCR_SYSTEM: screen = GUIDE_SCREEN_SYSTEM; break;       /* FUN_08ab4c20 */
        default: break;
        }
    return screen;
}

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
        case SCR_OPPONENTS: out[n++] = (MenuTitle){s_arena(3), MTW_COLOR_BATTLE}; break; /* FUN_0880c440(3) */
        case SCR_TEAMS: /* FUN_0880c440(4), or the mission's "Select Team" (FUN_0881c754(3)) */
            out[n++] = (MenuTitle){g.teams_for_mission ? s_mission(3) : s_arena(4), MTW_COLOR_BATTLE};
            break;
        case SCR_MISSION: out[n++] = (MenuTitle){s_mission(2), MTW_COLOR_BATTLE}; break; /* FUN_0881c754(2) */
        case SCR_SYSTEM: out[n++] = (MenuTitle){gamedata_string(SYSTEM_TITLE), MTW_COLOR_LOUNGE}; break;
        default: break;
        }
    }
    return n;
}

static const char *help_text(void)
{
    if (g.net && !g.net_host && top() != SCR_SELECT) /* the host's help (the message too) */
        return g.net_ui.help[0] ? g.net_ui.help : NULL;
    if (g.message)
        return g.message;
    switch (top()) {
    case SCR_MODE: return s_mode(g.mode.item[g.mode.cursor].help);
    case SCR_SELECT: return g.select.count ? s_select(g.select.item[g.select.cursor].help) : NULL;
    case SCR_TEST: return s_test(g.test.item[g.test.cursor].help);
    case SCR_FIELD: return s_test(g.field.item[g.field.cursor].help);
    case SCR_ARENA: return s_arena(g.arena.item[g.arena.cursor].help);
    case SCR_MISSION: { /* FUN_0881e6f4's case 1: Start Mission on a team that breaks the
                         * rules shows the card's breach text */
        if (!g.mission.count)
            return NULL;
        const UiMenuItem *it = &g.mission.item[g.mission.cursor];
        if (it->id == 1 && it->help == 0x2E && g.mis_breach_text[0])
            return g.mis_breach_text;
        return s_mission(it->help);
    }
    case SCR_TEST_SIDE: return s_test(g.side_popup.help[g.side_popup.cursor]);
    case SCR_TEST_TEAM: return team_members_help();
    case SCR_TEST_DAMAGE: return s_test(0x47 + g.damage.row); /* FUN_08826828 mode 0xF */
    case SCR_TEST_COND: return s_test(g.cond_popup.help[g.cond_popup.cursor]);
    case SCR_STAGES: return s_test(68);
    case SCR_TEST_TIME: return s_test(g.test.item[g.test.cursor].help); /* FUN_08826828 modes 0xE, 0xD */
    case SCR_OFF_MAP:
    case SCR_FIELD_POPUP: return s_test(g.field_popup.help[g.field_popup.cursor]);
    case SCR_OPPONENTS: return arena_help(opp_under_cursor()); /* FUN_08808048 into +0x3C */
    case SCR_TEAMS: return g.teams_for_mission ? team_string(0x41) : s_arena(46); /* FUN_0880e834 */
    case SCR_SYSTEM: return design_string(g.sys.item[g.sys.cursor].help, 1);
    case SCR_SOUND: return design_string(0xCB + g.vol_cursor, 1);
    case SCR_MUSIC: return bgm_custom_help();
    case SCR_LOAD_KIND: return design_string(0xB9, 1);
    case SCR_REPLAY: return design_string(g.replay_popup.help[g.replay_popup.cursor], 1);
    case SCR_SCENE: return NULL;
    case SCR_LESSON: return NULL;
    default: return NULL;
    }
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

/* Mode 2 (the Battle Arena's info window, FUN_08b7bd10 at (+5, +0x78) of it) has no
 * frame: the picture at (+4, +4), the labels at its right + 0xE, the window 0x14
 * wider than the picture and "Barricade" (FUN_08aa8d00 / FUN_08aa8f2c). */
static void draw_stage_info(int x, int y, int stage, int mode, int metres, int barricade)
{
    TextStyle st = text_style(0, 6, 12, 12, 0, 0, 0xFF404040, 0); /* FUN_08aa8b68 / FUN_08aa8bd0 */
    Picture *size_pic = ui_part(stage_part(STAGE_RANDOM));        /* the size comes from 0x19's */
    int pw = size_pic ? picture_width(size_pic) : 128, ph = size_pic ? picture_height(size_pic) : 72;
    bool mode1 = mode == 1;
    int w = pw + ui_text_width(info_label(2), &st) + (mode == 2 ? 0x14 : 0xE);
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
    } else if (mode == 0) {
        frame_row(0x2E7, 0x2E8, x, y, w, 0, 9);
    }
    if (mode != 2) {
        for (int i = 0; i < rows; i++)
            frame_row(0x2E9, 0x2EA, x, y + top + 4 * i, w, 0, 4);
        frame_row(0x2EB, 0x2EC, x, y + top + 4 * rows, w, 2, 10);
    }
    ui_pic(ui_part(stage_part(stage)), x + 4, y + py, 1.0f, false);
    char size[16], temp[16];
    snprintf(size, sizeof size, "%d%s", metres, info_label(3));
    if (stage == STAGE_RANDOM)
        snprintf(temp, sizeof temp, "%s", info_label(8));
    else
        snprintf(temp, sizeof temp, "%d%s", (int)gamedata_word(STAGE_TEMPS + 0x10u * (uint32_t)stage, 0), info_label(4));
    const char *text[6] = {info_label(0), size, info_label(1), temp, info_label(2),
                           info_label(5 + SDL_clamp(barricade, 0, 2))};
    int lx = x + pw + (mode == 2 ? 0xE : 8), rx = x + w - 6, ty = y + py;
    for (int i = 0; i < 6; i++, ty += 12) {
        int tx = i & 1 ? rx - ui_text_width(text[i], &st) : lx;
        ui_text(text[i], &st, tx, ty, 1.0f);
    }
}

void battle_menu_draw_stage_info(int x, int y, int stage, bool mode1, int metres, int barricade)
{
    draw_stage_info(x, y, stage, mode1 ? 1 : 0, metres, barricade);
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
    draw_stage_info(2, 146, savedata_test_stage(), 0, savedata_test_map_size(), savedata_test_barricade());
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
        mouse_target(&g.stage_cursor, idx, x, y, pw, ph); /* port: mouse */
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

/* ---- the Battle Arena's windows ---- */

/* A strip of a picture across w: `l` and `r` pixels of its ends kept, the middle
 * stretched, the picture's first `h` rows (FUN_08ae3a50 / FUN_08ae3c14). */
static void three_slice(int part, int x, int y, int w, int h, int l, int r)
{
    Picture *p = ui_part(part);
    if (!p || w <= 0 || h <= 0)
        return;
    int pw = picture_width(p), sh = SDL_min(h, picture_height(p));
    picture_draw_ex(p, x, y, 0, l, h, 0, 0, l, sh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_ex(p, x + l, y, 0, w - l - r, h, l, 0, pw - l - r, sh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    picture_draw_ex(p, x + w - r, y, 0, r, h, pw - r, 0, r, sh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
}

/* FUN_08ae3c3c's (..., 0xC, 0xC, 2, 0): the same across, and down the picture's rows
 * over and over. bf_sw0c2 is a 64 x 8 texture with only its top 4 rows drawn in (the
 * edge lines and two stripes), so the rows repeated are the top half; reading the 2
 * as that is a guess that gives PPSSPP's unbroken edges and thin stripes. */
static void three_slice_tiled(int part, int x, int y, int w, int h, int l, int r)
{
    Picture *p = ui_part(part);
    if (!p || w <= 0 || h <= 0)
        return;
    int pw = picture_width(p), unit = SDL_max(picture_height(p) / 2, 1);
    for (int dy = 0; dy < h; dy += unit) {
        int rh = SDL_min(unit, h - dy);
        picture_draw_ex(p, x, y + dy, 0, l, rh, 0, 0, l, rh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
        picture_draw_ex(p, x + l, y + dy, 0, w - l - r, rh, l, 0, pw - l - r, rh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0,
                        0);
        picture_draw_ex(p, x + w - r, y + dy, 0, r, rh, pw - r, 0, r, rh, BLEND_ALPHA, 0xFFFFFFFF, 0, 0, 0, 0);
    }
}

/* The enemy OKEs' kinds and how many of each (FUN_08b7bc34: the first three, kinds
 * 0-0x24, in the order met). Returns the number of kinds. */
static int arena_kinds(int id, int kind[3], int count[3])
{
    int n = 0, total = SDL_min(arena_word(id, 4, 1), 3);
    for (int m = 0; m < total; m++) {
        int k = arena_kind(id, m), j = 0;
        if (k < 0 || k >= 0x25)
            continue;
        while (j < n && kind[j] != k)
            j++;
        if (j == n) {
            kind[n] = k;
            count[n++] = 0;
        }
        count[j]++;
    }
    return n;
}

#define OKE_NAMES 0x00480DACu /* 0x08c84dac: COkeName::Get (FUN_089f354c), 8 bytes a kind */

static const char *oke_kind_name(int kind)
{
    uint32_t p = gamedata_word(OKE_NAMES + 8u * (uint32_t)kind, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : "";
}

static const char *arena_info_str(int i)
{
    return table_string(ARENA_INFO_STR, i, 4);
}

/* The list stage a stage is shown as (CPresetStage, FUN_08a359a8): its map's. */
static int list_stage(int stage)
{
    if (stage < STAGE_LIST)
        return stage;
    int map = stage_map(stage);
    return map >= 0 && map < STAGE_RANDOM ? map : STAGE_RANDOM;
}

/* CBattleArenaInfoWnd (the CMissionInfoWnd base FUN_08962300 with the arena's
 * methods FUN_08b7ba30.. FUN_08b7c054): at x 0xF4 with its bottom at 0xE3, 0xED wide
 * (it runs off the screen's right). Mode 0 (the top menu) is as high as its rows
 * (FUN_089627c8 with the kinds + 3 rows); mode 1 (Select Opponent) is 0xD0 high
 * (FUN_08b7bdf4) and adds "Match Time" and the stage window (CStageInfoWnd mode 2 at
 * (+5, +0x78)). The frame: bf part 0x32 on top (0x1E high, ends 0xC / 0x12, 8 wider
 * than the window), 0xCD tiled down the middle, 0xCE at the bottom (0xC high)
 * (FUN_08962a90). The text (FUN_08962c80, styles FUN_08962ff4: font 0, 6, 12 x 12,
 * spacing 2): "BATTLE ARENA B%02d" (S for the Story Mode opponents, FUN_08b7ba30) at
 * (+8, +2) and the name at (+8, +0x11) in colour 0; from +0x24, rows 14 apart, the
 * labels (CBattleMissionString 0xF-0x11, colour 8) at +8 and the values in blue
 * (0xFFB2916B) at +0x50: the victory condition (0x12 + it), each enemy kind with its
 * count ("x1".."x3", 0x18 + n) at the value width's end - 24, the map's name; then
 * "Match Time" / "%s seconds" (mode 1), and "Victory Points" with the points, less a
 * third for each medal already won (FUN_08b7ba94), at +0x78 (mode 1 at +0x6A). The
 * medal won so far (parts 0xF0 bronze, 0xEF silver, 0xEE gold) at (+200, -2). */
#define INFO_X 0xF4
#define INFO_BOTTOM 0xE3
#define INFO_W 0xED

static void draw_arena_info(int id, bool select)
{
    int kind[3], count[3], kinds = arena_kinds(id, kind, count);
    int h;
    if (select)
        h = 0xD0;
    else {
        int n = kinds + 3, u = (n * 12 + (n - 1) * 2 + 7) / 2; /* FUN_089627c8 */
        h = u * 2 + (u % 2 == 0 ? 2 : 0) + 0x2A;
    }
    int x = INFO_X, y = INFO_BOTTOM - h, w = INFO_W;
    three_slice(0x32, x, y, w + 8, 0x1E, 0xC, 0x12);
    three_slice_tiled(0xCD, x, y + 0x1E, w, h - 0x2A, 0xC, 0xC);
    three_slice(0xCE, x, y + h - 0xC, w, 0xC, 0xC, 0xC);
    TextStyle title = text_style(0, 6, 12, 12, 0, 2, ui_game_color(0, 0xFF), 0);
    TextStyle label = text_style(0, 6, 12, 12, 0, 2, ui_game_color(8, 0xFF), 0);
    TextStyle value = text_style(0, 6, 12, 12, 0, 2, 0xFFB2916Bu, 0); /* FUN_08962ff4 */
    char text[64];
    snprintf(text, sizeof text, table_string(ARENA_TITLE_S, id < 50 ? 0 : 1, 2), id < 50 ? id + 1 : id - 0x31);
    ui_text(text, &title, x + 8, y + 2, 1.0f);
    const char *name = arena_name(id);
    ui_text(name ? name : "", &title, x + 8, y + 0x11, 1.0f);
    int vx = x + 0x50, cx = vx + (w - 0x58) - 2 * 12, ry = y + 0x24;
    ui_text(s_mission(0xF), &label, x + 8, ry, 1.0f);
    ui_text(s_mission(0x12 + arena_condition(id)), &value, vx, ry, 1.0f);
    ry += 14;
    if (kinds > 0) {
        ui_text(s_mission(0x10), &label, x + 8, ry, 1.0f);
        for (int k = 0; k < kinds; k++, ry += 14) {
            ui_text(oke_kind_name(kind[k]), &value, vx, ry, 1.0f);
            ui_text(s_mission(0x18 + count[k]), &value, cx, ry, 1.0f);
        }
    }
    int stage = list_stage(arena_word(id, 0, 75));
    ui_text(s_mission(0x11), &label, x + 8, ry, 1.0f);
    const char *map = s_stage(stage);
    ui_text(map ? map : "", &value, vx, ry, 1.0f);
    ry += 14;
    char num[16];
    if (select) {
        ui_text(arena_info_str(0), &label, x + 8, ry, 1.0f);
        snprintf(num, sizeof num, "%d", arena_time(id));
        snprintf(text, sizeof text, arena_info_str(1), num);
        ui_text(text, &value, vx, ry, 1.0f);
        ry = y + 0x6A;
    }
    int result = savedata_arena_result(id);
    ui_text(arena_info_str(2), &label, x + 8, ry, 1.0f);
    snprintf(num, sizeof num, "%d", arena_points(id) * (3 - SDL_clamp(result, 0, 3)) / 3);
    snprintf(text, sizeof text, arena_info_str(3), num);
    ui_text(text, &value, x + 0x78, ry, 1.0f);
    if (result >= 1 && result <= 3)
        ui_pic(ui_part(0xF1 - result), x + 200, y - 2, 1.0f, false);
    if (select)
        draw_stage_info(x + 5, y + 0x78, stage, 2, arena_map_size(id), arena_barricade(id));
}

/* ---- the mission screen's windows (CBattleMissionMngr, see open_mission) ---- */

static const char *name_at(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : "";
}

static int mission_word(int rec, uint32_t off, int fallback)
{
    return (int)gamedata_word(MISSION_RECORDS + MISSION_STRIDE * (uint32_t)rec + off, (uint32_t)fallback);
}

/* One group of CMissionRegulationWnd (FUN_08963504 .. FUN_089638b8): of the items
 * first..last-1, when fewer than `few` are allowed the allowed ones are listed under
 * "Available ..." (label + 1), else the banned ones under "Banned ..." (label); at most
 * `max` either way. */
static void mission_rule_group(int rec, int g_i, int label, uint32_t off, int first, int last, int few, int max,
                               uint32_t names)
{
    int allowed = 0;
    for (int i = first; i < last; i++)
        allowed += mission_word(rec, off + 4u * (uint32_t)i, 1) != 0;
    bool list_allowed = allowed < few;
    g.mis_rule[g_i].label = list_allowed ? label + 1 : label;
    g.mis_rule[g_i].n = 0;
    for (int i = first; i < last && g.mis_rule[g_i].n < max; i++)
        if ((mission_word(rec, off + 4u * (uint32_t)i, 1) != 0) == list_allowed)
            g.mis_rule[g_i].val[g.mis_rule[g_i].n++] =
                names == OKE_NAMES ? oke_kind_name(i) : name_at(names, i);
}

/* Read what the windows show for mission record `rec` (CBattleMissionDataBase
 * FUN_08836ed4 into CBattleSettingInfo): the stage (+0), the enemies (+8, their designs
 * at +0xC + 0x40 n), the victory condition (+0x11C), and the rules: the OKE kinds
 * (+0x138, 0x25 words), the weapons (+0x1CC, 0x3C), the CPUs (+0x2C0, 8), the chips
 * (+0x2E0, 0x36) and the setup (+0x3B8, 0 = Manual banned). */
static void mission_screen_load(int rec)
{
    g.mis_rec = rec >= 0 && rec < MISSION_COUNT ? rec : -1;
    g.mis_kinds = 0;
    g.mis_rule_rows = 0;
    memset(g.mis_rule, 0, sizeof g.mis_rule);
    g.mis_pic_cur = 0;
    g.mis_pic_prev = -1;
    g.mis_pic_time = 0.0f;
    g.mis_pic_fade = 1.0f / 60.0f; /* the first picture fades in over 1/60 s (0x08c04844) */
    g.mis_pic_n = 0;
    if (g.mis_rec < 0)
        return;
    /* CMissionInfoWnd's enemies (FUN_0896291c): the first three loaded OKEs' body kinds
     * (hardware +0x240), each kind once in the order met, with how many. */
    int n = SDL_min(mission_word(rec, 8, 0), 3);
    for (int m = 0; m < n; m++) {
        char path[0x41];
        snprintf(path, sizeof path, "%s", gamedata_string(MISSION_RECORDS + MISSION_STRIDE * (uint32_t)rec + 0xC +
                                                          0x40u * (uint32_t)m));
        static OkeDataBase oke;
        if (!path[0] || fileio_read_file(path, &oke, sizeof oke) < (int32_t)sizeof oke)
            continue;
        int32_t k;
        memcpy(&k, oke.hardware + 0x240, sizeof k); /* FUN_089ed210 */
        if (k < 0 || k >= 0x25)
            continue;
        int j = 0;
        while (j < g.mis_kinds && g.mis_kind[j] != k)
            j++;
        if (j == g.mis_kinds) {
            g.mis_kind[j] = k;
            g.mis_kcount[g.mis_kinds++] = 0;
        }
        g.mis_kcount[j]++;
    }
    /* CMissionRegulationWnd (FUN_0896349c). */
    mission_rule_group(rec, 0, 5, 0x138, 0, 0x25, 0x12, 5, OKE_NAMES);
    mission_rule_group(rec, 1, 7, 0x1CC, 1, 0x3C, 0x1E, 9, WEAPON_NAMES);
    mission_rule_group(rec, 2, 9, 0x2C0, 0, 8, 4, 4, CPU_NAMES);
    mission_rule_group(rec, 3, 0xB, 0x2E0, 1, 0x35, 0x1A, 4, CHIP_NAMES);
    g.mis_rule[4].label = 0xD; /* FUN_089639f4: Manual banned */
    if (mission_word(rec, 0x3B8, 1) == 0) {
        g.mis_rule[4].val[0] = name_at(SETUP_NAMES, 1);
        g.mis_rule[4].n = 1;
    }
    /* FUN_08963a44: at most 9 rows, the longest list losing one first. */
    for (;;) {
        int total = 0, big = 0;
        for (int i = 0; i < 5; i++) {
            total += g.mis_rule[i].n;
            if (g.mis_rule[i].n > g.mis_rule[big].n)
                big = i;
        }
        g.mis_rule_rows = total;
        if (total <= 9)
            break;
        g.mis_rule[big].n--;
    }
    /* The pictures window (FUN_08964720): the stage's entry of the table the game fills
     * at start-up (code at 0x089650b0): stages 26-174, three parts each, from 0xF4 on
     * (ms_1_1.. for the lessons' and missions' stages). */
    int stage = mission_word(rec, 0, -1);
    if (stage >= 26 && stage < 0xAF)
        g.mis_pic_n = 3;
    char enemies[128] = "";
    for (int k = 0; k < g.mis_kinds; k++)
        SDL_snprintf(enemies + strlen(enemies), sizeof enemies - strlen(enemies), "%s%s %s", k ? ", " : "",
                     oke_kind_name(g.mis_kind[k]), s_mission(0x18 + g.mis_kcount[k]));
    SDL_Log("[battle-menu] mission screen: record %d (%s), %s; enemies %s; map %s; %d rule rows; pictures %s", rec,
            table_string(MISSION_NAMES, rec, MISSION_COUNT), s_mission(0x12 + SDL_clamp(mission_word(rec, 0x11C, 4), 0, 6)),
            enemies, s_stage(list_stage(stage)), g.mis_rule_rows,
            g.mis_pic_n ? name_at(0x00475468u, 0xF4 + 3 * (stage - 26)) : "none"); /* the parts names (ui.c) */
}

/* The pictures' slide show (FUN_089648a0): each stays 3 s (0x08c0484c), then the next
 * fades in over it in 1 s (0x08c04848), round and round. */
static void mission_pics_update(float dt)
{
    if (g.mis_pic_n == 0)
        return;
    g.mis_pic_time += dt;
    if (g.mis_pic_time >= g.mis_pic_fade + 3.0f && g.mis_pic_n > 1) {
        g.mis_pic_prev = g.mis_pic_cur;
        g.mis_pic_cur = (g.mis_pic_cur + 1) % g.mis_pic_n;
        g.mis_pic_time = 0.0f;
        g.mis_pic_fade = 1.0f;
    }
}

static void draw_mission_pictures(void)
{
    if (g.mis_rec < 0 || g.mis_pic_n == 0)
        return;
    int first = 0xF4 + 3 * (mission_word(g.mis_rec, 0, 26) - 26);
    float a = g.mis_pic_fade > 0.0f ? SDL_min(g.mis_pic_time / g.mis_pic_fade, 1.0f) : 1.0f;
    int list[2] = {g.mis_pic_prev >= 0 && a < 1.0f ? g.mis_pic_prev : -1, g.mis_pic_cur};
    float alpha[2] = {1.0f, a};
    for (int i = 0; i < 2; i++) {
        Picture *p = list[i] >= 0 ? ui_part(first + list[i]) : NULL;
        if (!p)
            continue;
        uint32_t c = (uint32_t)(alpha[i] * 255.0f) << 24 | 0xFFFFFF;
        picture_draw_ex(p, 4, 0x48, 0, 0x10C, 0x98, 0, 0, picture_width(p), picture_height(p), BLEND_ALPHA, c, 0, 0, 0,
                        0);
    }
}

/* CMissionInfoWnd itself (FUN_08962300, draw FUN_08962630 / FUN_08962a90 /
 * FUN_08962c80): the Battle Arena's window without its points: "MISSION%02d" with the
 * mission word + 1 (FUN_089626dc), the mission's name, then "Conditions", "Enemy Info"
 * (each kind with "x1".."x3") and "Map". As high as its rows (FUN_089627c8 with the
 * kinds + 2); drawn only with an enemy. */
static void draw_mission_info(void)
{
    if (g.mis_rec < 0 || g.mis_kinds == 0)
        return;
    int n = g.mis_kinds + 2, u = (n * 12 + (n - 1) * 2 + 7) / 2;
    int h = u * 2 + (u % 2 == 0 ? 2 : 0) + 0x2A;
    int x = INFO_X, y = INFO_BOTTOM - h, w = INFO_W;
    three_slice(0x32, x, y, w + 8, 0x1E, 0xC, 0x12);
    three_slice_tiled(0xCD, x, y + 0x1E, w, h - 0x2A, 0xC, 0xC);
    three_slice(0xCE, x, y + h - 0xC, w, 0xC, 0xC, 0xC);
    TextStyle title = text_style(0, 6, 12, 12, 0, 2, ui_game_color(0, 0xFF), 0);
    TextStyle label = text_style(0, 6, 12, 12, 0, 2, ui_game_color(8, 0xFF), 0);
    TextStyle value = text_style(0, 6, 12, 12, 0, 2, 0xFFB2916Bu, 0); /* FUN_08962ff4 */
    char text[64];
    snprintf(text, sizeof text, name_at(MISSION_TITLE, 0), g.mis_rec + 1);
    ui_text(text, &title, x + 8, y + 2, 1.0f);
    const char *name = table_string(MISSION_NAMES, g.mis_rec, MISSION_COUNT);
    ui_text(name ? name : "", &title, x + 8, y + 0x11, 1.0f);
    int vx = x + 0x50, cx = vx + (w - 0x58) - 2 * 12, ry = y + 0x24;
    ui_text(s_mission(0xF), &label, x + 8, ry, 1.0f);
    ui_text(s_mission(0x12 + SDL_clamp(mission_word(g.mis_rec, 0x11C, 4), 0, 6)), &value, vx, ry, 1.0f);
    ry += 14;
    ui_text(s_mission(0x10), &label, x + 8, ry, 1.0f);
    for (int k = 0; k < g.mis_kinds; k++, ry += 14) {
        ui_text(oke_kind_name(g.mis_kind[k]), &value, vx, ry, 1.0f);
        ui_text(s_mission(0x18 + g.mis_kcount[k]), &value, cx, ry, 1.0f);
    }
    ui_text(s_mission(0x11), &label, x + 8, ry, 1.0f);
    const char *map = s_stage(list_stage(mission_word(g.mis_rec, 0, 75)));
    ui_text(map ? map : "", &value, vx, ry, 1.0f);
}

/* CMissionRegulationWnd (FUN_089630b8, draw FUN_089633e0 / FUN_08963b58 /
 * FUN_08963e3c) at x 7 with its bottom at 0xE3, 0xED wide, as high as its rows
 * (FUN_08963d44: rows 12 high, 2 apart, + 0x15): bf parts 0xCF on top (9 high), 0xD2
 * down the middle, 0xD3 at the bottom (0xC high). Each group's label (colour 8) at
 * (+8, the group's first row), its items in blue at +100, rows 14 apart from +9.
 * Drawn only when a rule lists something. */
static void draw_mission_rules(void)
{
    if (g.mis_rec < 0 || g.mis_rule_rows == 0)
        return;
    int n = g.mis_rule_rows, u = (n * 12 + (n - 1) * 2 + 1) / 2;
    int h = u * 2 + (u % 2 == 0 ? 2 : 0) + 0x15;
    int x = 7, y = INFO_BOTTOM - h, w = INFO_W;
    three_slice(0xCF, x, y, w, 9, 0xC, 0xC);
    three_slice_tiled(0xD2, x, y + 9, w, h - 0x15, 0xC, 0xC);
    three_slice(0xD3, x, y + h - 0xC, w, 0xC, 0xC, 0xC);
    TextStyle label = text_style(0, 6, 12, 12, 0, 2, ui_game_color(8, 0xFF), 0);
    TextStyle value = text_style(0, 6, 12, 12, 0, 2, 0xFFB2916Bu, 0); /* FUN_08964324's */
    int ry = y + 9;
    for (int i = 0; i < 5; i++) {
        if (g.mis_rule[i].n <= 0)
            continue;
        ui_text(s_mission(g.mis_rule[i].label), &label, x + 8, ry, 1.0f);
        for (int r = 0; r < g.mis_rule[i].n; r++, ry += 14)
            ui_text(g.mis_rule[i].val[r], &value, x + 100, ry, 1.0f);
    }
}

/* The whole screen; with the team cards over it (mode 2) only the pictures and the
 * menu stay (FUN_0881df0c hides the card, the rules and the info). */
static void draw_mission_screen(bool all)
{
    draw_mission_pictures();
    if (all) {
        team_card_draw(g.arena_team, g.arena_team >= 0 ? g.arena_team + 1 : 0, TEAM_CARD_TOP, 0xCC, 3, true);
        draw_mission_rules();
        draw_mission_info();
    }
    ui_menu_draw(&g.mission);
}

/* CBattleArenaSelectWnd (FUN_0880eb90, placed by FUN_0880ed88, drawn by
 * FUN_0880f104 / FUN_0880f71c): at (2, the title's bottom), 0xB4 x 0xCD, framed with
 * bf part 0x9B (left 0x12, top / right / bottom 8 kept); the rows 16 apart from +8,
 * the names at +0xD in colour 8 (font 0, 6, 12 x 12, spacing 4), clipped to
 * (0, +6, 0xB4, 0xBF); the cursor (a CCtrl cursor, +0x298) a 0xA8 x 0xC bar at
 * (+8, row) with the name on it in colour 0 (stencil passes); the row of the opponent
 * already chosen, when the cursor isn't on it, a bar of colour 10 (0xBFBFBF); the
 * cursor is the CCursorWnd's colour 8 (0x3F3F3F, FUN_088b3c6c) at a breathing alpha
 * (0.7 .. 1, FUN_088b4e84; PPSSPP's measured 0x6D6D6D is colour 8 at about 0.75); the medal won (parts 0xF3 bronze, 0xF2 silver, 0xF1
 * gold) at (+0xA0, row - 1); the scroll bar (part 0x42) at (+0xB4, 0), 0xCD high,
 * when there are 13 or more. Its slides (1/12 s) aren't ported. */
#define OPP_X 2
#define OPP_Y 0x18
#define OPP_W 0xB4
#define OPP_H 0xCD

static void frame4(int part, int x, int y, int w, int h, int l, int t, int r, int b)
{
    Picture *p = ui_part(part);
    if (!p)
        return;
    int pw = picture_width(p), ph = picture_height(p);
    int xs[3] = {x, x + l, x + w - r}, ws[3] = {l, w - l - r, r};
    int ys[3] = {y, y + t, y + h - b}, hs[3] = {t, h - t - b, b};
    int us[3] = {0, l, pw - r}, uw[3] = {l, pw - l - r, r};
    int vs[3] = {0, t, ph - b}, vh[3] = {t, ph - t - b, b};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            if (ws[i] > 0 && hs[j] > 0)
                picture_draw_ex(p, xs[i], ys[j], 0, ws[i], hs[j], us[i], vs[j], uw[i], vh[j], BLEND_ALPHA, 0xFFFFFFFF,
                                0, 0, 0, 0);
}

static void draw_opponent_list(void)
{
    int x = OPP_X, y = OPP_Y;
    frame4(0x9B, x, y, OPP_W, OPP_H, 0x12, 8, 8, 8);
    TextStyle normal = text_style(0, 6, 12, 12, 0, 4, ui_game_color(8, 0xFF), 0);
    TextStyle on = text_style(0, 6, 12, 12, 0, 4, ui_game_color(0, 0xFF), 0);
    for (int r = 0; r < OPP_ROWS && g.opp_top + r < g.opp_count; r++) {
        int id = g.opp_ids[g.opp_top + r], ry = y + 8 + r * 16;
        bool cur = r == g.opp_row;
        mouse_target(&g.opp_row, r, x + 8, ry - 2, 0xA8, 16); /* the port's mouse */
        if (cur)
            ui_fill(x + 8, ry, 0xA8, 0xC, ui_breath_bar(&g.opp_breath, ui_game_color(8, 0xFF)));
        else if (id == g.opponent)
            ui_fill(x + 8, ry, 0xA8, 0xC, ui_game_color(10, 0xFF));
        const char *name = arena_name(id);
        ui_text(name ? name : "", cur ? &on : &normal, x + 0xD, ry, 1.0f);
        int result = savedata_arena_result(id);
        if (result >= 1 && result <= 3)
            ui_pic(ui_part(0xF4 - result), x + 0xA0, ry - 1, 1.0f, false);
    }
    if (g.opp_count >= 13)
        ui_scroll_bar(x + OPP_W, y, OPP_H, g.opp_count, OPP_ROWS, g.opp_top);
}

/* The +0x64 window: the opponent's picture, stretched to 0x10C x 0x98 at (4, 0x48),
 * the next one fading in over it (FUN_08964bb4 / FUN_08964ef0). */
static void draw_arena_pictures(void)
{
    if (g.pic_count == 0)
        return;
    float a = g.pic_fade > 0.0f ? SDL_min(g.pic_time / g.pic_fade, 1.0f) : 1.0f;
    Picture *list[2] = {g.pic_prev >= 0 && a < 1.0f ? g.pic[g.pic_prev] : NULL, g.pic[g.pic_cur]};
    float alpha[2] = {1.0f, a};
    for (int i = 0; i < 2; i++) {
        Picture *p = list[i];
        if (!p)
            continue;
        uint32_t c = (uint32_t)(alpha[i] * 255.0f) << 24 | 0xFFFFFF;
        picture_draw_ex(p, 4, 0x48, 0, 0x10C, 0x98, 0, 0, picture_width(p), picture_height(p), BLEND_ALPHA, c, 0, 0, 0,
                        0);
    }
}

/* The top menu's team card (+0x58: CTeamDataWnd type 2, lit, at (0xCC, 3)) with the
 * chosen team, its place in the team list as its number (FUN_0880b9b0); no team
 * empties it (FUN_08ad25cc). */
static void draw_arena_team(void)
{
    if (g.arena_team >= NET_TEAM(0)) /* a room's team: 17 and on, after the 16 */
        team_card_draw(g.arena_team, SAVE_TEAMS + 1 + g.arena_team - NET_TEAM(0), TEAM_CARD_TOP, 0xCC, 3, true);
    else if (g.arena_team >= 0)
        team_card_draw(g.arena_team, g.arena_team + 1, TEAM_CARD_TOP, 0xCC, 3, true);
    else
        team_card_draw(-1, 0, TEAM_CARD_TOP, 0xCC, 3, true);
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

/* CVictoryPointWnd (FUN_0885e0c4, FUN_0885e1d8, draw FUN_0885e358): the stripe
 * window at (0x1E0 - 0xAA, 2), "Victory Points" (CBattleModeMngr string 0x28) at
 * (+10, +9), the points in 5 number cells with the P unit at (+0x60, +9). The Shop
 * has the same window at the same place (CShopMngr +0x6E4, FUN_08a73798). */
int battle_menu_player_team(void)
{
    return g.launched == LAUNCH_MATCH ? g.match_team : g.arena_team;
}

void battle_menu_draw_vp(void)
{
    int vx = 0x1E0 - VP_W, vy = 2;
    ui_five_piece(PART_SW0T0, vx, vy, VP_W, VP_H);
    TextStyle vp = text_style(0, 6, 12, 12, 0, 4, ui_game_color(8, 0xFF), 0);
    ui_text(s_mode(0x28), &vp, vx + 10, vy + 9, 1.0f);
    NumericStyle num = numeric_style(5, 0);
    numeric_draw(&num, (float)savedata_money(), 0, NUM_UNIT_P, vx + 0x60, vy + 9, 1.0f);
}

static void draw_select_records(void)
{
    battle_menu_draw_vp();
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
         * FUN_08894c60), rising in (mode_pic_update). */
        int id = g.mode.item[g.mode.cursor].id;
        Picture *pic = ui_part(PART_BF_TTL1_PIC + id);
        if (is_top && pic) {
            float rise = mode_pic_ease(g.mode_pic_t, 0.9f, 1.0f, 8.0f);
            float alpha = mode_pic_ease(g.mode_pic_t, 0.2f, 1.0f, 4.0f);
            ui_pic(pic, 0x1D6 - 0x120, 10 + (int)((float)picture_height(pic) * (1.0f - rise)), alpha, false);
        }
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
    case SCR_TEST_DAMAGE: {
        const char *labels[DAMAGE_ROWS] = {s_test(0x15), s_test(0x16), s_test(0x17), s_test(0x18)};
        damage_wnd_draw(&g.damage, labels, s_test(0x19), s_test(0x1A));
        break;
    }
    case SCR_TEST_COND:
        ui_popup_draw(&g.cond_popup);
        break;
    case SCR_TEST_TEAM:
        team_members_draw(test_team_card);
        break;
    case SCR_FIELD:
        ui_menu_draw(&g.field);
        draw_stage_info(210, 80, savedata_test_stage(), 1, savedata_test_map_size(),
                        savedata_test_barricade()); /* CBattleInfoWnd mode 1 */
        break;
    case SCR_FIELD_POPUP:
        ui_popup_draw(&g.field_popup);
        if (top() == SCR_FIELD_POPUP && g.field_popup_id == 2 && g.field_popup.cursor == 0) {
            /* FUN_0882b7e8, mode 0xC: "Input Off-Map Time Limit" while the cursor is on Off */
            TextStyle kst = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
            key_guide_draw(s_test(0x38), ui_part(0xE0), &kst, 1, 0xCE, 1.0f);
        }
        break;
    case SCR_OFF_MAP:
    case SCR_TEST_TIME:
        num_wnd_draw(&g.number);
        break;
    case SCR_STAGES:
        draw_stage_row();
        break;
    case SCR_ARENA:
        if (top() == SCR_OPPONENTS || top() == SCR_TEAMS)
            break; /* modes 3 and 4 show their own windows only */
        draw_arena_pictures();
        ui_menu_draw(&g.arena);
        draw_arena_team();
        draw_arena_info(g.opponent, false);
        break;
    case SCR_OPPONENTS:
        draw_opponent_list();
        draw_arena_info(opp_under_cursor(), true);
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
    case SCR_MUSIC:
        bgm_custom_draw();
        break;
    case SCR_LOAD_KIND:
        ui_popup_draw(&g.load_popup);
        break;
    case SCR_REPLAY:
        ui_popup_draw(&g.replay_popup);
        break;
    case SCR_TEAMS:
        if (g.net) {
            int list[NET_ARENA_TEAMS], n = net_arena_teams(list);
            team_card_list_draw_teams(list, n, SAVE_TEAMS + 1, g.team_cursor, g.team_scroll, true);
        } else {
            team_card_list_draw(g.team_cursor, g.team_scroll, true); /* FUN_0880a51c's list (+0x6C) */
        }
        break;
    case SCR_MISSION:
        draw_mission_screen(top() != SCR_TEAMS);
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
    if (g.replay_files && !replay_files_notice_open()) { /* Load Replay Data, alone on the background (owner's shot) */
        replay_files_draw();
        return;
    }
    /* Only the latest titled screen and what's pushed on it are drawn. */
    int from = 0;
    for (int i = 0; i < g.depth; i++)
        if (g.stack[i] == SCR_MODE || g.stack[i] == SCR_SELECT || g.stack[i] == SCR_TEST ||
            g.stack[i] == SCR_ARENA || g.stack[i] == SCR_SYSTEM || g.stack[i] == SCR_TEST_TEAM ||
            g.stack[i] == SCR_FIELD || g.stack[i] == SCR_STAGES || g.stack[i] == SCR_MISSION)
            from = i;
    for (int i = from; i < g.depth; i++)
        draw_screen(g.stack[i], i == g.depth - 1);
    if (g.net && g.net_ask.open) /* Network Play's question or notice over the menu */
        ui_ask_draw(&g.net_ask);
    if (g.reward.open)
        ui_ask_draw(&g.reward);
    if (top() != SCR_SCENE) {
        MenuTitle titles[MENU_TITLE_MAX];
        menu_title_guide(guide_screen(), 0);
        menu_title_draw(titles, battle_menu_titles(titles, MENU_TITLE_MAX));
    }
    if (g.naming)
        osk_draw(); /* over everything, as the system keyboard is */
    else if (g.picking)
        save_files_draw(&g.files);
    else if (top() != SCR_SCENE) /* the scene draws its own guide */
        ui_help_draw_kind(help_text(), help_kind());
    if (g.replay_files) /* a movie conversion's closing message */
        replay_files_draw();
    sceGuEnable(GU_TEXTURE_2D);
}
