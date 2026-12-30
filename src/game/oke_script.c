/* See oke_script.h. */
#include "oke_script.h"

#include <math.h>
#include "dmath.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "packfile.h"

#define DEG (3.14159265f / 180.0f)

#define OKE_FILE_TABLE 0x0041666Cu /* COkeFile: {txt, gmo, paints, count} per body */
#define SCRIPT_TYPES 0x003D293Cu   /* the layer each script plays in (0x08bd693c) */
#define OKE_ID_MAX 0x24

#define PUSH_SCALE 67.5f         /* 0x08bd6930 */
#define SPIN_SCALE 2.6179938f    /* 0x08cce2d0 (0x40278d36), radians */
#define GROUND_BRAKE 0.4f        /* FUN_0884df08: on the ground, no push active */
#define BRAKE_RATE 29.999998f    /* FUN_0884df08: the brake works as brake x this a second */
#define DRAG 0.3f                /* +0xb6f4 default (0x3e99999a) */
#define GRAVITY 117.6f           /* +0xb6b4 default (0x42eb3334), CStageSetup kind 0 */
#define GROUND_SNAP 0.3f         /* FUN_0884df08: ground this close below counts as touching */
#define SPIN_DRAG 1.0f           /* +0xb714 default */

static const OkeScripts *g_cache[OKE_ID_MAX + 1];
static bool g_tried[OKE_ID_MAX + 1];

static char *read_text(const char *path, long *size)
{
    static Pack pack;
    static int state; /* 0 untried, 1 open, -1 failed */
    if (state == 0)
        state = pack_open(&pack, "disc0:/PSP_GAME/USRDIR") < 0 ? -1 : 1;
    if (state < 0)
        return NULL;
    const PackEntry *e = pack_find(&pack, path);
    if (!e || e->is_dir)
        return NULL;
    char *buf = SDL_malloc((size_t)e->size + 1);
    long n = buf ? pack_read(&pack, e, buf, (size_t)e->size) : -1;
    if (n <= 0) {
        SDL_free(buf);
        return NULL;
    }
    buf[n] = 0;
    *size = n;
    return buf;
}

#define MAX_POSES 512

/* One keyword line of !BODY or !POSE; the values are on the next line. */
static void body_line(OkeScripts *s, int section, const char *key, int *rot, int *flag, int *mounts)
{
    if (section == 1 && !strcmp(key, "PARTS2")) {
        char *v = strtok(NULL, "\r\n");
        int parent, part;
        float p[3];
        float *l = s->n_bones < OKE_BONES ? &s->lim[s->n_bones][0][0] : NULL;
        if (v && l && dm_sscanf(v, "%d %d %f %f %f %f %f %f %f %f %f", &parent, &part, &p[0], &p[1], &p[2], &l[0], &l[1],
                             &l[2], &l[3], &l[4], &l[5]) >= 5) {
            s->parent[s->n_bones] = parent;
            memcpy(s->pivot[s->n_bones], p, sizeof p);
            s->n_bones++;
        }
    } else if (section == 1 && !strcmp(key, "TURRET")) {
        char *v = strtok(NULL, "\r\n");
        if (v)
            dm_sscanf(v, "%d", &s->turret);
    } else if (section == 1 && !strcmp(key, "BODYBONE")) {
        char *v = strtok(NULL, "\r\n");
        if (v)
            dm_sscanf(v, "%d", &s->body_bone);
    } else if (section == 1 && !strcmp(key, "BBOX2")) {
        char *v = strtok(NULL, "\r\n");
        OkeBox b;
        if (v && s->n_boxes < OKE_BOXES &&
            dm_sscanf(v, "%d %d %f %f %f %f %f %f", &b.bone, &b.cls, &b.c[0], &b.c[1], &b.c[2], &b.s[0], &b.s[1],
                   &b.s[2]) == 8)
            s->box[s->n_boxes++] = b;
    } else if (section == 1 && !strcmp(key, "WEAPON2")) {
        char *v = strtok(NULL, "\r\n");
        int bone, bone2 = -1;
        float f[6] = {0};
        if (v && *mounts < OKE_MOUNTS && dm_sscanf(v, "%d %d %f %f %f %f %f %f", &bone, &bone2, &f[0], &f[1], &f[2], &f[3],
                                                &f[4], &f[5]) >= 1) {
            memcpy(s->mount_ofs[*mounts], f, 3 * sizeof(float));
            memcpy(s->mount_spread[*mounts], f + 3, 3 * sizeof(float));
            s->mount_aim[*mounts] = bone2 >= 0 ? bone2 : bone;
            s->mount_bone[(*mounts)++] = bone;
        }
    } else if (section == 1 && !strcmp(key, "ATTACK")) {
        char *v = strtok(NULL, "\r\n");
        int bone;
        float p[6];
        if (v && s->n_attacks < OKE_ATTACKS) {
            int i = s->n_attacks++;
            s->attack_bone[i] = -1;
            if (dm_sscanf(v, "%d %f %f %f %f %f %f", &bone, &p[0], &p[1], &p[2], &p[3], &p[4], &p[5]) == 7 && bone >= 0) {
                s->attack_bone[i] = bone;
                memcpy(s->attack[i][0], p, 3 * sizeof(float));
                memcpy(s->attack[i][1], p + 3, 3 * sizeof(float));
            }
        }
    } else if (section == 1 && !strcmp(key, "EARTH")) {
        char *v = strtok(NULL, "\r\n");
        int bone;
        float x, y, z;
        if (v && dm_sscanf(v, "%d %f %f %f", &bone, &x, &y, &z) == 4 && bone >= 0) {
            if (y < s->ground)
                s->ground = y;
            if (s->n_feet < 4) {
                s->foot_bone[s->n_feet] = bone;
                s->foot[s->n_feet][0] = x, s->foot[s->n_feet][1] = y, s->foot[s->n_feet][2] = z;
                s->n_feet++;
            }
        }
    } else if (section == 2 && s->n_poses > 0 && !strcmp(key, "TRANSLATE")) {
        char *v = strtok(NULL, "\r\n");
        float *r = s->pose_root[s->n_poses - 1];
        if (v)
            dm_sscanf(v, "%f %f %f", &r[0], &r[1], &r[2]);
    } else if (section == 2 && s->n_poses > 0 && !strcmp(key, "ROTATE")) {
        char *v = strtok(NULL, "\r\n");
        if (v && *rot < OKE_BONES) {
            float *r = s->pose_rot[s->n_poses - 1][*rot];
            dm_sscanf(v, "%f %f %f", &r[0], &r[1], &r[2]);
        }
        (*rot)++;
    } else if (section == 2 && s->n_poses > 0 && !strcmp(key, "FLAG")) {
        /* FUN_0885abf4 -> COkePose::SetInvalidateBone (FUN_08a6bb3c), bone by bone */
        char *v = strtok(NULL, "\r\n");
        int f = 0;
        if (v && *flag < OKE_BONES && dm_sscanf(v, "%d", &f) == 1 && f != 0)
            s->pose_skip[s->n_poses - 1] |= 1u << *flag;
        (*flag)++;
    }
}

/* Bone frames as okemodel_draw builds them: translate to the pivot, then rotate
 * Y, X, Z (libgum post-multiplies). m[0..8] rotation (column-major), m[9..11]
 * translation. */
static void mat_mul(const float a[12], const float b[12], float out[12])
{
    float r[12];
    for (int c = 0; c < 3; c++)
        for (int row = 0; row < 3; row++)
            r[c * 3 + row] = a[0 * 3 + row] * b[c * 3 + 0] + a[1 * 3 + row] * b[c * 3 + 1] + a[2 * 3 + row] * b[c * 3 + 2];
    for (int row = 0; row < 3; row++)
        r[9 + row] = a[0 * 3 + row] * b[9] + a[1 * 3 + row] * b[10] + a[2 * 3 + row] * b[11] + a[9 + row];
    memcpy(out, r, sizeof r);
}

static void mat_rot(int axis, float a, float out[12])
{
    float c = cosf(a), s = sinf(a);
    memset(out, 0, 12 * sizeof(float));
    if (axis == 0) { /* X */
        out[0] = 1; out[4] = c; out[5] = s; out[7] = -s; out[8] = c;
    } else if (axis == 1) { /* Y */
        out[0] = c; out[2] = -s; out[4] = 1; out[6] = s; out[8] = c;
    } else { /* Z */
        out[0] = c; out[1] = s; out[3] = -s; out[4] = c; out[8] = 1;
    }
}

/* A rotation's 3x3 part (column-major, as mat_rot) to a quaternion (x, y, z, w). */
static void mat_quat(const float m[12], float q[4])
{
#define M(r, c) m[(c) * 3 + (r)]
    float t = M(0, 0) + M(1, 1) + M(2, 2);
    if (t > 0.0f) {
        float k = sqrtf(t + 1.0f) * 2.0f;
        q[3] = 0.25f * k;
        q[0] = (M(2, 1) - M(1, 2)) / k;
        q[1] = (M(0, 2) - M(2, 0)) / k;
        q[2] = (M(1, 0) - M(0, 1)) / k;
    } else if (M(0, 0) > M(1, 1) && M(0, 0) > M(2, 2)) {
        float k = sqrtf(1.0f + M(0, 0) - M(1, 1) - M(2, 2)) * 2.0f;
        q[3] = (M(2, 1) - M(1, 2)) / k;
        q[0] = 0.25f * k;
        q[1] = (M(0, 1) + M(1, 0)) / k;
        q[2] = (M(0, 2) + M(2, 0)) / k;
    } else if (M(1, 1) > M(2, 2)) {
        float k = sqrtf(1.0f + M(1, 1) - M(0, 0) - M(2, 2)) * 2.0f;
        q[3] = (M(0, 2) - M(2, 0)) / k;
        q[0] = (M(0, 1) + M(1, 0)) / k;
        q[1] = 0.25f * k;
        q[2] = (M(1, 2) + M(2, 1)) / k;
    } else {
        float k = sqrtf(1.0f + M(2, 2) - M(0, 0) - M(1, 1)) * 2.0f;
        q[3] = (M(1, 0) - M(0, 1)) / k;
        q[0] = (M(0, 2) + M(2, 0)) / k;
        q[1] = (M(1, 2) + M(2, 1)) / k;
        q[2] = 0.25f * k;
    }
#undef M
}

