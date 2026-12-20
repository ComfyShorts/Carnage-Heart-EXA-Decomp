/* The knock-down ragdoll (CRagdoll, the object at CBattleOke +0x20e0; functions
 * 0x08a37184-0x08a3e4xx). See docs/battle.md ("Knock-down ragdoll") for what is
 * ported and what isn't.
 *
 * Frames: the ragdoll works in the game's world frame, which is the port's field
 * frame with the height as the second axis: (field x, height, field y). The
 * skeleton's own frame is the body frame of oke_script.h (x left, y up, z forward).
 *
 * The whole body is one rigid body (R +0x62f0) thrown, turned and pulled down by
 * gravity; each bone below the root is a part that swings in its joint, inside the
 * bone's turn limits, from the forces of the first step and of ground contacts. */
#ifndef GAME_RAGDOLL_H
#define GAME_RAGDOLL_H

#include <stdbool.h>
#include <stdint.h>

#include "oke_script.h"

#define RAG_PARTS OKE_BONES /* the game allows 32 (PARTS_MAX); the port's skeletons stop at 24 */
#define RAG_BOXES OKE_BOXES

/* The rigid body record the game uses twice: for the whole body (R +0x62f0) and for
 * each part (part +0x2f0, the same layout). */
typedef struct RagRigid {
    float com[3];          /* +0x00: centre of mass in its own frame */
    float mass, vol;       /* +0x10 / +0x14 */
    float I[9], Iinv[9];   /* +0x18 / +0x3c: inertia and its inverse (3x3, columns) */
    float pos[3];          /* +0x60 */
    float q[4];            /* +0x70: (x, y, z, w) */
    float vel[3];          /* +0x80 */
    float spin[3];         /* +0x90 (radians a second) */
    float Iw[9], Iwinv[9]; /* +0xa0 / +0xc4: the inertia turned into the world */
    float comw[3];         /* +0xf0 */
    float m[16];           /* +0x100: the world matrix (4 columns of 4) */
    float force[3];        /* +0x140 */
    float torque[3];       /* +0x150 */
    float dspin[3];        /* +0x1b0: the last spin step (FUN_08a37fc4) */
} RagRigid;

typedef struct RagPart {
    int parent;      /* +0x4c4 */
    uint32_t flags;  /* +0x4c8: 1 matrix to rebuild, 2 touched the ground, 4 had a contact,
                      * 8 Y can't turn, 0x10 Z can't, 0x20 X can't (both limits 0) */
    int n_box, box[4]; /* +0x4c0 / +0x4b0 */
    float t[3];      /* +0x2a0: place in the parent's frame (the root: in the world) */
    float pivot[3];  /* the skeleton bone's own place (+0x30, FUN_08a6ae18), which the start reads into t again */
    float q[4];      /* +0x2b0: turn in the parent's frame */
    float lmin[3], lmax[3]; /* +0x2c0 / +0x2cc: the bone's turn limits (PARTS2) */
    float jw[3];     /* +0x2e0: the joint's turn speeds about x, y, z */
    RagRigid r;      /* +0x2f0: pos / q are the world place and turn, m the world matrix */
    float fsum[3], tsum[3];     /* +0x450 / +0x460: what the children pass up */
    float flocal[3], tlocal[3]; /* +0x470 / +0x480: this step's force along the arm and torque, in the part's frame */
    float jvec[3];   /* +0x490: the joint's turn speed as a vector */
} RagPart;

typedef struct RagBox {
    int bone;
    float corner[8][3]; /* +0x4aa0: in the bone's frame */
    float size[3];      /* +0x4b20 */
    float c[3];         /* +0x4b30 */
    float cw[3];        /* +0x4b40: centre in the world (FUN_08a38f7c) */
    float mass, vol;    /* +0x4b50 / +0x4b54 */
} RagBox;

