/* Checks the TIM2 pictures inside models (gmo.c tim2_picture) against the files on the
 * user's disc: a colour table's alpha runs to 0x80 = solid there, and the runtime makes
 * it a * 255 / 128, at most 255 (FUN_08b5a658). The colours stay as they are.
 *
 *   chexa-gmo-tim2-test [--disc DIR] [-v]
 *
 * Exits 77 (CTest "skipped") when the disc isn't there. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gmo.h"
#include "heap.h"
#include "picture.h"
#include "psp_shim.h"

/* scenery, a rubble piece and a menu model that have TIM2 pictures */
static const char *const k_model[] = {
    "land/map08/map08_build02.gmo",   "land/map09/map09_piece_s.gmo",   "land/map19/map19_nature00.gmo",
    "land/map19/map19_nature01.gmo", "land/map19/map19_nature02.gmo", "parts/soft/gmo/circle_dir.gmo",
};

static uint32_t rd32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* The next image in the file, a TIM2 or a GIM */
static const uint8_t *next_image(const uint8_t *p, const uint8_t *end)
{
    for (; p + 64 <= end; p++)
        if (!memcmp(p, "TIM2", 4) || !memcmp(p, "MIG.00.1PSP", 11))
            return p;
    return NULL;
}

int main(int argc, char **argv)
{
    const char *disc = getenv("CHEXA_DISC");
    bool verbose = false;
    int fails = 0;
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc)
            disc = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = true;
    }
    if (!psp_io_mount_disc(disc)) {
        printf("skip  no disc at %s\n", disc);
        return 77;
    }
    static uint8_t heap_mem[8 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx")) {
        printf("skip  no pack index\n");
        return 77;
    }
    for (size_t m = 0; m < SDL_arraysize(k_model); m++) {
        int32_t size = fileio_file_size(k_model[m]);
        uint8_t *d = size > 0 ? SDL_malloc((size_t)size) : NULL;
        Gmo *g = gmo_load(k_model[m]);
        int images = 0, pictures = 0, wrong = 0, solid = 0;
        if (d && g && fileio_read_file(k_model[m], d, size) == size) {
            const uint8_t *t = d, *end = d + size;
            while ((t = next_image(t, end))) {
                Picture *pic = gmo_picture(g, images++);
                if (*t != 'T') {
                    t += 16;
                    continue;
                }
                const uint8_t *h = t + 16; /* total, CLUT, image bytes, header bytes, colours */
                int head = h[12] | h[13] << 8, colours = h[14] | h[15] << 8, n = 0;
                const uint8_t *clut = h + head + rd32(h + 8);
                const uint32_t *pal = picture_palette_entries(pic, 0, &n);
                if (!pal || n != colours || clut + 4 * colours > end)
                    wrong++;
                else
                    for (int i = 0; i < n; i++) {
                        uint32_t was = rd32(clut + 4 * i), a = SDL_min((was >> 24) * 255 / 128, 255u);
                        wrong += pal[i] != ((was & 0xFFFFFFu) | a << 24);
                        solid += was >> 24 == 0x80 && pal[i] >> 24 == 0xFF;
                    }
                pictures++;
                t += 16;
            }
        }
        bool ok = pictures > 0 && images == gmo_picture_count(g) && wrong == 0;
        if (!ok || verbose)
            printf("%s %s: %d pictures, %d wrong, %d colours of alpha 0x80 are solid\n", ok ? "ok   " : "FAIL ", k_model[m],
                   pictures, wrong, solid);
        fails += !ok;
        gmo_free(g);
        SDL_free(d);
    }
    return fails ? 1 : 0;
}
