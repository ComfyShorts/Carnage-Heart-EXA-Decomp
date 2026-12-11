/* CSaveMngr's file list: see save_files.h. The rows' look (frame, cursor, where the
 * name and date sit) is the port's; the game draws its own list window. */
#include "save_files.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "font.h"
#include "gamedata.h"
#include "mouse.h"
#include "osk.h"
#include "pad.h"
#include "psp_shim.h"
#include "sound.h"

#define STR_NEW_DATA 0x00420548u   /* "New Data" (0x08c857c8) */
#define STR_DATE 0x0042055Cu       /* "     %02d:%02d %02d/%02d/%04d" (0x08c857d0) */
#define STR_ENTER_NAME 0x004243F0u /* "Enter data name." (0x08c88cac -> 0x08c283f0) */
#define STR_NAME_RULE 0x00436DC4u  /* "A - Z and 0 - 9 can be used for the data name..." */
#define STR_NO_PTR (0x00466D50u + 4u * 32u) /* CBattleTestString 32, "No" */
/* The transfer kinds' own texts (CSaveMngr types 5, 7, 8):
 *   - the messages, 0x19 pointers a type from 0x0048779C (Team, then Match, then
 *     Rating Result: 3 "loaded", 4 "saved", 7 "Overwrite ...?", 9 "... same name.
 *     Overwrite?", 13 "There's no ... in the recording media.", 19 "... is corrupt.");
 *   - the help lines (0x00484C18, 4 bytes an id): 2 / 3 Team, 9 / 0xA Match, 0x10
 *     Rating Result (save / load);
 *   - the default name (FUN_08a62160 with FUN_08a65374 / FUN_08a6556c / FUN_08a65764):
 *     "TEAM%d" / "MATC%d" / "RATE%d" with the first number 1-1024 no file has. */
#define STR_XFER_MSG 0x0048779Cu
#define STR_XFER_MSG_COUNT 0x19
#define STR_SAVE_HELP 0x00484C18u
#define STR_DEFAULT_NAME_PTR 0x00486024u /* 0x08c8a024: "TEAM%d", "MATC%d", "RATE%d" */

#define LIST_X 120
#define LIST_Y 2
#define LIST_W 240

enum { ST_LISTING, ST_CHOOSING, ST_ASK, ST_NAMING };

static const char *no_string(void)
{
    uint32_t p = gamedata_word(STR_NO_PTR, 0);
    return p ? gamedata_string(p >= 0x08804000u ? p - 0x08804000u : p) : "No";
}

static const char *str_or(uint32_t addr, const char *fallback)
{
    const char *s = gamedata_string(addr);
    return s ? s : fallback;
}

static const char *ptr_or(uint32_t table, int i, const char *fallback)
{
    uint32_t p = gamedata_word(table + 4u * (uint32_t)i, 0);
    if (p >= 0x08804000u)
        p -= 0x08804000u;
    return p ? str_or(p, fallback) : fallback;
}

/* Team 0, Match 1, Rating Result 2; -1 for the game saves. */
static int transfer_index(SaveKind kind)
{
    return kind == SAVE_TEAM ? 0 : kind == SAVE_MATCH ? 1 : kind == SAVE_RATE ? 2 : -1;
}

const char *save_files_message(SaveKind kind, int id, const char *fallback)
{
    int t = transfer_index(kind);
    if (t < 0 || id < 0 || id >= STR_XFER_MSG_COUNT)
        return fallback;
    return ptr_or(STR_XFER_MSG + 4u * STR_XFER_MSG_COUNT * (uint32_t)t, id, fallback);
}

static const char *help_line(SaveKind kind, bool saving, const char *fallback)
{
    static const int ids[3][2] = {{3, 2}, {0xA, 9}, {0x10, 0x10}};
    int t = transfer_index(kind);
    return t < 0 ? fallback : ptr_or(STR_SAVE_HELP, ids[t][saving], fallback);
}

/* The keyboard's first text: "NEWDATA", or the transfer kind's free name. */
static void default_name(SaveKind kind, char *out, size_t n)
{
    int t = transfer_index(kind);
    const char *fmt = t < 0 ? NULL : ptr_or(STR_DEFAULT_NAME_PTR, t, NULL);
    static const char *fallback[3] = {"TEAM%d", "MATC%d", "RATE%d"};
    if (t < 0) {
        snprintf(out, n, "NEWDATA");
        return;
    }
    if (!fmt || strstr(fmt, "%d") == NULL || strchr(fmt, '%') != strrchr(fmt, '%'))
        fmt = fallback[t];
    size_t plen = (size_t)(strchr(fmt, '%') - fmt);
    const SaveListEntry *l;
    int count = savedata_list(&l);
    static bool used[0x401];
    memset(used, 0, sizeof used);
    for (int i = 0; i < count; i++) {
        if (strncmp(l[i].file, fmt, plen))
            continue;
        int v = -1;
        for (size_t k = plen; k < plen + 4 && l[i].file[k]; k++) /* FUN_08a6556c reads 4 digits */
            if (l[i].file[k] >= '0' && l[i].file[k] <= '9')
                v = (v < 0 ? 0 : v * 10) + (l[i].file[k] - '0');
        if (v >= 0 && v < 0x401)
            used[v] = true;
    }
    int v = 1;
    while (v < 0x401 && used[v])
        v++;
    snprintf(out, n, fmt, v);
}

