/* The knock-down ragdoll, CRagdoll (CBattleOke +0x20e0). Hand-written from the
 * game's behaviour; the function names in the comments are the EBOOT's. See
 * ragdoll.h for the frames and docs/battle.md ("Knock-down ragdoll") for the status. */
#include "ragdoll.h"

#include <math.h>
#include <string.h>

#define PI_F 3.1415927f
#define TWO_PI_F 6.2831855f
#define DEG_F 0.017453292f

/* Data words the step reads (EBOOT data at 0x08c855c4.., and the five the start-up
 * code at 0x08a3e3b0 stores at 0x08cd1c44..54). */
#define RAG_SUBSTEPS 1          /* 0x08c855c4 */
#define RAG_TILT_MAX 60         /* 0x08c855c8, degrees (an int) */
#define RAG_SPEED_MAX 300.0f    /* 0x08c855cc */
#define RAG_SPIN_MAX 1440.0f    /* 0x08c855d0, degrees a second */
#define RAG_THROW_MIN 70.0f     /* 0x08c855d4 */
#define RAG_THROW_MAX 100.0f    /* 0x08c855d8 */
#define RAG_HIT_SHARE 50        /* 0x08c855dc (an int, percent of the mass) */
#define RAG_IMPACT_LO 20.0f     /* 0x08c855e0 */
#define RAG_IMPACT_HI 50.0f     /* 0x08c855e4 */
#define RAG_CHILD_TORQUE 0.1f   /* 0x08c855f0 */
#define RAG_JOINT_TORQUE 0.125f /* 0x08c855f4 */
#define RAG_PUSH 300.0f         /* 0x08c855f8 */
#define RAG_DAMP 0.98f          /* 0x08c855fc, per sub-step: pow(0.98, 1 / sub-steps) (FUN_08a37b70) */
#define RAG_LAG_SPEED 50.0f     /* 0x08c85604 */
#define RAG_JOINT_DAMP 0.8f     /* 0x08c85608 */
#define RAG_SPIN_START 720      /* 0x08c8561c, degrees a second (an int) */
#define RAG_SETTLE_SPEED 12.0f  /* 0x08cd1c48 */
#define RAG_SETTLE_SPIN 1.2f    /* 0x08cd1c4c */
#define RAG_TIMER 0.5f          /* 0x08cd1c54 */
#define RAG_FRICTION 0.7f       /* 0x08cd1c44 */
#define RAG_RESTITUTION 0.4f    /* 0x08cd1c50 */
#define RAG_HOLD_SPRING 100000.0f /* 0x08c855e8 */
#define RAG_HOLD_DAMP 0.0f      /* 0x08c855ec */
#define RAG_REST_BAND 0.0f      /* 0x08c85638 */

/* ---- vectors, quaternions, matrices (the game's VFPU helpers) ---- */

static void v3_set(float *o, float x, float y, float z) { o[0] = x; o[1] = y; o[2] = z; }
static void v3_copy(float *o, const float *a) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; }
static void v3_add(float *o, const float *a, const float *b) /* FUN_08b52bf8 */
{
    o[0] = a[0] + b[0];
    o[1] = a[1] + b[1];
    o[2] = a[2] + b[2];
}
static void v3_sub(float *o, const float *a, const float *b) /* FUN_08b52c30 */
{
    o[0] = a[0] - b[0];
    o[1] = a[1] - b[1];
    o[2] = a[2] - b[2];
}
static void v3_scale(float *o, float s, const float *a) /* FUN_08b52d38 */
{
    o[0] = a[0] * s;
    o[1] = a[1] * s;
    o[2] = a[2] * s;
}
static float v3_dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; } /* FUN_08b52d90 */
static float v3_len(const float *a) { return sqrtf(v3_dot(a, a)); } /* FUN_08b52e30 */
static void v3_cross(float *o, const float *a, const float *b) /* FUN_08b52db0 */
{
    float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    v3_copy(o, r);
}
static void v3_norm(float *o, const float *a) /* FUN_08b52e00 */
{
    float l = v3_len(a);
    float k = l > 0.0f ? 1.0f / l : 0.0f;
    v3_scale(o, k, a);
}
static void v3_lerp(float *o, float t, const float *a, const float *b) /* FUN_08b52cc0: a + (b - a) t */
{
    for (int i = 0; i < 3; i++)
        o[i] = a[i] + (b[i] - a[i]) * t;
}

static void q_mul(float *o, const float *a, const float *b) /* FUN_08b53910: a * b */
{
    float r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                  a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                  a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                  a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    memcpy(o, r, sizeof r);
}
static void q_conj(float *o, const float *a) /* FUN_08b539f8 */
{
    o[0] = -a[0];
    o[1] = -a[1];
    o[2] = -a[2];
    o[3] = a[3];
}
static void q_norm(float *o, const float *a) /* FUN_08b539d8 */
{
    float l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2] + a[3] * a[3]);
    float k = l > 0.0f ? 1.0f / l : 0.0f;
    for (int i = 0; i < 4; i++)
        o[i] = a[i] * k;
}
static void q_ident(float *o) { o[0] = o[1] = o[2] = 0.0f; o[3] = 1.0f; }

void rag_quat_rotate(const float q[4], const float v[3], float out[3])
{
    float p[4] = {v[0], v[1], v[2], 0.0f}, c[4], t[4];
    q_conj(c, q);
    q_mul(t, q, p);
    q_mul(t, t, c);
    v3_copy(out, t);
}

void rag_quat_axis(float angle, const float axis[3], float out[4])
{
    float s = sinf(angle * 0.5f);
    out[0] = axis[0] * s;
    out[1] = axis[1] * s;
    out[2] = axis[2] * s;
    out[3] = cosf(angle * 0.5f);
}

/* 4x4 matrices: four columns of four (m[c * 4 + r]), as the gum keeps them. */
static void m_ident(float *m)
{
    memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}
