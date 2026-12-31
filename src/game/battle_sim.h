/* The battle simulation behind battle.c: two teams of up to three OKEs running their
 * chip programs.
 *
 * The chip interpreter (pgchip.c) and the numbers it depends on (the per-CPU chip
 * speed, the PGCHIP::CRange distance scale) are the game's, and so are walking and
 * turning: Move and Rotate run the body's motion scripts through the game's physics
 * (oke_script.c). Firing, sensing, damage and the other actions are still stand-ins
 * for CBattleOke; see docs/battle.md. */
#ifndef GAME_BATTLE_SIM_H
#define GAME_BATTLE_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "oke_script.h"
#include "okedb.h"
#include "pgchip.h"
#include "pgcounter.h"
#include "ragdoll.h"

#define FIELD 720.0f        /* square arena = the terrain's 720 x 720 world units */
#define OKE_RADIUS 12.0f
#define MOVE_SPEED 50.0f    /* units per second */
#define QUICK_SPEED 160.0f
#define TURN_SPEED 180.0f   /* degrees per second */
#define MELEE_RANGE 36.0f   /* stand-in for bodies without motion scripts */
#define MELEE_DAMAGE 10     /* stand-in: % of max HP, for the same */
#define DOWN_TIME 2.5f      /* stand-in: seconds a knocked-down OKE stays down */
#define TIME_LIMIT 120.0f   /* seconds */
#define OFF_MAP_LIMIT 1.0f  /* seconds an OKE may be off the map when unset (FUN_0887e190) */
#define MAX_SHOTS 160
#define TEAM_SIZE 3         /* CTeamDataBase: three CFormationDataBase entries */
#define MAX_OKES (2 * TEAM_SIZE)
#define FORMATION_SPOTS 9   /* the formation grid (0x08bd7d10) */
#define OKE_OPTIONS 4       /* option slots (CHardwareDataBase, FUN_089ed4a4 asserts 0-3) */

/* --debug-actions: log, per frame and OKE, the action chips run (program, cell,
 * chip type and bytes), what each action did and the motion script that plays. */
extern bool g_battle_debug_actions;
/* Tests only: called in each OKE's chip phase (a 30 Hz frame, after every OKE's sight),
 * where a test can act as a chip would. NULL in the game. */
struct Battle;
extern void (*g_battle_chip_hook)(struct Battle *b, int oke);

typedef enum { ACT_NONE, ACT_MOVE, ACT_TURN, ACT_ATTACK, ACT_DEFEND, ACT_JUMP, ACT_SPECIAL } ActKind;

/* A body's thrusters: the table at 0x08c76c00, 4 rows of 0x40 bytes for each of the 37
 * bodies: bone (-1 none), effect (0x24 ef_thr00 or 0x25 ef_thr01), the push channels
 * that light it (bits 0-5 pushes, 6-7 turns), then place, turns and size. */
#define OKE_THRUSTERS 4
#define THRUSTER_TABLE 0x00472C00u
#define THRUSTER_BODIES 37