static void quat_mat(const float q[4], float m[12])
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y + z * w);     m[2] = 2 * (x * z - y * w);
    m[3] = 2 * (x * y - z * w);     m[4] = 1 - 2 * (x * x + z * z); m[5] = 2 * (y * z + x * w);
    m[6] = 2 * (x * z + y * w);     m[7] = 2 * (y * z - x * w);     m[8] = 1 - 2 * (x * x + y * y);
    m[9] = m[10] = m[11] = 0.0f;
}

void oke_skel_angles(const float a[3], float q[4]) /* Y, then X, then Z, as okemodel_draw turns */
{
    float m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}, r[12];
    mat_rot(1, a[1], r); mat_mul(m, r, m);
    mat_rot(0, a[0], r); mat_mul(m, r, m);
    mat_rot(2, a[2], r); mat_mul(m, r, m);
    mat_quat(m, q);
}

void oke_skel_pose(const OkeScripts *s, int pose, OkeSkel *out)
{
    memset(out, 0, sizeof *out);
    for (int b = 0; b < OKE_BONES; b++)
        out->q[b][3] = 1.0f;
    if (!s)
        return;
    if (pose < 0 || pose >= s->n_poses) {
        out->root[1] = -s->ground;
        return;
    }
    memcpy(out->root, s->pose_root[pose], sizeof out->root);
    for (int b = 0; b < s->n_bones; b++)
        oke_skel_angles(s->pose_rot[pose][b], out->q[b]);
}

static uint32_t pose_skip(const OkeScripts *s, int pose)
{
    return s && s->pose_skip && pose >= 0 && pose < s->n_poses ? s->pose_skip[pose] : 0u;
}

/* FUN_08a6b784: the root lerped, each bone's rotation interpolated (normalized,
 * along the shorter way). A bone the target pose leaves out (its FLAG, `skip`) keeps
 * a's rotation. */
static void skel_blend(const OkeSkel *a, const OkeSkel *b, float t, uint32_t skip, OkeSkel *out)
{
    float u = 1.0f - t;
    for (int i = 0; i < 3; i++)
        out->root[i] = a->root[i] * u + b->root[i] * t;
    for (int k = 0; k < OKE_BONES; k++) {
        const float *p = a->q[k], *q = b->q[k];
        if (skip & (1u << k)) {
            memmove(out->q[k], p, sizeof out->q[k]);
            continue;
        }
        float sign = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0.0f ? -1.0f : 1.0f, len = 0.0f;
        float r[4];
        for (int i = 0; i < 4; i++) {
            r[i] = p[i] * u + q[i] * sign * t;
            len += r[i] * r[i];
        }
        len = len > 1e-12f ? 1.0f / sqrtf(len) : 0.0f;
        for (int i = 0; i < 4; i++)
            out->q[k][i] = len > 0.0f ? r[i] * len : p[i];
    }
}

/* Bone frames as okemodel_draw builds them: translate to the pivot, then rotate. */
static void skel_frames(const OkeScripts *s, const OkeSkel *k, float frame[OKE_BONES][12])
{
    float root[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, k->root[0], k->root[1], k->root[2]};
    bool done[OKE_BONES] = {0};
    for (int pass = 0; pass < OKE_BONES; pass++)
        for (int b = 0; b < s->n_bones; b++) {
            int p = s->parent[b];
            if (done[b] || (p >= 0 && (p >= s->n_bones || !done[p])))
                continue;
            float local[12];
            quat_mat(k->q[b], local);
            memcpy(&local[9], s->pivot[b], 3 * sizeof(float));
            mat_mul(p >= 0 ? frame[p] : root, local, frame[b]);
            done[b] = true;
        }
}

static void bone_frames(const OkeScripts *s, int pose, float frame[OKE_BONES][12])
{
    OkeSkel k;
    oke_skel_pose(s, pose, &k);
    skel_frames(s, &k, frame);
}

static void apply(const float m[12], const float p[3], float out[3])
{
    for (int r = 0; r < 3; r++)
        out[r] = m[0 * 3 + r] * p[0] + m[1 * 3 + r] * p[1] + m[2 * 3 + r] * p[2] + m[9 + r];
}

/* A foot's point in the body frame with the body in `pose` (the EARTH point is in
 * its bone's frame). */
static void foot_at(const OkeScripts *s, const float frame[OKE_BONES][12], int i, float out[3])
{
    int b = s->foot_bone[i];
    if (b >= 0 && b < s->n_bones)
        apply(frame[b], s->foot[i], out);
    else
        memcpy(out, s->foot[i], 3 * sizeof(float));
}

float oke_body_height(const OkeScripts *s)
{
    if (!s || s->n_boxes <= 0)
        return 6.0f;
    float frame[OKE_BONES][12];
    bone_frames(s, 0, frame);
    float top = 0.0f, low = 1e9f;
    for (int i = 0; i < s->n_boxes; i++) {
        const OkeBox *b = &s->box[i];
        if (b->bone < 0 || b->bone >= s->n_bones)
            continue;
        for (int k = 0; k < 8; k++) {
            float c[3] = {b->c[0] + (k & 1 ? 0.5f : -0.5f) * b->s[0], b->c[1] + (k & 2 ? 0.5f : -0.5f) * b->s[1],
                          b->c[2] + (k & 4 ? 0.5f : -0.5f) * b->s[2]};
            float w[3];
            apply(frame[b->bone], c, w);
            if (w[1] > top)
                top = w[1];
        }
    }
    for (int i = 0; i < s->n_feet; i++) {
        float f[3];
        foot_at(s, frame, i, f);
        if (f[1] < low)
            low = f[1];
    }
    return s->n_feet ? top - low : top;
}

void oke_body_box_range(const OkeScripts *s, float *low, float *high)
{
    *low = 0.0f;
    *high = 0.0f;
    if (!s || s->n_boxes <= 0)
        return;
    float frame[OKE_BONES][12];
    bone_frames(s, 0, frame);
    bool any = false;
    for (int i = 0; i < s->n_boxes; i++) {
        const OkeBox *b = &s->box[i];
        if (b->bone < 0 || b->bone >= s->n_bones)
            continue;
        for (int k = 0; k < 8; k++) {
            float c[3] = {b->c[0] + (k & 1 ? 0.5f : -0.5f) * b->s[0], b->c[1] + (k & 2 ? 0.5f : -0.5f) * b->s[1],
                          b->c[2] + (k & 4 ? 0.5f : -0.5f) * b->s[2]};
            float w[3];
            apply(frame[b->bone], c, w);
            if (!any || w[1] < *low)
                *low = w[1];
            if (!any || w[1] > *high)
                *high = w[1];
            any = true;
        }
    }
}

int oke_skel_boxes(const OkeScripts *s, const OkeSkel *k, OkeObb out[OKE_BOXES])
{
    if (!s)
        return 0;
    float frame[OKE_BONES][12];
    skel_frames(s, k, frame);
    for (int i = 0; i < s->n_boxes; i++) {
        const OkeBox *b = &s->box[i];
        OkeObb *o = &out[i];
        const float *m = b->bone >= 0 && b->bone < s->n_bones ? frame[b->bone] : NULL;
        static const float k_id[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
        if (!m)
            m = k_id;
        apply(m, b->c, o->c);
        for (int a = 0; a < 3; a++) {
            float len = sqrtf(m[a * 3] * m[a * 3] + m[a * 3 + 1] * m[a * 3 + 1] + m[a * 3 + 2] * m[a * 3 + 2]);
            for (int r = 0; r < 3; r++)
                o->ax[a][r] = len > 0.0f ? m[a * 3 + r] / len : (a == r);
            o->h[a] = fabsf(b->s[a]) * 0.5f;
        }
    }
    return s->n_boxes;
}

bool oke_skel_attack(const OkeScripts *s, const OkeSkel *k, int n, float a[3], float b[3])
{
    if (!s || n < 0 || n >= s->n_attacks || s->attack_bone[n] < 0 || s->attack_bone[n] >= s->n_bones)
        return false;
    float frame[OKE_BONES][12];
    skel_frames(s, k, frame);
    apply(frame[s->attack_bone[n]], s->attack[n][0], a);
    apply(frame[s->attack_bone[n]], s->attack[n][1], b);
    return true;
}

bool oke_skel_point(const OkeScripts *s, const OkeSkel *k, int b, const float local[3], float out[3])
{
    if (!s || b < 0 || b >= s->n_bones)
        return false;
    float frame[OKE_BONES][12];
    skel_frames(s, k, frame);
    apply(frame[b], local, out);
    return true;
}

bool oke_skel_frame(const OkeScripts *s, const OkeSkel *k, int b, float out[12])
{
    if (!s || b < 0 || b >= s->n_bones)
        return false;
    float frame[OKE_BONES][12];
    skel_frames(s, k, frame);
    memcpy(out, frame[b], sizeof frame[b]);
    return true;
}

bool oke_skel_bone(const OkeScripts *s, const OkeSkel *k, int b, float out[3])
{
    if (!s || b < 0 || b >= s->n_bones)
        return false;
    float frame[OKE_BONES][12];
    skel_frames(s, k, frame);
    memcpy(out, &frame[b][9], 3 * sizeof(float));
    return true;
}

static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

bool oke_obb_overlap(const OkeObb *a, const OkeObb *b)
{
    float r[3][3], ar[3][3], t[3], d[3] = {b->c[0] - a->c[0], b->c[1] - a->c[1], b->c[2] - a->c[2]};
    float at[3][3], bt[3][3]; /* the game's slip: both boxes are turned the other way round */
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) {
            at[i][k] = a->ax[k][i];
            bt[i][k] = b->ax[k][i];
        }
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            r[i][j] = dot3(at[i], bt[j]);
            ar[i][j] = fabsf(r[i][j]) + 1e-5f;
        }
        t[i] = dot3(d, at[i]);
    }
    for (int i = 0; i < 3; i++) /* a's axes */
        if (fabsf(t[i]) > a->h[i] + b->h[0] * ar[i][0] + b->h[1] * ar[i][1] + b->h[2] * ar[i][2])
            return false;
    for (int j = 0; j < 3; j++) /* b's axes */
        if (fabsf(t[0] * r[0][j] + t[1] * r[1][j] + t[2] * r[2][j]) >
            b->h[j] + a->h[0] * ar[0][j] + a->h[1] * ar[1][j] + a->h[2] * ar[2][j])
            return false;
    for (int i = 0; i < 3; i++) /* the nine cross products */
        for (int j = 0; j < 3; j++) {
            int i1 = (i + 1) % 3, i2 = (i + 2) % 3, j1 = (j + 1) % 3, j2 = (j + 2) % 3;
            float ra = a->h[i1] * ar[i2][j] + a->h[i2] * ar[i1][j];
            float rb = b->h[j1] * ar[i][j2] + b->h[j2] * ar[i][j1];
            if (fabsf(t[i2] * r[i1][j] - t[i1] * r[i2][j]) > ra + rb)
                return false;
        }
    return true;
}

