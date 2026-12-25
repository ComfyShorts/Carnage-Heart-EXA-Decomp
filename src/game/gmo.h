/* GMO models (Sony's PSP model format, "OMG.00.1PSP"), as the game uses them for
 * OKE bodies (battle/TYPE/part.gmo), their paint schemes (paint<n>.gmo, textures
 * only), map scenery (land/mapNN/ models) and effects.
 *
 * The game draws them through Sony's GMO runtime, statically linked. This is a
 * hand-written reader for the parts the battle needs: bones with their matrices,
 * parts made of meshes, vertex arrays in raw GE vertex formats, materials and the
 * embedded GIM textures, and the first motion's linear curves (the effects'
 * animations). Format notes are in docs/battle.md. */
#ifndef GAME_GMO_H
#define GAME_GMO_H

#include <stdbool.h>
#include <stdint.h>

#include "picture.h"

typedef struct Gmo Gmo;

/* Loads a model through ReadFile (file sets, then loose pack files). */
Gmo *gmo_load(const char *path);
/* Only model block `model` (0 = the first) of a file that holds several (common/
 * simple.gmo's five shapes, FUN_08b09d54's index); NULL when there is no such block. */
Gmo *gmo_load_model(const char *path, int model);
void gmo_free(Gmo *g);

/* Uses another model's embedded textures for this one's materials (the OKE body
 * parts carry materials but their textures are in the paint files). */
void gmo_use_textures_from(Gmo *g, const Gmo *textures);

int gmo_part_count(const Gmo *g);
/* The first image whose name (its 0x8012 chunk) is `name` up to an extension, -1
 * none (CGmo's texture by name, FUN_08b09bc8). */
int gmo_find_picture(const Gmo *g, const char *name);
/* The materials, the image each uses (-1 none), and hiding one from drawing (the
 * game sets its colour to 0, FUN_08b091e8). */
int gmo_material_count(const Gmo *g);
int gmo_material_file(const Gmo *g, int material);
void gmo_set_material_hidden(Gmo *g, int material, bool hidden);
bool gmo_material_hidden(const Gmo *g, int material);
/* A material's colour (ABGR; FUN_08b091e8 sets layer 0x85's, else 0x82's). */
void gmo_set_material_color(Gmo *g, int material, uint32_t abgr);
/* A material's specular colour (ABGR) and power: drawn only while GU_LIGHTING is on
 * (the polish on OKE paint, COkeObject +0x5c0 / +0x5c4). */
void gmo_set_material_specular(Gmo *g, int material, uint32_t abgr, float power);
uint32_t gmo_material_specular(const Gmo *g, int material);
/* The whole model's colour, multiplied into each material's (CGmo +0x40,
 * FUN_08b61f98); white by default. */
void gmo_set_tint(Gmo *g, uint32_t abgr);
uint32_t gmo_tint(const Gmo *g); /* 0xFFFFFFFF when none */
uint32_t gmo_material_color(const Gmo *g, int material);
/* The model's embedded image files (its 0x0A chunks), in file order. */
int gmo_picture_count(const Gmo *g);
Picture *gmo_picture(const Gmo *g, int i);
const char *gmo_part_name(const Gmo *g, int part);
int gmo_find_part(const Gmo *g, const char *name);

/* Bounding box of the whole model, model units: min xyz then max xyz. */
void gmo_bounds(const Gmo *g, float out[6]);
/* The UV scale a material's picture is drawn with (FUN_08b58d64): width and height
 * over the power-of-two size the GE binds it as; 1 for power-of-two pictures. */
void gmo_texture_scale(const Picture *pic, float *su, float *sv);
/* For tests: how many parts bone `bone` draws (its 0x804E records). */
int gmo_bone_draws(const Gmo *g, int bone);

/* Draws the whole model through its bone hierarchy, or (models without bones) every
 * part, with the current libgum model matrix as the root. */
void gmo_draw(const Gmo *g);

/* A scenery model as CStageObject draws it in `state` (0 intact, 1 broken): with
 * more than one part, FUN_08aac624 at load shows part 0 only (bones that draw no
 * part 0 are hidden; when no bone draws part 0, every bone draws it) and the broken
 * state makes every bone draw part 1 (FUN_08aac784). One part: the whole model. */
void gmo_draw_scenery(const Gmo *g, int state);

/* Draws one part with the current model matrix. */
void gmo_draw_part(const Gmo *g, int part);

/* The model's first motion (the battle effects, effect/ef_*.gmo): whether it has one,
 * its length in seconds and whether it repeats; gmo_set_motion_time poses the bones
 * and sets the materials' colours for that time since the start (wrapped when it
 * repeats, held at the end when not). */
bool gmo_has_motion(const Gmo *g);
float gmo_motion_length(const Gmo *g);
bool gmo_motion_loops(const Gmo *g);
void gmo_set_motion_time(Gmo *g, float seconds);
/* A bone's translate, rotate (x y z angles, or a quaternion) and scale as the file or
 * the last gmo_set_motion_time left them; false without such a bone. */
bool gmo_bone_trs(const Gmo *g, int bone, float t[3], float r[4], float s[3]);

/* Port (the paint pattern bake): while a capture function is set, drawing hands
 * each triangle to it (model-space corners after the current model matrix, their
 * texture coordinates, the material's picture index) instead of drawing it. */
typedef void (*GmoCaptureFn)(void *user, int picture, const float pos[3][3], const float uv[3][2]);
void gmo_set_capture(GmoCaptureFn fn, void *user);

#endif
