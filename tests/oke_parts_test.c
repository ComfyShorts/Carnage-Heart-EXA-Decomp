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
 * And the parts list's layout (oke_parts_layout in oke_menu.c): every highlight box
 * (op 0x29) of the lessons that explain the list (Armor Thickness tutorial12c, CPU
 * tutorial16c, Weapon tutorial23d, read from the disc's scripts at run time) lands on
 * one of its windows (each edge within 4 px) or holds a specs cell's label and number.
 *
 *   chexa-oke-parts-test [--disc DIR] [--elf FILE] [-v]
 *
 * Exits 77 (CTest "skipped") when the game files or the EBOOT aren't there. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fileio.h"
#include "gamedata.h"
#include "heap.h"
#include "oke_menu.h"
#include "oke_view.h"
#include "scene.h"
#include "oke_parts.h"
#include "packfile.h"
#include "psp_shim.h"
#include "savedata.h"
#include "shop_menu.h"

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

/* r on screen: a window's rectangle clipped to the 480 x 272 screen. */
static void clip(const int in[4], int out[4])
{
    int x0 = in[0] < 0 ? 0 : in[0], y0 = in[1] < 0 ? 0 : in[1];
    int x1 = in[0] + in[2] > 480 ? 480 : in[0] + in[2], y1 = in[1] + in[3] > 272 ? 272 : in[1] + in[3];
    out[0] = x0, out[1] = y0, out[2] = x1 - x0, out[3] = y1 - y0;
}

static int near(const int a[4], const int b[4])
{
    return abs(a[0] - b[0]) <= 4 && abs(a[1] - b[1]) <= 4 && abs(a[0] + a[2] - b[0] - b[2]) <= 4 &&
           abs(a[1] + a[3] - b[1] - b[3]) <= 4;
}

static int holds(const int r[4], int x, int y)
{
    return x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3];
}

/* What box r points at on the parts screen, or NULL. */
static const char *box_target(const int r[4])
{
    OkePartsLayout l;
    oke_parts_layout(&l);
    int w[4];
    clip(l.list, w);
    if (near(r, w))
        return "the list";
    clip(l.weight, w);
    if (near(r, w))
        return "the weight window";
    clip(l.specs, w);
    if (near(r, w))
        return "the specs window";
    static char cell[32];
    for (int row = 0; row < 2; row++)
        for (int col = 0; col < 5; col++) {
            int lx, ly, vx, vy;
            oke_parts_cell(row, col, &lx, &ly, &vx, &vy);
            /* the box holds the label's and the number's first glyphs (12 x 12) and
             * no other cell's */
            int ox, oy, ovx, ovy;
            oke_parts_cell(row, col + 1, &ox, &oy, &ovx, &ovy);
            if (holds(r, lx, ly) && holds(r, vx + 11, vy + 11) && !holds(r, ox, oy)) {
                snprintf(cell, sizeof cell, "specs cell %d,%d", row, col);
                return cell;
            }
        }
    return NULL;
}

static int check_lesson_boxes(void)
{
    /* The lines about the parts list. Armor Thickness's "the weight turns yellow" box
     * (the third of tutorial12c) is on the lesson's slide (the "Armor Overview" picture
     * the script shows as its background), not on the parts screen: it is allowed to
     * miss. */
    static const struct { const char *file, *id; int may_miss; } k[] = {
        {"adv/tutorial_c.chs", "tutorial12c", 1},
        {"adv/tutorial_c.chs", "tutorial16c", 0},
        {"adv/tutorial_f.chs", "tutorial23d", 0},
    };
    int failures = 0;
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        int rects[32][4];
        savedata_story_new();
        int n = scene_highlights(k[i].file, k[i].id, rects, 32);
        if (n <= 0) {
            printf("FAIL: %s %s: no highlight boxes read\n", k[i].file, k[i].id);
            failures++;
            continue;
        }
        int missed = 0, seen = 0;
        for (int j = 0; j < n; j++) {
            /* the same box set twice in a row counts once */
            if (j > 0 && !memcmp(rects[j], rects[j - 1], sizeof rects[j]))
                continue;
            seen++;
            const char *t = box_target(rects[j]);
            if (!t)
                missed++;
            if (g_verbose || !t)
                printf("%s %s box (%d, %d, %d, %d): %s\n", t ? "  " : "MISS", k[i].id, rects[j][0], rects[j][1],
                       rects[j][2], rects[j][3], t ? t : "nothing on the parts screen");
        }
        if (missed > k[i].may_miss) {
            printf("FAIL: %s: %d of %d boxes point at nothing\n", k[i].id, missed, seen);
            failures++;
        }
    }
    return failures;
}