typedef struct Ragdoll {
    float place[3];  /* R +0: the root bone's place (CBattleOke +0x70 while down) */
    float q[4];      /* R +0x10: the body's turn (+0x80); identity while down, the facing after */
    float vel[3];    /* R +0x20 */
    float spin[3];   /* R +0x30 */
    OkeSkel pose;    /* R +0x40: the pose it shows (root offset 0, bone 0 = the body's turn) */
    int n_parts, n_boxes;
    RagPart part[RAG_PARTS];
    RagBox box[RAG_BOXES];
    RagRigid b;      /* R +0x62f0: the whole body */
    float depth;     /* +0x64e0 */
    int kind, body;  /* +0x64e4 movement type (FUN_089ee008), +0x64e8 body */
    uint32_t flags;  /* +0x64ec: 1 running, 2 contacts, 4 first step, 8 counting down_t,
                      * 0x10 keep upright, 0x20 hover, 0x40, 0x80 sunk, 0x100, 0x200 falling
                      * flyer (hovers after the timer), 0x400 hard hit, 0x800 landed */
    int state;       /* +0x64f0: 3 (the constructor's; the only state the step runs in) */
    float gravity;   /* +0x64f8 (CBattleOke +0xb6b4) */
    float mass;      /* +0x64fc (FUN_089edebc, the card's weight) */
    float altitude;  /* +0x6500 (CBattleOke +0xb68c) */
    float time;      /* +0x6504 */
    float down_t;    /* +0x6508 */
    float timer;     /* +0x650c */
    int getup;       /* +0x6510: the script to stand up with (0x5f / 0x60) */
    float t6514;     /* +0x6514 */
    float impact;    /* +0x6518 */
    int land_level;  /* +0x651c: landing damage 0-5 this step */
    float push[3];   /* +0x6520: pushes from other OKEs this step */
    float ext[3], ext_c[3]; /* +0x74c0 / +0x74d0: the box round the body at the start */
} Ragdoll;

/* FUN_08a3a5fc: the parts from the skeleton (one a bone), the boxes, masses and
 * inertias. `gravity` +0xb6b4, `mass` the card's weight (oke_weight), `kind` the
 * movement type, `body` the body number. False without a skeleton or boxes. */
bool ragdoll_setup(Ragdoll *r, const OkeScripts *s, float gravity, float mass, int kind, int body);

/* Random numbers for the start: 16 bits a call (FUN_08b04788). */
typedef uint32_t (*RagRand)(void *user);

/* FUN_08a3b2a4 (CRagdoll::Start, from FUN_08843ce8). `altitude` +0xb68c, `fall` the
 * heavier fall (FUN_08843ce8's third argument == 1), `damage` the hit's, `dir` the
 * knock-back direction (FUN_08842a94, across the ground), `place` / `q` where the
 * body stands and its turn (body frame to world), `pose` its pose (root offset and
 * bone turns, as COkeMotion holds it). Takes three random numbers. */
void ragdoll_start(Ragdoll *r, float altitude, bool fall, int damage, const float dir[3], const float place[3],
                   const float q[4], const OkeSkel *pose, RagRand rnd, void *user);

/* FUN_08a38be0: one step of `dt` (the game's frame, 1/30 s). `powered`: energy is
 * left (FUN_0883da1c > 0), which the flyer's hover needs. The ground isn't handled
 * yet (FUN_08a3cbf4's corner contacts): see docs/battle.md. */
/* The ground for the corners' contacts: its height at world x, z and, with n, its
 * up direction there (FUN_0885ff0c / FUN_08860018). */
typedef struct RagGround {
    float (*height)(void *user, float x, float z, float n[3]);
    void *user;
} RagGround;

void ragdoll_step(Ragdoll *r, float dt, bool powered, const RagGround *g);

/* FUN_08a38690: settled (the running flag is off). */
bool ragdoll_settled(const Ragdoll *r);

/* FUN_08a38ae0: push the body away from a point (across the ground) next step. */
void ragdoll_push_from(Ragdoll *r, const float from[3], bool start);
/* FUN_08a38800: a hit on a downed body at `at` (world) along `dir` (unit). */
void ragdoll_hit(Ragdoll *r, const float at[3], int damage, const float dir[3]);
/* FUN_08a38a04: an impact at a point against a surface facing n (unit). */
void ragdoll_hit_plane(Ragdoll *r, const float at[3], const float n[3]);

/* The script to stand up with and the facing (R +0x10) once settled
 * (FUN_08a38724). */
int ragdoll_getup(const Ragdoll *r, float q[4]);

/* Quaternion helpers the battle shares: (x, y, z, w). */
void rag_quat_axis(float angle, const float axis[3], float out[4]); /* FUN_08b53a10 */
void rag_quat_rotate(const float q[4], const float v[3], float out[3]); /* FUN_08b538cc */

#endif
