/* The part window on OKE Configuration's parts lists: CEquipmentViewerWnd
 * (CHardDesignMngr +0x1350, create FUN_088de520, SetMode FUN_088de8e0, draw
 * FUN_088deac8). The part under the cursor turns in a 0x80 x 0x80 window at the top
 * right; for bodies, the body under the cursor (a design viewer in mode 4).
 * The frame (parts 0xD4-0xD8) is drawn by oke_menu.c, the model here. */
#ifndef GAME_PART_VIEW_H
#define GAME_PART_VIEW_H

#include "okedb.h"

#define PART_VIEW_X (0x1E0 - 0x80) /* FUN_088de520's caller: 0x1E0 - FUN_088de5ec() */
#define PART_VIEW_Y 0x23
#define PART_VIEW_SIZE 0x80
#define PART_VIEW_MODELS 0x60 /* the names at 0x08c7d3c0 */

/* SetMode's kinds (FUN_088de8e0's second argument). */
enum {
    PART_VIEW_NONE = 0,
    PART_VIEW_BODY = 1,
    PART_VIEW_CPU = 2,
    PART_VIEW_ARMOR = 3,
    PART_VIEW_ADD_ARMOR = 4,
    PART_VIEW_WEAPON = 5,
    PART_VIEW_OPTION = 6,
};

/* FUN_088dea48: the model index of part `id` of `kind`, or -1 for none. */
int part_view_index(int kind, int id);
/* The model's file name ("parts/hard/gmo/....gmo") from your EBOOT, or NULL. */
const char *part_view_file(int index);

/* SetMode: show part `id` of the hardware menu item `item` (HwItem), with `card` for
 * the additional armour's second model (the card's armour). */
void part_view_set(int item, int id, const OkeDataBase *card);
/* The spin, once a frame (dt in seconds). */
void part_view_update(float dt);
/* The model inside the window at (x, y) (the window's corner); `card` gives a body
 * its colours and emblem. */
void part_view_draw(int x, int y, const OkeDataBase *card);
void part_view_release(void);

/* For tests: the part's turn round y (radians), the body's yaw, and the loaded
 * model's part count (0 without one). */
float part_view_angle(void);
float part_view_body_yaw(void);

/* The body close-up's camera for `body` at `yaw` (FUN_088fde78 mode 2 then
 * FUN_088fd7f0 mode 4): the eye swings round the origin by the pitch -0.4 and the yaw;
 * the look-at stays at the hit boxes' middle plus the body's lift. */
void part_view_body_camera(int body, float yaw, float eye[3], float look[3]);
int part_view_loaded_parts(void);

#endif
