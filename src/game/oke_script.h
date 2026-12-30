/* OKE motion scripts and the movement they drive, as CBattleOke does it.
 *
 * Each body type's okeedit/TYPE.txt lists 256 "!SCRIPT" motions of COMMAND lines
 * {command, modifier, value, frames}; with modifier 0 the value and frames are
 * scaled by the OKE's load percent (OkeMotion.load). The chips start them through
 * CBattleOke::SetScript (FUN_0883ed94): Move picks script {4,3,1,2,8,7,10,9}[dir]
 * (FUN_08844450, table at 0x08bd2414), Rotate script 6 or 5 (FUN_088445b0).
 * CBattleOkeScript::Update (FUN_088597e8) runs the commands:
 *
 *   0x200-0x203  push along +forward, -forward, +left, -left (the body matrix's
 *                +0x50 and +0x30 rows): an acceleration of value x 67.5
 *                (0x08bd6930) for frames / 30 s (FUN_08848d8c ...)
 *   0x206        an extra brake of value / 100 for the frames (FUN_08858f7c ->
 *                FUN_088491fc: +0xb67c, +0xb680)
 *   0x20e        push along +up (+0x40, channel 4 at +0xb610, FUN_08849084)
 *   0x208        value 0: wait while airborne (FUN_08849248, +0xb6ac != 0); value 1
 *                (wait for the weapons) isn't ported
 *   0x204-0x205  turn: an angular acceleration of value x 2.618 rad/s^2
 *                (0x08cce2d0, set by a static initializer) (FUN_088484f8 ...)
 *   0x209        loop back `value` commands while the action's counter allows
 *                (FUN_08858fd8; the chips set the counter to -1: repeat until stopped)
 *   0x20a        arm attack segment `value` for the frames (FUN_088590dc ->
 *                FUN_08848a00: +0xa604 + n x 0x50, and the body's swing sound)
 *   0x20b        pull weapon `value`'s trigger (FUN_0885910c -> FUN_08848a68)
 *   0x20f        plant foot `value` for the frames (FUN_088591d0 -> +0xb5a8)
 *   < 0x200      blend to that pose over the frames and wait (FUN_088486e0 ->
 *                COkeMotion, FUN_08a6c240 / FUN_08a6cddc)
 *
 * CBattleOke's physics step (FUN_0884df08) sums the active pushes into an
 * acceleration, adds gravity (+0xb6b4) while airborne (+0xb6ac = 1), brakes with 12/s
 * (0.4 x 30) only on the ground with no push active, plus the 0x206 brake b while it
 * runs (brake = brake + (1 - brake) x b), damps the velocity by
 * exp(-0.3 t) (+0xb6f4) and the turn rate by exp(-1.0 t) (+0xb714), then moves the
 * body; ground within 0.3 below it keeps or makes it grounded, else it's airborne. See docs/battle.md for what's approximated. */
#ifndef GAME_OKE_SCRIPT_H
#define GAME_OKE_SCRIPT_H

#include <stdbool.h>
#include <stdint.h>

#define OKE_SCRIPTS 256

typedef struct OkeScriptCmd {
    int16_t cmd, mod;
    uint16_t value, frames;
} OkeScriptCmd;

#define OKE_BONES 32 /* the game's PARTS_MAX; Nidhogg (33) has the most, 29 */
#define OKE_BOXES 32 /* CBattleOke's part box slots at +0x98b0 */
#define OKE_MOUNTS 6 /* weapon mounts at +0x9790 */
#define OKE_ATTACKS 4 /* the ATTACK segments at +0x9eb0 (0x30 each) */

/* A BBOX2 line: a box on a bone, in the bone's frame. Class picks the damage
 * factor (0x08bd1814: 1.0, 0.7, 0.1) and the armour share weight (1.5, 3, 5). */
typedef struct OkeBox {
    int bone, cls;
    float c[3], s[3]; /* centre, full size */
} OkeBox;

