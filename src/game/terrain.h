/* The battle field's ground: the game's procedural terrain (CStageGenerator,
 * FUN_08aa610c, and the LANDGEN passes it calls) built from a map's parameter file
 * land/param/mapNN_a.mpp, then drawn as a textured height grid.
 *
 * Real: the parameter blocks, the random source (MT19937 seeded from the file, as
 * FUN_08b52254 / FUN_08b469c0), the BSD qsort the game shuffles with, and the passes
 * midpoint displacement, Voronoi + merge, global smoothing, hydraulic erosion and
 * aliasing (terracing) and the stretch copy, and for maps whose block 0 byte 0x1F
 * is 0 the tile painter (FUN_08aa69d0) with the blended tile passes. Not yet:
 * CLandGridMngr's exact height scale and the other maps' painter (see
 * docs/battle.md, "Ground tiles"). */
#ifndef GAME_TERRAIN_H
#define GAME_TERRAIN_H

#include <stdbool.h>
#include <stdint.h>

typedef struct Terrain Terrain;

Terrain *terrain_load(int map);
/* The same with the generator's seed in place of the parameter file's (block 0's
 * first word), as CPresetStage::CreateLand (FUN_08a35844) sets it per battle; NULL
 * keeps the file's. */
Terrain *terrain_load_seeded(int map, const uint32_t *seed);
/* The land of a parameter block (the bytes of a land/param file) held in memory, with
 * map `map`'s pictures: the debug menu's STAGE GENERATE. NULL for a block without the
 * file's magic or without a field. */
#define TERRAIN_PARAMS 0x140
Terrain *terrain_load_params(int map, const uint8_t p[TERRAIN_PARAMS]);
/* Takes the ambient, lights and fog again from a parameter block; the land stays. */
void terrain_relight(Terrain *t, const uint8_t p[TERRAIN_PARAMS]);
/* The land/mapNN folder whose models and floor pictures map `map` uses: maps 12
 * and 13 borrow 02's and 09's, 17 and 23 borrow 16's; the rest use their own. */
int terrain_files_map(int map);
void terrain_free(Terrain *t);
/* The stage's gravity for map `map` (117.6, 19.6 or 294), or `fallback`. */
float terrain_gravity(int map, float fallback);
/* The stage's gravity kind (0-2, CStageSetup row word 0, FUN_08ab146c), or -1. */
int terrain_gravity_kind(int map);
/* The stage's radiation cooling (CStageSetup +4 through 0x08c392d4, FUN_08ab1568):
 * taken off an OKE's heat every frame on top of its cooling (may be negative). */
int terrain_radiation(int map);
/* The pull on flying debris (0x08c392e8 by gravity kind: 58.8 / 9.8 / 548.8). */
float terrain_fragment_gravity(int map, float fallback);
float terrain_visibility_rate(int map, float fallback);

/* Field extent in world units: min x, min z, size x, size z. */
void terrain_extent(const Terrain *t, float out[4]);

/* The land grid: cells across x and z (the field's extent is terrain_extent). */
void terrain_cells(const Terrain *t, int *cells_x, int *cells_z);
/* Cell (iu, iv)'s four corners in world units, in the order the land draws them as a
 * triangle strip: (iu, iv), (iu + 1, iv), (iu, iv + 1), (iu + 1, iv + 1). False
 * outside the grid. */
bool terrain_cell_quad(const Terrain *t, int iu, int iv, float out[4][3]);

/* Ground height at a world position (clamped to the field). */
float terrain_height(const Terrain *t, float x, float z);
/* The land's up direction there (unit length; FUN_08926c38). */
void terrain_normal(const Terrain *t, float x, float z, float n[3]);
/* The ground as the battle asks for it (FUN_0885ff0c, FUN_08860018): the field's land, on
 * its outermost ring of cells and beyond the land round the field, and past that 0. */
float terrain_ground(const Terrain *t, float x, float z);
void terrain_ground_normal(const Terrain *t, float x, float z, float n[3]);

/* The land's highest point (CBattleScene +0xd4b84): a flying OKE starts 10 over it. */
float terrain_max_height(const Terrain *t);

/* Draws the ground with the current view and projection. */
void terrain_draw(const Terrain *t);

/* The stage's fog (parameter file 0x130), or NULL when the stage has none. */
typedef struct TerrainFog {
    bool on;
    uint32_t color;
    float near, far;
} TerrainFog;
const TerrainFog *terrain_fog(const Terrain *t);

/* The stage's lights (CBattleScene's set-up FUN_0886936c): the global ambient
 * (FUN_08924f50, file 0xF0) and two directional lights (FUN_08924f60, 0x100: on
 * flags, diffuse colours at 0x108, directions at 0x110 / 0x120). Ambient and
 * diffuse are ABGR. */
typedef struct TerrainLights {
    uint32_t ambient;
    bool on[2];
    uint32_t diffuse[2];
    float dir[2][3];
} TerrainLights;
const TerrainLights *terrain_lights(const Terrain *t);

/* The generator's scenery: model 0..2 (land/mapNN/mapNN_nature0M.gmo) or, on built
 * maps, TERRAIN_BUILD_MODEL + 0..6 (mapNN_build0M.gmo), at (x, z) on the ground,
 * turned 2 pi - turn x pi / 8 about the vertical. */
#define TERRAIN_BUILD_MODEL 3
#define TERRAIN_MODELS 10
typedef struct TerrainProp {
    float x, z;
    uint8_t model, turn;
} TerrainProp;
const TerrainProp *terrain_props(const Terrain *t, int *count);

/* For tests: the generated height map (size x size bytes). */
const uint8_t *terrain_heights(const Terrain *t, int *size);

#endif
