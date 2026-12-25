/* The debug menu's LAND > STAGE OBJECT EDIT (FUN_08af154c). See debug_stageobj.c and
 * docs/mod-features/debug-menu.md. */
#ifndef GAME_DEBUG_STAGEOBJ_H
#define GAME_DEBUG_STAGEOBJ_H

#include <stdbool.h>
#include <stdint.h>

#include "debug_sound.h" /* DebugPad */

/* One hit box as a .bbx file holds it (0x30 bytes there, the last 12 unused). */
typedef struct StageObjBox {
    float c[4], size[4]; /* centre and whole size in metres; the fourth is always 1 */
    float yaw;
} StageObjBox;

/* The tool's windows (its mode numbers in the game). */
enum {
    SOE_EDIT, SOE_SYSTEM, SOE_EDIT_MENU, SOE_ADD, SOE_FILE, SOE_CAMERA, SOE_STATE, SOE_SHOW, SOE_TYPE, SOE_STAGE,
    SOE_NATURE, SOE_BUILD, SOE_SAVE, SOE_LOAD, SOE_FINISH, SOE_MODES
};

void stageobj_open(void);
/* One frame; false once it has ended. */
bool stageobj_step(float dt, const DebugPad *pad, uint8_t stick_lx, uint8_t stick_ly);
void stageobj_draw(void);
void stageobj_close(void);
bool stageobj_is_open(void);

/* For the test: the save folder in place of the data folder (NULL for the data folder);
 * the window on top (SOE_*, -1 closed) and its cursor; the stage and model loaded (-1
 * none); the object's state (0 whole, 1 broken, 2 gone, -1 none) with its box count,
 * selected box and destroy type; box i of that state; whether part i is shown; the
 * camera's target, pitch, yaw and distance. */
void stageobj_set_write_dir(const char *dir);
int stageobj_mode(int *cursor);
int stageobj_loaded(int *model);
int stageobj_state(int *count, int *selected, int *type);
const StageObjBox *stageobj_box(int i);
bool stageobj_shown(int part);
void stageobj_camera(float target[3], float turn[2], float *distance);

#endif