typedef struct OkeScripts {
    int body;
    OkeScriptCmd *cmds;   /* all scripts back to back */
    int first[OKE_SCRIPTS], count[OKE_SCRIPTS];
    /* The !BODY geometry: PARTS2 bone tree, BBOX2 boxes, WEAPON2 mount bones. */
    int n_bones, parent[OKE_BONES];
    float pivot[OKE_BONES][3];
    /* The rest of each PARTS2 line: the bone's turn limits, min x y z then max x y z
     * (radians; COkeMotion +0x10c0, 0x18 a bone, FUN_0885a7d4 -> FUN_08a6c158). The
     * gun aiming (UpdateTurret) keeps a weapon mount's and the turret's turn in them. */
    float lim[OKE_BONES][2][3];
    int turret; /* the TURRET line's bone (CBattleOkeSetupBody +4, CBattleOke +0x96fc), -1 none */
    int body_bone; /* the BODYBONE line's bone (CBattleOkeSetupBody +8, CBattleOke +0x9700): where
                    * an OKE is aimed at (FUN_0883e2c4), -1 none */
    int n_boxes;
    OkeBox box[OKE_BOXES];
    int mount_bone[OKE_MOUNTS];
    /* WEAPON2's second number (+0x9794): the bone the gun aiming turns for that
     * mount (FUN_088509bc reads it, not the first). Mostly the mount bone itself;
     * where a mount hangs from another gun (the Agrios' weapon 2 sits on weapon 1's
     * gun, bone 16 on 15, and bone 16 can't turn) it is that gun's bone. */
    int mount_aim[OKE_MOUNTS];
    /* The rest of each WEAPON2 line ("%d %d %f %f %f %f %f %f", CBattleOkeSetupBody
     * +0x7f0, 0x30 a mount): the muzzle in the bone's frame (+0x10) and the spread
     * of a multi-barrel mount (+0x20 width, +0x24 height, +0x28 unused here). */
    float mount_ofs[OKE_MOUNTS][3];
    float mount_spread[OKE_MOUNTS][3];
    float ground; /* lowest EARTH point */
    int n_feet;   /* the EARTH points (CBattleOke +0x9710, 0x20 each): the feet */
    int foot_bone[4];
    float foot[4][3];
    /* ATTACK lines: a bone (-1 none) and the segment's two ends in its frame. */
    int n_attacks;
    int attack_bone[OKE_ATTACKS];
    float attack[OKE_ATTACKS][2][3];
    int n_poses;
    float (*pose_root)[3];
    float (*pose_rot)[OKE_BONES][3];
    /* Each pose's FLAG lines (one a bone, after the ROTATEs; COkePose +0x210 bytes,
     * set by FUN_0885abf4): a set bit leaves that bone out of the pose, so the blend
     * (FUN_08a6b784) keeps it where it was. Only the weapon aim poses have them. */
    uint32_t *pose_skip;
} OkeScripts;

/* Which box (if any) contains a point given in the body's frame (x left, z
 * forward, feet at y = 0), the body standing in `pose`. Each box is tested at its
 * own height, so this is a test against the box's column. Returns the box index
 * or -1; `centre` gets that box's centre in the body frame. */
int oke_body_box_at(const OkeScripts *s, int pose, float x, float z, float centre[3]);

/* Loaded once per body type (hardware +0x240) from the disc and kept. NULL if the
 * file or the EBOOT's file table isn't available (the battle then falls back to the
 * old stand-in movement). */
const OkeScripts *oke_scripts_get(int body);
/* The same parsed from a body file's text (for OKE EDIT, which edits it): a new copy,
 * not cached; free it with oke_scripts_free. */
OkeScripts *oke_scripts_from_text(int body, const char *text);
void oke_scripts_free(OkeScripts *s);

/* The body file (COkeFile's text, okeedit/<body>.txt) as read from the disc, NUL
 * ended; SDL_free it. NULL if it can't be read. */
char *oke_file_text(int body, long *size);

/* How tall the body stands in its first pose: its highest hit box corner over the
 * ground. */
