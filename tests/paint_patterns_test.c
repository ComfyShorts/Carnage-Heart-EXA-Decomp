/* The "every paint pattern" port feature (src/game/paint_patterns.c,
 * docs/mod-features/all-paint-patterns.md):
 *   - the save: a borrowed pattern lives in bits 16-23 of hardware +0x254 and never
 *     touches +0x244, which stays the game's 0-3; the emblem place bits 0-2 are kept;
 *   - the fallback: with the option off (or a source that is the wearer itself, or a
 *     card saved and loaded back with the option off) the OKE shows its own +0x244
 *     pattern, and a +0x244 out of range reads as pattern 1;
 *   - with the game files: the list (own 4, then the other bodies in the body list's
 *     order), and a real bake: painted texels change, unpainted ones don't, and going
 *     back to the own pattern puts every texel and palette entry back.
 *
 *   chexa-paint-patterns-test [--disc DIR] [--elf FILE] [-v]
 *
 * The first part needs nothing; the rest is skipped without the game files. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gamedata.h"
#include "gmo.h"
#include "gu.h"
#include "heap.h"
#include "oke_parts.h"
#include "okemodel.h"
#include "paint_patterns.h"
#include "picture.h"
#include "psp_shim.h"

static int g_fail, g_verbose;

#define CHECK(c, ...)                         \
    do {                                      \
        if (!(c)) {                           \
            printf("FAIL: " __VA_ARGS__);     \
            printf("\n");                     \
            g_fail++;                         \
        } else if (g_verbose) {               \
            printf("ok: " __VA_ARGS__);       \
            printf("\n");                     \
        }                                     \
    } while (0)

static void drop_log(void *u, int c, SDL_LogPriority p, const char *m)
{
    (void)u, (void)c, (void)p, (void)m;
}

static OkeDataBase g_card;

static void card(int body, int paint, uint32_t places)
{
    memset(&g_card, 0, sizeof g_card);
    hw_set(&g_card, HW_BODY, body);
    hw_set(&g_card, HW_PAINT, paint);
    hw_set(&g_card, 0x254, (int32_t)places);
}

/* The card as written into the save and read back (the bytes, as the save file
 * holds them). */
static void save_and_load(void)
{
    static uint8_t file[sizeof(OkeDataBase)];
    memcpy(file, &g_card, sizeof file);
    memset(&g_card, 0xCD, sizeof g_card);
    memcpy(&g_card, file, sizeof file);
}

static void no_files(void)
{
    CHECK(paint_extra_of_word(0) == -1 && paint_extra_of_word(5) == -1, "no borrowed pattern in a plain word");
    uint32_t w = paint_extra_in_word(5, 12);
    CHECK(w == (5u | 13u << 16) && paint_extra_of_word(w) == 12, "body 12 kept in bits 16-23, places 1 and 3 kept");
    CHECK(paint_extra_in_word(w, -1) == 5, "clearing it keeps the places");
    /* Option off: whatever the word says, the card's own pattern. */
    paint_patterns_enabled = false;
    card(9, 2, paint_extra_in_word(1, 12));
    CHECK(paint_source(&g_card) == -1, "option off: no borrowed pattern");
    CHECK(paint_pattern_index(&g_card) == 2, "option off: the card's +0x244 (pattern 3)");
    int list[PAINT_PATTERNS_MAX];
    CHECK(paint_pattern_list(9, list) == PAINT_OWN, "option off: the game's 4 patterns");
    card(9, 7, 0); /* a +0x244 the game never writes */
    CHECK(paint_pattern_index(&g_card) == 0, "+0x244 out of range: pattern 1");
}

/* Texture data of a model's paint, to compare. */
static long paint_sum(OkeModel *m, int *painted_changed, OkeModel *ref)
{
    Gmo *g = okemodel_paint_gmo(m), *r = ref ? okemodel_paint_gmo(ref) : NULL;
    long sum = 0;
    int unpainted_changed = 0;
    for (int i = 0; i < okemodel_paint_texture_count(m); i++) {
        Picture *p = gmo_picture(g, i), *q = r ? gmo_picture(r, i) : NULL;
        uint32_t *d, *s, *k, *rd, *rs, *rk;
        int np = okemodel_paint_palette(m, i, &d, &s, &k);
        int rp = ref ? okemodel_paint_palette(ref, i, &rd, &rs, &rk) : 0;
        if (!p || picture_texel_index(p, 0, 0) < 0)
            continue;
        for (int y = 0; y < picture_height(p); y++)
            for (int x = 0; x < picture_width(p); x++) {
                int e = picture_texel_index(p, x, y);
                uint32_t c = e < np ? d[e] ^ s[e] * 3u ^ k[e] * 7u : 0;
                sum = sum * 31 + (long)c;
                if (q && rp == np) {
                    int f = picture_texel_index(q, x, y);
                    uint32_t rc = f < rp ? rd[f] : 0, cc = e < np ? d[e] : 0;
                    bool was_painted = f < rp && ((rk[f] & 0xFFFFFF) == 0xFF || (rk[f] & 0xFFFFFF) == 0xFF0000);
                    if (rc != cc) {
                        if (was_painted)
                            (*painted_changed)++;
                        else
                            unpainted_changed++;
                    }
                }
            }
    }
    if (ref)
        CHECK(unpainted_changed == 0, "a bake leaves the unpainted texels (%d changed)", unpainted_changed);
    return sum;
}

