/* A debug model viewer (--gmo FILE, or --oke ID for an assembled OKE body): draws
 * one model turning in front of a camera instead of the title, to check the model
 * reader and the 3D renderer. */
#ifndef GAME_MODELVIEW_H
#define GAME_MODELVIEW_H

#include <stdbool.h>
#include <stdint.h>

extern const char *g_modelview_path;     /* model to show, or NULL */
extern const char *g_modelview_textures; /* optional: a model whose images it uses */
extern float g_modelview_angle;          /* starting turn, degrees */
extern int g_modelview_oke;              /* OKE body id to show instead, or -1 */
extern int g_modelview_oke_paint;        /* its paint file 0-3 (port test aid) */
extern int g_modelview_oke_wear;         /* -1, or the body whose pattern 4 it wears */
extern int g_modelview_pose;             /* its pose */
extern int g_modelview_map;              /* terrain to show (--map N), or -1 */
extern bool g_modelview_land_seed_set;   /* --land-seed HEX: the generator's seed for --map */
extern uint32_t g_modelview_land_seed;

void modelview_start(void);
void modelview_update(float dt);

#endif
