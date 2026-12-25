/* Battle Mode: the game's selection screens (battle_menu.c), then a battle between
 * the chosen OKEs on the chosen map, each running its own chip program.
 *
 * What is the game's and what is the port's:
 *   - The robots' behaviour is the game's chip interpreter (pgchip.c,
 *     CBattleOkePgChip) running the programs stored in the preset records, at the
 *     game's per-CPU chip speed. Scan and aim distances use the game's PGCHIP::CRange
 *     scale.
 *   - The robot side of the interface (CBattleOke: movement, weapons, sensors,
 *     damage) isn't ported. A small 2D simulation stands in for it, with guessed
 *     units and speeds (see docs/battle.md).
 *   - The selection screens follow CBattleModeMngr, CBattleSelectMngr,
 *     CBattleTestMngr and CBattleArenaMngr (docs/screens.md). The 3D view is the
 *     port's stand-in for CBattleScene, drawn with the game's models and HUD art. */
#ifndef GAME_BATTLE_H
#define GAME_BATTLE_H

#include <stdbool.h>
#include <stdint.h>

/* Starts at the Battle Mode top menu. Registers its own render node. */
void battle_mode_start(void);

/* Story Mode's briefing hub on the same screens (battle_menu_start_story); it ends
 * when the step is done (battle_menu_story_advanced). */
void battle_mode_start_story(void);
/* Network Play after a room: the Battle screen, the host driving (netplay_battle.h). */
void battle_mode_start_net(bool story);

/* For scripted runs (--battle-result): -1 plays battles out; 0, 1 or 2 ends each one
 * a second in as won, lost or drawn. */
extern int g_battle_forced_result;

/* --mission N: a new Story Mode save with the story preset (the lessons' Agrios), then
 * mission record N's battle (0 is the OKE Controls lesson's, lesson card 3); back to the title
 * after it. -1: off. */
extern int g_battle_mission;
void battle_mode_start_mission(int rec);

/* --battle-hints: show the port's own line of what each button does for a manual OKE
 * (the game has no such line). Off by default. */
extern bool g_battle_hints;

/* The OKE radar's zoom level (CIndicatorRadarOke::Update FUN_0890dfa8) for the
 * distance d = min(radar range, farthest other OKE + 10): `level` -1 picks the first
 * one (the highest whose low..high holds d), otherwise it steps one down or up.
 * `fixed` is display setting 2: not 0 fixes the level at fixed - 1. Levels 0-3 are
 * 80, 160, 320 and 640 m (0x08bf4100). */
int battle_radar_pick_level(int level, float d, int fixed);

/* CIndicatorMarker's draw (FUN_089056a0): the OKEs pass 0 (the watched OKE's
 * opponents) or pass 1 (its team) badges, in index order, before the screen test.
 * side[i] is each OKE's team, shown[i] whether it's on the radar's list (alive);
 * target is the watched OKE's lock target (-1 none), pad the scene's pad OKE
 * (FUN_0885fd78, -1 none). Returns the count; *self is the slot of the watched OKE
 * in list (it gets bs_mark3), or -1. */
int battle_marker_pick(int count, const int *side, const bool *shown, int watched, int target, int pad,
                       int pass, int *list, int *self);

/* The OKE model's colour, ABGR (FUN_08851d30): white, mixed towards orange
 * (255, 128, 0) from 70% heat (heat / limit) to 100%, or 0xffffc0c0 while a Shield
 * runs. */
uint32_t battle_oke_tint(float heat_ratio, bool shielded);

/* One main-loop step. Returns 0 when the player backs out to the title. */
int battle_mode_update(float dt);

/* The battle's stage (sky, surroundings, ground, scenery; no OKEs) seen from `eye`
 * towards `at` in the screen rectangle (x, y, w, h), as CReplayCameraFieldView draws
 * it (its own CCameraPerspective: 30 degrees, near 5, far 10000, the rectangle's
 * aspect); `models` then draws into the same view (model matrix mode). For the
 * Replay Camera editor's preview, while the battle's stage is still loaded. */
void battle_preview_draw(const float eye[3], const float at[3], const float up[3], int x, int y, int w, int h,
                         void (*models)(void *user), void *user);
/* The stage's ground height at (x, z), 0 without a stage. */
float battle_ground_height(float x, float z);
/* The OKE's place in the world (x, ground height + its leap, z), as the game's
 * per-second replay data keeps it (FUN_08861a30). */
void battle_oke_world_pos(int index, float out[3]);
/* The body's camera pitch (0x08c7911c, filled at start-up by the game's code). */
float battle_body_cam_pitch(int body);
/* The body id (COkeFile id) of an OKE record. */
struct OkeDataBase;
int battle_record_body(const struct OkeDataBase *rec);

/* CEffectMgr's model effects outside a battle (the debug menu's SYSTEM > EFFECT): the
 * count (0x31, FUN_088c5114), whether effect `effect`'s model loaded, whether one
 * played `age` seconds ago has ended (FUN_08b11050 with an endless life), and a draw
 * of `n` of them into the current view (each at `pos` with no turn, a camera-facing
 * one turned to the view), with the battle's effect drawing state. */
typedef struct FreeFx {
    int effect;
    float pos[3];
    float age;
} FreeFx;
int battle_fx_model_count(void);
bool battle_fx_model_loaded(int effect);
bool battle_fx_model_done(int effect, float age);
void battle_fx_draw_free(const FreeFx *fx, int n);
/* The model of card rec as a battle sets it up (paint, weapons, emblem, polish);
 * NULL when it didn't load. Free it with okemodel_free. */
struct OkeModel *battle_oke_model_load(const struct OkeDataBase *rec);

/* FUN_088a0438: the sky model of map 0-24 from the game's table (0x08c7a598), or NULL
 * for a map that has none (02, 04, 05, 08-14, 24); 17 and 23 use map 16's. Without the
 * EBOOT, "land/mapNN/mapNN_sky.gmo" for the maps that have their own. */
const char *battle_sky_path(int map);
/* FUN_088c3c68: map 0-24's distant model k (0-2) from the game's table, or NULL. */
const char *battle_distant_path(int map, int k);

#endif
