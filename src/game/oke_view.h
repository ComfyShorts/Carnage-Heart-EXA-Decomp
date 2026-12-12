/* The OKE model beside OKE Configuration's menus: the design viewer (DAT_08c7a860,
 * draw FUN_088fb530) that CDesignMngr opens in mode 1 (FUN_088bcfb4 -> FUN_088fad64)
 * and frames with its default view (FUN_088fde78 mode 2, from FUN_088fb12c):
 *
 *  - look-at point: the body's place, at the middle of its bounding box's height
 *    (+0xb164: (min y + max y) / 2)
 *  - distance: the body's word of 0x08c7ebb0 (23.6 for most bodies; 22, 27, 26.1,
 *    37.6 and 25.6 for bodies 10, 12, 13, 14 and 32; FUN_0883d63c)
 *  - angles: -0.25 rad (looking down) and 0.45 rad round the body (+0x18b00)
 *  - the view: in mode 1, x 0x14, y -0x14, 0x1E0 x 0x110 (FUN_088fb530; mode 2's
 *    0x5a / 0x186 at +0x18a78 is for the other modes); CCamera's default 30-degree
 *    field (0x3f05f92d, FUN_08b08708), the aspect of the view (FUN_08b08804), near 1
 *    and far 1000
 *  - the analog stick turns the view (FUN_088fd20c mode 1, oke_view_turn)
 *
 * The game also has close-up presets per body (0x08c7d770, 4 x 5 floats a body:
 * look-at x, y, distance, two angles; the fourth is the whole body at 23.6) that its
 * part screens ease to; the emblem editor uses the first three (oke_view_close_up). */
#ifndef GAME_OKE_VIEW_H
#define GAME_OKE_VIEW_H

#include <stdbool.h>

#include "okedb.h"

typedef struct OkeViewFrame {
    float at[3], eye[3];
    float fovy_deg, aspect;
    int x, y, w, h; /* the view on screen */
    float distance;
} OkeViewFrame;

/* The stick's turn added to the two angles (+0x18bf4 up and down, +0x18bf8 round). */
typedef struct OkeViewTurn {
    float pitch, yaw;
} OkeViewTurn;

/* One frame of the stick (0x80 centred) on the turn. */
void oke_view_turn(OkeViewTurn *t, int lx, int ly);

/* The game's framing for body type `body` standing `height` tall (feet at 0), turned
 * by `turn` (NULL: not turned). */
void oke_view_frame(int body, float height, const OkeViewTurn *turn, OkeViewFrame *out);

/* Reads the stick and turns the view, once a frame while the model is shown; also the
 * port's mouse drag on the area oke_view_mouse_area registered (not in the game,
 * docs/mod-features/mouse-oke-view.md). */
void oke_view_input(void);
/* One mouse drag step (pixels moved since the last frame) on a turn: the stick's
 * directions, VIEW_MOUSE_TURN rad a pixel, kept in the stick's limits. */
void oke_view_mouse_turn(OkeViewTurn *t, int dx, int dy);
/* The port's mouse, from draw code: the screen rectangle where a left drag turns the
 * view, registered under what's drawn later (menus keep their clicks). Until
 * oke_view_mouse_area_end, oke_view_mouse_cover marks windows drawn over the model, so
 * a press on a window doesn't turn it. */
void oke_view_mouse_area(int x, int y, int w, int h);
void oke_view_mouse_cover(int x, int y, int w, int h);
void oke_view_mouse_area_end(void);
void oke_view_reset_turn(void);
/* The emblem editor's close-up turn (FUN_088ca56c, from the shared controls
 * FUN_088c82d8): not added up like oke_view_input's, but set from where the stick is
 * now, (stick - 0x80) x 100 / 128 (whole numbers) x 0.25 / 100 rad, so at most about
 * 0.25 rad (14 degrees) each way, and back to the preset when the stick is let go. */
void oke_view_emblem_turn(void);
/* The same from a stick position the caller made (the port's mouse drag). */
void oke_view_emblem_turn_stick(int lx, int ly);
/* The same from given stick values (for the test). */
void oke_view_emblem_turn_from(int lx, int ly, float *yaw, float *pitch);

