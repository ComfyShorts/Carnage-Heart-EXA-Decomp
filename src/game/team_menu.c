/* See team_menu.h and docs/screens.md. Hand-written from CTeamFormationMngr:
 *   Initialize FUN_08ac536c, setupTopMenu FUN_08ac58f0, the mode switches FUN_08ac10c0
 *   (enter) and FUN_08ac1344 (update), and the modes:
 *     3  the top menu (FUN_08ac5d08 / FUN_08ac6820)
 *     4  Select Team: the 16 team cards (FUN_08ac1710 / FUN_08ac2964)
 *     5  Register Member: the team's three slots (FUN_08ac5edc / FUN_08ac2ba4)
 *     6  Select OKE Card for a slot (FUN_08ac188c / FUN_08ac2dcc, the checks of
 *        CTeamMemberCardListWnd FUN_08ac8144)
 *     7  the unregister question (FUN_08ac854c unregisters)
 *     8  Formation
 *     0x12 the delete-team question
 *   createTeam FUN_08ac42f4, setSelect FUN_08ac452c, the selectable check FUN_08ac468c.
 *     9  Enter Team Name: the keyboard on the team's name (FUN_08ac1bec)
 *     10 Emblems: CEmblemEditor's team variant (FUN_08ac1d94 / FUN_08ac30f0)
 *     0xB  Transfer Team Data: From Save Data, Wireless Connection, Team Trade
 *          Folder, beside CTeamDataDockInfoWnd's counts (FUN_08ac1e38 / FUN_08ac3138)
 *     0xC  From Save Data: a Story or Battle Data file read (FUN_08ac6318 / FUN_08ac6aec)
 *     0xF  its 16 teams, one installed with circle (FUN_08ac1f4c / FUN_08ac6db8)
 *     0xE  Team Trade Folder: Import, Export (FUN_08ac21e4 / FUN_08ac3444)
 *     0x10 Import, 0x11 Export: a team file of ULJM05698TEAM (FUN_08ac2264 / 361c,
 *          FUN_08ac2338 / 3704)
 * The installing and the team files are team_trade.c.
 *     0xD  Wireless Connection: CNetModeMngr between PCs (team_wireless.c) */
#include "team_menu.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_menu.h"
#include "key_guide.h"
#include "lesson_guide.h"
#include "oke_card.h"
#include "oke_snapshot.h"
#include "picture.h"
#include "team_card.h"
#include "team_members.h"
#include "team_rules.h"
#include "font.h"
#include "gamedata.h"
#include "gu.h"
#include "oke_emblem.h"
#include "osk.h"
#include "pad.h"
#include "sound.h"
#include "psp_shim.h"
#include "savedata.h"
#include "team_trade.h"
#include "team_wireless.h"
#include "ui.h"

#define STR_TEAM 0x00487A60u   /* CTeamFormationString, 0x4B pointers (0x08c8ba60) */
#define TEAM_NAMES 0x00487A08u /* "Team 01".. "Team 16" (0x08c8ba08), createTeam's names */

/* The parts CTeamFormationMngr::Initialize asks of the file set. */
#define PART_BF_MENB3 0x0A
#define PART_BF_MENL3 0x0B
#define PART_BF_SWND2 0x99
#define PART_BF_SWND3 0x9A

