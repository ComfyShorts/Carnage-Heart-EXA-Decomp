/* Textures and 2D drawing.
 *
 * The game keeps its images as GIM files (Sony's picture format) and draws them with
 * its CPicture helpers, which set up the texture and emit a sprite through two
 * libgu calls (sceGuSpriteSize / sceGuSprite). This file has:
 *   - a GIM reader (the game uses Sony's GIM runtime, e.g. FUN_08b581c4 to bind),
 *   - the texture manager's load-by-name cache (FUN_08b1fd84: find FUN_08b1fcf8,
 *     create FUN_08b1fa24), loading through ReadFile from the open file sets,
 *   - CPicture::Draw (FUN_08b08c78) and its two shorthands, and SetBlend (FUN_08b08da4). */
#ifndef GAME_PICTURE_H
#define GAME_PICTURE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct Picture Picture;

/* Loads "name" (e.g. "title/logo_a.gim") from the open file sets, or returns the
 * already-loaded copy with its reference count raised. NULL if missing or unreadable. */
Picture *picture_load(const char *name);
void picture_release(Picture *p);

/* A picture from a GIM image in memory (copied), e.g. one embedded in a model. */
Picture *picture_from_memory(const char *name, const void *data, int32_t size);
/* The same, also taking a GIM that holds only a palette (no image block). */
Picture *picture_from_memory_any(const char *name, const void *data, int32_t size);

/* CPicture::Create from pixels (FUN_08b089d8): an index4 (format 4) or index8 (5)
 * image of w x h, its palette 8888 words (16 or 256), both copied. The owner releases
 * it; picture_set_pixels copies new pixels and palette into it. */
Picture *picture_from_pixels(const char *name, int format, int w, int h, const void *pixels, const void *palette);
void picture_set_pixels(Picture *p, const void *pixels, const void *palette);

/* The pixels and palette of an index4 picture of w x h (frame 0, rows packed), as
 * the game reads a sample emblem's (FUN_08b08940 / FUN_08b08924); the palette's
 * format is set (3 for 8888). False for any other picture. */
bool picture_index4_data(const Picture *p, int w, int h, const uint8_t **pixels, const uint8_t **palette,
                         int *palette_format);

int picture_width(const Picture *p);  /* FUN_08b57b9c(level 0) */
int picture_height(const Picture *p); /* FUN_08b57bec(level 0) */
int picture_frames(const Picture *p);
/* Palette frame `frame`'s entries as 8888 words (FUN_08b08924(picture, level 0,
 * frame)), writable; NULL unless the picture has an 8888 palette with that frame.
 * *count gets the number of entries (FUN_08b57b9c of the palette). */
/* An indexed picture's frame-0 pixel bytes, as stored (swizzled or not), and their
 * count; NULL for other formats. */
uint8_t *picture_image_bytes(Picture *p, int *bytes);
uint32_t *picture_palette_entries(Picture *p, int frame, int *count);
/* An index4 / index8 picture's palette index at x, y (frame 0, level 0), -1 for any
 * other picture or outside it; and writing one (port: the paint pattern bake). */
int picture_texel_index(Picture *p, int x, int y);
void picture_set_texel_index(Picture *p, int x, int y, int index);
int picture_levels(const Picture *p);

/* FUN_08b57950: which frame (animation/sub-image) binding uses. */
void picture_set_frame(Picture *p, int frame);
/* FUN_08b579a0: which palette (CLUT frame) binding uses; -1 follows the image frame. */
void picture_set_palette(Picture *p, int frame);

/* FUN_08b088b4 -> FUN_08b58d14: texture mode, image and palette into the list. */
void picture_bind(const Picture *p);

/* CPicture::SetBlend (FUN_08b08da4): 0 replace, 1 alpha (the default), 2 additive,
 * 3 subtractive, 4 min, 5 max, 6 difference. */
enum { BLEND_REPLACE, BLEND_ALPHA, BLEND_ADD, BLEND_SUB, BLEND_MIN, BLEND_MAX, BLEND_DIFF };
void picture_set_blend(int mode);

/* A window's alpha (CWnd's vt 0xa4 / its fade): multiplies the alpha of every
 * picture, text (font.c) and ui_fill drawn until it is set back to 1. Used for the
 * game's window fade-ins where a whole window of many pieces fades at once. */
void draw_alpha_set(float alpha);
float draw_alpha_get(void);
/* `color` with its alpha scaled by the window alpha. */
uint32_t draw_alpha_apply(uint32_t color);

/* CPicture::Draw (FUN_08b08c78): the source rectangle (u, v, srcw, srch) to the
 * destination (x, y, dstw, dsth) at depth z, tinted by color (ABGR). wrapu/wrapv set
 * clamping for the draw; flip bit 0/1 mirror; corner as in sceGuSprite. */
void picture_draw_ex(const Picture *p, int x, int y, int z, int dstw, int dsth, int u, int v, int srcw,
                     int srch, int blend, uint32_t color, int wrapu, int wrapv, int flip, int corner);

/* FUN_08b08afc: the whole picture at (x, y); corner 1 and 3 turn it a quarter. */
void picture_draw(const Picture *p, int x, int y, int z, int blend, uint32_t color, int flip, int corner);

/* FUN_08b08c14: part of the picture, unscaled. */
void picture_draw_rect(const Picture *p, int x, int y, int z, int u, int v, int w, int h, int blend,
                       uint32_t color, int flip, int corner);

#endif