bool oke_obb_contains(const OkeObb *b, const float p[3])
{
    float d[3] = {p[0] - b->c[0], p[1] - b->c[1], p[2] - b->c[2]};
    for (int a = 0; a < 3; a++)
        if (fabsf(dot3(d, b->ax[a])) > b->h[a])
            return false;
    return true;
}

void oke_body_to_field(float x, float y, float heading, const float p[3], float out[2])
{
    float h = heading * DEG, fx = sinf(h), fy = -cosf(h), rx = cosf(h), ry = sinf(h);
    out[0] = x + fx * p[2] - rx * p[0];
    out[1] = y + fy * p[2] - ry * p[0];
}

void oke_body_axes(float heading, const float tilt[2], float ax[3][3])
{
    float h = heading * DEG, s = sinf(h), c = cosf(h);
    if (tilt[0] == 0.0f && tilt[1] == 0.0f) {
        const float up[3][3] = {{-c, 0.0f, -s}, {0.0f, 1.0f, 0.0f}, {s, 0.0f, -c}};
        memcpy(ax, up, sizeof up);
        return;
    }
    float *u = ax[1], *f = ax[2];
    u[0] = tilt[0];
    u[2] = tilt[1];
    u[1] = sqrtf(fmaxf(1.0f - tilt[0] * tilt[0] - tilt[1] * tilt[1], 1e-6f));
    /* ahead: over the heading's direction, square to the up axis */
    f[0] = s;
    f[2] = -c;
    f[1] = -(f[0] * u[0] + f[2] * u[2]) / u[1];
    float l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (int i = 0; i < 3; i++)
        f[i] /= l;
    ax[0][0] = u[1] * f[2] - u[2] * f[1];
    ax[0][1] = u[2] * f[0] - u[0] * f[2];
    ax[0][2] = u[0] * f[1] - u[1] * f[0];
}

int oke_body_box_at(const OkeScripts *s, int pose, float x, float z, float centre[3])
{
    if (!s || s->n_boxes == 0)
        return -1;
    float frame[OKE_BONES][12];
    bone_frames(s, pose, frame);
    for (int i = 0; i < s->n_boxes; i++) {
        const OkeBox *b = &s->box[i];
        if (b->bone < 0 || b->bone >= s->n_bones)
            continue;
        const float *m = frame[b->bone];
        float w[3];
        for (int r = 0; r < 3; r++)
            w[r] = m[0 * 3 + r] * b->c[0] + m[1 * 3 + r] * b->c[1] + m[2 * 3 + r] * b->c[2] + m[9 + r];
        float d[3] = {x - w[0], 0.0f, z - w[2]}; /* tested at the box's own height */
        bool in = true;
        for (int axis = 0; axis < 3 && in; axis++) {
            float l = m[axis * 3 + 0] * d[0] + m[axis * 3 + 1] * d[1] + m[axis * 3 + 2] * d[2];
            in = fabsf(l) <= b->s[axis] * 0.5f;
        }
        if (in) {
            if (centre)
                memcpy(centre, w, sizeof w);
            return i;
        }
    }
    return -1;
}

/* Parses a body file's text (changed) into new scripts; `path` names it in the log
 * (NULL: no log line). */
static OkeScripts *parse_text(int body, const char *path, char *text)
{
    OkeScripts *s = SDL_calloc(1, sizeof *s);
    s->body = body;
    s->pose_root = SDL_calloc(MAX_POSES, sizeof *s->pose_root);
    s->pose_rot = SDL_calloc(MAX_POSES, sizeof *s->pose_rot);
    s->pose_skip = SDL_calloc(MAX_POSES, sizeof *s->pose_skip);
    for (int i = 0; i < OKE_MOUNTS; i++)
        s->mount_bone[i] = s->mount_aim[i] = -1;
    s->turret = -1;
    s->body_bone = -1;
    int cap = 0, n = 0, script = -1, section = 0, rot = 0, flag = 0, mounts = 0;
    for (char *line = strtok(text, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (line[0] == '!') {
            section = !strcmp(line, "!BODY") ? 1 : !strcmp(line, "!POSE") ? 2 : 0;
            if (section == 2 && s->n_poses < MAX_POSES) {
                s->n_poses++;
                rot = flag = 0;
            }
            if (!strcmp(line, "!SCRIPT") && script + 1 < OKE_SCRIPTS) {
                script++;
                s->first[script] = n;
            } else if (strcmp(line, "!SCRIPT")) {
                if (script >= 0 && !strcmp(line, "!END"))
                    break;
            }
            continue;
        }
        if (section == 1 || section == 2) {
            body_line(s, section, line, &rot, &flag, &mounts);
            continue;
        }
        if (script < 0 || strcmp(line, "COMMAND"))
            continue;
        char *v = strtok(NULL, "\r\n");
        int c, m, val, fr;
        if (!v || dm_sscanf(v, "%d %d %d %d", &c, &m, &val, &fr) != 4)
            continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 1024;
            s->cmds = SDL_realloc(s->cmds, sizeof *s->cmds * (size_t)cap);
        }
        s->cmds[n++] = (OkeScriptCmd){(int16_t)c, (int16_t)m, (uint16_t)val, (uint16_t)fr};
        s->count[script]++;
    }
    /* Poses without their own data (the short "!POSE END" entries) reuse the first,
     * as okemodel.c draws them. */
    for (int i = 1; i < s->n_poses; i++)
        if (s->pose_root[i][1] == 0.0f && s->pose_root[0][1] != 0.0f) {
            memcpy(s->pose_root[i], s->pose_root[0], sizeof s->pose_root[0]);
            memcpy(s->pose_rot[i], s->pose_rot[0], sizeof s->pose_rot[0]);
        }
    if (path) /* not for OKE EDIT's edited copies, made on each change */
        SDL_Log("[motion] %s: %d scripts, %d commands, %d bones, %d boxes, %d poses", path, script + 1, n,
                s->n_bones, s->n_boxes, s->n_poses);
    return s;
}

static const OkeScripts *load(int body)
{
    uint32_t p = gamedata_word(OKE_FILE_TABLE + (uint32_t)body * 16, 0);
    const char *path = p ? gamedata_string(p) : NULL;
    if (!path)
        return NULL;
    long size;
    char *text = read_text(path, &size);
    if (!text) {
        SDL_Log("[motion] %s not found", path);
        return NULL;
    }
    OkeScripts *s = parse_text(body, path, text);
    SDL_free(text);
    return s;
}

OkeScripts *oke_scripts_from_text(int body, const char *text)
{
    char *copy = text ? SDL_strdup(text) : NULL;
    if (!copy)
        return NULL;
    OkeScripts *s = parse_text(body, NULL, copy);
    SDL_free(copy);
    return s;
}

void oke_scripts_free(OkeScripts *s)
{
    if (!s)
        return;
    SDL_free(s->cmds);
    SDL_free(s->pose_root);
    SDL_free(s->pose_rot);
    SDL_free(s->pose_skip);
    SDL_free(s);
}

char *oke_file_text(int body, long *size)
{
    if (body < 0 || body > OKE_ID_MAX)
        return NULL;
    uint32_t p = gamedata_word(OKE_FILE_TABLE + (uint32_t)body * 16, 0);
    const char *path = p ? gamedata_string(p) : NULL;
    return path ? read_text(path, size) : NULL;
}

const OkeScripts *oke_scripts_get(int body)
{
    if (body < 0 || body > OKE_ID_MAX)
        return NULL;
    if (!g_tried[body]) {
        g_tried[body] = true;
        g_cache[body] = load(body);
    }
    return g_cache[body];
}

void oke_motion_reset(OkeMotion *m, const OkeScripts *s)
{
    memset(m, 0, sizeof *m);
    m->s = s;
    /* CBattleOkeAction's constructor (FUN_08859200) sets the body script to 0 and the
     * weapon script to -1, so the idle script plays from the start: its one pose
     * command (pose 0) is done at once (FUN_08858bb4) and starts over every frame,
     * each time from the skeleton as it stands (gap 2: a launcher's bone, left out of
     * the weapon poses, eases back up after a volley instead of snapping). */
    m->script = s ? 0 : -1;
    m->turn_queue = -1;
    m->wscript = -1;
    m->gravity = GRAVITY;
    m->load = 100; /* FUN_08858aa4 */
    for (int i = 0; i < 4; i++)
        m->foot_down[i] = true; /* +0xaf00: the constructor sets all four */
    if (s) {
        oke_skel_pose(s, 0, &m->cur);
        m->from = m->cur;
        m->skel_ok = true;
    }
}

/* FUN_08849334 (CBattleOke vtable +0x1ec with 1), which SetScript runs for a body
 * script (FUN_0883ed94 -> FUN_0884321c) before the new script starts: every push
 * (+0xb630, six channels), both turning pushes (+0xb670 / +0xb674), the planted feet
 * (+0xb5a8), the 0x206 brake (+0xb67c / +0xb680) and the armed ATTACK segments
 * (+0xa604) end at once, and all four feet count as down (+0xaf00). So a script the body leaves takes none of its pushes along:
 * a turn stopped part way coasts only on the spin it has. The same function also empties
 * the six weapon slots' records when a special move (0x27-0x29) is left: battle_sim.c,
 * set_script. */
static void end_pushes(OkeMotion *m)
{
    for (int i = 0; i < 6; i++)
        m->push_t[i] = 0.0f;
    m->spin_t[0] = m->spin_t[1] = 0.0f;
    for (int i = 0; i < 4; i++) {
        m->foot_t[i] = 0.0f;
        m->foot_down[i] = true; /* +0xaf00: so the new script's first footfall is silent */
    }
    m->brake = m->brake_t = 0.0f;
    for (int i = 0; i < OKE_ATTACKS; i++)
        m->attack_t[i] = 0.0f;
}

