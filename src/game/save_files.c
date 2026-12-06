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
                 : f->kind == SAVE_STORY ? "There is no Story Data." : "There is no Battle Data.";
    else
        f->msg = f->saving ? "Choose where to save." : "Choose the data to load.";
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
                ui_ask_open(&f->ask, "Data with the same name exists. Overwrite?", design_string(5, 1),
                            no_string(), 1);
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
        osk_open(str_or(STR_ENTER_NAME, "Enter data name."), "NEWDATA", SAVE_NAME_INPUT);
        f->state = ST_NAMING;
        return SAVE_FILES_RUNNING;
    }
    if (f->cursor >= n)
        return SAVE_FILES_RUNNING;
    const SaveListEntry *e = &l[f->cursor];
    choose(f, e->file);
    if (f->saving) {
        ui_ask_open(&f->ask, "Overwrite this data?", design_string(5, 1), no_string(), 1);
        f->state = ST_ASK;
        return SAVE_FILES_RUNNING;
    }
    if (e->broken) {
        f->msg = "This data is damaged.";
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
    ui_text(gamedata_string(f->kind == SAVE_STORY ? 0x00437D58u : 0x00437D64u), &ts, LIST_X + 12, LIST_Y + 5, 1.0f);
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
