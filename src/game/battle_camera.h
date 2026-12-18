/* The battle camera's three modes, as CBattleSceneCamera (CBattleScene +0xd4800,
 * update FUN_0886d5f4) runs them. Display word 0 picks the mode:
 *
 *   - Active (0, FUN_0886db78): TV-style cuts of 3 s between six shot types.
 *   - Tracking (1, FUN_0886e088): behind the watched OKE; the pad orbits and zooms.
 *   - Manual (2, FUN_0886f628): a free camera the pad flies.
 *
 * The code here is pure: battle.c fills a BattleCamWorld (the OKEs, the ground, the
 * pad) and reads back an eye and three angles. No game data lives here; the body's
 * camera row (0x08c79118) comes in through BattleCamOke. The RC view (an OKE driven by
 * the player) and the replay camera aren't ported. See docs/battle.md. */
#ifndef GAME_BATTLE_CAMERA_H
#define GAME_BATTLE_CAMERA_H

#include <stdbool.h>
#include <stdint.h>

#define BCAM_OKES 6 /* the camera walks six OKE slots, as the game's does */

enum { BCAM_ACTIVE = 0, BCAM_TRACKING = 1, BCAM_MANUAL = 2 };

/* The battle scene's cameras (CBattleScene's set-up, +0x6260 and +0x63b0): CCamera-
 * Perspective's own field of view, 0x3f05f92d radians (30 degrees, FUN_08b08708; the
 * battle never sets another), near 5 and far 10000 (FUN_08b086dc / FUN_08b086ec). The
 * ground test (FUN_0886a7c8: the near plane's four corners) uses the same values. */
#define BCAM_FOV_DEG 30.0f
#define BCAM_NEAR 5.0f
#define BCAM_FAR 10000.0f
#define BCAM_ASPECT (480.0f / 272.0f)

typedef struct BattleCamOke {
    bool present;
    bool alive; /* +0xb6a8 */
    bool busy;  /* firing, attacking or flinching (FUN_0883ef60 / FUN_0883efac) */
    int team;   /* +0x9f84 */
    int target; /* +0x9f78: the slot it attacks, -1 none (the battle menu's camera modes) */
    int lock;   /* +0x9f74: the slot it has locked on, -1 none (the RC view, FUN_0886ffe8) */
    float pos[3]; /* bone 0 in the world (FUN_0883d5c0 +0x30) */
    float fwd[3]; /* its facing (+0x50) */
    /* the body's row of 0x08c79118: +0 look height, +4 pitch, +8 distance */
    float look, pitch, dist;
    float aim[3]; /* the turret's facing (FUN_0886d024's angle on +0x50), for the replay camera */
    /* The gun sight (CBattleOkeGunSightController +0xb470): on while a weapon is
     * readied (+0x10 != -1, FUN_0883c530), and its aim point in the world: the
     * sight's yaw and pitch at its distance from the OKE (FUN_0883b3e8). */
    bool sight;
    float sight_pt[3];
    /* FUN_0883e1ac's +0xb6a8 itself: set until the wreck's final blast (the port's
     * !wrecked; `alive` above also needs HP left). View 5 reads it. */
    bool updated;
    /* The OKE's place (+0x60, copied from +0x70 by FUN_0883d4bc): its x, its height
     * (the ground under it plus a leap or flight) and z. View 6 frames these. */
    float place[3];
} BattleCamOke;

typedef struct BattleCamWorld {
    BattleCamOke oke[BCAM_OKES];
    int watch;      /* the watched OKE (FUN_0886025c) */
    bool countdown; /* the start countdown runs (+0xd4b70 > 0) */
    bool paused;    /* START's pause (flag 0): Active's cuts stop */
    bool pad_on;    /* +0x40 */
    uint32_t held, pressed; /* PSP_CTRL_* */
    float (*ground)(void *user, float x, float z); /* FUN_0885ff0c */
    void *user;
    /* The RC view's tables, read from the EBOOT by battle.c: the zoom distances
     * (0x08c79370, by the Change Camera View chip's zoom 0-2) and the view turns in
     * degrees (0x08c7937c, by its view 0-6). */
    float rc_dist[3], rc_turn[7];
    /* View 6's framing factor by zoom 0-2 (0x08bd7f0c: 2, 1.6, 1.2). */
    float rc_fit[3];
    /* A replay with its camera frames (CBattleSceneCamera +0x60, FUN_0886a348(1)):
     * Active runs the frames (FUN_0886aefc). `second` is the battle second the camera
     * reads (int(time) + 1, 0 in the countdown); `frame` the frame word covering it
     * (0 none) and `frame_start` its first second; `past_end` once the record ends. */
    bool replay;
    int second;
    uint32_t frame;
    int frame_start;
    bool past_end;
    /* FUN_08ae6e80: a point in the map's border, outside the play field. NULL: never. */
    bool (*outside)(void *user, float x, float z);
} BattleCamWorld;

/* CReplayCamera (CBattleSceneCamera +0x1c0): one camera frame played back. The fields
 * are the game's words from +0x50 on. */
