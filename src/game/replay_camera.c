/* The replay's camera frames and the camera the game makes for a battle: see
 * replay_camera.h. Function names are the game's (CReplayCenter::SReplayCameraData,
 * CReplayCameraDirector, CReplayCameraAssistant); addresses are given at each one. */
#include "replay_camera.h"

#include <math.h>
#include <string.h>

/* ---- random numbers ----
 * The game uses its one random generator (FUN_08b0474c). The port keeps its own,
 * seeded from the battle's seed, so the same battle gets the same camera. */
static uint32_t g_rand = 0x2545F491u;

uint32_t replay_cam_rand(void)
{
    uint32_t x = g_rand;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rand = x ? x : 0x2545F491u;
    return g_rand >> 1; /* the game's values are positive */
}

/* ---- SReplayCameraData ---- */

static int cam_len(uint32_t w) { return (int)CAM_LEN(w); }

uint32_t *replay_cam_at(Replay *r, int t) /* FUN_08a582b0 */
{
    if (t >= REPLAY_CAMERA_SLOTS)
        t = REPLAY_CAMERA_SLOTS - 1;
    for (int k = t; k >= 0; k--)
        if (r->camera[k] & CAM_USED)
            return t < k + cam_len(r->camera[k]) ? &r->camera[k] : NULL;
    return NULL;
}

int replay_cam_start(const Replay *r, const uint32_t *rect) /* FUN_08a58580 */
{
    return rect ? (int)(rect - r->camera) : 0;
}

uint32_t *replay_cam_before(Replay *r, int t) /* FUN_08a5830c */
{
    uint32_t *c = replay_cam_at(r, t);
    if (c)
        t = replay_cam_start(r, c);
    while (--t >= 0)
        if ((c = replay_cam_at(r, t)) != NULL)
            return c;
    return NULL;
}

uint32_t *replay_cam_after(Replay *r, int t) /* FUN_08a58398 */
{
    uint32_t *c = replay_cam_at(r, t);
    t = c ? replay_cam_start(r, c) + cam_len(*c) : t + 1;
    for (; t <= 300; t++)
        if ((c = replay_cam_at(r, t)) != NULL)
            return c;
    return NULL;
}

static bool fits(Replay *r, int t, int len) /* FUN_08a581e8 */
{
    if (replay_cam_at(r, t))
        return false;
    for (int k = t + 1; k < t + len; k++)
        if (k < REPLAY_CAMERA_SLOTS && (r->camera[k] & CAM_USED))
            return false;
    return true;
}

bool replay_cam_place(Replay *r, int t, uint32_t word) /* FUN_08a58448 */
{
    if (t < 0 || t >= REPLAY_CAMERA_SLOTS || !fits(r, t, cam_len(word)))
        return false;
    r->camera[t] = word | CAM_USED;
    return true;
}

static bool replace(Replay *r, int t, uint32_t word) /* FUN_08a584e0 */
{
    if (t < 0 || t >= REPLAY_CAMERA_SLOTS || !(r->camera[t] & CAM_USED))
        return false;
    r->camera[t] = word;
    return true;
}

void replay_cam_delete(Replay *r, int t) /* FUN_08a58518 */
{
    uint32_t *c = replay_cam_at(r, t);
    if (c)
        *c = 0;
}

static uint32_t with_len(uint32_t w, int len) { return (w & 0xFE00FFFFu) | ((uint32_t)len & 0x1FFu) << 16; }

/* The frame right after `rect` gives up its first second, or goes if it has one. */
static void push_next(Replay *r, int end)
{
    if (end >= REPLAY_CAMERA_SLOTS)
        return;
    uint32_t *n = replay_cam_at(r, end);
    if (!n)
        return;
    if (cam_len(*n) == 1) {
        *n = 0;
        return;
    }
    uint32_t w = with_len(*n, cam_len(*n) - 1);
    *n = 0;
    if (end + 1 < REPLAY_CAMERA_SLOTS)
        r->camera[end + 1] = w;
}

int replay_cam_extend(Replay *r, uint32_t *rect) /* FUN_08a58910 */
{
    int s = replay_cam_start(r, rect);
    push_next(r, s + cam_len(*rect));
    *rect = with_len(*rect, cam_len(*rect) + 1);
    return s;
}

