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
void terrain_free(Terrain *t);
/* The stage's gravity for map `map` (117.6, 19.6 or 294), or `fallback`. */
float terrain_gravity(int map, float fallback);

/* Field extent in world units: min x, min z, size x, size z. */
void terrain_extent(const Terrain *t, float out[4]);

/* Ground height at a world position (clamped to the field). */
float terrain_height(const Terrain *t, float x, float z);

/* Draws the ground with the current view and projection. */
void terrain_draw(const Terrain *t);

/* For tests: the generated height map (size x size bytes). */
const uint8_t *terrain_heights(const Terrain *t, int *size);

#endif
