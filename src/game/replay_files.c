/* The Save / Load Replay Data screen: see replay_files.h. */
#include "replay_files.h"
#include "replay_camera_edit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "key_guide.h"
#include "menu_title.h"
#include "mouse.h"
#include "pad.h"
#include "picture.h"
#include "psp_shim.h"
#include "replay_folders.h"
#include "replay_movie.h"
#include "savedata.h"
#include "sound.h"
#include "team_card.h"
#include "ui.h"

/* CReplayCameraEditString (FUN_08a44098, the table at 0x08c85648): 0x59 the key
 * guide, 0x5C / 0x5D the titles, 0x60 "New Data", 0x61 "[%s]", 0x62 the date. */
#define EDIT_STRINGS 0x00481648u
/* CSaveMngr's help lines (FUN_08a64510, the table at 0x08c88c18). */
#define HELP_STRINGS 0x00484C18u
enum { HELP_CHECKING = 1, HELP_SAVE = 0x17, HELP_LOAD = 0x18, HELP_SAVING = 0x19, HELP_LOADING = 0x1A,
       HELP_CREATING = 0x1B, HELP_DELETING = 0x1C };
/* CSaveMngr's messages for Replay Data. */
#define MSG_NO_FOLDER_SAVE 0x00436BF4u /* "There's no Reply Data folder in ... Create Replay Data folder?" */
#define MSG_NO_FOLDER_LOAD 0x00436D04u /* "... Cancel loading Replay Data." */
#define MSG_CREATED 0x00436C44u        /* "Created Replay Data folder." */
#define MSG_CREATE_FAILED 0x00436AECu  /* "Failed to create Replay Data folder." */
#define MSG_EMPTY 0x00436C60u          /* "There's no Replay Data in the\nReplay Data folder." */
#define MSG_SAVED 0x004369B0u          /* "Replay Data saved." */
#define MSG_NOT_SAVED 0x004369E0u      /* "Replay Data wasn't saved." */
#define MSG_OVERWRITE 0x004369FCu      /* "Overwrite Replay Data?" */
#define MSG_DELETE 0x00436A14u         /* "Delete Replay Data?" */
#define MSG_CORRUPT 0x00436AD4u        /* "Replay Data is corrupt." */
#define MSG_CANCEL_SAVE 0x00436944u    /* "Cancel saving Replay Data?" */
#define MSG_CANCEL_LOAD 0x00436960u    /* "Cancel loading Replay Data?" */
#define MSG_NEW_FOLDER 0x00436C94u     /* "Create new Replay Data folder?" */

/* FUN_08a5a988 / FUN_08a5b48c / FUN_08a5996c: the window at (0, 0); rows of part 0x82
 * 0x33 apart from the window's top + 0x18, 0xCC of them in view; the cursor (part 0x81, corners of 4)
 * 0xFA x 0x2F; text at (+6, +7) and the date at (+6, +0x1C); the scroll bar at x 0xFC,
 * 0xE4 high; the team panels at (0x10E, 0xE) and (0x10E, 0x76); the key guide
 * (part 0xE0) at (0x138, 0xCE). */
#define ROW_X 0
#define ROW_Y 0x18
#define ROW_PITCH 0x33
#define ROWS_SHOWN 4
#define CURSOR_W 0xFA
#define CURSOR_H 0x2F
#define BAR_X 0xFC
#define BAR_Y 0
#define BAR_H 0xE4
#define PANEL_X 0x10E
#define PANEL_Y0 0xE
#define PANEL_Y1 0x76
#define GUIDE_X 0x138
#define GUIDE_Y 0xCE

enum {
    ST_CLOSED,
    ST_LISTING,  /* the folder's files */
    ST_CHOOSE,
    ST_MESSAGE,  /* a message with its buttons */
    ST_WORKING,  /* a save, load, delete or the folder being made */
    ST_FOLDERS,  /* Select Replay Folder (+0xB8, replay_folders.c) */
};