/* The rest of SetScript (FUN_0884321c), once the new body script is in: the walk is
 * kept under 200 km/h for its first two poses (+0xb684 = 2), and the turn the body still
 * has is cut to 0.4 (+0xb700) when FUN_0884cee8's category 3 holds: a jump script (0xf-0x17)
 * or, whatever the body script, a fire script (0x2a-0x2e) on the weapon layer. The idle
 * script that follows a finished one doesn't come this way (FUN_088595f4). */
static void script_set(OkeMotion *m)
{
    m->walk_cap = 2;
    int top = m->wscript >= 0 ? m->wscript : m->script;
    if ((m->script >= 0xf && m->script <= 0x17) || (top >= 0x2a && top <= 0x2e)) {
        m->omega *= 0.4f;
        m->omega_l[0] *= 0.4f;
        m->omega_l[1] *= 0.4f;
    }
}

void oke_motion_start(OkeMotion *m, int script)
{
    if (!m->s || script < 0 || script >= OKE_SCRIPTS)
        return;
    /* SetScript keeps a running script (FUN_0884321c returns early for the same id). */
    if (m->script == script)
        return;
    end_pushes(m);
    m->script = script;
    m->pc = 0;
    m->wait = 0.0f;
    m->loop_count = -1; /* *(oke + 0x20) = -1 in the chip handlers */
    memset(m->trigger, 0, sizeof m->trigger);
    m->trigger_pod = 0;
    m->loop_key = 0;
    script_set(m);
}

void oke_motion_stop(OkeMotion *m)
{
    if (m->script > 0) {
        end_pushes(m); /* SetScript 0 (FUN_0883ed94 -> FUN_0884321c) */
        m->script = 0;
        m->pc = 0;
        m->wait = 0.0f;
        script_set(m);
    }
}

/* FUN_08858bb4 on the body script */
static bool script_done(const OkeMotion *m)
{
    int n = m->s->count[m->script];
    return m->pc >= n || (m->pc == n - 1 && m->s->cmds[m->s->first[m->script] + m->pc].cmd == 0);
}

bool oke_motion_busy(const OkeMotion *m)
{
    return m->s && m->script > 0 && m->pc < m->s->count[m->script];
}

bool oke_motion_weapon_done(const OkeMotion *m)
{
    return !m->s || m->wscript < 0 || m->wpc >= m->s->count[m->wscript];
}

void oke_motion_start_weapon(OkeMotion *m, int script)
{
    if (!m->s || script < 0 || script >= OKE_SCRIPTS || m->s->count[script] <= 0)
        return;
    if (m->wscript == script && !oke_motion_weapon_done(m))
        return;
    m->wscript = script;
    m->wpc = 0;
    m->wwait = 0.0f;
    m->dash_dust = false;
}

void oke_motion_clear_weapon(OkeMotion *m)
{
    m->wscript = -1;
    m->wpc = 0;
    m->wwait = 0.0f;
    m->wlayer = false;
}

/* FUN_08858c8c / FUN_08858d44 with the OKE's performance at 100%: unchanged. */
/* CBattleOkeScript::Update (FUN_088597e8) scales each command by the OKE's load
 * percent (+0x10) when its modifier is 0. A heavy OKE (over 100) gets weaker pushes
 * and turns and longer times, a light one the other way.
 *   FUN_08858c8c: the frames x load / 100, rounded (1 frame stays 1).
 *   FUN_08858d44: a push or turn v + (v x 100 / load - v) x 0.4.
 *   FUN_08858ddc: the 0x206 brake, the same with x 0.1.
 * Modifiers 1-3 add the int at +0x10 + 4 x mod instead (OkeMotion.mod_add): the
 * weapon scripts' aiming poses have modifier 1, which the fire setting sets. Modifier
 * 4 and up: the number as it is. */
static float seconds(const OkeMotion *m, const OkeScriptCmd *c)
{
    int f = c->frames;
    if (c->mod >= 1 && c->mod <= 3)
        f += m->mod_add[c->mod];
    if (c->mod == 0 && f != 1) {
        float v = (float)m->load * (float)f / 100.0f;
        f = (int)(v >= 0.0f ? v + 0.5f : v - 0.5f);
    }
    return (float)f / 30.0f;
}

static float by_load(const OkeMotion *m, float v, int mod, float k)
{
    if (mod >= 1 && mod <= 3)
        return v + (float)m->mod_add[mod];
    if (mod != 0 || m->load == 0)
        return v;
    return v + (v * (100.0f / (float)m->load) - v) * k;
}

/* CBattleOke's turning push (vtable +0x1fc FUN_088485cc right, +0x1f4 FUN_088484f8
 * left; the script commands 0x205 / 0x204 call them with value x 0x08cce2d0): `v` in
 * the game's units for the time `t` (a time of 0 keeps the push and only sets the
 * time), and its energy, |v| / 0x08cce2d0 x 0.6 x t (FUN_088414b8). */
void oke_motion_walk_turn(OkeMotion *m, bool right, float v, float t)
{
    int ch = right ? 1 : 0;
    if (t != 0.0f) {
        m->spin[ch] = (ch ? 1.0f : -1.0f) * v / DEG;
        /* about the body's own up axis (+0x40) */
        m->spin_l[ch][0] = m->spin[ch] * m->tilt[0];
        m->spin_l[ch][1] = m->spin[ch] * m->tilt[1];
        if (m->tilt[0] != 0.0f || m->tilt[1] != 0.0f)
            m->spin[ch] *= sqrtf(1.0f - m->tilt[0] * m->tilt[0] - m->tilt[1] * m->tilt[1]);
        /* +0xb678 = v x 0x08cce2cc (0x3e888889, set at start-up by FUN_08855f0c) */
        m->spin_cap = 0.26666668f * fabsf(v) / DEG;
    }
    m->spin_t[ch] = t;
    m->energy_used += fabsf(v) / SPIN_SCALE * 0.6f * t;
}

/* FUN_08848844, at each pose command: the turn queued at +0xb59c (Rotate during a
 * walk, or a turn a Move interrupted).
 *   - The idle script plays (FUN_0884cee8 category 0): the turn script starts
 *     (SetScript) and the queue empties; returns true.
 *   - Not a walk (category 0x17: scripts 1-4, 7-10, 0xf-0x17): the queue empties.
 *   - A walk: the turn command's handler runs as if the script had one, with the
 *     body's walking turn (body table +0x3C, +0x40 for scripts 0xf-0x17) as the value
 *     as it stands, in radians/s^2 (only the script commands' values are multiplied by
 *     0x08cce2d0; PPSSPP, body 1's jump: push 30.0, cap 8.0),
 *     and this pose's time: 5 (right) through FUN_088485cc, as command 0x205; 6 (left)
 *     through FUN_088484f8, as 0x204 (CBattleOke's vtable +0x1fc / +0x1f4).
 * Off the ground (+0xb6ac) nothing happens and the turn stays queued, unless the body
 * hovers or flies (+0xb6b0 2 or 4): a walker doesn't turn faster and faster in a jump. */
static bool queued_turn(OkeMotion *m, float t)
{
    int q = m->turn_queue;
    if (q < 0 || (m->airborne && m->move_type != 2 && m->move_type != 4))
        return false;
    if (m->script == 0) {
        m->turn_queue = -1;
        oke_motion_start(m, q);
        m->queue_started = q;
        return true;
    }
    int sc = m->script;
    bool second = sc >= 0xf && sc <= 0x17;
    if (!((sc >= 1 && sc <= 4) || (sc >= 7 && sc <= 10) || second)) {
        m->turn_queue = -1;
        return false;
    }
    oke_motion_walk_turn(m, q == 5, m->walk_turn[second], t);
    return false;
}

/* CBattleOkeScript::Update (FUN_088597e8), run by CBattleOkeAction::Update
 * (FUN_08859390) for the main script (layer 0) and then, if there is one, the weapon
 * layer's script (layer 1, CBattleOkeAction +4). Both run the same commands on the same
 * body: a fire script's 0x20b pulls the trigger and 0x209 / 0x208 wait on the weapon
 * whichever layer it plays in, and the loop counter (+0x20) is the OKE's, shared.
 * Only the pose commands differ: layer 1's go to COkeMotion layer 1 (FUN_088590a8
 * passes the layer for script types 1 and 3), and the queued turn (FUN_08848844) is
 * the main script's alone. */