float oke_body_height(const OkeScripts *s);

/* The lowest and highest hit box corner in the first pose, in the model's own frame
 * (FUN_0883f7e0: each box is the unit cube scaled and placed on its bone; the box
 * round them all is CBattleOke +0xb164). 0, 0 without boxes. */
void oke_body_box_range(const OkeScripts *s, float *low, float *high);

/* A skeleton pose: the root's offset and each bone's rotation as a quaternion
 * (x, y, z, w), as COkePose keeps it (4 floats a bone; the blend FUN_08a6b784 lerps
 * the root and interpolates the rotations). */
typedef struct OkeSkel {
    float root[3];
    float q[OKE_BONES][4];
} OkeSkel;

/* A bone's three angles (radians) as a quaternion: Y, then X, then Z (FUN_08b08fe8). */
void oke_skel_angles(const float a[3], float q[4]);
/* `pose` of the body's !POSE list as a skeleton (the rest pose for -1). */
void oke_skel_pose(const OkeScripts *s, int pose, OkeSkel *out);

/* A box in the body frame (x left, y up, z forward, feet at y = 0): centre, three
 * unit axes and half sizes. */
typedef struct OkeObb {
    float c[3], ax[3][3], h[3];
} OkeObb;

/* The BBOX2 boxes placed on skeleton k; returns how many (box i is out[i]). */
int oke_skel_boxes(const OkeScripts *s, const OkeSkel *k, OkeObb out[OKE_BOXES]);

/* Attack segment n's two ends in the body frame on skeleton k; false if the body
 * has no such segment. */
bool oke_skel_attack(const OkeScripts *s, const OkeSkel *k, int n, float a[3], float b[3]);

/* A point given in bone b's frame, in the body frame on skeleton k; false if
 * there's no such bone. */
bool oke_skel_point(const OkeScripts *s, const OkeSkel *k, int b, const float local[3], float out[3]);

/* Bone b's origin in the body frame on skeleton k; false if there's no such bone. */
bool oke_skel_bone(const OkeScripts *s, const OkeSkel *k, int b, float out[3]);

/* Whether two boxes overlap by FUN_08b0bec4: separating axes, but with both boxes turned
 * the other way round (each matrix is used where its transpose belongs, an original slip).
 * For a true test of a point use oke_obb_contains. */
bool oke_obb_overlap(const OkeObb *a, const OkeObb *b);

/* Whether a point is inside a box. */
bool oke_obb_contains(const OkeObb *b, const float p[3]);

/* Script player and physics state for one OKE, in the battle plane: x right, y
 * down the field, heading in degrees clockwise from "up". */
