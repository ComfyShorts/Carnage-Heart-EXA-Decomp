/* Renders every program chip as the chip list and the grid draw it (oke_soft.c,
 * soft_draw_chip_px) through the software GE, with the user's sd_chip0 / sd_cicn0, and
 * checks which ones get a face on their tile:
 *   - every chip type 1..0x34 draws something over its tile (the game's face routines,
 *     the table at 0x08C1F150, draw a glyph for each); the red Conditional Branch
 *     chips (kind 1, 0x0A..0x1C) are listed one by one;
 *   - Button Assignment (0x1B, FUN_08a12e5c): the pad changes when a button's bit is
 *     set (each of the 10 bits on its own), and each of the 5 modes' labels differs.
 *
 *   chexa-chip-face-test [--disc DIR] [--elf FILE] [--png FILE] [-v]
 *
 * --png writes a sheet of all the chips (each type, then Button Assignment's buttons
 * and modes) for looking at; it holds the game's art, so it belongs in orig/.
 * Exits 77 (CTest "skipped") when the game files or the EBOOT aren't there. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "chip_help.h"
#include "fileio.h"
#include "gamedata.h"
#include "ge.h"
#include "gu.h"
#include "heap.h"
#include "lesson.h"
#include "oke_soft.h"
#include "soft_angle.h"
#include "pgchip_edit.h"
#include "psp_imports.h"
#include "psp_shim.h"
#include "soft_example.h"

static int failures, verbose;
static _Alignas(64) uint32_t g_list[0x10000];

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

#define CELL 0x40

static void frame_start(void)
{
    sceGuStart(GU_DIRECT, g_list, sizeof g_list);
    sceGuDrawBuffer(GU_PSM_8888, 0, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    /* the parts of the game's per-packet state (render.c reset_state) a sprite needs */
    sceGuDisable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_BLEND);
    sceGuEnable(GU_ALPHA_TEST);
    sceGuAlphaFunc(6, 0, 0xFF);
    sceGuBlendFunc(0, 2, 3, 0, 0);
    sceGuShadeModel(1);
    sceGuTexFilter(0, 0);
    sceGuTexFunc(0, 1);
    sceGuTexWrap(0, 0);
    sceGuClearColor(0xFF000000);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);
}

static void frame_end(void)
{
    sceGuFinish();
    sceGuSync(0, 0);
}

/* The chip at (0, 0), tile alone or with its face, into `out` (CELL x CELL RGB). */
static void render(const PgChipCommand *c, bool face, uint32_t *out)
{
    frame_start();
    soft_draw_chip_px(c, 0, 0, face);
    frame_end();
    const uint32_t *v = (const uint32_t *)psp_ge_vram();
    for (int y = 0; y < CELL; y++)
        for (int x = 0; x < CELL; x++)
            out[y * CELL + x] = v[y * 512 + x] & 0xFFFFFF;
}

static int differ(const uint32_t *a, const uint32_t *b)
{
    int n = 0;
    for (int i = 0; i < CELL * CELL; i++)
        n += a[i] != b[i];
    return n;
}

static PgChipCommand chip(int type)
{
    PgChipCommand c;
    pgchip_default(&c, type);
    c.b[0] |= 0x80; /* switched on: drawn full, not faded */
    return c;
}

/* --png: a sheet, 7 chips a row. */
static uint32_t g_sheet[7 * CELL * 14 * CELL];
static int g_sheet_n;

static void sheet_add(const uint32_t *px)
{
    int col = g_sheet_n % 7, row = g_sheet_n / 7;
    if (row >= 14)
        return;
    for (int y = 0; y < CELL; y++)
        for (int x = 0; x < CELL; x++)
            g_sheet[(row * CELL + y) * 7 * CELL + col * CELL + x] = px[y * CELL + x] | 0xFF000000u;
    g_sheet_n++;
}