static void run_script(OkeMotion *m, float dt, float heading, int layer)
{
    int *script = layer ? &m->wscript : &m->script;
    int *pcp = layer ? &m->wpc : &m->pc;
    float *wait = layer ? &m->wwait : &m->wait;
    if (!m->s || *script < 0)
        return;
    const OkeScriptCmd *base = m->s->cmds + m->s->first[*script];
    int count = m->s->count[*script];
    float axes[3][3];
    oke_body_axes(heading, m->tilt, axes);
    if (m->solo && *wait > 0.0f) {
        /* FUN_0884922c by the letter: the blend itself says when the pose is over. A
         * weapon layer switched off doesn't blend, so its script waits. */
        bool weapon = m->pose_type[layer] == 1 || m->pose_type[layer] == 3;
        if ((weapon ? m->wblend_left : m->blend_left) != 0.0f)
            return;
        *wait = 0.0f;
        (*pcp)++;
    } else if (*wait > 0.0f) {
        /* FUN_08a6cd6c: the pose's time left goes down by the frame's step and
         * counts as spent under 1e-5 (stored as 0), which FUN_0884922c tests: a
         * pose of n frames lasts n frames, not one more for the float dust. */
        *wait -= dt;
        if (*wait >= 1e-5f)
            return;
        *wait = 0.0f;
        (*pcp)++;
    }
    /* The game has no such limit; an S PLAY list may loop 998 times in one frame. */
    int most = m->solo ? 100000 : 64;
    for (int guard = 0; (*pcp) < count && guard < most; guard++) {
        const OkeScriptCmd *c = &base[(*pcp)];
        float t = seconds(m, c);
        switch (c->cmd) {
        case 0x200: case 0x201: case 0x202: case 0x203: {
            /* FUN_08848d8c .. FUN_08848fc4: 0x200 / 0x201 push along the body
             * matrix's +0x50 row (forward) and against it, 0x202 / 0x203 along +0x30
             * (left) and against it (right). The lesson OKE's Up (Move 2, script 1)
             * uses 0x200 and Slide Left (Move 0, script 4) 0x202. */
            int ch = c->cmd - 0x200;
            const float *axis = ch < 2 ? axes[2] : axes[0];
            float a = (ch & 1 ? -1.0f : 1.0f) * by_load(m, c->value * PUSH_SCALE, c->mod, 0.4f);
            if (t != 0.0f) {
                m->push[ch][0] = axis[0] * a;
                m->push[ch][1] = axis[2] * a;
                m->push_up[ch] = axis[1] * a;
            }
            m->push_t[ch] = t;
            m->energy_used += fabsf(a) / PUSH_SCALE * 0.6f * t;
            (*pcp)++;
            break;
        }
        case 0x204: case 0x205: {
            /* FUN_088484f8 / FUN_088485cc: 0x204 spins about +y (counter-clockwise
             * from above, a left turn), 0x205 about -y */
            oke_motion_walk_turn(m, c->cmd == 0x205, by_load(m, c->value * SPIN_SCALE, c->mod, 0.4f), t);
            (*pcp)++;
            break;
        }
        case 0x20e: /* FUN_08849084: channel 4, along the body's up row (+0x40) */
            if (t != 0.0f)
                m->lift = by_load(m, c->value * PUSH_SCALE, c->mod, 0.4f);
            m->push_t[4] = t;
            m->energy_used += fabsf(by_load(m, c->value * PUSH_SCALE, c->mod, 0.4f)) / PUSH_SCALE * 0.6f * t;
            (*pcp)++;
            break;
        case 0x206:
            /* FUN_088491fc: an extra brake of value / 100 (+0xb67c) for the time
             * (+0xb680); the time is stored even when it's 0. The move scripts use
             * it (Bad Dream's Forward: 0.14 for 8 frames with each push), which
             * holds a tank near 30 units/s instead of speeding up push after push. */
            if (t != 0.0f)
                m->brake = by_load(m, c->value / 100.0f, c->mod, 0.1f);
            m->brake_t = t;
            (*pcp)++;
            break;
        case 0x208:
            /* FUN_08849248: value 0 holds the script while airborne; value 1 while a
             * weapon slot still has shots to go (FUN_0883a4d8), which ends most
             * fire scripts: the last pose holds through the burst. */
            if ((c->value == 0 && m->airborne) || (c->value == 1 && m->weapon_busy))
                return;
            (*pcp)++;
            break;
        case 0x209: /* FUN_08858fd8 */
            if (c->mod != 4 && m->weapon_busy) {
                *pcp -= c->value;
                if (*pcp < 0)
                    *pcp = 0;
                break;
            }
            if (c->mod == 4) {
                if (m->loop_key != c->frames) {
                    m->loop_key = c->frames;
                    m->loop_count = c->frames;
                }
                if (m->loop_count != 0) {
                    if (m->loop_count > 0)
                        m->loop_count--;
                    *pcp -= c->value;
                    if ((*pcp) < 0)
                        (*pcp) = 0;
                    break;
                }
            }
            (*pcp)++;
            break;
        case 0x20a: /* FUN_08848a00: arm segment value-1 (+0xa604) and play the swing */
            if (c->value >= 1 && c->value <= OKE_ATTACKS && t != 0.0f) {
                m->attack_t[c->value - 1] = t;
                m->swings++;
            }
            (*pcp)++;
            break;
        case 0x20b: /* FUN_08848a68 for slot value - 1; frames > 0 set the rounds */
            if (c->value >= 1 && c->value <= 5) {
                m->trigger[c->value - 1]++;
                m->trigger_rounds[c->value - 1] = c->frames;
            } else if (c->value == 0) {
                m->trigger_pod++;
            }
            (*pcp)++;
            break;
        case 0x20f: /* plant foot value-1 for the frames (FUN_088591d0 -> +0xb5a8) */
            if (c->value >= 1 && c->value <= 4 && t != 0.0f)
                m->foot_t[c->value - 1] = t;
            (*pcp)++;
            break;
        case 0x211: /* holds */
            return;
        case 0x210: /* the script's type (+0x188): 1 and 3 play poses in the weapon layer */
            if (m->solo)
                m->pose_type[layer] = c->value;
            (*pcp)++;
            break;
        default:
            if (c->cmd < 0x200 && m->solo) {
                if (m->walk_cap > 0)
                    m->walk_cap--;
                if (m->pose_type[layer] == 1 || m->pose_type[layer] == 3) {
                    m->wfrom = m->cur;
                    m->wpose = c->cmd;
                    m->wblend_total = m->wblend_left = t;
                    m->wblend_kick = c->value == 1 ? 0.2f : c->value == 3 ? -0.2f : 0.0f;
                    m->wlayer = true;
                } else {
                    m->from = m->cur;
                    m->pose = c->cmd;
                    m->blend_total = m->blend_left = t;
                    m->blend_kick = c->value == 1 ? 0.2f : c->value == 3 ? -0.2f : 0.0f;
                }
                if (t > 0.0f) {
                    *wait = t;
                    return;
                }
                (*pcp)++;
                break;
            }
            /* A pose of 0 frames has no blend (FUN_08a6cd6c: s stays 0) and no wait
             * (FUN_0884922c), so the body stays as it is and the next command runs in the
             * same frame: the aiming pose of the fire scripts at fire setting 1. */
            if (c->cmd < 0x200 && layer) {
                /* FUN_088486e0 with layer 1 -> FUN_08a6c240: the layer starts from the
                 * skeleton as it stands (both layers included) and goes on (+0x1468 = 0).
                 * No queued turn here: FUN_08848844 only acts on the main script. */
                m->wfrom = m->cur;
                m->wpose = c->cmd;
                m->wblend_total = m->wblend_left = t;
                m->wblend_kick = c->value == 1 ? 0.2f : c->value == 3 ? -0.2f : 0.0f;
                m->wlayer = true;
                if (m->walk_cap > 0)
                    m->walk_cap--; /* FUN_088486e0, for either layer's poses */
                if (t > 0.0f) {
                    *wait = t;
                    return;
                }
                (*pcp)++;
                break;
            }
            if (c->cmd < 0x200) {
                /* A pose (FUN_088486e0) first applies a queued turn (FUN_08848844);
                 * on the idle script that starts the turn script itself. */
                if (queued_turn(m, t)) {
                    m->walk_cap--; /* the turn script's 2, less this pose */
                    return;
                }
                /* Blend from where the body stands to the pose over the frames,
                 * and wait until it's done (FUN_0884922c). */
                m->from = m->cur;
                m->pose = c->cmd;
                m->blend_total = m->blend_left = t;
                /* FUN_08a6c2b8: values 1 and 3 add sin(s pi) x 0.2 / -0.2; 2 and 4
                 * store 0.4 / -0.4 without the flag the blend reads. */
                m->blend_kick = c->value == 1 ? 0.2f : c->value == 3 ? -0.2f : 0.0f;
                if (m->walk_cap > 0)
                    m->walk_cap--;
                if (t > 0.0f) {
                    *wait = t;
                    return;
                }
                (*pcp)++;
                break;
            }
            (*pcp)++; /* 0x207/0x20c/0x20d: not modelled */
            break;
        }
    }
    if (m->solo) {
        /* a script of type 3 switches the weapon layer off at its end (FUN_088436ec) */
        if (*pcp >= count && m->pose_type[layer] == 3)
            m->wlayer = false;
        return;
    }
    /* FUN_08859390: a finished fire script (0x2a-0x2e) on the weapon layer hands over
     * to its aim script (0x2f-0x33), which holds the gun up. */
    if (layer && m->wpc >= count && m->wscript >= 0x2a && m->wscript <= 0x2e && m->s->count[m->wscript + 5] > 0) {
        m->wscript += 5;
        m->wpc = 0;
        m->wwait = 0.0f;
    }
}

/* COkeMotion::Animate (FUN_08a6cd6c): s = 1 - left / total, plus the overshoot.
 * Layer 0 blends the whole skeleton from where it stood at its pose command; then,
 * while the weapon layer is on, layer 1 blends its own copy from where the skeleton
 * stood at its pose command (s = 0 while its time is 0) and lays the bones its pose
 * doesn't flag over layer 0's (FUN_08a6bbc4; the root stays layer 0's). */
static void blend_step(OkeMotion *m, float st)
{
    if (!m->skel_ok)
        return;
    OkeSkel to;
    oke_skel_pose(m->s, m->pose, &to);
    uint32_t skip = pose_skip(m->s, m->pose);
    if (m->blend_total <= 0.0f) {
        m->cur = m->from; /* a pose of 0 frames: no blend */
    } else if (m->blend_left <= 0.0f) {
        skel_blend(&m->from, &to, 1.0f, skip, &m->cur);
    } else {
        m->blend_left -= st;
        if (m->blend_left < 1e-5f)
            m->blend_left = 0.0f;
        float t = 1.0f - m->blend_left / m->blend_total;
        if (m->blend_kick != 0.0f)
            t += sinf(t * 3.14159265f) * m->blend_kick;
        skel_blend(&m->from, &to, t, skip, &m->cur);
    }
    if (!m->wlayer)
        return;
    oke_skel_pose(m->s, m->wpose, &to);
    skip = pose_skip(m->s, m->wpose);
    float t = 0.0f;
    if (m->wblend_total > 0.0f) {
        m->wblend_left -= st;
        if (m->wblend_left < 1e-5f)
            m->wblend_left = 0.0f;
        t = 1.0f - m->wblend_left / m->wblend_total;
        if (m->wblend_kick != 0.0f)
            t += sinf(t * 3.14159265f) * m->wblend_kick;
    }
    OkeSkel w;
    skel_blend(&m->wfrom, &to, t, skip, &w);
    for (int b = 0; b < OKE_BONES; b++)
        if (!(skip & (1u << b)))
            memcpy(m->cur.q[b], w.q[b], sizeof w.q[b]);
}

/* FUN_08a6b8ac, the end of COkeMotion::Animate: each bone with an ext weight turns
 * that far from where the layers left it towards its ext rotation (the root's
 * weight, bone 0's, isn't used by the gun aiming and isn't ported). */
