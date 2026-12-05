/* See battle_camera.h. Names in the comments are the game's functions; the code is
 * written from what they do.
 *
 * Every view is a position and three angles. The rotation is Rz * Ry * Rx (pitch
 * applied first) and the view looks down -z, so a camera at `at + R * (0, 0, d)` looks
 * at `at`. Angles from a vector v are pitch = -atan2(v.y, |v.xz|), yaw = atan2(v.x, v.z),
 * which is the inverse of that rotation.
 *
 * The game scales its button steps by dt x 30 and stores the result each update, which
 * only holds at its fixed 30 updates a second. The port keeps the unscaled step and
 * scales a copy, which is the same at 30 a second and doesn't shrink at 60. */
#include "battle_camera.h"

#include <math.h>
#include <string.h>

#define PI 3.1415927f
#define DEG 0.017453292f
#define HALF_PI 1.5707964f

/* PSP_CTRL_* */
#define B_UP 0x10u
#define B_RIGHT 0x20u
#define B_DOWN 0x40u
#define B_LEFT 0x80u
#define B_L 0x100u
#define B_R 0x200u
#define B_TRIANGLE 0x1000u
#define B_CIRCLE 0x2000u
#define B_CROSS 0x4000u
#define B_SQUARE 0x8000u
#define B_DPAD 0xF0u
#define B_MOVE 0xF300u

#define SHOT_TIME 3.0f   /* a cut (0x40400000) */
#define MANUAL_HALF 270.0f /* half of 0x08bd89e0 (540) */
#define MANUAL_TOP 200.0f

static struct {
    bool set;
    float height, dist, base[3];
} g_track_saved; /* DAT_08c79368, 0x08cce5bc.. */

static struct {
    bool set;
    float pivot[3], rot[3];
} g_manual_saved; /* DAT_08c7936c, 0x08cce5e0.. */

void battle_camera_forget(void)
{
    memset(&g_track_saved, 0, sizeof g_track_saved);
    memset(&g_manual_saved, 0, sizeof g_manual_saved);
}

/* ---- small maths ---- */

static uint32_t rnd(BattleCamera *c)
{
    c->seed = c->seed * 1103515245u + 12345u;
    return (c->seed >> 8) & 0x7FFFFFu;
}