typedef struct OkeMotion {
    const OkeScripts *s;
    int script, pc;      /* -1: none */
    float wait;          /* seconds left on a pose command */
    float script_clock;  /* the scripts' 30 Hz frames (oke_motion_step) */
    int pose;            /* the last pose command (POSE index in TYPE.txt) */
    int trigger[5];      /* 0x20b "fire weapon n" commands not yet taken */
    int trigger_rounds[5]; /* the last such command's frames: > 0 sets the rounds (FUN_08848a68) */
    int trigger_pod;     /* 0x20b with value 0: fire the launcher slot (4, or 5 on body 35) */
    /* Set by the battle each frame: the weapon being fired still has rounds to go
     * (FUN_088418f8). Command 0x209 with a modifier other than 4 loops back while it
     * is (CBattleOke's vtable +0xb4 from FUN_08858fd8): the launcher scripts repeat
     * "load, fire the volley" this way. */
    bool weapon_busy;
    int loop_count, loop_key;
    float push[6][2];    /* acceleration per channel, world plane */
    float push_t[6];
    float spin[2];       /* angular acceleration, degrees/s^2 */
    float spin_t[2];
    uint32_t frames;     /* physics steps run (30 Hz frames); the battle camera steps with them */
    uint8_t step_pushes; /* push channels 0-5 (bits 0-5) and spins (6, 7) that ran in the last physics step */
    float spin_cap;      /* +0xb678: the turning push fades out towards this spin, degrees/s */
    float vx, vy, omega; /* units/s, degrees/s */
    float knock[2], knock_spin; /* accelerations for the next physics step alone (+0xb040 / +0xb050) */
    /* Height above the ground under the body and vertical speed, up positive. */
    float h, vz;
    bool airborne;   /* +0xb6ac = 1 */
    float air_time;  /* +0xb69c: seconds since it left the ground */
    /* +0xb198: set when it touches down after more than 0.1 s in the air
     * (FUN_0884df08); the battle plays the landing dust and sound and clears it. */
    bool landed;
    /* +0xb6a0: on the ground after more than 0.1 s in the air and still sinking faster
     * than 1 unit/s; new orders are refused (7) and no action counts as finished */
    bool landing;
    float lift;      /* channel 4 (0x20e): upward acceleration while push_t[4] runs */
    float gravity;   /* +0xb6b4, from the stage (CStageSetup, 0x08c392c8); 117.6 */
    /* Hovering and flying bodies (FUN_0884df08; set up in FUN_08820f98 from the body
     * table's movement type, 0x08c14d80 + body x 0x68): type 2 (hover) holds
     * `altitude` (+0xb68c, 1.5) over the ground under it, type 4 (flyer) the world
     * height `altitude` (20-100 by its start, rounded up to 10s), at least 15 over
     * the ground. While `flying` (+0xb688) and `powered` (energy left, FUN_088431a4)
     * the body is pushed up by gravity x clamp((target + k - next height) / k, +-1.2)
     * (k +0xb690, table +0x48) and its climb and sink speed are capped (+0xb694 /
     * +0xb698, table +0x4c / +0x50). `ground` is the ground's world height under the
     * body this step (the battle sets it), needed for type 4's world height. */
    int move_type;
    bool flying, powered;
    float altitude, alt_k, alt_up, alt_down, ground;
    /* The ground's world height at a field point (the battle sets it; NULL: flat).
     * The game keeps the body's height in the world (+0x74) and tests it against
     * the ground under where the step ends (FUN_0884df08, FUN_08840018), so `h`
     * (over the ground) is moved by the ground's change under the body each step:
     * a body leaving a ledge falls the extra height. */
    float (*ground_fn)(const void *ctx, float x, float y);
    /* The ground's up direction at a field point (FUN_08840074: field x, height,
     * field y, unit length; NULL: straight up), with ground_ctx. */
    void (*normal_fn)(const void *ctx, float x, float y, float n[3]);
    const void *ground_ctx;
    /* The pose blend: from the skeleton as it stood when the pose command came
     * (FUN_08a6c240 copies it) to pose `pose`, linearly over the command's time,
     * plus value 1-4's sine overshoot (FUN_088486e0: +0.2, +0.4, -0.2, -0.4). */
    OkeSkel from, cur;
    float blend_left, blend_total, blend_kick;
    bool skel_ok;
    /* Walking on the feet: command 0x20f n plants foot n-1 for its frames (+0xb5a8);
     * the body then moves so the planted feet stay where they are on the ground
     * (FUN_0884f434). foot_w is each foot's last offset from the body's centre in
     * the field plane. */
    float foot_t[4];
    float foot_w[4][2];
    float foot_y[4];      /* each foot's height in the body's frame after the last step */
    bool foot_w_ok;
    float attack_t[OKE_ATTACKS]; /* 0x20a: seconds each segment stays armed (+0xa604) */
    int swings;                  /* 0x20a commands not yet heard (the swing sound) */
    /* +0xaf00: which feet counted in the last step that moved the body on its feet,
     * and the steps not yet heard: a foot counted that didn't before (FUN_0884f434) */
    bool foot_down[4];
    int footsteps;
    int queue_started;           /* the queued turn that started by itself, for its sound; 0 none */
    float contact[2];            /* +0xb060: contact normals summed this frame */
    /* +0xb59c: a turn script (5 right, 6 left) asked for while a walk plays; -1 none.
     * Each of the walk's pose commands turns the body by walk_turn (FUN_08848844). */
    int turn_queue;
    float walk_turn[2];          /* body table +0x3C (walks), +0x40 (scripts 0xf-0x17) */
    /* CBattleOke +0x10: the load percent the script commands with modifier 0 are
     * scaled by (FUN_08858d44 / FUN_08858ddc / FUN_08858c8c), 50-180, 100 at the
     * start. The battle sets it every frame (FUN_0884fa9c: FUN_088415a0 +
     * FUN_088416dc, see battle_sim.c). */
    int load;
    /* +0x14..+0x1c: what modifiers 1-3 add to a command's frames and values instead
     * (FUN_08858c8c / FUN_08858d44). +0x14 is set by each fire chip from its setting
     * (FUN_0884299c, 0x08bd1bc4: 2, 0, 8); the weapon scripts' aiming poses use it. */
    int mod_add[4];
    /* 0x206 (FUN_088491fc): an extra brake (+0xb67c) for its time (+0xb680). */
    float brake, brake_t;
    /* Energy the push and turn commands asked for since the battle last took it:
     * each handler (FUN_08848d8c .. FUN_08849140, FUN_088484f8 / FUN_088485cc) spends
     * its value / scale x 0.6 x its seconds through FUN_088414b8. Raw: the battle
     * applies the engine output and weight factors. */
    float energy_used;
    /* The weapon layer (COkeMotion layer 1; CBattleOkeAction +4 holds its script):
     * scripts of type 1 (table 0x08bd693c: 0x2a-0x33) play here. Its pose blends
     * from wfrom over its own time, and only the bones its pose doesn't flag are
     * laid over the main layer's (FUN_08a6cd6c + FUN_08a6bbc4). The fire scripts 0x2a-0x2e
     * and the aim scripts 0x2f-0x33 play here, running the same commands as the main
     * script (triggers, waits on the weapon); wlayer is +0x1468 inverted (false: layer off). */
    bool wlayer;
    int wscript, wpc, wpose;
    float wwait;
    OkeSkel wfrom;
    float wblend_left, wblend_total, wblend_kick;
    /* COkeMotion's "ext pose" (+0x230, weights +0x13e8, FUN_08a6c04c / FUN_08a6c0f0):
     * after both layers, each bone with a weight above 0 turns that far towards its
     * ext rotation (FUN_08a6b8ac). The battle's gun aiming (CBattleOke::UpdateTurret)
     * sets it every frame to point the weapon mounts and the turret at the target. */
    float ext_w[OKE_BONES];
    float ext_q[OKE_BONES][4];
    /* The body's turn is its heading (the direction of its front across the ground) and
     * `tilt`, the field x and y parts of its up axis: 0, 0 upright. Only a tank (move type
     * 3, not body 0x24: `tilts`) leans, with the ground under its foot points as they
     * stood after the last step (feet_at, field x and y; FUN_08840130). A tilted body's
     * pushes and spins point along its own axes: the parts below are 0 for the others. */
    float tilt[2];
    bool tilts, feet_ok;
    float feet_at[4][2];
    float push_up[4];               /* the pushes' height part (+0xb5d4 ..) */
    float spin_l[2][2], omega_l[2]; /* the level parts of the spin pushes and of the spin (degrees/s) */
    /* A flyer meets the ground with the bottom of its outline box (+0xb168, `low`, world
     * height after the last frame; the battle sets it with low_ok), and each step on the
     * ground counts in ground_hits: the battle takes 80 hit points for it (FUN_0883d7f4). */
    float low;
    bool low_ok;
    int ground_hits;
    int walk_cap; /* +0xB684: the poses left for which the walk is kept under 200 km/h */
    /* From here on OKE EDIT's only: battle_hash.c leaves these out.
     * The walk's move of the last step (+0xb5c0): field x, up, field y. */
    float walk[3];
    /* OKE EDIT's S PLAY (oke_motion_list_*) and MOTION_TEST (oke_motion_set_script,
     * oke_motion_action): the commands run by the letter where the battle's port takes a
     * short cut, see run_script. pose_type is the body's and the layer's script's type
     * (+0x188); wdone CBattleOkeAction +0xC. */
    bool solo;
    int pose_type[2];
    bool wdone;
    /* For the looks only: +0xb194, a hovering body's quick move has shown its dust
     * (battle_sim.c, body_dust); cleared when a script of the weapon layer starts
     * (FUN_088494a4). */
    bool dash_dust;
} OkeMotion;

