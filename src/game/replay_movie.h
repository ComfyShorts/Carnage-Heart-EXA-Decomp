/* The replay movie conversion (System Menu > Replay > Convert to Low / S. / H. Res.):
 * a replay played back while every frame and its sound go into a .avi file.
 *
 * The game (FUN_08b37a34 start, FUN_08b37bcc each frame from the main loop, FUN_08b37bb8
 * stop, FUN_08b383c8 close) keeps a status that picks the closing message: string
 * 0x80 + status (0 completed, 1 stopped with SELECT, 2 the media is full, 3-8 couldn't
 * start, 9-10 a corrupt file). */
#ifndef GAME_REPLAY_MOVIE_H
#define GAME_REPLAY_MOVIE_H

#include <stdbool.h>

enum {
    MOVIE_LOW, MOVIE_STANDARD, MOVIE_HIGH, /* Convert to Low / S. / H. Res. */
};

enum {
    MOVIE_DONE = 0, MOVIE_STOPPED = 1, MOVIE_NO_SPACE = 2, MOVIE_FULL_FOLDER = 4, MOVIE_NO_MEDIA = 6,
    MOVIE_FAILED = 8, MOVIE_CORRUPT = 10,
};

/* The replay message table (0x08c8b77c, read from the EBOOT): 0x7E Display Mode?,
 * 0x7F the notice before converting, 0x80 + status the closing messages. */
const char *replay_movie_string(int id);

/* The System Menu's choice, kept until the replay starts: `quality` MOVIE_LOW..HIGH, or
 * -1 for none (Play Replay); `hide_hud` = Display Mode (0x7E answered Yes). */
void replay_movie_choose(int quality, bool hide_hud);
int replay_movie_chosen(void);

/* Opens the file and starts the sound capture; returns MOVIE_DONE or a couldn't-start
 * status. */
int replay_movie_start(void);
bool replay_movie_active(void);
bool replay_movie_hide_hud(void);
/* After each update while active: the frames the movie's clock reached, `dt` later. */
void replay_movie_tick(float dt);
/* Closes the file; `stopped` = SELECT. Returns the status (MOVIE_DONE / STOPPED / ...). */
int replay_movie_finish(bool stopped);
/* The path of the last file, for the log and tests. */
const char *replay_movie_path(void);

#endif
