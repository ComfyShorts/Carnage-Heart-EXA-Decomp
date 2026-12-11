/* The Emblem Library (a PC port mod feature, docs/mod-features/emblem-library.md): its
 * BMP files. Needs no game files. Checks:
 *   - a picture written as a BMP reads back the same, its palette's alpha included;
 *   - the file is a plain 32 x 32 4-bit BMP (header fields, rows bottom up, the left
 *     pixel in the high nibble);
 *   - a BMP without the port's mark (one made in a paint program) reads with every
 *     colour solid, as the game's import does;
 *   - wrong sizes and depths are refused;
 *   - saving numbers the files emblem-0001.bmp, -0002 ..., and the folder lists them
 *     in name order, skipping files that aren't .bmp;
 *   - importing a picture: a 32 x 32 one with few colours comes in exactly, clear
 *     pixels become entry 0 (alpha 0), a wide many-colour one is fitted (centred, the
 *     shape kept) and brought to 16 colours, a PNG file goes through SDL_LoadSurface.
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
    CHECK(emblemlib_delete("emblem-0002.bmp") && emblemlib_list(names, 8) == 1 && !strcmp(names[0], "emblem-0001.bmp"),
          "delete removes the file");
    CHECK(!emblemlib_delete("../emblem-0001.bmp") && !emblemlib_delete("") && !emblemlib_delete("emblem-0002.bmp"),
          "delete refuses paths, empty names and missing files");

    /* importing */
    static uint8_t rgba[300 * 100 * 4];
    for (int y = 0; y < 32; y++) /* red with a blue square, a clear corner */
        for (int x = 0; x < 32; x++) {
            uint8_t *q = rgba + 4 * (y * 32 + x);
            bool sq = x >= 8 && x < 24 && y >= 8 && y < 24, corner = x < 4 && y < 4;
            q[0] = sq ? 30 : 200, q[1] = 30, q[2] = sq ? 200 : 30, q[3] = corner ? 0 : 255;
        }
    emblemlib_from_rgba(rgba, 32, 32, pix2, pal2);
#define PX(x, y) ((pix2[((y) * 32 + (x)) / 2] >> (((x) & 1) * 4)) & 0xF)
    CHECK(PX(0, 0) == 0 && pal2[3] == 0, "clear pixels: entry 0, alpha 0");
    int red = PX(31, 31), blue = PX(16, 16);
    CHECK(red && blue && red != blue && pal2[4 * red] == 200 && pal2[4 * red + 2] == 30 && pal2[4 * red + 3] == 0xFF &&
              pal2[4 * blue] == 30 && pal2[4 * blue + 2] == 200,
          "few colours kept exactly (red %d, blue %d)", red, blue);
    for (int y = 0; y < 100; y++) /* 300 x 100, a gradient: many colours */
        for (int x = 0; x < 300; x++) {
            uint8_t *q = rgba + 4 * (y * 300 + x);
            q[0] = (uint8_t)(x * 255 / 299), q[1] = (uint8_t)(y * 255 / 99), q[2] = 128, q[3] = 255;
        }
    emblemlib_from_rgba(rgba, 300, 100, pix2, pal2);
    CHECK(pal2[3] == 0 && PX(16, 0) == 0 && PX(16, 31) == 0, "wide picture centred: rows above and below clear");
    CHECK(PX(0, 16) != 0 && PX(31, 16) != 0 && PX(0, 16) != PX(31, 16), "its middle row filled, left and right differ");
    int used[16] = {0}, nused = 0;
    for (int i = 0; i < 1024; i++)
        if (!used[(pix2[i / 2] >> ((i & 1) * 4)) & 0xF]++)
            nused++;
    CHECK(nused == 16, "brought to 16 colours (%d used)", nused);
    SDL_Surface *png = SDL_CreateSurface(64, 64, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(png, NULL, SDL_MapSurfaceRGBA(png, 10, 200, 10, 255));
    snprintf(p, sizeof p, "%s/import-test.png", dir);
    CHECK(png && SDL_SavePNG(png, p), "test PNG written");
    SDL_DestroySurface(png);
    CHECK(emblemlib_import(p, pix2, pal2) && pal2[4 * PX(5, 5)] == 10 && pal2[4 * PX(5, 5) + 1] == 200,
          "a PNG file imported");
    CHECK(!emblemlib_import("no-such-picture.png", pix2, pal2), "a missing file refused");
#undef PX

    printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
