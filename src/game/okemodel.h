/* An OKE's body as the battle draws it (CBattleOkeSetupBody, FUN_0885a470): the
 * body type's parts model battle/TYPE/part.gmo, one of its paint files for the
 * textures, and the assembly description okeedit/TYPE.txt (COkeFile, the table at
 * 0x0041666C) that places the parts on a bone tree and holds the poses.
 *
 * Read from okeedit/TYPE.txt: the !BODY section's PARTS2 lines (parent bone, part,
 * pivot, rotation limits) and the !POSE sections (root translation plus one
 * rotation per bone), the !EQUIPMENT default weapons and the WEAPON2 mount bones.
 * Which part a weapon mount draws follows the weapons: okemodel_set_weapons. */
#ifndef GAME_OKEMODEL_H
#define GAME_OKEMODEL_H

#include <stdbool.h>
#include <stdint.h>

#include "gmo.h"

#include "gu.h"

#define OKE_ID_MAX 0x24
#define OKE_MAX_BONES 32 /* as OKE_BONES */
#define OKEMODEL_WEAPON_SLOTS 5
#define OKE_WEAPON_MOUNTS 6 /* WEAPON2 lines read (FUN_0885a470) */

typedef struct OkeModel OkeModel;

/* Loads body type id (hardware block +0x240) with paint scheme (0-3). As the battle
 * does (FUN_089f3064), the body's file set is opened around the reads: six bodies
 * (abi, agr, gaz, gs, kei, nh) have their battle/ models only in their sets. */
OkeModel *okemodel_load(int oke_id, int paint);

/* COkeFile::GetOkeFileSetName3 (FUN_089f2dec): the file set of body oke_id with
 * paint 0-3 ("<body>_<paint>"), or 4 for the one with every paint ("<body>"); NULL
 * out of range or without the EBOOT. */
const char *okemodel_set_name(int oke_id, int paint);
void okemodel_free(OkeModel *m);

int okemodel_pose_count(const OkeModel *m);

/* Draws the body in a pose with the current libgum model matrix as its ground
 * point (feet on y = 0, facing +z). */
void okemodel_draw(const OkeModel *m, int pose);

/* The same, drawing the bones set in `hidden` (bit per PARTS2 bone: parts that have
 * broken) as their "_b" twins, as the game does (FUN_088412b0 -> FUN_08a6a7ac); a
 * bone without a twin draws nothing. Bones attached below stay. */
void okemodel_draw_hiding(const OkeModel *m, int pose, uint32_t hidden);
/* The same with a blended skeleton: the root's offset and each bone's rotation as a
 * quaternion (x, y, z, w) in PARTS2 order, as oke_script.c's OkeSkel holds them. */
void okemodel_draw_skel(const OkeModel *m, const float root[3], const float (*q)[4], int n, uint32_t hidden);

/* A bone's place in a blended skeleton, multiplied onto the current GU_MODEL matrix
 * (which is left as it was); its part drawn alone at the current matrix (the "_b"
 * twin with `broken`, else the intact part; false when the bone has none). */
bool okemodel_skel_bone_matrix(const OkeModel *m, const float root[3], const float (*q)[4], int n, int bone,
                               ScePspFMatrix4 *out);
bool okemodel_draw_bone_part(const OkeModel *m, int bone, bool broken);
/* The whole model's colour (gmo_set_tint), ABGR; 0xFFFFFFFF = none. */
void okemodel_set_tint(OkeModel *m, uint32_t abgr);
int okemodel_bone_count(const OkeModel *m);

/* Where bone `bone` (PARTS2 order) sits in a pose, relative to the ground point
 * okemodel_draw draws from: the translation of its node's matrix. */
bool okemodel_bone_position(const OkeModel *m, int pose, int bone, float out[3]);

/* COkeObject::UpdatePaintColor (FUN_08a6c3f0) with a card's main and accent colours
 * (hardware +0x248 / +0x24C, CBattleOkeSetupBody FUN_08859da8): every paint palette
 * entry its mask frame marks is rebuilt from the loaded colour's brightness and the
 * colour. Does nothing when the colours are the ones already applied. */
void okemodel_set_paint_colors(OkeModel *m, uint32_t main_card, uint32_t accent_card);
/* The card's polish 0-4 (hardware +0x250, CBattleOkeSetupBody FUN_08859da8): the
 * specular colour (black, then greys up to white) and power of every material drawn
 * with a painted texture, as UpdatePaintColor's end gives them. Seen only when the
 * model is drawn lit (oke_view.c). Does nothing when that polish is applied already. */
void okemodel_set_polish(OkeModel *m, int polish);
/* For tests: how many materials take the polish, and the first one's specular. */
int okemodel_polish_materials(const OkeModel *m, uint32_t *specular);
/* FUN_08859da8's per-channel c x 2 + 0x1B. */
uint32_t okemodel_paint_color(uint32_t card_color);
/* For tests: the paint textures (returned), the main and accent entries,
 * one entry's colour now or as loaded, and its mask word. */
