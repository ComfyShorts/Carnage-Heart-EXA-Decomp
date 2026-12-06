/* The Chip Grid Library: a PC port mod feature, not in the PSP game (see
 * docs/mod-features/chip-grid-library.md). Whole chip programs (a card's
 * SoftwareDataBase: the main program, both sub-programs, starts and counter names)
 * saved under a name with an optional note, to load into any OKE later.
 *
 * This file is the storage only: one text file per grid in the port's data folder,
 * data/chip-library/grid-NNNN.txt (portable_data_dir; never the repo). The screen is
 * chiplib_screen.c. Saved grids are the player's own programs: nothing from the game's
 * files is written there.
 *
 * File format (plain text, UTF-8, "\n" or "\r\n" line ends):
 *   CHEXA CHIP GRID 1
 *   number: 7
 *   name: Sniper loop
 *   saved: 2026-12-06 23:40
 *   source: SAMPLE OKE        (the card the grid was saved from)
 *   capacity: 36
 *   program:
 *   <the SoftwareDataBase's 0xA60 bytes in hex, 64 digits a line>
 *   note:
 *   <the note, every line to the end of the file>
 * Unknown "key: value" lines are skipped, so later versions can add keys. */
#ifndef GAME_CHIPLIB_H
#define GAME_CHIPLIB_H

#include <stdbool.h>

#include "okedb.h"

#define CHIPLIB_NAME_MAX 40
#define CHIPLIB_SOURCE_MAX 31
#define CHIPLIB_MAX 999

/* The four chip kinds, in pgchip_kind's numbering (the game's table 0x08C1CBE4):
 * Process (NOP, Wait, counters...), Conditional Branch (the judges), Action Order
 * (Move, Attack, Fire...), Direction Order (Lock-On, Altitude, Option, Camera...). */
enum { CHIPLIB_PROCESS = 0, CHIPLIB_BRANCH = 1, CHIPLIB_ACTION = 2, CHIPLIB_DIRECTION = 3, CHIPLIB_KINDS = 4 };

typedef struct ChipLibEntry {
    int number;                         /* save order, never reused */
    char name[CHIPLIB_NAME_MAX + 1];
    char saved[20];                     /* "YYYY-MM-DD HH:MM", local time */
    char source[CHIPLIB_SOURCE_MAX + 1];
    int capacity;                       /* 16, 36, 100 or 323 */
    SoftwareDataBase sw;
    char *note;                         /* never NULL once loaded ("" for none) */
    int counts[CHIPLIB_KINDS];          /* by kind, worked out from sw on load */
    int total;
    bool subs_used;                     /* a chip in sub-program 1 or 2 */
} ChipLibEntry;

/* The folder (ending in a separator). Default: <data>/chip-library/. Tests set it. */
void chiplib_set_dir(const char *dir);
const char *chiplib_dir(void);

/* Reads every grid file; returns the count. The list is in number order. */
int chiplib_load(void);
int chiplib_count(void);
ChipLibEntry *chiplib_get(int i);
int chiplib_index_of_number(int number);

/* A program's Memory Capacity by its main program's width: 4 -> 16, 6 -> 36,
 * 10 -> 100, 15 -> 323 (15 x 15 + two 7 x 7 sub-programs); 0 for anything else. */
int chiplib_capacity(const SoftwareDataBase *sw);
/* Chips (Return marks don't count) by kind into counts[4]; returns the total. */
int chiplib_count_chips(const SoftwareDataBase *sw, int counts[CHIPLIB_KINDS], bool *subs_used);

/* A new entry from `sw`, numbered after the highest number used, saved at once.
 * Returns its index, -1 when the file can't be written. */
int chiplib_add(const SoftwareDataBase *sw, const char *name, const char *source);
/* Writes entry i's file again (after a rename, note or overwrite). */
bool chiplib_write(int i);
/* Takes the program again from `sw` (Overwrite): date and source updated. */
bool chiplib_overwrite(int i, const SoftwareDataBase *sw, const char *source);
void chiplib_set_note(int i, const char *note);
void chiplib_set_name(int i, const char *name);
/* Deletes the file and the entry. */
bool chiplib_remove(int i);

/* For tests: the text of entry e, and an entry read back from such a text. The
 * returned text is the caller's (SDL_free). */
char *chiplib_format(const ChipLibEntry *e);
bool chiplib_parse(const char *text, ChipLibEntry *e);
void chiplib_free_entry(ChipLibEntry *e);

#endif