typedef struct Oke {
    PgChipTarget base; /* must come first: the interpreter's view */
    struct Battle *battle;
    int side;          /* 0 you, 1 the opponent */
    int index;         /* in Battle.oke */
    int member;        /* 0-2 in its team; member 0 is the leader */
    int spot;          /* formation spot 0-8 (CFormationDataBase +0x24), -1: by member */
    int target;        /* the enemy the chips last found or locked, -1 none */
    OkeDataBase rec;
    PgChipVm vm;
    float x, y, heading; /* heading in degrees, 0 = up the screen, clockwise */
    int hp, hp_max;    /* CBattleOke +0; max from the body table (FUN_089ed5d4) */
    int heat, heat_max;/* +4; max FUN_089ed718 */
    /* Energy (+8, FUN_089eec84): the card's at the start (FUN_089ed6b0), spent by
     * FUN_088414b8 (see battle_sim.c, "Energy"). At 0 the OKE stands still. */
    float energy, energy_max;
    float energy_clock;  /* the 30 Hz energy frames */
    float fire_clock;    /* the 30 Hz frames of the weapon waits and shots (fire_step) */
    float regen_clock;   /* +0xb134: Regeneration Armor's second */
    int armour_type;   /* hardware +0x284 (FUN_089ed424) */
    int armour;        /* armour value of the part at hardware +0x280 (FUN_088568c4) */
    int stagger;       /* body table +0x30 (FUN_089ed8a8): the hit size that staggers */
    int part_hp[OKE_BONES]; /* per-bone armour, +0xa010; 0 = broken off */
    /* Stun (+0xb144, FUN_0883de64): seconds left. While it runs the chip program and
     * the move observer stop (FUN_08840494), the fire control and the sight
     * (FUN_0884a8d4) and the attack's homing turn (FUN_08840be4). */
    float stun_left;
    /* Burning (+0xb13c, set by a hit with flag 8, FUN_0884d284: the bullet's word 3 /
     * 30 seconds) and the time to its next flame (+0xb140); see burn_frame. */
    float burn_left, burn_fx;
    /* The effects of a stunned or damaged body (body_effects): the time to each bone's
     * next sparks (+0xb220, SPARK_NEVER = none due), how long its last ones still play
     * and which effect they are (+0xb1a0; Battle.fx_next's count, -1 none), and the
     * times to the next overheating smoke (+0xb154), smoke (+0xb148) and flame
     * (+0xb14c) of a broken part. */
    float spark_wait[OKE_BONES], spark_left[OKE_BONES];
    int spark_fx[OKE_BONES];
    float heat_fx, smoke_fx, flame_fx;
    /* The bump sound: +0xaf10, something touched the body this frame (FUN_0883e290),
     * and +0xaf14, the same a frame ago; it plays when the first is new. */
    bool bump, bump_last;
    /* The engine's sound (+0xb158): 0 not started, 1 runs, 2 stopped for good (out of
     * energy or blown up; the game keeps the old handle, so it never starts again).
     * hum_push: a push or turn channel ran in the last step (+0xb19c). */
    int hum;
    bool hum_push;
    /* The body's thrusters (CBattleOkeThruster, +0xb2b0, up to 4): how bright each flame
     * is, 0 to 1 (+0x50). For the renderer only (battle.c, draw_thrusters3d). */
    float thrust[OKE_THRUSTERS];
    /* body_dust: the last frame's step in the physics (+0xb030; field x, height, y), the
     * way gone since the last cloud (+0xb150) and the quick move's dust that follows the
     * OKE (+0xb6a0; Battle.fx_next's count + 1, 0 none). */
    float moved[3], dust_way;
    int dash_fx;
    int dust_fx;     /* the landing dust it moves (the game keeps its handle), BattleFx index + 1; 0 none */
    int cpu_part;      /* hardware +0x288 (FUN_089ed434), for the stun's time */
    float react_left;  /* a flinch of a body without motion scripts (oke_flinching) */
    float down_left;   /* knocked down (state +0xb6ac = 2) */
    float push_x, push_y, push_spin; /* this frame's knock-back (+0xb040 / +0xb050) */
    /* CBattleOkeGunSightController (+0xb470): the sight's yaw relative to the body
     * (+0x50), its target yaw now and last frame (+0x58 / +0x60), last step and
     * momentum (+0x68 / +0x24), aim distance (+0x1c); the HUD mark's point (+0x70)
     * and its momentum (+0x2c). Ticks at 30 Hz. */
    float sight_yaw, sight_goal, sight_goal_prev, sight_step, sight_bonus, sight_dist;
    float mark_x, mark_y, mark_bonus, sight_clock;
    float sight_pt[3]; /* the sight's point (+0x40) as FUN_0883c298 set it at the frame's start; [2] < 0: on the ground */
    bool aim_snap;     /* the sight's snap flag (+0x8): the next aimed mount takes its goal at once */
    int sight_script;  /* the aim script the sight holds (+0x14: 0x2f + slot, -1 none) */
    /* the sight's held pitch (+0x4 flag, +0x20 pitch): set by the mount loop
     * (FUN_088509bc) while the mount's pitch to the sight's point sits on one of its
     * limits; the mark then keeps that pitch (FUN_0884a4d8). The second mark (+0x80)
     * always follows the sight's own angles. */
    bool pitch_held;
    float held_pitch, mark2[3]; /* mark2: field x, height, field y */
    float chip_clock; /* the chips' 30 Hz frames (FUN_0883eb2c -> FUN_08840494, battle_sim_step) */
    /* the sight's pitch (+0x54, degrees up), its target pitch now and last frame
     * (+0x5c / +0x64), last step and momentum (+0x6c / +0x28); the mark's height in
     * the world (+0x74) */
    float sight_pitch, pitch_goal, pitch_goal_prev, pitch_step, pitch_bonus, mark_z;
    float aim_speed, mark_speed; /* degrees / units per frame */
    ActKind act;
    float act_left;    /* seconds */
    float vx, vy, turn_rate;
    float halt_left, fire_left, defend_left;
    bool locked;
    int32_t counters[PGCOUNTER_COUNT]; /* +0xaf18: value x 100 (pgcounter.h) */
    /* Option parts: the body's option slots (body table +0x14, FUN_089ed7ac), each
     * slot's part (hardware +0x28c, FUN_089ed4a4), its uses left (+0xa2a0, from the
     * table at 0x08bd5fe0) and the seconds it still runs (+0xa2b0). Activate Option
     * spends a use; what each option does isn't simulated. */
    int option_slots;
    int option_id[OKE_OPTIONS], option_uses[OKE_OPTIONS];
    float option_left[OKE_OPTIONS];
    int sight_part;    /* +0x9f80: Change Sight Location's b2 - 1, -1 at the start */
    /* The alert object (+0xb56c, FUN_08900e1c): Alert's display type and sound type
     * (-1 off) and the seconds each still runs; the last sound type (+0x18) and whether
     * it has just changed. battle_alert.c plays it, battle.c draws it. */
    int alert_display, alert_sound, alert_last;
    bool alert_new;
    float alert_display_left, alert_sound_left;
    /* COkeEventRecord (+0xb554), what CIndicatorWarning shows (battle_warning.c),
     * kept as counts of reports: per weapon slot "rounds ran out" (SetWeaponEmpty
     * FUN_0883cd50) and "mount's part broke" (SetWeaponBroken FUN_0883cdb4), and a
     * part without a weapon breaking (FUN_0883ce18). The game keeps flags (1 new,
     * 2 taken) that the HUD takes; the port's HUD remembers the counts it has seen
     * instead, so the battle state doesn't depend on the drawing. */
    int ev_empty[5], ev_broken[5], ev_shield;
    /* +0xb130: seconds bone 0 has stood past map size / 2 on a map without a
     * barricade (FUN_0884fa9c), 0 inside; > 0 is OUT OF FIELD (FUN_0883e214). */
    float out_time;
    /* Taken out of the battle for being off the map too long (FUN_08851d30): `wrecked`
     * (the game's +0xb6a8 = 0, out of play) without being destroyed. */
    bool escaped;
    int shots_fired, hits;
    /* Real movement (NULL scripts: the stand-in kinematics instead). */
    OkeMotion motion;
    bool scripted;     /* the current ACT_MOVE / ACT_TURN runs a motion script */
    /* CBattleOkeObserver (+0xb430): a Move's watch and a turn's, side by side, with the
     * distance and the angle to cover (degrees, positive to the right) */
    bool obs_move_on, obs_turn_on;
    float obs_amount, obs_turn_amount;
    /* a Move's observer adds up the 3D path its place takes, once per frame (+0xb434
     * total, +0xb440 last place); a turn's adds up the angle */
    float obs_x, obs_y, obs_h, obs_moved, obs_turned, obs_last_heading;
    /* Weapons: the hardware block's five slots (+0x258 ids, +0x26c ammo,
     * CHardwareDataBase FUN_089ed2dc / FUN_089ed3a8), as CBattleOke copies them into
     * its weapon slots at +0xa2c0 (0x80 bytes each). */
    int weapon[5], ammo[5];
    int firing;        /* weapon slot being fired, -1 none */
    bool armed;        /* the weapon script pulled the trigger */
    int burst_left;
    /* Each weapon slot's wait before it can shoot again (slot +0x54, FUN_0883a3e8 /
     * FUN_0883a448), and the fire chip's setting that scales it (+0x6c, the table
     * at 0x08bd1800). The wait runs down whether or not the slot is firing. */
    float weapon_cool[5];
    int fire_setting;
    /* The fire control's chip state (+0xb470): the readied weapon (+0x10, Start
     * Reticle), state 3 "aiming" (+0x0) and the mode of the last fire chip (+0xc:
     * 1 Shoot Reticle, 2 Select and Fire, 3 Firing Direction). */
    int readied;       /* slot, -1 none */
    bool aiming;
    int aim_mode;
    bool lead_ok;      /* the fire chip's spread setting is 0 (+0xa318 == 0) */
    float aim_angle;   /* Firing Direction: world heading of its direction, degrees */
    float aim_pitch;   /* and its angle up */
    float gun_raise, raise_rate; /* +0xb10c, 0..1; per second (2 x body +0x38 / 100) */
    bool settled;      /* +0xaf78: the raised gun's mounts have reached their goal */
    float settled_t;   /* +0xaf74: seconds settled */
    float raised_t;    /* +0xaf7c: seconds raised but still turning */
    /* The gun aiming (CBattleOke::UpdateTurret, FUN_088509bc): the weight of the
     * aiming turns (+0xb108, 0..1), each mount's pitch and yaw (+0xa324 / +0xa328 in
     * each 0x80 slot) and the turret's yaw (+0xaf70), radians. */
    float aim_w;
    float mount_turn[6][2];
    float turret_turn;
    /* A launcher's (ability 9) extra slot: each trigger moves up to 4 rounds into it
     * (FUN_08848a68), and it shoots them all at once. Slot 4, or 5 on body 35 while
     * slot 4 has nothing waiting. */
    int pod_slot, pod_rounds, pod_weapon;
    float sight_hold;  /* +0x18: seconds Move Reticle holds off the tracker */
    float last_x, last_y, vel_x, vel_y; /* for the target's velocity (FUN_0883f648) */
    /* +0xaf90: the place (+0x70) at the end of each of the last 10 game frames (x,
     * height, y; index +0xb0f0), and the velocity the lead uses (+0xaf80,
     * FUN_0883f648), averaged over them (FUN_08851d30's end) */
    float place_ring[10][3];
    int ring_i;
    float lead_v[3];
    /* Manual control (CBattleScene::ControllerSet FUN_0885f244): an OKE whose program
     * has a manual chip (FUN_089ee26c) gets the pad (+0xb500). Button Input latches the
     * buttons into +0xb504: the previous and current state and whether it was read. */
    bool manual;
    int8_t pad_port;   /* Network Play (net_pads): the player port whose pad it reads */
    uint32_t btn_prev, btn_cur;
    bool btn_valid;
    /* Melee (CBattleOke +0xa5c0, 0x50 a segment): each ATTACK segment's ends in the
     * field (x, height, y) this collision frame and the last (FUN_0883a5ac), and
     * whether 0x20a has it armed (+0x40). */
    float seg[OKE_ATTACKS][2][3], seg_prev[OKE_ATTACKS][2][3];
    bool seg_ok[OKE_ATTACKS], seg_on[OKE_ATTACKS];
    /* Destruction (FUN_08851d30): damage past 0 HP (+0xa090), the seconds of part
     * bursts left (+0xa094, < 0 not started), and whether the final blast went off. */
    int overkill;
    float wreck_left;
    bool wrecked;
    int melee_hits;
    float home_t;      /* +0xb110: seconds the attack has been turning to its target */
    /* Auto Rotate's running mode (FUN_08847064 / FUN_088503e4): on (+0xb118), its cone's
     * half width and direction in degrees (+0xb124 / +0xb128, port heading sense), and
     * whether it started the turn script that is playing (+0xb11c). */
    bool auto_rot, auto_turning;
    float auto_half, auto_dir;
    int attack_target; /* +0x9f78: the enemy Attack picked, -1 none */
    /* --debug-actions: the action chips run this frame, and what was last printed */
    char dbg[192];
    int dbg_len, dbg_script, dbg_pc, dbg_queue, dbg_segs;
    int dbg_attack; /* the attack script being traced, -1 none */
    float dbg_attack_x, dbg_attack_y, dbg_attack_heading, dbg_attack_top, dbg_attack_t0;
    /* The knock-down ragdoll (CRagdoll at +0x20e0, ragdoll.c): rag_ok once it is set
     * up (FUN_08a3a5fc), rag_on while it throws the body (+0xb6ac = 2). Only flyers
     * (movement type 4) use it so far; the others keep the stand-in fall. */
    bool rag_ok, rag_on;
    Ragdoll rag;
} Oke;