static void m_from_quat(float *m, const float *q, const float *t) /* FUN_08b53868, then the place */
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    m[0] = 1.0f - 2.0f * (y * y + z * z);
    m[1] = 2.0f * (x * y + z * w);
    m[2] = 2.0f * (x * z - y * w);
    m[3] = 0.0f;
    m[4] = 2.0f * (x * y - z * w);
    m[5] = 1.0f - 2.0f * (x * x + z * z);
    m[6] = 2.0f * (y * z + x * w);
    m[7] = 0.0f;
    m[8] = 2.0f * (x * z + y * w);
    m[9] = 2.0f * (y * z - x * w);
    m[10] = 1.0f - 2.0f * (x * x + y * y);
    m[11] = 0.0f;
    m[12] = t ? t[0] : 0.0f;
    m[13] = t ? t[1] : 0.0f;
    m[14] = t ? t[2] : 0.0f;
    m[15] = 1.0f;
}
static void m_mul(float *o, const float *a, const float *b) /* FUN_08b531cc: a * b */
{
    float r[16];
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++)
            r[c * 4 + i] = a[0 * 4 + i] * b[c * 4 + 0] + a[1 * 4 + i] * b[c * 4 + 1] + a[2 * 4 + i] * b[c * 4 + 2] +
                           a[3 * 4 + i] * b[c * 4 + 3];
    memcpy(o, r, sizeof r);
}
static void m_point(float *o, const float *m, const float *p) /* FUN_08b5317c with w = 1 */
{
    float r[3];
    for (int i = 0; i < 3; i++)
        r[i] = m[0 + i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i];
    v3_copy(o, r);
}
static void m_dir(float *o, const float *m, const float *v) /* FUN_08b5317c with w = 0 */
{
    float r[3];
    for (int i = 0; i < 3; i++)
        r[i] = m[0 + i] * v[0] + m[4 + i] * v[1] + m[8 + i] * v[2];
    v3_copy(o, r);
}
static void m_dir_t(float *o, const float *m, const float *v) /* the transposed turn (FUN_08b53244 first) */
{
    float r[3];
    for (int i = 0; i < 3; i++)
        r[i] = m[i * 4 + 0] * v[0] + m[i * 4 + 1] * v[1] + m[i * 4 + 2] * v[2];
    v3_copy(o, r);
}
static void m_rigid_inv(float *o, const float *m) /* FUN_08b53270 */
{
    float r[16];
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 3; i++)
            r[c * 4 + i] = m[i * 4 + c];
    r[3] = r[7] = r[11] = 0.0f;
    float t[3];
    m_dir_t(t, m, &m[12]);
    r[12] = -t[0];
    r[13] = -t[1];
    r[14] = -t[2];
    r[15] = m[15];
    memcpy(o, r, sizeof r);
}
static void m_quat(float *q, const float *m) /* FUN_08b53680 */
{
    float m0 = m[0], m5 = m[5], m10 = m[10], t = m0 + m5 + m10 + 1.0f;
    if (t > 0.01f) {
        float w = sqrtf(t) * 0.5f, s = 0.25f / w;
        q[0] = (m[6] - m[9]) * s;
        q[1] = (m[8] - m[2]) * s;
        q[2] = (m[1] - m[4]) * s;
        q[3] = w;
    } else if (m5 < m0 && m10 < m0) {
        float x = sqrtf(((m0 + 1.0f) - m5) - m10) * 0.5f, s = 0.25f / x;
        q[0] = x;
        q[1] = (m[4] + m[1]) * s;
        q[2] = (m[8] + m[2]) * s;
        q[3] = (m[6] - m[9]) * s;
    } else if (!(m5 < m0) && m10 < m5) {
        float y = sqrtf(((m5 + 1.0f) - m10) - m0) * 0.5f, s = 0.25f / y;
        q[0] = (m[4] + m[1]) * s;
        q[1] = y;
        q[2] = (m[9] + m[6]) * s;
        q[3] = (m[8] - m[2]) * s;
    } else {
        float z = sqrtf(((m10 + 1.0f) - m0) - m5) * 0.5f, s = 0.25f / z;
        q[0] = (m[8] + m[2]) * s;
        q[1] = (m[9] + m[6]) * s;
        q[2] = z;
        q[3] = (m[1] - m[4]) * s;
    }
}

/* 3x3 matrices: three columns of three. */
static void m3_mul(float *o, const float *a, const float *b) /* FUN_08b52f00 */
{
    float r[9];
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 3; i++)
            r[c * 3 + i] = a[0 * 3 + i] * b[c * 3 + 0] + a[1 * 3 + i] * b[c * 3 + 1] + a[2 * 3 + i] * b[c * 3 + 2];
    memcpy(o, r, sizeof r);
}
static void m3_trans(float *o, const float *a) /* FUN_08b52fdc */
{
    float r[9];
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 3; i++)
            r[c * 3 + i] = a[i * 3 + c];
    memcpy(o, r, sizeof r);
}
static void m3_vec(float *o, const float *m, const float *v) /* FUN_08b52eb4 */
{
    float r[3];
    for (int i = 0; i < 3; i++)
        r[i] = m[0 + i] * v[0] + m[3 + i] * v[1] + m[6 + i] * v[2];
    v3_copy(o, r);
}
static void m3_diag_inv(float *o, const float *a) /* FUN_08b53030 on the diagonal inertias it gets */
{
    memset(o, 0, 9 * sizeof(float));
    o[0] = a[0] != 0.0f ? 1.0f / a[0] : 0.0f;
    o[4] = a[4] != 0.0f ? 1.0f / a[4] : 0.0f;
    o[8] = a[8] != 0.0f ? 1.0f / a[8] : 0.0f;
}

static float wrap_pi(float a)
{
    if (a < -PI_F) {
        a -= (float)(int)(a * 0.15915494f) * TWO_PI_F;
        if (a < -PI_F)
            a += TWO_PI_F;
    } else if (PI_F < a) {
        a -= (float)(int)(a * 0.15915494f) * TWO_PI_F;
        if (PI_F < a)
            a -= TWO_PI_F;
    }
    return a;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float clamp_lohi(float v, float lo, float hi) /* FUN_08a39fb4's: lo wins over hi */
{
    float m = v < hi ? v : hi;
    return m < lo ? lo : m;
}

/* ---- Euler angles: Y, then X, then Z (q = qY qX qZ) ---- */

static void euler_quat(float *q, const float *e) /* FUN_08a374bc */
{
    float qz[4] = {0.0f, 0.0f, sinf(e[2] * 0.5f), cosf(e[2] * 0.5f)};
    float qx[4] = {sinf(e[0] * 0.5f), 0.0f, 0.0f, cosf(e[0] * 0.5f)};
    float qy[4] = {0.0f, sinf(e[1] * 0.5f), 0.0f, cosf(e[1] * 0.5f)};
    q_mul(q, qx, qz);
    q_mul(q, qy, q);
}

static void quat_euler(float *e, const float *q, int z_first) /* FUN_08a377e4 */
{
    float x = q[0], y = q[1], z = q[2], w2 = q[3] * 2.0f;
    float sx = w2 * x - y * 2.0f * z, z2 = z * 2.0f, yy2 = y * 2.0f * y;
    if (0.99995f < sx || sx < -0.99995f) {
        float c = (1.0f - yy2) - z2 * z;
        e[0] = asinf(clampf(sx, -1.0f, 1.0f));
        if (!z_first) {
            e[1] = atan2f(w2 * y - z2 * x, c);
            e[2] = 0.0f;
        } else {
            e[1] = 0.0f;
            e[2] = atan2f(w2 * z - x * 2.0f * y, c);
        }
    } else {
        float c = 1.0f - x * 2.0f * x;
        e[0] = asinf(sx);
        e[1] = atan2f(z2 * x + w2 * y, c - yy2);
        e[2] = atan2f(x * 2.0f * y + w2 * z, c - z2 * z);
    }
}

static void quat_euler_y0(float *e, const float *q) /* FUN_08a3759c: Y locked */
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    e[0] = atan2f((y * z - w * x) * -2.0f, 1.0f - (x * x + y * y) * 2.0f);
    e[1] = 0.0f;
    e[2] = atan2f((x * y - w * z) * -2.0f, 1.0f - (y * y + z * z) * 2.0f);
}

static void quat_euler_x0(float *e, const float *q) /* FUN_08a37664: X locked */
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    e[0] = 0.0f;
    e[1] = atan2f((x * z + w * y) * 2.0f, 1.0f - (x * x + y * y) * 2.0f);
    e[2] = atan2f((x * y + w * z) * 2.0f, 1.0f - (x * x + z * z) * 2.0f);
}

static void quat_euler_z0(float *e, const float *q) /* FUN_08a37724: Z locked */
{
    float x = q[0], y = q[1], z = q[2], w = q[3];
    e[0] = atan2f((y * z - w * x) * -2.0f, 1.0f - (x * x + z * z) * 2.0f);
    e[1] = atan2f((x * z - w * y) * -2.0f, 1.0f - (y * y + z * z) * 2.0f);
    e[2] = 0.0f;
}

/* FUN_08a37a24: an angle moved by d, stopped at the limits (unless they are the
 * whole turn), where the joint's speed is zeroed; then wrapped into +-pi. */
static float joint_move(float a, float d, float lo, float hi, float *speed)
{
    d += a;
    if (lo != -PI_F || hi != PI_F) {
        if (d < lo) {
            *speed = 0.0f;
            d = lo;
        } else if (hi < d) {
            *speed = 0.0f;
            d = hi;
        }
    }
    return wrap_pi(d);
}