int main(int argc, char **argv)
{
    const char *disc = getenv("CHEXA_DISC"), *elf = "orig/EBOOT.elf", *png = NULL;
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc) disc = argv[++i];
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc) elf = argv[++i];
        else if (!strcmp(argv[i], "--png") && i + 1 < argc) png = argv[++i];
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
    /* The chip pictures (parts/soft) are in one of the sets the game keeps open. */
    static const char *const k_sets[] = {"boot", "gamecommon", "entrance"};
    for (size_t i = 0; i < sizeof k_sets / sizeof k_sets[0] && fileio_file_size("parts/soft/sd_cicn0.gim") <= 0; i++)
        fileset_open(k_sets[i], &g_default_heap, 1, 0);
    if (fileio_file_size("parts/soft/sd_cicn0.gim") <= 0 || fileio_file_size("parts/soft/sd_chip0.gim") <= 0) {
        printf("FAIL: parts/soft/sd_cicn0.gim and sd_chip0.gim aren't in an open file set\n");
        return 1;
    }
    sceGuInit();

    static uint32_t tile[CELL * CELL], face[CELL * CELL], other[CELL * CELL];
    int missing = 0, red = 0, red_ok = 0;
    for (int t = 1; t < PGCHIP_TYPE_END; t++) {
        if (t == PGCHIP_RETURN)
            continue;
        PgChipCommand c = chip(t);
        render(&c, false, tile);
        render(&c, true, face);
        int n = differ(tile, face);
        sheet_add(face);
        bool is_red = pgchip_kind(t) == 1;
        red += is_red;
        red_ok += is_red && n > 0;
        missing += n == 0;
        if (is_red || n == 0)
            CHECK(n > 0, "type 0x%02X%s: %d pixels of face over the tile", t, is_red ? " (red)" : "", n);
    }
    CHECK(missing == 0, "%d chip types drawn without a face", missing);
    CHECK(red > 0 && red_ok == red, "red Conditional Branch chips with a face: %d of %d", red_ok, red);

    /* Button Assignment: the pad with no button lit, then each button alone. */
    PgChipCommand pad = chip(0x1B);
    pad.b[2] = pad.b[3] = 0;
    pad.b[4] = 0;
    render(&pad, true, face);
    int changed = 0;
    for (int i = 0; i < 10; i++) {
        PgChipCommand one = pad;
        one.b[2] = (uint8_t)((1 << i) & 0xFF);
        one.b[3] = (uint8_t)((1 << i) >> 8);
        render(&one, true, other);
        sheet_add(other);
        int n = differ(face, other);
        changed += n > 0;
        if (verbose)
            printf("      Button Assignment, bit %d set: %d pixels change\n", i, n);
    }
    CHECK(changed == 10, "Button Assignment: each of the 10 button bits lights its part of the pad (%d of 10)", changed);
    /* The modes' labels: each differs from the others. */
    static uint32_t mode_px[5][CELL * CELL];
    for (int m = 0; m < 5; m++) {
        PgChipCommand one = pad;
        one.b[4] = (uint8_t)m;
        render(&one, true, mode_px[m]);
        sheet_add(mode_px[m]);
    }
    int distinct = 0;
    for (int a = 0; a < 5; a++)
        for (int b = a + 1; b < 5; b++)
            distinct += differ(mode_px[a], mode_px[b]) > 0;
    CHECK(distinct == 10, "Button Assignment: the 5 modes draw 5 different labels (%d of 10 pairs differ)", distinct);

    /* Faces picked from a table by a parameter (Rotate 0x1F, Quick Rotation 0x22, ...):
     * the tables hold s32 words with flags in the upper half (Rotate's 0x00010005),
     * and the face routines take the low halfword as the glyph (FUN_08a0d2b0). Each
     * type's default chip must give a glyph inside sd_cicn0's table (0x08c1df90 up to
     * the ASCII table at 0x08c1e81e: 365 entries); before the fix Rotate read 65541. */
    {
        int bad = 0;
        for (int t = 1; t < PGCHIP_TYPE_END; t++) {
            if (!pgchip_valid_type(t))
                continue;
            PgChipCommand c = chip(t);
            int g = soft_face_glyph(&c);
            if (g >= 365) {
                bad++;
                printf("      type 0x%02X: glyph %d\n", t, g);
            }
        }
        CHECK(bad == 0, "default chips' face glyphs inside sd_cicn0's table (%d out of range)", bad);
        PgChipCommand rot = chip(0x1F);
        CHECK(soft_face_glyph(&rot) == 5, "Rotate (0x1F) default face: glyph 5 (the table's 0x00010005), got %d",
              soft_face_glyph(&rot));
    }

    /* The face's extras (FUN_08a0d2b0's flip byte, FUN_08a10a4c / FUN_08a10938's
     * numbers, FUN_08a10820's time picture). */
    {
        static uint32_t a_px[CELL * CELL], b_px[CELL * CELL];
        PgChipCommand left = chip(0x1F), right = chip(0x1F);
        left.b[2] = 0;  /* 0x00010005: mirrored */
        right.b[2] = 1; /* 0x00000005 */
        left.b[4] = right.b[4] = 0;
        left.b[5] = right.b[5] = 0;
        render(&left, true, a_px);
        render(&right, true, b_px);
        sheet_add(a_px);
        sheet_add(b_px);
        CHECK(differ(a_px, b_px) > 0, "Rotate: left (flip byte 1) and right draw differently");
        PgChipCommand thirty = left;
        thirty.b[4] = 30;
        render(&thirty, true, b_px);
        sheet_add(b_px);
        CHECK(differ(a_px, b_px) > 0, "Rotate 30: the number replaces the infinity mark");
        PgChipCommand mv = chip(0x1E);
        mv.b[4] = 0;
        mv.b[5] = 0;
        render(&mv, true, a_px);
        mv.b[4] = 120;
        render(&mv, true, b_px);
        sheet_add(b_px);
        CHECK(differ(a_px, b_px) > 0, "Move 120: the number replaces the infinity mark");
        {
            /* Move's direction byte picks a table word whose byte 3 turns the arrow a
             * quarter (sceGuSprite's corner 1: one axis swapped, the GE rotates the
             * texture; PPSSPP RotateUV). Directions 0 / 1 are Left / Right (the owner's
             * shots: the info panel says Left / Right), 2 / 3 Forward / Backward. Each
             * arrow's face pixels (where it differs from the bare tile): the bounding box
             * and the centroid, which leans toward the tail (sd_cicn0's
             * arrow has a long, wide shaft and a short head). */
            static uint32_t face[4][CELL * CELL], tile[CELL * CELL];
            PgChipCommand m = chip(0x1E);
            m.b[4] = 0;
            m.b[5] = 0;
            render(&m, false, tile);
            for (int d = 0; d < 4; d++) {
                m.b[2] = (uint8_t)d;
                render(&m, true, face[d]);
                sheet_add(face[d]);
            }
            /* the arrow's pixels: off the bare tile, where the four faces don't all agree
             * (the infinity mark is the same in each) */
            float cx[4], cy[4];
            int bw[4], bh[4];
            for (int d = 0; d < 4; d++) {
                long sx = 0, sy = 0, n = 0;
                int x0 = CELL, y0 = CELL, x1 = -1, y1 = -1;
                for (int i = 0; i < CELL * CELL; i++) {
                    int same = 0;
                    for (int e = 0; e < 4; e++)
                        same += face[e][i] == face[d][i];
                    if (same == 4 || face[d][i] == tile[i])
                        continue;
                    int x = i % CELL, y = i / CELL;
                    sx += x, sy += y, n++;
                    x0 = SDL_min(x0, x), x1 = SDL_max(x1, x), y0 = SDL_min(y0, y), y1 = SDL_max(y1, y);
                }
                cx[d] = n ? (float)sx / n : 0;
                cy[d] = n ? (float)sy / n : 0;
                bw[d] = x1 - x0 + 1;
                bh[d] = y1 - y0 + 1;
            }
            CHECK(cy[2] > cy[3], "Move Forward's arrow points up, Backward's down (centroid y %.1f / %.1f)", cy[2],
                  cy[3]);
            CHECK(cx[0] > cx[1], "Move Left's arrow points left, Right's right (centroid x %.1f / %.1f)", cx[0], cx[1]);
            CHECK((bw[0] - bh[0]) * (bw[2] - bh[2]) <= 0 && (bw[1] - bh[1]) * (bw[3] - bh[3]) <= 0,
                  "Move Left / Right: the up arrow turned a quarter (%dx%d, %dx%d; up %dx%d)", bw[0], bh[0], bw[1],
                  bh[1], bw[2], bh[2]);
        }
        PgChipCommand w0 = chip(0x03), w1 = chip(0x03);
        w0.b[2] = 0;
        w1.b[2] = 1;
        render(&w0, true, a_px);
        render(&w1, true, b_px);
        sheet_add(a_px);
        sheet_add(b_px);
        CHECK(differ(a_px, b_px) > 0, "Wait: the time's picture follows byte 2");
        PgChipCommand h0 = chip(0x02), h1 = chip(0x02);
        h0.b[2] = 1;
        h1.b[2] = 14;
        render(&h0, true, a_px);
        render(&h1, true, b_px);
        sheet_add(b_px);
        CHECK(differ(a_px, b_px) > 0, "Halt: the time (byte 2) is drawn");

        /* The other routines' marks (the owner's PPSSPP shots: Shoot Reticle "W1 10",
         * Start Reticle "ON" over "W1", Special Move "Special" over its number). Each
         * pair differs only in the byte the routine draws. */
        static const struct { int type, byte, a, b; const char *what; } k_pairs[] = {
            {0x2B, 4, 3, 10, "Shoot Reticle: the shot count (FUN_08a0f2b4)"},
            {0x2B, 2, 0, 1, "Shoot Reticle: current weapon \"WC\" vs \"W1\""},
            {0x29, 2, 0, 1, "Start Reticle: the weapon (FUN_08a0f128)"},
            {0x29, 2, 0, 5, "Start Reticle: cancel (glyph 0xA8)"},
            {0x25, 2, 0, 1, "Special Move: its number (FUN_08a0ef08)"},
            {0x24, 3, 5, 25, "Defend: the time in /30 s (FUN_08a10c84)"},
            {0x1D, 2, 0, 1, "Halt Action: the picture of byte 2 (FUN_08a108ac)"},
            {0x30, 2, 0, 3, "Aim: none vs weapon 3 (FUN_08a12490)"},
            {0x11, 2, 10, 90, "Random branch: the percentage (FUN_08a11ac8)"},
            {0x05, 3, 0, 4, "Counter Input: the source's picture (0x08c1ee28's routines)"},
            /* the owner's PPSSPP shots: Move Reticle's two dials under the "F" */
            {0x2A, 5, 0, 0x23, "Move Reticle: the direction dial's needle (FUN_08a0e3ac, 88 deg)"},
            {0x2A, 7, 0, 0x0F, "Move Reticle: the elevation dial's needle (FUN_08a0e5d4, 38 deg)"},
            {0x27, 2, 0, 45, "Select and Fire: the direction dial's needle (FUN_08a11018)"},
            /* the range pictures (FUN_08a0eea8): Assess Battle Area's fan and box */
            {0x0B, 4, 25, 50, "Assess Battle Area: the fan's far distance and its label (50M / 100M)"},
            {0x0B, 5, 0, 45, "Assess Battle Area: the fan's direction"},
            {0x0B, 2, 0x5A, 0x5B, "Assess Battle Area: a fan (bit 0 clear) vs a box (set)"},
        };
        for (size_t i = 0; i < sizeof k_pairs / sizeof k_pairs[0]; i++) {
            PgChipCommand pa = chip(k_pairs[i].type), pb = pa;
            pa.b[k_pairs[i].byte] = (uint8_t)k_pairs[i].a;
            pb.b[k_pairs[i].byte] = (uint8_t)k_pairs[i].b;
            render(&pa, true, a_px);
            render(&pb, true, b_px);
            sheet_add(b_px);
            CHECK(differ(a_px, b_px) > 0, "%s: byte %d = %d and %d draw differently", k_pairs[i].what,
                  k_pairs[i].byte, k_pairs[i].a, k_pairs[i].b);
        }
    }

    /* The range editor's zoom (FUN_08a9dac0, PGCHIP::CRange's levels): the owner's
     * PPSSPP shots show 50m / 100m rings at Long 98 m, 100m / 200m at 115 m, and
     * 200m / 400m squares for a 200 m box at Y 185 m. */
    {
        uint8_t fan98[4] = {0, 45, 49, 0}, fan115[4] = {0, 45, 53, 0}, box185[4] = {0x5B, 0, 0, 0};
        box185[1] = (uint8_t)soft_range_step(200);
        box185[0] = (uint8_t)(soft_range_step(200) << 1 | 1);
        box185[3] = (uint8_t)soft_range_step(185);
        CHECK(pgchip_range_distance(49) == 98 && soft_range_level(fan98) == 1,
              "range level: Long %d m is level %d (50m / 100m rings)", pgchip_range_distance(49), soft_range_level(fan98));
        CHECK(pgchip_range_distance(53) == 115 && soft_range_level(fan115) == 2,
              "range level: Long %d m is level %d (100m / 200m rings)", pgchip_range_distance(53),
              soft_range_level(fan115));
        CHECK(soft_range_level(box185) == 3, "range level: a 200 m box at Y %d m is level %d (200m / 400m)",
              pgchip_range_distance((int8_t)box185[3]), soft_range_level(box185));
    }

    /* The help line's sentence (MakePgChipHelp FUN_08a96f9c), against the owner's
     * PPSSPP shot: Shoot Reticle, Weapon 1, Normal, 10 shots. */
    {
        char text[256];
        PgChipCommand shoot = chip(0x2B);
        shoot.b[2] = 1;
        shoot.b[3] = 0;
        shoot.b[4] = 10;
        chip_help_text(&shoot, true, NULL, text, sizeof text);
        /* (the sentence itself is the game's text, so it isn't written here: the
         * owner's shot reads it word for word; check its three filled places) */
        CHECK(strstr(text, " 10 ") && strstr(text, "Weapon 1 ") && strstr(text, "Normal") && !strchr(text, '%'),
              "Shoot Reticle's help: \"%s\" (10 shots, Weapon 1, Normal)", text);
        PgChipCommand rot = chip(0x1F);
        rot.b[2] = 0;
        rot.b[4] = rot.b[5] = 0;
        char param[256];
        chip_help_text(&rot, true, NULL, text, sizeof text);
        chip_help_text(&rot, false, NULL, param, sizeof param);
        CHECK(strstr(text, "Left") && strlen(param) > strlen(text) + 10,
              "endless Rotate: \"%s\" in Edit Chips, a third line in the parameter menu", text);
        PgChipCommand cnt = chip(0x06);
        cnt.b[6] = 0x80; /* CNT-A <- value */
        cnt.b[7] = 1;    /* + */
        cnt.b[2] = 0x96; /* 150 hundredths */
        cnt.b[3] = cnt.b[4] = cnt.b[5] = 0;
        chip_help_text(&cnt, true, NULL, text, sizeof text);
        CHECK(strstr(text, "CNT-A") && strstr(text, "1.5"), "counter operation: \"%s\" (hundredths as 1.5)", text);
        int empty = 0;
        for (int t = 1; t < PGCHIP_TYPE_END; t++) {
            if (!pgchip_valid_type(t) || t == PGCHIP_RETURN)
                continue;
            PgChipCommand c = chip(t);
            if (!chip_help_text(&c, false, NULL, text, sizeof text)) {
                empty++;
                printf("      type 0x%02X: no help sentence\n", t);
            } else if (verbose)
                printf("      0x%02X %s\n", t, text);
        }
        CHECK(empty == 0, "every chip type's default chip has a help sentence (%d without)", empty);
    }

    /* The mini-map (CPgChipWnd::CInfoWnd::Create FUN_08a2d4ec). Layouts from
     * FUN_08a1ff4c; sizes from the tables at 0x08c20650 / 0x08c206ce / 0x08c2074c.
     * Layout 3's background (sd_minw5) is the map's exact size; layout 2's is one
     * pixel short of it (the last step), layouts 0 and 1 draw a larger one. */
    static const struct { int main, sub1, sub2, base, w, h; } k_maps[] = {
        {4, 0, 0, 0, 76, 76}, {6, 0, 0, 1, 76, 76}, {10, 0, 0, 2, 84, 84}, {15, 7, 7, 3, 119, 79},
    };
    for (size_t i = 0; i < sizeof k_maps / sizeof k_maps[0]; i++) {
        int base, x, y, w, h, bw = 0, bh = 0;
        bool ok = soft_minimap_layout(k_maps[i].main, k_maps[i].sub1, k_maps[i].sub2, &base, &x, &y, &w, &h);
        soft_minimap_back_size(base, &bw, &bh);
        CHECK(ok && base == k_maps[i].base && w == k_maps[i].w && h == k_maps[i].h && x == 480 - w && y == 0,
              "mini-map for areas %d/%d/%d: layout %d, %dx%d at (%d, %d); background %dx%d", k_maps[i].main,
              k_maps[i].sub1, k_maps[i].sub2, base, w, h, x, y, bw, bh);
        CHECK(bw >= w - 1 && bh >= h - 1, "layout %d's background (%dx%d) covers the map (%dx%d)", base, bw, bh, w, h);
    }
    int base, x, y, w, h;
    CHECK(!soft_minimap_layout(8, 0, 0, &base, &x, &y, &w, &h) && base == -1, "areas 8/0/0: no mini-map");
    CHECK(!soft_minimap_layout(15, 7, 0, &base, &x, &y, &w, &h), "areas 15/7/0: no mini-map");
    /* The scroll (FUN_08a2e854): box x 0x50, 0x100 wide; a cursor inside stays put,
     * one past the right edge by 0x30 scrolls 0x30, one left of it scrolls back. */
    CHECK(soft_scroll_box(0, 0x60, 0x40, 0x50, 0x100) == 0, "scroll: cursor inside the box, no scroll");
    CHECK(soft_scroll_box(0, 0x140, 0x40, 0x50, 0x100) == 0x30, "scroll: 0x30 past the right edge scrolls 0x30");
    CHECK(soft_scroll_box(0x100, 0x120, 0x40, 0x50, 0x100) == 0xD0, "scroll: 0x30 left of the box scrolls back 0x30");
    CHECK(soft_scroll_box(0, 0x2D, 0x40, 0x50, 0x100) == -0x23,
          "scroll: no clamp at the areas' edge (the first cell, 0x2D, scrolls to -0x23)");

    /* Example Solution (CLectureSampleAnswers): the pack's answers.conf, its lesson
     * numbers named as the owner's PPSSPP list shows them, and a sample card read. */
    {
        int n = soft_example_count();
        CHECK(n == 36, "answers.conf: %d answers", n);
        const SoftExample *first = soft_example_get(0);
        CHECK(first && first->lecture == 5 && first->copy_type == EXAMPLE_PROGRAM &&
                  !strcmp(first->file, "oke_l05_a.bin") && strchr(first->comment, '\n'),
              "the first answer: lecture 5, copy type 0, oke_l05_a.bin, a two-line comment");
        static const struct { int lecture; const char *title; } k_names[] = {
            {5, "Manual OKE Setup"}, {13, "8-Directional Movement"}, {16, "Camera Control"}, {20, "Reticle Overview"},
        };
        for (size_t i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
            const char *t = lesson_title(lesson_card_numbered(k_names[i].lecture));
            CHECK(!strcmp(t, k_names[i].title), "lecture %d is \"%s\" (got \"%s\")", k_names[i].lecture,
                  k_names[i].title, t);
        }
        static OkeDataBase card;
        CHECK(first && soft_example_card(first, &card) && card.software.width[0] > 0,
              "oke_l05_a.bin reads as a card (main program %d wide)", card.software.width[0]);
        /* the value copy: "\n" breaks a line, a Shift-JIS pair whose second byte is a
         * backslash (0x81 0x5C) stays whole */
        static const char conf[] = "[COMMON]\r\npath\t= dir/\r\n[ANSWER]\r\nlecture = 7\r\n"
                                   "copy_type = 2\r\nfile = a.bin\r\ncomment = x\x81\\n\\ny\r\n";
        CHECK(soft_example_parse(conf, (long)sizeof conf - 1) == 1, "parse: one answer");
        const SoftExample *e = soft_example_get(0);
        CHECK(e && e->lecture == 7 && e->copy_type == 2 && !strcmp(e->file, "a.bin") &&
                  !strcmp(e->comment, "x\x81\\n\ny"),
              "parse: lecture, copy type, file and the comment's escapes");
    }

    if (png) {
        SDL_Surface *s = SDL_CreateSurfaceFrom(7 * CELL, 14 * CELL, SDL_PIXELFORMAT_ABGR8888, g_sheet, 7 * CELL * 4);
        if (s && SDL_SavePNG(s, png))
            printf("wrote %s\n", png);
        SDL_DestroySurface(s);
    }
    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