int okemodel_paint_entries(const OkeModel *m, uint32_t *main_n, uint32_t *accent_n);
uint32_t okemodel_paint_entry(const OkeModel *m, int texture, int entry, bool source);
uint32_t okemodel_paint_mask(const OkeModel *m, int texture, int entry);

/* The body type's directory name ("tri", "neg", ...), or "" */
const char *okemodel_type_name(int oke_id);

/* The card's emblem on the model (COkeObject, FUN_08a6b050): `pixels` the 32 x 32
 * index4 emblem (card hardware +0), `palette` its 16 colours (+0x200), `slots` the
 * shown emblem slots, bit i = slot i (+0x254). */
void okemodel_set_emblem(OkeModel *m, const uint8_t *pixels, const uint32_t *palette, uint32_t slots);
/* For tests: the materials drawn with the emblem image, and how many are hidden. */
int okemodel_emblem_materials(const OkeModel *m, int *hidden);
/* For tests: how many shown emblem materials have a colour alpha of 0 (drawn clear). */
int okemodel_emblem_clear(const OkeModel *m);

/* FUN_0885a8bc: puts each slot's weapon (hardware +0x258.., 0x3C = none) on its
 * mount: the body's table (0x08bd2fe0) picks a shape for the weapon's type and slot,
 * and the slot's WEAPON2 bone draws that part ("part-WA01".."part-WE10"). Empty slots
 * leave the mount as it was. okemodel_load puts the file's default weapons on. */
void okemodel_set_weapons(OkeModel *m, const int weapons[OKEMODEL_WEAPON_SLOTS]);
/* A battle OKE's mounts (CBattleOkeSetupBody, FUN_0885b938 then FUN_0885b794): the
 * card's weapons go on a model that never had the file's defaults, so an empty slot
 * shows the part its PARTS2 line gives the mount bone. */
void okemodel_set_battle_weapons(OkeModel *m, const int weapons[OKEMODEL_WEAPON_SLOTS]);
/* The table's mount row and shape column for a weapon in a slot of a body; false
 * when it has none. */
bool okemodel_weapon_shape(int body, int slot, int weapon, int *row, int *col);
/* For tests: the intact part named by the table at 0x08c8a038 for (row, col), -1
 * when the model has none; a bone's part; a slot's mount bone; a part's name. */
int okemodel_weapon_part(const OkeModel *m, int row, int col);
/* OKE EDIT's ASSEMBLY: the PARTS2 bones replaced (parent, intact part, offset), as
 * COkeObject's bones are edited in place (at most OKE_MAX_BONES). */
void okemodel_set_bones(OkeModel *m, int n, const int *parent, const int *part, const float (*pivot)[3]);
/* COkeObject::SetBoneColor (FUN_08a6a914; bone -1: every bone, FUN_08a6aa2c): the
 * bone's parts are drawn in that colour (0xFFFFFFFF: as they are). */
void okemodel_set_bone_color(OkeModel *m, int bone, uint32_t abgr);
/* All the model's parts (intact and broken). */
int okemodel_model_parts(const OkeModel *m);
int okemodel_bone_part(const OkeModel *m, int bone);
int okemodel_weapon_bone(const OkeModel *m, int slot);
const char *okemodel_part_name(const OkeModel *m, int part);

/* ---- port: for paint_patterns.c (another body's pattern on this one) ---- */
struct PaintSet;
/* The body's paint files (COkeFile's count, FUN_089f2d24); 0 for no such body. */
int okemodel_paint_count(int oke_id);
int okemodel_body(const OkeModel *m);
int okemodel_paint_no(const OkeModel *m);
Gmo *okemodel_paint_gmo(OkeModel *m);
/* For tests: the body model (part.gmo). */
Gmo *okemodel_parts_gmo(OkeModel *m);
int okemodel_paint_texture_count(const OkeModel *m);
/* Texture i's palettes: as drawn, the paint's source colours, the main / accent mask;
 * their entry count, 0 if the texture has none. */
int okemodel_paint_palette(const OkeModel *m, int texture, uint32_t **drawn, uint32_t **source, uint32_t **mask);
bool okemodel_paint_texture_painted(const OkeModel *m, int texture);
/* Hands each triangle of pose 0 (model space) to fn instead of drawing. */
void okemodel_capture(const OkeModel *m, GmoCaptureFn fn, void *user);
/* The paint colours go on again at the next okemodel_set_paint_colors. */
void okemodel_repaint(OkeModel *m);
int *okemodel_worn(OkeModel *m);
struct PaintSet **okemodel_own_paint(OkeModel *m);

#endif
