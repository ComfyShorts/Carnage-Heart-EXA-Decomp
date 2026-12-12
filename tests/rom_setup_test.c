/* The ISO setup's pure parts (src/platform/rom_setup.c): SHA-256, an ISO 9660 image
 * this test writes itself (no game data), PARAM.SFO, the checks, the copy, and the
 * EBOOT checks. No window and no game files needed.
 *
 *   chexa-rom-setup-test [-v] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "portable.h"
#include "rom_setup.h"

static int g_fail, g_verbose;

#define CHECK(c)                                                                \
    do {                                                                        \
        if (!(c)) {                                                             \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #c); \
            g_fail++;                                                           \
        }                                                                       \
    } while (0)

/* ---- a tiny ISO 9660 writer ---- */
#define SEC 2048
static unsigned char g_img[64 * SEC];

static void le32(unsigned char *p, unsigned v) { p[0] = v, p[1] = v >> 8, p[2] = v >> 16, p[3] = v >> 24; }
static void be32(unsigned char *p, unsigned v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }

/* A directory record at p; returns its length. */
static int rec(unsigned char *p, unsigned lba, unsigned size, int dir, const char *name, int nlen)
{
    int len = 33 + nlen + (nlen % 2 == 0 ? 1 : 0);
    memset(p, 0, len);
    p[0] = (unsigned char)len;
    le32(p + 2, lba), be32(p + 6, lba);
    le32(p + 10, size), be32(p + 14, size);
    p[25] = dir ? 2 : 0;
    p[32] = (unsigned char)nlen;
    memcpy(p + 33, name, nlen);
    return len;
}

typedef struct {
    const char *name;
    unsigned lba, size;
    int dir;
} Ent;

/* A folder's sector: ".", ".." and the entries. */
static void dir_sector(unsigned lba, unsigned parent, const Ent *e, int n)
{
    unsigned char *p = g_img + lba * SEC;
    int o = 0;
    o += rec(p + o, lba, SEC, 1, "\0", 1);
    o += rec(p + o, parent, SEC, 1, "\1", 1);
    for (int i = 0; i < n; i++)
        o += rec(p + o, e[i].lba, e[i].size, e[i].dir, e[i].name, (int)strlen(e[i].name));
}

static unsigned make_sfo(unsigned char *out, const char *id, const char *title)
{
    /* two keys: DISC_ID, TITLE */
    unsigned char *p = out;
    memset(p, 0, 256);
    memcpy(p, "\0PSF", 4);
    le32(p + 4, 0x101);
    unsigned keys = 20 + 2 * 16, data = keys + 16;
    le32(p + 8, keys), le32(p + 12, data), le32(p + 16, 2);
    memcpy(p + keys, "DISC_ID\0TITLE\0", 14);
    /* entry 0 */
    p[20] = 0, p[21] = 0, p[22] = 4, p[23] = 2;
    le32(p + 24, (unsigned)strlen(id) + 1), le32(p + 28, 16), le32(p + 32, 0);
    /* entry 1 */
    p[36] = 8, p[37] = 0, p[38] = 4, p[39] = 2;
    le32(p + 40, (unsigned)strlen(title) + 1), le32(p + 44, 64), le32(p + 48, 16);
    strcpy((char *)p + data, id);
    strcpy((char *)p + data + 16, title);
    return data + 16 + 64;
}

/* Writes the image: Carnage Heart EXA's layout with made-up contents. */
static size_t make_iso(const char *path, const char *disc_id, int with_voice, const unsigned char *eboot,
                       unsigned eboot_size)
{
    memset(g_img, 0, sizeof g_img);
    unsigned char *pvd = g_img + 16 * SEC;
    pvd[0] = 1;
    memcpy(pvd + 1, "CD001", 5);
    pvd[6] = 1;
    pvd[128] = SEC & 0xff, pvd[129] = SEC >> 8;
    rec(pvd + 156, 18, SEC, 1, "\0", 1);
    unsigned char *term = g_img + 17 * SEC;
    term[0] = 255;
    memcpy(term + 1, "CD001", 5);
    /* files */
    unsigned sfo_n = make_sfo(g_img + 24 * SEC, disc_id, "Carnage Heart EXA");
    const char *idx = "an index";
    memcpy(g_img + 25 * SEC, idx, strlen(idx));
    for (int i = 0; i < 3000; i++) /* common.dat: two sectors */
        g_img[26 * SEC + i] = (unsigned char)(i * 7);
    memcpy(g_img + 28 * SEC, "voices", 6);
    memcpy(g_img + 29 * SEC, "music", 5);
    unsigned eb_lba = 30;
    if (eboot_size)
        memcpy(g_img + eb_lba * SEC, eboot, eboot_size);
    unsigned total = eb_lba + (eboot_size + SEC - 1) / SEC;
    Ent root[] = {{"PSP_GAME", 19, SEC, 1}, {"UMD_DATA.BIN;1", 25, 8, 0}};
    dir_sector(18, 18, root, 2);
    Ent game[] = {{"PARAM.SFO;1", 24, sfo_n, 0}, {"SYSDIR", 21, SEC, 1}, {"USRDIR", 20, SEC, 1}};
    dir_sector(19, 18, game, 3);
    Ent usr[] = {{"chexa.idx;1", 25, (unsigned)strlen(idx), 0},
                 {"common.dat;1", 26, 3000, 0},
                 {"sound", 22, SEC, 1},
                 {"voice.dat;1", 28, 6, 0}};
    dir_sector(20, 19, usr, with_voice ? 4 : 3);
    Ent sys[] = {{"EBOOT.BIN;1", eb_lba, eboot_size, 0}};
    dir_sector(21, 19, sys, 1);
    Ent snd[] = {{"bgm01.at3;1", 29, 5, 0}};
    dir_sector(22, 20, snd, 1);
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    fwrite(g_img, SEC, total, f);
    fclose(f);
    return (size_t)total * SEC;
}

