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

#include "fileio.h"
#include "gamedata.h"
#include "ge.h"
#include "gu.h"
#include "heap.h"
#include "oke_soft.h"
#include "pgchip_edit.h"
#include "psp_imports.h"
#include "psp_shim.h"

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
static uint32_t g_sheet[7 * CELL * 12 * CELL];
static int g_sheet_n;

static void sheet_add(const uint32_t *px)
{
    int col = g_sheet_n % 7, row = g_sheet_n / 7;
    if (row >= 12)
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

    if (png) {
        SDL_Surface *s = SDL_CreateSurfaceFrom(7 * CELL, 12 * CELL, SDL_PIXELFORMAT_ABGR8888, g_sheet, 7 * CELL * 4);
        if (s && SDL_SavePNG(s, png))
            printf("wrote %s\n", png);
        SDL_DestroySurface(s);
    }
    printf("%s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