/* FUN_08a39fb4: a part's turn kept inside its limits (the start's pose). */
static void limit_quat(float *q, const float *lo, const float *hi, uint32_t flags)
{
    float e[3];
    if (flags & 8) {
        quat_euler(e, q, 1);
        if (fabsf(e[1] - PI_F) < 0.001f) {
            e[0] = PI_F - e[0];
            e[2] += PI_F;
        }
        e[0] = clamp_lohi(wrap_pi(e[0]), lo[0], hi[0]);
        e[2] = clamp_lohi(wrap_pi(e[2]), lo[2], hi[2]);
        e[1] = 0.0f;
    } else if (flags & 0x10) {
        quat_euler(e, q, 0);
        if (fabsf(e[2] - PI_F) < 0.001f) {
            e[0] = PI_F - e[0];
            e[1] += PI_F;
        }
        e[0] = clamp_lohi(wrap_pi(e[0]), lo[0], hi[0]);
        e[1] = clamp_lohi(wrap_pi(e[1]), lo[1], hi[1]);
        e[2] = 0.0f;
    } else if (flags & 0x20) {
        quat_euler(e, q, 0);
        e[0] = 0.0f;
        e[1] = clamp_lohi(e[1], lo[1], hi[1]);
        e[2] = clamp_lohi(e[2], lo[2], hi[2]);
    } else {
        return;
    }
    euler_quat(q, e);
}

/* ---- the rigid body record ---- */

/* FUN_08a380b4: the world matrix, the inertia turned into the world and the centre
 * of mass in the world, from the place and turn. */
static void rigid_derive(RagRigid *b)
{
    float rot[9], rt[9];
    float m4[16];
    m_from_quat(m4, b->q, NULL);
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 3; i++)
            rot[c * 3 + i] = m4[c * 4 + i];
    m3_trans(rt, rot);
    m3_mul(b->Iw, rot, b->I);
    m3_mul(b->Iw, b->Iw, rt);
    m3_mul(b->Iwinv, rot, b->Iinv);
    m3_mul(b->Iwinv, b->Iwinv, rt);
    memcpy(b->m, m4, sizeof m4);
    b->m[12] = b->pos[0];
    b->m[13] = b->pos[1];
    b->m[14] = b->pos[2];
    b->m[15] = 1.0f;
    m_point(b->comw, b->m, b->com);
}

static void rigid_clear_forces(RagRigid *b) /* FUN_08a38298 */
{
    v3_set(b->force, 0.0f, 0.0f, 0.0f);
    v3_set(b->torque, 0.0f, 0.0f, 0.0f);
}

/* FUN_08a37bb4: Euler's equations with a diagonal inertia. */
static void euler_rate(float *o, const float *I, const float *w, const float *t)
{
    o[0] = (t[0] - (I[8] - I[4]) * w[1] * w[2]) / I[0];
    o[1] = (t[1] - (I[0] - I[8]) * w[2] * w[0]) / I[4];
    o[2] = (t[2] - (I[4] - I[0]) * w[0] * w[1]) / I[8];
}

/* FUN_08a37e00: the spin stepped by fourth-order Runge-Kutta in the body's frame. */
static void spin_rk4(float dt, float *w_out, float *dw_out, const float *w0, const float *t, const float *I)
{
    float k1[3], k2[3], k3[3], k4[3], s[3], w[3];
    euler_rate(k1, I, w0, t);
    v3_scale(s, dt * 0.5f, k1);
    v3_add(w, w0, s);
    euler_rate(k2, I, w, t);
    v3_scale(s, dt * 0.5f, k2);
    v3_add(w, w0, s);
    euler_rate(k3, I, w, t);
    v3_scale(s, dt, k3);
    v3_add(w, w0, s);
    euler_rate(k4, I, w, t);
    v3_add(s, k2, k3);
    v3_scale(s, 2.0f, s);
    v3_add(s, s, k1);
    v3_add(s, s, k4);
    v3_scale(dw_out, dt / 6.0f, s);
    v3_add(w_out, w0, dw_out);
}

/* FUN_08a382c0: one step of the whole body under its force and torque. */
static void rigid_integrate(RagRigid *b, float dt)
{
    float a[3], d[3];
    v3_scale(a, 1.0f / b->mass, b->force);
    v3_scale(d, dt, a);
    v3_add(b->vel, b->vel, d);
    float v = v3_len(b->vel);
    if (RAG_SPEED_MAX < v)
        v3_scale(b->vel, RAG_SPEED_MAX / v, b->vel);
    v3_scale(d, dt, b->vel);
    v3_add(b->pos, b->pos, d);
    /* FUN_08a37fc4: spin and torque into the body's frame, Runge-Kutta, back out */
    {
        float c[4], wb[3], tb[3], nw[3], ndw[3];
        q_conj(c, b->q);
        rag_quat_rotate(c, b->spin, wb);
        rag_quat_rotate(c, b->torque, tb);
        spin_rk4(dt, nw, ndw, wb, tb, b->I);
        rag_quat_rotate(b->q, nw, b->spin);
        rag_quat_rotate(b->q, ndw, b->dspin);
    }
    float w = v3_len(b->spin);
    if (RAG_SPIN_MAX * DEG_F < w)
        v3_scale(b->spin, (RAG_SPIN_MAX * DEG_F) / w, b->spin);
    float h[4] = {b->spin[0] * 0.5f, b->spin[1] * 0.5f, b->spin[2] * 0.5f, 0.0f}, dq[4];
    q_mul(dq, h, b->q);
    for (int i = 0; i < 4; i++)
        b->q[i] += dq[i] * dt;
    q_norm(b->q, b->q);
    v3_scale(b->vel, RAG_DAMP, b->vel);
    v3_scale(b->spin, RAG_DAMP, b->spin);
}

/* ---- setup ---- */

