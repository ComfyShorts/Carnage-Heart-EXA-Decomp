/* See replay_movie.h.
 *
 * The game's recorder takes one picture a frame of its main loop (FUN_08b3841c: the
 * displayed frame buffer, FUN_08bc3480) with 1471 or 1472 samples of sound beside it,
 * which make 44100 Hz at 29.97 frames a second. The port's loop runs at its own rate,
 * so a movie clock decides: after each update it adds the update's time and writes a
 * frame for every 1/29.97 s it passed (the last displayed picture, again if the
 * update was long), each with its share of the captured sound.
 *
 * Where the file goes: the game writes ms0:/VIDEO (string 0x08c4e9d4); the name
 * CHEXA001.avi .. CHEXA999.avi is a reading of "%s%03d" (0x08c49c40) beside the name
 * "CHEXA" (0x08c858d0), not traced through. The port uses ms0:/VIDEO when a memory
 * stick folder is mounted (--ms), else a VIDEO folder in its data folder. */
#include "replay_movie.h"

#include "gamedata.h"
#include "ge.h"
#include "movie_avi.h"
#include "portable.h"
#include "psp_shim.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#define T_STRINGS 0x0048777Cu /* 0x08c8b77c: the replay messages' pointers */
#define STRINGS_COUNT 0x8B
#define MOVIE_MAX_S 330 /* FUN_08b38214: 0x14a s */
#define MOVIE_FILES 999

/* The JPEG quality per conversion: the PSP encoder's levels (100 / 20 / 0, table
 * 0x08c4db98) aren't JPEG qualities. These come near the sizes the help text gives
 * (45 / 94 / 228 MB a minute, with 10.6 MB of sound) on battle pictures: a guess. */
static const int k_quality[3] = {60, 88, 100};

static struct {
    int chosen;
    bool hide_hud;
    MovieAvi *avi;
    bool hud_off; /* the running movie's Display Mode */
    double clock;  /* movie seconds the updates have reached */
    int samples;   /* sound samples written */
    int status;    /* a write failed: MOVIE_NO_SPACE */
    uint32_t *px;
    int16_t *snd;
    char path[1200];
} g = {.chosen = -1};

const char *replay_movie_string(int id)
{
    if (id < 0 || id >= STRINGS_COUNT)
        return "";
    const char *s = gamedata_string(gamedata_word(T_STRINGS + 4u * (uint32_t)id, 0));
    return s ? s : "";
}

void replay_movie_choose(int quality, bool hide_hud)
{
    g.chosen = quality >= MOVIE_LOW && quality <= MOVIE_HIGH ? quality : -1;
    g.hide_hud = hide_hud;
}

int replay_movie_chosen(void) { return g.chosen; }
bool replay_movie_active(void) { return g.avi != NULL; }
bool replay_movie_hide_hud(void) { return g.avi && g.hud_off; }
const char *replay_movie_path(void) { return g.path; }

static bool movie_folder(char *out, size_t cap)
{
    char host[1100];
    if (psp_io_host_path("ms0:/VIDEO", host, sizeof host))
        snprintf(out, cap, "%s", host);
    else
        portable_data_path("VIDEO", out, cap);
    if (!SDL_GetPathInfo(out, NULL) && !SDL_CreateDirectory(out)) {
        SDL_Log("[movie] can't make the folder %s: %s", out, SDL_GetError());
        return false;
    }
    return true;
}

int replay_movie_start(void)
{
    int q = g.chosen;
    g.chosen = -1;
    if (q < 0 || g.avi)
        return MOVIE_FAILED;
    char dir[1100];
    if (!movie_folder(dir, sizeof dir))
        return MOVIE_NO_MEDIA;
    int n = 1;
    for (; n <= MOVIE_FILES; n++) {
        snprintf(g.path, sizeof g.path, "%s/CHEXA%03d.avi", dir, n);
        if (!SDL_GetPathInfo(g.path, NULL))
            break;
    }
    if (n > MOVIE_FILES) {
        SDL_Log("[movie] %s already holds %d movies", dir, MOVIE_FILES);
        return MOVIE_FULL_FOLDER;
    }
    if (!g.px)
        g.px = malloc(MOVIE_W * MOVIE_H * 4);
    if (!g.snd)
        g.snd = malloc(2000 * 4);
    g.avi = g.px && g.snd ? movie_avi_open(g.path, k_quality[q]) : NULL;
    if (!g.avi) {
        SDL_Log("[movie] can't write %s", g.path);
        return MOVIE_FAILED;
    }
    psp_audio_capture_start();
    g.hud_off = g.hide_hud;
    g.clock = 0.0;
    g.samples = 0;
    g.status = MOVIE_DONE;
    SDL_Log("[movie] converting to %s (quality %d%s)", g.path, k_quality[q], g.hud_off ? ", Display Mode" : "");
    return MOVIE_DONE;
}

void replay_movie_tick(float dt)
{
    if (!g.avi || g.status != MOVIE_DONE)
        return;
    g.clock += dt;
    int want = (int)(g.clock * MOVIE_RATE / 1000.0);
    if (want > MOVIE_MAX_S * MOVIE_RATE / 1000)
        want = MOVIE_MAX_S * MOVIE_RATE / 1000;
    if (movie_avi_frames(g.avi) >= want)
        return;
    if (!psp_display_snapshot(g.px, NULL))
        return;
    while (movie_avi_frames(g.avi) < want) {
        int f = movie_avi_frames(g.avi) + 1;
        int total = (int)((int64_t)f * MOVIE_AUDIO_HZ * 1000 / MOVIE_RATE), n = total - g.samples;
        if (n > 2000)
            n = 2000;
        psp_audio_capture_read(g.snd, n);
        if (!movie_avi_frame(g.avi, g.px) || !movie_avi_audio(g.avi, g.snd, n)) {
            SDL_Log("[movie] writing %s failed after %d frames", g.path, f - 1);
            g.status = MOVIE_NO_SPACE;
            return;
        }
        g.samples += n;
    }
}

int replay_movie_finish(bool stopped)
{
    if (!g.avi)
        return MOVIE_FAILED;
    psp_audio_capture_stop();
    int frames = movie_avi_frames(g.avi);
    bool ok = movie_avi_close(g.avi);
    g.avi = NULL;
    int status = g.status != MOVIE_DONE ? g.status : !ok ? MOVIE_CORRUPT : stopped ? MOVIE_STOPPED : MOVIE_DONE;
    SDL_Log("[movie] %s: %d frames (%.1f s)%s", g.path, frames, frames * 1000.0 / MOVIE_RATE,
            status == MOVIE_DONE ? "" : status == MOVIE_STOPPED ? ", stopped" : ", failed");
    return status;
}