typedef struct Shot {
    bool live;
    int owner;
    float x, y, vx, vy;
    float drag, min_speed;    /* ballistic bullets slow by drag/s down to min_speed */
    float age, falloff_after; /* attack fades after this many seconds */
    int attack, heat, flags;  /* the hit record CBattleBulletManager passes on */
    /* A mine (CBattleDispenser): its dispenser row, volleys left, the volley timer,
     * the 30 Hz clock it steps on; aerial mines hover out of reach. */
    int mine, rounds;
    float cool, clock;
    bool hover;
    int from;                 /* the OKE that fired it (Battle.oke index) */
    int bullet;               /* its bullet row (the sounds and effects), -1 none */
    bool melee;               /* an attack segment's hit record (+0x18 = 1) */
    /* Its height in the world (the same frame as the ground's height, Battle.ground)
     * and its change per second: the game's bullets fly straight in 3D
     * (CBattleBulletManager FUN_088125e0), so over a hill a shot doesn't rise with
     * the ground, and it ends where it meets the ground (FUN_0881086c). A gun's shot
     * starts at the muzzle (FUN_08851d30) and heads for the aim point's height. Hits
     * on OKEs are still found in the field plane. */
    float z, vz;
    /* A ballistic bullet's fall (units/s^2): its +0x30 x the bullet gravity scale,
     * taken off vz each step (FUN_088125e0). 0 for most bullets. */
    float fall;
    /* The flight the bullet table (0x08c69c74, finished by FUN_08814920) gives it:
     * speed gained a second along its flight up to max_speed (+0x14, +0x8), the turn
     * towards its target (+0x20, radians a second) and, for those that turn, the
     * fuse (+0x1c seconds). `target` is the OKE it was aimed at, -1 none. */
    float accel, max_speed, turn, fuse;
    int target;
    /* A bullet that splits (FUN_08811580, its row of 0x08c69408 names a child):
     * when, in seconds of age (3.4e38 not by time). */
    float split_at;
    uint32_t serial; /* counts up for every new bullet (the renderer's smoke follows it) */
    /* An aerial mine (CBattleDispenser, +0x18 = 14; FUN_088167a8): the height it
     * climbs to and holds (+0xd0) and whether it has got there (+0xb0 1). */
    float hover_z;
    bool hovering;
    /* A mine's turn (its matrix +0x60): its x, y and z axes in the field (x, height, y).
     * Never turned at the launch; only a ground mine turns: it rolls, and a landed one
     * stands on the slope. */
    float mine_ax[3][3];
    /* A ground mine (+0x18 = 13): its state (+0xb0: 0 thrown, 1 down, 3 kicked by its
     * owner), whether it has jumped or popped up (+0xf0) and its push along the
     * ground towards its target (+0xe0, units a frame each second; z up). */
    int mstate;
    bool jumped;
    float push_x, push_y, push_z;
    /* A turning bullet whose target runs Interference (option 1): the time to its
     * next jittered aim (+0x1ac). */
    float jam_left;
    bool deflected; /* bent by a Projectile Deflector or a Sonic Blaster wave */
    /* Distance flown not yet covered by trail effects (bullet +0x1a0): a Sonic
     * Blaster wave or a fresh Flying Decoy leaves effects along its path. */
    float trail;
    bool fog_open; /* a Jamming Fog that has let its cloud go (+0x190 = 1) */
    /* Bullets 0x43 / 0x44 (Earthquake's and Polar Bear's children): the mine they
     * home on (+0x1c0, here its Shot.serial; 0 none). */
    uint32_t home_mine;
    int stun; /* the hit record's +0xc (bullet row word 3): the stun rate with flag 4 */
    int target_part; /* +0x1ac: the shooter's sight location (+0x9f80) on `target`, -1 the body */
    uint32_t mine_id; /* a mine's number (+0xb4), counted up from 0 */
    /* Which way it points (its matrix's third row, +0x50; field x, height, y): the way
     * it was launched, turned only by its own homing or a deflector. A falling bullet's
     * nose doesn't follow its flight. 0 until its first frame: as it flies. */
    float nose[3];
} Shot;

