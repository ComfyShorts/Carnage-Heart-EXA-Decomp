/* A Motion JPEG .avi writer for the replay movie conversion (System Menu > Replay >
 * Convert to Low / S. / H. Res.).
 *
 * The game records through a movie library linked into its EBOOT (FUN_08b39e5c and
 * the code round it): an AVI ("00dc" video chunks, "01wb" audio chunks) of 480 x 272
 * frames at 30 x 0.999 a second (rate 30 x 99900 over 100000), JPEG pictures from the
 * PSP's JPEG encoder (FUN_08b744a8 / FUN_08b74424, its level 100 / 20 / 0 for Low / S. /
 * H. Res., table 0x08c4db98) and 16-bit stereo sound at 44100 Hz (0x08c4dba4 row 2),
 * at most 330 s, in ms0:/VIDEO with the title "Carnage Heart EXA", up to 999 files.
 *
 * The port writes the same kind of file with its own baseline JPEG encoder (4:2:0,
 * the JPEG standard's example tables scaled by a quality) and its own AVI writer. The
 * PSP encoder's level isn't a JPEG quality; the port's qualities per resolution are
 * picked to come near the sizes the game's help gives (45 / 94 / 228 MB a minute): a
 * guess. */
#ifndef GAME_MOVIE_AVI_H
#define GAME_MOVIE_AVI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MOVIE_W 480
#define MOVIE_H 272
#define MOVIE_RATE 29970 /* frames per 1000 s (30 x 99900 / 100000) */
#define MOVIE_AUDIO_HZ 44100

typedef struct MovieAvi MovieAvi;

/* Opens `path` for writing; `quality` 1-100 (JPEG). NULL on failure. */
MovieAvi *movie_avi_open(const char *path, int quality);
/* One frame: `rgba` is 480 x 272 pixels, R in the low byte. False on a write error. */
bool movie_avi_frame(MovieAvi *m, const uint32_t *rgba);
/* Sound for the frames so far: `frames` stereo 16-bit samples. */
bool movie_avi_audio(MovieAvi *m, const int16_t *stereo, int frames);
/* Finishes the headers and the index and closes the file. False on a write error. */
bool movie_avi_close(MovieAvi *m);
int movie_avi_frames(const MovieAvi *m);
uint64_t movie_avi_bytes(const MovieAvi *m);

/* A JPEG of `rgba` (w x h, w and h multiples of 16) into `out` (cap bytes). Returns
 * its size, 0 if it didn't fit. For the test. */
size_t movie_jpeg_encode(const uint32_t *rgba, int w, int h, int quality, uint8_t *out, size_t cap);

#endif
