/* The Emblem Library (a PC port mod feature, docs/mod-features/emblem-library.md).
 *
 * The game's emblem editor already has "Import Emblem" (triangle in Samples): it reads
 * the user's 32 x 32 16-colour BMP files from ms0:/PICTURE/CHE/ (oke_emblem.c). The PSP
 * game can't write them; the port adds "Save Emblem", which writes the picture being
 * edited into that folder as emblem-NNNN.bmp, so it shows up in the Import row.
 *
 * The folder: with --ms DIR (a memory stick folder) it is DIR/PICTURE/CHE/, as on the
 * PSP; otherwise <data>/emblem-library/ (portable_data_dir; never the repo).
 *
 * The files are ordinary 4-bit BMPs that the PSP game (and PPSSPP) can import too. The
 * game's import makes every colour solid (alpha 0xFF); the emblem's palette has an
 * alpha, so a file the port writes is marked "CH" in the file header's reserved bytes
 * and keeps each colour's alpha in the palette entry's fourth byte, which the port
 * reads back when the mark is there. Other readers ignore both. */
#ifndef GAME_EMBLEMLIB_H
#define GAME_EMBLEMLIB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EMBLEMLIB_W 32
#define EMBLEMLIB_PIXELS 0x200 /* 32 x 32 at 4 bits, the even pixel in the low nibble */
#define EMBLEMLIB_COLORS 16    /* palette entries, R G B A bytes each */
#define EMBLEMLIB_BMP_SIZE (0x36 + EMBLEMLIB_COLORS * 4 + EMBLEMLIB_PIXELS)
#define EMBLEMLIB_NAME_MAX 256

/* The folder, ending in a separator. Tests set it; NULL or "" goes back to the
 * default (the memory stick's PICTURE/CHE/ when --ms is set, else data/emblem-library/). */
void emblemlib_set_dir(const char *dir);
const char *emblemlib_dir(void);

/* A BMP file's bytes as the emblem's pixels and palette (CEmblemParser FUN_088d2af8 /
 * FUN_088d2c80: rows flipped, nibbles swapped, B G R to R G B, alpha 0xFF; the port's
 * own files keep their alpha). False when it isn't 32 x 32, 4-bit, uncompressed. */
bool emblemlib_parse(const uint8_t *f, size_t size, uint8_t *pix, uint8_t *pal);

/* The inverse: EMBLEMLIB_BMP_SIZE bytes into out. */
void emblemlib_format(const uint8_t *pix, const uint8_t *pal, uint8_t *out);

/* The ".bmp" files of the folder (any case), sorted by name; at most max names of
 * EMBLEMLIB_NAME_MAX bytes. Returns the count (0 when the folder doesn't exist). */
int emblemlib_list(char (*names)[EMBLEMLIB_NAME_MAX], int max);

/* Reads the folder's file `name`. */
bool emblemlib_read(const char *name, uint8_t *pix, uint8_t *pal);

/* Writes the picture as the next free emblem-NNNN.bmp (the folder made if needed);
 * its name goes into name_out. False (and the log says why) when it can't. */
bool emblemlib_save(const uint8_t *pix, const uint8_t *pal, char *name_out, size_t name_size);

/* Removes the folder's file `name` (a plain name, no folder parts). */
bool emblemlib_delete(const char *name);

/* The port's picture import: an RGBA picture of any size fitted into 32 x 32 (the
 * longer side to 32, the shape kept, centred, each pixel the average of the area it
 * covers) and brought to 16 colours (as they are when there are few enough, else a
 * median cut); pixels under half alpha share entry 0, made clear. */
void emblemlib_from_rgba(const uint8_t *rgba, int w, int h, uint8_t *pix, uint8_t *pal);

/* A PNG or BMP file (SDL_LoadSurface) through emblemlib_from_rgba. False when it
 * can't be read (the log says why). */
bool emblemlib_import(const char *path, uint8_t *pix, uint8_t *pal);

#endif