/* The game's effect calls (CEffectMgr::Play, FUN_08b0fe5c): which of the battle's
 * effects (the list at 0x08c7b204, effect/ef_*.gmo) plays where, and for the ones
 * placed by a matrix the direction its +z points (a muzzle's or a bullet's flight).
 * battle.c draws them. */
enum {
    FX_MELEE_HIT = 0x07,  /* ef_dm00, an attack segment's hit (Collision, FUN_08865a2c) */
    FX_PART_BURST = 0x12, /* ef_exp00 (FUN_08842fa4) */
    FX_BLAST = 0x2d,      /* ef_exp03, the final blast (FUN_0884c24c) */
};
/* Why a shot ended, for Battle.shot_end. */
enum {
    SHOT_END_OKE = 1, /* hit an OKE (FUN_0881062c) */
    SHOT_END_GROUND,  /* met the ground (FUN_0881086c) */
    SHOT_END_SPLIT,   /* split into its children (FUN_08811580) */
    SHOT_END_FUSE,    /* a turning bullet's fuse ran out (+0x1c) */
    SHOT_END_FIELD,   /* 500 units from the centre */
    SHOT_END_MINE,    /* a mine spent its volleys or went off */
    SHOT_END_WAVE,    /* a Sonic Blaster wave (bullet 0x2c) swept it away */
    SHOT_END_SCENERY, /* hit a scenery object's box (FUN_08813fa4 hit kind 2) */
};
/* 21 sparks every 4 frames for each stunned OKE, and the smoke lives 45 frames: 128
 * lost the oldest of them. */