static const char *table_string(uint32_t table, int id, int count)
{
    if (id < 0 || id >= count)
        id = 1; /* "<<Error>>" */
    uint32_t p = gamedata_word(table + 4u * (uint32_t)id, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

const char *team_string(int id)
{
    return table_string(STR_TEAM, id, 0x4B);
}

/* The Yes / No of the questions: CBattleTestString 0x1F / 0x20, as the Battle Mode
 * questions use. */
static const char *yes_no(int id)
{
    return table_string(0x00466D50u, id, 0x5A);
}

/* ---- the team and card lines ---- */

void team_label(int team, char *out, size_t n)
{
    if (savedata_team_status(team) == 0) {
        snprintf(out, n, "%02d  -", team + 1);
        return;
    }
    char name[TEAM_NAME_MAX + 1];
    savedata_team_name(team, name, sizeof name);
    snprintf(out, n, "%02d  %s  (%d)", team + 1, name, savedata_team_count(team));
}

/* ---- state ---- */

typedef enum {
    MODE_TOP = 3,
    MODE_TEAMS = 4,
    MODE_MEMBERS = 5,
    /* 6 the cards, 7 unregister, 8 formation: team_members.c runs them inside 5 */
    MODE_NAME = 9,
    MODE_EMBLEM = 10,
    MODE_TRANSFER = 0xB,
    MODE_FROM_SAVE = 0xC,
    MODE_WIRELESS = 0xD,
    MODE_FOLDER = 0xE,
    MODE_INSTALL = 0xF,
    MODE_IMPORT = 0x10,
    MODE_EXPORT = 0x11,
    MODE_DELETE = 0x12,
} Mode;

static int g_selected = -1; /* CCarnageHeart + 0xD0170 */

static struct {
    Mode mode;
    UiMenu top;
    int team_cursor, team_scroll;
    UiAsk ask;
    const char *message;
    bool closing;
    UiMenu sub;            /* Transfer Team Data's menu (+0x8C), the folder's (+0x2B0) */
    UiMenu files;          /* the save chooser (the port's stand-in for CSaveMngr's) */
    int io;                /* the chooser's step: 0 the kind, 1 listing, 2 choosing, 3 busy */
    SaveKind kind;
    int pick_cursor, pick_scroll; /* mode 0xF's team list */
} g;

int team_menu_selected(void)
{
    return g_selected >= 0 && g_selected < SAVE_TEAMS && savedata_team_status(g_selected) != 0 ? g_selected : -1;
}

#define LIMIT_TEAM 0x30 /* the menu limits' group 4 (FUN_0893ad48) */

/* setupTopMenu (FUN_08ac58f0): the five items, text id + 4, help id + 0x33, on
 * CTopMenuWnd parts 10 / 0xB / 0x85 (bf_menb3, bf_menl3, bf_new00), below the title. An
 * item is listed when its menu word is 1, or 2 with the "new" mark. Story Mode opens with Select Team and Register Member; lesson 42 adds
 * Enter Team Name and Emblems, and no lesson script adds Transfer Team Data. */
static void build_top_menu(void)
{
    UiMenu old = g.top;
    ui_menu_init(&g.top, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int id = 0; id < 5; id++) {
        if (!savedata_menu_on(LIMIT_TEAM + id))
            continue;
        UiMenuItem *it = ui_menu_add(&g.top, team_string(id + 4), id, id + 0x33, PART_BF_MENB3, PART_BF_MENL3);
        if (it) /* FUN_0893ad48: the lesson guide by FUN_0893c16c(4, id) */
            it->guide = LIMIT_TEAM + id + 1;
        if (it)
            it->is_new = savedata_menu_limit(LIMIT_TEAM + id) == 2;
    }
    ui_menu_keep(&g.top, &old);
}

void team_menu_refresh(void) { build_top_menu(); }

/* FUN_08ac0b3c: the 16 teams are checked against the default rules and a team that
 * breaks them is trimmed (FUN_08890f04), when the menu opens and after a team comes
 * in. */
static void repair_all(void)
{
    for (int t = 0; t < SAVE_TEAMS; t++)
        team_rules_repair(t, NULL);
}

void team_menu_open(void)
{
    memset(&g, 0, sizeof g);
    repair_all();
    build_top_menu();
    oke_snapshot_queue_blank(); /* port-only: pictures of cards made before the port took them */
    g.mode = MODE_TOP;
    ui_menu_open(&g.top);
    int sel = team_menu_selected();
    g.team_cursor = sel >= 0 && sel < savedata_teams_shown() ? sel : 0;
    SDL_Log("[team] Team Formation (CTeamFormationMngr)");
}

/* ---- the modes ---- */

/* Register Member's strings (CTeamFormationString): guide 0x2E / 0x2F, help 0x34 /
 * 0x3C / 0x3D, "Unregister?" 0x1D, the errors of FUN_08ac2dcc: blank card 0x24, too
 * heavy 0x20 (numbers 0x08c8ba48), manual 0x22, overloaded 0x23, other 0x25, failed
 * 0x26. */
static const TeamMembersText k_members_text = {
    team_string, 0x2E, 0x2F, 0x34, 0x3C, 0x3D, 0x1D, 0x24,
    0x20, 0x22, -1, 0x23, 0x25, 0x26, 0x00487A48u,
};

/* Type 4 at (0xCD, 0xC) under the members (FUN_08ac5edc). */
static void members_card(int team)
{
    team_card_draw(team, team + 1, TEAM_CARD_MEMBERS, 0xCD, 0xC, true);
}

/* FUN_08ac4628: the selected team when it's the player's own (status 1), else -1. */
static int own_team(void)
{
    int t = team_menu_selected();
    return t >= 0 && savedata_team_status(t) == 1 ? t : -1;
}

#define TEAM_NAME_INPUT 12
#define TEAM_ROWS_PICK 7 /* FUN_08ac1bec's limit (string 0x35: "up to 12 characters") */

/* Mode 9's end (LAB_08ac4bac, then FUN_08ac30e8 back to the top): OK writes the name. */
static void update_name(void)
{
    int r = osk_update();
    if (r == OSK_RUNNING)
        return;
    if (r == OSK_OK) {
        savedata_team_set_name(own_team(), osk_text());
        SDL_Log("[team] team %d named \"%s\"", own_team() + 1, osk_text());
    }
    g.mode = MODE_TOP;
}

/* ---- Transfer Team Data ---- */

/* The menu of mode 0xB (items 0xC-0xE, help + 0x32) or 0xE (Import 0xF, Export 0x10,
 * help + 0x33), in the top menu's place while it's hidden. */
static void build_sub(int first, int count, int help)
{
    ui_menu_init(&g.sub, 0, 0x18 + 4, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    for (int i = 0; i < count; i++)
        ui_menu_add(&g.sub, team_string(first + i), first + i, first + i + help, PART_BF_MENB3, PART_BF_MENL3);
    ui_menu_open(&g.sub);
}

static void open_transfer(int cursor)
{
    build_sub(0xC, 3, 0x32);
    g.sub.cursor = cursor;
    g.mode = MODE_TRANSFER;
}

static void open_folder(int cursor)
{
    build_sub(0xF, 2, 0x33);
    g.sub.cursor = cursor;
    g.mode = MODE_FOLDER;
}

static const char *k_story_data(void) { return gamedata_string(0x00437D58u); }  /* "Story Data" */
static const char *k_battle_data(void) { return gamedata_string(0x00437D64u); } /* "Battle Data" */

/* The chooser: the kind of save (From Save Data only), then its files. */
static void chooser_kinds(void)
{
    ui_menu_init(&g.files, 200, 84, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    ui_menu_add(&g.files, k_story_data(), SAVE_STORY, 0, PART_BF_MENB4, PART_BF_MENL4);
    ui_menu_add(&g.files, k_battle_data(), SAVE_BATTLE, 0, PART_BF_MENB4, PART_BF_MENL4);
    ui_menu_open(&g.files);
    g.io = 0;
    g.message = "Choose the kind of data to install from.";
}

static void chooser_list(SaveKind kind)
{
    g.kind = kind;
    g.io = 1;
    savedata_list_start(kind);
}

static void chooser_build(void)
{
    const SaveListEntry *list;
    int n = savedata_list(&list);
    ui_menu_init(&g.files, 200, 84, 24 - 5, 8, text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0));
    static char names[UI_MENU_MAX][SAVE_FILE_MAX];
    for (int i = 0; i < n && i < UI_MENU_MAX; i++) {
        snprintf(names[i], sizeof names[i], "%.*s", (int)strlen(list[i].file) - 4, list[i].file);
        ui_menu_add(&g.files, names[i], i, 0, PART_BF_MENB4, PART_BF_MENL4)->disabled = list[i].broken;
    }
    g.io = 2;
    if (n > 0) {
        ui_menu_open(&g.files);
        g.message = g.kind == SAVE_TEAM    ? "Choose the Team Data to install."
                    : g.kind == SAVE_STORY ? "Choose the Story Data to install from."
                                           : "Choose the Battle Data to install from.";
    } else {
        g.message = savedata_result() ? "The save data couldn't be read."
                    : g.kind == SAVE_TEAM ? "There is no Team Data."
                    : g.kind == SAVE_STORY ? "There is no Story Data." : "There is no Battle Data.";
    }
}

/* The file under the chooser's cursor, NULL when there's none or it's damaged. */
static const char *chooser_file(void)
{
    const SaveListEntry *list;
    int n = savedata_list(&list);
    if (g.files.cursor < 0 || g.files.cursor >= n || list[g.files.cursor].broken)
        return NULL;
    return list[g.files.cursor].file;
}

/* Mode 0xB (FUN_08ac3138): From Save Data and the folder only while there's room for a
 * team and a card (FUN_08abd210 / FUN_08abd238), else the error sound. */
static void update_transfer(void)
{
    if (ui_menu_input(&g.sub))
        g.message = NULL;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        ui_menu_close(&g.sub);
        g.mode = MODE_TOP;
        g.message = NULL;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    switch (ui_menu_id(&g.sub)) {
    case 0xC: /* From Save Data -> mode 0xC */
        if (team_trade_full()) {
            sound_se(SE_ERROR, 1.0f);
            g.message = team_string(team_trade_teams_used() >= SAVE_TEAMS ? 0x46 : 0x47);
            return;
        }
        sound_se(SE_DECIDE, 1.0f);
        g.mode = MODE_FROM_SAVE;
        chooser_kinds();
        break;
    case 0xD: /* Wireless Connection -> mode 0xD (beginModeTeamDataWireless FUN_08ac204c) */
        sound_se(SE_DECIDE, 1.0f);
        ui_menu_close(&g.sub);
        g.mode = MODE_WIRELESS;
        g.message = NULL;
        team_wireless_open();
        break;
    default: /* Team Trade Folder -> mode 0xE */
        sound_se(SE_DECIDE, 1.0f);
        open_folder(0);
        g.message = NULL;
        break;
    }
}

/* Mode 0xC (FUN_08ac6aec): the save read, then its teams (mode 0xF); cancel goes back. */
static void update_from_save(float dt)
{
    ui_menu_update(&g.files, dt);
    switch (g.io) {
    case 0:
        ui_menu_input(&g.files);
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            open_transfer(0);
            g.message = NULL;
        } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
            sound_se(SE_DECIDE, 1.0f);
            g.message = NULL;
            chooser_list((SaveKind)ui_menu_id(&g.files));
        }
        break;
    case 1:
        if (!savedata_list_update())
            chooser_build();
        break;
    case 2:
        if (g.files.count)
            ui_menu_input(&g.files);
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            chooser_kinds();
        } else if (pad_pressed(PSP_CTRL_CIRCLE) && g.files.count) {
            const char *f = chooser_file();
            if (!f) {
                sound_se(SE_ERROR, 1.0f);
                g.message = "This data is damaged.";
                break;
            }
            sound_se(SE_DECIDE, 1.0f);
            savedata_peek_start(g.kind, f);
            g.message = "Loading...";
            g.io = 3;
        }
        break;
    case 3:
        if (savedata_io_update())
            break;
        if (savedata_result() != 0) {
            g.message = "The save data couldn't be read.";
            g.io = 2;
            break;
        }
        g.message = NULL;
        g.pick_cursor = g.pick_scroll = 0;
        g.mode = MODE_INSTALL; /* FUN_08ac1f4c: title 0xC pushed */
        break;
    }
}