bool ragdoll_setup(Ragdoll *r, const OkeScripts *s, float gravity, float mass, int kind, int body)
{
    memset(r, 0, sizeof *r);
    q_ident(r->q);
    r->state = 3; /* FUN_08a384bc */
    r->getup = 0x60;
    if (!s || s->n_bones < 1 || s->n_boxes < 1)
        return false;
    r->n_parts = s->n_bones > RAG_PARTS ? RAG_PARTS : s->n_bones;
    r->gravity = gravity;
    r->mass = mass;
    r->kind = kind;
    r->body = body;
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        p->parent = s->parent[i];
        v3_copy(p->t, s->pivot[i]);
        v3_copy(p->pivot, s->pivot[i]);
        q_ident(p->q);
        v3_copy(p->lmin, s->lim[i][0]);
        v3_copy(p->lmax, s->lim[i][1]);
        /* the first axis found with both limits 0: Y, else X, else Z */
        if (p->lmin[1] == 0.0f && p->lmax[1] == 0.0f)
            p->flags |= 8;
        else if (p->lmin[0] == 0.0f && p->lmax[0] == 0.0f)
            p->flags |= 0x20;
        else if (p->lmin[2] == 0.0f && p->lmax[2] == 0.0f)
            p->flags |= 0x10;
    }
    /* the boxes (CBattleOke +0x98b0): corners, centre, size, volume */
    float lo[3] = {3.4028235e+38f, 3.4028235e+38f, 3.4028235e+38f};
    float hi[3] = {-3.4028235e+38f, -3.4028235e+38f, -3.4028235e+38f};
    float vol = 0.0f;
    int n_used = 0;
    r->n_boxes = s->n_boxes > RAG_BOXES ? RAG_BOXES : s->n_boxes;
    for (int j = 0; j < r->n_boxes; j++) {
        const OkeBox *ob = &s->box[j];
        RagBox *bx = &r->box[j];
        bx->bone = ob->bone;
        if (ob->bone < 0 || ob->bone >= r->n_parts) {
            bx->bone = -1;
            continue;
        }
        RagPart *p = &r->part[ob->bone];
        if (p->n_box < 4)
            p->box[p->n_box++] = j;
        v3_copy(bx->c, ob->c);
        v3_copy(bx->size, ob->s);
        n_used++;
        float a[3], b2[3];
        for (int k = 0; k < 3; k++) {
            a[k] = ob->c[k] + ob->s[k] * 0.5f;
            b2[k] = ob->c[k] - ob->s[k] * 0.5f;
        }
        for (int c = 0; c < 8; c++)
            for (int k = 0; k < 3; k++)
                bx->corner[c][k] = (c >> k) & 1 ? b2[k] : a[k];
        for (int k = 0; k < 3; k++) {
            float mn = a[k] < b2[k] ? a[k] : b2[k], mx = a[k] > b2[k] ? a[k] : b2[k];
            if (mn < lo[k])
                lo[k] = mn;
            if (hi[k] < mx)
                hi[k] = mx;
        }
        bx->vol = ob->s[0] * ob->s[1] * ob->s[2];
        vol += bx->vol;
    }
    if (n_used < 1 || vol == 0.0f)
        return false;
    for (int j = 0; j < r->n_boxes; j++)
        if (r->box[j].bone >= 0)
            r->box[j].mass = r->box[j].vol / vol * mass;
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        float v = 0.0f, m = 0.0f;
        for (int k = 0; k < p->n_box; k++) {
            v += r->box[p->box[k]].vol;
            m += r->box[p->box[k]].mass;
        }
        p->r.vol = v;
        p->r.mass = m;
    }
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        if (p->n_box == 0)
            continue; /* centre 0, no inertia */
        float c[3] = {0.0f, 0.0f, 0.0f}, d[3];
        for (int k = 0; k < p->n_box; k++) {
            const RagBox *bx = &r->box[p->box[k]];
            v3_scale(d, bx->mass, bx->c);
            v3_add(c, c, d);
        }
        v3_scale(p->r.com, 1.0f / p->r.mass, c);
        float ixx = 0.0f, iyy = 0.0f, izz = 0.0f;
        for (int k = 0; k < p->n_box; k++) {
            const RagBox *bx = &r->box[p->box[k]];
            float sy = bx->size[1] * bx->size[1], sz = bx->size[2] * bx->size[2], sx = bx->size[0] * bx->size[0];
            float m = bx->mass, m12 = m * 0.083333336f;
            v3_sub(d, p->r.com, bx->c);
            ixx += m12 * (sy + sz) + m * (d[1] * d[1] + d[2] * d[2]);
            iyy += m12 * (sz + sx) + m * (d[2] * d[2] + d[0] * d[0]);
            izz += m12 * (sx + sy) + m * (d[0] * d[0] + d[1] * d[1]);
        }
        memset(p->r.I, 0, sizeof p->r.I);
        p->r.I[0] = ixx;
        p->r.I[4] = iyy;
        p->r.I[8] = izz;
        m3_diag_inv(p->r.Iinv, p->r.I);
    }
    float ex = hi[0] - lo[0], ey = hi[1] - lo[1], ez = hi[2] - lo[2];
    r->b.mass = mass;
    r->b.vol = ex * ey * ez;
    v3_copy(r->b.com, r->part[0].r.com);
    memset(r->b.I, 0, sizeof r->b.I);
    r->b.I[0] = (ey * ey + ez * ez) * 0.083333336f * mass;
    r->b.I[4] = (ez * ez + ex * ex) * 0.083333336f * mass;
    r->b.I[8] = (ex * ex + ey * ey) * 0.083333336f * mass;
    m3_diag_inv(r->b.Iinv, r->b.I);
    return true;
}

/* ---- matrices of the parts ---- */

/* FUN_08a38ef0 / FUN_08a38d2c: every part's world matrix from its place and turn in
 * the parent's, parents first (the root: in the world). */
static void part_matrices(Ragdoll *r)
{
    for (int i = 0; i < r->n_parts; i++)
        r->part[i].flags |= 1;
    for (int i = 0; i < r->n_parts; i++) {
        int stack[RAG_PARTS], n = 0, k = i;
        if (!(r->part[k].flags & 1))
            continue;
        for (;;) {
            RagPart *p = &r->part[k];
            int par = p->parent;
            if (par >= 0 && par < r->n_parts && (r->part[par].flags & 1) && n < RAG_PARTS) {
                stack[n++] = k;
                k = par;
                continue;
            }
            float local[16];
            m_from_quat(local, p->q, p->t);
            if (par >= 0 && par < r->n_parts)
                m_mul(p->r.m, r->part[par].r.m, local);
            else
                memcpy(p->r.m, local, sizeof local);
            p->flags &= ~1u;
            if (n == 0)
                break;
            k = stack[--n];
        }
    }
}

/* FUN_08a38f7c: each box's centre in the world. */
static void box_centres(Ragdoll *r)
{
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        for (int k = 0; k < p->n_box; k++) {
            RagBox *bx = &r->box[p->box[k]];
            m_point(bx->cw, p->r.m, bx->c);
        }
    }
}

/* FUN_08a39044: the pose shown: no root offset, bone 0 the body's turn, the rest
 * the parts' turns in their parents. */
static void pose_from_parts(Ragdoll *r)
{
    v3_set(r->pose.root, 0.0f, 0.0f, 0.0f);
    if (r->state < 0 || r->state > 3) {
        /* not reached: the state is always 3 */
    } else if (r->state == 2) {
        v3_copy(r->place, r->part[0].r.pos);
        memcpy(r->pose.q[0], r->part[0].r.q, sizeof r->pose.q[0]);
    } else {
        v3_copy(r->place, r->b.pos);
        memcpy(r->pose.q[0], r->b.q, sizeof r->pose.q[0]);
    }
    for (int i = 1; i < r->n_parts; i++)
        memcpy(r->pose.q[i], r->part[i].q, sizeof r->pose.q[i]);
}

/* ---- start ---- */

/* FUN_08a38c48: the flags and the timer for a flyer's hover or fall, or a body on
 * the ground. */
static void set_mode(Ragdoll *r, bool fall, bool first)
{
    uint32_t old = r->flags;
    float old_t = r->timer;
    r->flags = old & ~0x230u;
    if (r->kind == 4) {
        r->flags |= 8;
        if (!fall)
            r->flags |= 0x38;
        else
            r->flags |= 0x208;
        r->timer = 0.5f;
    } else {
        if (r->kind == 3 && r->body != 0x24)
            r->flags |= 0x10;
        r->timer = RAG_TIMER;
    }
    if (!first) {
        r->timer *= 0.5f;
        if ((r->kind != 4 || (old & 0x200)) && r->timer < old_t)
            r->timer = old_t;
    }
}

/* FUN_08a3ba3c: the parts from the pose, the root placed in the world, and the box
 * round the body (its inertia). */
static void import_pose(Ragdoll *r, const OkeSkel *pose)
{
    r->pose = *pose;
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        /* FUN_08a3ba3c reads every part's place from the skeleton bone again: the
         * root's was turned into the world place by the last fall */
        v3_copy(p->t, p->pivot);
        memcpy(p->q, pose->q[i], sizeof p->q);
        if (p->flags & 0x38)
            limit_quat(p->q, p->lmin, p->lmax, p->flags);
    }
    /* the root bone's place in the body frame: the pose's root offset and the
     * bone's own (see docs/battle.md for why the root offset is added) */
    RagPart *root = &r->part[0];
    float t0[3];
    v3_add(t0, pose->root, root->t);
    rag_quat_rotate(r->q, t0, root->t);
    v3_add(root->t, root->t, r->place);
    q_mul(root->q, r->q, root->q);
    v3_copy(r->b.pos, root->t);
    memcpy(r->b.q, root->q, sizeof r->b.q);
    v3_copy(r->b.vel, r->vel);
    v3_copy(r->b.spin, r->spin);
    part_matrices(r);
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        m_quat(p->r.q, p->r.m);
        v3_set(p->r.pos, p->r.m[12], p->r.m[13], p->r.m[14]);
    }
    float inv[16];
    m_rigid_inv(inv, root->r.m);
    float lo[3] = {3.4028235e+38f, 3.4028235e+38f, 3.4028235e+38f};
    float hi[3] = {-3.4028235e+38f, -3.4028235e+38f, -3.4028235e+38f};
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        for (int k = 0; k < p->n_box; k++) {
            const RagBox *bx = &r->box[p->box[k]];
            for (int c = 0; c < 8; c++) {
                float w[3];
                m_point(w, p->r.m, bx->corner[c]);
                m_point(w, inv, w);
                for (int a = 0; a < 3; a++) {
                    if (w[a] < lo[a])
                        lo[a] = w[a];
                    if (hi[a] < w[a])
                        hi[a] = w[a];
                }
            }
        }
    }
    float ex = hi[0] - lo[0], ey = hi[1] - lo[1], ez = hi[2] - lo[2];
    memset(r->b.I, 0, sizeof r->b.I);
    r->b.I[0] = (ey * ey + ez * ez) * 0.083333336f * r->mass;
    r->b.I[4] = (ez * ez + ex * ex) * 0.083333336f * r->mass;
    r->b.I[8] = (ex * ex + ey * ey) * 0.083333336f * r->mass;
    m3_diag_inv(r->b.Iinv, r->b.I);
    v3_set(r->ext, ex, ey, ez);
    v3_set(r->ext_c, lo[0] + ex * 0.5f, lo[1] + ey * 0.5f, lo[2] + ez * 0.5f);
}