void oke_motion_reset(OkeMotion *m, const OkeScripts *s);
/* The body frame point p (x left, y up, z forward) in the field plane for a body at
 * x, y with heading degrees; out[0], out[1] are field x, y. */
void oke_body_to_field(float x, float y, float heading, const float p[3], float out[2]);

/* The body's axes in the field (x, height, y) from its heading and tilt: ax[0] the
 * model's x (left), ax[1] up, ax[2] ahead (the rows of the game's matrix, +0x30). */
void oke_body_axes(float heading, const float tilt[2], float ax[3][3]);
void oke_motion_start(OkeMotion *m, int script); /* SetScript; the counter goes to -1 */
void oke_motion_stop(OkeMotion *m);              /* back to the idle script 0 */
bool oke_motion_busy(const OkeMotion *m);        /* a non-idle script is running */
/* FUN_088433cc for a weapon-layer script: starts it unless it is already playing and
 * not finished (CBattleOkeAction +0xc). Turns the layer on (FUN_08a6c240 layer 1). */
void oke_motion_start_weapon(OkeMotion *m, int script);
/* FUN_088434a8: the weapon layer stops (+4 = -1) and goes off (+0x1468 = 1). */
void oke_motion_clear_weapon(OkeMotion *m);
void oke_motion_walk_turn(OkeMotion *m, bool right, float v, float t);
/* Bone b's frame (3x3 rotation, column-major, then the position) in the body frame
 * for skeleton k. False without that bone. */