typedef struct BattleReplayCam {
    uint32_t word;     /* the frame (SCameraRect) */
    int start;         /* +0x348: its first second */
    bool active;       /* +0x340: an Active cut runs instead (circle, or no frame) */
    bool fresh;        /* +0x54: the frame was just set; the next update starts it */
    bool look_eye;     /* +0x50: view from `eye` at `target` (else orbit `target`) */
    int type, p[3];    /* +0x5c.. */
    int oke;           /* the filmed OKE (bits 25-27) */
    float t;           /* +0x6c */
    float yaw0, dist0; /* +0x70 / +0x74 */
    float lift;        /* +0x78 */
    float dist_goal;   /* +0x7c */
    float base[3];     /* +0x80 */
    float off_ang[3];  /* +0x90 */
    float off[3];      /* +0xa0 */
    float goal_ang[3]; /* +0xb0 */
    float look[3];     /* +0xc0 */
    float ang[3];      /* +0xd0 */
    float track_from[3], track_dir[3]; /* +0xe0 / +0xf0 */
    int pair;          /* +0x100 */
    float a[3], b[3];  /* +0x110 / +0x120 */
    float dist;        /* +0x130 */
    float target[3];   /* +0x140 */
    float eye[3];      /* +0x150 */
    float rot[3];      /* +0x160 */
} BattleReplayCam;

typedef struct BattleCamera {
    int mode;        /* +0x44; 3 before the first update */
    uint32_t seed;   /* the port's random numbers (the game's FUN_08b0474c) */
    float rot[3];    /* +0x70: the view's angles (x pitch, y yaw, z roll) */
    float eye[3];    /* +0x80 */
    float base[3];   /* +0x90: Tracking's pad angles, a shot's added angles */
    float at[3];     /* +0xb0 */
    float goal_rot[3]; /* +0xc0 */
    float goal_at[3];  /* +0xd0 */
    float smooth[3];   /* +0xf0: shot 1's eased orbit angles */
    float view_off[2]; /* +0x110: Active's d-pad turn */
    float dist_speed;  /* +0x128 */
    float move_step, turn_step; /* +0x130 / +0x134, unscaled (see battle_camera.c) */
    float move_eff, turn_eff;   /* the same scaled by dt x 30, as last update used them */
    float active_step; /* +0x138 */
    float yaw_speed;   /* +0x134 in the shots */
    float dist;        /* +0x13c */
    float height;      /* +0x140 */
    float goal_dist;   /* +0x144 */
    float lim[4];      /* +0x148: height low / high, distance low / high */
    float look;        /* +0xa4: Tracking's look height */
    float vel[3];      /* +0x120: shot 2's drift */
    int shot;          /* +0x50 */
    float shot_left;   /* +0x54 */
    int shot_oke;      /* +0x58 */
    bool shot_watch;   /* +0x5c */
    int subject, partner; /* +0x1b0 / +0x1b4, -1 none */
    /* The RC view (an OKE the player drives): */
    bool rc_ready;     /* +0x69 */
    int rc_view;       /* +0x48: the camera chip's view, -1 the plain chase */
    int rc_zoom;       /* +0x4c */
    float aim[3];      /* +0x100: the turn towards the target */
    float pair_rot[3]; /* +0xe0: view 6's eased orbit angles */
    /* The view looks from `eye` at `at` (FUN_0886d5f4: view 5 with a sight, +0x64 = 0,
     * and view 6) instead of along `rot`. */
    bool look_at;
    BattleReplayCam rp; /* +0x1c0 */
} BattleCamera;

void battle_camera_reset(BattleCamera *c, uint32_t seed); /* FUN_0886a170 */
/* One update. `mode` is display word 0. */
void battle_camera_update(BattleCamera *c, const BattleCamWorld *w, int mode, float dt);
/* The view (FUN_0886d5f4's tail): the eye, a point it looks at and its up. */
void battle_camera_view(const BattleCamera *c, float eye[3], float at[3], float up[3]);
/* The RC view, which the game runs instead of the modes while an OKE is driven by the
 * pad (FUN_0886d5f4 with +0x68 set): InitViewRC (FUN_0886fbf4) the first time, then
 * FUN_0886ffe8. The watched OKE is the driven one. */
void battle_camera_rc_update(BattleCamera *c, const BattleCamWorld *w, float dt);
/* The Change Camera View chip's request (FUN_0886a4b8) for views 0-6, zoom 0-2. */
void battle_camera_rc_chip(BattleCamera *c, const BattleCamWorld *w, int view, int zoom);
/* The view's eye moved back along its line of sight by `near`: the battle's camera
 * update (FUN_0886d5f4's tail) takes the camera's near distance off the view matrix's
 * z translation, for every mode. */
void battle_camera_pull_back(float eye[3], float at[3], float near);
/* The Replay Camera editor's preview (CReplayCameraFieldView +0x56f0, FUN_08a55ef8):
 * one camera frame on its own, from its start when `restart` (FUN_08a55178). */
void battle_camera_replay_frame(BattleCamera *c, const BattleCamWorld *w, uint32_t word, bool restart, float dt);
/* What Tracking and Manual remember across battles (DAT_08c79368 / DAT_08c7936c). */
void battle_camera_forget(void);

/* Where a world point lands on the 480 x 272 screen with the battle camera at `eye`
 * looking at `at` with `up` (the view draw_scene3d sets: sceGumLookAt, then
 * sceGumPerspective with BCAM_FOV_DEG and BCAM_ASPECT). False behind the camera (less
 * than 1 unit ahead). The HUD marks (badges, lock-on, gun sight) use it. */
bool bcam_project(const float eye[3], const float at[3], const float up[3], const float p[3], float *sx, float *sy);

#endif