int replay_cam_move_right(Replay *r, uint32_t *rect) /* FUN_08a585a8 */
{
    int s = replay_cam_start(r, rect);
    if (s + 1 >= REPLAY_CAMERA_SLOTS)
        return s;
    push_next(r, s + cam_len(*rect));
    r->camera[s + 1] = *rect;
    r->camera[s] = 0;
    return s + 1;
}

int replay_cam_move_left(Replay *r, uint32_t *rect) /* FUN_08a58790 */
{
    int s = replay_cam_start(r, rect);
    if (s <= 0)
        return s;
    uint32_t *p = replay_cam_at(r, s - 1);
    if (p) {
        if (cam_len(*p) == 1)
            *p = 0;
        else
            *p = with_len(*p, cam_len(*p) - 1);
    }
    r->camera[s - 1] = *rect;
    r->camera[s] = 0;
    return s - 1;
}

void replay_cam_shrink(uint32_t *rect) /* FUN_08a58af0 */
{
    *rect = with_len(*rect, cam_len(*rect) - 1);
}

static const ReplaySecond *second(const Replay *r, int i, int t) /* FUN_08a57e00 */
{
    if (t > REPLAY_SECONDS - 1)
        t = REPLAY_SECONDS - 1;
    if (t < 0)
        t = 0;
    return &r->sec[i][t];
}

bool replay_oke_alive(const Replay *r, int i, int t)
{
    return i >= 0 && i < r->count && (second(r, i, t)->flags & 0x3FFu) != 0;
}

/* CReplayCenter FUN_08a573ac: an OKE alive in second t other than `not`, counting
 * a random 1-15 of them round the six. */
static int random_alive(const Replay *r, int t, int not)
{
    int want = (int)((replay_cam_rand() >> 2) % 15u) + 1, seen = 0, i = 0;
    for (int tries = 99; tries > 0; tries--) {
        if (i != not && replay_oke_alive(r, i, t) && ++seen >= want)
            return i;
        i = (i + 1) % 6;
    }
    return not != -1 ? not : 0;
}

/* ---- CReplayCameraDirector (FUN_08a51010) ---- */

typedef struct Slot {
    bool used;
    int oke, len;
    bool death; /* +1: made for a destruction */
    int start, score;
} Slot;

typedef struct Director {
    const Replay *r;
    int n;                    /* seconds + 1 */
    bool present[6];
    int16_t score[6][REPLAY_CAMERA_SLOTS];
    int death[6];
    Slot slot[REPLAY_CAMERA_SLOTS];
    bool lock[REPLAY_CAMERA_SLOTS];
} Director;

static Slot *slot_at(Director *d, int t) /* FUN_08a519fc */
{
    for (int k = t; k >= 0; k--)
        if (k < REPLAY_CAMERA_SLOTS && d->slot[k].used)
            return t < k + d->slot[k].len ? &d->slot[k] : NULL;
    return NULL;
}

static bool is_free(Director *d, int t) /* FUN_08a51d28 */
{
    return t >= 0 && t < d->n && !slot_at(d, t);
}

static int free_run(Director *d, int t, int most) /* FUN_08a517e8 */
{
    int k = 0;
    while (k < most && is_free(d, t + k))
        k++;
    return k;
}

static int free_from(Director *d, int t) /* FUN_08a51d84 */
{
    int k = 0;
    while (t + k < d->n && is_free(d, t + k))
        k++;
    return k;
}

static void set_slot(Director *d, int oke, int t, int len) /* FUN_08a51b44 */
{
    Slot *s = &d->slot[t];
    s->used = true;
    s->oke = oke & 7;
    s->len = len & 15;
    s->start = t;
}

/* FUN_08a51ba8: each OKE's score for each second: hit 15, fired 10, melee 20, +2 with
 * a lock-on; -1 once destroyed (and for absent OKEs). */
static void scores(Director *d)
{
    memset(d->score, 0xFF, sizeof d->score);
    for (int i = 0; i < 6; i++)
        d->death[i] = -1;
    for (int o = 0; o < 6; o++) {
        if (!d->present[o])
            continue;
        int prev = 1000;
        d->score[o][0] = 0;
        for (int t = 1; t < d->n; t++) {
            uint16_t f = second(d->r, o, t - 1)->flags;
            int hp = f & 0x3FF;
            if (prev == 0 && hp == 0) {
                d->score[o][t] = -1;
                continue;
            }
            if (prev != 0 && hp == 0)
                d->death[o] = t;
            int s = 0;
            if (f & 0x1000)
                s = 15;
            if (f >> 10 & 1)
                s += 10;
            if (f >> 10 & 2)
                s += 20;
            if (s && (f & 0xE000) != 0xE000)
                s += 2;
            d->score[o][t] = (int16_t)s;
            prev = hp;
        }
    }
}