/* What the message's answer leads to. */
enum {
    AFTER_LIST,      /* back to the list */
    AFTER_CLOSE,     /* the screen closes */
    AFTER_CREATE,    /* Yes: make the folder; No: close */
    AFTER_OVERWRITE, /* Yes: save over the file under the cursor */
    AFTER_DELETE,    /* Yes: delete it */
    AFTER_FOLDERS,   /* back to Select Replay Folder, listed again */
    AFTER_NEW_FOLDER, /* Yes: make the folder Select Replay Folder chose */
    AFTER_CANCEL,    /* Yes: the screen closes; No: back to Select Replay Folder */
    AFTER_DISPLAY,   /* converting: Display Mode? (0x7E), then the notice */
    AFTER_LOADED,    /* converting: the notice (0x7F) read, the replay plays */
};

enum { WORK_CREATE, WORK_SAVE, WORK_LOAD, WORK_DELETE, WORK_NEW_FOLDER };

typedef struct Entry {
    char file[SAVE_FILE_MAX];
    int number; /* REPL<n> */
    bool broken;
    ScePspDateTime mtime;
} Entry;

static struct {
    int state;
    bool saving;
    Entry list[SAVE_LIST_MAX];
    int files, count; /* files, and rows with New Data */
    int cursor, top;
    float t;
    /* the message */
    const char *msg;
    int buttons, button, after;
    float msg_t;
    int work;
    char work_file[SAVE_FILE_MAX];
    /* the row under the cursor, read for its teams */
    int preview_for;
    bool preview_ok;
    Replay preview;
    Replay loaded;
    bool loaded_ok;
    int new_folder; /* the folder WORK_NEW_FOLDER makes */
    bool convert;   /* loading for a movie conversion */
    bool hide_hud;  /* ... with Display Mode */
    bool notice;    /* only a message, over the caller's screen */
} g;

static const char *table_string(uint32_t table, int i)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? gamedata_string(p) : NULL;
}

static const char *or_text(const char *s, const char *fallback) { return s ? s : fallback; }
static const char *edit_string(int i) { return or_text(table_string(EDIT_STRINGS, i), ""); }

bool replay_files_open_now(void) { return g.state != ST_CLOSED; }
const Replay *replay_files_loaded(void) { return g.loaded_ok ? &g.loaded : NULL; }

static void preview_drop(void)
{
    replay_free(&g.preview);
    g.preview_ok = false;
    g.preview_for = -1;
}

void replay_files_open(bool saving)
{
    preview_drop();
    replay_free(&g.loaded);
    g.loaded_ok = false;
    g.saving = saving;
    g.convert = g.notice = false;
    g.state = ST_LISTING;
    g.cursor = g.top = 0;
    g.t = 0.0f;
    savedata_list_start(SAVE_REPLAY);
    SDL_Log("[replay] %s Replay Data (folder REPLAY%d)", saving ? "Save" : "Load", savedata_replay_folder());
}

/* Load Replay Data for a movie conversion: a replay read asks Display Mode (0x7E,
 * Yes / No) and shows the notice (0x7F) before it plays. The order (after the file,
 * not before the list) is the port's guess: the game's flow isn't traced. */
void replay_files_open_convert(void)
{
    replay_files_open(false);
    g.convert = true;
    g.hide_hud = false;
}

bool replay_files_hide_hud(void) { return g.hide_hud; }

static void message(const char *text, int buttons, int after);

void replay_files_notice(const char *text)
{
    g.notice = true;
    message(text, 1, AFTER_CLOSE);
}

bool replay_files_notice_open(void) { return g.notice && g.state == ST_MESSAGE; }

static void message(const char *text, int buttons, int after)
{
    g.msg = text;
    g.buttons = buttons;
    g.button = 0;
    g.after = after;
    g.msg_t = 0.0f;
    g.state = ST_MESSAGE;
}

static void message_at(uint32_t addr, const char *fallback, int buttons, int after)
{
    message(or_text(gamedata_string(addr), fallback), buttons, after);
}

/* "REPL<n>.CHE": n, else -1. */
static int file_number(const char *f)
{
    if (strncmp(f, "REPL", 4))
        return -1;
    int v = 0, k = 4;
    for (; f[k] >= '0' && f[k] <= '9' && k < 10; k++)
        v = v * 10 + (f[k] - '0');
    return k > 4 && !strcmp(f + k, ".CHE") ? v : -1;
}

