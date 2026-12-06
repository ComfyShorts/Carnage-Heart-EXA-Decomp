/* Checks the part window of OKE Configuration's parts lists (CEquipmentViewerWnd,
 * src/game/part_view.c) against the user's EBOOT and disc:
 *   - the model index (FUN_088dea48) picks the right kind of file from the names at
 *     0x08c7d3c0: armour harm*, CPU hcpu*, additional armour hexa*, option hopt*,
 *     weapon hw*; id 0 of the last three shows nothing;
 *   - every one of the 0x60 models loads, and its bones draw every part (a bone can
 *     list several; gmo.c used to keep only the last, so hcpu* drew half);
 *   - the spin: the angle loses the frame's time (1 rad a second) and stays near
 *     +-pi; a body's yaw starts at 0.45 and gains 0.018 an update.
 *
 *   chexa-part-view-test [--disc DIR] [--elf FILE] [-v]
 *
 * Exits 77 (CTest "skipped") when the game files or the EBOOT aren't there. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gamedata.h"
#include "gmo.h"
#include "heap.h"
#include "oke_parts.h"
#include "numeric.h"
#include "part_view.h"
#include "picture.h"
#include "ui.h"
#include "psp_shim.h"

static int failures, verbose;

#define CHECK(cond, ...)                                     \
    do {                                                     \
        if (!(cond)) {                                       \
            failures++;                                      \
            printf("FAIL  ");                                \
        } else if (verbose) {                                \
            printf("ok    ");                                \
        }                                                    \
        if (!(cond) || verbose) {                            \
            printf(__VA_ARGS__);                             \
            printf("\n");                                    \
        }                                                    \
    } while (0)

static void drop_log(void *u, int c, SDL_LogPriority p, const char *m)
{
    (void)u; (void)c; (void)p; (void)m;
}

/* Every id of `kind` from `first` to `last` names a file starting with `prefix`. */
static void check_kind(const char *what, int kind, int first, int last, const char *prefix)
{
    int bad = 0;
    for (int id = first; id <= last; id++) {
        const char *f = part_view_file(part_view_index(kind, id));
        if (!f || strncmp(f, "parts/hard/gmo/", 15) || strncmp(f + 15, prefix, strlen(prefix))) {
            if (bad++ < 3)
                printf("      %s %d -> index %d: %s\n", what, id, part_view_index(kind, id), f ? f : "(none)");
        }
    }
    CHECK(bad == 0, "%s %d..%d name %s*.gmo models (%d wrong)", what, first, last, prefix, bad);
}

