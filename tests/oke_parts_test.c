/* Checks the OKE Configuration hardware rules (src/game/oke_parts.c) against the
 * shipped preset designs:
 * on a new Battle Mode game's parts stock (savedata_battle_mode_new):
 *   - every preset's weapons and options are in the part lists the Hardware screen
 *     offers for their slots;
 *   - no preset is too heavy by the weight formula (FUN_089edebc / FUN_089edf40:
 *     under 130% of the payload; the arena designs go up to 129.96%);
 *   - resizing a preset's program to its own CPU leaves it unchanged;
 *   - a body change gives a loadout the new body's lists accept, and a CPU change
 *     resizes the program to the CPU's widths.
 * and --unlock-all (savedata_unlock_all): on a new Story save every parts list is the
 * Battle Mode one, plus bodies 14 and 33; without it Story offers fewer parts.
 *
 *   chexa-oke-parts-test [--disc DIR] [--elf FILE] [-v]
 *
 * Exits 77 (CTest "skipped") when the game files or the EBOOT aren't there. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gamedata.h"
#include "oke_view.h"
#include "oke_parts.h"
#include "packfile.h"
#include "psp_shim.h"
#include "savedata.h"

static Pack g_pack;
static int g_verbose;

static int load(const char *path, OkeDataBase *out)
{
    const PackEntry *e = pack_find(&g_pack, path);
    return e && pack_read(&g_pack, e, out, sizeof *out) == (long)sizeof *out;
}

static int listed(const OkeDataBase *card, int item, int id)
{
    int ids[PART_LIST_MAX];
    int n = part_list(card, item, ids);
    for (int i = 0; i < n; i++)
        if (ids[i] == id)
            return 1;
    return 0;
}

static int check_loadout(const char *path, const OkeDataBase *card)
{
    int bad = 0, body = hw_get(card, HW_BODY);
    for (int s = 0; s < body_weapons(body) && s < OKE_WEAPON_SLOTS; s++) {
        int w = hw_get(card, HW_WEAPON + 4 * s);
        if (!listed(card, HWI_WEAPON1 + s, w)) {
            printf("FAIL: %s: weapon %d (%s) in slot %d isn't in the slot's list\n", path, w,
                   oke_weapon_name(w) ? oke_weapon_name(w) : "?", s + 1);
            bad++;
        }
    }
    for (int s = 0; s < body_options(body) && s < OKE_OPTION_SLOTS; s++)
        if (!listed(card, HWI_OPTION1 + s, hw_get(card, HW_OPTION + 4 * s))) {
            printf("FAIL: %s: option slot %d\n", path, s + 1);
            bad++;
        }
    return bad;
}

/* The lists for every hardware item of the card, one after the other in out. */
static int all_lists(const OkeDataBase *card, int *out, int *counts)
{
    int total = 0;
    for (int item = 0; item < HWI_COUNT; item++) {
        counts[item] = part_list(card, item, out + total);
        total += counts[item];
    }
    return total;
}

/* --unlock-all: a new Story save offers what a new Battle Mode save does, plus the two
 * bodies Battle Mode sells (14 Hades, 33 Nidhogg); the flag off, Story offers less. */
