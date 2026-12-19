/* Checks OKE Configuration's model viewer against the user's EBOOT and disc:
 *   - the paint colours (COkeObject::UpdatePaintColor FUN_08a6c3f0, from the card's
 *     hardware +0x248 / +0x24C through FUN_08859da8): the Agrios' paint textures have
 *     a mask frame; after the story's card 2 colours are applied every marked entry
 *     is the loaded entry's brightness times the colour, unmarked ones are untouched;
 *   - the title band: OKE Configuration's colour is MTW_BG_COLOR_OKE_D (2), bf_ttl2.
 *
 *   chexa-oke-view-test [--disc DIR] [--elf FILE] [-v]
 *
 * Exits 77 (CTest "skipped") when the game files or the EBOOT aren't there. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "fileio.h"
#include "gmo.h"
#include "ge.h"
#include "gu.h"
#include "gamedata.h"
#include "heap.h"
#include "oke_view.h"
#include "okemodel.h"
#include "psp_shim.h"
#include "ui.h"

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

static float luma(uint32_t c)
{
    return (float)(c & 0xFF) * 0.299f + (float)(c >> 8 & 0xFF) * 0.587f + (float)(c >> 16 & 0xFF) * 0.114f;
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

    /* The story's card 2: an Agrios (body 31), paint 0, main 0xFF464646, accent
     * 0xFF646464 (preset/lecture/oke_l00_2.bin hardware +0x248 / +0x24C). */
    const uint32_t k_main = 0xFF464646u, k_accent = 0xFF646464u;
    OkeModel *m = okemodel_load(31, 0);
    CHECK(m != NULL, "the Agrios (body 31) loads with paint 0");
    if (m) {
        uint32_t n_main = 0, n_accent = 0;
        int tex = okemodel_paint_entries(m, &n_main, &n_accent);
        CHECK(tex > 0 && n_main > 0, "paint 0 has %d textures; their masks mark %u main entries, %u accent entries",
              tex, n_main, n_accent);
        /* As loaded, the marked entries: their mean colour (the placeholder the
         * port used to draw). */
        double sum[3] = {0, 0, 0};
        int count = 0;
        for (int t = 0; t < tex; t++)
            for (int e = 0; e < 256; e++) {
                uint32_t k = okemodel_paint_mask(m, t, e) & 0xFFFFFF, c = okemodel_paint_entry(m, t, e, true);
                if (k == 0xFF || k == 0xFF0000) {
                    sum[0] += c & 0xFF;
                    sum[1] += c >> 8 & 0xFF;
                    sum[2] += c >> 16 & 0xFF;
                    count++;
                }
            }
        if (count && verbose)
            printf("      marked entries as loaded: mean R %.0f G %.0f B %.0f\n", sum[0] / count, sum[1] / count,
                   sum[2] / count);
        CHECK(okemodel_paint_color(k_main) == 0xFFA7A7A7u && okemodel_paint_color(k_accent) == 0xFFE3E3E3u,
              "FUN_08859da8: 0x%08X -> 0x%08X, 0x%08X -> 0x%08X", k_main, okemodel_paint_color(k_main), k_accent,
              okemodel_paint_color(k_accent));

        okemodel_set_paint_colors(m, k_main, k_accent);
        float top = 1.0f;
        for (int t = 0; t < tex; t++)
            for (int e = 0; e < 256; e++) {
                uint32_t k = okemodel_paint_mask(m, t, e);
                if ((k & 0xFF) == 0xFF || (k & 0xFF0000) == 0xFF0000)
                    top = fmaxf(top, luma(okemodel_paint_entry(m, t, e, true)));
            }
        int bad = 0, grey = 0, marked = 0, kept = 0, unmarked = 0;
        for (int t = 0; t < tex; t++)
            for (int e = 0; e < 256; e++) {
                uint32_t k = okemodel_paint_mask(m, t, e) & 0xFFFFFF;
                uint32_t src = okemodel_paint_entry(m, t, e, true), now = okemodel_paint_entry(m, t, e, false);
                if (k == 0xFF || k == 0xFF0000) {
                    uint32_t col = okemodel_paint_color(k == 0xFF ? k_main : k_accent);
                    float f = luma(src) * 1.5f * 255.0f / top;
                    float want = fminf(255.0f, f * (float)(col & 0xFF) / 255.0f);
                    marked++;
                    bad += fabsf((float)(now & 0xFF) - floorf(want)) > 1.0f || (now >> 24) != 0xFF;
                    grey += (now & 0xFF) == (now >> 8 & 0xFF) && (now & 0xFF) == (now >> 16 & 0xFF);
                } else if (src) { /* entries past a 16-colour palette read as 0 */
                    unmarked++;
                    kept += now == src;
                }
            }
        CHECK(marked > 0 && bad == 0 && grey == marked,
              "card 2's colours: %d marked entries rebuilt (%d off the formula), %d of them grey", marked, bad, grey);
        CHECK(kept == unmarked, "%d of %d unmarked entries untouched", kept, unmarked);

        /* The polish (hardware +0x250, FUN_08859da8): the tables at 0x08bd6d10 /
         * 0x08bd6d24 give every painted material power 50 and a specular of black,
         * 0x40, 0x80, 0xC0 grey or white. */
        static const uint32_t k_polish[5] = {0xFF000000u, 0xFF404040u, 0xFF808080u, 0xFFC0C0C0u, 0xFFFFFFFFu};
        int polish_bad = 0, n_polish = 0;
        for (int p = 4; p >= 0; p--) {
            uint32_t spec = 0;
            okemodel_set_polish(m, p);
            n_polish = okemodel_polish_materials(m, &spec);
            polish_bad += spec != k_polish[p];
        }
        CHECK(n_polish > 0 && polish_bad == 0, "polish 0-4: %d painted materials take the table's specular (%d wrong)",
              n_polish, polish_bad);

        /* The emblem slots: the table at 0x08c2b65e gives the Agrios materials 0, 1
         * and 2, which must be the ones drawn with EMBLEM01. Card 2 (+0x254 = 1)
         * shows slot 0 only; its emblem is all index 0, palette entry 0 alpha 0, so
         * nothing shows on the chest. */
        int hidden = 0, n_emblem = okemodel_emblem_materials(m, &hidden);
        CHECK(n_emblem == 3 && hidden == 0, "%d materials drawn with EMBLEM01, %d hidden before a card", n_emblem,
              hidden);
        static const uint8_t blank[512];
        static const uint32_t pal2[16] = {0x001C1C1Cu};
        okemodel_set_emblem(m, blank, pal2, 1);
        okemodel_emblem_materials(m, &hidden);
        CHECK(hidden == 2, "card 2's slots (+0x254 = 1): %d of the 3 emblem materials hidden", hidden);
        okemodel_set_emblem(m, blank, pal2, 7);
        okemodel_emblem_materials(m, &hidden);
        CHECK(hidden == 0, "slots 7: %d hidden", hidden);
        /* The snapshot camera's look-at (FUN_088fde78 mode 3): a bone's place in pose 0.
         * A bone with no parent sits at the pose's root plus its pivot. */
        float at[3];
        CHECK(okemodel_bone_position(m, 0, 0, at) && isfinite(at[1]) && at[1] > 0.0f && at[1] < 20.0f,
              "the Agrios' bone 0 in pose 0 at (%.2f, %.2f, %.2f)", at[0], at[1], at[2]);
        CHECK(!okemodel_bone_position(m, 0, 99, at), "no bone 99");
        okemodel_free(m);
    }

    /* Body 35 (gs) is in the same table with eight emblem materials: slot 0 is
     * material 0, slot 1 materials 1-3, slot 2 materials 4-7. Read from the wrong
     * address the table matched no body, so slot i was only the i-th material and
     * materials 3-7 never showed. */
    m = okemodel_load(35, 0);
    CHECK(m != NULL, "body 35 (gs) loads with paint 0");
    if (m) {
        static const uint8_t blank[512];
        static const uint32_t pal[16] = {0};
        int hidden = 0, n_emblem = okemodel_emblem_materials(m, &hidden);
        CHECK(n_emblem == 8, "body 35: %d materials drawn with EMBLEM01 (8)", n_emblem);
        okemodel_set_emblem(m, blank, pal, 7);
        okemodel_emblem_materials(m, &hidden);
        CHECK(hidden == 0, "body 35 slots 7: %d of 8 hidden (0)", hidden);
        okemodel_set_emblem(m, blank, pal, 2);
        okemodel_emblem_materials(m, &hidden);
        CHECK(hidden == 5, "body 35 slot 1 only: %d of 8 hidden (5: materials 1-3 show)", hidden);
        okemodel_set_emblem(m, blank, pal, 4);
        okemodel_emblem_materials(m, &hidden);
        CHECK(hidden == 4, "body 35 slot 2 only: %d of 8 hidden (4: materials 4-7 show)", hidden);
        okemodel_free(m);
    }

    /* Bodies 5, 23 and 24: their files give the emblem materials colour 0x00FFFFFF,
     * alpha 0. The game sets a shown slot's colour to 0xFFFFFFFF (FUN_08a6b464 ->
     * FUN_08b091e8), or the emblem never shows. */
    static const int clear_bodies[3] = {5, 23, 24};
    for (int k = 0; k < 3; k++) {
        m = okemodel_load(clear_bodies[k], 0);
        CHECK(m != NULL, "body %d loads with paint 0", clear_bodies[k]);
        if (!m)
            continue;
        static const uint8_t blank[512];
        static const uint32_t pal[16] = {0};
        int clear_before = okemodel_emblem_clear(m), hidden = 0;
        okemodel_set_emblem(m, blank, pal, 7);
        int n = okemodel_emblem_materials(m, &hidden), clear_after = okemodel_emblem_clear(m);
        CHECK(n == 3 && clear_before == 3 && clear_after == 0 && hidden == 0,
              "body %d: %d emblem materials, %d clear (alpha 0) as loaded, %d clear with slots 7 (0)",
              clear_bodies[k], n, clear_before, clear_after);
        okemodel_free(m);
    }

    /* The stick's turn (FUN_088fd20c mode 1): full right for one second (60 frames,
     * x 0xFF) turns 60 x 127 x 0.0006 = 4.572 rad round, wrapped to -1.711; full down
     * for 60 frames stops at pi/2 on the up-and-down angle, full up at -1.0208; the
     * framing adds -0.25 and clamps again. */
    OkeViewTurn t = {0, 0};
    for (int f = 0; f < 60; f++)
        oke_view_turn(&t, 0xFF, 0x80);
    CHECK(fabsf(t.yaw - (4.572f - 2.0f * 3.1415927f)) < 1e-3f && t.pitch == 0.0f,
          "stick right 60 frames: round %.3f rad (4.572 wrapped), up-down %.3f", t.yaw, t.pitch);
    for (int f = 0; f < 60; f++)
        oke_view_turn(&t, 0x80, 0xFF);
    CHECK(fabsf(t.pitch - 1.5707964f) < 1e-5f, "stick down 60 frames: up-down %.4f (pi/2)", t.pitch);
    for (int f = 0; f < 120; f++)
        oke_view_turn(&t, 0x80, 0x00);
    CHECK(fabsf(t.pitch + 1.0207964f) < 1e-5f, "stick up 120 frames: up-down %.4f (-1.0208)", t.pitch);
    OkeViewTurn none = {0, 0}, centred = {0, 0};
    for (int f = 0; f < 600; f++)
        oke_view_turn(&centred, 0x80, 0x80);
    CHECK(centred.pitch == 0.0f && centred.yaw == 0.0f, "stick centred: no turn");
    OkeViewFrame a, b;
    oke_view_frame(31, 10.0f, &none, &a);
    oke_view_frame(31, 10.0f, &t, &b);
    float pa = asinf((a.eye[1] - a.at[1]) / a.distance), pb = asinf((b.eye[1] - b.at[1]) / b.distance);
    CHECK(fabsf(pa - 0.25f) < 1e-3f && fabsf(pb - 1.0207964f) < 1e-3f && a.x == 20 && a.w == 480,
          "framing: eye %.3f rad off level unturned, %.3f at the clamp; view x %d w %d (mode 1)", pa, pb, a.x, a.w);

    /* the emblem editor's close-up turn (FUN_088ca56c): set from the stick, at most
     * 0.25 rad, nothing when centred, the same every frame (not added up) */
    float ey, ep;
    oke_view_emblem_turn_from(0xFF, 0x80, &ey, &ep);
    CHECK(fabsf(ey - 0.2475f) < 1e-5f && ep == 0.0f, "emblem turn, stick right: %.4f rad (99 x 0.25 / 100)", ey);
    oke_view_emblem_turn_from(0x00, 0x00, &ey, &ep);
    CHECK(fabsf(ey + 0.25f) < 1e-5f && fabsf(ep + 0.25f) < 1e-5f, "emblem turn, stick up-left: %.4f / %.4f", ey, ep);
    oke_view_emblem_turn_from(0x80, 0x81, &ey, &ep);
    CHECK(ey == 0.0f && ep == 0.0f, "emblem turn: centre and one step off are both 0 (C division)");

    /* the port's mouse drag on the main view: the stick's directions, 0.01 rad a pixel,
     * up and down kept in the stick's limits, round wrapped at +-pi */
    OkeViewTurn mt = {0, 0};
    oke_view_mouse_turn(&mt, 30, -20);
    CHECK(fabsf(mt.yaw - 0.30f) < 1e-5f && fabsf(mt.pitch + 0.20f) < 1e-5f, "mouse turn: right 30 / up 20 px = %.3f / %.3f rad",
          mt.yaw, mt.pitch);
    oke_view_mouse_turn(&mt, 0, 1000);
    CHECK(fabsf(mt.pitch - 1.5707964f) < 1e-5f, "mouse turn: a long drag down stops at the stick's limit (%.4f)", mt.pitch);
    oke_view_mouse_turn(&mt, 400, 0);
    CHECK(mt.yaw >= -3.1415927f && mt.yaw <= 3.1415927f, "mouse turn: round stays in +-pi (%.4f)", mt.yaw);

    CHECK(MTW_COLOR_OKE_DESIGN == 2 && MTW_COLOR_LECTURE == 1,
          "OKE Configuration's title colour is 2 (bf_ttl2), the lessons' 1 (bf_ttl1)");

    printf("%s\n", failures ? "FAILED" : "OK");
    /* Weapons on the mounts (FUN_0885a8bc): every body, every slot with a WEAPON2
     * bone, every weapon type the body's table (0x08bd2fe0) gives a shape for: the
     * shape's part ("part-WA01".."part-WE10", table 0x08c8a038) is in the model and,
     * once the weapon is put on, the mount bone draws it. An empty slot (0x3C) leaves
     * the mount alone. */
    {
        int shapes = 0, missing = 0, wrong = 0, kept_bad = 0, bodies = 0;
        for (int body = 0; body <= OKE_ID_MAX; body++) {
            OkeModel *o = okemodel_load(body, 0);
            if (!o)
                continue;
            bodies++;
            for (int slot = 0; slot < OKEMODEL_WEAPON_SLOTS; slot++) {
                int bone = okemodel_weapon_bone(o, slot);
                if (bone < 0)
                    continue;
                for (int w = 0; w < 0x3C; w++) {
                    int row, col;
                    if (!okemodel_weapon_shape(body, slot, w, &row, &col))
                        continue;
                    shapes++;
                    int part = okemodel_weapon_part(o, row, col);
                    int ws[OKEMODEL_WEAPON_SLOTS] = {0x3C, 0x3C, 0x3C, 0x3C, 0x3C};
                    ws[slot] = w;
                    int had = okemodel_bone_part(o, bone);
                    okemodel_set_weapons(o, ws);
                    if (part < 0) {
                        /* the model has no such part: FUN_08a6af0c does nothing */
                        missing++;
                        wrong += okemodel_bone_part(o, bone) != had;
                        continue;
                    }
                    wrong += okemodel_bone_part(o, bone) != part;
                    int before = okemodel_bone_part(o, bone);
                    int none[OKEMODEL_WEAPON_SLOTS] = {0x3C, 0x3C, 0x3C, 0x3C, 0x3C};
                    okemodel_set_weapons(o, none);
                    kept_bad += okemodel_bone_part(o, bone) != before;
                }
            }
            if (verbose) {
                printf("      body %2d %-4s mounts", body, okemodel_type_name(body));
                for (int slot = 0; slot < OKEMODEL_WEAPON_SLOTS; slot++)
                    printf(" %d", okemodel_weapon_bone(o, slot));
                printf("\n");
            }
            okemodel_free(o);
        }
        /* Only the type-33 body (nh) is given shapes its model lacks (WC/WD/WE on
         * slots 2-4): 16 of them, left as they are. */
        CHECK(bodies == OKE_ID_MAX + 1 && shapes > 2000 && missing == 16 && wrong == 0 && kept_bad == 0,
              "weapon mounts: %d bodies, %d weapon shapes (%d the model lacks, kept), %d not drawn, %d changed by "
              "an empty slot",
              bodies, shapes, missing, wrong, kept_bad);
    }

    /* A battle OKE's mounts (FUN_0885b938 then FUN_0885b794): only the card's weapons
     * go on, never the body file's !EQUIPMENT defaults. With every slot empty each
     * mount keeps its PARTS2 part. Body 16 (tri) is the one body whose defaults differ
     * from its PARTS2 parts (part-WA02/WB05/WC02 against the defaults' WA01/WB01/WC01),
     * so its empty mounts must not show the defaults; a card weapon still goes on. */
    {
        OkeModel *o = okemodel_load(16, 0);
        int none[OKEMODEL_WEAPON_SLOTS] = {0x3C, 0x3C, 0x3C, 0x3C, 0x3C};
        char defs[3][24] = {{0}}, owns[3][24] = {{0}};
        int put_ok = 0, put_n = 0;
        if (o) {
            for (int slot = 0; slot < 3; slot++)
                SDL_strlcpy(defs[slot], okemodel_part_name(o, okemodel_bone_part(o, okemodel_weapon_bone(o, slot))),
                            sizeof defs[slot]);
            okemodel_set_battle_weapons(o, none);
            for (int slot = 0; slot < 3; slot++)
                SDL_strlcpy(owns[slot], okemodel_part_name(o, okemodel_bone_part(o, okemodel_weapon_bone(o, slot))),
                            sizeof owns[slot]);
            for (int slot = 0; slot < 3; slot++)
                for (int w = 0; w < 0x3C; w++) {
                    int row, col;
                    if (!okemodel_weapon_shape(16, slot, w, &row, &col) || okemodel_weapon_part(o, row, col) < 0)
                        continue;
                    int ws[OKEMODEL_WEAPON_SLOTS] = {0x3C, 0x3C, 0x3C, 0x3C, 0x3C};
                    ws[slot] = w;
                    okemodel_set_battle_weapons(o, ws);
                    put_n++;
                    put_ok += okemodel_bone_part(o, okemodel_weapon_bone(o, slot)) == okemodel_weapon_part(o, row, col);
                    /* the other two mounts stay on their PARTS2 parts */
                    for (int k = 0; k < 3; k++)
                        if (k != slot && SDL_strcasecmp(okemodel_part_name(o, okemodel_bone_part(
                                                            o, okemodel_weapon_bone(o, k))), owns[k]))
                            put_ok--;
                }
            okemodel_free(o);
        }
        const char *const *def = (const char *const[]){defs[0], defs[1], defs[2]};
        const char *const *own = (const char *const[]){owns[0], owns[1], owns[2]};
        CHECK(o && !SDL_strcasecmp(def[0], "part-WA01") && !SDL_strcasecmp(def[1], "part-WB01") &&
                  !SDL_strcasecmp(def[2], "part-WC01") && !SDL_strcasecmp(own[0], "part-WA02") &&
                  !SDL_strcasecmp(own[1], "part-WB05") && !SDL_strcasecmp(own[2], "part-WC02") && put_n > 0 &&
                  put_ok == put_n,
              "battle mounts (body 16): defaults %s %s %s, empty slots show %s %s %s, %d/%d card weapons put on", def[0],
              def[1], def[2], own[0], own[1], own[2], put_ok, put_n);
    }

    /* Drawing every body (pose 0, and a motion's skeleton) never runs past the model
     * matrix stack. CRender gives libgum 8 model matrices (render.c); drawing a bone
     * chain one push per level ran out on deep chains (Moonlight's turret > arm >
     * hand > gun, Norlander, Blockhead, Nidhogg's tail): the push did nothing and the
     * pop after it dropped a parent's place, so Moonlight's right arm, gun and Weapon 3
     * launcher sat 0.64 low, inside the dome. */
    {
        static _Alignas(64) uint32_t list[0x40000];
        static ScePspFMatrix4 stack[16];
        static float q[OKE_MAX_BONES][4];
        for (int i = 0; i < OKE_MAX_BONES; i++)
            q[i][3] = 1.0f;
        float root[3] = {0, 0, 0};
        sceGuInit();
        sceGumSetMatrixStack(stack, 4, 4, 8, 0);
        sceGumMatrixMode(GU_MODEL);
        sceGumLoadIdentity();
        sceGumPushMatrix(); /* the screen's own push and the viewer's */
        sceGumPushMatrix();
        int misses = gum_push_misses(), drawn = 0;
        for (int body = 0; body <= OKE_ID_MAX; body++) {
            OkeModel *o = okemodel_load(body, 0);
            if (!o)
                continue;
            sceGuStart(GU_DIRECT, list, sizeof list);
            sceGuDrawBuffer(GU_PSM_8888, 0, 512);
            sceGuOffset(2048 - 240, 2048 - 136);
            sceGuViewport(2048, 2048, 480, 272);
            okemodel_draw(o, 0);
            okemodel_draw_skel(o, root, (const float (*)[4])q, OKE_MAX_BONES, 0);
            sceGuFinish();
            sceGuSync(0, 0);
            drawn++;
            okemodel_free(o);
        }
        sceGumPopMatrix();
        sceGumPopMatrix();
        CHECK(drawn == OKE_ID_MAX + 1 && gum_push_misses() == misses,
              "model drawing keeps to the 8-matrix stack: %d bodies, %d pushes with the stack full", drawn,
              gum_push_misses() - misses);
    }

    /* Back faces are culled (CRender FUN_08b20770 turns GU_CULL_FACE on, front faces
     * counter-clockwise): the Agrios' two one-sided plates on top of its torso (the
     * part-dh meshes drawn with paint texture dh06) show from the front, and from
     * behind only a thin edge, as in PPSSPP. Only those materials are drawn, lighting
     * off, the camera 16 units in front and then behind. Before the fix (culling off)
     * this gave 330 pixels from the front and 369 from behind; with it, 330 and 28. */
    {
        static _Alignas(64) uint32_t list[0x40000];
        static ScePspFMatrix4 stack[16];
        OkeModel *o = okemodel_load(31, 0);
        Gmo *parts = okemodel_parts_gmo(o), *paint = okemodel_paint_gmo(o);
        int image = paint ? gmo_find_picture(paint, "dh06") : -1, kept = 0;
        for (int mi = 0; parts && mi < gmo_material_count(parts); mi++) {
            bool keep = image >= 0 && gmo_material_file(parts, mi) == image;
            gmo_set_material_hidden(parts, mi, !keep);
            kept += keep;
        }
        int lit[2] = {0, 0};
        for (int side = 0; side < 2 && kept > 0; side++) {
            sceGuInit();
            sceGumSetMatrixStack(stack, 4, 4, 8, 0);
            sceGuStart(GU_DIRECT, list, sizeof list);
            sceGuDrawBuffer(GU_PSM_8888, 0, 512);
            sceGuOffset(2048 - 240, 2048 - 136);
            sceGuViewport(2048, 2048, 480, 272);
            sceGuDisable(GU_DEPTH_TEST);
            sceGuDisable(GU_LIGHTING);
            sceGuDisable(GU_BLEND);
            sceGuDisable(GU_ALPHA_TEST);
            sceGuDisable(GU_CULL_FACE); /* as the port's screens leave it */
            sceGuTexFunc(0, 1);
            sceGuClearColor(0xFF000000);
            sceGuClear(GU_COLOR_BUFFER_BIT | GU_FAST_CLEAR_BIT);
            sceGumMatrixMode(GU_PROJECTION);
            sceGumLoadIdentity();
            sceGumPerspective(40.0f, 480.0f / 272.0f, 0.5f, 100.0f);
            sceGumMatrixMode(GU_VIEW);
            sceGumLoadIdentity();
            ScePspFVector3 eye = {0.0f, 9.0f, side == 0 ? 16.0f : -16.0f}, at = {0.0f, 5.0f, 0.0f}, up = {0, 1, 0};
            sceGumLookAt(&eye, &at, &up);
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            okemodel_draw(o, 0);
            sceGuFinish();
            sceGuSync(0, 0);
            const uint32_t *v = (const uint32_t *)psp_ge_vram();
            for (int y = 0; y < 272; y++)
                for (int x = 0; x < 480; x++)
                    lit[side] += v[y * 512 + x] != 0xFF000000u;
        }
        CHECK(kept > 0 && lit[0] > 100 && lit[1] * 5 < lit[0],
              "Agrios dh06 plates (%d material(s)): %d pixels from the front, %d from behind (under a fifth: back "
              "faces culled)",
              kept, lit[0], lit[1]);
        okemodel_free(o);
    }

    return failures ? 1 : 0;
}
