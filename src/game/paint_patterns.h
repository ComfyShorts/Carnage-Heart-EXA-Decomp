/* Port feature (docs/mod-features/all-paint-patterns.md): every OKE body may wear
 * another body's Paint Pattern 4, as patterns 5, 6, 7... in OKE Customization's
 * Design window. Off by default (settings.ini all_paint_patterns); off, the game's
 * own patterns 1-4 only, exactly as before.
 *
 * Why a "bake": each body has its own four paint files, drawn for its own texture
 * layout (COkeFile's table, docs/DESIGN.md "Every OKE wearing every OKE's
 * paint pattern"), so another body's file can't simply be used. The pattern is
 * copied over by shape: every painted texel of the wearer takes the colours of the
 * nearest painted point of the source body, both squeezed into the same box. Made
 * by the port, not the game's art; how good it looks depends on how alike the two
 * bodies are.
 *
 * The save: hardware +0x244 always keeps the wearer's own pattern 0-3 (the game
 * reads it as an index into the body's four files, so 4+ would break the game on
 * a PSP). The borrowed one is bits 16-23 of +0x254 (the emblem places word; the game
 * only ever tests bits 0-2 there, FUN_089ed5b0, and copies the whole word): the
 * source body + 1, 0 for none. Option off, or the source not usable, the OKE shows
 * its +0x244 pattern. */
#ifndef GAME_PAINT_PATTERNS_H
#define GAME_PAINT_PATTERNS_H

#include <stdbool.h>
#include <stdint.h>

#include "okedb.h"
#include "okemodel.h"

extern bool paint_patterns_enabled; /* settings: all_paint_patterns */

#define PAINT_OWN 4 /* the game's own patterns per body */
#define PAINT_EXTRA_SHIFT 16
#define PAINT_EXTRA_MASK 0x00FF0000u
#define PAINT_PATTERNS_MAX 48

/* ---- the card ---- */

/* The source body stored in a +0x254 word, -1 none (whatever the option says). */
int paint_extra_of_word(uint32_t word);
uint32_t paint_extra_in_word(uint32_t word, int source_body);

/* The body whose pattern 4 the card's OKE wears: -1 for its own +0x244 pattern
 * (always -1 with the option off, or a source that is the wearer itself or not a
 * body). */
int paint_source(const OkeDataBase *card);
/* The same from the raw words (battle records). */
int paint_source_words(int body, uint32_t place_word);

/* The patterns body `body` can choose from: its own 4, then (option on) every
 * other body's pattern 4 in the game's body list order. Returns the count; list[i]
 * is -1 for own pattern i (i < 4) or the source body. */
int paint_pattern_list(int body, int *list);
/* The card's pattern as an index into that list (0-3 own; +0x244 out of range: 0). */
int paint_pattern_index(const OkeDataBase *card);
/* Writes pattern `index` of the list into the card: own -> +0x244 and no borrowed
 * one; borrowed -> the bits of +0x254 (+0x244 kept). */
void paint_pattern_set(OkeDataBase *card, int index);

/* ---- the model ---- */

/* Makes the model wear `source`'s pattern 4 (-1: its own paint as loaded). Baked
 * results are kept for the session. Not yet baked: wait = true bakes now; false
 * starts it in the background and the model keeps what it shows until a later call
 * finds it done (call every frame). The paint colours must go on after this
 * (okemodel_set_paint_colors). True when the model now shows `source`. */
bool paint_wear(OkeModel *m, int source, bool wait);

/* A paint file's painted textures, copied (paint_wear's working form). */
typedef struct PaintSet PaintSet;
void paint_set_free(PaintSet *s);

/* Session end / tests: drops the cache (waits for a bake in progress). */
void paint_patterns_reset(void);

#endif