#define MAX_FX 512
/* A burning OKE's flames (FUN_08851d30): effect 0x21 (ef_fir01) every 0.1 s. */
#define BURN_FX 0x21
/* A stunned or damaged body's effects (FUN_08851d30, body_effects): sparks (ef_spk00,
 * its motion lasts 4 frames), flame (ef_fsp00) and smoke (ef_smk01). */
#define SPARK_FX 0x1f
#define SPARK_LENGTH (4.0f / 30.0f)
#define FLAME_FX 0x1e
#define PART_SMOKE_FX 0x23
/* The dust of moving bodies (FUN_08851d30, body_dust): a hovering body's quick move
 * (ef_dst03), and a cloud every 5 units (ef_dst04). */
#define DASH_DUST_FX 0x29
#define WAY_DUST_FX 0x2a
/* A mine's launch smoke (FUN_088167a8): effect 0x22, 1.5 s life, half size. */
#define MINE_SMOKE_FX 0x22
#define MINE_SMOKE_LIFE 1.5f
#define MINE_SMOKE_SCALE 0.5f
typedef struct BattleFx {
    bool live;
    int effect;    /* the game's effect number */
    float x, h, y; /* field point and height */
    float dir[3];  /* field x, height, y; all 0 when it has none */
    float age;
    /* Play's velocity (effect +0x60, field x, height, y; moved each frame by
     * FUN_08b10fa0), its life in seconds (Play's first argument, +0x50; 0 here means
     * until its motion ends) and a size (0 means 1). */
    float vel[3];
    float life, scale;
    float wide, tall; /* its size across and up alone (0 means 1) */
    float fall; /* Play's second vector (+0x70), here always straight down: units/s/s */
    /* The OKE it follows, + 1 (0: none): the landing dust is moved to the OKE's
     * place each frame while it plays (FUN_08851d30 -> FUN_08b10514). */
    int follow;
    /* The OKE (+ 1; 0 none) whose model also gets the effect's light: a gun's muzzle
     * flash (FUN_0884cc40 -> CEffectLightUser::Play on the shooter's +0xf0). For the
     * renderer only (battle.c oke_light_update). */
    int light_oke;
} BattleFx;

/* A part that broke (FUN_088412b0: its "_b" twin is drawn from then on and three
 * pieces fly off) or, with bone -1, a wreck flying apart into its parts
 * (CFragmentMgr FUN_088f13dc at the end of CBattleOke::Explosion). For the renderer
 * only; `dir` (field x, height, y) is the push the pieces get half of. */
#define MAX_BREAKS 32
/* COkeDamageHistory (the scene's, FUN_089ececc): every HP loss of one battle update,
 * as FUN_0883d7f4 adds it (FUN_089ecf80): the OKE that lost it (+0, the OKE's index
 * +0x9f70), the attacker (+4: the hit record's +0x14, -1 for losses without one:
 * overheating, the wall, the self-destruct) and the amount (+8). Cleared at the start
 * of each update (FUN_088689c8 -> FUN_089ecf34); at most 256. The HUD's HIT / DAMAGE
 * list reads it (battle_damage_list.c). */
#define MAX_DAMAGE_LOG 256
typedef struct BattleDamage {
    int victim, attacker, amount;
} BattleDamage;
typedef struct BattleBreak {
    int oke, bone;
    float dir[3];
    /* A scenery object that broke (oke -1): its index and the state whose boxes
     * throw the rubble (FUN_088f0408 -> FUN_088f18b4); -1 for an OKE's break. */
    int scenery, state;
    /* A mine's pieces (oke -1, scenery -2; FUN_088f04a8 from CBattleDispenser::Update):
     * `pieces` of them at the field point `at` (x, height, y), with no velocity of
     * their own; `hop` throws them across the ground (the call's last argument). */
    int pieces;
    int hop; /* int, not bool: no padding in the hashed Battle */
    float at[3];
} BattleBreak;

/* The stage's scenery as solid, breakable objects (CStageObject, 0x7c bytes, in
 * CStageObjectMngr at CBattleScene +0x6588: the nature list, then the built map's
 * pieces). Each state has its own boxes (land/mapNN/..._n.bbx intact, _d.bbx broken:
 * a centre and a full size in the model's space, turned by `yaw`). */
#define MAX_SCENERY 256
#define SCENERY_BOXES 8
typedef struct SceneryBox {
    float c[3], size[3]; /* model space: x, up, z */
    float yaw;
} SceneryBox;

typedef struct Scenery {
    float x, y;     /* field point */
    float ground;   /* the ground's height there (the model's origin) */
    float turn;     /* radians about the vertical, as sceGumRotateY takes it */
    int model;      /* the renderer's model slot */
    int state;      /* +0x64: 0 intact, 1 broken, 2 gone */
    bool breakable; /* +0x68: the model has a broken part (FUN_08aac600) */
    /* the box file's first extra word (FUN_08aac27c): set, the object breaks with
     * sound 0x34; clear, it blows up (FUN_0886150c) */
    bool quiet[2];
    int hp, hp_max; /* +0x70 / +0x6c */
    int n_box[2];
    SceneryBox box[2][SCENERY_BOXES];
    float bounds[6]; /* the model's bounding box: min x y z, max x y z (all 0: not known) */
} Scenery;