/* FUN_08a51740: the OKE (not `not`) with the best score over [t, t + len); `not` when
 * none beats -1. */
static int best_oke(Director *d, int t, int len, int not, int *sum)
{
    int pick = -1;
    *sum = -1;
    for (int o = 0; o < 6; o++) {
        if (o == not)
            continue;
        int s = 0;
        for (int k = t; k < t + len; k++)
            if (k < d->n)
                s += d->score[o][k];
        if (*sum < s && s < 100000000) {
            *sum = s;
            pick = o;
        }
    }
    return pick == -1 ? not : pick;
}

static void start_camera(Director *d) /* FUN_08a5185c (SetStartCamera) */
{
    int left = (int)(replay_cam_rand() % 60u), u = 0;
    for (int guard = 0; guard < 1000 && (!d->present[u] || --left > 0); guard++)
        u = (u + 1) % 6;
    set_slot(d, u, 0, 1);
    d->lock[0] = true;
}

static bool recent(Director *d, int oke, int t) /* FUN_08a51e98 */
{
    for (int c = 0;; c++) {
        if (--t < 0)
            return false;
        Slot *s = slot_at(d, t);
        if (s && s->oke == oke)
            return true;
        if (c >= 3)
            return false;
    }
}

static void deaths(Director *d) /* FUN_08a5194c, FUN_08a51df4, FUN_08a51a58 */
{
    for (int o = 0; o < 6; o++) {
        int t = d->death[o];
        if (t == -1 || t == 0 || slot_at(d, t) || slot_at(d, t - 1) || slot_at(d, t + 1) || recent(d, o, t))
            continue;
        int p = t + 1, st = p - 2, len = 3;
        if (is_free(d, st))
            len = 4;
        else
            st = p - 1;
        if (d->n <= p + 1)
            len--;
        set_slot(d, o, st, len);
        d->slot[st].death = true;
        d->lock[st] = true;
    }
}

static void fill(Director *d, int seconds) /* FUN_08a5152c */
{
    int prev = -1;
    for (int t = 1; t < seconds + 1;) {
        if (!is_free(d, t)) {
            t++;
            continue;
        }
        int sum[3], oke[4], ahead;
        for (int k = 0; k < 3; k++)
            oke[k] = best_oke(d, t, k + 3, prev, &sum[k]);
        if (sum[0] == 0)
            oke[0] = random_alive(d->r, t, prev);
        oke[3] = best_oke(d, t + 3, 3, prev, &ahead);
        int len, pick;
        if (sum[1] < ahead && sum[2] < ahead) {
            len = 3, pick = oke[0];
        } else if (sum[0] < sum[1]) {
            if (sum[1] < sum[2])
                len = 5, pick = oke[2];
            else
                len = 4, pick = oke[1];
        } else if (sum[0] < sum[2]) {
            len = 5, pick = oke[2];
        } else {
            len = 3, pick = oke[0];
        }
        if (pick == -1) {
            t++;
            continue;
        }
        int got = free_run(d, t, len);
        if (got < 3 && (got < 1 || t + got < seconds)) {
            t++;
            continue;
        }
        set_slot(d, pick, t, got);
        t += got;
        prev = pick;
    }
}

static Slot *slot_before(Director *d, const Slot *s) /* FUN_08a513b8 */
{
    for (int k = s->start - 1; k >= 0; k--) {
        Slot *p = slot_at(d, k);
        if (p)
            return p;
    }
    return NULL;
}

static Slot *slot_after(Director *d, const Slot *s) /* FUN_08a51300 */
{
    for (int k = s->start + s->len; k < d->n; k++) {
        Slot *p = slot_at(d, k);
        if (p)
            return p;
    }
    return NULL;
}

