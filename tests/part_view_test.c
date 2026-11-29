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
#include "part_view.h"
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

    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