static void ext_step(OkeMotion *m)
{
    if (!m->skel_ok)
        return;
    for (int b = 1; b < OKE_BONES; b++) {
        float t = m->ext_w[b];
        if (t <= 0.0f)
            continue;
        const float *p = m->cur.q[b], *q = m->ext_q[b];
        float sign = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0.0f ? -1.0f : 1.0f, r[4], len = 0.0f;
        for (int i = 0; i < 4; i++) {
            r[i] = p[i] * (1.0f - t) + q[i] * sign * t;
            len += r[i] * r[i];
        }
        if (len > 1e-12f)
            for (int i = 0; i < 4; i++)
                m->cur.q[b][i] = r[i] / sqrtf(len);
    }
}

/* FUN_0884f434's slope: the feet's step (x, height, y) downhill is turned about the
 * level axis across it until it runs along the ground (its angle to the ground's up
 * direction `n` becomes 90 degrees); a step uphill or along the slope isn't turned. The
 * turn leads away from `n`, so on a slope that also falls to one side the step drifts to
 * the other. PPSSPP (Windows, 2026-12-30, rough land): the same paths to about 0.04. */
static void slope_step(const float n[3], float step[3])
{
    float l = hypotf(step[0], step[2]);
    if (l < 1e-5f)
        return;
    float ux = step[0] / l, uz = step[2] / l, d = n[0] * ux + n[2] * uz;
    d = d < 0.0f ? 0.0f : d > 1.0f ? 1.0f : d;
    float k[3] = {-uz * n[1], uz * n[0] - ux * n[2], ux * n[1]}; /* the level step x n */
    float kl = sqrtf(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]);
    if (kl < 1e-5f)
        return;
    for (int i = 0; i < 3; i++)
        k[i] /= kl;
    float sn = -d, c = sqrtf(1.0f - d * d); /* the turn: acos(d) - 90 degrees */
    float dot = k[0] * step[0] + k[1] * step[1] + k[2] * step[2];
    const float x[3] = {k[1] * step[2] - k[2] * step[1], k[2] * step[0] - k[0] * step[2], k[0] * step[1] - k[1] * step[0]};
    for (int i = 0; i < 3; i++)
        step[i] = step[i] * c + x[i] * sn + k[i] * dot * (1.0f - c);
}

/* FUN_0884f434: each planted foot (its 0x20f timer running, its height before the
 * step's pose change (+0xb0b0, FUN_0883e664) under the ground + 0.3, and moved by at
 * least 1e-5) stays where it is in the field, so the body moves
 * by the opposite of their mean move, the turn included. Translation only. The
 * move is measured as each foot's offset from the body's centre (pose and heading),
 * so pushes and knock-backs that moved the body this step aren't undone. While the
 * body touches another, the step's part towards it is dropped (the +0xb060 check in
 * FUN_0884f434). Downhill the step follows the ground (slope_step). */
static float walk_step(OkeMotion *m, float *x, float *y, float heading, float h_old)
{
    const OkeScripts *s = m->s;
    m->walk[0] = m->walk[1] = m->walk[2] = 0.0f;
    if (!m->skel_ok || s->n_feet == 0)
        return 0.0f;
    float lift = 0.0f, rise = m->ground_fn ? m->ground_fn(m->ground_ctx, *x, *y) - m->ground : 0.0f;
    float frame[OKE_BONES][12], f[4][3], w[4][2];
    skel_frames(s, &m->cur, frame);
    for (int i = 0; i < s->n_feet; i++)
        foot_at(s, frame, i, f[i]);
    if (m->foot_w_ok) {
        float dx = 0.0f, dy = 0.0f, dz = 0.0f;
        int n = 0;
        bool down[4] = {false, false, false, false};
        for (int i = 0; i < s->n_feet; i++) {
            /* the foot's height before this step's pose change (+0xb0b0), not the
             * lowest foot now: within 0.3 of the ground under the body, which has
             * already glided this step (FUN_08840018 at +0x70) */
            if (m->foot_t[i] <= 0.0f || h_old + m->foot_y[i] >= rise + 0.3f)
                continue;
            oke_body_to_field(0.0f, 0.0f, heading, f[i], w[i]);
            float mx = w[i][0] - m->foot_w[i][0], my = w[i][1] - m->foot_w[i][1], mz = f[i][1] - m->foot_y[i];
            if (sqrtf(mx * mx + my * my + mz * mz) < 1e-5f) /* a foot that didn't move isn't counted */
                continue;
            dx += w[i][0] - m->foot_w[i][0];
            dy += w[i][1] - m->foot_w[i][1];
            dz += mz;
            if (-f[i][1] > lift) /* +0xb0f4: the place's height over the foot */
                lift = -f[i][1];
            down[i] = true;
            n++;
        }
        if (n) {
            /* a foot that counts now and didn't in the last step with any: a footstep
             * (FUN_089f2518); the kept flags change only on such steps */
            bool step = false;
            for (int i = 0; i < 4; i++) {
                step |= down[i] && !m->foot_down[i];
                m->foot_down[i] = down[i];
            }
            m->footsteps += step;
            float mv[3] = {-dx / (float)n, -dz / (float)n, -dy / (float)n};
            if (m->normal_fn) {
                float up[3];
                m->normal_fn(m->ground_ctx, *x, *y, up);
                slope_step(up, mv);
            }
            float mx = mv[0], mz = mv[1], my = mv[2];
            /* Touching another body (+0xb060), the part of the step that goes into
             * it is taken out, so a walk stops against it. */
            float cl = hypotf(m->contact[0], m->contact[1]);
            if (cl > 1e-4f) {
                float nx = m->contact[0] / cl, ny = m->contact[1] / cl, d = mx * nx + my * ny;
                if (d < 0.0f) {
                    mx -= d * nx;
                    my -= d * ny;
                }
            }
            if (m->walk_cap > 0) {
                /* over 55.55555 m/s (200 km/h, at 30 frames a second) */
                float v = sqrtf(mx * mx + my * my + mz * mz) * 30.0f;
                if (v > 55.55555f) {
                    mx *= 55.55555f / v;
                    my *= 55.55555f / v;
                    mz *= 55.55555f / v;
                }
            }
            *x += mx;
            *y += my;
            m->h += mz;
            m->walk[0] = mx;
            m->walk[1] = mz;
            m->walk[2] = my;
        }
    }
    for (int i = 0; i < s->n_feet; i++) {
        oke_body_to_field(0.0f, 0.0f, heading, f[i], m->foot_w[i]);
        m->foot_y[i] = f[i][1];
    }
    m->foot_w_ok = true;
    return lift;
}

/* FUN_088405fc's first half: where the feet are before the step's pose change
 * (+0xb0b0), for walk_step to measure from. The battle keeps the last step's instead,
 * which counts the body's turn too. */
static void feet_note(OkeMotion *m, float heading)
{
    if (!m->skel_ok || m->s->n_feet == 0)
        return;
    float frame[OKE_BONES][12], f[3];
    skel_frames(m->s, &m->cur, frame);
    for (int i = 0; i < m->s->n_feet; i++) {
        foot_at(m->s, frame, i, f);
        oke_body_to_field(0.0f, 0.0f, heading, f, m->foot_w[i]);
        m->foot_y[i] = f[1];
    }
    m->foot_w_ok = true;
}

/* How fast the body turns, degrees/s. */
static float spin_size(const OkeMotion *m)
{
    if (m->omega_l[0] == 0.0f && m->omega_l[1] == 0.0f)
        return fabsf(m->omega);
    return sqrtf(m->omega * m->omega + m->omega_l[0] * m->omega_l[0] + m->omega_l[1] * m->omega_l[1]);
}

/* FUN_0883e664: the four foot points in the field, with the body at x, y. */
static bool tilt_points(const OkeMotion *m, float x, float y, float heading, float out[4][2])
{
    if (!m->s || !m->skel_ok || m->s->n_feet != 4)
        return false;
    float frame[OKE_BONES][12], ax[3][3], f[3];
    skel_frames(m->s, &m->cur, frame);
    oke_body_axes(heading, m->tilt, ax);
    for (int i = 0; i < 4; i++) {
        foot_at(m->s, frame, i, f);
        out[i][0] = x + ax[0][0] * f[0] + ax[1][0] * f[1] + ax[2][0] * f[2];
        out[i][1] = y + ax[0][2] * f[0] + ax[1][2] * f[1] + ax[2][2] * f[2];
    }
    return true;
}

/* v turned about the axis k (unit length) by the angle with cosine c and sine s. */
static void turn_about(float v[3], const float k[3], float c, float s)
{
    float d = (v[0] * k[0] + v[1] * k[1] + v[2] * k[2]) * (1.0f - c);
    const float x[3] = {k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0]};
    for (int i = 0; i < 3; i++)
        v[i] = v[i] * c + x[i] * s + k[i] * d;
}

/* FUN_0884df08's turn of a tank: first by its spin, then by the shortest turn from its old
 * up axis onto FUN_08840130's direction. That is straight up in the air; on the ground the
 * heights of the land under the four foot points are taken, the lowest point (the first
 * of equals) is left out, and the plane through the other three gives it. PPSSPP (Windows,
 * 2026-12-30): the heading of six standing tanks on slopes changes by the same amounts. */