/* The files listed (the list's own count; New Data, when there, comes after them). */
static int files(const SaveListEntry **list)
{
    return savedata_list(list);
}

static bool is_new_entry(const SaveFiles *f, int i)
{
    const SaveListEntry *l;
    return f->saving && i >= files(&l);
}

bool save_files_name_ok(const char *name)
{
    size_t n = strlen(name);
    if (n == 0 || n > SAVE_NAME_INPUT)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!(isupper((unsigned char)name[i]) || isdigit((unsigned char)name[i])))
            return false;
    return strncmp(name, "ICON", 4) && strncmp(name, "PIC", 3) && strncmp(name, "SND", 3);
}

void save_files_open(SaveFiles *f, SaveKind kind, bool saving)
{
    memset(f, 0, sizeof *f);
    f->kind = kind;
    f->saving = saving;
    f->state = ST_LISTING;
    savedata_list_start(kind);
}

static void build(SaveFiles *f)
{
    const SaveListEntry *l;
    int n = files(&l);
    f->count = n + (f->saving && n < SAVE_LIST_MAX ? 1 : 0); /* FUN_08a672f8: < 0x400 */
    f->top = f->cursor = 0;
    f->state = ST_CHOOSING;
    if (f->count == 0)
        f->msg = savedata_result() ? "The save data couldn't be read."
                 : f->kind == SAVE_STORY ? "There is no Story Data."
                 : f->kind == SAVE_BATTLE ? "There is no Battle Data."
                                          : save_files_message(f->kind, 13, "There is no data.");
    else
        f->msg = help_line(f->kind, f->saving, f->saving ? "Choose where to save." : "Choose the data to load.");
}

static void choose(SaveFiles *f, const char *file)
{
    snprintf(f->chosen, sizeof f->chosen, "%s", file);
}

/* The cursor and the scroll as FUN_08a676f0 moves them: within the shown rows first,
 * then the list under them. */
static void move(SaveFiles *f, int d)
{
    int c = f->cursor + d;
    if (c < 0 || c >= f->count)
        return;
    f->cursor = c;
    if (f->cursor < f->top)
        f->top = f->cursor;
    if (f->cursor >= f->top + SAVE_FILES_ROWS)
        f->top = f->cursor - SAVE_FILES_ROWS + 1;
    sound_se(9, 1.0f);
}

int save_files_update(SaveFiles *f, float dt)
{
    const SaveListEntry *l;
    switch (f->state) {
    case ST_LISTING:
        if (!savedata_list_update())
            build(f);
        return SAVE_FILES_RUNNING;
    case ST_ASK: {
        int r = ui_ask_update(&f->ask, dt);
        if (r < 0)
            return SAVE_FILES_RUNNING;
        f->state = ST_CHOOSING;
        if (r == 1)
            return SAVE_FILES_CHOSEN;
        return SAVE_FILES_RUNNING;
    }
    case ST_NAMING: {
        int r = osk_update();
        if (r == OSK_RUNNING)
            return SAVE_FILES_RUNNING;
        f->state = ST_CHOOSING;
        if (r != OSK_OK)
            return SAVE_FILES_RUNNING;
        char name[OSK_TEXT_MAX];
        snprintf(name, sizeof name, "%s", osk_text());
        for (char *p = name; *p; p++)
            *p = (char)toupper((unsigned char)*p);
        if (!save_files_name_ok(name)) {
            f->msg = str_or(STR_NAME_RULE, "Use A-Z and 0-9 for the name.");
            sound_se(SE_CANCEL, 1.0f);
            return SAVE_FILES_RUNNING;
        }
        char file[SAVE_FILE_MAX];
        snprintf(file, sizeof file, "%.8s.CHE", name);
        choose(f, file);
        int n = files(&l);
        for (int i = 0; i < n; i++)
            if (!strcmp(l[i].file, file)) { /* the name is taken: ask as for a file */
                ui_ask_open(&f->ask, save_files_message(f->kind, 9, "Data with the same name exists. Overwrite?"),
                            design_string(5, 1), no_string(), 1);
                f->state = ST_ASK;
                return SAVE_FILES_RUNNING;
            }
        return SAVE_FILES_CHOSEN;
    }
    }
    /* choosing; the port's mouse first (mouse.h): the row under the pointer */
    int hit;
    if ((mouse_click(f, &hit) || mouse_hover(f, &hit)) && hit < f->count && hit != f->cursor)
        move(f, hit - f->cursor);
    if (pad_repeat(PSP_CTRL_UP))
        move(f, -1);
    else if (pad_repeat(PSP_CTRL_DOWN))
        move(f, 1);
    if (pad_pressed(PSP_CTRL_CROSS)) {
        sound_se(SE_CANCEL, 1.0f);
        return SAVE_FILES_CANCEL;
    }
    if (!pad_pressed(PSP_CTRL_CIRCLE) || f->count == 0)
        return SAVE_FILES_RUNNING;
    sound_se(SE_DECIDE, 1.0f);
    int n = files(&l);
    if (is_new_entry(f, f->cursor)) {
        char first[SAVE_FILE_MAX];
        default_name(f->kind, first, sizeof first);
        osk_open(str_or(STR_ENTER_NAME, "Enter data name."), first, SAVE_NAME_INPUT);
        f->state = ST_NAMING;
        return SAVE_FILES_RUNNING;
    }
    if (f->cursor >= n)
        return SAVE_FILES_RUNNING;
    const SaveListEntry *e = &l[f->cursor];
    choose(f, e->file);
    if (f->saving) {
        ui_ask_open(&f->ask, save_files_message(f->kind, 7, "Overwrite this data?"), design_string(5, 1), no_string(), 1);
        f->state = ST_ASK;
        return SAVE_FILES_RUNNING;
    }
    if (e->broken) {
        f->msg = save_files_message(f->kind, 19, "This data is damaged.");
        return SAVE_FILES_RUNNING;
    }
    return SAVE_FILES_CHOSEN;
}