static void peek_label(int team, char *out, size_t n)
{
    const uint8_t *t = savedata_peeked()->team[team];
    uint32_t status;
    memcpy(&status, t, 4);
    if (status == 0) {
        snprintf(out, n, "%02d  -", team + 1);
        return;
    }
    char name[TEAM_NAME_MAX + 1];
    snprintf(name, sizeof name, "%.*s", TEAM_NAME_MAX - 1, (const char *)t + 0x250);
    snprintf(out, n, "%02d  %s  (%d)", team + 1, name, team_trade_distinct_cards(t));
}

/* Mode 0xF (FUN_08ac6db8): circle installs the team under the cursor and goes back to
 * the menu; one that has no member or doesn't fit gives the error sound; cross goes
 * back. */
static void update_install(void)
{
    int old = g.pick_cursor;
    if (pad_repeat(PSP_CTRL_UP))
        g.pick_cursor = g.pick_cursor > 0 ? g.pick_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? savedata_teams_shown() - 1 : 0;
    else if (pad_repeat(PSP_CTRL_DOWN))
        g.pick_cursor =
            g.pick_cursor < savedata_teams_shown() - 1 ? g.pick_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.pick_cursor;
    if (g.pick_cursor != old) {
        sound_se(SE_CURSOR, 1.0f);
        g.message = NULL;
    }
    if (g.pick_cursor < g.pick_scroll)
        g.pick_scroll = g.pick_cursor;
    if (g.pick_cursor >= g.pick_scroll + TEAM_ROWS_PICK)
        g.pick_scroll = g.pick_cursor - TEAM_ROWS_PICK + 1;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        open_transfer(0);
        g.message = NULL;
    } else if (pad_pressed(PSP_CTRL_CIRCLE)) {
        if (team_trade_install(savedata_peeked(), g.pick_cursor)) {
            sound_se(SE_DECIDE, 1.0f);
            repair_all();
            open_transfer(0);
            g.message = NULL;
        } else {
            sound_se(SE_ERROR, 1.0f);
        }
    }
}

