/* The debug menu's OKE EDIT (0x08bb44c0): the GLOBAL menu, LOAD, COLOR, EQUIPMENT,
 * EXT, WRITE, ASSEMBLY, MOTION, the view and camera, END. See debug_okeedit.c and docs/mod-features/debug-menu.md. */
#ifndef GAME_DEBUG_OKEEDIT_H
#define GAME_DEBUG_OKEEDIT_H

#include <stdbool.h>
#include <stdint.h>

#include "debug_sound.h" /* DebugPad */
#include "oke_script.h"   /* OkeSkel */

void okeedit_open(void);
/* One frame, with the stick after the menus' dead zone; false once it has ended. */
bool okeedit_step(float dt, const DebugPad *pad, uint8_t stick_lx, uint8_t stick_ly);
void okeedit_draw(void (*print)(int x, int y, const char *s));
void okeedit_close(void);
/* WRITE's folder in place of the data folder (NULL or "" for the data folder): for the
 * test. */
void okeedit_set_write_dir(const char *dir);

/* For the test: open?, the object's mode (+0x14; -1 closed), the GLOBAL cursor, LOAD's
 * cursor and pattern, the OKE loaded (-1 none) and its pattern, the camera mode and its
 * values, the question box (and its cursor: 0 Yes, 1 No), the loaded colours. */
bool okeedit_is_open(void);
int okeedit_mode(void);
int okeedit_cursor(void);
int okeedit_load_cursor(int *pattern);
int okeedit_body(int *pattern);
bool okeedit_camera_mode(float target[3], float rot[3], float *dst);
bool okeedit_asking(int *cursor);
uint32_t okeedit_colors(uint32_t *accent, int *specular, int weapons[5]);
/* COLOR / EQUIPMENT / EXT: the child's cursor, COLOR's and EQUIPMENT's working values,
 * and EXT's values (weight, A, B, C; gravity kind 0-2; altitude; form 0-4). */
int okeedit_child_cursor(void);
void okeedit_child_values(int color[7], int weapons[5]);
void okeedit_ext(int ext[4], int *gravity, int *altitude, int *form);
/* ASSEMBLY: its mode (+0x14), menu cursor and bone (returned); the bones drawn broken
 * (bit a bone); the OKE data it edits (NULL closed); the bones drawn now. */
int okeedit_assembly(int *mode, int *cursor);
uint32_t okeedit_broken(void);
int okeedit_box(void); /* BBOX's index */
int okeedit_list(int *tiptoe, int *attack); /* WEAPON's chosen line; TIPTOE's, ATTACK's */
const struct OkeData *okeedit_data(void);
int okeedit_drawn_bones(void);
/* MOTION: its mode (returned), menu item, chosen pose and script (from 0), the command
 * list's place and length; the work pose; a command of the list; MARK's size; the
 * skeleton drawn. */
int okeedit_motion(int *item, int *pose, int *script, int *cmd, int *count);
const struct OkeDataPose *okeedit_work(void);
const int16_t *okeedit_command(int i);
const float *okeedit_mark(void);
void okeedit_skel(OkeSkel *k);
/* S PLAY: the motion; where the OKE is drawn (x, y, z, heading: 180 faces +z), the speed
 * (0-6), the loop count, the mode (0 PHYSICS, 1 MOTION). */
const OkeMotion *okeedit_play(float place[4], int *speed, int *loop, int *mode);
/* A TIPTOE place's trail: its points, the planted ones among them, the newest's place;
 * whether an ATTACK segment's swept area shows. */
int okeedit_trail(int foot, int *planted, float last[3]);
bool okeedit_swing(int attack);
/* MOTION_TEST: whether it plays, its row and five script numbers, and the camera's target */
bool okeedit_mtest(int *row, int no[5], float target[3]);
/* The vertical blanks a frame it wants: 2 in S PLAY, otherwise 1. */
int okeedit_interval(void);
/* The last file WRITE wrote ("" none yet). */
const char *okeedit_written(void);

#endif