static int check_unlock_all(void)
{
    static OkeDataBase card;
    if (!load("preset/arena/oke_b01_1.bin", &card)) {
        printf("FAIL: --unlock-all check: can't read preset/arena/oke_b01_1.bin\n");
        return 1;
    }
    static int battle[HWI_COUNT * PART_LIST_MAX], unlocked[HWI_COUNT * PART_LIST_MAX], story[HWI_COUNT * PART_LIST_MAX];
    int nb[HWI_COUNT], nu[HWI_COUNT], ns[HWI_COUNT];
    int bad = 0;
    savedata_unlock_all = false;
    savedata_new_game();
    savedata_battle_mode_new();
    int tb = all_lists(&card, battle, nb);
    int hades_before = listed(&card, HWI_BODY, 14), nidhogg_before = listed(&card, HWI_BODY, 33);
    savedata_new_game(); /* a Story save's stock */
    int ts = all_lists(&card, story, ns);
    savedata_unlock_all = true;
    int tu = all_lists(&card, unlocked, nu);
    int hades = listed(&card, HWI_BODY, 14), nidhogg = listed(&card, HWI_BODY, 33);
    savedata_unlock_all = false;
    if (hades_before || nidhogg_before || !hades || !nidhogg) {
        printf("FAIL: bodies 14 / 33 listed: Battle Mode %d / %d (want 0 / 0), --unlock-all %d / %d (want 1 / 1)\n",
               hades_before, nidhogg_before, hades, nidhogg);
        bad++;
    }
    for (int item = 0, ob = 0, ou = 0; item < HWI_COUNT; ob += nb[item], ou += nu[item], item++) {
        int want = nb[item] + (item == HWI_BODY ? 2 : 0);
        if (nu[item] != want) {
            printf("FAIL: --unlock-all item %d: %d parts listed, Battle Mode %d (want %d)\n", item, nu[item], nb[item], want);
            bad++;
            continue;
        }
        for (int i = 0; i < nb[item]; i++) {
            int found = 0;
            for (int j = 0; j < nu[item]; j++)
                found |= unlocked[ou + j] == battle[ob + i];
            if (!found) {
                printf("FAIL: --unlock-all item %d: part %d from Battle Mode missing\n", item, battle[ob + i]);
                bad++;
            }
        }
    }
    if (ts >= tu) {
        printf("FAIL: a Story save without --unlock-all lists %d parts, with it %d (want fewer without)\n", ts, tu);
        bad++;
    }
    if (g_verbose || bad)
        printf("%s --unlock-all: %d parts listed (Battle Mode %d, Story without it %d), bodies %d (Battle Mode %d)\n",
               bad ? "FAIL" : "  ", tu, tb, ts, nu[HWI_BODY], nb[HWI_BODY]);
    return bad;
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
    if (!psp_io_mount_disc(disc)) {
        printf("SKIP: game files not found at %s\n", disc);
        return 77;
    }
    if (!gamedata_open(elf)) {
        printf("SKIP: no EBOOT at %s\n", elf);
        return 77;
    }
    if (pack_open(&g_pack, "disc0:/PSP_GAME/USRDIR") < 0) {
        printf("FAIL: can't open the pack index\n");
        return 1;
    }
    savedata_battle_mode_new(); /* a new Battle Mode game's stock: the lists show owned parts */
    int checked = 0, failures = 0;
    for (int i = 1; i <= 100; i++) {
        char path[48];
        snprintf(path, sizeof path, "preset/arena/oke_b%02d_1.bin", i);
        static OkeDataBase card, copy;
        if (!load(path, &card))
            continue;
        checked++;
        int body = hw_get(&card, HW_BODY);
        failures += check_loadout(path, &card);
        int state = oke_weight_state(&card);
        if (g_verbose)
            printf("%s: %s, weight %d / %d\n", path, oke_body_name(body), oke_weight(&card), oke_payload(&card));
        if (state >= 3) {
            printf("FAIL: %s: weight %d too heavy for the payload %d\n", path, oke_weight(&card), oke_payload(&card));
            failures++;
        }
        copy = card;
        sw_resize(&copy);
        if (memcmp(&copy.software, &card.software, sizeof card.software)) {
            printf("FAIL: %s: resizing to its own CPU changed the program\n", path);
            failures++;
        }
        /* a body change gives a loadout the lists accept */
        copy = card;
        hw_equip(&copy, HWI_BODY, (body + 1) % 13);
        failures += check_loadout(path, &copy);
        if (hw_get(&copy, HW_CPU) != hw_get(&card, HW_CPU) || hw_get(&copy, HW_ARMOR) != hw_get(&card, HW_ARMOR)) {
            printf("FAIL: %s: the body change didn't keep the CPU and armour\n", path);
            failures++;
        }
        /* a CPU change resizes the program */
        copy = card;
        int cpu = hw_get(&card, HW_CPU) == 7 ? 1 : 7;
        hw_equip(&copy, HWI_CPU, cpu);
        if (copy.software.width[0] != cpu_program_width(cpu, 0) || copy.software.width[1] != cpu_program_width(cpu, 1)) {
            printf("FAIL: %s: CPU %d gave widths %d / %d\n", path, cpu, copy.software.width[0], copy.software.width[1]);
            failures++;
        }
    }
    failures += check_unlock_all();
    checked++;
    pack_close(&g_pack);
    printf("%d preset designs checked, %d failure(s)\n", checked, failures);
    /* The design viewer's framing (oke_view.c): the body's distance from 0x08c7ebb0,
     * the look-at point at half the height, the eye 0.25 rad above and 0.45 round. */
    static const struct { int body; float dist; } k_views[] = {{31, 23.6f}, {30, 23.6f}, {14, 37.6f}, {12, 27.0f}, {10, 22.0f}};
    for (size_t i = 0; i < sizeof k_views / sizeof k_views[0]; i++) {
        OkeViewFrame v;
        oke_view_frame(k_views[i].body, 10.0f, NULL, &v);
        float dx = v.eye[0] - v.at[0], dy = v.eye[1] - v.at[1], dz = v.eye[2] - v.at[2];
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        bool ok = fabsf(v.distance - k_views[i].dist) < 0.05f && fabsf(d - v.distance) < 0.01f &&
                  fabsf(v.at[1] - 5.0f) < 1e-4f && fabsf(asinf(dy / d) - 0.25f) < 1e-3f &&
                  fabsf(atan2f(dx, dz) - 0.45f) < 1e-3f && fabsf(v.fovy_deg - 30.0f) < 0.01f &&
                  v.x == 20 && v.y == -20 && v.w == 480 && v.h == 272;
        if (!ok || g_verbose)
            printf("%s body %d view: distance %.2f (table %.1f), eye %.2f above the look-at at %.2f, fov %.1f, view %d,%d %dx%d\n",
                   ok ? "  " : "FAIL", k_views[i].body, d, v.distance, dy, v.at[1], v.fovy_deg, v.x, v.y, v.w, v.h);
        failures += !ok;
        checked++;
    }
    return checked && !failures ? 0 : 1;
}
