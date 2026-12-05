/* The replay's camera frames (CReplayCenter::SReplayCameraData) and the camera the
 * game makes for a battle when it ends (CReplayCameraDirector).
 *
 * A camera frame (SCameraRect, see replay.h) films one OKE for a few seconds with one
 * of five camera types and up to three settings. After every battle that isn't a
 * replay, the scene manager (FUN_0887b410 -> FUN_08a44a18 -> FUN_08a51010) builds a
 * whole set of frames from the per-second data: who fired, was hit or was destroyed
 * when. The Replay Camera editor (replay_camera_edit.c) changes them, and a replay
 * films with them. */
#ifndef GAME_REPLAY_CAMERA_H
#define GAME_REPLAY_CAMERA_H

#include <stdbool.h>
#include <stdint.h>

#include "replay.h"

/* The camera types (setting 0). */
enum { CAM_CIRCLE_OKE, CAM_FIXED_REAR, CAM_TRACK, CAM_CIRCLE_PAIR, CAM_CIRCLE_ALL, CAM_TYPES };

/* SReplayCameraData's operations (FUN_08a582b0 and on). `t` is a second, 0-300. */
uint32_t *replay_cam_at(Replay *r, int t);            /* the frame covering t, or NULL */
int replay_cam_start(const Replay *r, const uint32_t *rect); /* its second */
uint32_t *replay_cam_before(Replay *r, int t);        /* the last frame before the one at t */
uint32_t *replay_cam_after(Replay *r, int t);         /* the first frame after the one at t */
bool replay_cam_place(Replay *r, int t, uint32_t word); /* only where it fits (FUN_08a58448) */
void replay_cam_delete(Replay *r, int t);             /* the frame covering t (FUN_08a58518) */
/* Elongate (FUN_08a58910), move right (FUN_08a585a8) and left (FUN_08a58790): the
 * next / previous frame gives up a second or goes. Each returns the frame's new start. */
int replay_cam_extend(Replay *r, uint32_t *rect);
int replay_cam_move_right(Replay *r, uint32_t *rect);
int replay_cam_move_left(Replay *r, uint32_t *rect);
void replay_cam_shrink(uint32_t *rect);               /* FUN_08a58af0 */

/* Whether OKE i is alive in second t (FUN_08a5815c: its HP word isn't 0). */
bool replay_oke_alive(const Replay *r, int i, int t);

/* CReplayCameraDirector (FUN_08a51010): replaces the frames with the game's own. */
void replay_camera_auto(Replay *r);

/* The game's random numbers here (FUN_08b0474c); the port seeds its own. */
uint32_t replay_cam_rand(void);

#endif