static int by_number(const void *a, const void *b)
{
    const Entry *x = a, *y = b;
    return x->number != y->number ? (x->number < y->number ? -1 : 1) : strcmp(x->file, y->file);
}

/* After the folder's files were listed. */
/* Whether any REPLAY<n> folder is there (the port's reading of FUN_08a59098: the
 * game opens Select Replay Folder when its folder is missing; not traced further). */
static bool other_folders(void)
{
    savedata_replay_folders_start();
    savedata_run(savedata_list_update);
    const ReplayFolder *f;
    return savedata_replay_folders(&f) > 0;
}

static void build(void)
{
    const SaveListEntry *l;
    int n = savedata_list(&l);
    g.files = 0;
    for (int i = 0; i < n; i++) {
        Entry *e = &g.list[g.files++];
        snprintf(e->file, sizeof e->file, "%s", l[i].file);
        e->number = file_number(l[i].file);
        if (e->number < 0)
            e->number = 0x7FFFFFFF;
        e->broken = l[i].broken;
        e->mtime = l[i].mtime;
    }
    qsort(g.list, (size_t)g.files, sizeof g.list[0], by_number);
    g.count = g.files + (g.saving && g.files < SAVE_LIST_MAX ? 1 : 0);
    if (g.cursor >= g.count)
        g.cursor = g.count > 0 ? g.count - 1 : 0;
    if (g.top > g.cursor)
        g.top = g.cursor;
    preview_drop();
    g.state = ST_CHOOSE;
    if (!savedata_list_found()) {
        if (savedata_result() != 0)
            message_at(g.saving ? MSG_NOT_SAVED : MSG_CORRUPT, "The data couldn't be read.", 1, AFTER_CLOSE);
        else if (other_folders()) { /* FUN_08a59630 with 1: pick one of the others */
            g.state = ST_FOLDERS;
            replay_folders_open(g.saving, true);
        } else if (g.saving)
            message_at(MSG_NO_FOLDER_SAVE, "Create Replay Data folder?", 2, AFTER_CREATE);
        else
            message_at(MSG_NO_FOLDER_LOAD, "There's no Replay Data folder.", 1, AFTER_CLOSE);
    } else if (!g.saving && g.files == 0) {
        message_at(MSG_EMPTY, "There's no Replay Data.", 1, AFTER_CLOSE);
    }
}

/* The first REPL<n>.CHE (from 1) the folder doesn't have. */
static void free_name(char *out, size_t n)
{
    int v = 1;
    for (int i = 0; i < g.files; i++)
        if (g.list[i].number == v)
            v++;
    snprintf(out, n, "REPL%d.CHE", v);
}

static void work(int what, const char *file)
{
    g.work = what;
    snprintf(g.work_file, sizeof g.work_file, "%s", file ? file : "");
    g.state = ST_WORKING;
    switch (what) {
    case WORK_CREATE:
        savedata_replay_folder_start();
        break;
    case WORK_NEW_FOLDER:
        savedata_replay_folder_make_start(g.new_folder);
        break;
    case WORK_SAVE: {
        const Replay *r = replay_last();
        size_t size = r ? replay_file_size(r) : 0;
        uint8_t *buf = size ? malloc(size) : NULL;
        if (!buf || size > REPLAY_FILE_MAX) {
            free(buf);
            message_at(MSG_NOT_SAVED, "Replay Data wasn't saved.", 1, AFTER_LIST);
            return;
        }
        replay_to_file(r, buf);
        savedata_replay_file_set(buf, size);
        free(buf);
        savedata_save_start(SAVE_REPLAY, g.work_file);
        break;
    }
    case WORK_LOAD:
        savedata_load_start(SAVE_REPLAY, g.work_file);
        break;
    case WORK_DELETE:
        savedata_erase_start(SAVE_REPLAY, g.work_file);
        break;
    }
}

/* Reads the file under the cursor for its teams (the game reads it in the background,
 * FUN_08a59f48). */