static float wrap(float a)
{
    if (a < -PI || a > PI) {
        a = fmodf(a, 2.0f * PI);
        if (a < -PI)
            a += 2.0f * PI;
        else if (a > PI)
            a -= 2.0f * PI;
    }
    return a;
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* Rz * Ry * Rx * v */
static void rotate(const float r[3], const float v[3], float out[3])
{
    float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    float a[3] = {v[0], cx * v[1] - sx * v[2], sx * v[1] + cx * v[2]};
    float b[3] = {cy * a[0] + sy * a[2], a[1], -sy * a[0] + cy * a[2]};
    out[0] = cz * b[0] - sz * b[1];
    out[1] = sz * b[0] + cz * b[1];
    out[2] = b[2];
}

/* c + R * (0, 0, d) */
static void orbit(const float c[3], const float r[3], float d, float out[3])
{
    float v[3] = {0.0f, 0.0f, d}, o[3];
    rotate(r, v, o);
    for (int i = 0; i < 3; i++)
        out[i] = c[i] + o[i];
}

static float pitch_of(const float v[3])
{
    return -atan2f(v[1], sqrtf(v[0] * v[0] + v[2] * v[2]));
}

static float yaw_of(const float v[3])
{
    return atan2f(v[0], v[2]);
}

static void sub(const float a[3], const float b[3], float out[3])
{
    for (int i = 0; i < 3; i++)
        out[i] = a[i] - b[i];
}

static float len(const float v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static void lerp(float a[3], const float b[3], float t)
{
    for (int i = 0; i < 3; i++)
        a[i] += (b[i] - a[i]) * t;
}

/* Ease angles towards a goal, the short way round in pitch and yaw. */
static void ease_angles(float cur[3], const float goal[3], float k)
{
    float d[3] = {wrap(goal[0] - cur[0]), wrap(goal[1] - cur[1]), goal[2] - cur[2]};
    for (int i = 0; i < 3; i++)
        cur[i] += d[i] * k;
}

/* The yaw that puts the camera behind an OKE: from its negated facing. */
static float yaw_behind(const BattleCamOke *o)
{
    float n = sqrtf(o->fwd[0] * o->fwd[0] + o->fwd[2] * o->fwd[2]);
    if (n < 1e-6f)
        return 0.0f;
    return atan2f(-o->fwd[0] / n, -o->fwd[2] / n);
}

static float ground(const BattleCamWorld *w, float x, float z)
{
    return w->ground ? w->ground(w->user, x, z) : 0.0f;
}

/* FUN_0886a7c8 / FUN_0886a9d8: the four corners of the near plane's rectangle, put at
 * the eye and turned with the view; how far the lowest is under the ground. */
static float ground_push(const BattleCamWorld *w, const float eye[3], const float rot[3])
{
    float h = BCAM_NEAR * tanf(BCAM_FOV_DEG * DEG * 0.5f), wd = h * BCAM_ASPECT, push = 0.0f;
    static const float k_sign[4][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
    for (int i = 0; i < 4; i++) {
        float v[3] = {k_sign[i][0] * wd, k_sign[i][1] * h, 0.0f}, p[3];
        rotate(rot, v, p);
        for (int k = 0; k < 3; k++)
            p[k] += eye[k];
        float d = ground(w, p[0], p[2]) - p[1];
        if (d > push)
            push = d;
    }
    return push;
}

static const BattleCamOke *oke(const BattleCamWorld *w, int i)
{
    return i >= 0 && i < BCAM_OKES && w->oke[i].present ? &w->oke[i] : NULL;
}

static bool alive(const BattleCamWorld *w, int i)
{
    const BattleCamOke *o = oke(w, i);
    return o && o->alive;
}

/* The button steps (shared by Tracking and Manual): the turn step eases from 0.1 to 3.2
 * degrees while the d-pad is held, the move step from 0.1 to 3.6 while L, R or a face
 * button is. */
static void pad_steps(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    c->turn_step = w->held & B_DPAD ? c->turn_step + (0.055850536f - c->turn_step) * 0.04f : 0.0017453292f;
    c->move_step = w->held & B_MOVE ? c->move_step + (3.6f - c->move_step) * 0.04f : 0.1f;
    c->turn_eff = dt * 30.0f * c->turn_step;
    c->move_eff = dt * 30.0f * c->move_step;
}

void battle_camera_reset(BattleCamera *c, uint32_t seed)
{
    memset(c, 0, sizeof *c);
    c->seed = seed ? seed : 1u;
    c->mode = 3;
    c->rot[0] = -0.20943952f; /* 0xbe567750: 12 degrees down */
    c->base[0] = -0.20943952f;
    c->eye[1] = 40.0f;
    c->eye[2] = 50.0f;
    c->dist = 50.0f;
    c->subject = c->partner = -1;
    c->rc_view = -1;
}

/* ---- Tracking ---- */

/* The look point over the OKE, kept above the ground (the height offset is raised). */
static void track_goal_at(BattleCamera *c, const BattleCamWorld *w, const BattleCamOke *o)
{
    c->goal_at[0] = o->pos[0];
    c->goal_at[1] = o->pos[1] + c->look;
    c->goal_at[2] = o->pos[2];
    float g = ground(w, c->goal_at[0], c->goal_at[2]);
    if (c->goal_at[1] + c->height < g)
        c->height = g - c->goal_at[1];
}

/* The goal angles and the ground test: if the camera would be in the ground, first
 * undo this update's pitch change (`prev_pitch`), then lift it and take the pitch and
 * distance from where it ends up. */
static void track_goal_rot(BattleCamera *c, const BattleCamWorld *w, const BattleCamOke *o, float prev_pitch)
{
    float yaw = yaw_behind(o);
    c->goal_rot[0] = o->pitch + c->base[0];
    c->goal_rot[1] = wrap(yaw + c->base[1]);
    c->goal_rot[2] = c->base[2];
    float eye[3];
    orbit(c->goal_at, c->goal_rot, c->goal_dist, eye);
    if (ground_push(w, eye, c->goal_rot) <= 0.0f)
        return;
    if (prev_pitch < c->base[0])
        c->base[0] = prev_pitch;
    c->goal_rot[0] = o->pitch + c->base[0];
    c->goal_rot[1] = yaw + c->base[1];
    orbit(c->goal_at, c->goal_rot, c->goal_dist, eye);
    float push = ground_push(w, eye, c->goal_rot);
    if (push > 0.0f) {
        eye[1] += push;
        float v[3];
        sub(eye, c->goal_at, v);
        c->base[0] = pitch_of(v) - o->pitch;
        c->goal_rot[0] = o->pitch + c->base[0];
        c->goal_rot[1] = yaw + c->base[1];
        c->rot[0] = c->goal_rot[0];
        c->goal_dist = len(v);
    }
    c->goal_rot[1] = wrap(c->goal_rot[1]);
}

/* SetViewPursueTarget (FUN_0886eeec): a new OKE to follow. The first one resets the pad
 * settings to the body's distance; after that they carry over, and so does what an
 * earlier battle left (DAT_08c79368). The view snaps to it. */
static void track_set_target(BattleCamera *c, const BattleCamWorld *w, const BattleCamOke *o, bool first)
{
    if (first) {
        c->base[0] = c->base[1] = c->base[2] = 0.0f;
        c->height = 0.0f;
        c->goal_dist = o->dist;
    }
    c->look = o->look;
    track_goal_at(c, w, o);
    if (g_track_saved.set) {
        c->height = g_track_saved.height;
        c->goal_dist = g_track_saved.dist;
        memcpy(c->base, g_track_saved.base, sizeof c->base);
    }
    c->goal_at[1] += c->height;
    track_goal_rot(c, w, o, c->base[0]);
    c->dist = c->goal_dist;
    memcpy(c->at, c->goal_at, sizeof c->at);
    memcpy(c->rot, c->goal_rot, sizeof c->rot);
    c->lim[0] = -100.0f;
    c->lim[1] = 100.0f;
    c->lim[2] = 10.0f;
    c->lim[3] = 150.0f;
}

/* UpdateViewPursue (FUN_0886e088). */
static void track_update(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    const BattleCamOke *o = oke(w, w->watch);
    if (!o)
        return;
    if (c->subject != w->watch) {
        bool first = c->subject < 0;
        c->subject = w->watch;
        track_set_target(c, w, o, first);
    }
    float prev_pitch = c->base[0];
    if (w->pad_on) {
        if (w->held & B_SQUARE)
            c->height += c->move_eff;
        else if (w->held & B_CROSS)
            c->height -= c->move_eff;
        if (w->held & B_UP)
            c->base[0] += c->turn_eff;
        else if (w->held & B_DOWN)
            c->base[0] -= c->turn_eff;
        if (w->held & B_LEFT)
            c->base[1] += c->turn_eff;
        else if (w->held & B_RIGHT)
            c->base[1] -= c->turn_eff;
        if (w->held & B_TRIANGLE)
            c->goal_dist -= c->move_eff;
        if (w->held & B_CIRCLE)
            c->goal_dist += c->move_eff;
    }
    c->base[0] = clampf(c->base[0], -HALF_PI, HALF_PI);
    c->base[1] = wrap(c->base[1]);
    c->goal_dist = clampf(c->goal_dist, c->lim[2], c->lim[3]);
    c->height = clampf(c->height, c->lim[0], c->lim[1]);
    g_track_saved.set = true;
    g_track_saved.height = c->height;
    g_track_saved.dist = c->goal_dist;
    memcpy(g_track_saved.base, c->base, sizeof c->base);
    pad_steps(c, w, dt);

    track_goal_at(c, w, o);
    c->goal_at[1] += c->height;
    track_goal_rot(c, w, o, prev_pitch);
    float k = dt * 12.0f;
    lerp(c->at, c->goal_at, k);
    ease_angles(c->rot, c->goal_rot, k);
    c->dist = c->goal_dist + (c->dist - c->goal_dist) * k;
    c->rot[0] = wrap(c->rot[0]);
    c->rot[1] = wrap(c->rot[1]);
    orbit(c->at, c->rot, c->dist, c->eye);
}

/* ---- Manual ---- */

/* FUN_0886ad98: the free camera starts where the view is, its pivot 10 in front. At the
 * battle's start it goes back to where the last battle left it (DAT_08c7936c). */
static void manual_init(BattleCamera *c, bool first)
{
    c->view_off[0] = c->view_off[1] = 0.0f;
    orbit(c->eye, c->rot, -10.0f, c->at);
    if (g_manual_saved.set && first) {
        memcpy(c->at, g_manual_saved.pivot, sizeof c->at);
        memcpy(c->rot, g_manual_saved.rot, sizeof c->rot);
    }
}

/* FUN_0886f628. */
static void manual_update(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    if (!w->pad_on)
        return;
    float mv[3] = {0, 0, 0};
    if (w->held & B_L)
        mv[0] -= c->move_eff;
    else if (w->held & B_R)
        mv[0] += c->move_eff;
    if (w->held & B_SQUARE)
        mv[1] += c->move_eff;
    else if (w->held & B_CROSS)
        mv[1] -= c->move_eff;
    if (w->held & B_UP)
        c->rot[0] += c->turn_eff;
    else if (w->held & B_DOWN)
        c->rot[0] -= c->turn_eff;
    if (w->held & B_LEFT)
        c->rot[1] += c->turn_eff;
    else if (w->held & B_RIGHT)
        c->rot[1] -= c->turn_eff;
    if (w->held & B_TRIANGLE)
        mv[2] -= c->move_eff;
    if (w->held & B_CIRCLE)
        mv[2] += c->move_eff;
    c->rot[0] = clampf(c->rot[0], -HALF_PI, HALF_PI);
    c->rot[1] = wrap(c->rot[1]);
    g_manual_saved.set = true;
    memcpy(g_manual_saved.rot, c->rot, sizeof c->rot);
    pad_steps(c, w, dt);

    float wmv[3], off[3], back[3] = {0.0f, 0.0f, 10.0f};
    rotate(c->rot, mv, wmv);
    rotate(c->rot, back, off);
    for (int i = 0; i < 3; i++)
        c->at[i] += wmv[i];
    memcpy(g_manual_saved.pivot, c->at, sizeof c->at); /* saved before the box, as the game */
    c->at[0] = clampf(c->at[0], -MANUAL_HALF, MANUAL_HALF);
    c->at[2] = clampf(c->at[2], -MANUAL_HALF, MANUAL_HALF);
    c->at[1] = clampf(c->at[1], 0.0f, MANUAL_TOP);
    for (int i = 0; i < 3; i++)
        c->eye[i] = c->at[i] + off[i];
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f) {
        c->at[1] += push;
        for (int i = 0; i < 3; i++)
            c->eye[i] = c->at[i] + off[i];
    }
}

/* ---- Active ---- */

/* FUN_0886b1c8: the next OKE alive after the current one. */
static int next_alive(BattleCamera *c, const BattleCamWorld *w)
{
    for (int i = 0; i < BCAM_OKES; i++) {
        int j = (i + c->shot_oke) % BCAM_OKES;
        if (j != c->shot_oke && alive(w, j)) {
            c->shot_oke = j;
            return j;
        }
    }
    return -1;
}

/* FindActionOKE (FUN_0886b2a8): the next OKE of the other team that is in action. */
static int action_oke(BattleCamera *c, const BattleCamWorld *w)
{
    const BattleCamOke *cur = oke(w, c->shot_oke);
    int team = cur ? cur->team : -1;
    for (int i = 0; i < BCAM_OKES; i++) {
        int j = (i + c->shot_oke) % BCAM_OKES;
        const BattleCamOke *o = oke(w, j);
        if (j != c->shot_oke && o && o->alive && o->team != team && o->busy) {
            c->shot_oke = j;
            return j;
        }
    }
    return -1;
}

/* CheckActiveType04 (FUN_0886b410): the OKE and its target are within 120. */
static bool pair_close(const BattleCamera *c, const BattleCamWorld *w)
{
    const BattleCamOke *a = oke(w, c->shot_oke), *b = a ? oke(w, a->target) : NULL;
    if (!b)
        return false;
    float v[3];
    sub(a->pos, b->pos, v);
    return len(v) <= 120.0f;
}

/* FUN_0886ab0c: the nearest OKE alive of another team within `range`; the OKE's own
 * target wins outright. */
static int near_enemy(const BattleCamWorld *w, int self, float range)
{
    const BattleCamOke *me = oke(w, self);
    int best = -1;
    float best_d = 3.4e38f;
    for (int i = 0; me && i < BCAM_OKES; i++) {
        const BattleCamOke *o = oke(w, i);
        if (!o || !o->alive || o->team == me->team)
            continue;
        float v[3];
        sub(me->pos, o->pos, v);
        float d = len(v);
        if (d > range)
            continue;
        if (i == me->target)
            return i;
        if (d < best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

/* FUN_0886b5c8: the next shot. During the countdown the overview; otherwise an OKE in
 * action (or the next alive) and a type at random, never the last one again. */
static void pick_shot(BattleCamera *c, const BattleCamWorld *w)
{
    c->subject = c->partner = -1;
    if (w->countdown) {
        c->shot = 5;
        return;
    }
    int list[6] = {0, 1, 2, 3, 3, 4}, n;
    int o = action_oke(c, w);
    if (o < 0)
        o = next_alive(c, w);
    if (o < 0 || w->oke[o].target < 0) {
        n = 3;
    } else {
        list[3] = 4;
        n = 4;
        if (pair_close(c, w)) {
            list[4] = list[5] = 3;
            n = 6;
        }
    }
    uint32_t r;
    do
        r = rnd(c);
    while (c->shot == list[r % (uint32_t)n]);
    c->shot = list[r % (uint32_t)n];
}

static const float k_zero[3];

static const float *pos_of(const BattleCamWorld *w, int i)
{
    const BattleCamOke *o = oke(w, i);
    return o ? o->pos : k_zero;
}

/* SetActiveType01 (FUN_08871044): orbit the OKE. */
static void set_orbit(BattleCamera *c, const BattleCamWorld *w)
{
    c->subject = c->shot_oke;
    memcpy(c->goal_at, pos_of(w, c->subject), sizeof c->goal_at);
    memcpy(c->at, c->goal_at, sizeof c->at);
    memset(c->rot, 0, sizeof c->rot);
    int e = near_enemy(w, c->subject, 100.0f);
    c->dist_speed = 0.0f;
    if (e < 0) {
        c->rot[0] = ((float)(rnd(c) % 3000) / -100.0f) * DEG;
        c->rot[1] = ((float)(rnd(c) % 36000) / 100.0f) * DEG;
        c->dist = (float)(rnd(c) % 7000) / 100.0f + 10.0f;
        float s = (float)(rnd(c) % 40) / 100.0f + 0.4f;
        if (!(rnd(c) & 1))
            s = -s;
        c->yaw_speed = s * DEG;
        if (c->dist >= 40.0f)
            c->dist_speed = -((c->dist - 20.0f) / c->shot_left);
    } else {
        float s = (float)(rnd(c) % 20) / 100.0f + 0.2f;
        if (!(rnd(c) & 1))
            s = -s;
        c->yaw_speed = s * DEG;
        c->rot[0] = ((float)(rnd(c) % 2500) / -100.0f) * DEG;
        float v[3];
        sub(pos_of(w, c->subject), pos_of(w, e), v);
        c->rot[1] = yaw_of(v) - c->yaw_speed * 30.0f * c->shot_left * 0.5f;
        c->dist = (float)(rnd(c) % 4000) / 100.0f + 40.0f;
        if (c->dist >= 60.0f)
            c->dist_speed = -((c->dist - 40.0f) / c->shot_left);
    }
}

/* UpdateActiveType01 (FUN_08871480). */
static void update_orbit(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    c->rot[1] += dt * 30.0f * c->yaw_speed;
    c->rot[0] = clampf(c->rot[0], -HALF_PI, HALF_PI);
    c->rot[1] = wrap(c->rot[1]);
    c->dist = clampf(c->dist + c->dist_speed * dt, 10.0f, 500.0f);
    memcpy(c->goal_at, pos_of(w, c->subject), sizeof c->goal_at);
    lerp(c->at, c->goal_at, dt * 12.0f);
    orbit(c->at, c->rot, c->dist, c->eye);
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
    float v[3];
    sub(c->eye, c->at, v);
    c->rot[0] = pitch_of(v);
    orbit(c->at, c->rot, c->dist, c->eye);
}

/* SetActiveType02 (FUN_08871880): behind the OKE at its distance (+0 to 5). */
static void set_behind(BattleCamera *c, const BattleCamWorld *w)
{
    c->subject = c->shot_oke;
    c->partner = -1;
    const BattleCamOke *o = oke(w, c->subject);
    if (!o)
        return;
    c->height = o->look;
    c->base[0] = o->pitch;
    c->base[1] = c->base[2] = 0.0f;
    c->goal_dist = o->dist + (float)(rnd(c) % 500) / 100.0f;
    c->goal_rot[0] = wrap(c->base[0]);
    c->goal_rot[1] = wrap(yaw_behind(o));
    c->goal_rot[2] = 0.0f;
    memcpy(c->goal_at, o->pos, sizeof c->goal_at);
    c->goal_at[1] += c->height;
    c->dist = c->goal_dist;
    memcpy(c->at, c->goal_at, sizeof c->at);
    memcpy(c->rot, c->goal_rot, sizeof c->rot);
    memcpy(c->smooth, c->goal_rot, sizeof c->smooth);
}

/* FUN_08871c98: the orbit eases behind the OKE (or to the far side from its target),
 * and the view turns to the target when it has one. */
static void update_behind(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    const BattleCamOke *o = oke(w, c->subject);
    if (!o)
        return;
    float k = dt * 12.0f, yaw;
    if (o->target >= 0 && c->partner != o->target)
        c->partner = o->target;
    memcpy(c->goal_at, o->pos, sizeof c->goal_at);
    c->goal_at[1] += c->height;
    if (c->partner < 0) {
        yaw = yaw_behind(o);
    } else {
        float v[3];
        sub(o->pos, pos_of(w, c->partner), v);
        yaw = yaw_of(v);
        c->goal_at[1] += c->height >= 0.0f ? 1.5f : -1.5f;
    }
    c->goal_rot[0] = wrap(c->base[0]);
    c->goal_rot[1] = wrap(yaw + c->base[1]);
    c->goal_rot[2] = c->base[2];
    lerp(c->at, c->goal_at, k);
    ease_angles(c->smooth, c->goal_rot, k);
    orbit(c->at, c->smooth, c->dist, c->eye);
    if (c->partner >= 0) {
        float v[3];
        sub(c->eye, pos_of(w, c->partner), v);
        c->goal_rot[0] = wrap(pitch_of(v));
        c->goal_rot[1] = wrap(yaw_of(v));
    }
    ease_angles(c->rot, c->goal_rot, k);
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
}

/* Is the ground in the way from `a` to `b`, and how high is it there? Stands in for
 * FUN_08860f50 / FUN_0886d118, which aren't read. */
static bool ground_blocks(const BattleCamWorld *w, const float a[3], const float b[3], float *top)
{
    bool hit = false;
    *top = -3.4e38f;
    for (int i = 1; i < 32; i++) {
        float t = (float)i / 32.0f, p[3];
        for (int k = 0; k < 3; k++)
            p[k] = a[k] + (b[k] - a[k]) * t;
        float g = ground(w, p[0], p[2]);
        if (g > *top)
            *top = g;
        if (g > p[1])
            hit = true;
    }
    return hit;
}

/* SetActiveType03 (FUN_08872840): a fly-by. The eye starts 60 out (to the side of the
 * OKE's facing, or of the line from a near enemy), drifts at 16/s, and watches it. */
static void set_flyby(BattleCamera *c, const BattleCamWorld *w)
{
    c->subject = c->shot_oke;
    const BattleCamOke *o = oke(w, c->subject);
    if (!o)
        return;
    memcpy(c->goal_at, o->pos, sizeof c->goal_at);
    memcpy(c->at, c->goal_at, sizeof c->at);
    float start[3] = {c->at[0], c->at[1] + 6.0f, c->at[2]};
    float side = (float)(rnd(c) % 500) / 100.0f + 0.5f;
    if (rnd(c) & 1)
        side = -side;
    start[0] += side;
    float r[3] = {asinf(0.1f), 0.0f, 0.0f};
    int e = near_enemy(w, c->subject, 100.0f);
    if (e < 0) {
        float n = sqrtf(o->fwd[0] * o->fwd[0] + o->fwd[2] * o->fwd[2]);
        r[1] = n > 1e-6f ? atan2f(o->fwd[0] / n, o->fwd[2] / n) : 0.0f;
    } else {
        float v[3];
        sub(start, pos_of(w, e), v);
        r[1] = yaw_of(v);
    }
    r[1] += ((float)(rnd(c) % 6000) / 100.0f - 30.0f) * DEG;
    orbit(start, r, 60.0f, c->eye);
    float drift[3] = {0.0f, 0.0f, -16.0f};
    rotate(r, drift, c->vel);
    float top;
    if (ground_blocks(w, c->eye, c->at, &top))
        c->eye[1] = top + BCAM_NEAR * tanf(BCAM_FOV_DEG * DEG * 0.5f);
    float v[3];
    sub(c->eye, c->at, v);
    c->goal_rot[0] = wrap(pitch_of(v));
    c->goal_rot[1] = wrap(yaw_of(v));
    c->goal_rot[2] = 0.0f;
    memcpy(c->rot, c->goal_rot, sizeof c->rot);
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
}

/* FUN_0886b778. */
static void update_flyby(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    memcpy(c->goal_at, pos_of(w, c->subject), sizeof c->goal_at);
    lerp(c->at, c->goal_at, dt * 12.0f);
    for (int i = 0; i < 3; i++)
        c->eye[i] += c->vel[i] * dt;
    float v[3];
    sub(c->eye, c->at, v);
    c->rot[0] = wrap(pitch_of(v));
    c->rot[1] = wrap(yaw_of(v));
    c->rot[2] = c->goal_rot[2];
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
}

/* FUN_0886bd74: a view across the OKE and its target that keeps both in the picture:
 * the middle, the distance for the field of view (20 to 500), looking down more the
 * further out (0 to 30 degrees from 100 to 500), side on. */
static void pair_view(const BattleCamWorld *w, const float a[3], const float b[3], float mid[3], float *dist,
                      float rot[3])
{
    (void)w;
    float v[3];
    for (int i = 0; i < 3; i++) {
        v[i] = (b[i] - a[i]) * 0.5f;
        mid[i] = a[i] + v[i];
    }
    *dist = clampf(len(v) / tanf(BCAM_FOV_DEG * DEG * 0.5f), 20.0f, 500.0f);
    float e = clampf(*dist - 100.0f, 0.0f, 400.0f);
    rot[0] = (e * -30.0f / 400.0f) * DEG;
    rot[1] = atan2f(v[0], v[2]) - HALF_PI;
}

/* SetActiveType04 (FUN_08872f50). */
static void set_pair(BattleCamera *c, const BattleCamWorld *w)
{
    c->subject = c->shot_oke;
    const BattleCamOke *o = oke(w, c->subject);
    c->partner = o ? o->target : -1;
    memset(c->rot, 0, sizeof c->rot);
    memset(c->base, 0, sizeof c->base);
    memset(c->goal_rot, 0, sizeof c->goal_rot);
    c->base[1] = ((float)(rnd(c) % 6000) / 100.0f - 30.0f) * DEG;
    pair_view(w, pos_of(w, c->subject), pos_of(w, c->partner), c->goal_at, &c->goal_dist, c->goal_rot);
    for (int i = 0; i < 3; i++)
        c->goal_rot[i] += c->base[i];
    c->goal_rot[0] = wrap(c->goal_rot[0]);
    c->goal_rot[1] = wrap(c->goal_rot[1]);
    memcpy(c->at, c->goal_at, sizeof c->at);
    memcpy(c->rot, c->goal_rot, sizeof c->rot);
    c->dist = c->goal_dist;
}

/* FUN_08873304. */
static void update_pair(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    pair_view(w, pos_of(w, c->subject), pos_of(w, c->partner), c->goal_at, &c->goal_dist, c->goal_rot);
    c->goal_rot[2] = 0.0f;
    for (int i = 0; i < 3; i++)
        c->goal_rot[i] += c->base[i];
    c->goal_rot[0] = wrap(c->goal_rot[0]);
    c->goal_rot[1] = wrap(c->goal_rot[1]);
    c->dist = c->goal_dist;
    float k = dt * 12.0f;
    lerp(c->at, c->goal_at, k);
    ease_angles(c->rot, c->goal_rot, k);
    c->rot[0] = wrap(c->rot[0]);
    c->rot[1] = wrap(c->rot[1]);
    orbit(c->at, c->rot, c->dist, c->eye);
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
}

/* The angles from the target to the OKE. */
static void past_angles(const BattleCamera *c, const BattleCamWorld *w, float r[3], float *d)
{
    float v[3];
    sub(pos_of(w, c->subject), pos_of(w, c->partner), v);
    r[0] = pitch_of(v);
    r[1] = yaw_of(v);
    r[2] = 0.0f;
    *d = len(v) + 15.0f;
}

/* SetActiveType05 (FUN_088739f0): from beyond the OKE, looking at its target, turning
 * 10 degrees over the cut. */
static void set_past(BattleCamera *c, const BattleCamWorld *w)
{
    c->subject = c->shot_oke;
    const BattleCamOke *o = oke(w, c->subject);
    c->partner = o ? o->target : -1;
    float r[3];
    past_angles(c, w, r, &c->goal_dist);
    memset(c->base, 0, sizeof c->base);
    float s = rnd(c) & 1 ? -5.0f * DEG : 5.0f * DEG;
    c->base[1] = s;
    c->yaw_speed = 10.0f * DEG / c->shot_left;
    if (s > 0.0f)
        c->yaw_speed = -c->yaw_speed;
    memcpy(c->goal_at, pos_of(w, c->partner), sizeof c->goal_at);
    for (int i = 0; i < 3; i++)
        c->goal_rot[i] = r[i] + c->base[i];
    memcpy(c->at, c->goal_at, sizeof c->at);
    memcpy(c->rot, c->goal_rot, sizeof c->rot);
    c->dist = c->goal_dist;
    orbit(c->at, c->rot, c->dist, c->eye);
}

/* FUN_08873d58. */
static void update_past(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    c->base[1] += c->yaw_speed * dt;
    float r[3];
    past_angles(c, w, r, &c->goal_dist);
    memcpy(c->goal_at, pos_of(w, c->partner), sizeof c->goal_at);
    for (int i = 0; i < 3; i++)
        c->goal_rot[i] = r[i] + c->base[i];
    float k = dt * 12.0f;
    lerp(c->at, c->goal_at, k);
    ease_angles(c->rot, c->goal_rot, k);
    c->dist = c->goal_dist + (c->dist - c->goal_dist) * k;
    orbit(c->at, c->rot, c->dist, c->eye);
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
}

/* FUN_08874228: the countdown's overview, over the middle of every OKE. */
static void set_overview(BattleCamera *c, const BattleCamWorld *w)
{
    float lo[2] = {3.4e38f, 3.4e38f}, hi[2] = {-3.4e38f, -3.4e38f};
    bool any = false;
    for (int i = 0; i < BCAM_OKES; i++) {
        const BattleCamOke *o = oke(w, i);
        if (!o)
            continue;
        any = true;
        lo[0] = fminf(lo[0], o->pos[0]);
        hi[0] = fmaxf(hi[0], o->pos[0]);
        lo[1] = fminf(lo[1], o->pos[2]);
        hi[1] = fmaxf(hi[1], o->pos[2]);
    }
    if (!any)
        lo[0] = lo[1] = hi[0] = hi[1] = 0.0f;
    float size = sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1])) * 0.5f;
    if (size < 30.0f)
        size = 30.0f;
    c->at[0] = lo[0] + (hi[0] - lo[0]) * 0.5f;
    c->at[2] = lo[1] + (hi[1] - lo[1]) * 0.5f;
    c->at[1] = ground(w, c->at[0], c->at[2]);
    memcpy(c->goal_at, c->at, sizeof c->at);
    c->rot[0] = -0.20943952f; /* 0xbe567750 */
    c->rot[1] = -0.48869219f; /* 0xbefa35dd */
    c->rot[2] = 0.0f;
    c->dist = size * 2.2f;
    c->yaw_speed = 0.0069813170f; /* 0x3be4c388: 0.4 degrees */
    c->dist_speed = 0.0f;
}

/* FUN_0886baf8. */
static void update_overview(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    c->rot[0] += dt * 2.0f * DEG;
    c->rot[1] += dt * 30.0f * c->yaw_speed;
    c->rot[0] = clampf(c->rot[0], -HALF_PI, HALF_PI);
    c->rot[1] = wrap(c->rot[1]);
    c->dist = clampf(c->dist, 10.0f, 500.0f);
    orbit(c->at, c->rot, c->dist, c->eye);
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
}

/* UpdateViewActive (FUN_0886db78). */
static void active_update(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    if (w->pad_on) {
        if (w->held & B_RIGHT)
            c->view_off[1] -= c->active_step;
        else if (w->held & B_LEFT)
            c->view_off[1] += c->active_step;
        else if (w->held & B_UP)
            c->view_off[0] += c->active_step;
        else if (w->held & B_DOWN)
            c->view_off[0] -= c->active_step;
        c->view_off[0] = clampf(c->view_off[0], -60.0f * DEG, 60.0f * DEG);
        c->view_off[1] = clampf(c->view_off[1], -60.0f * DEG, 60.0f * DEG);
    }
    c->active_step = w->held & B_DPAD ? c->active_step + (0.055850536f - c->active_step) * 0.04f : 0.0034906585f;
    if (w->paused)
        return;
    if (c->shot_left == 0.0f || (w->pressed & B_CIRCLE)) {
        pick_shot(c, w);
        c->shot_left = SHOT_TIME;
        const BattleCamOke *o = oke(w, c->shot_oke);
        if (o && o->busy)
            c->shot_left += (float)(rnd(c) % 200) / 100.0f;
        c->view_off[0] = c->view_off[1] = 0.0f;
        c->shot_watch = true;
        switch (c->shot) {
        case 1: set_behind(c, w); break;
        case 2: set_flyby(c, w); break;
        case 3: set_pair(c, w); break;
        case 4: set_past(c, w); break;
        case 5: set_overview(c, w); break;
        default: set_orbit(c, w); break;
        }
    }
    switch (c->shot) {
    case 1: update_behind(c, w, dt); break;
    case 2: update_flyby(c, w, dt); break;
    case 3: update_pair(c, w, dt); break;
    case 4: update_past(c, w, dt); break;
    case 5: update_overview(c, w, dt); break;
    default: update_orbit(c, w, dt); break;
    }
    /* someone in the shot went down: cut in a second */
    if (c->shot_watch && ((c->subject >= 0 && !alive(w, c->subject)) || (c->partner >= 0 && !alive(w, c->partner)))) {
        c->shot_watch = false;
        c->shot_left = 1.0f;
    }
    c->shot_left = fmaxf(0.0f, c->shot_left - dt);
}

/* ---- RC: the view while the player drives an OKE ---- */

/* A tilt the game's code doesn't show: InitViewRC sets the pitch from the body's row
 * (+4, 0 for every body) and FUN_0886ffe8 adds only the turn to the target, so by the
 * code the view is level, but PPSSPP shows the RC view about 9 degrees down. Until
 * that's found, the port keeps the 10 degrees its old chase view used. A stand-in,
 * not the game's. */
#define RC_TILT_STANDIN (-10.0f * DEG)

/* InitViewRC (FUN_0886fbf4): behind the driven OKE at its body's height, pitch and
 * distance (0x08c79118 +0, +4, +8), snapped there. */
static void rc_start(BattleCamera *c, const BattleCamWorld *w)
{
    c->subject = w->watch;
    c->partner = -1;
    const BattleCamOke *o = oke(w, c->subject);
    memset(c->rot, 0, sizeof c->rot);
    memset(c->goal_rot, 0, sizeof c->goal_rot);
    memset(c->base, 0, sizeof c->base);
    memset(c->smooth, 0, sizeof c->smooth);
    memset(c->aim, 0, sizeof c->aim);
    if (!o)
        return;
    c->height = o->look;
    c->base[0] = o->pitch + RC_TILT_STANDIN;
    c->goal_dist = o->dist;
    c->goal_rot[0] = wrap(c->base[0]);
    c->goal_rot[1] = wrap(yaw_behind(o) + c->base[1]);
    c->goal_rot[2] = c->base[2];
    memcpy(c->goal_at, o->pos, sizeof c->goal_at);
    c->dist = c->goal_dist;
    c->goal_at[1] += c->height;
    memcpy(c->at, c->goal_at, sizeof c->at);
    memcpy(c->rot, c->goal_rot, sizeof c->rot);
    memcpy(c->smooth, c->goal_rot, sizeof c->smooth);
}

void battle_camera_rc_chip(BattleCamera *c, const BattleCamWorld *w, int view, int zoom)
{
    if (view < 0 || view > 6 || zoom < 0 || zoom > 2 || !c->rc_ready)
        return;
    if (view == c->rc_view && zoom == c->rc_zoom)
        return;
    if (view == 6)
        return; /* FUN_0886bf94's view isn't ported */
    if (!(c->rc_view < 5 && c->rc_view == view))
        rc_start(c, w);
    const BattleCamOke *o = oke(w, w->watch);
    c->base[1] = w->rc_turn[view] * DEG;
    if (view == 4)
        c->base[0] = -HALF_PI; /* from above */
    c->goal_dist = zoom == 2 ? (o ? o->dist : c->goal_dist) : w->rc_dist[zoom];
    c->rc_view = view == 1 && zoom == 2 ? -1 : view;
    c->rc_zoom = zoom;
}

/* FUN_0886ffe8, its plain chase (views -1 to 4): the look-at point and the orbit ease
 * behind the OKE at 12 a second; the view also turns, at 3.6 a second, to pitch at
 * its target when the target is in front (the turn is held to 60 degrees). */
void battle_camera_rc_update(BattleCamera *c, const BattleCamWorld *w, float dt)
{
    if (!c->rc_ready) {
        rc_start(c, w);
        c->rc_ready = true;
    }
    const BattleCamOke *o = oke(w, c->subject);
    if (!o)
        return;
    c->partner = o->target >= 0 && oke(w, o->target) ? o->target : -1;
    float k = dt * 12.0f;
    memcpy(c->goal_at, o->pos, sizeof c->goal_at);
    c->goal_at[1] += c->height;
    c->goal_rot[0] = wrap(c->base[0]);
    c->goal_rot[1] = wrap(yaw_behind(o) + c->base[1]);
    c->goal_rot[2] = c->base[2];
    lerp(c->at, c->goal_at, k);
    ease_angles(c->smooth, c->goal_rot, k);
    c->dist = c->goal_dist + (c->dist - c->goal_dist) * k;
    orbit(c->at, c->smooth, c->dist, c->eye);
    float want[3] = {0.0f, 0.0f, 0.0f};
    const BattleCamOke *t = oke(w, c->partner);
    if (t && (c->rc_view == -1 || c->rc_view == 1 || c->rc_view == 5)) {
        float d[3];
        sub(t->pos, o->pos, d);
        if (o->fwd[0] * d[0] + o->fwd[1] * d[1] + o->fwd[2] * d[2] > 0.0f) {
            float v[3];
            sub(c->eye, t->pos, v);
            want[0] = clampf(wrap(pitch_of(v)), -60.0f * DEG, 60.0f * DEG);
        }
    }
    float d[3] = {wrap(want[0] - c->aim[0]), wrap(want[1] - c->aim[1]), want[2] - c->aim[2]};
    for (int i = 0; i < 3; i++) {
        c->aim[i] += d[i] * dt * 3.6f;
        c->goal_rot[i] += c->aim[i];
    }
    ease_angles(c->rot, c->goal_rot, k);
    float push = ground_push(w, c->eye, c->rot);
    if (push > 0.0f)
        c->eye[1] += push;
}

void battle_camera_pull_back(float eye[3], float at[3], float near)
{
    float f[3];
    sub(at, eye, f);
    float n = len(f);
    if (n < 1e-6f)
        return;
    for (int i = 0; i < 3; i++) {
        eye[i] -= f[i] / n * near;
        at[i] -= f[i] / n * near;
    }
}

/* ---- the mode ---- */

void battle_camera_update(BattleCamera *c, const BattleCamWorld *w, int mode, float dt)
{
    if (mode < BCAM_ACTIVE || mode > BCAM_MANUAL)
        mode = BCAM_ACTIVE;
    if (mode != c->mode) {
        int prev = c->mode;
        c->mode = mode;
        if (mode == BCAM_ACTIVE) { /* FUN_0886ad04: a random slot, then the next alive */
            c->shot_oke = (int)(rnd(c) % BCAM_OKES);
            next_alive(c, w);
            c->shot_left = 0.0f;
        } else if (mode == BCAM_TRACKING) { /* FUN_0886ad48 */
            c->subject = -1;
            c->view_off[0] = c->view_off[1] = 0.0f;
        } else {
            manual_init(c, prev == 3);
        }
    }
    if (mode == BCAM_ACTIVE)
        active_update(c, w, dt);
    else if (mode == BCAM_TRACKING)
        track_update(c, w, dt);
    else
        manual_update(c, w, dt);
}

void battle_camera_view(const BattleCamera *c, float eye[3], float at[3], float up[3])
{
    float r[3] = {c->rot[0] + c->view_off[0], c->rot[1] + c->view_off[1], c->rot[2]};
    float back[3] = {0.0f, 0.0f, 1.0f}, top[3] = {0.0f, 1.0f, 0.0f}, b[3];
    rotate(r, back, b);
    rotate(r, top, up);
    for (int i = 0; i < 3; i++) {
        eye[i] = c->eye[i];
        at[i] = c->eye[i] - b[i] * 10.0f;
    }
}