static void tilt_step(OkeMotion *m, float st, float feet[4][2], float *heading)
{
    float up[3] = {0.0f, 1.0f, 0.0f};
    if (!m->airborne && m->ground_fn) {
        static const int order[4] = {0, 1, 3, 2};
        float p[4][3], q[3][3];
        int low = 0, n = 0;
        for (int i = 0; i < 4; i++) {
            p[i][0] = feet[order[i]][0];
            p[i][2] = feet[order[i]][1];
            p[i][1] = m->ground_fn(m->ground_ctx, p[i][0], p[i][2]);
            if (p[i][1] < p[low][1])
                low = i;
        }
        for (int i = 0; i < 4; i++)
            if (i != low)
                memcpy(q[n++], p[i], sizeof q[0]);
        float a[3], b[3];
        for (int i = 0; i < 3; i++) {
            a[i] = q[1][i] - q[0][i];
            b[i] = q[2][i] - q[0][i];
        }
        const float c[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        float l = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        if (l != 0.0f)
            for (int i = 0; i < 3; i++)
                up[i] = c[i] / l;
    }
    if (up[0] == 0.0f && up[2] == 0.0f && m->tilt[0] == 0.0f && m->tilt[1] == 0.0f && m->omega_l[0] == 0.0f &&
        m->omega_l[1] == 0.0f) { /* level ground: the plain turn */
        *heading += m->omega * st;
        return;
    }
    float ax[3][3];
    oke_body_axes(*heading, m->tilt, ax);
    /* the turn onto `up` is worked out from the axis as it stood before the spin
     * (+0x40 is written at the end of a frame) and made after it: a body whose spin
     * axis lags behind its own ends a little beside `up` */
    const float *u = ax[1];
    float k[3] = {u[1] * up[2] - u[2] * up[1], u[2] * up[0] - u[0] * up[2], u[0] * up[1] - u[1] * up[0]};
    float s = sqrtf(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]), c = u[0] * up[0] + u[1] * up[1] + u[2] * up[2];
    float w = spin_size(m);
    if (w * st * DEG > 1e-5f) {
        /* the port's turn is clockwise from above, the other way round about the axis */
        const float r[3] = {-m->omega_l[0] / w, -m->omega / w, -m->omega_l[1] / w};
        float a = w * st * DEG;
        turn_about(ax[1], r, cosf(a), sinf(a));
        turn_about(ax[2], r, cosf(a), sinf(a));
    }
    if (s > 0.0f) {
        for (int i = 0; i < 3; i++)
            k[i] /= s;
        turn_about(ax[1], k, c, s);
        turn_about(ax[2], k, c, s);
    }
    float len = sqrtf(ax[1][0] * ax[1][0] + ax[1][1] * ax[1][1] + ax[1][2] * ax[1][2]);
    m->tilt[0] = ax[1][0] / len;
    m->tilt[1] = ax[1][2] / len;
    /* the heading keeps its count of whole turns, as the plain sum would */
    float h = atan2f(ax[2][0], -ax[2][2]) / DEG, d = h - *heading;
    d -= 360.0f * floorf((d + 180.0f) / 360.0f);
    *heading += d;
}

/* FUN_0884df08 (from FUN_088407a0, once a game frame from FUN_0884c818, after the
 * action scripts): one step of the frame's time, 1/30 s at 30 fps. PPSSPP (Windows,
 * 2026-12-20): a flyer's climb from its start matches the game frame by frame only
 * when the step is 1/30 (within 0.01); in the port's old 1/60 s steps it was up to
 * 1.3 off. m->step_pushes keeps which channels ran in the step, for the tests. */
static void physics_step(OkeMotion *m, float st, float *x, float *y, float *heading)
{
    m->step_pushes = 0;
    /* FUN_0884df08 starts from the knock-back (+0xb040 / +0xb050), an acceleration among
     * the others: the brakes below take the speed the body had before it, so its first
     * step isn't braked. */
    float ax = m->knock[0], ay = m->knock[1], az = 0, alpha = m->knock_spin;
    float alpha_l[2] = {0.0f, 0.0f}; /* the turn's level parts, of a tilted body only */
    m->knock[0] = m->knock[1] = m->knock_spin = 0.0f;
    bool pushed = false;
    for (int i = 0; i < 6; i++)
        if (m->push_t[i] > 0.0f) {
            if (i == 4) {
                az += m->lift;
            } else {
                ax += m->push[i][0];
                ay += m->push[i][1];
                if (i < 4)
                    az += m->push_up[i];
            }
            pushed = true;
            m->step_pushes |= (uint8_t)(1u << i);
            m->push_t[i] -= st;
            if (m->push_t[i] < 1e-5f)
                m->push_t[i] = 0.0f;
        }
    /* FUN_0884df08: while the body doesn't already spin against either push
     * (spin . push >= 0 for both), each push is scaled by (cap - |spin|) / cap,
     * 0 at or over the cap (+0xb678): a turn script's spin levels off below it. */
    float spin_k = 1.0f;
    bool along = true;
    for (int i = 0; i < 2; i++)
        if (m->spin_t[i] > 0.0f &&
            m->omega * m->spin[i] + m->omega_l[0] * m->spin_l[i][0] + m->omega_l[1] * m->spin_l[i][1] < 0.0f)
            along = false;
    float turning = spin_size(m);
    if (along && turning != 0.0f && m->spin_cap != 0.0f)
        spin_k = fmaxf(0.0f, m->spin_cap - turning) / m->spin_cap;
    bool spun = false;
    for (int i = 0; i < 2; i++)
        if (m->spin_t[i] > 0.0f) {
            alpha += m->spin[i] * spin_k;
            alpha_l[0] += m->spin_l[i][0] * spin_k;
            alpha_l[1] += m->spin_l[i][1] * spin_k;
            spun = true;
            m->step_pushes |= (uint8_t)(0x40u << i);
            m->spin_t[i] -= st;
            if (m->spin_t[i] < 1e-5f)
                m->spin_t[i] = 0.0f;
        }
    /* gravity: added and taken away on the ground, taken away in the air */
    if (m->airborne)
        az -= m->gravity;
    /* A hovering or flying body (FUN_088431a4: altitude > 0, energy left, +0xb688)
     * holds its height: the target bobs by a sine of the time in the air (0.3 s,
     * 0.05 for a hover, 0.2 for a flyer), and the push is gravity x the gap
     * the next step would leave, over k, clamped to +-1.2 (0x08bd2908 /
     * 0x08bd2910). At the target it just cancels gravity. */
    if (m->flying && m->powered && m->altitude > 0.0f && m->alt_k > 0.0f) {
        float target;
        if (m->move_type == 4) {
            float world = fmaxf(m->altitude, m->ground + 15.0f);
            target = world - m->ground + sinf(m->air_time / 0.3f) * 0.2f;
        } else {
            target = m->altitude + sinf(m->air_time / 0.3f) * 0.05f;
            if (m->solo && m->move_type != 2) /* EXT's altitude on a walker or tank: no bob */
                target = m->altitude - m->ground;
        }
        float ratio = (target + m->alt_k - (m->h + m->vz * st)) / m->alt_k;
        ratio = ratio < -1.2f ? -1.2f : ratio > 1.2f ? 1.2f : ratio;
        az += m->gravity * ratio;
    }
    /* A hovering body slides down a slope: 30 times the ground's up direction, level part
     * (FUN_0884df08). PPSSPP (Windows, 2026-12-30, bodies 16, 17, 19): the same to 0.01. */
    if (m->move_type == 2 && m->normal_fn) {
        float up[3];
        m->normal_fn(m->ground_ctx, *x, *y, up);
        ax += up[0] * 30.0f;
        ay += up[2] * 30.0f;
    }
    /* The brakes (0.4 x 30) work only on the ground (FUN_0884df08): one on the
     * velocity, one on the spin. A push of the six stops both. A turning push stops
     * them only while the body doesn't spin against it (spin . push >= 0 for both):
     * then the spin's brake, and the velocity's too unless the body is a walker
     * (+0xb6b0 0 or 1). Turning against the spin keeps both. A 0x206 brake b while it
     * runs adds to each: brake + (1 - brake) x b (+0xb67c / +0xb680). */
    float ground_brake = GROUND_BRAKE;
    if (m->move_type == 3) {
        /* A tank rolls: along its facing only 0.07 of the brake is left, all of it from
         * 60 degrees off. A standing one has it all (FUN_08b52e00 leaves a 0 vector at 0). */
        float v = sqrtf(m->vx * m->vx + m->vy * m->vy + m->vz * m->vz);
        float axes[3][3];
        oke_body_axes(*heading, m->tilt, axes);
        float along_v = v > 0.0f ? fabsf(m->vx * axes[2][0] + m->vz * axes[2][1] + m->vy * axes[2][2]) / v : 0.0f;
        float off = (1.0f - along_v) * 2.0f;
        ground_brake *= (off > 1.0f ? 1.0f : off) * 0.93f + 0.07f;
    }
    float brake = !pushed && !m->airborne ? ground_brake : 0.0f;
    float spin_brake = brake;
    if (spun && along) {
        spin_brake = 0.0f;
        if (m->move_type != 0 && m->move_type != 1)
            brake = 0.0f;
    }
    if (m->brake_t > 0.0f) {
        brake += (1.0f - brake) * m->brake;
        spin_brake += (1.0f - spin_brake) * m->brake;
        m->brake_t -= st;
        if (m->brake_t < 1e-5f)
            m->brake_t = 0.0f;
    }
    /* A speed or a spin (in radians) under 1e-5 is braked fully, whatever else runs: it
     * ends there, so a tank that has rolled out turns with its whole spin brake again. */
    if (sqrtf(m->vx * m->vx + m->vy * m->vy + m->vz * m->vz) < 1e-5f)
        brake = 1.0f;
    if (turning * DEG < 1e-5f)
        spin_brake = 1.0f;
    if (brake > 0.0f) {
        float k30 = BRAKE_RATE * brake;
        ax -= k30 * m->vx;
        ay -= k30 * m->vy;
        az -= k30 * m->vz;
    }
    if (spin_brake > 0.0f) {
        alpha -= BRAKE_RATE * spin_brake * m->omega;
        for (int i = 0; i < 2; i++)
            alpha_l[i] -= BRAKE_RATE * spin_brake * m->omega_l[i];
    }
    m->vx += ax * st;
    m->vy += ay * st;
    m->vz += az * st;
    float k = expf(-DRAG * st);
    m->vx *= k;
    m->vy *= k;
    m->vz *= k;
    /* with energy left the climb and the sink are capped by the body's +0xb694 /
     * +0xb698 (3.4e38 for the walkers) */
    if (m->powered && m->alt_up > 0.0f && m->alt_down > 0.0f)
        m->vz = m->vz > m->alt_up ? m->alt_up : m->vz < -m->alt_down ? -m->alt_down : m->vz;
    m->omega += alpha * st;
    m->omega *= expf(-SPIN_DRAG * st);
    for (int i = 0; i < 2; i++)
        m->omega_l[i] = (m->omega_l[i] + alpha_l[i] * st) * expf(-SPIN_DRAG * st);
    /* +0xb060: moving into another body loses up to 80% of that part of the
     * velocity (all 80% from 30 units/s, less below). */
    float cl = hypotf(m->contact[0], m->contact[1]);
    if (cl > 1e-4f) {
        float nx = m->contact[0] / cl, ny = m->contact[1] / cl, vn = m->vx * nx + m->vy * ny;
        if (vn < 0.0f) {
            float r = vn / -30.0f, f = r >= 1.0f ? 0.8f : r * 0.8f;
            m->vx -= f * vn * nx;
            m->vy -= f * vn * ny;
        }
    }
    float h_old = m->h, facing = *heading, x0 = *x, y0 = *y;
    if (m->solo)
        feet_note(m, facing);
    *x += m->vx * st;
    *y += m->vy * st;
    m->h += m->vz * st;
    /* the points FUN_08840130 looks at: this frame's pose (the action scripts ran before
     * the physics) on the body as the last frame left it (OKE +0xa0) */
    blend_step(m, st);
    ext_step(m);
    float feet[4][2];
    bool tilting = m->tilts && tilt_points(m, x0, y0, facing, feet);
    if (tilting)
        tilt_step(m, st, feet, heading);
    else
        *heading += m->omega * st;
    /* FUN_0884f434 before the ground test: the planted feet move the body (up and
     * down too), and the deepest of them under the body's place (+0xb104) is how
     * high the place stands over the ground when it touches. */
    float lift = walk_step(m, x, y, m->solo ? facing : *heading, h_old);
    /* FUN_0884df08 measures the ground (FUN_08840018) under the place after the
     * move and the feet's step and keeps the world height (+0x74): the port's
     * height over the ground takes the ground's change. */
    if (m->ground_fn) {
        float g = m->ground_fn(m->ground_ctx, *x, *y);
        m->h -= g - m->ground;
        m->ground = g;
    }
    /* The ground test after the move: the body touches when its place less that
     * depth is within 0.3 of the ground, and then stands at that height (the
     * planted foot on the ground; 0 without planted feet); a grounded body without
     * it becomes airborne, an airborne one with it lands. */
    bool touch = m->h - lift <= GROUND_SNAP;
    if (m->move_type == 4 && m->low_ok) {
        /* a flyer: the bottom of its outline box, as the last frame left it (+0xb168) */
        touch = m->low - lift < m->ground + GROUND_SNAP;
        if (touch)
            m->h += m->ground - m->low + lift;
    } else if (touch) {
        m->h = lift;
    }
    if (touch && m->push_t[4] <= 0.0f) { /* FUN_0883efc8: not while a jump's push runs (+0xb640) */
        if (m->airborne) {
            m->airborne = false;
            if (m->air_time > 0.1f)
                m->landed = true;
        }
    } else if (!m->airborne) {
        m->airborne = true;
        m->air_time = 0.0f;
    }
    if (!m->airborne && m->move_type == 4 && m->low_ok)
        m->ground_hits++;
    /* The fall's speed isn't cleared at the touch: the ground's brake takes 0.4 of it a
     * frame, and until it is under 1 unit/s the body counts as landing (+0xb6a0). */
    m->landing = !m->airborne && m->air_time > 0.1f && m->vz < -1.0f;
    if (m->airborne)
        m->air_time += st;
    /* FUN_0884f434: a planted foot's time goes down by the step and counts as
     * spent under 1e-5 (stored as 0). Without that rule the float dust of n
     * steps kept the foot that had just been lifted planted one step more, and
     * the mean with the new foot nearly stopped the body once a step (gap 2:
     * the HUD speed fell to 42 km/h every 8 frames). */
    for (int i = 0; i < 4; i++)
        if (m->foot_t[i] > 0.0f) {
            m->foot_t[i] -= st;
            if (m->foot_t[i] < 1e-5f)
                m->foot_t[i] = 0.0f;
        }
}