static void with_files(void)
{
    paint_patterns_enabled = true;
    int list[PAINT_PATTERNS_MAX], n = paint_pattern_list(9, list);
    bool self = false;
    for (int i = PAINT_OWN; i < n; i++)
        self |= list[i] == 9;
    CHECK(n == PAINT_OWN + OKE_ID_MAX && !self, "body 9 lists 4 + %d patterns (got %d), not its own", OKE_ID_MAX, n);
    /* Choosing pattern 5 or more: +0x244 stays the game's. */
    card(9, 1, 3);
    paint_pattern_set(&g_card, 6);
    CHECK(hw_get(&g_card, HW_PAINT) == 1, "a borrowed pattern leaves +0x244 at 1 (pattern 2)");
    CHECK(paint_source(&g_card) == list[6] && paint_pattern_index(&g_card) == 6, "pattern 7 = body %d", list[6]);
    CHECK((hw_get(&g_card, 0x254) & 7) == 3, "emblem places kept");
    /* Saved, then loaded with the option off: the card's own pattern, and the game
     * reads only a valid 0-3 at +0x244. */
    save_and_load();
    paint_patterns_enabled = false;
    int own = hw_get(&g_card, HW_PAINT);
    CHECK(own >= 0 && own < PAINT_OWN && paint_source(&g_card) == -1 && paint_pattern_index(&g_card) == 1,
          "loaded with the option off: pattern 2, +0x244 = %d", own);
    paint_patterns_enabled = true;
    CHECK(paint_pattern_index(&g_card) == 6, "option on again: pattern 7 back");
    paint_pattern_set(&g_card, 3);
    CHECK(hw_get(&g_card, HW_PAINT) == 3 && paint_source(&g_card) == -1 && (hw_get(&g_card, 0x254) & 7) == 3,
          "an own pattern clears the borrowed one");
    /* The source being the wearer itself (after a body change): its own pattern. */
    card(12, 0, paint_extra_in_word(0, 12));
    CHECK(paint_source(&g_card) == -1, "a body can't borrow from itself");

    /* A real bake, and back. */
    static ScePspFMatrix4 stack[16];
    sceGuInit();
    sceGumSetMatrixStack(stack, 4, 4, 8, 0);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    OkeModel *m = okemodel_load(9, 3), *ref = okemodel_load(9, 3);
    CHECK(m && ref, "body 9 loads");
    if (!m || !ref)
        return;
    int changed = 0;
    long before = paint_sum(m, &changed, NULL);
    CHECK(paint_wear(m, 12, true), "body 9 wears body 12's pattern");
    changed = 0;
    long after = paint_sum(m, &changed, ref);
    CHECK(after != before && changed > 500, "the bake changed %d painted texels", changed);
    CHECK(paint_wear(m, -1, true), "back to its own");
    changed = 0;
    long back = paint_sum(m, &changed, ref);
    CHECK(back == before && changed == 0, "its own pattern exactly as loaded");
    CHECK(paint_wear(m, 12, false), "a second time: from the session's results at once");
    okemodel_free(m);
    okemodel_free(ref);
    paint_patterns_reset();
}

int main(int argc, char **argv)
{
    const char *disc = getenv("CHEXA_DISC"), *elf = "orig/EBOOT.elf";
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc) disc = argv[++i];
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc) elf = argv[++i];
        else if (!strcmp(argv[i], "-v")) g_verbose = 1;
        else {
            fprintf(stderr, "usage: %s [--disc DIR] [--elf FILE] [-v]\n", argv[0]);
            return 2;
        }
    }
    if (!g_verbose)
        SDL_SetLogOutputFunction(drop_log, NULL);
    no_files();
    if (!psp_io_mount_disc(disc) || !gamedata_open(elf)) {
        printf("%s: the save / fallback checks only (no game files at %s or EBOOT at %s)\n",
               g_fail ? "FAIL" : "PASS", disc, elf);
        return g_fail ? 1 : 0;
    }
    static uint8_t heap_mem[24 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx")) {
        printf("FAIL: can't read the pack index\n");
        return 1;
    }
    with_files();
    printf("%s\n", g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}