void save_files_draw(const SaveFiles *f)
{
    if (f->state == ST_LISTING)
        return;
    const SaveListEntry *l;
    int n = files(&l);
    int rows = f->count < SAVE_FILES_ROWS ? (f->count ? f->count : 1) : SAVE_FILES_ROWS;
    TextStyle ts = text_style(0, 6, 12, 12, 0, 0, 0xFF303030, 0);
    TextStyle small = text_style(0, 5, 10, 10, 0, 0, 0xFF505050, 0);
    ui_frame(ui_part(PART_BF_SWND4), LIST_X, LIST_Y, LIST_W, 22 + rows * SAVE_FILES_PITCH, 8, 1.0f);
    uint32_t title = f->kind == SAVE_STORY   ? 0x00437D58u  /* "Story Data" */
                     : f->kind == SAVE_MATCH ? 0x00437D8Cu  /* "Match Data folder" */
                     : f->kind == SAVE_RATE  ? 0x00437DA0u  /* "Rating Result Data folder" */
                     : f->kind == SAVE_TEAM  ? 0x00437D78u  /* "Team Data folder" */
                                             : 0x00437D64u; /* "Battle Data" */
    ui_text(gamedata_string(title), &ts, LIST_X + 12, LIST_Y + 5, 1.0f);
    for (int r = 0; r < rows && f->top + r < f->count; r++) {
        int i = f->top + r, y = LIST_Y + 20 + r * SAVE_FILES_PITCH;
        if (i == f->cursor)
            ui_fill(LIST_X + 8, y, LIST_W - 16, SAVE_FILES_PITCH - 3, 0x60FFC080);
        if (f->state == ST_CHOOSING)
            mouse_target(f, i, LIST_X + 8, y, LIST_W - 16, SAVE_FILES_PITCH);
        if (i >= n) {
            ui_text(str_or(STR_NEW_DATA, "New Data"), &ts, LIST_X + 16, y + 6, 1.0f);
            continue;
        }
        char name[SAVE_FILE_MAX], date[64];
        snprintf(name, sizeof name, "%.*s", (int)strlen(l[i].file) - 4, l[i].file);
        ui_text(name, &ts, LIST_X + 16, y + 6, l[i].broken ? 0.5f : 1.0f);
        const ScePspDateTime *t = &l[i].mtime;
        const char *fmt = str_or(STR_DATE, "     %02d:%02d %02d/%02d/%04d");
        snprintf(date, sizeof date, fmt, t->hour, t->minute, t->month, t->day, t->year);
        ui_text(date, &small, LIST_X + 16, y + 24, 1.0f);
    }
    if (f->top > 0)
        ui_text("^", &ts, LIST_X + LIST_W - 20, LIST_Y + 5, 1.0f);
    if (f->top + rows < f->count)
        ui_text("v", &ts, LIST_X + LIST_W - 20, LIST_Y + 20 + rows * SAVE_FILES_PITCH - 12, 1.0f);
    if (f->msg)
        ui_help_draw(f->msg);
    if (f->state == ST_ASK)
        ui_ask_draw(&f->ask);
    if (f->state == ST_NAMING)
        osk_draw();
}

const char *save_files_cursor_file(const SaveFiles *f)
{
    if (f->state != ST_CHOOSING || f->count == 0 || is_new_entry(f, f->cursor))
        return NULL;
    const SaveListEntry *l;
    int n = files(&l);
    return f->cursor < n ? l[f->cursor].file : NULL;
}

bool save_files_choosing(const SaveFiles *f)
{
    return f->state == ST_CHOOSING;
}