/* The parts list's icons and colours (CEquipmentIcon FUN_088d88a4, FUN_088da22c,
 * FUN_088dad64): every weapon but "No Weapon" has a cell inside the sheet's 8 x 3
 * weapon rows, armour rows 3-4, additional armour row 5, options row 6; bodies, CPUs
 * and "none" have none. Cluster Hammer (ability 9) is cell 8, Hornet (rocket,
 * category 14) cell 0x17 (0x70, 0x20). A new design's body list: bodies 0x19, 0x1A, 0x1C, 0x1D,
 * 0x23 dark grey, the rest green; with a card, the state is the weight state with the
 * part on. */
static int check_icons_colors(const OkeDataBase *card)
{
    int bad = 0, u, v;
    for (int w = 0; w < OKE_WEAPONS; w++) {
        bool has = part_icon(HWI_WEAPON1, w, &u, &v);
        if (has != (w != 0) || (has && (u < 0 || u > 0x70 || v < 0 || v > 0x20))) {
            printf("FAIL: weapon %d (%s) icon %d at %d,%d\n", w, oke_weapon_name(w), has, u, v);
            bad++;
        }
    }
    if (!part_icon(HWI_WEAPON1 + 2, 22, &u, &v) || u != 0 || v != 16) {
        printf("FAIL: Cluster Hammer's icon cell %d,%d (expected 0,16)\n", u, v);
        bad++;
    }
    if (!part_icon(HWI_WEAPON1, 36, &u, &v) || u != 0x70 || v != 32) {
        printf("FAIL: Hornet's icon cell %d,%d (expected 0x70,32)\n", u, v);
        bad++;
    }
    if (!part_icon(HWI_ARMOR, 11, &u, &v) || u != 0x30 || v != 0x40 || !part_icon(HWI_ADD_ARMOR, 1, &u, &v) ||
        u != 0 || v != 0x50 || part_icon(HWI_ADD_ARMOR, 0, &u, &v) || !part_icon(HWI_OPTION1, 10, &u, &v) ||
        u != 0x10 || v != 0x70 || part_icon(HWI_OPTION1 + 1, 0, &u, &v) || part_icon(HWI_BODY, 3, &u, &v) ||
        part_icon(HWI_CPU, 3, &u, &v)) {
        printf("FAIL: armour / additional armour / option / body / CPU icon cells\n");
        bad++;
    }
    for (int b = 0; b < OKE_BODIES; b++) {
        int want = b == 0x19 || b == 0x1A || b == 0x1C || b == 0x1D || b == 0x23;
        if (part_weight_state(card, false, HWI_BODY, b) != want) {
            printf("FAIL: new design body %d state not %d\n", b, want);
            bad++;
        }
    }
    for (int w = 0; w < OKE_WEAPONS; w++) {
        OkeDataBase copy = *card;
        hw_equip(&copy, HWI_WEAPON1, w);
        if (part_weight_state(card, true, HWI_WEAPON1, w) != oke_weight_state(&copy)) {
            printf("FAIL: weapon %d state differs from the weight state with it on\n", w);
            bad++;
        }
    }
    if (part_state_color(0) != 0xFF539C56u || part_state_color(1) != 0xFF3F3F3Fu || part_state_color(2) != 0xFF0F84DFu ||
        part_state_color(3) != 0xFF1717D4u) {
        printf("FAIL: list name colours\n");
        bad++;
    }
    if (g_verbose)
        printf("parts list icons and colours: %d failure(s)\n", bad);
    return bad;
}

