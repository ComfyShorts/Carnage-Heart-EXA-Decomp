/* CSaveMngr's file list (UpdateSelectFileList FUN_08a676f0, built by FUN_08a672f8):
 * the Story Data or Battle Data files to load from or save to.
 *
 * The game keeps any number of saves of a kind, each a file in the kind's folder
 * (ULJM05698S / ULJM05698B, "<NAME>.CHE"). The list holds up to 0x400 of them (the
 * FILES buffer); when saving, a "New Data" entry follows the files (type 1, while the
 * list has fewer than 0x400). Four rows show at a time, 0x33 apart, and scroll.
 * Choosing a file to save over asks first; New Data opens the keyboard on "NEWDATA"
 * (FUN_08a62160: the name-entry title, up to 8 characters), and a name that's taken asks
 * to overwrite. The name rule is the game's help line: A-Z and 0-9, not starting with
 * ICON, PIC or SND. */
#ifndef GAME_SAVE_FILES_H
#define GAME_SAVE_FILES_H

#include <stdbool.h>

#include "savedata.h"
#include "ui.h"

#define SAVE_FILES_ROWS 4      /* FUN_08a676f0: min(count, 4) rows */
#define SAVE_FILES_PITCH 0x33  /* the row height */
#define SAVE_NAME_INPUT 8      /* FUN_08a62160's limit */

enum { SAVE_FILES_RUNNING = 1, SAVE_FILES_CHOSEN = 2, SAVE_FILES_CANCEL = 0 };

typedef struct SaveFiles {
    SaveKind kind;
    bool saving;
    int state;
    int count;           /* entries, New Data included */
    int top, cursor;     /* +0x34 the first row shown, the entry under the cursor */
    char chosen[SAVE_FILE_MAX];
    const char *msg;     /* the help line */
    UiAsk ask;
} SaveFiles;

/* Starts listing the kind's files: to load from (`saving` false) or save to. */
void save_files_open(SaveFiles *f, SaveKind kind, bool saving);
/* Each frame: SAVE_FILES_RUNNING, then SAVE_FILES_CHOSEN (the file is in f->chosen)
 * or SAVE_FILES_CANCEL once. */
int save_files_update(SaveFiles *f, float dt);
void save_files_draw(const SaveFiles *f);

/* The file under the cursor while choosing (not New Data), else NULL. */
const char *save_files_cursor_file(const SaveFiles *f);
bool save_files_choosing(const SaveFiles *f);

/* A transfer kind's CSaveMngr message `id` (0x0048779C's tables, see save_files.c),
 * or `fallback` (the game saves, no EBOOT). */
const char *save_files_message(SaveKind kind, int id, const char *fallback);

/* Whether `name` (without ".CHE") is a name the game takes. */
bool save_files_name_ok(const char *name);

#endif