typedef struct Battle {
    Oke oke[MAX_OKES];
    int count;        /* OKEs in oke[]; 0 at start means the 1-on-1 oke[0] vs oke[1] */
    Shot shots[MAX_SHOTS];
    float time;
    float time_limit; /* seconds; 0 means TIME_LIMIT */
    float map_size;   /* metres, 180-540 (CBattleParam +4); 0 means 540 */
    /* CBattleParam +0x10 (scene +0xd4bac): the barricade round the map, 0 none, 1 a
     * wall (effect 0x2e ef_wal00 where an OKE meets it), 2 a damaging one (0x2f
     * ef_wal01, 50 HP a frame). */
    int barricade;
    float off_map_limit; /* CBattleParam +0xc: seconds an OKE may be off the map; 0 means 1 */
    float gravity;    /* the stage's (terrain_gravity); 0 means 117.6 */
    /* CBattleBulletManager +0x91234: the scale of the bullets' gravity (+0x30); 1,
     * or 0x08bca57c's value (15) on a stage of gravity kind 2; 0 means 1. Above 1 every
     * bullet is ballistic from the start (FUN_08811940). */
    float bullet_gravity;
    bool gravity_kind2; /* the stage's CStageSetup gravity kind is 2 (FUN_0885fcd4) */
    /* CBattleScene +0xd4ba4: the stage's radiation cooling (terrain_radiation), taken
     * off every OKE's heat each frame with its own cooling (FUN_0883ef08 +0xb15c). */
    int radiation;
    float land_top; /* CBattleScene +0xd4b84: the land's highest point (flyers start 10 over it) */
    /* CBattleScene +0xd4b88, the visibility: 500 at the start (FUN_08868e24), every
     * OKE's search range each frame (FUN_08820a14 -> +0x9f8c); an open Jamming Fog
     * takes 10 off it a frame down to 50 (FUN_088614d0), and it comes back by
     * visibility_rate a second up to 500 (FUN_088689c8). The fog's colour and near
     * distance follow it (FUN_08864650, battle.c). */
    float visibility, visibility_rate;
    int tick;
    uint32_t rng;
    uint32_t shot_serial; /* the last Shot.serial handed out */
    uint32_t mine_next, mine_frames; /* the next mine's number (manager +0x11174) and the frames run (+0x11178) */
    float mine_box[10][6]; /* each kind of mine's model bounds, min and max (battle_mine_bounds); 0 none */
    int result; /* -1 running, 0 you win, 1 you lose, 2 draw */
    PgChipHistory *history[MAX_OKES]; /* optional: chip results per OKE, for tracing */
    /* optional: sound effect `se` (a row of the SE table) at field point x, y; `oke`
     * is the OKE the sound moves with (the game keeps a pointer to its place), -1 none */
    void (*sound)(void *user, int se, int oke, float x, float y);
    void *sound_user;
    /* optional: the ground's height at field point x, y (battle.c: the map's terrain);
     * without it the ground is flat at 0 */
    float (*ground)(void *user, float x, float y);
    void *ground_user;
    /* optional: the field's own land alone, with ground_user: what bullets meet; without
     * it the ground */
    float (*land)(void *user, float x, float y);
    /* optional: the ground's up direction there (field x, height, field y; unit
     * length; FUN_08860018), with ground_user; without it straight up */
    void (*ground_normal)(void *user, float x, float y, float n[3]);
    /* optional: told when a shot ends and why (SHOT_END_*), before its slot is reused
     * (the weapon sweep test counts hits and ground hits by it) */
    void (*shot_end)(void *user, const Shot *s, int why);
    void *shot_end_user;
    /* The pad as the manual chips read it (FUN_08b0e36c): held PSP_CTRL_* buttons and
     * the stick without a dead zone (0x80 centred). Set before each step. */
    uint32_t pad_buttons;
    uint8_t pad_lx, pad_ly;
    /* Network Play (CBattleScene::ControllerSetup4NetworkPlay FUN_088656cc): a pad
     * per player port; with net_pads a manual OKE reads its pad_port's, not the above. */
    bool net_pads;
    uint32_t port_buttons[6];
    uint8_t port_lx[6], port_ly[6];
    int manual_count; /* OKEs given the pad */
    float collide_clock; /* CBattleScene::Collision runs once a 30 Hz frame */
    float shot_clock;    /* the bullets run once a 30 Hz frame (FUN_088125e0) */
    BattleFx fx[MAX_FX];
    uint32_t fx_rng; /* body_effects' random numbers: they decide nothing but looks */
    int fx_next;
    /* The OKE manager's counter channels (+0x38 + team * 0x20): 8 a side, written by
     * Send Counter and read by Receive Counter (FUN_0881f9b8 / FUN_0881f9d0). */
    int32_t channel[2][PGCOUNTER_COUNT];
    /* Change Camera View's last request (the camera manager at scene +0xd4800,
     * FUN_0886a4b8): the mode (0-6, -1 none), its b3 and the OKE that asked. The
     * battle camera in battle.c has only its pursue view, so nothing reads it yet. */
    int camera_mode, camera_b3, camera_from;
    /* CBattleParam's rules (0 = the game's defaults): the condition (+0, FUN_0887e210:
     * 0 Durability Left %, 1 Remaining OKEs, 2 OKEs & Durability, 3 Defeat Leader,
     * 4 Destroy Enemy OKEs (lessons, missions, the arena), 5 the same with a draw when
     * both teams are gone, 6 Ally Survival)
     * and the damage switches turned off (+0x18 + 4 i, FUN_0887e260: 0 Knock Down,
     * 1 Weapon Dam., 2 Armor Dam., 3 Obst. Dam.). */
    int condition;
    bool damage_off[4];
    /* CBattleParam +0x14 = 1 (FUN_08819478, the Ally Survival missions): a destroyed
     * enemy comes back, one every 30 s, or at once when none is left; enemy_wait is
     * the time to the next one (FUN_08820a14, the OKE manager's +0x8c). */
    bool enemies_return;
    float enemy_wait;
    /* Defeat Leader: when each side's leader (member 0) was destroyed, in battle
     * seconds; -1 while it stands (CBattleScene +0xd4b94, FUN_0885fc20). */
    float leader_down[2];
    /* CBattleScene +0xd4b8c: seconds the judge has found the battle over; the battle
     * goes on (the last wreck blows up, the lights dim from 1 s) and ends after 2 s.
     * Read it to dim the stage: battle_end_fade. */
    float over_t;
    BattleBreak breaks[MAX_BREAKS]; /* a ring: entry n % MAX_BREAKS */
    int break_next;                 /* breaks so far */
    /* The stage's scenery (battle.c fills it after battle_sim_start, by
     * battle_scenery_add). Bullets and mines meet its boxes, and it breaks. */
    Scenery scenery[MAX_SCENERY];
    int n_scenery;
    BattleDamage dmg_log[MAX_DAMAGE_LOG]; /* this step's HP losses */
    int n_dmg_log;
} Battle;

