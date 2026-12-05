/* CReplayFileWnd (ctor FUN_08a5a660, Create FUN_08a5a988, open FUN_08a58dbc, update
 * FUN_08a5ad2c, draw FUN_08a5b7e0): the Save Replay Data and Load Replay Data screen.
 *
 * The screen lists the Replay Data folder's files (ULJM05698REPLAY<n>, the folder
 * number kept in the save) as rows of part 0x82, 0x33 apart, four in view with the
 * scroll bar beside them: "[REPL1.CHE]" and its date (CReplayCameraEditString 0x61 /
 * 0x62), and when saving "New Data" (0x60) after them. The row under the cursor shows
 * the replay's two teams on the right (FUN_08a59bc4: CTeamCardDrawer with the layout
 * at 0x08c26690). Square deletes a file, triangle chooses another folder (the folder
 * window, +0xB8, not ported yet), cross leaves.
 *
 * The game runs the files through CSaveMngr (type 6) and its message window; the port
 * runs them through savedata.c and draws the messages as the owner's PPSSPP shots
 * show them. A replay file holds the port's own record (replay.h), not the game's. */
#ifndef GAME_REPLAY_FILES_H
#define GAME_REPLAY_FILES_H

#include <stdbool.h>

#include "replay.h"

enum { REPLAY_FILES_RUNNING = 1, REPLAY_FILES_LOADED = 2, REPLAY_FILES_DONE = 0 };

/* Opens the screen to save replay_last() (`saving`) or to load a replay. */
void replay_files_open(bool saving);
/* Each frame: REPLAY_FILES_RUNNING, then REPLAY_FILES_DONE once the player leaves (or
 * after a save), or when loading REPLAY_FILES_LOADED with the replay in
 * replay_files_loaded(). */
int replay_files_update(float dt);
void replay_files_draw(void);
bool replay_files_open_now(void);
const Replay *replay_files_loaded(void);
/* Load Replay Data for a movie conversion (replay_movie.h): after the file, Display
 * Mode? and the notice; replay_files_hide_hud() is the answer. */
void replay_files_open_convert(void);
bool replay_files_hide_hud(void);
/* A message alone (one button), for the caller to draw its screen under:
 * replay_files_update() runs it, replay_files_draw() draws only the box. */
void replay_files_notice(const char *text);
bool replay_files_notice_open(void);

#endif