void ragdoll_start(Ragdoll *r, float altitude, bool fall, int damage, const float dir[3], const float place[3],
                   const float q[4], const OkeSkel *pose, RagRand rnd, void *user)
{
    v3_copy(r->place, place);
    memcpy(r->q, q, sizeof r->q);
    import_pose(r, pose);
    r->getup = 0x60;
    r->altitude = altitude;
    r->time = r->down_t = 0.0f;
    r->t6514 = r->impact = 0.0f;
    r->land_level = 0;
    v3_set(r->push, 0.0f, 0.0f, 0.0f);
    r->flags = (r->flags & ~8u) | 0x41;
    set_mode(r, fall, true);
    v3_copy(r->place, r->b.pos);
    q_ident(r->q);
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        v3_set(p->fsum, 0.0f, 0.0f, 0.0f);
        v3_set(p->tsum, 0.0f, 0.0f, 0.0f);
        v3_set(p->jvec, 0.0f, 0.0f, 0.0f);
    }
    /* the throw: 70-100 by the damage (30-200), x 1.5 one time in 8 */
    float sp = ((RAG_THROW_MAX - RAG_THROW_MIN) * (float)(damage - 30)) / 170.0f + RAG_THROW_MIN;
    sp = clampf(sp, RAG_THROW_MIN, RAG_THROW_MAX);
    if ((rnd(user) & 7) == 0)
        sp *= 1.5f;
    v3_scale(r->b.vel, sp, dir);
    /* the spin: a random direction (two angles) x 720 degrees a second */
    float a = ((float)(uint16_t)rnd(user) * TWO_PI_F) / 65535.0f;
    r->b.spin[0] = sinf(a);
    r->b.spin[1] = 0.0f;
    r->b.spin[2] = cosf(a);
    float e = ((float)(uint16_t)rnd(user) * TWO_PI_F) / 65535.0f;
    float ce = cosf(e);
    r->b.spin[1] = sinf(e);
    r->b.spin[0] *= ce;
    r->b.spin[2] *= ce;
    v3_scale(r->b.spin, (float)RAG_SPIN_START * DEG_F, r->b.spin);
    rigid_clear_forces(&r->b);
    v3_set(r->b.dspin, 0.0f, 0.0f, 0.0f);
    part_matrices(r);
    box_centres(r);
    /* state 3: the root part moves with the body, the others start still */
    r->flags |= 4;
    RagPart *root = &r->part[0];
    v3_copy(root->r.vel, r->b.vel);
    v3_copy(root->r.spin, r->b.spin);
    rigid_clear_forces(&root->r);
    v3_set(root->r.dspin, 0.0f, 0.0f, 0.0f);
    for (int i = 1; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        v3_set(p->r.spin, 0.0f, 0.0f, 0.0f);
        v3_set(p->r.vel, 0.0f, 0.0f, 0.0f);
        rigid_clear_forces(&p->r);
        v3_set(p->r.dspin, 0.0f, 0.0f, 0.0f);
        v3_set(p->jw, 0.0f, 0.0f, 0.0f);
    }
    rigid_derive(&r->b);
}

/* ---- the step ---- */

/* A box corner against the ground (FUN_08a391a8): when the ground at the corner is
 * above it, the contact on the whole body `b`: the corner, its arm from the body's
 * centre of mass and the ground's up direction; `depth` how far it is under. */
typedef struct RagContact {
    float p[3], n[3], arm[3];
} RagContact;

static bool ground_contact(const RagGround *g, const RagRigid *b, const float c[3], RagContact *k, float *depth)
{
    float h = g->height(g->user, c[0], c[2], NULL);
    if (h <= c[1]) {
        *depth = 0.0f;
        return false;
    }
    v3_copy(k->p, c);
    v3_sub(k->arm, c, b->comw);
    float n[3];
    g->height(g->user, c[0], c[2], n);
    v3_norm(k->n, n);
    *depth = h - c[1];
    return true;
}

/* CRagdoll::ResolveImpactCol (FUN_08a39334): the body's point at the contact moving
 * into the ground gets an impulse j = -(1 + 0.4) vn / (1/m + n . ((Iw^-1 (r x n)) x r))
 * along the up direction, plus 0.7 j of friction against its sliding; the body's
 * velocity and spin take it at once. Returns j (0: moving out), the impulse in J. */
static float resolve_impact(Ragdoll *r, RagRigid *b, const RagContact *k, float J[3])
{
    v3_set(J, 0.0f, 0.0f, 0.0f);
    float w[3], v[3], t[3];
    v3_copy(w, b->spin); /* + the extra spin, 0 here */
    v3_cross(t, w, k->arm);
    v3_add(v, b->vel, t);
    float vn = v3_dot(v, k->n);
    if (!(vn < -RAG_REST_BAND))
        return 0.0f;
    v3_cross(t, k->arm, k->n);
    m3_vec(t, b->Iwinv, t);
    v3_cross(t, t, k->arm);
    float kk = v3_dot(k->n, t);
    float j = -((RAG_RESTITUTION + 1.0f) * vn) / (1.0f / b->mass + kk);
    float slide[3];
    v3_scale(J, j, k->n);
    v3_scale(t, vn, k->n);
    v3_sub(slide, v, t);
    v3_norm(slide, slide);
    v3_scale(t, -(RAG_FRICTION * j), slide);
    v3_add(J, J, t);
    v3_scale(t, 1.0f / b->mass, J);
    v3_add(b->vel, b->vel, t);
    v3_cross(t, k->arm, J);
    m3_vec(t, b->Iwinv, t);
    v3_add(b->spin, b->spin, t);
    if (r->impact < j)
        r->impact = j;
    return j;
}

/* FUN_08a3cbf4: each part's force and torque. Its children's torque (x 0.1); each of
 * its boxes' eight corners under the ground pushes the whole body out (the impulse
 * above) and passes the part m_part / (m dt) x that impulse as a force, at the arm
 * from the corner to the part's place (the game's order: place - corner); gravity
 * pulls the part only while none of its corners touch, and a part that touches without
 * an impulse is held up by 100000 x depth x dt^2 x its mass (the 0 damping of
 * 0x08c855ec drops the speed term). The force along the arm and the torque are kept
 * in the part's frame for the joints. A body deeper than 0.1 is lifted by the rest
 * and counts as sunk (flag 0x80); any impulse sets contacts (2) and starts the down
 * timer (8). */
