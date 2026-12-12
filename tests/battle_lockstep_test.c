/* Checks that a battle is deterministic, the ground Network Play's lockstep stands on
 * (docs/network-play.md, PR 2):
 *   chexa-battle-lockstep-test [--disc DIR] [--elf FILE] [--seconds N]
 * A 3-on-3 battle of Battle Arena OKEs plus a manual OKE fed a scripted pad runs with the
 * fixed step (1/30 s) three times: twice in this process and once in a child process
 * (this program run again with --child FILE). battle_state_hash must match after every
 * step. Needs the disc (CHEXA_DISC) and the EBOOT; exits 77 without them. */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "battle_hash.h"
#include "battle_sim.h"
#include "gamedata.h"
#include "packfile.h"
#include "psp_shim.h"

#define STEP (1.0f / 30.0f) /* battle_fixed_step's length */

static Pack g_pack;
static uint32_t g_pad_salt; /* 0: the script; else a different pad */
static int g_shots;

static bool load(const char *path, OkeDataBase *out)
{
    const PackEntry *e = pack_find(&g_pack, path);
    return e && pack_read(&g_pack, e, out, sizeof *out) == (long)sizeof *out;
}

/* The scripted pad: a new button set every 15 steps from a fixed sequence. */
static void pad_at(int step, uint32_t *buttons, uint8_t *lx, uint8_t *ly)
{
    static const uint32_t k_buttons[] = {PSP_CTRL_UP, PSP_CTRL_UP | PSP_CTRL_CIRCLE, PSP_CTRL_LEFT, 0,
                                         PSP_CTRL_RIGHT | PSP_CTRL_SQUARE, PSP_CTRL_DOWN, PSP_CTRL_CROSS,
                                         PSP_CTRL_TRIANGLE | PSP_CTRL_UP, PSP_CTRL_LTRIGGER, PSP_CTRL_RTRIGGER};
    uint32_t k = ((uint32_t)(step / 15) + g_pad_salt) * 2654435761u;
    *buttons = k_buttons[(k >> 16) % (sizeof k_buttons / sizeof k_buttons[0])];
    *lx = (uint8_t)(k >> 8);
    *ly = (uint8_t)(k >> 20);
}

/* One battle; the hash after each step in out[], the step count returned. */
static int run(uint64_t *out, int max_steps)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    static const char *const k_recs[6] = {"preset/lecture/oke_l00_2.bin", "preset/arena/oke_b03_1.bin",
                                          "preset/arena/oke_b05_1.bin",   "preset/arena/oke_b10_1.bin",
                                          "preset/arena/oke_b12_1.bin",   "preset/arena/oke_b20_1.bin"};
    for (int i = 0; i < 6; i++) {
        if (!load(k_recs[i], &b.oke[i].rec))
            return -1;
        b.oke[i].side = i / 3;
        b.oke[i].member = i % 3;
        b.oke[i].spot = -1;
    }
    b.count = 6;
    b.map_size = 360.0f;
    b.time_limit = (float)max_steps * STEP + 10.0f;
    battle_sim_start(&b, 12345);
    int n = 0;
    while (n < max_steps && b.result < 0) {
        pad_at(n, &b.pad_buttons, &b.pad_lx, &b.pad_ly);
        battle_sim_step(&b, STEP);
        out[n++] = battle_state_hash(&b);
    }
    g_shots = 0;
    for (int i = 0; i < 6; i++)
        g_shots += b.oke[i].shots_fired;
    return n;
}

static int compare(const char *what, const uint64_t *a, int na, const uint64_t *b, int nb)
{
    int n = na < nb ? na : nb;
    for (int i = 0; i < n; i++)
        if (a[i] != b[i]) {
            printf("FAIL  %s: first difference at step %d (%.2f s): %016llx vs %016llx\n", what, i + 1,
                   (double)(i + 1) * STEP, (unsigned long long)a[i], (unsigned long long)b[i]);
            return 1;
        }
    if (na != nb) {
        printf("FAIL  %s: %d steps vs %d\n", what, na, nb);
        return 1;
    }
    printf("ok    %s: %d steps match\n", what, n);
    return 0;
}

int main(int argc, char **argv)
{
    const char *disc = getenv("CHEXA_DISC"), *elf = "orig/EBOOT.elf", *child = NULL;
    int seconds = 120;
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc)
            disc = argv[++i];
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc)
            seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--child") && i + 1 < argc)
            child = argv[++i];
    }
    if (!psp_io_mount_disc(disc) || pack_open(&g_pack, "disc0:/PSP_GAME/USRDIR") < 0 || !gamedata_open(elf)) {
        printf("skip  no disc at %s or no EBOOT at %s\n", disc, elf);
        return 77;
    }
    int max = seconds * 30;
    uint64_t *a = calloc((size_t)max, sizeof *a), *b = calloc((size_t)max, sizeof *b), *c = calloc((size_t)max, sizeof *c);
    int na = run(a, max);
    if (na < 0) {
        printf("skip  the preset OKEs aren't in this pack\n");
        return 77;
    }
    if (child) { /* write the hashes for the parent */
        FILE *f = fopen(child, "wb");
        if (!f || fwrite(a, sizeof *a, (size_t)na, f) != (size_t)na)
            return 2;
        fclose(f);
        return 0;
    }
    int fails = 0;
    printf("      %d steps (%.1f s of battle), %d shots fired, last hash %016llx\n", na, (double)na * STEP, g_shots,
           (unsigned long long)a[na - 1]);
    fails += compare("the same battle twice in one process", a, na, b, run(b, max));

    /* the same battle in another process */
    char path[1024], cmd[4096];
    char *cwd = SDL_GetCurrentDirectory(); /* ends with a path separator */
    snprintf(path, sizeof path, "%slockstep-child.bin", cwd ? cwd : "");
    SDL_free(cwd);
#ifdef _WIN32
    /* system() runs "cmd /c LINE", and cmd drops the first and last quote of a LINE that
     * starts with one: the extra pair around the whole line keeps the inner quotes. */
    snprintf(cmd, sizeof cmd, "\"\"%s\" --disc \"%s\" --elf \"%s\" --seconds %d --child \"%s\"\"", argv[0], disc, elf,
             seconds, path);
#else
    snprintf(cmd, sizeof cmd, "\"%s\" --disc \"%s\" --elf \"%s\" --seconds %d --child \"%s\"", argv[0], disc, elf,
             seconds, path);
#endif
    int rc = system(cmd);
    FILE *f = fopen(path, "rb");
    int nc = f ? (int)fread(c, sizeof *c, (size_t)max, f) : 0;
    if (f)
        fclose(f);
    remove(path);
    if (rc != 0 || nc == 0) {
        printf("FAIL  the child process didn't run (%d)\n", rc);
        fails++;
    } else
        fails += compare("the same battle in a second process", a, na, c, nc);

    /* a different pad must change the battle: the hash sees the manual OKE */
    g_pad_salt = 7;
    int nd = run(b, max), same = 0;
    for (int i = 0; i < na && i < nd; i++)
        same += a[i] == b[i];
    bool differs = nd != na || same < na;
    printf("%s  a different pad gives a different battle (%d of %d steps alike)\n", differs ? "ok   " : "FAIL ", same,
           na < nd ? na : nd);
    fails += !differs;
    printf("%s\n", fails ? "FAILED" : "all passed");
    free(a);
    free(b);
    free(c);
    return fails ? 1 : 0;
}