static char *read_all(const char *path, size_t *n)
{
    return SDL_LoadFile(path, n);
}

static void hex(const unsigned char *h, char *out)
{
    for (int i = 0; i < 32; i++)
        sprintf(out + 2 * i, "%02x", h[i]);
}

int main(int argc, char **argv)
{
    g_verbose = argc > 1 && !strcmp(argv[1], "-v");
    char msg[600];

    /* SHA-256: FIPS 180-2's examples. */
    unsigned char h[32];
    char hx[65];
    RomSha256 s;
    rom_sha256_init(&s);
    rom_sha256_update(&s, "abc", 3);
    rom_sha256_final(&s, h);
    hex(h, hx);
    CHECK(!strcmp(hx, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    rom_sha256_init(&s);
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    for (const char *p = two; *p; p++) /* byte by byte: the buffering */
        rom_sha256_update(&s, p, 1);
    rom_sha256_final(&s, h);
    hex(h, hx);
    CHECK(!strcmp(hx, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));

    /* The data folder of this run: a scratch folder. */
    char base[1024];
    snprintf(base, sizeof base, "%srom-setup-test/", SDL_GetBasePath());
    SDL_setenv_unsafe("CHEXA_DATA", base, 1);
    rom_remove_tree(rom_game_dir()); /* refused (not yet made) or a leftover */
    SDL_CreateDirectory(base);
    char iso_path[1100], dest[1100];
    snprintf(iso_path, sizeof iso_path, "%stest.iso", base);
    portable_data_path("game.new/", dest, sizeof dest);
    rom_remove_tree(dest);

    /* A good image, with the encrypted EBOOT the disc has. */
    unsigned char enc[300];
    memset(enc, 0x55, sizeof enc);
    memcpy(enc, "~PSP", 4);
    CHECK(make_iso(iso_path, "NPUH10188", 1, enc, sizeof enc));
    RomResult r;
    RomIso *iso = rom_iso_open(iso_path, &r, msg, sizeof msg);
    CHECK(iso && r == ROM_OK);
    if (iso) {
        uint32_t lba, size;
        bool dir;
        CHECK(rom_iso_stat(iso, "psp_game/usrdir/COMMON.DAT", &lba, &size, &dir) && size == 3000 && !dir);
        CHECK(rom_iso_stat(iso, "PSP_GAME/USRDIR/sound", NULL, NULL, &dir) && dir);
        CHECK(!rom_iso_stat(iso, "PSP_GAME/nothing", NULL, NULL, NULL));
        CHECK(!rom_iso_stat(iso, "PSP_GAME/PARAM.SFO/x", NULL, NULL, NULL));
        size_t n;
        char *sfo = rom_iso_load(iso, "PSP_GAME/PARAM.SFO", 4096, &n);
        char id[32] = "", title[64] = "";
        CHECK(sfo && rom_sfo_string(sfo, n, "DISC_ID", id, sizeof id) && !strcmp(id, "NPUH10188"));
        CHECK(sfo && rom_sfo_string(sfo, n, "TITLE", title, sizeof title) && !strcmp(title, "Carnage Heart EXA"));
        CHECK(sfo && !rom_sfo_string(sfo, n, "REGION", id, sizeof id));
        SDL_free(sfo);
        CHECK(rom_check_iso(iso, msg, sizeof msg) == ROM_OK);
        CHECK(rom_extract(iso, dest, NULL, NULL, msg, sizeof msg) == ROM_OK);
        if (g_verbose)
            printf("extract: %s\n", msg);
        CHECK(rom_dir_has_disc(dest));
        char p[1200];
        snprintf(p, sizeof p, "%sPSP_GAME/USRDIR/common.dat", dest);
        char *c = read_all(p, &n);
        CHECK(c && n == 3000 && (unsigned char)c[2999] == (unsigned char)(2999 * 7));
        SDL_free(c);
        snprintf(p, sizeof p, "%sPSP_GAME/USRDIR/sound/bgm01.at3", dest);
        c = read_all(p, &n);
        CHECK(c && n == 5 && !memcmp(c, "music", 5));
        SDL_free(c);
        snprintf(p, sizeof p, "%sPSP_GAME/PARAM.SFO", dest);
        CHECK(SDL_GetPathInfo(p, NULL));
        snprintf(p, sizeof p, "%sPSP_GAME/SYSDIR", dest); /* left out */
        CHECK(!SDL_GetPathInfo(p, NULL));
        /* The disc's EBOOT is encrypted: not installed. */
        CHECK(!rom_install_iso_eboot(iso, dest));
        CHECK(!rom_dir_has_eboot(dest));
        rom_iso_close(iso);
    }

    /* EBOOT checks. */
    CHECK(rom_check_eboot_data(enc, sizeof enc, msg, sizeof msg) == ROM_ERR_ENCRYPTED);
    CHECK(rom_check_eboot_data("hello", 5, msg, sizeof msg) == ROM_ERR_NOT_ELF);
    CHECK(rom_check_eboot_data("\x7f" "ELF\1\1\1", 7, msg, sizeof msg) == ROM_ERR_WRONG_EBOOT);
    if (g_verbose)
        printf("wrong EBOOT: %s\n", msg);
    char ebp[1100];
    snprintf(ebp, sizeof ebp, "%snot-eboot.bin", base);
    SDL_SaveFile(ebp, "\x7f" "ELF\1\1\1", 7);
    CHECK(rom_install_eboot(ebp, dest, msg, sizeof msg) == ROM_ERR_WRONG_EBOOT && !rom_dir_has_eboot(dest));
    CHECK(rom_install_eboot("/no/such/file", dest, msg, sizeof msg) == ROM_ERR_OPEN);

    /* Another game. */
    CHECK(make_iso(iso_path, "ULUS10000", 1, enc, sizeof enc));
    iso = rom_iso_open(iso_path, &r, msg, sizeof msg);
    CHECK(iso && rom_check_iso(iso, msg, sizeof msg) == ROM_ERR_WRONG_GAME);
    if (g_verbose)
        printf("wrong game: %s\n", msg);
    rom_iso_close(iso);
    /* Missing voice.dat. */
    CHECK(make_iso(iso_path, "NPUH10188", 0, enc, sizeof enc));
    iso = rom_iso_open(iso_path, &r, msg, sizeof msg);
    CHECK(iso && rom_check_iso(iso, msg, sizeof msg) == ROM_ERR_MISSING_FILES);
    rom_iso_close(iso);
    /* Not an ISO, a CSO, a missing file. */
    SDL_SaveFile(iso_path, "CISO\0\0\0\0", 8);
    CHECK(!rom_iso_open(iso_path, &r, msg, sizeof msg) && r == ROM_ERR_NOT_ISO);
    SDL_SaveFile(iso_path, "just text", 9);
    CHECK(!rom_iso_open(iso_path, &r, msg, sizeof msg) && r == ROM_ERR_NOT_ISO);
    CHECK(!rom_iso_open("/no/such.iso", &r, msg, sizeof msg) && r == ROM_ERR_OPEN);

    /* The F1 menu's marker, and rom_remove_tree's guard. */
    rom_setup_clear_redo();
    CHECK(!rom_setup_redo_requested());
    CHECK(rom_setup_request_redo() && rom_setup_redo_requested());
    rom_setup_clear_redo();
    CHECK(!rom_setup_redo_requested());
    CHECK(!rom_remove_tree("/tmp"));
    CHECK(!rom_remove_tree(portable_data_dir()));
    CHECK(rom_remove_tree(dest));
    CHECK(!SDL_GetPathInfo(dest, NULL));

    /* Headless run with nothing to go on: fails without a window, leaves no game folder. */
    RomSetupArgs a = {iso_path, NULL, true, false, true};
    CHECK(!rom_setup_run(&a));
    CHECK(!rom_dir_has_disc(rom_game_dir()));
    rom_remove_tree(dest);

    printf("rom setup: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail ? 1 : 0;
}