/* FUN_08a510d8: two frames in a row on the same OKE get a different OKE. */
static void unrepeat(Director *d)
{
    for (int t = 0, guard = 0; t < d->n && guard < 100000; guard++) {
        Slot *s = slot_at(d, t);
        if (!s) {
            t++;
            continue;
        }
        if (d->lock[s->start]) {
            t += s->len;
            continue;
        }
        Slot *p = slot_before(d, s);
        int sum;
        if ((p ? p->oke : -1) == s->oke) {
            int o = best_oke(d, s->start, s->len, s->oke, &sum);
            if (o != -1) {
                s->oke = o & 7;
                s->score = sum;
            }
        }
        Slot *n = slot_after(d, s);
        if (n && d->lock[n->start] && s->oke == n->oke) {
            int o = best_oke(d, s->start, s->len, s->oke, &sum);
            if (o != -1) {
                s->oke = o & 7;
                s->score = sum;
                d->lock[s->start] = true;
                if (p) {
                    t = p->start;
                    continue;
                }
            }
        }
        t += s->len;
    }
}

static void move_slot(Director *d, Slot *from, int to, int grow)
{
    Slot s = *from;
    memset(from, 0, sizeof *from);
    s.start = to;
    s.len += grow;
    d->slot[to] = s;
}

static Slot *slot_prev_of(Director *d, int t) /* FUN_08a514c8 */
{
    while (--t >= 0) {
        Slot *s = slot_at(d, t);
        if (s)
            return s;
    }
    return NULL;
}

static Slot *slot_next_of(Director *d, int t) /* FUN_08a51450 */
{
    while (++t < d->n) {
        Slot *s = slot_at(d, t);
        if (s)
            return s;
    }
    return NULL;
}

/* FUN_08a52f80: the gaps of one or two seconds go to the frames beside them. */
static void close_gaps(Director *d)
{
    for (int t = 0; t < d->n; t++) {
        int gap = free_from(d, t);
        if (gap <= 0)
            continue;
        Slot *p = slot_prev_of(d, t), *n = slot_next_of(d, t);
        int plen = p && !p->death ? p->len : 1000, nlen = n ? n->len : 1000;
        if (plen == 1000 && nlen == 1000)
            continue;
        if (gap == 1) {
            if (nlen < plen)
                move_slot(d, n, t, 1);
            else
                p->len++;
        } else if (nlen == 1000) {
            p->len += 2;
        } else if (plen == 1000) {
            move_slot(d, n, t, 2);
        } else {
            p->len++;
            if (t + 1 < REPLAY_CAMERA_SLOTS)
                move_slot(d, n, t + 1, 1);
        }
    }
}

/* FUN_08a522bc: the OKE's lock-on target is alive and within 120. */
static bool lock_close(const Replay *r, int t, int oke)
{
    const ReplaySecond *a = second(r, oke, t);
    int lk = a->flags >> 13 & 7;
    if (lk == 7 || lk >= MAX_OKES)
        return false;
    const ReplaySecond *b = second(r, lk, t);
    if (!(b->flags & 0x3FF))
        return false;
    float dx = (a->pos[0] - b->pos[0]) / 32.0f, dy = (a->pos[1] - b->pos[1]) / 32.0f,
          dz = (a->pos[2] - b->pos[2]) / 32.0f;
    return sqrtf(dx * dx + dy * dy + dz * dz) <= 120.0f;
}

/* FUN_08a5241c: the other OKEs round the filmed one, by quarter of its facing:
 * [0] ahead-left... as the game counts them (0 behind one side, 1 behind the other,
 * 2 and 3 in front). */
static void quarters(Director *d, int t, int oke, int q[4])
{
    memset(q, 0, sizeof(int) * 4);
    const ReplaySecond *me = second(d->r, oke, t);
    float a = me->rot[0] / 1024.0f, fx = sinf(a), fz = cosf(a);
    for (int o = 0; o < 6; o++) {
        if (!d->present[o] || o == oke)
            continue;
        const ReplaySecond *it = second(d->r, o, t);
        float vx = (float)(it->pos[0] - me->pos[0]), vy = (float)(it->pos[1] - me->pos[1]),
              vz = (float)(it->pos[2] - me->pos[2]);
        float k = 1.0f / sqrtf(vx * vx + vy * vy + vz * vz);
        vx *= k, vy *= k, vz *= k;
        float dot = fx * vx + fz * vz;
        float ang = acosf(dot > 1.0f ? 1.0f : dot < -1.0f ? -1.0f : dot);
        float cross_y = fz * vx - fx * vz; /* (f x v) . up */
        if (cross_y > 0.0f)
            ang = -ang;
        if (ang > 0.0f)
            q[ang < 1.5707964f ? 3 : 0]++;
        else if (ang > -1.5707964f)
            q[2]++;
        else
            q[1]++;
    }
}