static void update_preview(void)
{
    if (g.preview_for == g.cursor)
        return;
    replay_free(&g.preview);
    g.preview_ok = false;
    g.preview_for = g.cursor;
    if (g.cursor >= g.files || g.list[g.cursor].broken)
        return;
    savedata_load_start(SAVE_REPLAY, g.list[g.cursor].file);
    if (savedata_run(savedata_io_update) != 0)
        return;
    size_t size;
    const uint8_t *data = savedata_replay_file(&size);
    g.preview_ok = data && replay_from_file(&g.preview, data, size);
    replay_free(&g.preview); /* only the teams are drawn */
}

static void work_done(void)
{
    int32_t r = savedata_result();
    switch (g.work) {
    case WORK_NEW_FOLDER:
        if (r == 0)
            message_at(MSG_CREATED, "Created Replay Data folder.", 1, AFTER_FOLDERS);
        else
            message_at(MSG_CREATE_FAILED, "Failed to create Replay Data folder.", 1, AFTER_FOLDERS);
        break;
    case WORK_CREATE:
        if (r == 0)
            message_at(MSG_CREATED, "Created Replay Data folder.", 1, AFTER_LIST);
        else
            message_at(MSG_CREATE_FAILED, "Failed to create Replay Data folder.", 1, AFTER_CLOSE);
        break;
    case WORK_SAVE:
        sound_se(r == 0 ? SE_DECIDE : SE_ERROR, 1.0f);
        if (r == 0) {
            replay_camera_edit_set_dirty(false); /* FUN_08a61e44 -> FUN_08a4c238 */
            message_at(MSG_SAVED, "Replay Data saved.", 1, AFTER_CLOSE);
        } else
            message_at(MSG_NOT_SAVED, "Replay Data wasn't saved.", 1, AFTER_LIST);
        break;
    case WORK_LOAD: {
        size_t size;
        const uint8_t *data = savedata_replay_file(&size);
        replay_free(&g.loaded);
        g.loaded_ok = r == 0 && data && replay_from_file(&g.loaded, data, size);
        if (!g.loaded_ok) {
            sound_se(SE_ERROR, 1.0f);
            message_at(MSG_CORRUPT, "Replay Data is corrupt.", 1, AFTER_LIST);
            break;
        }
        if (!replay_build_matches(&g.loaded))
            SDL_Log("[replay] %s was made by port build %s (this is %s): it may play out differently",
                    g.work_file, g.loaded.build, replay_build());
        if (g.convert) {
            message(replay_movie_string(0x7E), 2, AFTER_DISPLAY);
            break;
        }
        g.state = ST_CLOSED;
        break;
    }
    case WORK_DELETE:
        sound_se(r == 0 ? SE_DECIDE : SE_ERROR, 1.0f);
        g.state = ST_LISTING;
        savedata_list_start(SAVE_REPLAY);
        break;
    }
}

static void move(int d)
{
    int c = g.cursor + d;
    if (c < 0 || c >= g.count)
        return;
    g.cursor = c;
    if (g.cursor < g.top)
        g.top = g.cursor;
    if (g.cursor >= g.top + ROWS_SHOWN)
        g.top = g.cursor - ROWS_SHOWN + 1;
    sound_se(SE_CURSOR, 1.0f);
}