int main(int argc, char **argv)
{
    const char *disc = getenv("CHEXA_DISC"), *elf = "orig/EBOOT.elf";
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc) disc = argv[++i];
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc) elf = argv[++i];
        else if (!strcmp(argv[i], "-v")) verbose = 1;
    }
    if (!verbose)
        SDL_SetLogOutputFunction(drop_log, NULL);
    if (!psp_io_mount_disc(disc)) {
        printf("SKIP: game files not found at %s\n", disc);
        return 77;
    }
    if (!gamedata_open(elf)) {
        printf("SKIP: no EBOOT at %s\n", elf);
        return 77;
    }
    static uint8_t heap_mem[24 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx")) {
        printf("FAIL: can't read the pack index\n");
        return 1;
    }

    /* FUN_088dea48's mapping */
    check_kind("armour", PART_VIEW_ARMOR, 0, OKE_ARMORS - 1, "harm");
    check_kind("CPU", PART_VIEW_CPU, 0, OKE_CPUS - 1, "hcpu");
    check_kind("additional armour", PART_VIEW_ADD_ARMOR, 1, OKE_ADD_ARMORS - 1, "hexa");
    check_kind("option", PART_VIEW_OPTION, 1, OKE_OPTIONS - 1, "hopt");
    check_kind("weapon", PART_VIEW_WEAPON, 1, OKE_WEAPONS - 1, "hw");
    CHECK(part_view_index(PART_VIEW_ADD_ARMOR, 0) == -1 && part_view_index(PART_VIEW_OPTION, 0) == -1 &&
              part_view_index(PART_VIEW_WEAPON, 0) == -1 && part_view_index(PART_VIEW_BODY, 3) == -1,
          "no model for no additional armour, option or weapon, nor for a body");
    CHECK(part_view_index(PART_VIEW_WEAPON, OKE_WEAPONS - 1) == PART_VIEW_MODELS - 1,
          "the last weapon takes the last model (0x%X)", part_view_index(PART_VIEW_WEAPON, OKE_WEAPONS - 1));

    /* every model loads and its bones reach every part */
    int missing = 0, short_drawn = 0, two = 0;
    for (int i = 0; i < PART_VIEW_MODELS; i++) {
        Gmo *m = gmo_load(part_view_file(i));
        if (!m || gmo_part_count(m) < 1) {
            missing++;
            gmo_free(m);
            continue;
        }
        int drawn = 0;
        for (int b = 0; b < 8; b++)
            drawn += gmo_bone_draws(m, b);
        if (drawn < gmo_part_count(m)) {
            if (short_drawn++ < 3)
                printf("      model %d (%s): %d parts, bones draw %d\n", i, part_view_file(i), gmo_part_count(m), drawn);
        }
        if (gmo_bone_draws(m, 0) >= 2)
            two++;
        gmo_free(m);
    }
    CHECK(missing == 0, "all 0x60 part models load (%d missing)", missing);
    CHECK(short_drawn == 0 && two > 0, "every part is drawn by a bone (%d models short; %d with 2+ on bone 0)",
          short_drawn, two);

    /* Hades' paint (battle/hds/paint0.gmo): pictures that aren't a power of two wide
     * or high (bo_00 192 x 80, bo_01 144 x 48) are drawn with their UVs scaled to the
     * picture inside the power-of-two size the GE binds (FUN_08b58d64); without it the
     * faces sampled past the picture (the owner's scrambled legs and body panels). */
    Gmo *hp = gmo_load("battle/hds/paint0.gmo");
    int odd = 0, odd_ok = 0, even_ok = 0, even = 0;
    for (int i = 0; hp && i < gmo_picture_count(hp); i++) {
        Picture *pic = gmo_picture(hp, i);
        int w = picture_width(pic), h = picture_height(pic);
        if (w <= 0 || h <= 0)
            continue;
        float su, sv;
        gmo_texture_scale(pic, &su, &sv);
        int pw = 1, ph = 1;
        while (pw < w)
            pw <<= 1;
        while (ph < h)
            ph <<= 1;
        bool ok = fabsf(su * (float)pw - (float)w) < 1e-3f && fabsf(sv * (float)ph - (float)h) < 1e-3f;
        if (pw == w && ph == h) {
            even++;
            even_ok += ok && su == 1.0f && sv == 1.0f;
        } else {
            odd++;
            odd_ok += ok;
        }
    }
    CHECK(hp && odd > 0 && odd_ok == odd, "Hades' %d non-power-of-two pictures get their UV scale (%d right)", odd,
          odd_ok);
    CHECK(even > 0 && even_ok == even, "its %d power-of-two pictures keep scale 1 (%d right)", even, even_ok);
    gmo_free(hp);

    /* the spin (FUN_088fa634): one CPU, 30 frames of 1/30 s */
    part_view_set(HWI_CPU, 4, NULL);
    CHECK(part_view_loaded_parts() > 0, "the MP-100H's model is loaded (%d parts)", part_view_loaded_parts());
    for (int f = 0; f < 30; f++)
        part_view_update(1.0f / 30.0f);
    CHECK(fabsf(part_view_angle() + 1.0f) < 1e-4f, "after 1 s the angle is -1 rad (%.5f)", part_view_angle());
    float lo = 0, hi = 0;
    for (int f = 0; f < 30 * 20; f++) {
        part_view_update(1.0f / 30.0f);
        lo = fminf(lo, part_view_angle());
        hi = fmaxf(hi, part_view_angle());
    }
    CHECK(lo > -3.2f && hi < 3.2f && hi > 3.0f, "over 20 s it stays near +-pi (%.3f .. %.3f)", lo, hi);
    /* the same part again keeps the angle; no weapon shows nothing */
    float keep = part_view_angle();
    part_view_set(HWI_CPU, 4, NULL);
    CHECK(part_view_angle() == keep, "the same part keeps turning from where it was");
    part_view_set(HWI_WEAPON1, 0, NULL);
    CHECK(part_view_loaded_parts() == 0, "\"No Weapon\" shows no model");

    /* a body (mode 4 of the design viewer): yaw 0.45 then +0.018 an update */
    part_view_set(HWI_BODY, 31, NULL);
    for (int f = 0; f < 10; f++)
        part_view_update(1.0f / 30.0f);
    CHECK(fabsf(part_view_body_yaw() - (0.45f + 0.18f)) < 1e-4f, "a body's yaw after 10 updates: %.4f (0.63)",
          part_view_body_yaw());
    part_view_release();

    /* The body close-up's camera (FUN_088fd7f0 mode 4, read from the machine code):
     * Moonlight (8): look-at at the hit boxes' middle (3.50) + 0.25; the eye starts at
     * (0, 3.75, 23.6 / 1.84) and turns round the origin by pitch -0.4, so it stays as
     * far from the origin and ends at (0, 8.44, 10.36) at yaw 0 */
    float eye[3], look[3];
    part_view_body_camera(8, 0.0f, eye, look);
    float base = sqrtf(look[1] * look[1] + (23.6f / 1.84f) * (23.6f / 1.84f));
    float r = sqrtf(eye[0] * eye[0] + eye[1] * eye[1] + eye[2] * eye[2]);
    CHECK(fabsf(look[1] - 3.75f) < 0.03f && look[0] == 0.0f && look[2] == 0.0f,
          "Moonlight's close-up looks at height %.3f (3.75)", look[1]);
    CHECK(fabsf(eye[0]) < 1e-4f && fabsf(eye[1] - 8.44f) < 0.05f && fabsf(eye[2] - 10.36f) < 0.05f,
          "its eye at yaw 0: %.3f %.3f %.3f (0, 8.44, 10.36)", eye[0], eye[1], eye[2]);
    CHECK(fabsf(r - base) < 1e-3f, "the eye swings round the origin: %.4f from it (%.4f)", r, base);
    part_view_body_camera(8, 1.5707964f, eye, look);
    CHECK(fabsf(eye[0] - 10.36f) < 0.05f && fabsf(eye[2]) < 1e-3f, "a quarter turn moves it to x %.3f, z %.3f",
          eye[0], eye[2]);

    /* CDrawNumeric's pictures: the units from 0x08c7af50 (P, kg, GJ as the screens use
     * them; unit 0 none), the digit cells 0xDE / 0xDF and sd_tani0.gim on the disc */
    int u, v, w, h;
    CHECK(!numeric_unit_rect(NUM_UNIT_NONE, &u, &v, &w, &h), "unit 0 draws nothing");
    CHECK(numeric_unit_rect(NUM_UNIT_P, &u, &v, &w, &h) && u == 17 && v == 0 && w == 10 && h == 12,
          "unit P is (%d, %d) %d x %d (17, 0, 10 x 12)", u, v, w, h);
    CHECK(numeric_unit_rect(NUM_UNIT_KG, &u, &v, &w, &h) && u == 26 && w == 16 && h == 12,
          "unit kg is (%d, %d) %d x %d (26, 0, 16 x 12)", u, v, w, h);
    CHECK(numeric_unit_rect(NUM_UNIT_GJ, &u, &v, &w, &h) && u == 43 && w == 13 && h == 12,
          "unit GJ is (%d, %d) %d x %d (43, 0, 13 x 12)", u, v, w, h);
    NumericStyle five = numeric_style(5, 0), tenth = numeric_style(3, 1);
    CHECK(numeric_unit_x(&five, 100) == 150 && numeric_unit_x(&tenth, 100) == 150,
          "the unit goes after 5 cells (%d) or 3 cells, the point and a decimal (%d)", numeric_unit_x(&five, 100),
          numeric_unit_x(&tenth, 100));
    Picture *dark = ui_part(0xDE), *white = ui_part(0xDF), *units = picture_load("parts/bf/sd_tani0.gim");
    CHECK(dark && white && picture_width(dark) >= 0x82 + 10 && picture_height(dark) >= 12 && units,
          "the digit pictures (%d x %d) and the unit picture load", dark ? picture_width(dark) : 0,
          dark ? picture_height(dark) : 0);
    picture_release(units);

    /* FUN_088561ac's shot count, from the EBOOT's tables: weapons with their own
     * count (14-16: 8, 10, 12), bullets in pieces (11: 8), missiles (49: 12), and the
     * plain shells (1: none, so no mark is drawn) */
    CHECK(weapon_shots(1) == 0 && weapon_shots(11) == 8 && weapon_shots(14) == 8 && weapon_shots(16) == 12 &&
              weapon_shots(49) == 12 && weapon_shots(52) == 18,
          "shot counts: weapon 1 %d (0), 11 %d (8), 14 %d (8), 16 %d (12), 49 %d (12), 52 %d (18)", weapon_shots(1),
          weapon_shots(11), weapon_shots(14), weapon_shots(16), weapon_shots(49), weapon_shots(52));

    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
