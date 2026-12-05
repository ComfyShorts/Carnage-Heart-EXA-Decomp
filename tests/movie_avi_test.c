/* Checks the replay movie writer (movie_avi.c): a JPEG has the right markers and
 * size, and an AVI of a few frames and some sound has consistent RIFF sizes, the frame
 * count in its headers and an index entry per chunk.
 * `chexa-movie-avi-test [out.avi]` keeps the file so a player (or ffprobe) can open it. */
#include "movie_avi.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void picture(uint32_t *px, int t)
{
    for (int y = 0; y < MOVIE_H; y++)
        for (int x = 0; x < MOVIE_W; x++) {
            uint32_t r = (x + t * 4) & 0xFF, g = (y * 255) / MOVIE_H, b = ((x / 32 + y / 32) & 1) ? 200 : 40;
            px[y * MOVIE_W + x] = r | g << 8 | b << 16 | 0xFF000000u;
        }
}

int main(int argc, char **argv)
{
    uint32_t *px = malloc(MOVIE_W * MOVIE_H * 4);
    picture(px, 0);

    size_t cap = 1 << 20;
    uint8_t *jpg = malloc(cap);
    size_t n = movie_jpeg_encode(px, MOVIE_W, MOVIE_H, 75, jpg, cap);
    CHECK(n > 1000, "jpeg size %zu", n);
    CHECK(jpg[0] == 0xFF && jpg[1] == 0xD8, "no SOI");
    CHECK(jpg[n - 2] == 0xFF && jpg[n - 1] == 0xD9, "no EOI");
    size_t lo = movie_jpeg_encode(px, MOVIE_W, MOVIE_H, 20, jpg, cap);
    size_t hi = movie_jpeg_encode(px, MOVIE_W, MOVIE_H, 95, jpg, cap);
    CHECK(lo < n && n < hi, "sizes not ordered by quality: %zu %zu %zu", lo, n, hi);
    CHECK(movie_jpeg_encode(px, MOVIE_W, MOVIE_H, 75, jpg, 100) == 0, "small buffer not refused");

    const char *path = argc > 1 ? argv[1] : "movie_avi_test.avi";
    MovieAvi *m = movie_avi_open(path, 75);
    CHECK(m != NULL, "open %s", path);
    if (!m)
        return 1;
    int16_t snd[1600 * 2];
    int frames = 45, sent = 0;
    for (int f = 0; f < frames; f++) {
        picture(px, f);
        CHECK(movie_avi_frame(m, px), "frame %d", f);
        /* 44100 / 29.97 = 1471.47 samples a frame */
        int want = (int)((double)(f + 1) * MOVIE_AUDIO_HZ * 1000 / MOVIE_RATE) - sent;
        for (int i = 0; i < want; i++) {
            int16_t v = (int16_t)(8000 * sin((sent + i) * 2 * 3.14159265 * 440 / MOVIE_AUDIO_HZ));
            snd[i * 2] = snd[i * 2 + 1] = v;
        }
        CHECK(movie_avi_audio(m, snd, want), "audio %d", f);
        sent += want;
    }
    CHECK(movie_avi_frames(m) == frames, "frames %d", movie_avi_frames(m));
    CHECK(movie_avi_close(m), "close");

    FILE *fp = fopen(path, "rb");
    CHECK(fp != NULL, "reopen");
    if (!fp)
        return 1;
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *b = malloc(size);
    CHECK(fread(b, 1, size, fp) == (size_t)size, "read");
    fclose(fp);

    CHECK(!memcmp(b, "RIFF", 4) && !memcmp(b + 8, "AVI ", 4), "not RIFF AVI");
    CHECK(rd32(b + 4) + 8 == (uint32_t)size, "RIFF size %u vs %ld", rd32(b + 4), size);
    CHECK(rd32(b + 48) == (uint32_t)frames, "avih frames %u", rd32(b + 48));
    CHECK(rd32(b + 64) == MOVIE_W && rd32(b + 68) == MOVIE_H, "avih size");
    CHECK(rd32(b + 140) == (uint32_t)frames, "video length %u", rd32(b + 140));
    CHECK(rd32(b + 264) == (uint32_t)sent, "audio length %u vs %d", rd32(b + 264), sent);

    /* walk the top-level chunks: hdrl LIST, movi LIST, idx1 */
    long p = 12;
    int chunks = 0, idx = -1, movi_chunks = 0;
    while (p + 8 <= size) {
        uint32_t len = rd32(b + p + 4);
        if (!memcmp(b + p, "LIST", 4) && !memcmp(b + p + 8, "movi", 4)) {
            long q = p + 12;
            while (q < p + 8 + (long)len) {
                CHECK(!memcmp(b + q, "00dc", 4) || !memcmp(b + q, "01wb", 4), "movi chunk at %ld", q);
                q += 8 + ((rd32(b + q + 4) + 1) & ~1u);
                movi_chunks++;
            }
            CHECK(q == p + 8 + (long)len, "movi chunks overrun");
        }
        if (!memcmp(b + p, "idx1", 4))
            idx = (int)(len / 16);
        p += 8 + ((len + 1) & ~1u);
        chunks++;
    }
    CHECK(p == size, "chunks end at %ld of %ld", p, size);
    CHECK(chunks == 3, "%d top chunks", chunks);
    CHECK(idx == movi_chunks && movi_chunks == frames * 2, "index %d, movi %d", idx, movi_chunks);

    printf("jpeg q20 %zu q75 %zu q95 %zu bytes; avi %ld bytes, %d frames\n", lo, n, hi, size, frames);
    if (argc <= 1)
        remove(path);
    free(b);
    free(jpg);
    free(px);
    if (fails)
        return 1;
    printf("movie avi: ok\n");
    return 0;
}