/* The port's Shop unlock (shop_unlock.c, docs/mod-features/shop-unlocked.md): a new
 * Battle Mode game sells bodies 14 and 33 and the Other items 0x14-0x1E (nine maps,
 * Customize Music, Snapshot); after shop_unlock_all they are all owned, with the
 * maps available and the two menu items on, nothing is for sale and no Victory
 * Points are spent. An item put on sale afterwards (a mod) is unlocked the same way. */
static int check_shop_unlock(void)
{
    int bad = 0;
    savedata_battle_mode_new();
    int money = savedata_money();
    int n = shop_unlock_all();
    if (n != 13)
        printf("FAIL: shop unlock: %d items unlocked, 13 expected\n", n), bad++;
    if (savedata_stock(STOCK_BODY, 14) != 2 || savedata_stock(STOCK_BODY, 33) != 2)
        printf("FAIL: shop unlock: bodies 14 / 33 at %d / %d, not owned\n", savedata_stock(STOCK_BODY, 14),
               savedata_stock(STOCK_BODY, 33)), bad++;
    static const int k_maps[] = {0xE, 0xF, 0x10, 0x12, 0x13, 0x14, 0x15, 0x16, 0x18};
    for (unsigned i = 0; i < sizeof k_maps / sizeof k_maps[0]; i++)
        if (!savedata_stage_available(k_maps[i]))
            printf("FAIL: shop unlock: map %d not available\n", k_maps[i]), bad++;
    if (savedata_menu_limit(LIMIT_SYSTEM + 3) != 1 || savedata_menu_limit(LIMIT_DESIGN + 5) != 1)
        printf("FAIL: shop unlock: Customize Music / Snapshot not switched on\n"), bad++;
    for (int g = 0; g < STOCK_GROUPS; g++)
        for (int id = 0; id < 0x40; id++)
            if (savedata_stock(g, id) == 1)
                printf("FAIL: shop unlock: group %d item %d still for sale\n", g, id), bad++;
    if (savedata_money() != money)
        printf("FAIL: shop unlock spent Victory Points (%d -> %d)\n", money, savedata_money()), bad++;
    savedata_set_stock(STOCK_WEAPON, 5, 1); /* a "modded" item put on sale */
    if (shop_unlock_all() != 1 || savedata_stock(STOCK_WEAPON, 5) != 2 || shop_unlock_all() != 0)
        printf("FAIL: shop unlock: an item put on sale later isn't unlocked once\n"), bad++;
    if (g_verbose || bad)
        printf("shop unlock: %d failure(s)\n", bad);
    savedata_battle_mode_new();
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
    failures += check_shop_unlock();
    checked++;
    {
        /* The Shop's Body list shows Hades at 11960 kg in PPSSPP (the owner's shot,
         * 2026-12-05): the body's 11400 plus its full energy's 2800 x 0.2. */
        int hades = -1;
        for (int b = 0; b < OKE_BODIES; b++)
            if (oke_body_name(b) && !strcmp(oke_body_name(b), "Hades"))
                hades = b;
        int w = hades >= 0 ? shop_menu_body_weight(hades) : -1;
        if (g_verbose)
            printf("shop: Hades (body %d) weighs %d in the specs window\n", hades, w);
        if (w != 11960) {
            printf("FAIL: the Shop's specs window gives Hades %d kg, PPSSPP shows 11960\n", w);
            failures++;
        }
    }
    {
        static OkeDataBase preset;
        if (load("preset/arena/oke_b01_1.bin", &preset))
            failures += check_icons_colors(&preset);
        else
            failures++, printf("FAIL: no preset/arena/oke_b01_1.bin\n");
    }
    checked++;
    static uint8_t heap_mem[8 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    failures += check_lesson_boxes();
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