static void part_forces(Ragdoll *r, float dt, const RagGround *g)
{
    RagRigid *b = &r->b;
    int hits_all = 0;
    r->depth = 0.0f;
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        float along[3] = {0.0f, 0.0f, 0.0f};
        p->flags &= ~2u;
        rigid_clear_forces(&p->r);
        float wpos[3] = {p->r.m[12], p->r.m[13], p->r.m[14]};
        float comw[3], t[3], jw[3];
        m_point(comw, p->r.m, p->r.com);
        m_dir(jw, p->r.m, p->jvec);
        m_dir(t, p->r.m, p->tsum);
        v3_scale(t, RAG_CHILD_TORQUE, t);
        v3_add(p->r.torque, p->r.torque, t);
        float deepest = 0.0f;
        int touching = 0, hits = 0;
        for (int bi = 0; bi < p->n_box; bi++) {
            const RagBox *bx = &r->box[p->box[bi]];
            for (int c = 0; c < 8; c++) {
                float cw[3], depth;
                RagContact k;
                m_point(cw, p->r.m, bx->corner[c]);
                if (!g || !ground_contact(g, b, cw, &k, &depth))
                    continue;
                if (deepest <= depth)
                    deepest = depth;
                touching++;
                float J[3];
                float j = resolve_impact(r, b, &k, J);
                if (!(0.0f < j))
                    continue;
                hits_all++;
                hits++;
                if (RAG_IMPACT_LO < j / r->mass)
                    r->flags |= 0x400;
                float f[3], arm[3], n[3];
                v3_scale(f, p->r.mass / (r->mass * dt), J);
                v3_add(p->r.force, p->r.force, f);
                v3_sub(arm, wpos, k.p);
                v3_cross(t, arm, f);
                v3_add(p->r.torque, p->r.torque, t);
                v3_norm(n, arm);
                v3_scale(t, v3_dot(n, f), n);
                v3_add(along, along, t);
                p->flags |= 2;
            }
        }
        float gf[3] = {0.0f, -(r->gravity * p->r.mass), 0.0f};
        if (touching > 0)
            gf[1] = 0.0f;
        float arm[3], n[3], c[3];
        v3_sub(arm, comw, wpos);
        if (0.0f < deepest && hits == 0) {
            float a[3];
            v3_add(a, b->spin, jw);
            v3_cross(a, a, arm);
            v3_add(a, a, b->vel);
            gf[1] += p->r.mass * (RAG_HOLD_SPRING * deepest * dt * dt - a[1] * RAG_HOLD_DAMP * dt);
        }
        v3_cross(c, arm, gf);
        v3_add(p->r.torque, p->r.torque, c);
        v3_add(p->r.force, p->r.force, gf);
        v3_norm(n, arm);
        v3_scale(c, v3_dot(n, gf), n);
        v3_add(along, along, c);
        if (deepest <= r->depth)
            deepest = r->depth;
        r->depth = deepest;
        m_dir_t(p->flocal, p->r.m, along);
        m_dir_t(p->tlocal, p->r.m, p->r.torque);
    }
    if (0.1f < r->depth) {
        b->pos[1] += r->depth - 0.1f;
        r->flags |= 0x80;
    } else {
        r->flags &= ~0x80u;
    }
    if (hits_all < 1)
        r->flags &= ~2u;
    else
        r->flags |= 0x0au;
    rigid_derive(b);
}

/* FUN_08a3c78c: the whole body's force and torque. */
static void body_forces(Ragdoll *r, float dt, bool powered)
{
    RagRigid *b = &r->b;
    rigid_derive(b);
    rigid_clear_forces(b);
    b->force[1] += -(b->mass * r->gravity);
    if (r->push[0] != 0.0f || r->push[2] != 0.0f || r->push[1] != 0.0f) {
        float u[3];
        v3_norm(u, r->push);
        v3_scale(u, b->mass * RAG_PUSH, u);
        v3_add(b->force, b->force, u);
    }
    if ((r->flags & 0x20) && powered) {
        float lift = ((r->altitude + 4.0f) - (b->pos[1] + b->vel[1] * dt)) / 4.0f;
        if (0.0f < lift) {
            if (372.4f / r->gravity <= lift)
                lift = 372.4f / r->gravity;
            b->force[1] += b->mass * r->gravity * lift;
        }
    }
    float t[3];
    m_dir(t, r->part[0].r.m, r->part[0].tsum);
    v3_add(b->torque, b->torque, t);
    /* 0x08c85638 (the resting contact band) is 0: the corner loop is skipped */
}

/* FUN_08a39aa0: the whole body stepped; kept upright where it must be. */
static void body_integrate(Ragdoll *r, float dt)
{
    RagRigid *b = &r->b;
    rigid_integrate(b, dt);
    if (r->flags & 0x10) {
        float y[3] = {0.0f, 1.0f, 0.0f}, up[3], axis[3];
        rag_quat_rotate(b->q, y, up);
        float c = clampf(v3_dot(y, up), -1.0f, 1.0f);
        float tilt = acosf(c);
        float max = (float)RAG_TILT_MAX;
        if (tilt < 3.1405928f) {
            v3_cross(axis, up, y);
            v3_norm(axis, axis);
        } else {
            v3_set(axis, b->spin[0], 0.0f, b->spin[2]);
            float l = v3_len(axis);
            if (0.0001f < l)
                v3_scale(axis, -1.0f / l, axis);
            else
                v3_set(axis, 1.0f, 0.0f, 0.0f);
        }
        if (r->kind == 4) {
            float d[3];
            v3_scale(d, tilt * 0.5f - v3_dot(axis, b->spin) * 0.1f, axis);
            v3_add(b->spin, b->spin, d);
            v3_scale(d, -(v3_dot(y, b->spin) * 0.05f), y);
            v3_add(b->spin, b->spin, d);
        } else {
            b->spin[0] = 0.0f;
            b->spin[2] = 0.0f;
            if (max * DEG_F < tilt) {
                float dq[4];
                rag_quat_axis(tilt - max * DEG_F, axis, dq);
                q_mul(b->q, dq, b->q);
            }
        }
    }
    rigid_derive(b);
}