/* Draws card's OKE in the view (the model is loaded on first use and kept while the
 * body and paint stay the same). */
void oke_view_draw(const OkeDataBase *card);
void oke_view_release(void);
/* The viewer's model of card's OKE (DAT_08c7a860's), loaded as oke_view_draw does; NULL
 * when there is none. Software Setup's direction view draws it (soft_angle.c). */
struct OkeModel *oke_view_model(const OkeDataBase *card);

/* The close-up presets (0x08c7d770, FUN_088fde78 with +0x18ac8 set): preset 0-3 of the
 * card's body; the emblem editor uses 0-2 for its three places (+0x88). `snap` jumps
 * there (mode 0), otherwise the view eases there over 1/6 s (mode 1). */
void oke_view_close_up(const OkeDataBase *card, int preset, bool snap);
/* Draws the card's OKE from the close-up in the view (x, y, w, h), clipped to it. */
void oke_view_draw_close_up(const OkeDataBase *card, int x, int y, int w, int h);
/* The card snapshot's view (FUN_08a77758): close-up preset 3 with the card's own turn,
 * drawn into the box only. False when the card has nothing to draw. */
bool oke_view_draw_snapshot(const OkeDataBase *card, int x, int y, int w, int h);
/* Frees the snapshot's model, once the frame that drew it has run. */
void oke_view_snapshot_release(void);

/* ---- Snapshot (CDesignMngr mode 8, FUN_088be640 / FUN_088bf2f8) ----
 *
 * The card's own framing of its picture, COkeDataBase +0x1EA0 (getters FUN_08a772b4 ..
 * FUN_08a77314): the turn added to the snapshot camera's angles (+0x18bf4 up and down,
 * +0x18bf8 round), the zoom added to its distance (+0x18c08), the camera's move
 * (+0x18bfc / +0x18c00 / +0x18c04, added to the eye and the look-at) and the
 * background grey (0-7, FUN_08a7740c; 1 on a new card, FUN_08a77378). */
typedef struct OkeSnapCam {
    float pitch, yaw, zoom;
    float move[3];
    int back;
} OkeSnapCam;

void oke_snapcam_from_card(const OkeDataBase *card, OkeSnapCam *c);
void oke_snapcam_to_card(const OkeSnapCam *c, OkeDataBase *card);
/* Square (FUN_088fb0dc and +0x7010 = 1): everything 0, the background 1. */
void oke_snapcam_reset(OkeSnapCam *c);
/* Triangle (FUN_08a773f4): the next grey, 7 wraps to 0. */
void oke_snapcam_next_back(OkeSnapCam *c);
/* The background grey's colour (0x08c8aa00, FUN_08a7740c; 0xFF3F3F3F out of range). */
uint32_t oke_snapcam_back_color(int back);
/* One frame of Snapshot's controls: the stick (0x80 centred) turns at the snapshot
 * camera's speed, 0.0003 rad a frame (FUN_088fde78 mode 3 sets +0x1ab60); `held` is
 * the held buttons: the d-pad moves 0.1 along the view's right / up (FUN_088bd2a4),
 * L / R zoom 0.2 in / out; zoom kept in -5 .. 50, each move axis in -5 .. 5. */
void oke_snapcam_input(OkeSnapCam *c, int lx, int ly, uint32_t held);
/* The port's mouse in Snapshot: pixels dragged with the left button (turn) and the
 * right (move), and wheel notches (up zooms in). */
void oke_snapcam_mouse(OkeSnapCam *c, int turn_dx, int turn_dy, int move_dx, int move_dy, int wheel);
/* The world-space step of a camera-space (dx, dy) move for the given turn. */
void oke_snapcam_move_axes(const OkeSnapCam *c, float dx, float dy, float out[3]);
/* The snapshot camera for body type `body` whose bone (SNAP_TABLE's) stands at
 * `bone_at`, framed by `c`. */
void oke_snapcam_frame(int body, const float bone_at[3], const OkeSnapCam *c, OkeViewFrame *out);
/* Snapshot's screen: the card's OKE from the snapshot camera, over the whole view. */
void oke_view_draw_snapshot_live(const OkeDataBase *card, const OkeSnapCam *c);

#endif