/* Mode 0xE (FUN_08ac3444): Import needs room (as From Save Data); Export the selected
 * team of the player's with a member. */
static void update_folder(void)
{
    if (ui_menu_input(&g.sub))
        g.message = NULL;
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        open_transfer(2);
        g.message = NULL;
        return;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE))
        return;
    if (ui_menu_id(&g.sub) == 0xF) { /* Import -> mode 0x10 */
        if (team_trade_full()) {
            sound_se(SE_ERROR, 1.0f);
            g.message = team_string(team_trade_teams_used() >= SAVE_TEAMS ? 0x46 : 0x47);
            return;
        }
        sound_se(SE_DECIDE, 1.0f);
        g.mode = MODE_IMPORT;
        chooser_list(SAVE_TEAM);
        g.message = NULL;
    } else { /* Export -> mode 0x11 */
        int team = own_team();
        if (team < 0 || savedata_team_count(team) < 1) {
            sound_se(SE_ERROR, 1.0f);
            g.message = team_string(team < 0 ? 0x48 : 0x49);
            return;
        }
        sound_se(SE_DECIDE, 1.0f);
        g.mode = MODE_EXPORT;
        chooser_list(SAVE_TEAM); /* the folder's names, for a free TEAM<n> */
        g.message = NULL;
    }
}