static int update_choose(void)
{
    int hit;
    /* port: point at a file to move to it, click to open it (mouse-menus.md) */
    if ((mouse_click(&g.cursor, &hit) || mouse_hover(&g.cursor, &hit)) && hit < g.count) {
        if (hit != g.cursor)
            move(hit - g.cursor);
    } else if (pad_repeat(PSP_CTRL_UP))
        move(-1);
    else if (pad_repeat(PSP_CTRL_DOWN))
        move(1);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        g.state = ST_CLOSED;
        return REPLAY_FILES_DONE;
    }
    if (pad_pressed(PSP_CTRL_TRIANGLE)) { /* the folder window (+0xB8, FUN_08a59630 with 0) */
        sound_se(SE_DECIDE, 1.0f);
        preview_drop();
        g.state = ST_FOLDERS;
        replay_folders_open(g.saving, false);
        return REPLAY_FILES_RUNNING;
    }
    bool on_file = g.cursor < g.files;
    if (pad_pressed(PSP_CTRL_SQUARE)) {
        if (!on_file) {
            sound_se(SE_ERROR, 1.0f);
            return REPLAY_FILES_RUNNING;
        }
        sound_se(SE_DECIDE, 1.0f);
        message_at(MSG_DELETE, "Delete Replay Data?", 2, AFTER_DELETE);
        g.button = 1;
        return REPLAY_FILES_RUNNING;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || g.count == 0)
        return REPLAY_FILES_RUNNING;
    if (g.saving) {
        sound_se(SE_DECIDE, 1.0f);
        if (on_file) {
            message_at(MSG_OVERWRITE, "Overwrite Replay Data?", 2, AFTER_OVERWRITE);
            g.button = 1;
        } else {
            char name[SAVE_FILE_MAX];
            free_name(name, sizeof name);
            work(WORK_SAVE, name);
        }
        return REPLAY_FILES_RUNNING;
    }
    if (!on_file || g.list[g.cursor].broken) {
        sound_se(SE_ERROR, 1.0f);
        return REPLAY_FILES_RUNNING;
    }
    sound_se(SE_DECIDE, 1.0f);
    work(WORK_LOAD, g.list[g.cursor].file);
    return REPLAY_FILES_RUNNING;
}

