/* Checks Snapshot's camera controls (CDesignMngr mode 8, FUN_088bf2f8, oke_view.c):
 *   - the card's settings (+0x1EA0: turn, zoom, move as floats, background word) round
 *     trip, and a new card's background is 1;
 *   - L zooms in and R out by 0.2 a frame, kept in -5 .. 50;
 *   - the d-pad moves 0.1 a frame along the view's right / up, each axis kept in -5 .. 5,
 *     and up + right carries the first call's y into the second (as the game does);
 *   - the stick turns at 0.0003 rad a frame; triangle steps the grey 0-7; square resets;
 *   - the snapshot frame puts the eye `distance + zoom` from the look-at and moves both.
 * Needs no game files (the camera table reads fall back without the EBOOT).
 *
 *   chexa-snapshot-cam-test [-v] */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "oke_view.h"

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

static bool near(float a, float b)
{
    return fabsf(a - b) < 1e-4f;
}

static float len3(const float v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            verbose = 1;

    OkeSnapCam c;
    oke_snapcam_reset(&c);
    CHECK(c.back == 1 && c.zoom == 0.0f && c.pitch == 0.0f && c.move[1] == 0.0f, "reset: all 0, background 1");

    /* the card's words */
    static OkeDataBase card;
    c.pitch = 0.5f;
    c.yaw = -1.25f;
    c.zoom = 3.0f;
    c.move[0] = 1.0f;
    c.move[1] = -2.0f;
    c.move[2] = 0.5f;
    c.back = 6;
    oke_snapcam_to_card(&c, &card);
    float w;
    memcpy(&w, &card.color_block[2], 4);
    CHECK(w == 3.0f && card.color_block[6] == 6, "zoom at +0x1EA8 as a float, background word at +0x1EB8");
    OkeSnapCam back;
    oke_snapcam_from_card(&card, &back);
    CHECK(!memcmp(&back, &c, sizeof c), "the card's settings read back the same");

    /* zoom */
    oke_snapcam_reset(&c);
    oke_snapcam_input(&c, 0x80, 0x80, 0x100);
    CHECK(near(c.zoom, -0.2f), "L: zoom %.2f (-0.2)", (double)c.zoom);
    for (int i = 0; i < 100; i++)
        oke_snapcam_input(&c, 0x80, 0x80, 0x100);
    CHECK(c.zoom == -5.0f, "L held: zoom stops at %.2f (-5)", (double)c.zoom);
    for (int i = 0; i < 400; i++)
        oke_snapcam_input(&c, 0x80, 0x80, 0x200);
    CHECK(c.zoom == 50.0f, "R held: zoom stops at %.2f (50)", (double)c.zoom);

    /* moves along the view's axes */
    oke_snapcam_reset(&c);
    float right[3], up[3];
    oke_snapcam_move_axes(&c, 1.0f, 0.0f, right);
    oke_snapcam_move_axes(&c, 0.0f, 1.0f, up);
    CHECK(near(len3(right), 1.0f) && near(len3(up), 1.0f) &&
              near(right[0] * up[0] + right[1] * up[1] + right[2] * up[2], 0.0f) && near(right[1], 0.0f) && up[1] > 0.0f,
          "right (%.3f %.3f %.3f) and up (%.3f %.3f %.3f) are unit, square, level and upward", (double)right[0],
          (double)right[1], (double)right[2], (double)up[0], (double)up[1], (double)up[2]);
    OkeViewFrame v;
    float bone[3] = {0, 5, 0};
    oke_snapcam_frame(0, bone, &c, &v);
    float fwd[3] = {v.at[0] - v.eye[0], v.at[1] - v.eye[1], v.at[2] - v.eye[2]};
    CHECK(near(right[0] * fwd[0] + right[1] * fwd[1] + right[2] * fwd[2], 0.0f) &&
              near(up[0] * fwd[0] + up[1] * fwd[1] + up[2] * fwd[2], 0.0f),
          "both move axes are square to the view");
    /* right on screen: forward x up (right-handed, y up) */
    float scr[3] = {fwd[1] * 0 - fwd[2] * 1, fwd[2] * 0 - fwd[0] * 0, fwd[0] * 1 - fwd[1] * 0};
    CHECK(right[0] * scr[0] + right[1] * scr[1] + right[2] * scr[2] > 0.0f, "camera x is the screen's right");

    oke_snapcam_input(&c, 0x80, 0x80, 0x20); /* right */
    CHECK(near(c.move[0], 0.1f * right[0]) && near(c.move[2], 0.1f * right[2]), "right: moves 0.1 along camera x");
    oke_snapcam_reset(&c);
    oke_snapcam_input(&c, 0x80, 0x80, 0x10 | 0x20); /* up + right */
    CHECK(near(c.move[1], 0.2f * up[1]), "up + right: y moved twice (%.4f, 2 x %.4f), as FUN_088bf2f8 does",
          (double)c.move[1], (double)(0.1f * up[1]));
    oke_snapcam_reset(&c);
    for (int i = 0; i < 200; i++)
        oke_snapcam_input(&c, 0x80, 0x80, 0x10);
    CHECK(c.move[1] == 5.0f, "up held: move y stops at %.2f (5)", (double)c.move[1]);

    /* the stick */
    oke_snapcam_reset(&c);
    oke_snapcam_input(&c, 0xFF, 0x80, 0);
    CHECK(near(c.yaw, 127 * 0.0003f), "stick right one frame: turn %.4f (127 x 0.0003)", (double)c.yaw);

    /* background */
    c.back = 7;
    oke_snapcam_next_back(&c);
    CHECK(c.back == 0, "triangle after grey 7: %d (0)", c.back);
    CHECK(oke_snapcam_back_color(8) == 0xFF3F3F3Fu, "a grey past 7 draws 0xFF3F3F3F");

    /* the frame: zoom on the distance, move on both ends */
    oke_snapcam_reset(&c);
    OkeViewFrame a, b;
    oke_snapcam_frame(0, bone, &c, &a);
    c.zoom = 4.0f;
    c.move[0] = 2.0f;
    oke_snapcam_frame(0, bone, &c, &b);
    float da[3] = {a.eye[0] - a.at[0], a.eye[1] - a.at[1], a.eye[2] - a.at[2]};
    float db[3] = {b.eye[0] - b.at[0], b.eye[1] - b.at[1], b.eye[2] - b.at[2]};
    CHECK(near(len3(db) - len3(da), 4.0f), "zoom 4: the eye %.2f further (4)", (double)(len3(db) - len3(da)));
    CHECK(near(b.at[0] - a.at[0], 2.0f) && near(b.eye[0] - a.eye[0] - (db[0] - da[0]), 2.0f),
          "move x 2 shifts the look-at and the eye");
    CHECK(b.x == 0x14 && b.y == -0x14 && b.w == 0x1E0 && b.h == 0x110, "drawn through mode 1's view");

    printf(failures ? "snapshot camera: %d FAILED\n" : "snapshot camera: all passed\n", failures);
    return failures ? 1 : 0;
}