/* Mode 0x10: a team file chosen, read, checked and installed (FUN_08abba9c type 5). */
static void update_import(float dt)
{
    ui_menu_update(&g.files, dt);
    switch (g.io) {
    case 1:
        if (!savedata_list_update())
            chooser_build();
        break;
    case 2:
        if (g.files.count)
            ui_menu_input(&g.files);
        if (pad_pressed(PSP_CTRL_CROSS)) {
            sound_se(SE_CANCEL, 1.0f);
            open_folder(0);
            g.message = NULL;
        } else if (pad_pressed(PSP_CTRL_CIRCLE) && g.files.count) {
            const char *f = chooser_file();
            if (!f) {
                sound_se(SE_ERROR, 1.0f);
                g.message = "This data is damaged.";
                break;
            }
            sound_se(SE_DECIDE, 1.0f);
            savedata_load_start(SAVE_TEAM, f);
            g.message = "Loading...";
            g.io = 3;
        }
        break;
    case 3:
        if (savedata_io_update())
            break;
        if (savedata_result() != 0 || team_trade_import(savedata_team_file()) < 0) {
            sound_se(SE_ERROR, 1.0f);
            g.message = "This data is damaged.";
            g.io = 2;
            break;
        }
        sound_se(SE_DECIDE, 1.0f);
        repair_all();
        open_folder(0);
        g.message = NULL;
        break;
    }
}

/* FUN_08a65374: the first TEAM<n> (1-1024) no file in the folder has. */
static void free_team_file(char *out, size_t n)
{
    const SaveListEntry *list;
    int count = savedata_list(&list);
    static bool used[0x401];
    memset(used, 0, sizeof used);
    for (int i = 0; i < count; i++) {
        if (strncmp(list[i].file, "TEAM", 4))
            continue;
        int v = -1;
        for (int k = 4; k < 8 && list[i].file[k]; k++)
            if (list[i].file[k] >= '0' && list[i].file[k] <= '9')
                v = (v < 0 ? 0 : v * 10) + (list[i].file[k] - '0');
        if (v >= 0 && v < 0x401)
            used[v] = true;
    }
    int v = 1;
    while (v < 0x401 && used[v])
        v++;
    snprintf(out, n, "TEAM%d.CHE", v);
}

/* Mode 0x11: the selected team written to a new file of the folder (FUN_08ab7820). */
static void update_export(void)
{
    switch (g.io) {
    case 1: {
        if (savedata_list_update())
            break;
        static uint8_t file[TEAM_FILE_SIZE];
        char name[SAVE_FILE_MAX];
        if (!team_trade_export(own_team(), file)) {
            sound_se(SE_ERROR, 1.0f);
            open_folder(1);
            break;
        }
        free_team_file(name, sizeof name);
        savedata_team_file_set(file);
        savedata_save_start(SAVE_TEAM, name);
        g.message = "Saving...";
        g.io = 3;
        break;
    }
    case 3:
        if (savedata_io_update())
            break;
        sound_se(savedata_result() == 0 ? SE_DECIDE : SE_ERROR, 1.0f);
        open_folder(1);
        g.message = savedata_result() == 0 ? NULL : "The data couldn't be saved.";
        break;
    }
}