static int update_message(float dt)
{
    g.msg_t += dt;
    int hit;
    if (g.buttons == 2 && (mouse_click(&g.button, &hit) || mouse_hover(&g.button, &hit))) {
        if (hit != g.button) /* port: mouse */
            sound_se(SE_CURSOR, 1.0f);
        g.button = hit;
    } else if (g.buttons == 1 && mouse_click(&g.button, &hit)) {
        /* Close: the click's circle closes it */
    } else if (g.buttons == 2 && pad_repeat(PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
        g.button ^= 1;
        sound_se(SE_CURSOR, 1.0f);
    }
    bool cross = pad_pressed(PSP_CTRL_CROSS);
    if (!pad_pressed(PSP_CTRL_CIRCLE) && !cross)
        return REPLAY_FILES_RUNNING;
    bool yes = !cross && g.button == 0;
    sound_se(yes || g.buttons == 1 ? SE_DECIDE : SE_CANCEL, 1.0f);
    g.state = ST_CHOOSE;
    switch (g.after) {
    case AFTER_CLOSE:
        g.state = ST_CLOSED;
        g.notice = false;
        return REPLAY_FILES_DONE;
    case AFTER_DISPLAY:
        if (cross) { /* back to the list (port's choice) */
            g.loaded_ok = false;
            break;
        }
        g.hide_hud = yes;
        message(replay_movie_string(0x7F), 1, AFTER_LOADED);
        break;
    case AFTER_LOADED:
        g.state = ST_CLOSED;
        return REPLAY_FILES_LOADED;
    case AFTER_CREATE:
        if (!yes) {
            g.state = ST_CLOSED;
            return REPLAY_FILES_DONE;
        }
        work(WORK_CREATE, NULL);
        break;
    case AFTER_LIST:
        if (!savedata_list_found()) { /* the folder was just made: list it again */
            g.state = ST_LISTING;
            savedata_list_start(SAVE_REPLAY);
        }
        break;
    case AFTER_OVERWRITE:
        if (yes)
            work(WORK_SAVE, g.list[g.cursor].file);
        break;
    case AFTER_DELETE:
        if (yes)
            work(WORK_DELETE, g.list[g.cursor].file);
        break;
    case AFTER_FOLDERS:
        g.state = ST_FOLDERS;
        replay_folders_relist();
        break;
    case AFTER_NEW_FOLDER:
        if (yes) {
            work(WORK_NEW_FOLDER, NULL);
        } else {
            g.state = ST_FOLDERS;
            replay_folders_relist();
        }
        break;
    case AFTER_CANCEL:
        if (yes) {
            g.state = ST_CLOSED;
            return REPLAY_FILES_DONE;
        }
        g.state = ST_FOLDERS;
        replay_folders_relist();
        break;
    }
    return REPLAY_FILES_RUNNING;
}

int replay_files_update(float dt)
{
    g.t += dt;
    switch (g.state) {
    case ST_LISTING:
        if (!savedata_list_update())
            build();
        return REPLAY_FILES_RUNNING;
    case ST_WORKING:
        if (savedata_io_update())
            return REPLAY_FILES_RUNNING;
        work_done();
        return g.state == ST_CLOSED ? REPLAY_FILES_LOADED : REPLAY_FILES_RUNNING;
    case ST_MESSAGE:
        return update_message(dt);
    case ST_FOLDERS:
        switch (replay_folders_update(dt)) {
        case REPLAY_FOLDERS_PICKED: /* FUN_08a59400: the folder number, then the list again */
            savedata_set_replay_folder(replay_folders_chosen());
            SDL_Log("[replay] folder REPLAY%d chosen", replay_folders_chosen());
            /* fall through */
        case REPLAY_FOLDERS_BACK:
            g.cursor = g.top = 0;
            g.state = ST_LISTING;
            savedata_list_start(SAVE_REPLAY);
            break;
        case REPLAY_FOLDERS_CREATE: /* CSaveMngr type 6, exec 9 */
            g.new_folder = replay_folders_chosen();
            message_at(MSG_NEW_FOLDER, "Create new Replay Data folder?", 2, AFTER_NEW_FOLDER);
            break;
        case REPLAY_FOLDERS_CANCEL: /* exec 0xE */
            message_at(g.saving ? MSG_CANCEL_SAVE : MSG_CANCEL_LOAD,
                       g.saving ? "Cancel saving Replay Data?" : "Cancel loading Replay Data?", 2, AFTER_CANCEL);
            break;
        }
        return REPLAY_FILES_RUNNING;
    case ST_CHOOSE: {
        int r = update_choose();
        if (g.state == ST_CHOOSE)
            update_preview();
        return r;
    }
    default:
        return REPLAY_FILES_DONE;
    }
}

/* ---- drawing ---- */

static TextStyle row_style(uint32_t color)
{
    /* +0xDC / +0xFC (FUN_08b15ee0): font 0, 8 / 12 / 12, line space 4, white / black */
    return text_style(0, 8, 12, 12, 0, 4, color, 0);
}

static void draw_row(int i, int y)
{
    Picture *bg = ui_part(0x82);
    if (bg)
        picture_draw(bg, ROW_X, y, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
    TextStyle white = row_style(0xFFFFFFFF), black = row_style(0xFF000000);
    char text[64];
    if (i >= g.files) { /* type 1: New Data */
        ui_text(edit_string(0x60), &white, ROW_X + 6, y + 7, 1.0f);
        return;
    }
    const Entry *e = &g.list[i];
    snprintf(text, sizeof text, edit_string(0x61), e->file);
    ui_text(text, &white, ROW_X + 6, y + 7, e->broken ? 0.5f : 1.0f);
    /* hour, minute, day, month, year (the entry's +0x1A, +0x1C, +0x18, +0x16, +0x14) */
    snprintf(text, sizeof text, edit_string(0x62), e->mtime.hour, e->mtime.minute, e->mtime.day, e->mtime.month,
             e->mtime.year);
    ui_text(text, &black, ROW_X + 6, y + 0x1C, 1.0f);
}

/* FUN_08a59bc4: the player's team (side 0) at the top in green, the other in red. */
static void draw_panels(void)
{
    const Replay *r = &g.preview;
    for (int side = 0; side < 2; side++) {
        char names[TEAM_CARD_REPLAY_MEMBERS][32] = {{0}};
        const char *np[TEAM_CARD_REPLAY_MEMBERS];
        int spot[TEAM_CARD_REPLAY_MEMBERS] = {-1, -1, -1};
        for (int i = 0; i < r->count; i++) {
            int m = r->member[i];
            if (r->side[i] != side || m < 0 || m >= TEAM_CARD_REPLAY_MEMBERS)
                continue;
            /* the record's name, else the label the battle was set up with (a
             * mission's OKEs have no name in their records) */
            replay_oke_name(r, i, names[m], sizeof names[m]);
            if (!names[m][0] && m < SETUP_TEAM_MAX)
                snprintf(names[m], sizeof names[m], "%s", r->setup.oke[side][m].label);
            spot[m] = r->spot[i];
        }
        for (int m = 0; m < TEAM_CARD_REPLAY_MEMBERS; m++)
            np[m] = names[m];
        /* the Test Program's teams have no name; an arena battle shows the teams' */
        const char *team = r->setup.arena ? r->setup.team_label[side] : NULL;
        team_card_draw_replay(side == 0, team, np, spot, PANEL_X, side == 0 ? PANEL_Y0 : PANEL_Y1);
    }
}

/* CSaveMngr's message window as the owner's PPSSPP shots show it: bf_dlg_w (0xB0)
 * stretched round the text (at least 0xC0 wide, the text 16 in from the left, its
 * lines 16 apart, centred in a top part at least 35 high) with its striped band of
 * 28 at the bottom, centred on (240, 135); Yes / No are the pictures bf_dlgb0 /
 * bf_dlgl0 and bf_dlgb1 / bf_dlgl1 (lit under the cursor), centred about a third
 * and two thirds across. The game's own message class isn't traced; "Close" has no picture in
 * the parts, so the port draws it as a lit button with text. */
#define MSG_BAND 28
static void draw_message(void)
{
    TextStyle st = text_style(0, 8, 12, 12, 1, 4, 0xFF404040, 0);
    int lines = 1, w = ui_text_width(g.msg, &st);
    for (const char *p = g.msg; *p; p++)
        lines += *p == '\n';
    int bw = w + 32 < 0xC0 ? 0xC0 : w + 32;
    int text_h = lines * 16 - 4, top = text_h + 15 < 35 ? 35 : text_h + 15;
    int bh = top + MSG_BAND, bx = 240 - bw / 2, by = 135 - bh / 2;
    Picture *box = ui_part(0xB0);
    if (box)
        ui_frame4(box, bx, by, bw, bh, 8, 8, 8, picture_height(box) - 35);
    else
        ui_popup_frame(bx, by, bw, bh);
    ui_text(g.msg, &st, bx + 16, by + (top - text_h) / 2, 1.0f);
    int band_y = by + top;
    for (int i = 0; i < g.buttons; i++) {
        bool sel = i == g.button;
        if (g.buttons == 1) { /* Close */
            TextStyle bs = text_style(0, 10, 15, 15, 0, 0, 0xFFFFFFFF, 0);
            const char *label = "Close";
            int x2 = 240 - 28, y2 = band_y + (MSG_BAND - 18) / 2;
            ui_fill(x2 + 1, y2, 54, 18, 0xFF595959);
            ui_fill(x2, y2 + 1, 56, 16, 0xFF595959);
            ui_text(label, &bs, 240 - ui_text_width(label, &bs) / 2, y2 + 2, 1.0f);
            mouse_target(&g.button, 0, x2, y2, 56, 18); /* port: mouse */
            break;
        }
        Picture *p = ui_part(i == 0 ? (sel ? 0xB2 : 0xB1) : (sel ? 0xB4 : 0xB3));
        if (p) { /* a third and two thirds across, as measured on two shots */
            int px = (i == 0 ? bx + bw / 3 - 4 : bx + 2 * bw / 3 - 2) - picture_width(p) / 2;
            int py = band_y + (MSG_BAND - picture_height(p)) / 2;
            picture_draw(p, px, py, 0, BLEND_ALPHA, 0xFFFFFFFF, 0, 0);
            mouse_target(&g.button, i, px, py, picture_width(p), picture_height(p)); /* port: mouse */
        }
    }
}

void replay_files_draw(void)
{
    if (g.state == ST_CLOSED)
        return;
    if (g.notice) {
        draw_message();
        return;
    }
    /* the menus' background (bf_back), also over a battle's result */
    Picture *back = ui_part(PART_BF_BACK);
    if (back)
        picture_draw(back, 0, 0, 0, BLEND_REPLACE, 0xFFFFFFFF, 0, 0);
    bool folders = g.state == ST_FOLDERS || (g.state == ST_MESSAGE && g.after >= AFTER_FOLDERS && g.after < AFTER_DISPLAY) ||
                   (g.state == ST_WORKING && g.work == WORK_NEW_FOLDER);
    /* FUN_08a5c154: the title becomes "Select Replay Folder" in the same colour */
    MenuTitle title = {edit_string(folders ? 0x5E : g.saving ? 0x5C : 0x5D), g.saving ? 4 : 6};
    menu_title_draw(&title, 1);
    if (folders) { /* the list window is hidden under it (FUN_08ae6234) */
        replay_folders_draw(g.state == ST_FOLDERS);
        if (g.state == ST_WORKING)
            ui_help_draw(or_text(table_string(HELP_STRINGS, HELP_CREATING), ""));
        if (g.state == ST_MESSAGE) {
            ui_help_draw("");
            draw_message();
        }
        return;
    }
    if (g.state != ST_LISTING && savedata_list_found()) {
        int shown = g.count < ROWS_SHOWN ? g.count : ROWS_SHOWN;
        for (int r = 0; r < shown && g.top + r < g.count; r++) {
            draw_row(g.top + r, ROW_Y + r * ROW_PITCH);
            if (g.state == ST_CHOOSE) /* port: mouse */
                mouse_target(&g.cursor, g.top + r, ROW_X, ROW_Y + r * ROW_PITCH, CURSOR_W, CURSOR_H);
        }
        if (g.count > 0) { /* FUN_08a5996c: the cursor's corners, edges and sides */
            Picture *c = ui_part(0x81);
            float a = g.state == ST_CHOOSE ? ui_pulse(g.t) : 1.0f;
            if (c) {
                uint32_t col = ((uint32_t)(a * 255.0f) << 24) | 0xFFFFFFu;
                int x = ROW_X, y = ROW_Y + (g.cursor - g.top) * ROW_PITCH;
                int pw = picture_width(c), ph = picture_height(c);
                int xs[3] = {x, x + 4, x + CURSOR_W - 4}, ws[3] = {4, CURSOR_W - 8, 4};
                int ys[3] = {y, y + 4, y + CURSOR_H - 4}, hs[3] = {4, CURSOR_H - 8, 4};
                int us[3] = {0, 4, pw - 4}, vs[3] = {0, 4, ph - 4};
                for (int j = 0; j < 3; j++)
                    for (int i = 0; i < 3; i++)
                        if (i != 1 || j != 1)
                            picture_draw_ex(c, xs[i], ys[j], 0, ws[i], hs[j], us[i], vs[j], i == 1 ? pw - 8 : 4,
                                            j == 1 ? ph - 8 : 4, BLEND_ALPHA, col, 0, 0, 0, 0);
            }
        }
        if (g.preview_ok && g.state != ST_WORKING)
            draw_panels();
    }
    /* FUN_08a59464: the bar fills the well while the rows fit in 0xCD (with the list
     * only, as the PPSSPP shot of the missing folder has none) */
    if (g.state != ST_LISTING && savedata_list_found())
        ui_scroll_bar(BAR_X, BAR_Y, BAR_H, g.count > ROWS_SHOWN ? g.count : 1, g.count > ROWS_SHOWN ? ROWS_SHOWN : 1,
                      g.count > ROWS_SHOWN ? g.top : 0);
    TextStyle ks = text_style(0, 6, 12, 12, 0, -1, 0xFFFFFFFF, 0);
    key_guide_draw(edit_string(0x59), ui_part(0xE0), &ks, GUIDE_X, GUIDE_Y, 1.0f);
    int help = -1;
    if (g.state == ST_LISTING)
        help = HELP_CHECKING;
    else if (g.state == ST_CHOOSE)
        help = g.saving ? HELP_SAVE : HELP_LOAD;
    else if (g.state == ST_WORKING)
        help = g.work == WORK_CREATE ? HELP_CREATING
               : g.work == WORK_SAVE ? HELP_SAVING
               : g.work == WORK_LOAD ? HELP_LOADING
                                     : HELP_DELETING;
    /* the help window stays, empty under a message */
    ui_help_draw(help >= 0 ? or_text(table_string(HELP_STRINGS, help), "") : "");
    if (g.state == ST_MESSAGE)
        draw_message();
}