/* FUN_08a3d390: a part below the root swings in its joint. */
static void part_joint(Ragdoll *r, float dt, int i)
{
    RagPart *p = &r->part[i];
    RagPart *par = &r->part[p->parent];
    float local[16], inv_par[16], tm[16];
    m_from_quat(local, p->q, p->t);
    m_mul(p->r.m, par->r.m, local);
    m_rigid_inv(inv_par, par->r.m);
    m_ident(tm);
    tm[12] = -p->t[0];
    tm[13] = -p->t[1];
    tm[14] = -p->t[2];
    float joint[16]; /* the world into the joint's frame (the parent's turn, at the joint) */
    m_mul(joint, tm, inv_par);
    /* this step's torque back into the world; the force along the arm and the
     * torque passed to the parent, in its frame */
    float v[3];
    float t440[3];
    m_dir(t440, p->r.m, p->tlocal);
    v3_copy(p->r.torque, t440);
    m_dir(v, p->r.m, p->flocal);
    m_dir_t(v, par->r.m, v);
    v3_add(par->fsum, par->fsum, v);
    float c[3];
    v3_cross(c, p->t, v);
    v3_add(par->tsum, par->tsum, c);
    /* where the centre of mass was, where it would be if the part stayed put on its
     * parent, and where its own velocity takes it */
    float prev_com[3], rigid_com[3], free_com[3], qw[4], d[3];
    rag_quat_rotate(p->r.q, p->r.com, prev_com);
    v3_add(prev_com, prev_com, p->r.pos);
    q_mul(qw, par->r.q, p->q);
    float new_pos[3] = {p->r.m[12], p->r.m[13], p->r.m[14]};
    rag_quat_rotate(qw, p->r.com, rigid_com);
    v3_add(rigid_com, rigid_com, new_pos);
    v3_scale(d, dt, p->r.vel);
    v3_add(free_com, prev_com, d);
    float s = clampf(v3_len(r->b.vel) / RAG_LAG_SPEED, 0.0f, 1.0f);
    v3_lerp(free_com, s, rigid_com, free_com);
    float arm[3];
    v3_sub(arm, rigid_com, new_pos);
    float torque[3];
    if (!(r->flags & 4) && !(r->flags & 2)) {
        v3_set(torque, 0.0f, 0.0f, 0.0f);
    } else if (!(r->flags & 4) && (p->flags & 2)) {
        v3_copy(torque, t440);
    } else {
        float f[3];
        v3_sub(f, free_com, rigid_com);
        v3_scale(f, p->r.mass / (dt * dt), f);
        v3_cross(c, arm, f);
        v3_add(torque, t440, c);
    }
    float tj[3];
    m_dir(tj, joint, torque);
    v3_scale(tj, RAG_JOINT_TORQUE, tj);
    float e[3], ax_a[3] = {0.0f, 0.0f, 0.0f}, ax_b[3] = {0.0f, 0.0f, 0.0f};
    if (p->flags & 8) { /* Y can't turn: X and Z */
        quat_euler_y0(e, p->q);
        float kz = p->r.Iinv[8], kx = p->r.Iinv[0];
        v3_set(ax_a, 0.0f, -sinf(e[0]), cosf(e[0]));
        v3_set(ax_b, 1.0f, 0.0f, 0.0f);
        float ta = v3_dot(ax_a, tj), tb = v3_dot(ax_b, tj);
        float dx = kx * tb * dt;
        if (tb <= ta) {
            p->jw[2] = p->jw[2] + kz * ta * dt;
            e[2] = joint_move(e[2], p->jw[2] * dt, p->lmin[2], p->lmax[2], &p->jw[2]);
            p->jw[0] = p->jw[0] + dx;
            e[0] = joint_move(e[0], p->jw[0] * dt, p->lmin[0], p->lmax[0], &p->jw[0]);
            v3_set(ax_a, 0.0f, -sinf(e[0]), cosf(e[0]));
        } else {
            p->jw[0] = p->jw[0] + dx;
            e[0] = joint_move(e[0], p->jw[0] * dt, p->lmin[0], p->lmax[0], &p->jw[0]);
            v3_set(ax_a, 0.0f, -sinf(e[0]), cosf(e[0]));
            ta = v3_dot(ax_a, tj);
            p->jw[2] = p->jw[2] + kz * ta * dt;
            e[2] = joint_move(e[2], p->jw[2] * dt, p->lmin[2], p->lmax[2], &p->jw[2]);
        }
    } else if (p->flags & 0x10) { /* Z can't turn: X and Y */
        quat_euler_z0(e, p->q);
        float kx = p->r.Iinv[0], ky = p->r.Iinv[4];
        v3_set(ax_a, cosf(e[1]), 0.0f, -sinf(e[1]));
        v3_set(ax_b, 0.0f, 1.0f, 0.0f);
        float ta = v3_dot(ax_a, tj), tb = v3_dot(ax_b, tj);
        float dy = ky * tb * dt;
        if (tb <= ta) {
            p->jw[0] = p->jw[0] + kx * ta * dt;
            e[0] = joint_move(e[0], p->jw[0] * dt, p->lmin[0], p->lmax[0], &p->jw[0]);
            p->jw[1] = p->jw[1] + dy;
            e[1] = joint_move(e[1], p->jw[1] * dt, p->lmin[1], p->lmax[1], &p->jw[1]);
            v3_set(ax_a, cosf(e[1]), 0.0f, -sinf(e[1]));
        } else {
            p->jw[1] = p->jw[1] + dy;
            e[1] = joint_move(e[1], p->jw[1] * dt, p->lmin[1], p->lmax[1], &p->jw[1]);
            v3_set(ax_a, cosf(e[1]), 0.0f, -sinf(e[1]));
            ta = v3_dot(ax_a, tj);
            p->jw[0] = p->jw[0] + kx * ta * dt;
            e[0] = joint_move(e[0], p->jw[0] * dt, p->lmin[0], p->lmax[0], &p->jw[0]);
        }
    } else if (p->flags & 0x20) { /* X can't turn: Y and Z */
        quat_euler_x0(e, p->q);
        float kz = p->r.Iinv[8], ky = p->r.Iinv[4];
        v3_set(ax_a, sinf(e[1]), 0.0f, cosf(e[1]));
        v3_set(ax_b, 0.0f, 1.0f, 0.0f);
        float ta = v3_dot(ax_a, tj), tb = v3_dot(ax_b, tj);
        float dy = ky * tb * dt;
        if (tb <= ta) {
            p->jw[2] = p->jw[2] + kz * ta * dt;
            e[2] = joint_move(e[2], p->jw[2] * dt, p->lmin[2], p->lmax[2], &p->jw[2]);
            p->jw[1] = p->jw[1] + dy;
            e[1] = joint_move(e[1], p->jw[1] * dt, p->lmin[1], p->lmax[1], &p->jw[1]);
            v3_set(ax_a, sinf(e[1]), 0.0f, cosf(e[1]));
        } else {
            p->jw[1] = p->jw[1] + dy;
            e[1] = joint_move(e[1], p->jw[1] * dt, p->lmin[1], p->lmax[1], &p->jw[1]);
            v3_set(ax_a, sinf(e[1]), 0.0f, cosf(e[1]));
            ta = v3_dot(ax_a, tj);
            p->jw[2] = p->jw[2] + kz * ta * dt;
            e[2] = joint_move(e[2], p->jw[2] * dt, p->lmin[2], p->lmax[2], &p->jw[2]);
        }
    } else { /* every axis can turn: the part keeps its turn */
        quat_euler(e, p->q, 0);
    }
    euler_quat(p->q, e);
    float nq[4], ncom[3];
    q_mul(nq, par->r.q, p->q);
    q_norm(nq, nq);
    rag_quat_rotate(nq, p->r.com, ncom);
    v3_add(ncom, ncom, new_pos);
    v3_copy(p->r.pos, new_pos);
    memcpy(p->r.q, nq, sizeof nq);
    v3_sub(d, ncom, prev_com);
    v3_scale(p->r.vel, 1.0f / dt, d);
    v3_scale(p->jw, RAG_JOINT_DAMP, p->jw);
    float a[3], b2[3];
    if (p->flags & 8) {
        v3_scale(a, p->jw[2], ax_a);
        v3_scale(b2, p->jw[0], ax_b);
        v3_add(p->jvec, a, b2);
    } else if (p->flags & 0x10) {
        v3_scale(a, p->jw[0], ax_a);
        v3_scale(b2, p->jw[1], ax_b);
        v3_add(p->jvec, a, b2);
    } else if (p->flags & 0x20) {
        v3_scale(a, p->jw[2], ax_a);
        v3_scale(b2, p->jw[1], ax_b);
        v3_add(p->jvec, a, b2);
    }
    m_from_quat(p->r.m, p->r.q, p->r.pos);
    p->flags &= ~1u;
}

/* FUN_08a39dc8: the joints, parents first; the root takes the body's place. */
static void joints(Ragdoll *r, float dt)
{
    for (int i = 0; i < r->n_parts; i++) {
        RagPart *p = &r->part[i];
        p->flags |= 1;
        v3_set(p->fsum, 0.0f, 0.0f, 0.0f);
        v3_set(p->tsum, 0.0f, 0.0f, 0.0f);
    }
    for (int i = 0; i < r->n_parts; i++) {
        int stack[RAG_PARTS], n = 0, k = i;
        /* the game stops at the first part already done (0x08a39e88 returns), so a
         * bone listed after a child of its own (done as that child's parent) ends
         * the loop there */
        if (!(r->part[k].flags & 1))
            return;
        for (;;) {
            RagPart *p = &r->part[k];
            int par = p->parent;
            if (par >= 0 && par < r->n_parts && (r->part[par].flags & 1) && n < RAG_PARTS) {
                stack[n++] = k;
                k = par;
                continue;
            }
            if (par >= 0 && par < r->n_parts) {
                part_joint(r, dt, k);
            } else {
                m_from_quat(p->r.m, p->q, p->t);
                p->flags &= ~1u;
            }
            if (n == 0)
                break;
            k = stack[--n];
        }
    }
}