bool oke_skel_frame(const OkeScripts *s, const OkeSkel *k, int b, float out[12]);
/* Whether the weapon layer's script has run to its end (FUN_08858bb4). */
bool oke_motion_weapon_done(const OkeMotion *m);

/* One frame: the script runs until it waits, then the physics moves x, y, heading. */
void oke_motion_step(OkeMotion *m, float dt, float *x, float *y, float *heading);

/* OKE EDIT's S PLAY: the motion plays s's script 0 and nothing else (no idle script).
 * _reset: at rest in pose 0, no script running (its pc at the end). _start: script 0
 * from the top (FUN_08858b2c, FUN_088484a8), `loops` for +0x20. _stop: FUN_0883ebb8,
 * all but the place and heading, `altitude` up. _physics: one frame of dt of the pose
 * blend (FUN_088405fc) and, with `physics`, FUN_088407a0. _run: the script's turn
 * (FUN_088597e8), after it; dt is the time _physics just took (0: none). */
void oke_motion_list_reset(OkeMotion *m, const OkeScripts *s);
void oke_motion_list_start(OkeMotion *m, int loops);
void oke_motion_list_stop(OkeMotion *m, float altitude);
void oke_motion_list_physics(OkeMotion *m, float dt, bool physics, float *x, float *y, float *heading);
void oke_motion_list_run(OkeMotion *m, float dt, float heading);
/* OKE EDIT's MOTION_TEST: CBattleOkeAction by the letter, on a motion that
 * oke_motion_list_reset made. _set_script: SetScript (FUN_0883ed94), which picks the
 * body or the weapon layer by the script's type. _action: one frame's turn of both
 * scripts (FUN_08859390), before that frame's _physics. */
void oke_motion_set_script(OkeMotion *m, int script);
void oke_motion_action(OkeMotion *m, float dt, float heading);

#endif
