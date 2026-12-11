/* The Emblem Library (a PC port mod feature, docs/mod-features/emblem-library.md): its
 * BMP files. Needs no game files. Checks:
 *   - a picture written as a BMP reads back the same, its palette's alpha included;
 *   - the file is a plain 32 x 32 4-bit BMP (header fields, rows bottom up, the left
 *     pixel in the high nibble);
 *   - a BMP without the port's mark (one made in a paint program) reads with every
 *     colour solid, as the game's import does;
 *   - wrong sizes and depths are refused;
 *   - saving numbers the files emblem-0001.bmp, -0002 ..., and the folder lists them
 *     in name order, skipping files that aren't .bmp.
 *
 *   chexa-emblemlib-test [-v] [scratch folder] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "emblemlib.h"

static int failures, verbose;

#define CHECK(cond, ...)                \
    do {                                \
        int ok_ = (cond);               \
        if (!ok_) {                     \
            failures++;                 \
            printf("FAIL  ");           \
        } else if (verbose) {           \
            printf("ok    ");           \
        }                               \
        if (!ok_ || verbose) {          \
            printf(__VA_ARGS__);        \
            printf("\n");               \
        }                               \
    } while (0)

static void picture(uint8_t *pix, uint8_t *pal)
{
    for (int i = 0; i < EMBLEMLIB_PIXELS; i++)
        pix[i] = (uint8_t)(i * 37 + (i >> 4));
    for (int i = 0; i < EMBLEMLIB_COLORS; i++) {
        pal[4 * i] = (uint8_t)(0x1C + i * 3);
        pal[4 * i + 1] = (uint8_t)(0x40 + i * 5);
        pal[4 * i + 2] = (uint8_t)(0xE4 - i * 7);
        pal[4 * i + 3] = i == 0 ? 0 : (uint8_t)(0x80 + i * 8);
    }
}

int main(int argc, char **argv)
{
    const char *dir = "emblemlib-test-dir";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v"))
            verbose = 1;
        else
            dir = argv[i];
    }
    uint8_t pix[EMBLEMLIB_PIXELS], pal[EMBLEMLIB_COLORS * 4], bmp[EMBLEMLIB_BMP_SIZE];
    uint8_t pix2[EMBLEMLIB_PIXELS], pal2[EMBLEMLIB_COLORS * 4];
    picture(pix, pal);
    emblemlib_format(pix, pal, bmp);

    CHECK(bmp[0] == 'B' && bmp[1] == 'M', "BM signature");
    CHECK(bmp[2] == (EMBLEMLIB_BMP_SIZE & 0xFF) && bmp[3] == (EMBLEMLIB_BMP_SIZE >> 8), "file size %d", EMBLEMLIB_BMP_SIZE);
    CHECK(bmp[18] == 32 && bmp[22] == 32 && bmp[28] == 4 && bmp[30] == 0, "32 x 32, 4 bits, uncompressed");
    CHECK(bmp[10] == 0x76, "pixels at 0x76");
    /* pixel (0, 0) (low nibble of pix[0]) is the high nibble of the last row's first byte */
    CHECK((bmp[0x76 + 31 * 16] >> 4) == (pix[0] & 0xF), "rows bottom up, left pixel high");
    CHECK(bmp[0x36] == pal[2] && bmp[0x37] == pal[1] && bmp[0x38] == pal[0], "palette B G R");

    memset(pix2, 0, sizeof pix2);
    memset(pal2, 0, sizeof pal2);
    CHECK(emblemlib_parse(bmp, sizeof bmp, pix2, pal2), "reads back");
    CHECK(!memcmp(pix, pix2, sizeof pix), "pixels the same");
    CHECK(!memcmp(pal, pal2, sizeof pal), "palette the same, alpha included");

    bmp[6] = bmp[7] = 0; /* not the port's: a paint program's file */
    CHECK(emblemlib_parse(bmp, sizeof bmp, pix2, pal2) && pal2[3] == 0xFF && pal2[7] == 0xFF,
          "a file without the mark reads solid");
    bmp[28] = 8;
    CHECK(!emblemlib_parse(bmp, sizeof bmp, pix2, pal2), "8-bit refused");
    bmp[28] = 4;
    bmp[18] = 64;
    CHECK(!emblemlib_parse(bmp, sizeof bmp, pix2, pal2), "64 wide refused");
    bmp[18] = 32;
    CHECK(!emblemlib_parse(bmp, 100, pix2, pal2), "short file refused");

    /* the folder */
    char sub[1100];
    snprintf(sub, sizeof sub, "%s/library", dir);
    SDL_RemovePath(sub); /* leftovers of an earlier run */
    static char names[8][EMBLEMLIB_NAME_MAX];
    emblemlib_set_dir(sub);
    for (int k = 0; k < 8; k++) {
        char p[1400];
        snprintf(p, sizeof p, "%semblem-%04d.bmp", emblemlib_dir(), k + 1);
        SDL_RemovePath(p);
    }
    CHECK(emblemlib_list(names, 8) == 0, "no folder: empty");
    char name[64];
    CHECK(emblemlib_save(pix, pal, name, sizeof name) && !strcmp(name, "emblem-0001.bmp"), "first save %s", name);
    CHECK(emblemlib_save(pix, pal, name, sizeof name) && !strcmp(name, "emblem-0002.bmp"), "second save %s", name);
    char p[1400];
    snprintf(p, sizeof p, "%snotes.txt", emblemlib_dir());
    SDL_SaveFile(p, "x", 1);
    CHECK(emblemlib_list(names, 8) == 2 && !strcmp(names[0], "emblem-0001.bmp") && !strcmp(names[1], "emblem-0002.bmp"),
          "listed in order, .txt skipped");
    CHECK(emblemlib_read(names[1], pix2, pal2) && !memcmp(pix, pix2, sizeof pix) && !memcmp(pal, pal2, sizeof pal),
          "a saved file reads back");
    SDL_RemovePath(p);
    snprintf(p, sizeof p, "%semblem-0001.bmp", emblemlib_dir());
    SDL_RemovePath(p);
    CHECK(emblemlib_save(pix, pal, name, sizeof name) && !strcmp(name, "emblem-0001.bmp"), "a freed number is used again");

    printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