void oke_motion_step(OkeMotion *m, float dt, float *x, float *y, float *heading)
{
    /* CBattleOkeAction::Update (FUN_08859390) runs once a game frame with the frame's
     * step, 1/30 s at the game's 30 fps (FUN_0884c818), before the physics: a pose's
     * time is spent in whole 30 Hz frames, so a script plays at the game's pace.
     * Stepped at the display's 1/60 s the poses ended up to half a frame sooner and
     * the turn script turned about a third faster than in PPSSPP (gap 2). The
     * physics (FUN_088407a0 -> FUN_0884df08) follows in the same frame with the same
     * step, so the body, its pose blend and its feet move 30 times a second, as on
     * the PSP (since 2026-12-20; before, in 1/60 s steps on every display frame). */
    m->step_pushes = 0;
    for (m->script_clock += dt; m->script_clock >= 1.0f / 30.0f - 1e-6f; m->script_clock -= 1.0f / 30.0f) {
        run_script(m, 1.0f / 30.0f, *heading, 0);
        run_script(m, 1.0f / 30.0f, *heading, 1);
        /* FUN_08859390: once the body script is done (FUN_08858bb4: past its last
         * command, or at its last one when that is pose 0, the stance every body
         * script ends on) the idle script 0 starts over (FUN_088595f4 -> FUN_08858b2c:
         * counter 0). So that last pose 0 starts its blend and the script hands over
         * at once instead of playing it out, and the idle script (pose 0 alone)
         * restarts its blend every frame. */
        if (m->s && m->script >= 0 && script_done(m)) {
            m->script = 0;
            m->pc = 0;
            m->wait = 0.0f;
        }
        physics_step(m, 1.0f / 30.0f, x, y, heading);
        m->frames++;
    }
    while (*heading > 180.0f)
        *heading -= 360.0f;
    while (*heading < -180.0f)
        *heading += 360.0f;
}

/* ---- OKE EDIT's S PLAY ---- */

void oke_motion_list_reset(OkeMotion *m, const OkeScripts *s)
{
    oke_motion_reset(m, s);
    m->solo = true;
    m->blend_total = 1.0f; /* COkeMotion::Start (FUN_08a6bddc): pose 0, blending from itself */
    m->pc = s ? s->count[0] : 0;
    m->airborne = true; /* +0xb6ac = 1 (CBattleOke's constructor) */
}

void oke_motion_list_start(OkeMotion *m, int loops)
{
    if (!m->s)
        return;
    end_pushes(m);
    m->script = 0;
    m->pc = 0;
    m->wait = 0.0f;
    m->loop_count = loops;
    m->loop_key = 0; /* +0x24 (FUN_08849334) */
    memset(m->trigger, 0, sizeof m->trigger);
    m->trigger_pod = 0;
    /* FUN_08858c30: a script that starts with 0x210 has its type from the start */
    const OkeScriptCmd *c = m->s->count[0] > 0 ? &m->s->cmds[m->s->first[0]] : NULL;
    m->pose_type[0] = c && c->cmd == 0x210 ? c->value : 0;
}

void oke_motion_list_stop(OkeMotion *m, float altitude)
{
    end_pushes(m);
    m->loop_count = m->loop_key = 0;
    m->vx = m->vy = m->vz = m->omega = m->omega_l[0] = m->omega_l[1] = 0.0f;
    m->walk[0] = m->walk[1] = m->walk[2] = 0.0f;
    m->h = altitude;
    m->airborne = true;
    m->wlayer = false; /* FUN_08a6c300 */
}

void oke_motion_list_physics(OkeMotion *m, float dt, bool physics, float *x, float *y, float *heading)
{
    if (!m->s || dt <= 0.0f)
        return;
    if (physics) {
        physics_step(m, dt, x, y, heading);
    } else {
        blend_step(m, dt);
        ext_step(m);
    }
    while (*heading > 180.0f)
        *heading -= 360.0f;
    while (*heading < -180.0f)
        *heading += 360.0f;
}

void oke_motion_list_run(OkeMotion *m, float dt, float heading)
{
    run_script(m, dt, heading, 0);
}

/* ---- OKE EDIT's MOTION_TEST ---- */

/* FUN_08858c30: a script's type is its first command's when that is 0x210, else the
 * table's (0x08bd693c). The table has 0x61 numbers; the game reads on past it for the
 * scripts after those, and so does this: what it finds there is no type for most of
 * them, so they don't play. */
static int script_type(const OkeMotion *m, int script)
{
    const OkeScriptCmd *c = &m->s->cmds[m->s->first[script]];
    return c->cmd == 0x210 ? c->value : (int)gamedata_word(SCRIPT_TYPES + 4u * (uint32_t)script, 0);
}

static void body_script(OkeMotion *m, int script, int type)
{
    m->script = script;
    m->pc = 0;
    m->wait = 0.0f;
    m->pose_type[0] = type;
}

static void layer_script(OkeMotion *m, int script, int type)
{
    m->wscript = script;
    m->wpc = 0;
    m->wwait = 0.0f;
    m->wdone = false;
    m->pose_type[1] = type;
}

void oke_motion_set_script(OkeMotion *m, int script)
{
    /* The game stops with an assert on a script without commands. */
    if (!m->s || script < 0 || script >= OKE_SCRIPTS || m->s->count[script] <= 0)
        return;
    int type = script_type(m, script);
    if (type == 1 || type == 3) { /* FUN_088433cc */
        if (m->wscript == script && !m->wdone)
            return;
        if (type != 3)
            for (int i = 0; i < OKE_ATTACKS; i++) /* FUN_088494a4 */
                m->attack_t[i] = 0.0f;
        if (type != 3)
            m->dash_dust = false;
        layer_script(m, script, type);
        return;
    }
    if (type != 0 && type != 2)
        return;
    if (type == 2) {
        m->wscript = -1;
        m->wdone = false;
        m->wlayer = false;
        m->turn_queue = -1;
    }
    /* FUN_0884321c: the running script goes on, but for the reactions to a hit */
    if (m->script == script && !(script >= 0x57 && script <= 0x60))
        return;
    end_pushes(m);
    m->loop_count = m->loop_key = 0;
    body_script(m, script, type);
    script_set(m);
}

/* FUN_08858bb4 */
static bool script_over(const OkeMotion *m, int script, int pc)
{
    int n = m->s->count[script];
    return pc >= n || (pc == n - 1 && m->s->cmds[m->s->first[script] + pc].cmd == 0);
}

void oke_motion_action(OkeMotion *m, float dt, float heading)
{
    if (!m->s || m->script < 0 || dt <= 0.0f)
        return;
    run_script(m, dt, heading, 0);
    run_script(m, dt, heading, 1);
    if (script_over(m, m->script, m->pc) && m->s->count[0] > 0)
        body_script(m, 0, script_type(m, 0));
    if (m->wscript >= 0 && script_over(m, m->wscript, m->wpc)) {
        int next = m->wscript + 5;
        if (m->wscript >= 0x2a && m->wscript <= 0x2e && m->s->count[next] > 0)
            layer_script(m, next, script_type(m, next));
        m->wdone = true;
    }
}
