/* Edit Replay Camera (the Replay Menu's Replay Camera, CBattleSceneMngr +0x268 mode 5):
 * CReplayCameraEditWnd (ctor FUN_08a4b378, Create FUN_08a4c244, open FUN_08a4b71c,
 * update FUN_08a4c59c / FUN_08a4cc64, draw FUN_08a4cdfc) with its timeline
 * (CReplayCameraTimeLine), the filmed OKE's name panel, the frame's settings
 * (CReplayCameraEditCamera) and the preview (CReplayCameraFieldView). */
#ifndef GAME_REPLAY_CAMERA_EDIT_H
#define GAME_REPLAY_CAMERA_EDIT_H

#include <stdbool.h>

#include "replay.h"

/* Opens the editor on `r`'s camera frames; `length` is the battle's whole seconds. */
void replay_camera_edit_open(Replay *r, int length);
bool replay_camera_edit_running(void);
/* Returns false once the editor has closed (cross, then its fade). */
bool replay_camera_edit_update(float dt);
void replay_camera_edit_draw(void);

/* DAT_08cd1c58: the frames changed since the replay was saved or loaded
 * (FUN_08a4c228 sets it, FUN_08a4c238 clears it). */
bool replay_camera_edit_dirty(void);
void replay_camera_edit_set_dirty(bool dirty);

/* The help text of a frame setting's value (the table at 0x08c23950) and its
 * label / value names, for other screens. */
const char *replay_camera_setting_label(uint32_t word, int setting);
const char *replay_camera_setting_value(uint32_t word, int setting);

/* CReplayCameraEditString (the table at 0x481648): 0x5F asks about unsaved frames. */
const char *replay_camera_edit_string(int id);

#endif