static void update_top(void)
{
    if (pad_pressed(PSP_CTRL_CIRCLE) && g.top.count > 0) {
        sound_se(SE_DECIDE, 1.0f);
        savedata_menu_seen(LIMIT_TEAM + ui_menu_id(&g.top)); /* FUN_0893bae4 */
        g.top.item[g.top.cursor].is_new = false;
        switch (ui_menu_id(&g.top)) {
        case 0: /* -> mode 4 */
            g.mode = MODE_TEAMS;
            battle_menu_field(0x29, 0); /* Story Mode: a lesson's script on the team cards */
            if (g.team_cursor < g.team_scroll)
                g.team_scroll = g.team_cursor;
            break;
        case 1: /* -> mode 5; FUN_08ac5edc needs a selected team */
            if (team_menu_selected() < 0) {
                g.message = team_string(0x44);
            } else {
                g.mode = MODE_MEMBERS;
                battle_menu_field(0x2A, 0); /* on the members */
                team_members_open(team_menu_selected(), false, &k_members_text);
            }
            break;
        case 2: /* -> mode 9 (FUN_08ac1bec): the selected team must be the player's own
                 * (FUN_08ac4628 / FUN_08ac4740, status 1) */
        case 3: { /* -> mode 10 (FUN_08ac1d94) */
            int team = own_team();
            if (team < 0) {
                g.message = team_string(0x44);
                sound_se(SE_ERROR, 1.0f);
                break;
            }
            if (ui_menu_id(&g.top) == 2) {
                char name[TEAM_NAME_MAX + 1];
                savedata_team_name(team, name, sizeof name);
                osk_open(team_string(6), name, TEAM_NAME_INPUT); /* "Enter Team Name", 12 */
                g.mode = MODE_NAME;
            } else {
                emblem_open_team(team);
                g.mode = MODE_EMBLEM;
            }
            break;
        }
        default: /* -> mode 0xB (FUN_08ac1e38: title 8 pushed, the counts backed up) */
            open_transfer(0);
            break;
        }
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.closing = true; /* mode 1: the exit window, then CTeamFormationFlow ends */
    }
}

/* Select Team's list (FUN_08acfde8, team_card_list_draw): two cards in view. */
#define TEAM_ROWS TEAM_LIST_ROWS

static void update_teams(void)
{
    int old_cursor = g.team_cursor;
    if (team_card_list_mouse(&g.team_cursor)) { /* the port's mouse */
        g.message = NULL;
    } else if (pad_repeat(PSP_CTRL_UP)) {
        g.team_cursor = g.team_cursor > 0 ? g.team_cursor - 1 : pad_trigger(PSP_CTRL_UP) ? savedata_teams_shown() - 1 : 0;
        g.message = NULL;
    } else if (pad_repeat(PSP_CTRL_DOWN)) {
        g.team_cursor =
            g.team_cursor < savedata_teams_shown() - 1 ? g.team_cursor + 1 : pad_trigger(PSP_CTRL_DOWN) ? 0 : g.team_cursor;
        g.message = NULL;
    }
    if (g.team_cursor != old_cursor)
        sound_se(SE_CURSOR, 1.0f);
    if (g.team_cursor < g.team_scroll)
        g.team_scroll = g.team_cursor;
    if (g.team_cursor >= g.team_scroll + TEAM_ROWS)
        g.team_scroll = g.team_cursor - TEAM_ROWS + 1;
    int t = g.team_cursor, status = savedata_team_status(t);
    if (pad_pressed(PSP_CTRL_CIRCLE)) {
        sound_se(SE_DECIDE, 1.0f);
        if (status != 0 && status != 1) { /* FUN_08ac468c: installed teams can't be set up */
            g.message = team_string(status == 2 || status == 3 ? 0x1E : 0x1F);
            return;
        }
        if (status == 0) { /* createTeam: the "Team NN" name, owner string 0x19 */
            savedata_team_create(t, table_string(TEAM_NAMES, t, 16), team_string(0x19));
            SDL_Log("[team] team %d created", t + 1);
        }
        g_selected = t; /* setSelect */
        g.mode = MODE_TOP;
        battle_menu_field(0x28, 0); /* back on the top menu */
        g.message = NULL;
    } else if (pad_pressed(PSP_CTRL_SQUARE) && status != 0) {
        ui_ask_open(&g.ask, team_string(0x1A), yes_no(0x1F), yes_no(0x20), 1);
        g.mode = MODE_DELETE;
    } else if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.mode = MODE_TOP;
        battle_menu_field(0x28, 0); /* back on the top menu */
        g.message = NULL;
    }
}

static void update_ask(float dt)
{
    int r = ui_ask_update(&g.ask, dt);
    if (r < 0)
        return;
    int team = g.mode == MODE_DELETE ? g.team_cursor : team_menu_selected();
    if (r == 1 && g.mode == MODE_DELETE) { /* deleteTeam */
        savedata_team_delete(team);
        if (g_selected == team)
            g_selected = -1;
        SDL_Log("[team] team %d deleted", team + 1);
    }
    g.mode = MODE_TEAMS;
}