/* Adds a scenery object at field point x, y (ground height `ground`, turned `turn`
 * radians), with its intact (state 0) and broken (state 1) boxes and the box files'
 * first extra words. `breakable`: the model has a broken part. Its HP is the volume
 * of the intact boxes, 50-1200 (FUN_08aab080). Returns its index or -1. */
int battle_scenery_add(Battle *b, float x, float y, float ground, float turn, int model, bool breakable,
                       const SceneryBox *intact, int n_intact, bool quiet_intact, const SceneryBox *broken,
                       int n_broken, bool quiet_broken);
/* A point along the sight keeps its pitch within 89.5 degrees (FUN_0883b3e8). */
float battle_sight_pitch(float pitch);
void battle_sight_point(const Oke *o, float out[3]);
/* The bounds of mine kind `disp`'s model (min x y z, max x y z): its contact box, and how
 * far apart two mines keep. Set before battle_sim_start; without them a mine is a 1-unit
 * ball and mines don't push each other. */
void battle_mine_bounds(Battle *b, int disp, const float box[6]);
/* Object i's model bounds (model space, min x y z, max x y z): the Collision only tests
 * the object against bodies whose bounds meet them, and Scan for Obstacles looks for
 * their corners too when the OKE is close. */
void battle_scenery_bounds(Battle *b, int i, const float box[6]);
/* The scenery object whose current boxes hold field point x, y at height z (absolute),
 * or -1. Gone objects (state 2) have none. */
int battle_scenery_at(const Battle *b, float x, float y, float z);
/* The first standing object whose box overlaps the box at field point c (x, height,
 * y; heights absolute) with unit axes ax (x, height, y each) and half sizes h, or -1:
 * the Collision's test of a flying fragment (battle.c's debris). `whole`, when given, is the box
 * (low, high corner) round all the fragment's boxes in its own frame, for the first check. */
int battle_scenery_touch(const Battle *b, const float c[3], const float ax[3][3], const float h[3],
                         const float whole[6]);
/* A hit of `damage` on object i (FUN_08aac39c), breaking it at 0 HP as a bullet does
 * (rubble, blast or sound 0x34, next state). True when it broke. */
bool battle_scenery_strike(Battle *b, int i, int damage);
/* The first OKE not yet blown up with a hit box that overlaps that box (same frame
 * as battle_scenery_touch), its box in *box, or -1. */
int battle_oke_touch(Battle *b, const float c[3], const float ax[3][3], const float h[3], const float whole[6],
                     int *box);
/* A flying fragment's hit of `damage` on OKE i's box `box`, moving at vel (x, height, y). */
void battle_fragment_hit(Battle *b, int i, int box, int damage, const float vel[3]);

/* HP as the chips and the HUD see it: 0-100 (FUN_0883d774 + FUN_0883fc04). */
int oke_hp_percent(const Oke *o);
/* In play (+0xb6a8) with hit points left. */
static inline bool oke_alive(const Oke *o) { return o->hp > 0 && !o->wrecked; }
int oke_heat_percent(const Oke *o);
int oke_energy_percent(const Oke *o); /* FUN_0883da1c x 100, rounded as FUN_0883fc04 */

/* Places the teams on their formation spots and sets up the interpreters. Before it,
 * fill b->oke[0..count-1] with .rec, .side, .member and .spot (or leave count 0 with
 * the two records in oke[0] (you) and oke[1]). */
void battle_sim_start(Battle *b, uint32_t seed);

/* Defeat Leader: the side's leader (member 0) stands. */
bool battle_leader_alive(const Battle *b, int side);
/* OKEs of a side the judge still counts (FUN_0881f908: updated, +0xb6a8; an OKE
 * drops out at its final blast, not at 0 HP). */
int battle_team_standing(const Battle *b, int side);
/* The battle-end dimming (FUN_088689c8): 1, then from 1 s after the judge found the
 * battle over down to 0 at 2 s; the stage's lights are scaled by f x 0.8 + 0.2. */
/* The engine's sound of OKE `o` (FUN_0884fa9c, FUN_0884df08): the SE table row that
 * loops while it runs, or -1, and its pitch bend (0.25 while a dash script pushes the
 * body, FUN_089f2a34). */
int oke_engine_sound(const Oke *o, float *bend);
float battle_end_fade(const Battle *b);
/* The winner by b->condition: 0 you, 1 the enemy, 2 a draw. */
int battle_decide(const Battle *b);
/* A team's live OKEs (CBattleOkeMngr FUN_0881f908) and its durability: the members'
 * HP percentages averaged, destroyed ones as 0. */