static int pick_side(const int q[4]) /* FUN_08a52d84 */
{
    int v[4] = {q[1] + q[2], q[0] + q[3], q[0] + q[1], q[2] + q[3]};
    int a = v[1] < v[0] ? 0 : 1, b = v[3] < v[2] ? 2 : 3;
    return v[b] < v[a] ? a : b;
}

static int pick_dir(const int q[4]) /* FUN_08a52d08 */
{
    int v[4] = {q[2] + q[3], q[1] + q[0], q[1] + q[2], q[0] + q[3]};
    int a = v[1] < v[0] ? 0 : 1, b = v[3] < v[2] ? 2 : 3;
    return v[b] < v[a] ? a : b;
}

static int pick_turn(int side, const int q[4]) /* FUN_08a52c4c */
{
    switch (side) {
    case 0: return q[2] + q[3] <= q[0] + q[1];
    case 1: return q[0] + q[1] <= q[2] + q[3];
    case 2: return q[0] + q[3] <= q[1] + q[2];
    case 3: return !(q[0] + q[3] < q[1] + q[2]);
    default: return 1;
    }
}

static uint32_t set_param(uint32_t w, int i, uint32_t v) { return (w & ~(0xFu << (4 * i))) | (v & 0xF) << (4 * i); }

/* The tracker {last value, run} that keeps one setting alternating (the fourth
 * argument of FUN_08a526c0 and its siblings). */
static void track(int tr[2], int v)
{
    if (tr[0] == v) {
        tr[1]++;
    } else {
        tr[0] = v;
        tr[1] = 1;
    }
}

static uint32_t alternate(uint32_t w, int i, int tr[2], int check)
{
    if (tr[1] < 2) {
        w = set_param(w, i, replay_cam_rand() & 1);
        track(tr, CAM_PARAM(w, check) == 0 ? 0 : 1);
    } else {
        w = set_param(w, check, tr[0] == 0 ? 1 : 0);
        tr[0] = tr[0] == 0;
        tr[1] = 0;
    }
    return w;
}

static int pick_type(Director *d, const Slot *s, int prev, bool close, int count) /* FUN_08a52e00 */
{
    if (s->start == 0)
        return CAM_CIRCLE_ALL;
    if (!s->death && count > 3 && s->score < 0x29 && replay_cam_rand() % 100u < 50u)
        return CAM_CIRCLE_ALL;
    static const int k_types[8] = {0, 1, 2, 3, 3, 0, 1, 2}; /* 0x08c2548c */
    unsigned m = close ? 0x50u : 0x30u, n = close ? 5u : 3u, base = close ? 0u : 5u;
    (void)d;
    for (int i = 0; i < 10; i++) {
        int t = k_types[base + replay_cam_rand() % m % n];
        if (t != prev)
            return t;
    }
    return CAM_FIXED_REAR;
}