int team_menu_update(float dt)
{
    ui_menu_update(&g.top, dt);
    g.top.active = g.mode == MODE_TOP;
    ui_menu_update(&g.sub, dt);
    g.sub.active = g.mode == MODE_TRANSFER || g.mode == MODE_FOLDER;
    if (g.mode == MODE_TOP && ui_menu_input(&g.top))
        g.message = NULL;
    switch (g.mode) {
    case MODE_TOP: update_top(); break;
    case MODE_TEAMS: update_teams(); break;
    case MODE_MEMBERS:
        if (team_menu_selected() < 0 || !team_members_update(dt)) {
            g.mode = MODE_TOP;
            battle_menu_field(0x28, 0); /* back on the top menu */
            g.message = NULL;
        }
        break;
    case MODE_NAME: update_name(); break;
    case MODE_TRANSFER: update_transfer(); break;
    case MODE_WIRELESS: /* CNetModeMngr until it ends, then the Transfer menu again */
        if (!team_wireless_update(dt)) {
            repair_all();
            open_transfer(1);
        }
        break;
    case MODE_FROM_SAVE: update_from_save(dt); break;
    case MODE_INSTALL: update_install(); break;
    case MODE_FOLDER: update_folder(); break;
    case MODE_IMPORT: update_import(dt); break;
    case MODE_EXPORT: update_export(); break;
    case MODE_EMBLEM: /* FUN_08ac30f0: back to the top when the editor closes */
        if (!emblem_update(dt))
            g.mode = MODE_TOP;
        break;
    case MODE_DELETE: update_ask(dt); break;
    }
    if (g.closing) {
        SDL_Log("[team] back to the Battle Mode menu");
        return 0;
    }
    return 1;
}

/* ---- drawing ---- */

static const TextStyle *dark(void)
{
    static TextStyle st;
    st = text_style(0, 6, 12, 12, 0, 4, 0xFF303030, 0);
    return &st;
}

static const TextStyle *small(void)
{
    static TextStyle st;
    st = text_style(0, 5, 10, 10, 0, 4, 0xFF303030, 0);
    return &st;
}

static void draw_list(int x, int y, int w, int rows, int first, int count, int cursor,
                      void (*label)(int, char *, size_t), const char *title)
{
    ui_frame(ui_part(PART_BF_SWND4), x, y, w, rows * 18 + 30, 8, 1.0f);
    if (title)
        ui_text(title, dark(), x + 10, y + 6, 1.0f);
    for (int r = 0; r < rows && first + r < count; r++) {
        int i = first + r, ry = y + 24 + r * 18;
        if (i == cursor)
            ui_cursor_frame(label, true, ui_part(PART_BF_CUR0), x + 4, ry - 3, w - 8, 18, 6);
        char text[64];
        label(i, text, sizeof text);
        ui_text(text, dark(), x + 12, ry, 1.0f);
    }
}

static bool transfer_mode(void)
{
    return g.mode >= MODE_TRANSFER && g.mode <= MODE_EXPORT && g.mode != 0xD;
}

/* CTeamDataDockInfoWnd's draw (FUN_08abd3c8): "# of Teams" and "# of OKEs", each the
 * cards in use plus what the team under mode 0xF's cursor would add, "/", the most
 * (16, 32), "Team(s)" / "OKE(s)"; the window is 0xCD x 0x30. */
static void draw_dock(int x, int y)
{
    int add_teams = 0, add_cards = 0;
    if (g.mode == MODE_INSTALL) {
        const uint8_t *t = savedata_peeked()->team[g.pick_cursor];
        uint32_t status;
        memcpy(&status, t, 4);
        add_teams = status != 0;
        add_cards = team_trade_distinct_cards(t);
    }
    ui_frame(ui_part(PART_BF_SWND4), x, y, 0xCD, 0x30, 8, 1.0f);
    char n[16];
    for (int row = 0; row < 2; row++) {
        int ry = y + (row ? 0x18 : 7);
        int used = row ? team_trade_cards_used() + add_cards : team_trade_teams_used() + add_teams;
        int most = row ? SAVE_CARDS : SAVE_TEAMS;
        ui_text(team_string(row ? 0x12 : 0x11), small(), x + 10, ry, 1.0f);
        snprintf(n, sizeof n, "%d", used);
        ui_text(n, small(), x + 0x4B, ry, 1.0f);
        ui_text(team_string(0x14), small(), x + 0x61, ry, 1.0f);
        snprintf(n, sizeof n, "%d", most);
        ui_text(n, small(), x + 0x69, ry, 1.0f);
        ui_text(team_string(row ? 0x15 : 0x13), small(), x + 0x7D, ry, 1.0f);
    }
}

static const char *help_text(void)
{
    if (g.message)
        return g.message;
    switch (g.mode) {
    case MODE_TOP: return team_string(g.top.item[g.top.cursor].help);
    case MODE_TEAMS: /* FUN_08ac77d4: 0x33, 0x3B in Story Mode */
        return team_string(battle_menu_is_story() ? 0x3B : 0x33);
    case MODE_MEMBERS: return team_members_help();
    case MODE_EMBLEM: return emblem_help();
    case MODE_TRANSFER:
    case MODE_FOLDER: return team_string(g.sub.item[g.sub.cursor].help);
    case MODE_INSTALL: return team_string(0x41); /* pick-a-team help */
    case MODE_IMPORT: return team_string(0x42);
    case MODE_EXPORT: return team_string(0x43);
    case MODE_WIRELESS: return team_wireless_help();
    default: return NULL;
    }
}