int battle_team_alive(const Battle *b, int side);
int battle_team_percent(const Battle *b, int side);

/* The battle's length: b->time_limit, or TIME_LIMIT when that's unset. */
float battle_time_limit(const Battle *b);

/* One step of dt seconds. Sets b->result once the battle is over. */
void battle_sim_step(Battle *b, float dt);
float battle_map_size(const Battle *b); /* CBattleParam +4, as it stands (540 if unset) */

/* The per-CPU chip speed (FUN_08856704) and PGCHIP::CRange step -> distance
 * (FUN_089fc37c), both from tables read out of the EBOOT at run time. */
int battle_chip_speed(int cpu_part);
/* The stun time for a CPU part at a rate and a random number (FUN_0883de64). */
float battle_stun_time(int cpu, int rate, uint32_t random);

/* Where OKE `target` is aimed at (FUN_0883e2c4): its BODYBONE bone's hit boxes, or with
 * `part` 0-4 (a sight location) that weapon mount's while a weapon is fitted and the part
 * has HP. World x, height, y. False when there is no such live OKE. */
bool battle_bone_place(const Oke *e, int bone, float out[3]);
/* Test accessor: one game frame of the lead's averaged velocity (Oke.lead_v). */
void battle_lead_velocity_frame(Oke *o);
/* A hit reaction plays (scripts 0x57-0x60; a knocked-down body isn't one). */
bool oke_flinching(const Oke *o);
/* The speed a weapon's lead reckons with (FUN_08856528), for the tests. */
float battle_weapon_speed(int weapon);
bool battle_aim_point(const Battle *b, int target, int part, float out[3]);
/* The HUD gun sight (CIndicatorMarker FUN_089063f0 via FUN_0883c5a4): false while no
 * weapon is asked for. sight: the sight's own point (FUN_0883b3e8: the OKE's place, the
 * sight's yaw and pitch, its distance), as field x, height (as ground_at), field y; *dot_on and dot:
 * the second mark where the held weapon's muzzle points at that distance (not for a
 * launcher). */
bool battle_gun_sight(const Oke *o, float sight[3], bool *dot_on, float dot[3]);
/* Tests only: the direction (field x, height, y; unit) a gun in `slot` would shoot
 * now towards the point (tx, ty, height tz over the ground there), as fire_at takes
 * it (FUN_08851d30: the mount's axis, turned by at most the body's angle, then the
 * fire setting's spread). False where the port aims at the point instead. */
bool battle_gun_shot_dir(Oke *o, int slot, float tx, float ty, float tz, float dir[3]);
int battle_range_distance(int step);

/* For the HUD (CIndicatorAction, CIndicatorWeapon):
 * - oke_speed_kmh: the speed in km/h, rounded (FUN_0883e244 x 3.6);
 * - oke_weapon_slots: the body's weapon slots (body table +0x18, FUN_089ed784);
 * - oke_weapon_lost: the slot's mount bone has broken off (FUN_0883dd78);
 * - oke_weapon_ammo_max: the card's ammunition for the slot (hardware +0x26c, FUN_089ed3a8);
 * - oke_option_uses_max: an option part's uses (0x08bd5fe0, FUN_0885685c). */
int oke_speed_kmh(const Oke *o);
int oke_weapon_slots(const Oke *o);
bool oke_weapon_lost(const Oke *o, int slot);
int oke_weapon_ammo_max(const Oke *o, int slot);
int oke_option_uses_max(int part);

/* The box round all of the OKE's hit boxes this frame (CBattleOke +0xb164,
 * FUN_0883f7e0: each BBOX2 box on its bone, the box round them all, with the game's
 * own sizes for tilted boxes), in the field
 * frame: x, height over the ground, y. Without a skeleton: a 12-unit column as tall
 * as the body. Used by the lock-on reticle (CIndicatorMarker, FUN_089063f0). */
void oke_bounds(const Oke *o, float lo[3], float hi[3]);
void oke_axes(const Oke *o, float ax[3][3]); /* left, up, ahead in the field (x, height, y) */

/* Two upright boxes meet (FUN_08b0c8bc), the Collision's first test of every pair. */
bool battle_bounds_meet(const float alo[3], const float ahi[3], const float blo[3], const float bhi[3]);

/* How far the OKE moved this 30 Hz frame (+0xb030, FUN_088407a0: its place after the
 * physics less before): x, height, y. The glide and the step on planted feet together;
 * a slope's part of the height is left out. */
void oke_frame_move(const Oke *o, float out[3]);

/* The barricade's push back in (FUN_0883f688 with 1): 600, plus 30 x 30 x the
 * OKE's move this 30 Hz frame along the wall's inward normal when that is outward
 * (negative). The port's wall_frame adds it to the knock-back. */
float battle_wall_push(float move_in);

/* The bullet models (CBulletModelManager's 61, names at 0x08c7a498) the battle draws
 * for a live shot: a bullet's head and second model from its row of 0x08bca59c
 * (+0, +4; CBattleBulletManager's draw FUN_0881026c), a mine's from its dispenser
 * row of 0x08bcb8dc (+0; CBattleDispenser FUN_08815948 / FUN_088167a8). Fills
 * out[0..1] with -1 for none and returns how many it named. battle.c draws by it. */
#define BATTLE_BULLET_ROWS 77   /* bullet rows 0-76; 77 means none */
#define BATTLE_BULLET_MODELS 61 /* models 0-60; 61 (0x3d) means none */
int battle_shot_models(const Shot *s, int out[2]);

#endif