static void make_words(Director *d, Replay *r) /* FUN_08a52034 */
{
    int tr[2] = {1, 2}, prev = 5, count = 0;
    for (int t = 0; t < d->n; t++) {
        Slot *s = &d->slot[t];
        if (!s->used)
            continue;
        bool close = lock_close(r, t, s->oke);
        int type = pick_type(d, s, prev, close, count);
        prev = type;
        int q[4];
        quarters(d, t, s->oke, q);
        uint32_t w = (uint32_t)s->len << 16 | (uint32_t)s->oke << 25 | (uint32_t)type;
        switch (type) {
        case CAM_FIXED_REAR: { /* FUN_08a528f4 */
            int lk = second(r, s->oke, t)->flags >> 13 & 7;
            w = set_param(w, 1, replay_cam_rand() % 3u);
            w = set_param(w, 2, lk != 7);
            track(tr, 0);
            break;
        }
        case CAM_TRACK: /* FUN_08a52b08 */
            w = set_param(w, 2, (uint32_t)pick_side(q));
            w = set_param(w, 3, replay_cam_rand() % 5u);
            w = alternate(w, 1, tr, 2);
            break;
        case CAM_CIRCLE_PAIR: /* FUN_08a529ac */
            w = set_param(w, 2, (uint32_t)pick_side(q));
            w = set_param(w, 3, (uint32_t)pick_turn((int)CAM_PARAM(w, 2), q));
            w = alternate(w, 1, tr, 2);
            break;
        case CAM_CIRCLE_ALL: /* FUN_08a52810 */
            w = set_param(w, 1, replay_cam_rand() % 3u);
            w = set_param(w, 2, (uint32_t)pick_dir(q));
            w = set_param(w, 3, replay_cam_rand() & 1);
            track(tr, 1);
            count = -1;
            break;
        default: /* CAM_CIRCLE_OKE, FUN_08a526c0 */
            w = set_param(w, 1, (uint32_t)pick_side(q));
            w = set_param(w, 3, (uint32_t)pick_turn((int)CAM_PARAM(w, 1), q));
            w = alternate(w, 2, tr, 2);
            break;
        }
        replay_cam_place(r, t, w);
        count++;
    }
}

/* CReplayCameraAssistant::CreateNewCameraRect (FUN_08a53738): a frame on a random
 * living OKE with a random type and settings (counts at 0x08c25566). */
static uint32_t random_rect(Replay *r, int t, int len, int not)
{
    static const int16_t k_counts[CAM_TYPES][3] = {{4, 3, 3}, {3, 2, -1}, {2, 4, -1}, {2, 4, 3}, {3, 3, -1}};
    int oke = random_alive(r, t, not);
    uint32_t w = CAM_USED | ((uint32_t)len & 0x1FF) << 16 | (uint32_t)(oke & 7) << 25;
    int type = (int)(replay_cam_rand() % 5u);
    w |= (uint32_t)type;
    for (int i = 0; i < 3; i++)
        if (k_counts[type][i] != -1)
            w = set_param(w, i + 1, replay_cam_rand() % (uint32_t)k_counts[type][i]);
    return w;
}

static int gap_from(Replay *r, int t) /* FUN_08a53590 */
{
    int c = 0;
    while (t < r->seconds && !replay_cam_at(r, t))
        c++, t++;
    return c;
}

static uint32_t *first_from(Replay *r, int t) /* FUN_08a53608 */
{
    for (; t < r->seconds; t++) {
        uint32_t *c = replay_cam_at(r, t);
        if (c)
            return c;
    }
    return NULL;
}

/* FUN_08a51f48 with FUN_08a533bc: whatever is still uncovered is filled. */
static void cover(Replay *r, int n)
{
    for (int t = 0, guard = 0; t < n && guard < 1000; guard++) {
        uint32_t *cur = replay_cam_at(r, t), f;
        if (cur) {
            int g = gap_from(r, t + cam_len(*cur));
            f = g == 1 || g == 2 ? with_len(*cur, cam_len(*cur) + g) : *cur;
        } else {
            int g = gap_from(r, t), len = g ? g : 1;
            uint32_t *nx = g < 3 ? first_from(r, t) : NULL;
            if (g > 2)
                f = random_rect(r, t, len > 6 ? 4 : len, -1);
            else if (nx)
                f = with_len(*nx, cam_len(*nx) + len);
            else
                f = random_rect(r, t, len, -1);
        }
        if (!cur || f != *cur)
            if (!replace(r, t, f))
                replay_cam_place(r, t, f);
        int step = cam_len(f);
        t += step > 0 ? step : 1;
    }
}

void replay_camera_auto(Replay *r)
{
    static Director d;
    memset(&d, 0, sizeof d);
    memset(r->camera, 0, sizeof r->camera);
    g_rand = r->seed ^ 0x9E3779B9u;
    if (!g_rand)
        g_rand = 0x2545F491u;
    d.r = r;
    d.n = r->seconds + 1;
    if (d.n > REPLAY_CAMERA_SLOTS)
        d.n = REPLAY_CAMERA_SLOTS;
    for (int i = 0; i < r->count && i < 6; i++)
        d.present[i] = true;
    scores(&d);
    start_camera(&d);
    deaths(&d);
    fill(&d, r->seconds);
    unrepeat(&d);
    close_gaps(&d);
    make_words(&d, r);
    cover(r, d.n);
}
