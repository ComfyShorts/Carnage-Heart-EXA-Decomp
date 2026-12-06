/* Select Replay Folder: the game's CReplayFolderWnd (the Replay Data screen's +0xB8,
 * Create FUN_08a5beac, open FUN_08a5c154, update FUN_08a5db60 / input FUN_08a5e2c4,
 * draw FUN_08a5edf0).
 *
 * The replay folders REPLAY0..REPLAY9 there are, plus one new folder (the first
 * number not used) while there are fewer than ten, stand as folder pictures on a
 * wheel (part 0x83 rp_folder, labels and digits from part 0x84 rp_folder_font); left
 * and right turn it, circle picks the folder at the front (or makes the new one),
 * cross goes back. The Replay Data screen (replay_files.c) shows the messages and
 * makes the folder, as the game's CSaveMngr does for this window. */
#ifndef GAME_REPLAY_FOLDERS_H
#define GAME_REPLAY_FOLDERS_H

#include <stdbool.h>

enum {
    REPLAY_FOLDERS_RUNNING,
    REPLAY_FOLDERS_PICKED, /* an existing folder: replay_folders_chosen() */
    REPLAY_FOLDERS_CREATE, /* the new folder: replay_folders_chosen() is its number */
    REPLAY_FOLDERS_BACK,   /* cross: back to the Replay Data list */
    REPLAY_FOLDERS_CANCEL, /* cross when the list had no folder: ask to cancel */
};

/* cancel_asks: the Replay Data screen opened it because its folder is missing
 * (FUN_08a59630 with 1), so cross asks "Cancel saving / loading Replay Data?". */
void replay_folders_open(bool saving, bool cancel_asks);
/* Lists the folders again (after a folder was made, or a question answered No). */
void replay_folders_relist(void);
int replay_folders_update(float dt);
int replay_folders_chosen(void);
bool replay_folders_listing(void);
/* The wheel, the key guide and (with help) the help line; the Replay Data screen
 * draws the background, the title and its messages over it. */
void replay_folders_draw(bool help);

#endif