void team_menu_draw(void)
{
    sceGuEnable(GU_BLEND);
    oke_snapshot_run(); /* under the screen, which covers it */
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    else
        ui_fill(0, 0, 480, 272, 0xFF404040);
    /* The title bands (menu_title.c): Battle Mode's, then CTeamFormationMngr's,
     * pushed by pushMenuTitle (FUN_08ac40c4) with colour 3, MTW_BG_COLOR_TEAM
     * (bf_ttl3): "Team Formation" (2) and on it 7 Emblems or 8 Transfer Team Data,
     * with 0xC From Save Data on Transfer. The other titles the class pushes (3, 4, 5,
     * 0xD from FUN_08ac408c's callers) aren't matched to the port's modes yet. */
    MenuTitle tt[MENU_TITLE_MAX];
    int tn = battle_menu_titles(tt, MENU_TITLE_MAX - 3);
    tt[tn++] = (MenuTitle){team_string(2), MTW_COLOR_TEAM};
    if (g.mode == MODE_EMBLEM)
        tt[tn++] = (MenuTitle){team_string(7), MTW_COLOR_TEAM};
    /* FUN_08ac408c with the mode: 4 Select Team, 5 Register Member, 3 Select OKE Card */
    if (g.mode == MODE_TEAMS || g.mode == MODE_DELETE)
        tt[tn++] = (MenuTitle){team_string(4), MTW_COLOR_TEAM};
    if (g.mode == MODE_MEMBERS)
        tt[tn++] = (MenuTitle){team_string(5), MTW_COLOR_TEAM};
    if (g.mode == MODE_MEMBERS && team_members_mode() == TM_CARDS)
        tt[tn++] = (MenuTitle){team_string(3), MTW_COLOR_TEAM};
    if (transfer_mode() || g.mode == MODE_FROM_SAVE || g.mode == MODE_INSTALL || g.mode == MODE_WIRELESS)
        tt[tn++] = (MenuTitle){team_string(8), MTW_COLOR_TEAM};
    if (g.mode == MODE_FROM_SAVE || g.mode == MODE_INSTALL)
        tt[tn++] = (MenuTitle){team_string(0xC), MTW_COLOR_TEAM};
    menu_title_guide(GUIDE_SCREEN_TEAM, 0); /* FUN_08ac3a2c */
    menu_title_draw(tt, tn);
    if (transfer_mode()) {
        ui_menu_draw(&g.sub);
        draw_dock(200, 24);
        if (g.mode == MODE_INSTALL)
            draw_list(200, 80, 226, TEAM_ROWS_PICK, g.pick_scroll, savedata_teams_shown(), g.pick_cursor, peek_label,
                      team_string(0x41));
        else if (g.mode == MODE_FROM_SAVE || g.mode == MODE_IMPORT)
            ui_menu_draw(&g.files);
    } else if (g.mode == MODE_TOP || g.mode == MODE_NAME)
        ui_menu_draw(&g.top);
    int sel = team_menu_selected();
    switch (g.mode) {
    case MODE_EMBLEM:
        emblem_draw();
        break;
    case MODE_NAME:
    case MODE_TOP: /* CTeamDataWnd type 3 at (0xBE, 0x41), shown with a selected team */
        if (sel >= 0)
            team_card_draw(sel, sel + 1, TEAM_CARD_TOP, 0xBE, 0x41, true);
        break;
    case MODE_TEAMS:
    case MODE_DELETE:
        team_card_list_draw(g.team_cursor, g.team_scroll, g.mode == MODE_TEAMS);
        break;
    case MODE_MEMBERS:
        team_members_draw(members_card);
        break;
    case MODE_WIRELESS:
        team_wireless_draw();
        break;
    default: /* the transfer modes, drawn above */
        break;
    }
    if (g.mode == MODE_DELETE)
        ui_ask_draw(&g.ask);
    /* FUN_08ac77d4: strings 0x44-0x49 in the help window's red */
    const char *help = help_text();
    int kind = UI_HELP_NORMAL;
    for (int id = 0x44; id <= 0x49 && help; id++)
        if (help == team_string(id))
            kind = UI_HELP_ERROR;
    ui_help_draw_kind(help, kind);
    osk_draw(); /* over everything, as the system keyboard is */
    sceGuEnable(GU_TEXTURE_2D);
}