/* FUN_08a396d4: settled. The facing it stands up to and the script for it (on its
 * front 0x5f, on its back 0x60; flyers and upright bodies keep 0x60), and the
 * body's turn split into that facing and the tilt left in the pose. */
static void settle(Ragdoll *r)
{
    r->flags &= ~9u;
    float z[3] = {0.0f, 0.0f, 1.0f}, y[3] = {0.0f, 1.0f, 0.0f}, fwd[3], up[3];
    const float *q0 = r->pose.q[0];
    rag_quat_rotate(q0, z, fwd);
    rag_quat_rotate(q0, y, up);
    float yaw;
    if ((r->kind == 3 && r->body != 0x24) || r->kind == 4) {
        if (fabsf(fwd[2]) < 0.0001f && fabsf(fwd[0]) < 0.0001f)
            yaw = atan2f(up[0], up[2]);
        else
            yaw = atan2f(fwd[0], fwd[2]);
    } else {
        if (fabsf(up[2]) < 0.0001f && fabsf(up[0]) < 0.0001f)
            yaw = atan2f(fwd[0], fwd[2]);
        else
            yaw = atan2f(up[0], up[2]);
        if (0.0f < fwd[1]) {
            yaw = wrap_pi(yaw + PI_F);
            r->getup = 0x60;
        } else {
            r->getup = 0x5f;
        }
    }
    rag_quat_axis(yaw, y, r->q);
    float c[4];
    q_conj(c, r->q);
    q_mul(r->b.q, c, r->b.q);
    if (r->kind == 3)
        v3_set(r->vel, 0.0f, 0.0f, 0.0f);
    else
        v3_copy(r->vel, r->b.vel);
    pose_from_parts(r);
}

/* FUN_08a3c378: the sub-steps, then the settle test and the landing level. */
static void step_run(Ragdoll *r, float dt, bool powered, const RagGround *g)
{
    r->land_level = 0;
    r->flags &= ~0x800u;
    if (!(r->flags & 1) || dt == 0.0f)
        return;
    float h = dt / (float)RAG_SUBSTEPS;
    for (int n = 0; n < RAG_SUBSTEPS; n++) {
        if (r->flags & 8)
            r->down_t += h;
        part_matrices(r);
        box_centres(r);
        part_forces(r, h, g);
        body_forces(r, h, powered);
        body_integrate(r, h);
        RagPart *root = &r->part[0];
        v3_copy(root->r.pos, r->b.pos);
        memcpy(root->r.q, r->b.q, sizeof root->r.q);
        v3_copy(root->t, r->b.pos);
        memcpy(root->q, r->b.q, sizeof root->q);
        joints(r, h);
        r->flags &= ~4u;
    }
    r->time += dt;
    v3_copy(r->vel, r->b.vel);
    bool check = (r->flags & 0x80) || r->kind == 4;
    if (check) {
        bool done = false;
        float tm = r->timer;
        if (tm == 0.0f || r->down_t < tm) {
            if (r->kind != 4 && v3_len(r->b.vel) < RAG_SETTLE_SPEED && v3_len(r->b.spin) < RAG_SETTLE_SPIN)
                done = true;
        } else {
            done = true;
        }
        if (done) {
            if (!(r->flags & 0x200)) {
                settle(r);
            } else {
                r->down_t = 0.0f;
                set_mode(r, false, true);
            }
        }
    }
    r->flags |= 0x40;
    if (r->flags & 0x100) {
        r->flags &= ~0x100u;
        r->t6514 += dt;
    } else {
        r->t6514 = 0.0f;
    }
    v3_set(r->push, 0.0f, 0.0f, 0.0f);
    if (0.0f < r->impact) {
        float f = (r->impact / r->mass - RAG_IMPACT_LO) / (RAG_IMPACT_HI - RAG_IMPACT_LO);
        if (0.0f <= f) {
            int lv = (int)(f * 4.0f + 1.0f);
            r->land_level = lv > 5 ? 5 : lv;
            r->flags |= 0x800;
        }
    }
    r->impact = 0.0f;
}

/* FUN_08a38ae0: once the ragdoll has stepped (flag 0x40), a push away from `from`:
 * the direction across the ground from that point to the body's centre of mass
 * (+0x63e0; straight +x when the point is under it) adds to this step's pushes
 * (+0x6520, m x 300 each in the next step), the push flag 0x100 is set and its time
 * (+0x6514) raised to 2/15 s when `start` (else nothing while it is under 2/15). */
void ragdoll_push_from(Ragdoll *r, const float from[3], bool start)
{
    if (!(r->flags & 0x40))
        return;
    r->flags |= 0x100;
    if (r->t6514 < 0.13333334f) {
        if (!start)
            return;
        r->t6514 = 0.13333334f;
    }
    float d[3];
    v3_sub(d, r->b.comw, from);
    if (fabsf(d[0]) < 0.0001f && fabsf(d[2]) < 0.0001f)
        d[0] = 1.0f;
    v3_norm(d, d);
    d[1] = 0.0f;
    v3_add(r->push, r->push, d);
}

/* FUN_08a38a04: once the ragdoll has stepped, an impact at `at` against a surface
 * facing `n`: the same impulse as a ground corner (0.4 bounce, 0.7 friction) on the
 * whole body. */
void ragdoll_hit_plane(Ragdoll *r, const float at[3], const float n[3])
{
    if (!(r->flags & 0x40))
        return;
    RagContact k;
    v3_copy(k.p, at);
    v3_copy(k.n, n);
    v3_sub(k.arm, at, r->b.comw);
    float J[3];
    resolve_impact(r, &r->b, &k, J);
}

/* FUN_08a38800: a hit on a body that is down. Once the ragdoll has stepped, an
 * impulse of (70 + 30 x f x (1 - w)) x m x 0.5 along `dir`, f = (damage - 30) / 170
 * and w = (m - 1800) / 36400 each kept to 0-1 (m the ragdoll's mass, the card's
 * weight), at `at`: the whole body's velocity and spin take it, the down timer starts
 * again (+0x6508 = 0) and the mode is set again as a fall (FUN_08a38c48(1, 0): a flyer
 * stops hovering, the timer halves but never below what is left). */
void ragdoll_hit(Ragdoll *r, const float at[3], int damage, const float dir[3])
{
    if (!(r->flags & 0x40))
        return;
    float arm[3];
    v3_sub(arm, at, r->b.comw);
    float f = (float)(damage - 30) / 170.0f;
    f = f < 1.0f ? (f < 0.0f ? 0.0f : f) : 1.0f;
    float w = (r->mass - 1800.0f) / 36400.0f;
    w = w < 1.0f ? (w < 0.0f ? 0.0f : w) : 1.0f;
    float j = ((RAG_THROW_MAX - RAG_THROW_MIN) * f * (1.0f - w) + RAG_THROW_MIN) * r->mass * ((float)RAG_HIT_SHARE / 100.0f);
    if (j <= 0.0f)
        return;
    float J[3], t[3];
    v3_scale(J, j, dir);
    v3_scale(t, 1.0f / r->mass, J);
    v3_add(r->b.vel, r->b.vel, t);
    v3_cross(t, arm, J);
    m3_vec(t, r->b.Iwinv, t);
    v3_add(r->b.spin, r->b.spin, t);
    r->down_t = 0.0f;
    set_mode(r, true, false);
}

void ragdoll_step(Ragdoll *r, float dt, bool powered, const RagGround *g)
{
    r->flags &= ~0x440u;
    if (r->state == 3)
        step_run(r, dt, powered, g);
    pose_from_parts(r);
}

bool ragdoll_settled(const Ragdoll *r) { return (r->flags & 1) == 0; }

int ragdoll_getup(const Ragdoll *r, float q[4])
{
    if (q)
        memcpy(q, r->q, 4 * sizeof(float));
    return r->getup;
}
