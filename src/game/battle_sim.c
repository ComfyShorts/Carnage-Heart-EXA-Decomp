/* See battle_sim.h. */
#include "battle_sim.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "pgchip_edit.h"
#include "psp_shim.h"
#include "team_trade.h"

/* oke_parts.h (not included: its OKE_OPTIONS is the part count, not the slots) */
int body_weight(int body);
int body_weapons(int body);
int body_type(int body);
int oke_payload(const OkeDataBase *card);
int oke_energy_amount(const OkeDataBase *card);
int armor_weight(const OkeDataBase *card, int armor);
int add_armor_weight(const OkeDataBase *card, int add_armor);
int weapon_weight(int weapon, int ammo);
int option_weight(int option);
int cpu_weight(int cpu);
int oke_weight(const OkeDataBase *card);
int32_t hw_get(const OkeDataBase *card, int off);

#define DEG (3.14159265f / 180.0f)

/* ---- numbers from the executable (read at run time, see gamedata.h) ---- */

/* Chips per second by CPU part (FUN_08856704, table at 0x08bd5f88). */
int battle_chip_speed(int cpu_part)
{
    if (cpu_part < 0 || cpu_part > 7)
        cpu_part = 1;
    return (int)gamedata_word(0x003D1F88u + 4u * (uint32_t)cpu_part, 120);
}

/* PGCHIP::CRange step -> distance (FUN_089fc37c): five scale levels, each a base
 * step (0x08c1cb7c), base length (0x08c1cbd0) and magnification (0x08c1cab4). */
int battle_range_distance(int step)
{
    if (step < 0)
        return -battle_range_distance(-step);
    int base_step[5], base_len[5], mag[5];
    for (int i = 0; i < 5; i++) {
        base_step[i] = (int)gamedata_word(0x00418B7Cu + 4u * (uint32_t)i, (uint32_t)(i * 25));
        base_len[i] = (int)gamedata_word(0x00418BD0u + 4u * (uint32_t)i, (uint32_t)(i * 50));
        mag[i] = (int)gamedata_word(0x00418AB4u + 4u * (uint32_t)i, 2);
    }
    /* FUN_089fc2f0 picks the level; note the game's order puts level 4 before 3. */
    int lvl = 0;
    if (step >= base_step[1]) {
        lvl = 1;
        if (step >= base_step[2]) {
            lvl = 2;
            if (step >= base_step[3])
                lvl = step < base_step[4] ? 3 : 4;
        }
    }
    return base_len[lvl] + mag[lvl] * (step - base_step[lvl]);
}



#define O(t) ((Oke *)(t))

/* Which enemy a chip means. CBattleOke keeps two: the lock (+0x9f74), set only by
 * Lock On (FUN_088464b0) and Counter Lock On (FUN_088475a0), and the fire / attack
 * target (+0x9f78), set by Select and Fire (FUN_08845038) and Attack
 * (FUN_08844a88). "The target" (FUN_0883d560) is +0x9f78 when set, else +0x9f74.
 * Scan for OKE and Auto Rotate find enemies but change neither. Both are dropped
 * when the OKE is out of play or over 1.5 x the search range away (FUN_08840db4).
 * Without either the port still takes the nearest live enemy (a stand-in: the game
 * would have none). With one OKE a side that is always the other one. */
static Oke *nearest_enemy(const Oke *o, bool live)
{
    Battle *b = o->battle;
    Oke *best = NULL;
    float bd = 0.0f;
    for (int i = 0; i < b->count; i++) {
        Oke *e = &b->oke[i];
        if (e->side == o->side || (live && !oke_alive(e)))
            continue;
        float d = hypotf(e->x - o->x, e->y - o->y);
        if (!best || d < bd) {
            best = e;
            bd = d;
        }
    }
    return best;
}

/* The lock (+0x9f74, FUN_0883d540): the target, or NULL when there is none. */
static Oke *lock_of(Oke *o)
{
    Battle *b = o->battle;
    return o->locked && o->target >= 0 && o->target < b->count ? &b->oke[o->target] : NULL;
}

/* FUN_0883d560: the fire / attack target (+0x9f78) when set, else the lock. */
static Oke *current_target(Oke *o)
{
    Battle *b = o->battle;
    if (o->attack_target >= 0 && o->attack_target < b->count)
        return &b->oke[o->attack_target];
    return lock_of(o);
}

static Oke *target_of(Oke *o)
{
    Oke *c = current_target(o);
    if (c && oke_alive(c))
        return c;
    Oke *e = nearest_enemy(o, true);
    return e ? e : nearest_enemy(o, false);
}

#define ENEMY(o) target_of(o)

static void setup_parts(Oke *o);
static void log_damage(Oke *o, int attacker, int amount);
static bool weapon_lost(const Oke *o, int slot);
static bool reacting(const Oke *o);
static void aim_hold(Oke *o);
static int word_at(uint32_t splat, int fallback);
static bool is_launcher(int weapon);

static bool refuses_orders(const Oke *o);

/* FUN_08843b74 (FUN_088437d4) refuses new orders while a hit reaction plays, and (4)
 * while the body is off the ground, unless it hovers or flies (+0xb6b0, the body type
 * FUN_089ee008, 2 or 4): a Jump chip run again in the air doesn't leap again. */
#define REFUSE_IF_REACTING(t) \
    do { \
        if (refuses_orders(O(t))) \
            return 0x10; \
    } while (0)

/* FUN_08843b74 first asks whether the body has the script (FUN_08843798 ->
 * FUN_088596d0) and answers 3 when it doesn't: a tank has no strafing, jump or side
 * dash, a flyer no jump or attack. The chip then doesn't wait and the program goes on. */
#define REFUSE_IF_NO_SCRIPT(t, script) \
    do { \
        if (O(t)->motion.s && O(t)->motion.s->count[script] == 0) \
            return 3; \
    } while (0)

/* The map size (CBattleParam +4, FUN_0887e2f0; the scene keeps a copy at +0xd4b7c,
 * FUN_0885ecd4): used as it is, with no range check. The menus only offer 180, 360 and
 * 540 (FUN_0887e2b8 refuses anything outside 180-540), but a size already in the
 * save is taken as it stands, so an edited save's 900 puts the teams 400 apart as
 * in PPSSPP. Only an unset (0 or less) size falls back to 540. */
float battle_map_size(const Battle *b)
{
    return b->map_size > 0.0f && b->map_size < 100000.0f ? b->map_size : 540.0f;
}

static uint32_t rnd(Battle *b)
{
    b->rng = b->rng * 1103515245u + 12345u;
    return b->rng >> 8;
}

/* body_effects: no sparks due (the game's FLT_MAX) */
#define SPARK_NEVER 1e30f

/* 0 .. 1 from rnd */
static float sim_frand(Battle *b)
{
    return (float)(rnd(b) & 0xFFFFFFu) / 16777216.0f;
}

static float wrap180(float a)
{
    while (a > 180.0f)
        a -= 360.0f;
    while (a < -180.0f)
        a += 360.0f;
    return a;
}

/* The body's axes in the field (x, height, y): left, up, ahead (its matrix, +0x30). */
void oke_axes(const Oke *o, float ax[3][3])
{
    oke_body_axes(o->heading, o->motion.tilt, ax);
}

static bool tilted(const Oke *o) { return o->motion.tilt[0] != 0.0f || o->motion.tilt[1] != 0.0f; }
static float place_height(const Oke *o);

/* The turn and the pitch, in degrees, to the point (px, world height ph, py) in the
 * body's own axes (FUN_0887f530): right and up count up. */
static void body_angles(const Oke *o, float px, float ph, float py, float *turn, float *pitch)
{
    float d[3] = {px - o->x, ph - place_height(o), py - o->y};
    if (!tilted(o)) {
        *turn = wrap180(atan2f(d[0], -d[2]) / DEG - o->heading);
        *pitch = atan2f(d[1], hypotf(d[0], d[2])) / DEG;
        return;
    }
    float ax[3][3], v[3];
    oke_axes(o, ax);
    for (int i = 0; i < 3; i++)
        v[i] = d[0] * ax[i][0] + d[1] * ax[i][1] + d[2] * ax[i][2];
    *turn = wrap180(atan2f(-v[0], v[2]) / DEG);
    *pitch = atan2f(v[1], hypotf(v[0], v[2])) / DEG;
}

/* FUN_0887e610: the turn alone. */
static float bearing_to(const Oke *o, float px, float ph, float py)
{
    float turn, pitch;
    body_angles(o, px, ph, py, &turn, &pitch);
    return turn;
}

/* Bearing of the OKE e's place, relative to the body's front, in degrees. */
static float bearing(const Oke *o, const Oke *e) { return bearing_to(o, e->x, place_height(e), e->y); }

/* FUN_0883b3e8 / FUN_08841ab8: the body's front turned by `turn` degrees to the right
 * and `pitch` up, in its own axes. */
static void body_direction(const Oke *o, float turn, float pitch, float out[3])
{
    float p = pitch * DEG, a = (o->heading + turn) * DEG;
    if (!tilted(o)) {
        out[0] = sinf(a) * cosf(p);
        out[1] = sinf(p);
        out[2] = -cosf(a) * cosf(p);
        return;
    }
    float ax[3][3], t = turn * DEG;
    oke_axes(o, ax);
    for (int i = 0; i < 3; i++)
        out[i] = (ax[2][i] * cosf(t) - ax[0][i] * sinf(t)) * cosf(p) + ax[1][i] * sinf(p);
}

/* A direction in the field (x, height, y) in the body's axes (x left, y up, z ahead). */
static void to_body(const Oke *o, const float d[3], float out[3])
{
    float ax[3][3];
    oke_axes(o, ax);
    for (int i = 0; i < 3; i++)
        out[i] = d[0] * ax[i][0] + d[1] * ax[i][1] + d[2] * ax[i][2];
}

/* ---- a chip's range (PGCHIP::tagRANGE, bytes 2-5) ----
 * Bit 0 of the first byte picks the shape. Clear, a sector: byte 2 is its width in 2
 * degree units, byte 3 the far distance's step, the first byte's other bits the near
 * distance's, byte 4 its direction in 2 degree units, clockwise. Set, a rectangle in
 * the same frame: its centre dist(byte 3) to the right and dist(byte 4) ahead (both
 * signed), dist(byte 2) wide and dist(first byte's bits) deep. */
typedef struct RangeFrame {
    float x, y;                /* field point it stands on */
    float right[3], ahead[3];  /* its axes in the field (x, height, y) */
} RangeFrame;

static float place_height(const Oke *o);
static float search_range(const Oke *o);
static void fire_direction(const Oke *o, float out[3]);
static int compare(int value, int to, int how);

/* The OKE's own frame (its matrix, +0x30). */
static RangeFrame oke_frame(const Oke *o)
{
    float ax[3][3];
    oke_axes(o, ax);
    return (RangeFrame){o->x, o->y, {-ax[0][0], -ax[0][1], -ax[0][2]}, {ax[2][0], ax[2][1], ax[2][2]}};
}

/* FUN_0887e86c: is p (x, height, y) in the sector? Across the ground it must be nearer
 * than `limit` and the far distance and at least the near distance away, and less than
 * half the width off the direction, measured in the frame's own axes (FUN_0887e610; 0
 * straight above or below, FUN_0887e4b4). */
static bool in_sector(const RangeFrame *f, PgChipRange r, float limit, const float p[3])
{
    float far_d = (float)battle_range_distance(r.b[2]), near_d = (float)battle_range_distance(r.b[0] >> 1);
    float v[3] = {p[0] - f->x, p[1], p[2] - f->y};
    float d = hypotf(v[0], v[2]);
    if (!(d < limit && near_d <= d && d < far_d))
        return false;
    float a = v[0] * f->right[0] + v[1] * f->right[1] + v[2] * f->right[2];
    float b = v[0] * f->ahead[0] + v[1] * f->ahead[1] + v[2] * f->ahead[2];
    float all = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    float up = sqrtf(fmaxf(all - a * a - b * b, 0.0f));
    float off = 0.0f;
    if (sqrtf(all) - up > 1e-5f)
        off = wrap180(atan2f(a, b) / DEG - (float)(r.b[3] * 2));
    return fabsf(off) < (float)r.b[1];
}

/* FUN_0887eab8: is p in the rectangle? Nearer than `limit`, and the angles between its
 * four corners as seen from p add up to a full turn (over 6.2203536 radians). */
static bool in_rectangle(const RangeFrame *f, PgChipRange r, float limit, const float p[3])
{
    static const float k_side[4] = {-0.5f, 0.5f, 0.5f, -0.5f}, k_depth[4] = {-0.5f, -0.5f, 0.5f, 0.5f};
    if (!(hypotf(p[0] - f->x, p[2] - f->y) < limit))
        return false;
    float cx = (float)battle_range_distance((int8_t)r.b[2]), cz = (float)battle_range_distance((int8_t)r.b[3]);
    float w = (float)battle_range_distance(r.b[1]), depth = (float)battle_range_distance(r.b[0] >> 1);
    float rl = hypotf(f->right[0], f->right[2]), al = hypotf(f->ahead[0], f->ahead[2]);
    float c[4][2], sum = 0.0f;
    for (int i = 0; i < 4; i++) {
        float a = (cx + w * k_side[i]) / rl, b = (cz + depth * k_depth[i]) / al;
        c[i][0] = f->x + f->right[0] * a + f->ahead[0] * b - p[0];
        c[i][1] = f->y + f->right[2] * a + f->ahead[2] * b - p[2];
    }
    for (int i = 0; i < 4; i++) {
        const float *u = c[i], *v = c[(i + 1) & 3];
        float lu = hypotf(u[0], u[1]), lv = hypotf(v[0], v[1]);
        if (lu != 0.0f && lv != 0.0f)
            sum += acosf(SDL_clamp((u[0] * v[0] + u[1] * v[1]) / (lu * lv), -1.0f, 1.0f));
    }
    return sum >= 6.2203536f;
}

static bool in_frame_range(const RangeFrame *f, PgChipRange r, float limit, const float p[3])
{
    return (r.b[0] & 1) ? in_rectangle(f, r, limit, p) : in_sector(f, r, limit, p);
}

/* Is OKE e's place (+0x70) in the range? */
static bool oke_in_range(const RangeFrame *f, PgChipRange r, float limit, const Oke *e)
{
    return in_frame_range(f, r, limit, (const float[3]){e->x, place_height(e), e->y});
}

/* FUN_08862384: does the sector out to `reach` stay on the map, `map` wide round the
 * middle? For each side it sticks out of, the side's direction must be further off the
 * sector's than half its width plus asin(the part outside / reach), or a half turn when
 * all of the reach is outside. The asin makes that arc narrower than the true one; it
 * is the game's. gx, gy: the place from the map's middle. */
static bool sector_on_map(const RangeFrame *f, PgChipRange r, float map, float reach, float gx, float gy)
{
    const float side[4] = {gy + reach, gy - reach, gx + reach, gx - reach};
    static const float k_dir[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
    for (int i = 0; i < 4; i++) {
        float over = fabsf(side[i]) - map * 0.5f;
        if (!(over > 0.0f))
            continue;
        float arc = over < reach ? asinf(over / reach) / DEG : 180.0f;
        float a = k_dir[i][0] * f->right[0] + k_dir[i][1] * f->right[2];
        float b = k_dir[i][0] * f->ahead[0] + k_dir[i][1] * f->ahead[2];
        if (fabsf(wrap180(atan2f(a, b) / DEG - (float)(r.b[3] * 2))) < (float)r.b[1] + arc)
            return false;
    }
    return true;
}

/* Assess Battle Area (FUN_08845840 -> FUN_08860d0c / FUN_08860f18): is the area wholly
 * on the map (CBattleParam's size, +0xd4b7c)? A rectangle by its four corners. A sector
 * by its far distance. With a near distance, an OKE that stands outside the map asks
 * something else: its place is moved in by one map size and the answer is "yes" when
 * the sector out to the near distance leaves the map from there. */
static bool range_on_map(const Oke *o, PgChipRange r)
{
    RangeFrame f = oke_frame(o);
    float map = battle_map_size(o->battle), half = map * 0.5f;
    float gx = o->x - FIELD * 0.5f, gy = o->y - FIELD * 0.5f;
    if (r.b[0] & 1) {
        float cx = (float)battle_range_distance((int8_t)r.b[2]), cz = (float)battle_range_distance((int8_t)r.b[3]);
        float w = (float)battle_range_distance(r.b[1]), depth = (float)battle_range_distance(r.b[0] >> 1);
        for (int i = 0; i < 4; i++) {
            float a = cx + ((i & 1) ? w : -w) * 0.5f, b = cz + ((i & 2) ? depth : -depth) * 0.5f;
            if (fabsf(gx + f.right[0] * a + f.ahead[0] * b) > half || fabsf(gy + f.right[2] * a + f.ahead[2] * b) > half)
                return false;
        }
        return true;
    }
    float far_d = (float)battle_range_distance(r.b[2]), near_d = (float)battle_range_distance(r.b[0] >> 1);
    if (near_d == 0.0f || (fabsf(gx) < half && fabsf(gy) < half))
        return sector_on_map(&f, r, map, far_d, gx, gy);
    gx += gx < -half ? map : gx > half ? -map : 0.0f;
    gy += gy < -half ? map : gy > half ? -map : 0.0f;
    return !sector_on_map(&f, r, map, near_d, gx, gy);
}

static void start_action(Oke *o, ActKind k, float seconds)
{
    if (o->scripted)
        oke_motion_stop(&o->motion);
    o->scripted = false;
    o->act = k;
    o->act_left = seconds;
}

/* ---- CPgChipTarget ---- */

static int t_timestamp(PgChipTarget *t) { return O(t)->battle->tick; }
static int t_halt_start(PgChipTarget *t, int frames) { O(t)->halt_left = frames / 30.0f; return 0; }
static int t_halt_finished(PgChipTarget *t) { return O(t)->halt_left <= 0.0f; }
static int main_script(const Oke *o);
static bool action_category(const Oke *o, int cat);

/* FUN_0884421c, "is firing finished?": the weapon layer plays no fire script (category
 * 4). A Select and Fire therefore holds the program until its script has played out,
 * not only until the shot. (The game also asks that the sight isn't in state 1; the
 * port starts the script in the chip, so it has no such state.) */
static int t_fire_finished(PgChipTarget *t)
{
    const Oke *o = O(t);
    if (o->motion.s && o->motion.wscript >= 0)
        return !action_category(o, 4);
    return o->firing < 0 && o->fire_left <= 0.0f;
}

/* FUN_08844010, "is the action of this category finished?" (Wait, Halt Action and the
 * waiting action chips): 1 Move, 2 Rotate, 3 firing, 4 Jump, 0 anything. Never on the
 * frames right after a hard landing (+0xb6a0). A move or turn is over when its script
 * is, or when its observer has reached the amount; a turn the OKE started by itself
 * (Auto Rotate, +0xb11c) doesn't count. */
static int t_action_finished(PgChipTarget *t, int category)
{
    const Oke *o = O(t);
    if (!o->motion.s)
        return o->act == ACT_NONE && o->firing < 0;
    if (o->motion.landing || category < 0 || category > 4)
        return 0;
    switch (category) {
    case 1:
        if (!action_category(o, 1))
            return 1;
        return action_category(o, 0x15) && !o->obs_move_on;
    case 2:
        if (o->auto_turning && action_category(o, 2))
            return 1;
        if (!action_category(o, 2) && o->motion.turn_queue == -1)
            return 1;
        return action_category(o, 0x16) && !o->obs_turn_on;
    case 3:
        return t_fire_finished(t);
    case 4:
        return !action_category(o, 0x19);
    default:
        if (o->auto_turning && action_category(o, 0x18))
            return 1;
        if (main_script(o) == 0)
            return 1;
        if (action_category(o, 0x15) && !o->obs_move_on)
            return 1;
        return action_category(o, 0x16) && !o->obs_turn_on;
    }
}
/* FUN_0884cee8 categories 1 and 2: is the playing script a movement (walks, quick
 * moves) or a turn? Without scripts, the stand-in action kind. */
static bool action_in(const Oke *o, int category)
{
    if (!o->motion.s)
        return category == 1 ? o->act == ACT_MOVE : o->act == ACT_TURN;
    int sc = o->down_left > 0.0f ? 0x5b : o->motion.script; /* FUN_0883eff4 */
    if (category == 1)
        return (sc >= 1 && sc <= 4) || (sc >= 7 && sc <= 10) || (sc >= 0x18 && sc <= 0x1f);
    return sc == 5 || sc == 6 || sc == 0x20 || sc == 0x21;
}

static void halt(Oke *o)
{
    oke_motion_stop(&o->motion); /* SetScript(0) */
    o->act = ACT_NONE;
    o->scripted = false;
    o->vx = o->vy = o->turn_rate = 0.0f;
}

/* CBattleOke Halt Action (FUN_08844278): 0 stops everything, the weapons too; 1 stops
 * a movement and 2 a turn, each only if that is what's playing (so a program can
 * let go of one button without stopping what another started); 3 stops firing. */
static int do_halt_action(PgChipTarget *t, int category)
{
    Oke *o = O(t);
    switch (category) {
    case 0:
        REFUSE_IF_REACTING(t);
        halt(o);
        o->firing = -1;
        o->burst_left = 0;
        o->motion.turn_queue = -1;
        oke_motion_clear_weapon(&o->motion); /* FUN_088434a8; a readied weapon's aim
                                               * pose comes back next frame */
        break;
    case 1:
        if (action_in(o, category))
            halt(o); /* a queued turn then starts at the idle script's first pose */
        break;
    case 2:
        if (!o->auto_turning && action_in(o, category)) /* +0xb11c: Auto Rotate's own turn goes on */
            halt(o);
        o->motion.turn_queue = -1; /* case 2 also drops the queued turn (+0xb59c) */
        break;
    case 3: {
        /* a launcher's fire script is dropped from the weapon layer (FUN_08842950:
         * ability 9); another weapon's runs to its end, its shots cancelled */
        int ws = o->motion.wscript, w = o->firing >= 0 ? o->firing : o->readied;
        if (ws >= 0x2a && ws <= 0x2e && w >= 0 && w < 5 && is_launcher(o->weapon[w]))
            oke_motion_clear_weapon(&o->motion);
        o->firing = -1;
        o->burst_left = 0;
        break;
    }
    }
    return 0;
}

/* Move's direction codes as the lesson OKE uses them (preset/lecture/oke_l00_1.bin:
 * Up 2, Down 3, L 0, R 1): 0 left, 1 right, 2 forward, 3 back, then the diagonals in
 * the order of their scripts in 0x08bd2414 (assumed). */
static const float k_dir_angle[8] = {-90.0f, 90.0f, 0.0f, 180.0f, -45.0f, 45.0f, -135.0f, 135.0f};

static void set_velocity(Oke *o, int dir, float speed)
{
    float h = (o->heading + k_dir_angle[dir & 7]) * DEG;
    o->vx = sinf(h) * speed;
    o->vy = -cosf(h) * speed;
}

/* CBattleOke's Move / Rotate (FUN_08844450 / FUN_088445b0): start the motion
 * script; the observer (FUN_0883aaec, at +0xb430) watches for `amount - 0.5`. */
static const int k_move_script[8] = {4, 3, 1, 2, 8, 7, 10, 9}; /* 0x08bd2414 */

/* FUN_0884cee8 category 0x15: the walks (Move's scripts). */
static bool is_walk(int script)
{
    return (script >= 1 && script <= 4) || (script >= 7 && script <= 10);
}

/* CBattleOke::SetScript (FUN_0883ed94 -> FUN_088433cc): asking for the script that is
 * already playing, and not finished, leaves it playing; a held button that repeats
 * a Move every pass keeps walking instead of starting the step over. */
#define SCRIPT_TYPE 0x003D293Cu /* 0x08bd693c: 0 main, 1 weapon layer, 2 main + drop the weapon layer */

/* The script table's type of `script` (FUN_08859720; no script file overrides it). */
static int script_type(int script)
{
    return script >= 0 && script <= 0x60 ? word_at(SCRIPT_TYPE + 4u * (uint32_t)script, 0) : 0;
}

/* FUN_0883ed94 for a type 2 script (dash, attack, defend, body action, flinch or
 * knock-down): the weapon layer stops (FUN_088434a8), and with it a fire script that
 * hasn't pulled the trigger yet, and the queued turn is dropped (+0xb59c = -1). */
static void drop_weapon_layer(Oke *o, int script)
{
    if (script_type(script) != 2)
        return;
    oke_motion_clear_weapon(&o->motion);
    o->motion.turn_queue = -1;
    if (o->firing >= 0 && !o->armed)
        o->firing = -1;
}

/* What kind of action the body's script is, for the parts of the port that ask for
 * the action and not the script (the attack homing, the HUD, the replay log). */
static ActKind script_act(const Oke *o)
{
    int sc = oke_motion_busy(&o->motion) ? o->motion.script : 0;
    if (sc == 5 || sc == 6 || sc == 0x20 || sc == 0x21)
        return ACT_TURN;
    if (is_walk(sc) || (sc >= 0x18 && sc <= 0x1f))
        return ACT_MOVE;
    if (sc >= 0xf && sc <= 0x17)
        return ACT_JUMP;
    if (sc >= 0x22 && sc <= 0x24)
        return ACT_ATTACK;
    if (sc == 0x25 || sc == 0x26)
        return ACT_DEFEND;
    if (sc >= 0x27 && sc <= 0x29)
        return ACT_SPECIAL;
    return ACT_NONE;
}

static void sync_act(Oke *o)
{
    o->act = script_act(o);
    o->scripted = o->act != ACT_NONE;
}

static void script_sound(Oke *o, int script);

static void set_script(Oke *o, int script)
{
    if (o->motion.script == script && oke_motion_busy(&o->motion))
        return;
    drop_weapon_layer(o, script);
    if (o->motion.script >= 0x27 && o->motion.script <= 0x29) { /* FUN_08849334: leaving a */
        o->firing = -1;                                         /* special move cancels its shots */
        o->burst_left = 0;
    }
    o->motion.script = -1; /* a finished one starts over */
    oke_motion_start(&o->motion, script);
    script_sound(o, script);
    sync_act(o);
}

static float place_height(const Oke *o);

/* CBattleOkeObserver (+0xb430) holds two watches that run side by side, each with its
 * own flag: a Move's (+0, FUN_088434d8 -> FUN_0883aaec) and a Rotate's (+4,
 * FUN_08843514 -> FUN_0883ab9c). Move with amount 0 leaves the move watch as it is;
 * Rotate with 0 turns the turn watch off (FUN_0883ad98): one pass of the script. */
static void observe_move(Oke *o, int amount)
{
    if (amount == 0)
        return;
    o->obs_move_on = true;
    o->obs_amount = (float)amount - 0.5f;
    o->obs_x = o->x;
    o->obs_y = o->y;
    o->obs_h = place_height(o);
    o->obs_moved = 0.0f;
}

/* `amount` in whole degrees; the game keeps it negative to the right, the port
 * positive (its headings grow to the right). */
static void observe_turn(Oke *o, bool right, int amount)
{
    o->obs_turn_on = amount != 0;
    if (amount == 0)
        return;
    o->obs_turn_amount = (float)amount - 0.5f;
    if (!right)
        o->obs_turn_amount = -o->obs_turn_amount;
    o->obs_turned = 0.0f;
    o->obs_last_heading = o->heading;
}

/* FUN_08840494 -> FUN_0883ac64, each frame just before the chips (so not while
 * stunned): a watch ends when its kind of script no longer plays (category 0x15 the
 * walks; 0x16 a turn, playing or queued), or when the amount is reached. A Move's
 * (FUN_0883a768) adds the straight 3D step from the place it saw last, height
 * included, so the walk's sway and bob count and a walker stops short of the amount
 * in a straight line (PPSSPP, Windows 2026-12-20: Move 150 forward ends after 6.40 s
 * for Ferdiad, 4.67 s for body 1); it is also done after a step of over 500
 * (FUN_089fd7d0). A turn's (FUN_0883a878) adds the signed angle, and goes on
 * through a walk or a jump while the turn is queued; 360 degrees either way end it
 * too (FUN_089fd7e0). Then Halt Action 1 or 2 stops that part, and a finished turn
 * also ends both turning pushes (+0xb670 / +0xb674). */
static void observer_frame(Oke *o)
{
    if (o->obs_move_on && !action_category(o, 0x15))
        o->obs_move_on = false;
    if (o->obs_turn_on && !action_category(o, 0x16))
        o->obs_turn_on = false;
    bool moved = false, turned = false;
    if (o->obs_move_on) {
        float ph = place_height(o);
        float dx = o->x - o->obs_x, dy = o->y - o->obs_y, dh = ph - o->obs_h;
        float leg = sqrtf(dx * dx + dy * dy + dh * dh);
        o->obs_moved += leg;
        o->obs_x = o->x;
        o->obs_y = o->y;
        o->obs_h = ph;
        moved = o->obs_moved >= o->obs_amount || leg > 500.0f;
    }
    if (o->obs_turn_on) {
        o->obs_turned += wrap180(o->heading - o->obs_last_heading);
        o->obs_last_heading = o->heading;
        turned = o->obs_turn_amount >= 0.0f ? o->obs_turned >= o->obs_turn_amount : o->obs_turned <= o->obs_turn_amount;
        if (fabsf(o->obs_turned) >= 360.0f)
            turned = true;
    }
    if (moved) {
        o->obs_move_on = false;
        do_halt_action(&o->base, 1);
    }
    if (turned) {
        o->obs_turn_on = false;
        do_halt_action(&o->base, 2);
        o->motion.spin_t[0] = o->motion.spin_t[1] = 0.0f;
    }
}

static int do_move(PgChipTarget *t, int dir, int amount)
{
    REFUSE_IF_NO_SCRIPT(t, k_move_script[dir & 7]);
    REFUSE_IF_REACTING(t);
    Oke *o = O(t);
    if (o->motion.s) {
        /* FUN_08844450: a turn that is playing (FUN_0884cee8 category 0x18: script 5
         * or 6) is kept at +0xb59c and goes on during the walk. */
        if (o->motion.script == 5 || o->motion.script == 6)
            o->motion.turn_queue = o->motion.script;
        set_script(o, k_move_script[dir & 7]);
        observe_move(o, amount);
        return 0;
    }
    float dist = amount > 0 ? (float)amount : 40.0f;
    set_velocity(o, dir, MOVE_SPEED);
    start_action(o, ACT_MOVE, dist / MOVE_SPEED);
    return 0;
}

static int do_rotate(PgChipTarget *t, int dir, int amount)
{
    REFUSE_IF_REACTING(t);
    Oke *o = O(t);
    if (o->motion.s) {
        int script = dir ? 5 : 6; /* 1 turns right (the lesson OKE's Right button) */
        /* FUN_088445b0: while a walk plays (FUN_0884cee8 category 0x15: scripts 1-4,
         * 7-10) the turn doesn't replace it. It waits at +0xb59c, and each of the
         * walk's poses turns the body (FUN_08848844, in oke_script.c). */
        o->auto_turning = false; /* +0xb11c */
        if (is_walk(o->motion.script))
            o->motion.turn_queue = script;
        else
            set_script(o, script);
        observe_turn(o, dir != 0, amount); /* FUN_0884467c: also for a queued turn */
        return 0;
    }
    float deg = amount > 0 ? (float)amount : 45.0f;
    o->turn_rate = dir ? TURN_SPEED : -TURN_SPEED; /* 0 left (script 6), 1 right (script 5) */
    start_action(o, ACT_TURN, deg / TURN_SPEED);
    return 0;
}

/* FUN_08844808 (CBattleOke Jump): the direction (0-7, 8 = on the spot) picks a jump
 * script from 0x08bd24c0. The script itself does the leap: its 0x20e pushes the body
 * up (oke_script.c lift), gravity brings it down, and its 0x208 0 holds the last pose
 * until the feet are back on the ground. A turn that is playing (category 0x18) is
 * kept at +0xb59c and goes on in the air. One pass of the script, no observer: the
 * Jump chip waits on category 0x19 (FUN_08844010 case 4), the script playing. */
static const int k_jump_script[9] = {19, 18, 16, 17, 21, 20, 23, 22, 15}; /* 0x08bd24c0 */

static int do_jump(PgChipTarget *t, int dir)
{
    Oke *o = O(t);
    int script = k_jump_script[dir >= 0 && dir <= 8 ? dir : 8];
    REFUSE_IF_NO_SCRIPT(t, script);
    REFUSE_IF_REACTING(t);
    if (o->motion.s) {
        if (o->motion.script == 5 || o->motion.script == 6) {
            if (!o->auto_turning) /* +0xb11c: Auto Rotate's own turn isn't kept */
                o->motion.turn_queue = o->motion.script;
            o->auto_turning = false;
        } else if (o->auto_rot) { /* not turning: Auto Rotate's running mode drops the queued turn */
            o->motion.turn_queue = -1;
        }
        set_script(o, script);
        return 0;
    }
    /* Port stand-in for a body without its motion file: a short hop along the ground. */
    if (dir >= 8)
        o->vx = o->vy = 0.0f;
    else
        set_velocity(o, dir, MOVE_SPEED * 1.5f);
    start_action(o, ACT_JUMP, 0.6f);
    return 0;
}

/* FUN_08844940 / FUN_08844a00 / FUN_08844d1c / FUN_08844db4: one pass of a script, no
 * observer. False only when the body's motion file is missing. */
static const int k_quick_script[8] = {31, 30, 28, 29, 25, 24, 27, 26}; /* 0x08bd2568 */

static bool start_quick(Oke *o, int script)
{
    if (!o->motion.s)
        return false;
    set_script(o, script);
    return true;
}

static int do_quick_move(PgChipTarget *t, int dir)
{
    REFUSE_IF_NO_SCRIPT(t, k_quick_script[dir & 7]);
    REFUSE_IF_REACTING(t);
    if (start_quick(O(t), k_quick_script[dir & 7]))
        return 0;
    set_velocity(O(t), dir, QUICK_SPEED);
    start_action(O(t), ACT_MOVE, 0.35f);
    return 0;
}

static int do_quick_rotate(PgChipTarget *t, int dir)
{
    REFUSE_IF_NO_SCRIPT(t, dir ? 0x20 : 0x21);
    REFUSE_IF_REACTING(t);
    if (start_quick(O(t), dir ? 0x20 : 0x21))
        return 0;
    O(t)->turn_rate = dir ? -TURN_SPEED * 2.0f : TURN_SPEED * 2.0f;
    start_action(O(t), ACT_TURN, 0.25f);
    return 0;
}

static float float_at(uint32_t splat, float fallback);

#define BODY_TABLE 0x00410D84u      /* 0x08c14d84, 0x68 a body */
#define BODY_SOUNDS 0x0047FF28u     /* 0x08c83f28, 0x20 a body: see BODY_STEP and on */
#define SE_MELEE_HIT 0x56           /* CBattleScene::Collision, a segment's hit */
#define SE_PART_BURST 0x2E          /* FUN_08842fa4 */

static int body_of(const Oke *o)
{
    int32_t body;
    memcpy(&body, o->rec.hardware + 0x240, sizeof body);
    return body >= 0 && body < 64 ? body : 0;
}

#define LANDING_DUST 0x003CDC00u /* 0x08bd1c00: effect by body, 0x26-0x28 (ef_dst00-02) */

/* Bone 0's height in the body's current pose (FUN_0883d5c0 + 0x34). */
static float root_height(const Oke *o)
{
    float p[3];
    if (!o->motion.skel_ok || !oke_skel_bone(o->motion.s, &o->motion.cur, 0, p))
        return 0.0f;
    return p[1];
}

/* CBattleOke::Attack (FUN_08844a88): kind 0 plays script 0x24, 1 0x23, 2 0x22. First,
 * whatever the kind, FUN_088424c0 with a CRange of 50 units and 90 degrees either
 * side picks the enemy: the lock (+0x9f74) while it is inside, else the nearest
 * enemy inside. Kind 3 then plays 0x24 when that one is closer than the body's reach
 * (body table +0x60, FUN_089eda60) and less than 90 degrees off, or 0x23 when it
 * stands higher (bone 0); otherwise 0x22, the lunge. Once the swing starts the pick
 * (or none) becomes the attack target (+0x9f78); the lock is left alone. The swing's
 * ATTACK segments do the damage (melee_frame). */
static int do_attack(PgChipTarget *t, int kind)
{
    Oke *o = O(t), *e = ENEMY(o);
    if (o->motion.s) {
        int script = kind == 0 ? 0x24 : kind == 1 ? 0x23 : 0x22;
        Oke *pick = NULL, *lk = lock_of(o);
        Battle *b = o->battle;
        float best = 0.0f;
        if (lk && oke_alive(lk) && hypotf(lk->x - o->x, lk->y - o->y) <= 50.0f &&
            fabsf(bearing(o, lk)) <= 90.0f) {
            pick = lk;
            best = hypotf(lk->x - o->x, lk->y - o->y);
        }
        for (int i = 0; i < b->count && !(pick && pick == lk); i++) {
            Oke *c = &b->oke[i];
            float d = hypotf(c->x - o->x, c->y - o->y);
            if (c->side == o->side || !oke_alive(c) || d > 50.0f || fabsf(bearing(o, c)) > 90.0f)
                continue;
            if (!pick || d < best) {
                pick = c;
                best = d;
            }
        }
        if (kind >= 3) {
            float reach = float_at(BODY_TABLE + (uint32_t)body_of(o) * 0x68 + 0x60, 25.0f);
            if (pick) {
                float dh = root_height(o) - root_height(pick);
                if (sqrtf(best * best + dh * dh) < reach && fabsf(bearing(o, pick)) < 90.0f)
                    script = root_height(o) < root_height(pick) ? 0x23 : 0x24;
            }
        }
        REFUSE_IF_NO_SCRIPT(t, script);
        REFUSE_IF_REACTING(t);
        set_script(o, script);
        o->attack_target = pick ? pick->index : -1; /* +0x9f78 */
        o->home_t = 0.0f;
        return 0;
    }
    REFUSE_IF_REACTING(t);
    o->vx = o->vy = o->turn_rate = 0.0f;
    start_action(o, ACT_ATTACK, 0.5f);
    if (hypotf(e->x - o->x, e->y - o->y) <= MELEE_RANGE && fabsf(bearing(o, e)) < 60.0f &&
        e->defend_left <= 0.0f) {
        log_damage(e, o->index, e->hp_max * MELEE_DAMAGE / 100);
        e->hp -= e->hp_max * MELEE_DAMAGE / 100;
        o->hits++;
    }
    return 0;
}

/* FUN_08844d1c: b2 0 plays script 0x25 (guard), else 0x26 (crouch). b3 goes to the loop
 * counter (+0x20) after SetScript: the script repeats its 1-frame guard pose that many
 * times (command 0x209 with modifier 4 and count 0), so it is the guard's length in
 * 30ths of a second on top of the first pass. */
static int do_defense(PgChipTarget *t, int kind, int b3)
{
    int script = kind ? 0x26 : 0x25;
    REFUSE_IF_NO_SCRIPT(t, script);
    REFUSE_IF_REACTING(t);
    if (start_quick(O(t), script)) {
        O(t)->motion.loop_count = b3 & 0xff;
        return 0;
    }
    O(t)->defend_left = (b3 > 0 ? b3 : 15) / 30.0f;
    O(t)->vx = O(t)->vy = O(t)->turn_rate = 0.0f;
    start_action(O(t), ACT_DEFEND, O(t)->defend_left);
    return 0;
}

/* FUN_08844db4: the body's own special move, script 0x27 + b2 (0-2). */
static int do_special_move(PgChipTarget *t, int kind)
{
    int script = 0x27 + (kind >= 0 && kind <= 2 ? kind : 0);
    REFUSE_IF_NO_SCRIPT(t, script);
    REFUSE_IF_REACTING(t);
    if (!start_quick(O(t), script))
        start_action(O(t), ACT_SPECIAL, 0.5f);
    return 0;
}

/* CBattleOkeEquipment::GetBulletSpeed (FUN_08856528): the weapon table at
 * 0x08bd5574 ({type, ability, bullet, dispenser, category}, 20 bytes per weapon)
 * names a bullet (speed at +0x0c of the 0x34-byte entries at 0x08c69c74; 77 = none)
 * and a dispenser (missile launchers, speed at +0x0c of 0x08bcb8fc; 10 = none). */
static float weapon_speed(int id)
{
    if (id <= 0 || id >= 60)
        return 100.0f;
    uint32_t bullet = gamedata_word(0x003D157Cu + (uint32_t)id * 20, 77);
    uint32_t disp = gamedata_word(0x003D1580u + (uint32_t)id * 20, 10);
    uint32_t bits = 0x42c80000u; /* 100.0 */
    if (bullet != 77 && bullet < 78)
        bits = gamedata_word(0x00465C80u + bullet * 0x34, bits);
    if (disp != 10 && disp < 32)
        bits = gamedata_word(0x003C7908u + disp * 0x34, bits);
    float v;
    memcpy(&v, &bits, sizeof v);
    return v > 1.0f && v < 10000.0f ? v : 100.0f;
}

float battle_weapon_speed(int weapon) { return weapon_speed(weapon); }

/* FUN_08840be4, from CBattleOke's 30 Hz update (FUN_0884fa9c) while it's alive and
 * not reeling: during an attack (action category 5) the body turns towards the enemy
 * Attack picked (+0x9f78) by the angle to it, but at most the body table's +0x58
 * degrees (Agrios 10) a frame for the first 0.1 s (+0xb110) and +0x5c (3) after. */
static void home_tick(Oke *o)
{
    Oke *e = o->attack_target >= 0 && o->attack_target < o->battle->count ? &o->battle->oke[o->attack_target] : NULL;
    bool attacking = o->act == ACT_ATTACK && o->scripted && o->motion.script >= 0x22 && o->motion.script <= 0x24;
    if (!attacking || !e || !oke_alive(e) || o->hp <= 0 || reacting(o)) {
        o->home_t = 0.0f;
        return;
    }
    uint32_t row = BODY_TABLE + (uint32_t)body_of(o) * 0x68;
    float most = float_at(row + (o->home_t >= 0.1f ? 0x5C : 0x58), o->home_t >= 0.1f ? 3.0f : 10.0f);
    float a = bearing(o, e);
    o->heading += a > most ? most : a < -most ? -most : a;
    o->home_t += 1.0f / 30.0f;
}

/* The turn scripts 5 / 6 are playing (FUN_0884cee8 category 0x18). */
static bool turn_playing(const Oke *o)
{
    return o->motion.s && (o->motion.script == 5 || o->motion.script == 6);
}

/* FUN_088447a4 for Auto Rotate (called only standing or while its own turn plays):
 * FUN_088446fc starts the turn script towards the side of `deg` (port sense: above
 * 0 right, script 5) unless FUN_08843b74 refuses (refuses_orders), and then
 * FUN_08843514 points the observer (+0xb430) at |deg| - 0.5. */
static void auto_turn_order(Oke *o, int deg)
{
    if (refuses_orders(o))
        return;
    o->auto_turning = true; /* +0xb11c */
    set_script(o, deg > 0 ? 5 : 6);
    observe_turn(o, deg > 0, deg > 0 ? deg : -deg);
}

/* FUN_088418f8: the weapon the sight holds (+0x14 - 0x2f, FUN_0883c448; slot 0 when it
 * holds none) still has rounds to fire: its slot record has ammunition (+0x44) and
 * rounds asked for (+0x48) or loaded (+0x4c) (FUN_0883a4d8). The port keeps one firing
 * slot (o->firing) with its rounds in burst_left, so that slot must be the one. */
static bool fire_rounds_left(const Oke *o)
{
    int s = o->readied >= 0 && o->readied < 5 ? o->readied : 0;
    return o->firing == s && o->burst_left > 0 && o->ammo[s] > 0;
}

/* FUN_08841980's weapon part: the weapon layer plays a fire script 0x2a-0x2e
 * (FUN_0884cee8 category 4) and the sight's weapon is a launcher (ability 9,
 * FUN_08842950). */
static bool volley_playing(const Oke *o)
{
    int ws = o->motion.wscript, s = o->readied >= 0 && o->readied < 5 ? o->readied : 0;
    return ws >= 0x2a && ws <= 0x2e && is_launcher(o->weapon[s]);
}

/* FUN_08841980: may the body turn for the weapon? Always for a body without a turret
 * (+0x96fc, the body file's TURRET line; 0 when it has none). With a turret only while
 * a launcher's fire script plays (volley_playing) and the sight isn't held (+0x18,
 * Move Reticle's 2 s). */
static bool body_turns_to_fire(const Oke *o)
{
    if (!o->motion.s || o->motion.s->turret <= 0)
        return true;
    return volley_playing(o) && o->sight_hold <= 0.0f;
}

/* CBattleOke's turn to its target (FUN_088503e4), each 30 Hz frame with energy and not
 * stunned, before the attack homing; only with a target (FUN_0883d560).
 *   - Auto Rotate's running mode (+0xb118): the target outside the cone (FUN_088206b4 ->
 *     FUN_0887e86c: in play, under 4096 across the ground and less than half the width
 *     off the body's facing turned by the cone's direction) asks for a turn at 20
 *     (+0xb12c) towards it.
 *   - Firing (FUN_088418f8) when the body may turn for it (FUN_08841980) asks for a
 *     turn too, whatever Auto Rotate says: at body table +0x38 x 0.2 (FUN_089ed880),
 *     with the cone's direction 0, and always as a turning push.
 *   - Firing Direction (fire control state 3, mode 3, FUN_0883c488) cancels the turn
 *     unless FUN_08841980 allows it, and the angle is then measured to its direction
 *     (+0x40, FUN_0883c3f8) instead of the target.
 * The angle a scales the speed by min(1, |2a| / pi). The turn is a one-frame turning
 * push (vtable +0x1fc right / +0x1f4 left, 1/30 s) when firing or during a move
 * (category 1: scripts 1-4, 7-10, 0x18-0x1f) with no turn queued or playing (category
 * 0x16); standing (script 0, nothing queued) the turn script starts with the observer
 * on |a| whole degrees (FUN_088447a4), and a turn it started (+0xb11c) is renewed the
 * same way each frame. With no turn asked for and the mode on, a turn it started
 * stops (SetScript 0); with the mode off it stops too.
 * The angle is to the target's aim point (+0xaf60), which FUN_0884fa9c refreshes just
 * before (FUN_08841a30 -> FUN_0881efcc -> FUN_0883e2c4, no lead: its shooter argument
 * is 0): the centre of the target's BODYBONE boxes, or of the sight location's mount
 * (+0x9f80, only while no fire target +0x9f78 is set, FUN_0883d598). Before
 * 2026-12-20 the port measured to the target's place (PPSSPP, body 27 firing 56 away:
 * every push 0.0146 rad/s^2 above the port's, as if the target stood 0.09 deg further
 * round). Auto Rotate's cone test still uses the target's place (FUN_088206b4 passes
 * its +0x70 to FUN_0887e86c). */
static bool aim_target_point(const Battle *b, int target, int part, float out[3]);
static void fire_direction(const Oke *o, float out[3]);

/* The turn to Firing Direction's direction from the body's front (FUN_0887e66c). */
static float fire_dir_turn(const Oke *o)
{
    if (!tilted(o))
        return o->aim_angle - o->heading;
    float d[3], v[3];
    fire_direction(o, d);
    to_body(o, d, v);
    return atan2f(-v[0], v[2]) / DEG;
}

static void auto_rotate_tick(Oke *o)
{
    Oke *e = current_target(o);
    if (e) {
        bool turn = false, firing = false;
        float tp[3], px = e->x, py = e->y, ph = place_height(e);
        if (aim_target_point(o->battle, e->index, o->attack_target < 0 ? o->sight_part : -1, tp)) {
            px = tp[0];
            ph = tp[1];
            py = tp[2];
        }
        float dir = 0.0f, speed = 0.0f;
        if (o->auto_rot) {
            dir = o->auto_dir;
            speed = 20.0f;
            float a = wrap180(bearing(o, e) - dir);
            /* FUN_088206b4 counts the target only while it is in play (FUN_0883e1ac) */
            turn = !(!e->wrecked && hypotf(e->x - o->x, e->y - o->y) < 4096.0f && fabsf(a) < o->auto_half);
        }
        if (fire_rounds_left(o) && body_turns_to_fire(o)) {
            uint32_t row = BODY_TABLE + (uint32_t)body_of(o) * 0x68;
            turn = firing = true;
            dir = 0.0f;
            speed = (float)word_at(row + 0x38, 160) * 0.2f;
        }
        bool fire_dir = o->aiming && o->aim_mode == 3;
        if (fire_dir && !body_turns_to_fire(o))
            turn = false;
        if (turn) {
            float a = fire_dir ? wrap180(fire_dir_turn(o) - dir) : wrap180(bearing_to(o, px, ph, py) - dir);
            float k = fabsf(a) / 90.0f; /* |2a| / pi with a in degrees */
            speed *= k > 1.0f ? 1.0f : k;
            int ms = o->motion.script;
            bool moving = o->motion.s && ((ms >= 1 && ms <= 4) || (ms >= 7 && ms <= 10) || (ms >= 0x18 && ms <= 0x1f));
            if (firing || (moving && o->motion.turn_queue == -1)) {
                /* straight behind counts as left: the game's angle is pi there, and over 0
                 * is left (PPSSPP, a flyer that flew over its target, 3 of 3 runs) */
                oke_motion_walk_turn(&o->motion, a > 0.0f && a < 180.0f, speed, 1.0f / 30.0f);
                return;
            }
            int deg = (int)a;
            /* standing: the idle script 0 (the port's -1 before any script has played) */
            if ((o->motion.s && ms <= 0 && o->motion.turn_queue == -1) || (o->auto_turning && turn_playing(o))) {
                if (deg != 0)
                    auto_turn_order(o, deg);
            }
        } else if (o->auto_rot && o->auto_turning && turn_playing(o)) {
            oke_motion_stop(&o->motion);
            o->scripted = false;
            o->act = ACT_NONE;
            o->auto_turning = false;
        }
    }
    if (!o->auto_rot && o->auto_turning && turn_playing(o)) {
        oke_motion_stop(&o->motion);
        o->scripted = false;
        o->act = ACT_NONE;
        o->auto_turning = false;
    }
    if (o->auto_turning && !turn_playing(o))
        o->auto_turning = false;
}

static int word_at(uint32_t splat, int fallback)
{
    return (int)gamedata_word(splat, (uint32_t)fallback);
}

static float float_at(uint32_t splat, float fallback)
{
    uint32_t bits;
    memcpy(&bits, &fallback, sizeof bits);
    bits = gamedata_word(splat, bits);
    float v;
    memcpy(&v, &bits, sizeof v);
    return v;
}

/* The bullet and dispenser tables, as CBattleOkeEquipment reads them:
 *   bullets     0x08bcb1a4, 0x14 each: attack, hit heat, flags, ?, kind
 *   sub-bullets 0x08c69410, 0x1c each: child bullet, child count (a cluster
 *               reports its child's numbers: FUN_08810584 / FUN_08810500)
 *   dispensers  0x08bcb8dc, 0x34 each: +0x0c child bullet, +0x10/+0x14 counts
 *               (both non-zero: the child's numbers), +0x24 attack, +0x28 heat
 *               (FUN_08815f90 / FUN_08815f30)
 * A flying bullet hits with its own row (FUN_08813fa4), whatever it would split into:
 * bullet_own. */
#define NO_BULLET 77
#define NO_DISPENSER 10

static int bullet_own(int bullet, int field)
{
    if (bullet < 0 || bullet >= NO_BULLET)
        return 0;
    return word_at(0x003C71A4u + (uint32_t)bullet * 0x14 + (uint32_t)field * 4, field ? 0 : 50);
}

/* The numbers the menus and chips show for a bullet: its child's, when it has some. */
static int bullet_stat(int bullet, int field)
{
    if (word_at(0x00465414u + (uint32_t)bullet * 0x1c, 0) != 0)
        bullet = word_at(0x00465410u + (uint32_t)bullet * 0x1c, bullet);
    return bullet_own(bullet, field);
}

static int dispenser_stat(int disp, int field)
{
    uint32_t e = 0x003C78DCu + (uint32_t)disp * 0x34;
    if (word_at(e + 0x10, 0) * word_at(e + 0x14, 0) != 0)
        return bullet_stat(word_at(e + 0x0c, NO_BULLET), field);
    return field < 2 ? word_at(e + 0x24 + (uint32_t)field * 4, field ? 0 : 100) : 0x20;
}

/* GetWeaponAttack (FUN_08856480) and friends: field 0 attack, 1 hit heat, 2 flags. */
static int weapon_stat(int id, int field)
{
    int bullet = word_at(0x003D157Cu + (uint32_t)id * 20, NO_BULLET);
    int disp = word_at(0x003D1580u + (uint32_t)id * 20, NO_DISPENSER);
    int v = field == 0 ? 7 : 0;
    if (bullet != NO_BULLET && bullet >= 0 && bullet < NO_BULLET)
        v = bullet_stat(bullet, field);
    if (disp != NO_DISPENSER && disp >= 0 && disp < 32)
        v = dispenser_stat(disp, field);
    return v;
}

/* FUN_0883d960: heat rises, up to 120% of the limit. */
static void add_heat(Oke *o, int amount)
{
    o->heat += amount;
    if (o->heat > o->heat_max * 120 / 100)
        o->heat = o->heat_max * 120 / 100;
}

static bool option_running(const Oke *o, int type);
static void deflect_shots(Battle *b, int who, float x, float z, float y, float radius, float dt);
static void add_break(Battle *b, const Oke *o, int bone, float dx, float dh, float dy);

/* CBattleOke +0x9f8c, the search range: the battle's visibility (500 unless a
 * Jamming Fog is out, FUN_08820a14), doubled each frame for each running Radar
 * (option 7). */
static float search_range(const Oke *o)
{
    float r = o->battle && o->battle->visibility > 0.0f ? o->battle->visibility : 500.0f;
    for (int i = 0; i < o->option_slots; i++)
        if (o->option_id[i] == 7 && o->option_left[i] > 0.0f)
            r *= 2.0f;
    return r;
}

/* FUN_0883d7f4's record in the scene's damage history (FUN_089ecf80; the OKE's
 * +0xb738 is 1 all through a battle). */
static void log_damage(Oke *o, int attacker, int amount)
{
    Battle *b = o->battle;
    if (b && b->n_dmg_log < MAX_DAMAGE_LOG)
        b->dmg_log[b->n_dmg_log++] = (BattleDamage){o->index, attacker, amount};
}

/* FUN_0883d7f4: HP lost without a hit (overheating; the self-destruct). Below 0 the
 * rest counts as overkill until the wreck's timer starts. */
static void lose_hp(Oke *o, int amount)
{
    log_damage(o, -1, amount);
    o->hp -= amount;
    if (o->hp < 0) {
        if (o->wreck_left < 0.0f && !o->wrecked)
            o->overkill -= o->hp;
        o->hp = 0;
    }
}

/* A mine's volley (FUN_08811940 from CBattleDispenser::Update): `count` of the
 * child bullet from (x, y) at the target. */
/* ---- sounds (the sim reports them; battle.c places them for the listener) ---- */

/* The ground's height at field point x, y (Battle.ground; flat 0 without one). */
static float ground_at(const Battle *b, float x, float y)
{
    return b->ground ? b->ground(b->ground_user, x, y) : 0.0f;
}

/* The field's land without what lies round it: its triangles are what bullets meet. */
static float land_at(const Battle *b, float x, float y)
{
    return b->land ? b->land(b->ground_user, x, y) : ground_at(b, x, y);
}

static float motion_ground(const void *ctx, float x, float y)
{
    return ground_at((const Battle *)ctx, x, y);
}

static void motion_normal(const void *ctx, float x, float y, float n[3])
{
    const Battle *b = ctx;
    n[0] = n[2] = 0.0f;
    n[1] = 1.0f;
    if (b->ground_normal)
        b->ground_normal(b->ground_user, x, y, n);
}

static void emit(Battle *b, int se, float x, float y)
{
    if (b->sound && se >= 0)
        b->sound(b->sound_user, se, -1, x, y);
}

/* The body sound table (0x08c83f28, 0x20 a body): the SE table row of each sound a
 * body makes, -1 none. They play at the OKE's place and move with it. */
enum {
    BODY_STEP = 0,    /* a foot comes down (FUN_089f2518); > 0 only for bodies that walk */
    BODY_START = 1,   /* a dash, jump, attack or defend script starts (FUN_089f224c) */
    BODY_BUMP = 2,    /* touched by a wall, an OKE, scenery (FUN_089f2444) */
    BODY_SWING = 3,   /* an attack segment is armed (FUN_089f25ec) */
    BODY_OPTION = 4,  /* Activate Option (FUN_089f26c0) */
    BODY_WRECK = 5,   /* the final blast (FUN_089f2794) */
    BODY_LANDING = 6, /* touches down (FUN_089f2868) */
    BODY_ENGINE = 7,  /* the engine, looping (FUN_089f293c) */
};

static int body_sound(const Oke *o, int which)
{
    return word_at(BODY_SOUNDS + (uint32_t)body_of(o) * 0x20 + 4u * (uint32_t)which, -1);
}

static void emit_body(Oke *o, int which)
{
    Battle *b = o->battle;
    int se = body_sound(o, which);
    if (b->sound && se >= 0)
        b->sound(b->sound_user, se, o->index, o->x, o->y);
}

/* FUN_089f224c, when a main script starts (FUN_0884321c / FUN_088433cc): the attacks
 * and defends 0x22-0x26 on every body; the jumps and dashes 0xf-0x21 only on a body
 * with a footstep sound (the others' engines rise instead, FUN_089f2a34). */
static void script_sound(Oke *o, int script)
{
    if (!o->motion.s || script < 0xf || script > 0x26 || o->motion.s->count[script] <= 0)
        return;
    if (script >= 0x22 || body_sound(o, BODY_STEP) > 0)
        emit_body(o, BODY_START);
}

int oke_engine_sound(const Oke *o, float *bend)
{
    int sc = o->motion.script;
    if (bend)
        *bend = o->hum_push && sc >= 0xf && sc <= 0x21 && body_sound(o, BODY_STEP) < 1 ? 0.25f : 0.0f;
    return o->hum == 1 ? body_sound(o, BODY_ENGINE) : -1;
}

/* Once a frame: the engine starts while there is energy (FUN_0884fa9c) and stops when
 * the energy is out or the OKE has blown up (FUN_08851d30). */
static void engine_frame(Oke *o)
{
    if (o->hum == 0 && !o->wrecked && o->energy > 0.0f && body_sound(o, BODY_ENGINE) >= 0)
        o->hum = 1;
    else if (o->hum == 1 && (o->wrecked || o->energy <= 0.0f))
        o->hum = 2;
}

/* An effect (CEffectMgr::Play) for the renderer; `dir` (field x, height, y), or
 * NULL, is where the effect's +z points. */
static void add_fx_dir(Battle *b, int effect, float x, float h, float y, const float dir[3])
{
    if (effect < 0)
        return;
    BattleFx *f = &b->fx[b->fx_next++ % MAX_FX];
    *f = (BattleFx){true, effect, x, h, y, {0.0f, 0.0f, 0.0f}, 0.0f, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0};
    if (dir)
        memcpy(f->dir, dir, sizeof f->dir);
}

/* An effect at the field point `w` of OKE o (to_field: its height is over the ground
 * under the OKE). An effect's height is over the ground under the effect itself, so on a
 * slope the difference goes in: the game places it in the world. PPSSPP (Windows,
 * 2026-12-30): a wall's effect on a slope sat 0.3-0.5 too low without this. */
static void add_fx_on(Battle *b, const Oke *o, int effect, const float w[3], const float dir[3])
{
    add_fx_dir(b, effect, w[0], w[1] + ground_at(b, o->x, o->y) - ground_at(b, w[0], w[2]), w[2], dir);
}

/* Touching down after a leap (FUN_0884df08 sets +0xb198 after more than 0.1 s in
 * the air; FUN_08851d30 acts on it the same frame): the body's landing sound
 * (FUN_089f2868: BODY_LANDING) and its dust (0x08bd1c00 by body: 0x26 ef_dst00, 0x27 ef_dst01 or
 * 0x28 ef_dst02; 0x25 = no card -> 0x27), played at the OKE's matrix with its
 * height put on the ground under it (FUN_08840018) and moved with the OKE every
 * frame while it plays (FUN_08b10514). A new landing's dust takes over the handle;
 * the old one stays where it is. */
static void landing(Oke *o)
{
    Battle *b = o->battle;
    o->motion.landed = false;
    int body = body_of(o);
    emit_body(o, BODY_LANDING);
    if (o->dust_fx > 0 && b->fx[o->dust_fx - 1].follow == o->index + 1)
        b->fx[o->dust_fx - 1].follow = 0;
    o->dust_fx = 0;
    int effect = word_at(LANDING_DUST + 4u * (uint32_t)(body <= 0x25 ? body : 0x25), -1);
    if (effect < 0)
        return;
    int slot = b->fx_next % MAX_FX;
    add_fx_dir(b, effect, o->x, o->motion.h, o->y, NULL); /* at the OKE's place, a flyer's too */
    b->fx[slot].follow = o->index + 1;
    o->dust_fx = slot + 1;
}

/* FUN_0884cc40's muzzle flash by weapon id: weapons 1-3 effect 0 (ef_mzl00), 4-6
 * 3-5 (ef_bmr00-02), 17-18 2 (ef_mzl02), 19-20 6 (ef_snc00), the rest of 1-20 1
 * (ef_mzl01); 21 and up none. */
static int muzzle_fx(int weapon)
{
    int n = weapon - 1;
    if (n < 0 || n >= 20)
        return -1;
    return n <= 2 ? 0 : n <= 5 ? n : n == 16 || n == 17 ? 2 : n >= 18 ? 6 : 1;
}

/* FUN_0881062c: a bullet that hits an OKE plays its row of 0x08bca59c's +0x0c
 * (0x28 each), with the bullet's matrix. */
static int impact_fx(int bullet)
{
    return bullet >= 0 && bullet < NO_BULLET ? word_at(0x003C65A8u + (uint32_t)bullet * 0x28, -1) : -1;
}

/* FUN_0884cc40 (from the trigger, FUN_08851d30, with the weapon id): a gun's report
 * by weapon - 1, in groups; it also starts the muzzle flash. 20-25 have none. */
static int shot_se(int weapon)
{
    int n = weapon - 1;
    static const struct { int8_t first, last, se; } k[] = {
        {0, 2, 0x1B},   {3, 5, 0x1C},   {6, 7, 0x1D},   {8, 9, 0x1E},   {10, 12, 0x1F},
        {13, 15, 0x20}, {16, 17, 0x21}, {18, 19, 0x22}, {26, 28, 0x23}, {35, 37, 0x23},
        {44, 44, 0x23}, {29, 31, 0x24}, {38, 40, 0x24}, {45, 47, 0x24}, {32, 34, 0x25},
        {41, 43, 0x25}, {48, 58, 0x26},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++)
        if (n >= k[i].first && n <= k[i].last)
            return k[i].se;
    return -1;
}

/* The impact sound (FUN_0881062c, from the shot's hit in FUN_08813fa4): the bullet's
 * row of 0x08bca5a8 (0x28 each), its +8. */
static int impact_se(int bullet)
{
    return bullet >= 0 && bullet < NO_BULLET ? word_at(0x003C65B0u + (uint32_t)bullet * 0x28, -1) : -1;
}

/* A bullet that meets the ground (FUN_0881086c, from FUN_08813fa4 when the
 * collision found the map's triangles first, hit kind 3): the effect at its row of
 * 0x08bca59c's +0x10 and the sound at +0x18, e.g. the railgun's ef_skw01 shock wave
 * and sound 50. */
static int ground_fx(int bullet)
{
    return bullet >= 0 && bullet < NO_BULLET ? word_at(0x003C65ACu + (uint32_t)bullet * 0x28, -1) : -1;
}

static int ground_se(int bullet)
{
    return bullet >= 0 && bullet < NO_BULLET ? word_at(0x003C65B4u + (uint32_t)bullet * 0x28, -1) : -1;
}

int battle_shot_models(const Shot *s, int out[2])
{
    out[0] = out[1] = -1;
    if (!s || !s->live || s->melee)
        return 0;
    int n = 0;
    if (s->mine >= 0) {
        if (s->mine < NO_DISPENSER) {
            int m = word_at(0x003C78DCu + (uint32_t)s->mine * 0x34u, BATTLE_BULLET_MODELS);
            if (m >= 0 && m < BATTLE_BULLET_MODELS)
                out[n++] = m;
        }
        return n;
    }
    if (s->bullet < 0 || s->bullet >= BATTLE_BULLET_ROWS)
        return 0;
    for (int k = 0; k < 2; k++) {
        int m = word_at(0x003C659Cu + (uint32_t)s->bullet * 0x28u + 4u * (uint32_t)k, BATTLE_BULLET_MODELS);
        out[k] = m >= 0 && m < BATTLE_BULLET_MODELS ? m : -1;
        n += out[k] >= 0;
    }
    return n;
}

/* ---- the bullet table's flight (0x08c69c74, 0x34 a row; FUN_08814920 finishes it
 * at start-up, gamedata.c runs that) and the splitting bullets (0x08c69408) ---- */
#define BULLET_PARAMS 0x00465C74u /* 0x08c69c74 */
#define BULLET_SPLITS 0x00465408u /* 0x08c69408, 0x1c a row */
#define NO_FLOAT 3.4e38f

/* Row `bullet`'s float at +4 x `word` (0 cone min, 1 cone max, 2 max speed, 3 speed,
 * 4 speed jitter, 5 acceleration, 6 drag, 7 fuse, 8 turn rate, 10 ballistic, 11
 * attack fade, 12 fall). */
static float bparam(int bullet, int word, float fallback)
{
    if (bullet < 0 || bullet >= NO_BULLET)
        return fallback;
    return float_at(BULLET_PARAMS + (uint32_t)bullet * 0x34 + (uint32_t)word * 4, fallback);
}

/* Its split row (0x08c69408): word 0 the split's effect (0x32 none), 1 its sound
 * (-1 none), 2 the child bullet (77 none), 3 how many, 4 (float) the reach that sets
 * it off (3.4e38 none), 5 (float) its time, 6 1 = splits where it meets the ground. */
static int split_word(int bullet, int word, int fallback)
{
    if (bullet < 0 || bullet >= NO_BULLET)
        return fallback;
    return word_at(BULLET_SPLITS + (uint32_t)bullet * 0x1c + (uint32_t)word * 4, fallback);
}

static float split_float(int bullet, int word, float fallback)
{
    if (bullet < 0 || bullet >= NO_BULLET)
        return fallback;
    return float_at(BULLET_SPLITS + (uint32_t)bullet * 0x1c + (uint32_t)word * 4, fallback);
}

static float rand01(Battle *b)
{
    return (float)(rnd(b) & 0xFFFFFF) / 16777216.0f;
}

static float vlen3(const float v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

/* FUN_08810cd8: the bullet's matrix turned about its flight by a random angle (-pi
 * to pi), then tilted off it by the row's cone, min + rand x (max - min). `dir`
 * (field x, height, y) is a unit vector. */
static void cone_jitter(Battle *b, int bullet, float dir[3])
{
    float lo = bparam(bullet, 0, 0.0f), hi = bparam(bullet, 1, 0.0f);
    if (!(hi > 0.0f && hi < 10.0f))
        return;
    float roll = ((float)(int32_t)(rnd(b) << 8) / 2147483648.0f) * 3.14159265f;
    float tilt = lo + rand01(b) * (hi - lo);
    /* two directions square to the flight */
    float a[3] = {0.0f, 1.0f, 0.0f};
    if (fabsf(dir[1]) > 0.99f) {
        a[0] = 1.0f;
        a[1] = 0.0f;
    }
    float u[3] = {a[1] * dir[2] - a[2] * dir[1], a[2] * dir[0] - a[0] * dir[2], a[0] * dir[1] - a[1] * dir[0]};
    float ul = vlen3(u);
    for (int k = 0; k < 3; k++)
        u[k] /= ul;
    float w[3] = {dir[1] * u[2] - dir[2] * u[1], dir[2] * u[0] - dir[0] * u[2], dir[0] * u[1] - dir[1] * u[0]};
    float c = cosf(tilt), sn = sinf(tilt);
    for (int k = 0; k < 3; k++)
        dir[k] = dir[k] * c + (u[k] * cosf(roll) + w[k] * sinf(roll)) * sn;
}

static void to_field(const Oke *o, const float p[3], float out[3]);

/* Where a bullet makes for: the target's bone 0, its height in the world
 * (FUN_0881efcc; the height is the same guess the aim uses). */
static bool target_point(const Battle *b, int target, float out[3])
{
    if (target < 0 || target >= b->count || !oke_alive(&b->oke[target]))
        return false;
    const Oke *e = &b->oke[target];
    const float root[3] = {0.0f, root_height(e), 0.0f};
    to_field(e, root, out);
    out[1] += ground_at(b, e->x, e->y);
    return true;
}

/* FUN_0883d5e8: the centre of a bone's hit boxes, in the world (the mean of the
 * centres of the BBOX2 boxes on that bone, as FUN_08843... refreshes them each frame
 * at +0xa0a0). False when the bone has no box. */
static bool bone_box_centre(const Battle *b, const Oke *e, int bone, float out[3])
{
    const OkeScripts *sc = e->motion.s;
    if (!sc || !e->motion.skel_ok || bone < 0)
        return false;
    OkeObb box[OKE_BOXES];
    int n = oke_skel_boxes(sc, &e->motion.cur, box), k = 0;
    float c[3] = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < n; i++)
        if (sc->box[i].bone == bone) {
            for (int j = 0; j < 3; j++)
                c[j] += box[i].c[j];
            k++;
        }
    if (k == 0)
        return false;
    for (int j = 0; j < 3; j++)
        c[j] /= (float)k;
    to_field(e, c, out);
    out[1] += ground_at(b, e->x, e->y);
    return true;
}

/* FUN_0881efcc -> FUN_0883e2c4 (no lead): where OKE `target` is aimed at. Its
 * BODYBONE bone's boxes (+0x9700); with `part` (a sight location, +0x9f80: weapon
 * mount 0-4) the boxes of that mount's bone (+0x9790 + part x 0x30) instead, when a
 * weapon is fitted there (+0xa300 + part x 0x80) and that part still has HP
 * (FUN_0883dd78). Without boxes: the bone-0 point above. */
static bool aim_target_point(const Battle *b, int target, int part, float out[3])
{
    if (target < 0 || target >= b->count || !oke_alive(&b->oke[target]))
        return false;
    const Oke *e = &b->oke[target];
    const OkeScripts *sc = e->motion.s;
    int bone = sc ? sc->body_bone : -1;
    if (sc && part >= 0 && part < 5 && part < OKE_MOUNTS && sc->mount_bone[part] >= 0 &&
        sc->mount_bone[part] < OKE_BONES && e->weapon[part] != 0 && e->part_hp[sc->mount_bone[part]] > 0)
        bone = sc->mount_bone[part];
    if (bone_box_centre(b, e, bone, out))
        return true;
    return target_point(b, target, out);
}

/* Test accessor: bone `bone`'s place in the field (x, height over the ground under
 * the OKE, y), from the current skeleton. */
bool battle_bone_place(const Oke *e, int bone, float out[3])
{
    float fr[12];
    if (!e->motion.s || !e->motion.skel_ok || !oke_skel_frame(e->motion.s, &e->motion.cur, bone, fr))
        return false;
    to_field(e, &fr[9], out);
    return true;
}

bool battle_aim_point(const Battle *b, int target, int part, float out[3])
{
    return aim_target_point(b, target, part, out);
}

/* FUN_08811940's per-bullet setup after the velocity: the flight numbers, the fuse
 * and the split time. `dir` is the flight (field x, height, y), `pos` the start. A
 * splitting bullet (its split row's reach finite) splits after its split time
 * (+0x14), at most the time to its target at its speed (FUN_0881f07c) + 0.1, and
 * short of the ground along its flight at its top speed (FUN_08860f50: that
 * distance / top speed - 0.267), never before 1/6 s. A turning bullet past 0x30
 * starts up to half a second old (its fuse runs out sooner). */
static void turn_towards_dir(float dir[3], const float to[3], float max);

static void flight_setup(Battle *b, Shot *s, int bullet, int target, const float pos[3], const float dir[3])
{
    s->target = target;
    s->accel = bparam(bullet, 5, 0.0f);
    s->max_speed = bparam(bullet, 2, NO_FLOAT);
    s->turn = bparam(bullet, 8, 0.0f);
    s->fuse = bparam(bullet, 7, 0.0f);
    if (!(s->accel > 0.0f && s->accel < 10000.0f))
        s->accel = 0.0f;
    if (!(s->turn > 0.0f && s->turn < 100.0f))
        s->turn = 0.0f;
    s->serial = ++b->shot_serial;
    s->split_at = NO_FLOAT;
    if (s->turn > 0.0f && bullet > 0x30)
        s->age = rand01(b) * 0.5f;
    float reach = split_float(bullet, 4, NO_FLOAT);
    if (!(reach < NO_FLOAT)) {
        /* No reach: FUN_08811940 keeps the row's split time as it is (+0x198 = row
         * +0x14), and the update splits the bullet once its age passes it. Taken
         * here only for rows with children (Earthquake's and Polar Bear's shells,
         * 0.5 s): by the code the childless ones would end then too (the Sonic
         * Blaster wave at 0.5 s, the Jamming Fog at 1.17 s), but owner's PPSSPP
         * shots show the fog cutting the visibility far longer than that, so that
         * reading is unsure and not applied to them. */
        float t = split_float(bullet, 5, NO_FLOAT);
        if (t > 0.0f && t < NO_FLOAT && split_word(bullet, 2, NO_BULLET) != NO_BULLET)
            s->split_at = t;
        return;
    }
    float t = split_float(bullet, 5, NO_FLOAT), tp[3];
    float speed = bparam(bullet, 3, 100.0f);
    if (aim_target_point(b, target, s->target_part, tp) && speed > 0.0f) {
        float d[3] = {tp[0] - pos[0], tp[1] - pos[1], tp[2] - pos[2]};
        t = fminf(t, vlen3(d) / speed + 0.1f); /* FUN_0881f07c: a guess, the straight distance */
    }
    float top = s->max_speed;
    if (top > 0.0f && top < NO_FLOAT && t < 1000.0f) {
        float len = t * top;
        for (float r = 1.0f; r <= len; r += 1.0f)
            if (pos[1] + dir[1] * r < ground_at(b, pos[0] + dir[0] * r, pos[2] + dir[2] * r)) {
                t = fminf(t, r / top - 0.26666668f);
                break;
            }
    }
    s->split_at = fmaxf(t, 1.0f / 6.0f);
}

/* FUN_08811940 for a bullet with no OKE behind it (a split's children, a mine's
 * volley): from `pos` (field x, world height, y) along `dir`, its speed +0x0c +
 * rand x +0x10, turned off `dir` by its cone, aimed at OKE `target` (-1 none).
 * Returns the new shot or NULL when all are in flight. */
static Shot *spawn_bullet(Battle *b, int from, int side, int bullet, const float pos[3], const float dir_in[3],
                          int target, int part)
{
    if (bullet < 0 || bullet >= NO_BULLET)
        return NULL;
    for (int i = 0; i < MAX_SHOTS; i++) {
        if (b->shots[i].live)
            continue;
        float dir[3] = {dir_in[0], dir_in[1], dir_in[2]};
        float l = vlen3(dir);
        if (l < 1e-6f) {
            dir[0] = dir[2] = 0.0f;
            dir[1] = 1.0f;
        } else {
            for (int k = 0; k < 3; k++)
                dir[k] /= l;
        }
        float speed = bparam(bullet, 3, 100.0f);
        if (!(speed >= 0.0f && speed < 10000.0f))
            speed = 100.0f;
        float jitter = bparam(bullet, 4, 0.0f);
        if (jitter != 0.0f && jitter > -1000.0f && jitter < 1000.0f)
            speed += rand01(b) * jitter;
        cone_jitter(b, bullet, dir);
        float gscale = b->bullet_gravity > 0.0f ? b->bullet_gravity : 1.0f;
        float drag = 0.0f, min_speed = 0.0f, fall = 0.0f;
        if (bparam(bullet, 10, NO_FLOAT) < NO_FLOAT || gscale > 1.0f) {
            fall = bparam(bullet, 12, 0.0f) * gscale;
            if (!(fall > 0.0f && fall < 100000.0f))
                fall = 0.0f;
            drag = bparam(bullet, 6, 0.0f);
            if (!(drag > 0.0f && drag < 1000.0f))
                drag = 0.0f;
            min_speed = bparam(bullet, 3, 0.0f) * 0.5f;
        }
        Shot *s = &b->shots[i];
        *s = (Shot){0};
        s->live = true;
        s->owner = side;
        s->x = pos[0];
        s->y = pos[2];
        s->z = pos[1];
        s->vx = dir[0] * speed;
        s->vz = dir[1] * speed;
        s->vy = dir[2] * speed;
        memcpy(s->nose, dir, sizeof s->nose);
        s->drag = drag;
        s->min_speed = min_speed;
        s->fall = fall;
        s->falloff_after = bparam(bullet, 11, NO_FLOAT);
        s->attack = bullet_own(bullet, 0);
        s->heat = bullet_own(bullet, 1);
        s->flags = bullet_own(bullet, 2);
        s->stun = bullet_own(bullet, 3);
        s->mine = -1;
        s->from = from;
        s->bullet = bullet;
        s->target_part = part;
        flight_setup(b, s, bullet, target, pos, dir);
        return s;
    }
    return NULL;
}

/* Which way a bullet points (Shot.nose), or flies before its first frame; false when
 * it stands still. */
static bool shot_nose(const Shot *s, float dir[3])
{
    float v[3] = {s->vx, s->vz, s->vy}, l = vlen3(s->nose);
    const float *d = s->nose;
    if (l < 1e-6f) {
        d = v;
        l = vlen3(v);
    }
    if (l < 1e-6f)
        return false;
    for (int k = 0; k < 3; k++)
        dir[k] = d[k] / l;
    return true;
}

/* A mine's child bullet from x, y at world height z, at OKE `target` (its bone 0).
 * FUN_088167a8 aims it by the pitch and turn to that point; for child bullet 0x46
 * the pitch is kept at least 45 degrees up (and at most straight up). */
static void fire_child(Battle *b, int from, float x, float y, float z, int target, int bullet)
{
    float pos[3] = {x, z, y}, tp[3];
    if (!target_point(b, target, tp))
        return;
    float dir[3] = {tp[0] - x, tp[1] - z, tp[2] - y};
    if (bullet == 0x46) {
        float hz = hypotf(dir[0], dir[2]);
        if (dir[1] < hz) { /* under 45 degrees up: 45 up along the same turn */
            dir[1] = hz > 0.0f ? hz : 1.0f;
        }
    }
    spawn_bullet(b, from, b->oke[from].side, bullet, pos, dir, target, -1);
}

/* A shot ends: its slot is free again (the bullet manager's state 2). */
static void end_shot(Battle *b, Shot *s, int why)
{
    s->live = false;
    if (b->shot_end)
        b->shot_end(b->shot_end_user, s, why);
}

/* FUN_08813fa4: a bullet whose own row of 0x08bcb1a4 has flag 0x20 (+8) blasts the
 * place where it hit an OKE or the ground, within 30 units (3D):
 * - kind (+0x10) 0x11 (FUN_08816138): every mine of every side within 30 blows up
 *   (state 2; FUN_08816014 plays its dispenser row's effect +4 and sound +8);
 * - any other kind (FUN_0881f11c, 30, min 10, max 50): every live OKE but the
 *   shooter (the bullet's +0x1b4 is the shooter's index, compared with the OKE's
 *   own; so team-mates are hurt too) whose bone 0 (FUN_0883d5c0 +0x30) is within 30
 *   gets a hit of max(10, (30 - d) / 30 x 50) damage, no heat, flags 0x20, through
 *   its hit handler; the target it hit directly is not left out, so it takes both.
 * Then effect 0x30 (on an OKE) or 0x10 (on the ground) plays with the hit's matrix,
 * as well as the bullet's own hit effect. The blast hit record's box (word 4 = 0)
 * is taken as "no part" (bone -1, class 0): guess. */
static void receive_hit(Oke *e, const Shot *s, int bone, int cls, float hx, float hy);
static void add_fx(Battle *b, int effect, float x, float h, float y);

/* FUN_08816138(30): every mine of every side within 30 units (3D) of the point
 * blows up (state 2); FUN_08816014 plays its dispenser row's sound (+8) and
 * effect (+4) where it is. */
static void blow_mines(Battle *b, float x, float y, float z, const Shot *except)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *m = &b->shots[i];
        if (!m->live || m->mine < 0 || m == except)
            continue;
        float dx = m->x - x, dy = m->y - y, dz = m->z - z;
        if (sqrtf(dx * dx + dy * dy + dz * dz) >= 30.0f)
            continue;
        uint32_t d = 0x003C78DCu + (uint32_t)m->mine * 0x34;
        emit(b, word_at(d + 8, -1), m->x, m->y);
        add_fx(b, word_at(d + 4, -1), m->x, m->z - ground_at(b, m->x, m->y), m->y);
        end_shot(b, m, SHOT_END_MINE);
    }
}

/* FUN_0881f11c(radius, OKE manager, centre, who, min, max): every live OKE but
 * `who` (an OKE index) whose bone 0 is within `radius` of the centre (3D) gets a
 * hit of max(min, (radius - d) / radius x max) damage, no heat, flags 0x20,
 * through its hit handler (no part: guess), pushed away from the centre. */
static void area_hit(Battle *b, float x, float z, float y, float radius, int who, float lo, float hi)
{
    for (int i = 0; i < b->count; i++) {
        Oke *e = &b->oke[i];
        float tp[3];
        if (i == who || !target_point(b, i, tp))
            continue;
        float dx = tp[0] - x, dz = tp[1] - z, dy = tp[2] - y;
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d >= radius)
            continue;
        Shot h = {0};
        h.live = true;
        h.owner = who >= 0 && who < b->count ? b->oke[who].side : -1;
        h.from = who;
        h.bullet = -1;
        h.attack = (int)fmaxf(lo, (radius - d) / radius * hi);
        h.heat = 0;
        h.flags = 0x20;
        h.falloff_after = 3.4e38f;
        h.vx = dx;
        h.vy = dy;
        receive_hit(e, &h, -1, 0, tp[0], tp[2]);
    }
}

static void bullet_blast(Battle *b, const Shot *s, float x, float z, float y, bool ground, const float dir[3])
{
    if (s->bullet < 0 || s->bullet >= NO_BULLET)
        return;
    uint32_t row = 0x003C71A4u + (uint32_t)s->bullet * 0x14;
    if (!(word_at(row + 8, 0) & 0x20))
        return;
    if (word_at(row + 0x10, 0) == 0x11) {
        blow_mines(b, x, y, z, s);
    } else {
        area_hit(b, x, z, y, 30.0f, s->from, 10.0f, 50.0f);
    }
    add_fx_dir(b, ground ? 0x10 : 0x30, x, ground ? 0.0f : z - ground_at(b, x, y), y, dir);
}

/* FUN_08811580: a bullet splits. Its children (row word 2, word 3 of them) leave
 * from its place along its flight `dir`, each through FUN_08811940 (its own speed,
 * cone and flight), aimed at its target; the split's effect plays with the
 * bullet's matrix and its sound at its place; the bullet ends. */
static void split_shot(Battle *b, Shot *s, const float dir[3])
{
    Shot p = *s; /* the children may take its slot */
    end_shot(b, s, SHOT_END_SPLIT);
    int child = split_word(p.bullet, 2, NO_BULLET), n = split_word(p.bullet, 3, 0);
    float pos[3] = {p.x, p.z, p.y};
    /* no child and kind 0x11 (bullet stats +0x10): the mines within 30 blow up */
    if (child == NO_BULLET && p.bullet >= 0 && word_at(0x003C71A4u + (uint32_t)p.bullet * 0x14 + 0x10, 0) == 0x11)
        blow_mines(b, p.x, p.y, p.z, NULL);
    /* FUN_08811940 for children 0x43 / 0x44: the ground mines (dispenser +0x18 =
     * 13; FUN_08816218) or the aerial ones (14; FUN_08816354) of either side within
     * 100 of where they start, up to 8; child k homes on the (k mod count)th. */
    uint32_t homes[8];
    int n_homes = 0;
    if (child == 0x43 || child == 0x44)
        for (int i = 0; i < MAX_SHOTS && n_homes < 8; i++) {
            const Shot *m = &b->shots[i];
            if (!m->live || m->mine < 0 || m->mine >= NO_DISPENSER ||
                word_at(0x003C78DCu + (uint32_t)m->mine * 0x34u + 0x18u, 0) != (child == 0x43 ? 13 : 14))
                continue;
            float d[3] = {m->x - p.x, m->z - p.z, m->y - p.y};
            if (vlen3(d) < 100.0f)
                homes[n_homes++] = m->serial;
        }
    if (child != NO_BULLET)
        for (int k = 0; k < n && k < 64; k++) {
            /* FUN_08811580 hands the children its target and part (+0x1a8 / +0x1ac) */
            Shot *c = spawn_bullet(b, p.from, p.owner, child, pos, dir, p.target, p.target_part);
            if (c && n_homes > 0)
                c->home_mine = homes[k % n_homes];
        }
    int fx = split_word(p.bullet, 0, 0x32);
    if (fx != 0x32)
        add_fx_dir(b, fx, p.x, p.z - ground_at(b, p.x, p.y), p.y, dir);
    emit(b, split_word(p.bullet, 1, -1), p.x, p.y);
}

/* The bullet update's split test (FUN_088125e0) for a bullet whose split row has a
 * reach, once it is over 1/6 s old: after its split time; or, for most, when an OKE
 * of its target's team stands within the reach across the ground and within 45
 * degrees of its heading (FUN_088206b4 -> FUN_0887e86c); bullets 10-12 instead
 * turn straight at their target when it is within the reach and in front
 * (FUN_0881efcc, under 90 degrees) and split. `dir` gets the direction to split
 * along. */
static bool split_due(Battle *b, const Shot *s, float dir[3])
{
    if (s->bullet < 0 || !(s->split_at < NO_FLOAT))
        return false;
    float reach = split_float(s->bullet, 4, NO_FLOAT);
    if (!shot_nose(s, dir)) {
        dir[0] = dir[2] = 0.0f;
        dir[1] = 1.0f;
        return s->age > s->split_at && (!(reach < NO_FLOAT) || s->age > 1.0f / 6.0f);
    }
    if (!(reach < NO_FLOAT)) /* no reach: only the time (bVar1 = +0x198 < age) */
        return s->age > s->split_at;
    if (s->age <= 1.0f / 6.0f)
        return false;
    if (s->age > s->split_at)
        return true;
    if (s->target < 0 || s->target >= b->count)
        return false;
    if (s->bullet >= 10 && s->bullet <= 12) {
        float tp[3];
        if (!aim_target_point(b, s->target, s->target_part, tp))
            return false;
        float d[3] = {tp[0] - s->x, tp[1] - s->z, tp[2] - s->y}, dl = vlen3(d);
        if (dl >= reach || dl < 1e-4f || (d[0] * dir[0] + d[1] * dir[1] + d[2] * dir[2]) / dl <= 0.0f)
            return false;
        for (int k = 0; k < 3; k++)
            dir[k] = d[k] / dl;
        return true;
    }
    int team = b->oke[s->target].side;
    float hl = hypotf(s->vx, s->vy);
    for (int i = 0; i < b->count; i++) {
        const Oke *e = &b->oke[i];
        if (e->side != team || !oke_alive(e))
            continue;
        float dx = e->x - s->x, dy = e->y - s->y, d = hypotf(dx, dy);
        if (d >= reach || hl < 1e-6f)
            continue;
        if (d < 1e-4f || (dx * s->vx + dy * s->vy) / (d * hl) > cosf(45.0f * DEG))
            return true;
    }
    return false;
}

/* The move's own part for a flying bullet (FUN_088125e0): one that turns heads for
 * its target's point by at most its turn rate (FUN_08b53a10 about the cross of its
 * flight and the way there), keeping its speed; then it gains its acceleration
 * along its flight up to its top speed. */
static bool option_running(const Oke *o, int type);

/* A bullet 0x43 / 0x44's mine, if it is still out (FUN_08815ec0 by its number). */
static const Shot *home_mine_of(const Battle *b, const Shot *s)
{
    if (!s->home_mine)
        return NULL;
    for (int i = 0; i < MAX_SHOTS; i++)
        if (b->shots[i].live && b->shots[i].mine >= 0 && b->shots[i].serial == s->home_mine)
            return &b->shots[i];
    return NULL;
}

/* FUN_088125e0's aim point for a turning bullet (bullet table +0x20 > 0):
 * - bullet 0x30 (the Flying Decoy) aims 1 over itself: it climbs;
 * - bullets 0x43 / 0x44 home on their mine (+0x1c0, FUN_08815ec0), while it is there;
 * - the rest aim at their target's bone 0 (FUN_0881efcc). When the target runs
 *   Interference (option 1: the OKE manager's flag +0x20 + index x 4, set from
 *   FUN_0883dfec each frame), the bullet only aims every 0.2 s (+0x1ac), at the
 *   target moved 15 along its own x and its own y axis, each way at random; in
 *   between it doesn't turn. Then the nearest Flying Decoy (bullet stats kind
 *   0x12) the target itself let go of under 1.8 s ago takes the aim instead
 *   (FUN_088113f8). */
static bool shot_aim(Battle *b, Shot *s, const float dir[3], float dt, float tp[3])
{
    if (s->bullet == 0x30) {
        tp[0] = s->x;
        tp[1] = s->z + 1.0f;
        tp[2] = s->y;
        return true;
    }
    if (s->bullet == 0x43 || s->bullet == 0x44) {
        const Shot *m = home_mine_of(b, s);
        if (!m)
            return false;
        tp[0] = m->x;
        tp[1] = m->z;
        tp[2] = m->y;
        return true;
    }
    if (s->target < 0 || s->target >= b->count)
        return false;
    bool aim;
    if (option_running(&b->oke[s->target], 1)) {
        s->jam_left -= dt;
        aim = s->jam_left <= 0.0f && aim_target_point(b, s->target, s->target_part, tp);
        if (s->jam_left <= 0.0f) {
            if (aim) { /* the bullet's x axis (across, level) and y axis (its up) */
                float rx = dir[2], rz = -dir[0], rl = hypotf(rx, rz);
                float ax[3] = {rl > 1e-6f ? rx / rl : 1.0f, 0.0f, rl > 1e-6f ? rz / rl : 0.0f};
                float ay[3] = {dir[1] * ax[2] - dir[2] * ax[1], dir[2] * ax[0] - dir[0] * ax[2],
                               dir[0] * ax[1] - dir[1] * ax[0]};
                float sx = (rnd(b) & 1) ? 15.0f : -15.0f, sy = (rnd(b) & 1) ? 15.0f : -15.0f;
                for (int k = 0; k < 3; k++)
                    tp[k] += ax[k] * sx + ay[k] * sy;
            }
            s->jam_left = 0.2f;
        }
    } else {
        aim = aim_target_point(b, s->target, s->target_part, tp);
    }
    if (!aim)
        return false;
    float best = 3.4e38f;
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot *d = &b->shots[i];
        if (!d->live || d->mine >= 0 || d->melee || d->bullet < 0 || d->bullet >= NO_BULLET || d->from != s->target ||
            d->age >= 1.8f || word_at(0x003C71A4u + (uint32_t)d->bullet * 0x14 + 0x10, 0) != 0x12)
            continue;
        float dx = d->x - s->x, dy = d->y - s->y, dz = d->z - s->z, dd = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dd < best) {
            best = dd;
            tp[0] = d->x;
            tp[1] = d->z;
            tp[2] = d->y;
        }
    }
    return true;
}

static void steer_shot(Battle *b, Shot *s, float dt)
{
    float v[3] = {s->vx, s->vz, s->vy}, l = vlen3(v), tp[3], dir[3];
    if (l < 1e-6f || !shot_nose(s, dir))
        return;
    if (s->turn > 0.0f && shot_aim(b, s, dir, dt, tp)) {
        float to[3] = {tp[0] - s->x, tp[1] - s->z, tp[2] - s->y};
        turn_towards_dir(dir, to, s->turn * dt);
        for (int k = 0; k < 3; k++)
            v[k] = dir[k] * l;
    }
    if (s->accel > 0.0f) {
        for (int k = 0; k < 3; k++)
            v[k] += dir[k] * s->accel * dt;
        float nl = vlen3(v);
        if (s->max_speed < NO_FLOAT && nl > s->max_speed)
            for (int k = 0; k < 3; k++)
                v[k] *= s->max_speed / nl;
    }
    memcpy(s->nose, dir, sizeof s->nose);
    s->vx = v[0];
    s->vz = v[1];
    s->vy = v[2];
}

/* Which way a ballistic bullet falls (FUN_088125e0): straight down, or, with a cone in
 * the bullet table (+0x24, radians; Mjolnir's bombs), towards its target's aim point,
 * at most that far off straight down. */
static void fall_dir(const Battle *b, const Shot *s, float out[3])
{
    float cone = s->bullet >= 0 ? bparam(s->bullet, 9, 0.0f) : 0.0f, tp[3];
    out[0] = out[2] = 0.0f;
    out[1] = -1.0f;
    if (!(cone > 0.0f && cone < 100.0f) || s->target < 0 || s->target >= b->count ||
        !aim_target_point(b, s->target, s->target_part, tp))
        return;
    float to[3] = {tp[0] - s->x, tp[1] - s->z, tp[2] - s->y}, across = hypotf(to[0], to[2]);
    float a = fminf(atan2f(across, -to[1]), cone); /* 0 = straight down */
    if (across < 1e-6f || a <= 0.001f)
        return;
    out[0] = to[0] / across * sinf(a);
    out[1] = -cosf(a);
    out[2] = to[2] / across * sinf(a);
}

/* The ground's slope at x, y: its up direction (field x, height, y), as FUN_08860018
 * reads the map's normal. */
static void ground_normal(const Battle *b, float x, float y, float n[3])
{
    float hx = ground_at(b, x + 1.0f, y) - ground_at(b, x - 1.0f, y);
    float hy = ground_at(b, x, y + 1.0f) - ground_at(b, x, y - 1.0f);
    n[0] = -hx * 0.5f;
    n[1] = 1.0f;
    n[2] = -hy * 0.5f;
    float l = vlen3(n);
    for (int k = 0; k < 3; k++)
        n[k] /= l;
}

static void add_fx(Battle *b, int effect, float x, float h, float y);
static bool mine_scenery(Battle *b, const Shot *s, uint32_t row);

/* The nearest live enemy of the mine's side across the ground within `reach`
 * whose own point (CBattleOke +0x74: where it stands, its leap included; not its
 * centre) is between `lo` and `hi` above the mine (FUN_088151f8). `kind` 5 takes
 * any body; another value only bodies of that move type (FUN_0883d694, e.g. 4 the
 * flyers). With `scaled` the low limit is lo x (distance / reach, kept to 0.3-1)
 * (FUN_08815430). */
static Oke *mine_search_k(Battle *b, const Shot *s, float reach, float lo, float hi, float *dist, int kind,
                          bool scaled)
{
    Oke *best = NULL;
    float d = 0.0f;
    for (int i = 0; i < b->count; i++) {
        Oke *c = &b->oke[i];
        if (c->side == s->owner || !oke_alive(c) || (kind != 5 && c->motion.move_type != kind))
            continue;
        float cd = hypotf(c->x - s->x, c->y - s->y);
        if (cd > reach)
            continue;
        float k = scaled ? SDL_clamp(cd / reach, 0.3f, 1.0f) : 1.0f;
        float dz = ground_at(b, c->x, c->y) + c->motion.h - s->z;
        if (dz < lo * k || dz > hi)
            continue;
        if (!best || cd < d) {
            best = c;
            d = cd;
        }
    }
    if (dist)
        *dist = d;
    return best;
}

static Oke *mine_search(Battle *b, const Shot *s, float reach, float lo, float hi, float *dist)
{
    Oke *best = NULL;
    float d = 0.0f;
    for (int i = 0; i < b->count; i++) {
        Oke *c = &b->oke[i];
        if (c->side == s->owner || !oke_alive(c))
            continue;
        float cd = hypotf(c->x - s->x, c->y - s->y);
        if (cd > reach)
            continue;
        float dz = ground_at(b, c->x, c->y) + c->motion.h - s->z;
        if (dz < lo || dz > hi)
            continue;
        if (!best || cd < d) {
            best = c;
            d = cd;
        }
    }
    if (dist)
        *dist = d;
    return best;
}

/* The turn whose up axis is `n`, with its z axis as near `z` as it can be (FUN_088156c8). */
static void axes_on_slope(const float n[3], const float z[3], float ax[3][3])
{
    float x[3] = {n[1] * z[2] - n[2] * z[1], n[2] * z[0] - n[0] * z[2], n[0] * z[1] - n[1] * z[0]};
    float l = vlen3(x);
    if (l < 1e-6f)
        return;
    for (int r = 0; r < 3; r++) {
        ax[0][r] = x[r] / l;
        ax[1][r] = n[r];
    }
    float w[3] = {ax[0][1] * n[2] - ax[0][2] * n[1], ax[0][2] * n[0] - ax[0][0] * n[2], ax[0][0] * n[1] - ax[0][1] * n[0]};
    l = vlen3(w);
    for (int r = 0; r < 3; r++)
        ax[2][r] = l > 1e-6f ? w[r] / l : z[r];
}

/* Does the mine at its place touch the ground (FUN_088156c8)? Then it sits on it, the
 * lowest point of its unturned model (its box +4) on the ground, and with `stand` its up
 * axis becomes the ground's. */
static bool mine_on_ground(Battle *b, Shot *s, bool stand)
{
    float low = s->mine >= 0 && s->mine < (int)SDL_arraysize(b->mine_box) ? b->mine_box[s->mine][1] : 0.0f;
    float g = ground_at(b, s->x, s->y);
    if (g < s->z + low)
        return false;
    s->z = g - low;
    if (stand) {
        float n[3], z[3];
        motion_normal(b, s->x, s->y, n);
        memcpy(z, s->mine_ax[2], sizeof z);
        axes_on_slope(n, z, s->mine_ax);
    }
    return true;
}

/* A ground mine's roll (FUN_088167a8, states 1 and 3): `v` (x, height, y) is its way,
 * `len` its length in the frame. It turns by len / (half its model's height) about the
 * level axis across the way (way x the ground's up axis). */
static void mine_roll(Battle *b, Shot *s, const float v[3], float len)
{
    const float *m = b->mine_box[s->mine];
    float l = vlen3(v), n[3], hm = m[4] - m[1];
    if (l <= 0.0f || len <= 0.0f || hm <= 0.0f)
        return;
    motion_normal(b, s->x, s->y, n);
    float d[3] = {v[0] / l, v[1] / l, v[2] / l}, half = -len / hm, sn = sinf(half);
    float q[4] = {(d[1] * n[2] - d[2] * n[1]) * sn, (d[2] * n[0] - d[0] * n[2]) * sn, (d[0] * n[1] - d[1] * n[0]) * sn,
                  cosf(half)};
    float ql = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; i++)
        q[i] /= ql;
    for (int a = 0; a < 3; a++) { /* the axis turned by q */
        float *p = s->mine_ax[a];
        float t[3] = {2.0f * (q[1] * p[2] - q[2] * p[1]), 2.0f * (q[2] * p[0] - q[0] * p[2]), 2.0f * (q[0] * p[1] - q[1] * p[0])};
        float o[3] = {p[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1], p[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2],
                      p[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0]};
        float ol = vlen3(o);
        for (int r = 0; r < 3; r++)
            p[r] = o[r] / ol;
    }
}

/* FUN_088f04a8(fragments, 2, the mine's place, no velocity, dispenser +0x18 == 13):
 * a mine that ends by landing or by spending its volleys throws 2 pieces, a ground
 * mine's across the ground (drawn by battle.c's debris). */
static void mine_pieces(Battle *b, const Shot *s, uint32_t row)
{
    BattleBreak br = {-1, -1, {0.0f, 0.0f, 0.0f}, -2, -1, 2, word_at(row + 0x18, 0) == 13, {s->x, s->z, s->y}};
    b->breaks[b->break_next++ % MAX_BREAKS] = br;
}

/* An aerial mine's 30 Hz frame (FUN_088167a8, dispenser +0x18 = 14; Avalanche,
 * Kraken, Wisp, Forest Fire, Valkyrie). Its velocity is in units a frame in the
 * game; here a second (x30). Each frame it climbs or sinks towards its height
 * (+0xd0: the muzzle's + 30 to 50, set at launch) by 1/30 a frame each frame, at
 * most 0.5 a frame (15 a second), so it bobs about it; across the ground it slows
 * x0.95 a frame. Once at its height it searches (+0x1c: 0 = a FLYING enemy (move
 * type 4, the search's last argument) within 50 at any height, whose bone 0
 * (FUN_0883d5c0, but at least 15 over its ground) becomes its height, then one
 * within +0x30 that stands within 8 of its height;
 * 1 = one within +0x30 standing more than 8 below it). As the code reads, an OKE
 * walking on the ground is always 15 or more below such a mine, so Avalanche and
 * Wisp only shoot at OKEs up in the air (their help text: "OKEs that get too
 * close"; not checked against PPSSPP). +0x20 = 0 steers at the enemy across the
 * ground (6.5 a frame each second); 2 fires +0x10 of bullet +0x0c at it every
 * 0.5 s (effect 0x20, ef_fsp01), +0x14 volleys, then ends in a puff of smoke
 * (effect 0x22). Touching an OKE blows it up (mine_contact).
 * On a stage of gravity kind 2 (FUN_0885fcd4 = 1) the climb is replaced: each frame
 * its velocity gains dt x +0xe0, which launch set to (0, 1, 0) and only the other
 * branch turns, and the frame's gravity (0, -9.8 dt, 0); it moves by it at once (no
 * 0.5 cap), and when it meets the ground (FUN_088156c8) it blows up there
 * (FUN_08816014: its sound +8 and effect +4), throws 2 pieces (FUN_088f04a8, not
 * across the ground: dispenser +0x18 isn't 13) and ends (+0xb0 = 2). Otherwise the
 * rest (x0.95 across, the search, the volleys) goes on as on any stage. */
static bool aerial_mine_heavy_gravity(Battle *b, Shot *s, uint32_t row)
{
    const float dt = 1.0f / 30.0f;
    s->vz += (1.0f - 9.8f) * dt * 30.0f; /* the velocity is a frame's in the game: x30 */
    s->x += s->vx * dt;
    s->y += s->vy * dt;
    s->z += s->vz * dt;
    if (!mine_on_ground(b, s, false))
        return false;
    emit(b, word_at(row + 8, -1), s->x, s->y);
    add_fx(b, word_at(row + 4, -1), s->x, s->z - ground_at(b, s->x, s->y), s->y);
    mine_pieces(b, s, row);
    end_shot(b, s, SHOT_END_MINE);
    return true;
}

static void aerial_mine_tick(Battle *b, Shot *s, uint32_t row)
{
    const float dt = 1.0f / 30.0f;
    if (b->gravity_kind2) {
        if (aerial_mine_heavy_gravity(b, s, row))
            return;
    } else {
        /* steer up or down towards the height, the climb capped at 0.5 a frame,
         * then move by the velocity: FUN_088167a8 moves the mine before it damps
         * the push across the ground (x0.95 below), so the launch's full speed
         * carries it the first frame */
        float steer = s->z > s->hover_z ? -1.0f : 1.0f;
        s->vz = SDL_clamp(s->vz + steer * dt * 30.0f, -15.0f, 15.0f);
        s->x += s->vx * dt;
        s->y += s->vy * dt;
        s->z += s->vz * dt;
    }
    /* damped after the move and before the search (whose steering, mode 0, is
     * added to the velocity for the next frame's move) */
    s->vx *= 0.95f;
    s->vy *= 0.95f;
    if (!s->hovering && s->hover_z <= s->z)
        s->hovering = true;
    Oke *e = NULL;
    if (s->hovering) {
        if (word_at(row + 0x1c, 0) == 0) {
            /* FUN_088151f8(50, ..., 4): only flying bodies */
            Oke *far = mine_search_k(b, s, 50.0f, -3.4e38f, 3.4e38f, NULL, 4, false);
            float tp[3];
            if (far && target_point(b, far->index, tp))
                s->hover_z = fmaxf(tp[1], ground_at(b, far->x, far->y) + 15.0f);
            e = mine_search(b, s, float_at(row + 0x30, 35.0f), -8.0f, 8.0f, NULL);
        } else {
            e = mine_search(b, s, float_at(row + 0x30, 35.0f), -3.4e38f, -8.0f, NULL);
        }
        s->cool = fmaxf(0.0f, s->cool - dt);
    }
    int mode = word_at(row + 0x20, 2);
    if (mode == 0 && e) { /* steer at it: (0, 0, 6.5) turned to face it, x dt a frame */
        float d = hypotf(e->x - s->x, e->y - s->y);
        if (d > 0.0f) {
            s->vx += (e->x - s->x) / d * 6.5f;
            s->vy += (e->y - s->y) / d * 6.5f;
        }
    }
    if (mode == 2 && e && s->rounds > 0 && s->cool == 0.0f) {
        int n = word_at(row + 0x10, 1);
        for (int k = 0; k < n && k < 32; k++)
            fire_child(b, s->from, s->x, s->y, s->z, e->index, word_at(row + 0x0c, NO_BULLET));
        s->cool = 0.5f;
        add_fx(b, 0x20, s->x, s->z - ground_at(b, s->x, s->y), s->y);
        if (--s->rounds == 0) {
            add_fx(b, 0x22, s->x, s->z - ground_at(b, s->x, s->y), s->y);
            mine_pieces(b, s, row);
            end_shot(b, s, SHOT_END_MINE);
        }
    }
}

/* The way from a mine to its target and how far, across the ground. The game takes it after
 * the frame's move, though it looks for the target before; straight above it, field y. */
static float mine_way(const Shot *s, const Oke *e, float *ux, float *uy)
{
    float d = hypotf(e->x - s->x, e->y - s->y);
    *ux = d > 0.0f ? (e->x - s->x) / d : 0.0f;
    *uy = d > 0.0f ? (e->y - s->y) / d : 1.0f;
    return d;
}

/* A ground mine's 30 Hz frame (FUN_088167a8, dispenser +0x18 = 13). The game keeps
 * its velocity in units a frame (here a second, x30) and adds 9.8 x the step of
 * gravity to it each frame (so here 9.8 a frame).
 * - Thrown (state 0): falls, x0.95 a frame, until it lands (then still, state 1).
 * - Kicked by its owner (state 3, FUN_0881504c): there the velocity is a second's;
 *   it slides, x0.95, until under 0.1, then sits (state 1; or falls, state 0, if it
 *   isn't a roller).
 * - Down (state 1): it searches by its +0x1c: 0 the nearest enemy within +0x30 at
 *   least 12 above it (less near it, FUN_08815430: anti-air), 1 one within +0x30
 *   standing -10 to 8 of its height (FUN_088151f8). Then by +0x20:
 *   0 rolls: pushed 1.5 across the ground towards the target, x0.95, and within 12
 *     of it jumps at it (0-2 a frame, 30 degrees up, effect 0x22); its contact
 *     blows it up (mine_contact);
 *   1 pops up: still until a target is found, then jumps 3 a frame 85 degrees up
 *     (effect 0x22) and fires while falling faster than 0.8 a frame;
 *   2 fires whenever it has a target.
 *   Firing: +0x10 of child +0x0c at the target's bone 0, every 0.5 s (effect 0x20),
 *   +0x14 volleys, then it ends (effect 0x22). Beyond 500 from the centre it ends.
 * The push runs along the ground's slope. A mine that lands (state 0) or lies (modes 1
 * and 2) stands on the slope; one that rolls or slides turns with its way. */
static void ground_mine_tick(Battle *b, Shot *s, uint32_t row)
{
    const float dt = 1.0f / 30.0f;
    int mode = word_at(row + 0x20, 2);
    if (s->mstate == 0) {
        s->vz -= 9.8f;
        s->x += s->vx * dt;
        s->y += s->vy * dt;
        s->z += s->vz * dt;
        s->vx *= 0.95f;
        s->vy *= 0.95f;
        s->vz *= 0.95f;
        if (mine_on_ground(b, s, true)) {
            s->vx = s->vy = s->vz = 0.0f;
            s->mstate = 1;
        }
    } else if (s->mstate == 3) {
        s->vz -= 9.8f * dt;
        s->x += s->vx * dt;
        s->y += s->vy * dt;
        s->z += s->vz * dt;
        s->vx *= 0.95f;
        s->vy *= 0.95f;
        s->vz *= 0.95f;
        if (fabsf(s->vx + s->vy) <= 0.1f) {
            s->vx = s->vy = s->vz = 0.0f;
            s->mstate = mode == 0 ? 1 : 0;
        }
        mine_on_ground(b, s, false);
        if (mode == 0) { /* the speed here is a second's, but the game takes 1/60 of it */
            const float v[3] = {s->vx, 0.0f, s->vy};
            mine_roll(b, s, v, vlen3(v) / 60.0f);
        }
    }
    if (s->mstate == 1) {
        int how = word_at(row + 0x1c, 0);
        float reach = float_at(row + 0x30, 35.0f);
        Oke *e = how == 0   ? mine_search_k(b, s, reach, 12.0f, 3.4e38f, NULL, 5, true)
                 : how == 1 ? mine_search_k(b, s, reach, -10.0f, 8.0f, NULL, 5, false)
                            : NULL;
        s->cool = fmaxf(0.0f, s->cool - dt);
        float ux, uy;
        bool fire = false, smoke = false, was_up = s->jumped;
        if (mode == 0) {
            if (!s->jumped) {
                s->vx += s->push_x;
                s->vy += s->push_y;
                s->vz += s->push_z;
                s->vx *= 0.95f;
                s->vy *= 0.95f;
                s->vz *= 0.95f;
            }
            s->vz -= 9.8f;
            s->x += s->vx * dt;
            s->y += s->vy * dt;
            s->z += s->vz * dt;
            if (mine_on_ground(b, s, false)) {
                s->vz = 0.0f;
                s->jumped = false;
                smoke = was_up; /* a jump that lands smokes too */
            }
            if (!s->jumped) {
                const float v[3] = {s->vx, s->vz, s->vy};
                mine_roll(b, s, v, vlen3(v) * dt);
            }
            s->push_x = s->push_y = s->push_z = 0.0f;
            if (e && !s->jumped) {
                if (mine_way(s, e, &ux, &uy) <= 12.0f) { /* the jump: (0, 0, rand x 2) a frame, 30 degrees up */
                    float v = (float)(rnd(b) % 10000) / 10000.0f * 2.0f * 30.0f;
                    s->vx = ux * v * 0.8660254f;
                    s->vy = uy * v * 0.8660254f;
                    s->vz = v * 0.5f;
                    s->jumped = smoke = true;
                }
                /* (ux, 0, uy) in the axes of the ground under it */
                float n[3], g[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
                const float z[3] = {0.0f, 0.0f, 1.0f};
                motion_normal(b, s->x, s->y, n);
                axes_on_slope(n, z, g);
                s->push_x = (g[0][0] * ux + g[2][0] * uy) * 1.5f;
                s->push_z = (g[0][1] * ux + g[2][1] * uy) * 1.5f;
                s->push_y = (g[0][2] * ux + g[2][2] * uy) * 1.5f;
            }
        } else if (mode == 1) {
            s->vz -= 9.8f;
            s->x += s->vx * dt;
            s->y += s->vy * dt;
            s->z += s->vz * dt;
            bool down = mine_on_ground(b, s, true);
            if (down)
                s->vx = s->vy = s->vz = 0.0f;
            if (s->jumped) {
                if (down) {
                    s->jumped = false;
                    smoke = true;
                }
                fire = e && s->jumped && s->vz < -0.8f * 30.0f;
            } else if (e) { /* pop up: (0, 0, 3) a frame turned 85 degrees up at it */
                mine_way(s, e, &ux, &uy);
                s->vx = ux * 3.0f * 30.0f * 0.08715574f;
                s->vy = uy * 3.0f * 30.0f * 0.08715574f;
                s->vz = 3.0f * 30.0f * 0.9961947f;
                s->jumped = smoke = true;
            }
        } else {
            s->vz -= 9.8f;
            s->x += s->vx * dt;
            s->y += s->vy * dt;
            s->z += s->vz * dt;
            if (mine_on_ground(b, s, true))
                s->vx = s->vy = s->vz = 0.0f;
            fire = e != NULL;
        }
        if (smoke)
            add_fx(b, 0x22, s->x, s->z - ground_at(b, s->x, s->y), s->y);
        if (fire && s->rounds > 0 && s->cool == 0.0f) {
            int n = word_at(row + 0x10, 1);
            for (int k = 0; k < n && k < 32; k++)
                fire_child(b, s->from, s->x, s->y, s->z, e->index, word_at(row + 0x0c, NO_BULLET));
            s->cool = 0.5f;
            add_fx(b, 0x20, s->x, s->z - ground_at(b, s->x, s->y), s->y);
            if (--s->rounds == 0) {
                add_fx(b, 0x22, s->x, s->z - ground_at(b, s->x, s->y), s->y);
                mine_pieces(b, s, row);
                end_shot(b, s, SHOT_END_MINE);
                return;
            }
        }
    }
    if (fabsf(s->x - FIELD * 0.5f) > 500.0f || fabsf(s->y - FIELD * 0.5f) > 500.0f || fabsf(s->z) > 500.0f)
        end_shot(b, s, SHOT_END_FIELD);
}

static int field_boxes(const Oke *o, OkeObb out[OKE_BOXES]);
static void boxes_bounds(const Oke *o, const OkeObb *box, int n, float lo[3], float hi[3]);

/* FUN_08b0c8bc: do two upright boxes meet (touching counts)? The Collision's pair
 * search (FUN_08b0cc18, FUN_08b0cd68) lets only pairs whose bounds meet reach the real
 * test. An OKE's bounds are oke_bounds, which can be smaller than its tilted boxes, so
 * a graze at such a corner is no hit in the game. */
bool battle_bounds_meet(const float alo[3], const float ahi[3], const float blo[3], const float bhi[3])
{
    for (int r = 0; r < 3; r++)
        if (blo[r] > ahi[r] || alo[r] > bhi[r])
            return false;
    return true;
}

/* CBattleScene::Collision (FUN_08865a2c), the OKE-mine pairs. The OKE that laid
 * the mine (+0xc4, the OKE's index) is left out for its first 0.3 s (0x08bcb8d8).
 * An OKE of the mine's team (+0xc8; FUN_0883d60c, the team the judge counts by)
 * kicks it away once it is over 0.3 s old (FUN_0881504c: a ground mine that is
 * down slides off at 10-15 a second, state 3; an aerial one gets 2.5-5); one of
 * another team whose hit boxes (FUN_08849684, 32 of them) meet the mine's box takes
 * a hit of the dispenser's +0x24 attack and +0x28 heat, flags 0x10, and the mine
 * blows up (FUN_08816014: its sound +8 and effect +4). Before either the bounds of both
 * must meet (battle_bounds_meet), and for its own team's mine that alone is enough. The
 * game doesn't stop at the first: one mine hits every enemy it touches in that frame. A
 * mine whose model isn't loaded is taken as a 1-unit ball. True when it blew up; the
 * caller takes it away. */
static bool mine_half(const Battle *b, const Shot *s, float h[3]);
static void slip_bounds(const float at[3], const float ax[3][3], const float m[6], float lo[3], float hi[3]);

/* A mine's bounds for the pair search (FUN_088167a8's end, FUN_08b0c9a8): its model's box
 * where it stands, not round its place, turned by the slip. */
static void mine_bounds_at(const Battle *b, const Shot *s, const float at[3], const float h[3], float lo[3], float hi[3])
{
    const float ball[6] = {-h[0], -h[1], -h[2], h[0], h[1], h[2]};
    float half[3];
    slip_bounds(at, s->mine_ax, mine_half(b, s, half) ? b->mine_box[s->mine] : ball, lo, hi);
}

static bool mine_contact(Battle *b, Shot *s, uint32_t row)
{
    bool blown = false;
    for (int i = 0; i < b->count; i++) {
        Oke *e = &b->oke[i];
        if (!oke_alive(e) || (i == s->from && s->age <= 0.3f))
            continue;
        if (hypotf(e->x - s->x, e->y - s->y) > 40.0f)
            continue;
        OkeObb box[OKE_BOXES];
        int n = field_boxes(e, box), hit = -1;
        float p[3] = {s->x, s->z - ground_at(b, e->x, e->y), s->y};
        /* box against box (FUN_08b0bec4); the mine's is as large as its model's bounds,
         * round its place, turned as it is */
        OkeObb mb = {{p[0], p[1], p[2]}, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {1.0f, 1.0f, 1.0f}};
        memcpy(mb.ax, s->mine_ax, sizeof mb.ax);
        bool sized = mine_half(b, s, mb.h);
        float lo[3], hi[3], mlo[3], mhi[3];
        boxes_bounds(e, box, n, lo, hi);
        mine_bounds_at(b, s, p, mb.h, mlo, mhi);
        bool near = battle_bounds_meet(mlo, mhi, lo, hi);
        for (int k = 0; k < n && hit < 0; k++) {
            if (sized) {
                if (oke_obb_overlap(&mb, &box[k]))
                    hit = k;
                continue;
            }
            bool in = true;
            for (int a = 0; a < 3 && in; a++) {
                float dd = 0.0f;
                for (int r = 0; r < 3; r++)
                    dd += (p[r] - box[k].c[r]) * box[k].ax[a][r];
                in = fabsf(dd) <= box[k].h[a] + 1.0f;
            }
            if (in)
                hit = k;
        }
        if (n > 0)
            hit = !near ? -1 : e->side == s->owner ? 0 : hit; /* its own team's: the bounds are enough */
        if (n == 0 && hypotf(e->x - s->x, e->y - s->y) < OKE_RADIUS && p[1] >= e->motion.h - 1.0f &&
            p[1] <= e->motion.h + 10.0f)
            hit = OKE_BOXES; /* no skeleton: a column stands in */
        if (hit < 0)
            continue;
        if (e->side == s->owner) {
            if (s->age > 0.3f && (s->hover || s->mstate == 1)) {
                float dx = s->x - e->x, dy = s->y - e->y, l = hypotf(dx, dy);
                if (l > 1e-6f) {
                    float r = (float)(rnd(b) % 10000) / 10000.0f;
                    float v = s->hover ? 2.5f + r * 2.5f : 10.0f + r * 5.0f;
                    s->vx = dx / l * v;
                    s->vy = dy / l * v;
                    if (!s->hover) {
                        s->vz = 0.0f;
                        s->mstate = 3;
                    }
                }
            }
            continue;
        }
        Shot h = *s;
        h.attack = word_at(row + 0x24, 0);
        h.heat = word_at(row + 0x28, 0);
        h.flags = 0x10;
        h.age = 0.0f;
        h.falloff_after = 3.4e38f;
        h.melee = false;
        /* the record's direction (+0x30) isn't the mine's way but the body's own front
         * (+0x50) turned round: a mine always throws a body backwards */
        float ax[3][3];
        oke_axes(e, ax);
        h.vx = -ax[2][0];
        h.vy = -ax[2][2];
        h.vz = -ax[2][1];
        int bone = hit < n && e->motion.s ? e->motion.s->box[hit].bone : -1, cls = 0;
        if (bone >= 0 && e->motion.s)
            cls = e->motion.s->box[hit].cls;
        receive_hit(e, &h, bone >= 0 && bone < OKE_BONES ? bone : -1, cls, s->x, s->y);
        emit(b, word_at(row + 8, -1), s->x, s->y);
        add_fx(b, word_at(row + 4, -1), s->x, s->z - ground_at(b, s->x, s->y), s->y);
        blown = true;
    }
    return blown;
}

/* One 30 Hz frame of a mine (CBattleDispenser::Update, FUN_088167a8). For its first
 * 0.15 s it trails smoke (effect 0x22 each frame, mine_smoke). It moves by its velocity each
 * frame, damped x0.95. An aerial mine: aerial_mine_tick. A ground mine: the search
 * (FUN_088151f8) finds the nearest enemy within +0x30 across the ground. With +0x20
 * = 0 the mine rolls at it, 1.5 a frame-second of push; otherwise it fires +0x10 of
 * its child bullet (+0x0c) at it every 0.5 s, +0x14 times, then is spent. */
/* The launch smoke (FUN_088167a8 while +0xbc < 0.15): Play (FUN_08b0fe5c) with a
 * life of 1.5 s (first argument 0x3fc00000) and the mine's matrix (+0x60) with its
 * three diagonal entries halved, flag 1 (last argument). Effect 0x22 (ef_smk00) is
 * type 2, camera facing; with flag 1 its draw (FUN_08b11198, +0x4a & 1) sizes the
 * camera's axes by the lengths of that matrix's rows (FUN_08b52e30). A dispenser's
 * matrix starts as the identity (FUN_08815948) and only turns once a ground mine has
 * landed, so the smoke is drawn at half size. Simplified: a mine that lands on a slope or
 * rolls within its first 0.15 s would have it a little larger in the game (between 0.5
 * and 1 on each axis). */
static void mine_smoke(Battle *b, const Shot *s)
{
    int slot = b->fx_next % MAX_FX;
    add_fx(b, MINE_SMOKE_FX, s->x, s->z - ground_at(b, s->x, s->y), s->y);
    b->fx[slot].life = MINE_SMOKE_LIFE;
    b->fx[slot].scale = MINE_SMOKE_SCALE;
}

/* A mine's half sizes; false without its model's bounds. */
static bool mine_half(const Battle *b, const Shot *s, float h[3])
{
    if (s->mine < 0 || s->mine >= (int)SDL_arraysize(b->mine_box))
        return false;
    const float *m = b->mine_box[s->mine];
    for (int a = 0; a < 3; a++)
        h[a] = (m[a + 3] - m[a]) * 0.5f;
    return h[0] > 0.0f;
}

/* FUN_088182b0, in Collision after the mines met the OKEs and the scenery: mines of the
 * same kind (ground or aerial, whoever laid them) keep their models' widths apart. Each
 * mine looks at the others every tenth frame (its number and the frame count, both modulo
 * 10). Two closer than half of both widths move apart across the ground, each half of
 * 1.05 x what is missing: a mine that is moved by its push (+0xe0: aerial ones and those
 * that roll) gets it added there, for the next frame's speed; the others are put there. */
static void mines_apart(Battle *b)
{
    b->mine_frames++;
    Shot *m[MAX_SHOTS];
    int n = 0;
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &b->shots[i];
        if (!s->live || s->mine < 0)
            continue;
        int at = n++; /* the game's list: in the order they were laid */
        for (; at > 0 && m[at - 1]->mine_id > s->mine_id; at--)
            m[at] = m[at - 1];
        m[at] = s;
    }
    for (int i = 0; i < n; i++) {
        float hi[3], hk[3];
        if (m[i]->mine_id % 10 != b->mine_frames % 10 || !mine_half(b, m[i], hi))
            continue;
        for (int k = 0; k < n; k++) {
            if (k == i || m[k]->hover != m[i]->hover || !mine_half(b, m[k], hk))
                continue;
            float dx = m[i]->x - m[k]->x, dy = m[i]->y - m[k]->y, dz = m[i]->z - m[k]->z;
            float d = sqrtf(dx * dx + dy * dy + dz * dz), want = hi[0] + hk[0], l = hypotf(dx, dy);
            if (want <= d || l <= 0.0f)
                continue;
            float half = 0.5f * (want - d) * 1.05f / l;
            for (int w = 0; w < 2; w++) {
                Shot *s = m[w ? k : i];
                float mx = w ? -dx * half : dx * half, my = w ? -dy * half : dy * half;
                if (s->hover) { /* its push goes into the speed at once here */
                    s->vx += mx;
                    s->vy += my;
                } else if (word_at(0x003C78DCu + (uint32_t)s->mine * 0x34 + 0x20, 2) == 0) {
                    s->push_x += mx;
                    s->push_y += my;
                } else {
                    s->x += mx;
                    s->y += my;
                }
            }
        }
    }
}

static void mine_tick(Battle *b, Shot *s)
{
    uint32_t row = 0x003C78DCu + (uint32_t)s->mine * 0x34;
    if (s->age < 0.15f)
        mine_smoke(b, s);
    if (s->hover)
        aerial_mine_tick(b, s, row);
    else
        ground_mine_tick(b, s, row);
    bool blown = s->live && mine_contact(b, s, row);
    if (s->live && (mine_scenery(b, s, row) | blown))
        end_shot(b, s, SHOT_END_MINE);
}

static void to_field(const Oke *o, const float p[3], float out[3]);

/* Weapon mount `slot`'s muzzle in the field (x, height, y), as CBattleOke::
 * UpdateGameAfter (FUN_08851d30) places it each frame: the mount bone's matrix
 * (FUN_08b7a464 on model node +0x9790) moved by the WEAPON2 offset (+0x97a0,
 * FUN_08b7a17c). When the body's row of 0x08bd5290 (5 words a body) is 0 for the
 * slot, a multi-barrel mount steps through four barrels by the slot's rounds left
 * (+0xa304): odd counts -x, even +x by half the width (+0x97b0), 0-1 +y, 2-3 -y by
 * half the height (+0x97b4). Without a skeleton or mount: the body's centre at
 * bone 0's height. */
/* The same point in the model's frame (no field placement); false without one. */
static bool muzzle_model(const Oke *o, int slot, float q[3])
{
    const OkeScripts *sc = o->motion.s;
    if (!sc || !o->motion.skel_ok || slot < 0 || slot >= OKE_MOUNTS || sc->mount_bone[slot] < 0)
        return false;
    float p[3] = {sc->mount_ofs[slot][0], sc->mount_ofs[slot][1], sc->mount_ofs[slot][2]};
    if (word_at(0x003D1290u + (uint32_t)body_of(o) * 0x14 + (uint32_t)slot * 4, 1) == 0) {
        int n = slot == o->pod_slot && o->pod_rounds > 0 ? o->pod_rounds % 4 : slot < 5 ? o->ammo[slot] % 4 : 0;
        p[0] += (n & 1) ? -sc->mount_spread[slot][0] * 0.5f : sc->mount_spread[slot][0] * 0.5f;
        p[1] += n < 2 ? sc->mount_spread[slot][1] * 0.5f : -sc->mount_spread[slot][1] * 0.5f;
    }
    return oke_skel_point(sc, &o->motion.cur, sc->mount_bone[slot], p, q);
}

static void muzzle_point(const Oke *o, int slot, float out[3])
{
    float q[3];
    if (muzzle_model(o, slot, q)) {
        to_field(o, q, out);
        return;
    }
    out[0] = o->x;
    out[1] = root_height(o) + o->motion.h;
    out[2] = o->y;
}

/* FUN_08810edc's turn: unit vector `dir` (x, height, y) turns towards `to` by the
 * angle between them, but at most `max` radians. */
static void turn_towards_dir(float dir[3], const float to[3], float max)
{
    float n = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
    if (n < 0.001f)
        return;
    float t[3] = {to[0] / n, to[1] / n, to[2] / n};
    float c = SDL_clamp(dir[0] * t[0] + dir[1] * t[1] + dir[2] * t[2], -1.0f, 1.0f);
    float a = acosf(c);
    if (a < 0.001f)
        return;
    if (a <= max) {
        memcpy(dir, t, sizeof t);
        return;
    }
    /* rotate dir by `max` in the plane of dir and t */
    float p[3] = {t[0] - c * dir[0], t[1] - c * dir[1], t[2] - c * dir[2]};
    float pn = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (pn < 0.0001f)
        return;
    for (int k = 0; k < 3; k++)
        dir[k] = dir[k] * cosf(max) + p[k] / pn * sinf(max);
}

/* Two tables the game fills at start-up (constructors in the module's list, run by
 * gamedata_ctor_words from the user's EBOOT; the file has no bytes for them):
 *   - 0x08cce2c0 (FUN_08855f0c): the spread of each fire setting (Shoot Reticle's b3,
 *     Select and Fire's c; FUN_0884299c stores it at the slot's +0x18): 0.4 and 2.4
 *     degrees for settings 0 and 1, none for 2. Only a slot with none leads its
 *     target (the sight point, export ~40057: +0x18 == 0).
 *   - 0x08cce2d8 (FUN_0885691c, FUN_08856674): for each body (5 words, one a mount)
 *     the most a shot may be turned from its mount towards the sight's point: 0 for
 *     most, 10, 20 or 45 degrees for some. */
#define SHOT_BODIES 37
static float g_fire_spread[3];
static float g_shot_turn[SHOT_BODIES * 5];
static bool g_shot_tables_ok;

static void shot_tables(void)
{
    static bool tried;
    if (tried)
        return;
    tried = true;
    uint32_t sp[4] = {0}, tu[SHOT_BODIES * 5] = {0};
    if (!gamedata_ctor_words(0x00051F0Cu, 0x004CA2C0u, 4, sp) ||
        !gamedata_ctor_words(0x0005291Cu, 0x004CA2D8u, SHOT_BODIES * 5, tu)) {
        SDL_Log("[battle] the shot tables' start-up code wasn't read: shots aim straight at their point");
        return;
    }
    for (int i = 0; i < 3; i++)
        memcpy(&g_fire_spread[i], &sp[i], 4);
    for (int i = 0; i < SHOT_BODIES * 5; i++)
        memcpy(&g_shot_turn[i], &tu[i], 4);
    g_shot_tables_ok = true;
}

static float fire_setting_spread(int k)
{
    shot_tables();
    return g_shot_tables_ok && k >= 0 && k < 3 ? g_fire_spread[k] : 0.0f;
}

/* FUN_08810cd8 with the cone 0 .. `hi` radians: `dir` (unit, field x, height, y)
 * turned off its line by min + rand x (max - min) about a random roll. */
static void cone_turn(Battle *b, float lo, float hi, float dir[3])
{
    float roll = ((float)(int32_t)(rnd(b) << 8) / 2147483648.0f) * 3.14159265f;
    float tilt = lo + rand01(b) * (hi - lo);
    float a[3] = {0.0f, 1.0f, 0.0f};
    if (fabsf(dir[1]) > 0.99f) {
        a[0] = 1.0f;
        a[1] = 0.0f;
    }
    float u[3] = {a[1] * dir[2] - a[2] * dir[1], a[2] * dir[0] - a[0] * dir[2], a[0] * dir[1] - a[1] * dir[0]};
    float ul = vlen3(u);
    for (int k = 0; k < 3; k++)
        u[k] /= ul;
    float w[3] = {dir[1] * u[2] - dir[2] * u[1], dir[2] * u[0] - dir[0] * u[2], dir[0] * u[1] - dir[1] * u[0]};
    float c = cosf(tilt), sn = sinf(tilt);
    for (int k = 0; k < 3; k++)
        dir[k] = dir[k] * c + (u[k] * cosf(roll) + w[k] * sinf(roll)) * sn;
}

/* A gun's shot (CBattleOke::UpdateGameAfter, FUN_08851d30, a weapon that isn't a
 * launcher): it leaves along the mount, not at the target. The muzzle's matrix (the
 * mount bone, FUN_08a6ae3c) points it: by the mount kind (table 0x08bd4fac,
 * FUN_0885669c) along the bone's z axis (4 and 6), its x axis (0, -x for 1), its y
 * axis (2, -y for 3), or turned half round about y (5: -z) (FUN_08810edc by FLT_MAX
 * onto that axis). Then it turns towards the sight's point (+0x40, FUN_0883c3f8;
 * Firing Direction's is a direction) by at most the body's angle for the mount
 * (0x08cce2d8, mostly 0), and the fire setting's spread (+0x18) tilts it at random.
 * False without the skeleton or tables: the caller aims at the point then. */
static bool gun_shot_dir(Oke *o, int slot, const float mz[3], float tx, float ty, float tz, float dir[3])
{
    shot_tables();
    const OkeScripts *sc = o->motion.s;
    int body = body_of(o);
    if (!g_shot_tables_ok || !sc || !o->motion.skel_ok || slot < 0 || slot > 4 || sc->mount_bone[slot] <= 0 ||
        sc->mount_bone[slot] >= sc->n_bones || body < 0 || body >= SHOT_BODIES)
        return false;
    float f[12];
    if (!oke_skel_frame(sc, &o->motion.cur, sc->mount_bone[slot], f))
        return false;
    int kind = word_at(0x003D0FACu + (uint32_t)body * 0x14 + (uint32_t)slot * 4, 6);
    float dm[3];
    switch (kind) {
    case 0: dm[0] = f[0], dm[1] = f[1], dm[2] = f[2]; break;
    case 1: dm[0] = -f[0], dm[1] = -f[1], dm[2] = -f[2]; break;
    case 2: dm[0] = f[3], dm[1] = f[4], dm[2] = f[5]; break;
    case 3: dm[0] = -f[3], dm[1] = -f[4], dm[2] = -f[5]; break;
    case 5: dm[0] = -f[6], dm[1] = -f[7], dm[2] = -f[8]; break;
    default: dm[0] = f[6], dm[1] = f[7], dm[2] = f[8]; break;
    }
    float zero[3] = {0.0f, 0.0f, 0.0f}, a[3], c[3];
    to_field(o, zero, a);
    to_field(o, dm, c);
    for (int i = 0; i < 3; i++)
        dir[i] = c[i] - a[i];
    float l = vlen3(dir);
    if (l < 1e-6f)
        return false;
    for (int i = 0; i < 3; i++)
        dir[i] /= l;
    float limit = g_shot_turn[body * 5 + slot];
    if (limit > 0.0f) {
        float t[3];
        if (o->aiming && o->aim_mode == 3) {
            fire_direction(o, t);
        } else {
            t[0] = tx - mz[0];
            t[1] = (tz >= 0.0f ? tz + ground_at(o->battle, tx, ty) : mz[1]) - mz[1];
            t[2] = ty - mz[2];
        }
        turn_towards_dir(dir, t, limit);
    }
    float spread = fire_setting_spread(o->fire_setting);
    if (spread > 0.0f)
        cone_turn(o->battle, 0.0f, spread, dir);
    return true;
}

bool battle_gun_shot_dir(Oke *o, int slot, float tx, float ty, float tz, float dir[3])
{
    float mz[3];
    muzzle_point(o, slot, mz);
    mz[1] += ground_at(o->battle, o->x, o->y);
    return slot >= 0 && slot < 5 && !is_launcher(o->weapon[slot]) && gun_shot_dir(o, slot, mz, tx, ty, tz, dir);
}

/* `tz`: the aim point's height over the ground there, or a negative value to fly
 * level (along the muzzle's height in the world, so rising ground can stop it). */
static void fire_at(Oke *o, int slot, float tx, float ty, float tz, float speed, int weapon, float spread_max,
                    bool report)
{
    Battle *b = o->battle;
    for (int i = 0; i < MAX_SHOTS; i++)
        if (!b->shots[i].live) {
            float mz[3];
            muzzle_point(o, slot, mz);
            mz[1] += ground_at(b, o->x, o->y); /* in the world, as the model stands on its centre's ground */
            float fx_h = mz[1] - ground_at(b, mz[0], mz[2]); /* over the ground there, for the effects */
            float d = hypotf(tx - mz[0], ty - mz[2]);
            if (d < 1.0f)
                d = 1.0f;
            float spread = ((float)(rnd(b) % 100) - 50.0f) / 50.0f * spread_max;
            float ux = (tx - mz[0]) / d, uy = (ty - mz[2]) / d;
            float c = cosf(spread), s = sinf(spread);
            int bullet = word_at(0x003D157Cu + (uint32_t)weapon * 20, NO_BULLET);
            /* FUN_08811940: speed + rand x the bullet's +0x10 (-20 to -40 for some). */
            if (bullet >= 0 && bullet < NO_BULLET) {
                float jitter = float_at(0x00465C84u + (uint32_t)bullet * 0x34, 0.0f);
                if (jitter < 0.0f && jitter > -1000.0f)
                    speed += (float)(rnd(b) % 10000) / 10000.0f * jitter;
            }
            float falloff = bullet >= 0 && bullet < NO_BULLET
                                ? float_at(0x00465CA0u + (uint32_t)bullet * 0x34, 3.4e38f) /* +0x2c */
                                : 3.4e38f;
            /* +0x28 finite: a ballistic bullet (the bullet update, FUN_088125e0,
             * sets its flag from that alone; with the bullet gravity scale above 1
             * FUN_08811940 makes every bullet ballistic at once). It slows by +0x18
             * a second down to half its base speed (+0xc), falls by +0x30 x the
             * scale a second (Shot.fall), and homes by +0x24 (0 for every bullet). */
            float drag = 0.0f, min_speed = 0.0f, fall = 0.0f;
            float gscale = b->bullet_gravity > 0.0f ? b->bullet_gravity : 1.0f;
            if (bullet >= 0 && bullet < NO_BULLET &&
                (float_at(0x00465C9Cu + (uint32_t)bullet * 0x34, 3.4e38f) < 3.4e38f || gscale > 1.0f)) {
                fall = float_at(0x00465CA4u + (uint32_t)bullet * 0x34, 0.0f) * gscale; /* +0x30 */
                if (!(fall > 0.0f && fall < 100000.0f))
                    fall = 0.0f;
                drag = float_at(0x00465C8Cu + (uint32_t)bullet * 0x34, 0.0f);
                min_speed = float_at(0x00465C80u + (uint32_t)bullet * 0x34, 0.0f) * 0.5f;
                if (!(drag > 0.0f && drag < 1000.0f))
                    drag = 0.0f;
            }
            b->shots[i] = (Shot){true, o->side, mz[0], mz[2], (ux * c - uy * s) * speed,
                                 (ux * s + uy * c) * speed, drag, min_speed, 0.0f, falloff,
                                 weapon_stat(weapon, 0), weapon_stat(weapon, 1), weapon_stat(weapon, 2),
                                 -1, 0, 0.0f, 0.0f, false, o->index,
                                 bullet >= 0 && bullet < NO_BULLET ? bullet : -1, false, mz[1], 0.0f, fall,
                                 0.0f, 0.0f, 0.0f, 0.0f, -1, NO_FLOAT, 0, 0.0f, false, {{0.0f}}, 0, false, 0.0f, 0.0f, 0.0f, 0.0f, false, 0.0f, false, 0u, 0, -1, 0u, {0.0f, 0.0f, 0.0f}};
            b->shots[i].stun = weapon_stat(weapon, 3);
            if (b->shots[i].bullet >= 0) { /* unsplit, a bullet hits with its own row */
                b->shots[i].attack = bullet_own(bullet, 0);
                b->shots[i].heat = bullet_own(bullet, 1);
                b->shots[i].flags = bullet_own(bullet, 2);
                b->shots[i].stun = bullet_own(bullet, 3);
            }
            if (fall > 0.0f && float_at(0x00465C80u + (uint32_t)bullet * 0x34, 1.0f) == 0.0f) {
                /* a falling bullet with no speed (+0xc = 0: Mjolnir's, bullet 24)
                 * leaves the muzzle at rest and drops */
                b->shots[i].vx = b->shots[i].vy = 0.0f;
                speed = 0.0f;
            }
            if (tz >= 0.0f && speed > 0.0f)
                b->shots[i].vz = (tz + ground_at(b, tx, ty) - mz[1]) / (d / speed);
            else if (speed > 0.0f && o->aiming && o->aim_mode == 3) {
                float fd[3];
                fire_direction(o, fd);
                b->shots[i].vx = fd[0] * speed;
                b->shots[i].vz = fd[1] * speed;
                b->shots[i].vy = fd[2] * speed;
            }
            float gd[3];
            bool gd_ok = false;
            if (speed > 0.0f && !is_launcher(weapon) && gun_shot_dir(o, slot, mz, tx, ty, tz, gd)) {
                gd_ok = true;
                b->shots[i].vx = gd[0] * speed;
                b->shots[i].vz = gd[1] * speed;
                b->shots[i].vy = gd[2] * speed;
            }
            if (!(bullet >= 0x14 && bullet <= 0x16)) {
                /* FUN_08811940: the bullet's matrix turned off the aim by its row's
                 * cone (FUN_08810cd8; the shotgun shells 8-10 degrees) */
                Shot *sh = &b->shots[i];
                float v[3] = {sh->vx, sh->vz, sh->vy}, l = vlen3(v);
                if (l > 1e-6f) {
                    for (int k = 0; k < 3; k++)
                        v[k] /= l;
                    cone_jitter(b, bullet, v);
                    sh->vx = v[0] * l;
                    sh->vz = v[1] * l;
                    sh->vy = v[2] * l;
                }
            }
            if (bullet >= 0x14 && bullet <= 0x16) {
                /* The launcher shells' lob (FUN_08811940, bullets 0x14-0x16): the
                 * shell leaves at its base speed (+0xc, no jitter) along the muzzle
                 * turned at most 30 degrees towards the target (FUN_08810edc), plus
                 * 0.5 x +0x30 x the flight time (distance / speed) upwards, so the
                 * fall (+0x30, unscaled here) brings it down on the target. With no
                 * target the lift is half the speed. */
                float v = float_at(0x00465C80u + (uint32_t)bullet * 0x34, speed);
                float g = float_at(0x00465CA4u + (uint32_t)bullet * 0x34, 0.0f);
                Shot *sh = &b->shots[i];
                if (v > 0.0f && v < 10000.0f) {
                    float lift = v * 0.5f;
                    float hz = hypotf(sh->vx, sh->vy);
                    float dir[3] = {hz > 0.0f ? sh->vx / hz : ux, 0.0f, hz > 0.0f ? sh->vy / hz : uy};
                    /* The point is the target OKE's (FUN_0881efcc on the shooter's
                     * target +0x9f78, else +0x9f74: FUN_0883d560), not the reticle's
                     * mark, so a shell aimed by Select and Fire comes down on the body
                     * and can hit it. Firing Direction (state 3 mode 3) has none
                     * (tz < 0 here). The game also drops the target while the aim
                     * state's +0x18 is above 0 (not known what sets it). */
                    float tp[3];
                    Oke *en = tz >= 0.0f ? ENEMY(o) : NULL;
                    if (en && aim_target_point(b, (int)(en - b->oke), o->sight_part, tp)) {
                        float t[3] = {tp[0] - mz[0], tp[1] - mz[1], tp[2] - mz[2]};
                        float dist = sqrtf(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
                        if (dist > 0.001f) {
                            turn_towards_dir(dir, t, 30.0f * DEG);
                            lift = 0.5f * g * (dist / v);
                        }
                    }
                    cone_jitter(b, bullet, dir); /* the shells' 8 degrees (FUN_08810cd8) */
                    sh->vx = dir[0] * v;
                    sh->vz = dir[1] * v + lift;
                    sh->vy = dir[2] * v;
                }
            }
            int disp = word_at(0x003D1580u + (uint32_t)weapon * 20, NO_DISPENSER);
            if (disp != NO_DISPENSER && disp >= 0 && disp < 32) {
                /* CBattleDispenser's launch (FUN_08815948): a velocity of +0x2c x
                 * the muzzle direction, in units per frame, and +0x14 volleys. An
                 * aerial mine (+0x18 = 14) rises 30-50 above the muzzle. */
                uint32_t e = 0x003C78DCu + (uint32_t)disp * 0x34;
                float v = float_at(e + 0x2c, 2.5f) * 30.0f;
                Shot *m = &b->shots[i];
                /* FUN_08851d30 hands the launch the same muzzle matrix as a gun's shot
                 * (gun_shot_dir: the mount's axis, turned towards the sight by the
                 * body's limit, the fire setting's spread), and FUN_08815948 throws
                 * the mine along its third row (+0x20) in 3D, so the launcher's aim
                 * pitch sends it up or down and the mines of a volley spread. Without
                 * the skeleton: level, at the target. */
                float md[3] = {ux, 0.0f, uy};
                if (gd_ok)
                    memcpy(md, gd, sizeof md); /* the one matrix, its spread drawn once */
                else if (!gun_shot_dir(o, slot, mz, tx, ty, tz, md)) {
                    md[0] = ux;
                    md[1] = 0.0f;
                    md[2] = uy;
                }
                m->vx = md[0] * v;
                m->vy = md[2] * v;
                m->drag = m->min_speed = m->fall = 0.0f;
                m->mine = disp;
                m->mine_id = b->mine_next++;
                m->rounds = word_at(e + 0x14, 0);
                m->hover = word_at(e + 0x18, 13) == 14;
                /* A ground mine is thrown from the muzzle and falls (state 0,
                 * ground_mine_tick). An aerial one climbs to the muzzle's height + 30
                 * to 50 (FUN_08815948: +0xd0 = 30 + rand x 20 over the muzzle) and
                 * holds there; its climb caps the upward speed at 0.5 a frame. */
                m->vz = md[1] * v;
                m->mstate = 0;
                m->jumped = false;
                m->push_x = m->push_y = m->push_z = 0.0f;
                m->hover_z = mz[1] + 30.0f + (float)(rnd(b) % 10000) / 10000.0f * 20.0f;
                m->hovering = false;
                memset(m->mine_ax, 0, sizeof m->mine_ax); /* FUN_08b53118: not turned, however it is thrown */
                m->mine_ax[0][0] = m->mine_ax[1][1] = m->mine_ax[2][2] = 1.0f;
            }
            {
                Shot *sh = &b->shots[i];
                float pos[3] = {mz[0], mz[1], mz[2]}, dir[3] = {sh->vx, sh->vz, sh->vy};
                float l = vlen3(dir);
                for (int k = 0; k < 3 && l > 1e-6f; k++)
                    dir[k] /= l;
                /* FUN_08851d30 hands FUN_08811940 the OKE's target (FUN_0883d560: the
                 * fire chip's lock, +0x9f78, else the searched enemy, +0x9f74), whatever
                 * chip fired; a launcher shot with Firing Direction (sight mode 3) or a
                 * held sight (+0x18 > 0) gets none. */
                Oke *cur = current_target(o);
                int tgt = cur ? cur->index : -1;
                if (is_launcher(weapon) && (o->aim_mode == 3 || o->sight_hold > 0.0f))
                    tgt = -1;
                sh->target_part = o->sight_part; /* +0x9f80 (FUN_08851d30: the 7th argument) */
                flight_setup(b, sh, bullet, tgt, pos, dir);
            }
            if (report) {
                /* the report and the flash along the muzzle's aim (FUN_0884cc40) */
                emit(b, shot_se(weapon), mz[0], mz[2]);
                float dir[3] = {b->shots[i].vx, b->shots[i].vz, b->shots[i].vy};
                add_fx_dir(b, muzzle_fx(weapon), mz[0], fx_h, mz[2], dir);
                /* and, with an effect, a white light on the shooter's own model for the
                 * effect's length (FUN_0884cc40 -> FUN_08b1837c on +0xf0) */
                if (muzzle_fx(weapon) >= 0)
                    b->fx[(b->fx_next - 1) % MAX_FX].light_oke = o->index + 1;
            }
            o->shots_fired++;
            return;
        }
}

/* Select and Fire / Firing Direction (FUN_08845038 / FUN_088452c8): slot 0 means
 * the current weapon, 1-5 that slot. The weapon's script (0x2a + slot,
 * SCRIPT_ID_WEAPON_1..5) aims, and its 0x20b command pulls the trigger
 * (FUN_08848a68); `count` shots go out (+0xa308, FUN_0884299c). */
static int pick_weapon(const Oke *o, int slot)
{
    if (slot > 0)
        return slot <= 5 ? slot - 1 : -1;
    return o->readied; /* FUN_0883fbb0: the weapon Start Reticle readied */
}

#define FIRE_SETTING_ADD 0x003CDBC4u /* 0x08bd1bc4: +0x14 by fire setting (2, 0, 8) */

/* FUN_0884299c: the fire chip's setting goes to the slot (+0xa32c, the wait's factor)
 * and its 0x08bd1bc4 entry to the OKE's +0x14, which the weapon scripts' modifier-1
 * commands add to their frames. Only settings 0-2 have an entry (3 reads past the
 * table), so others add 0 here. */
static void set_fire_setting(Oke *o, int k)
{
    o->fire_setting = k;
    o->motion.mod_add[1] = k >= 0 && k < 3 ? word_at(FIRE_SETTING_ADD + 4u * (uint32_t)k, 0) : 0;
}

/* What a fire chip is refused for (FUN_0883fbb0, then FUN_08843ba8): 0x11 no weapon
 * readied, 5 hit or down (scripts 0x57-0x60), 7 the frames after a hard landing, 8 the
 * mount broken off, 9 no rounds. While the main layer plays an exclusive script (type 2:
 * a dash, attack, defense or special move) the chip first halts everything, as Halt
 * Action 0 does, and is refused (0x12) only when that is (off the ground). 0: go on. */
static int fire_refusal(Oke *o, int slot)
{
    int w = pick_weapon(o, slot), sc = main_script(o);
    if (w < 0)
        return 0x11;
    if (reacting(o))
        return 5;
    if (o->motion.landing)
        return 7;
    if (weapon_lost(o, w))
        return 8;
    if (o->weapon[w] <= 0 || o->ammo[w] < 1)
        return 9;
    if (o->motion.s && script_type(sc) == 2 && do_halt_action(&o->base, 0) != 0)
        return 0x12;
    return 0;
}

/* FUN_0884299c, once nothing refuses the chip: `setting` and the rounds go to the slot
 * only when the fire script starts. */
static void start_fire(Oke *o, int slot, int count, int setting)
{
    int w = pick_weapon(o, slot);
    /* The fire script (type 1) plays in the weapon layer (FUN_0883ed94 ->
     * FUN_088433cc), so a walk or turn on the main layer goes on: the OKE can walk
     * and shoot. Asking for the fire script that plays and hasn't finished changes
     * nothing (FUN_088433cc returns 0, so FUN_0884299c skips the slot's settings). */
    bool scripted = o->motion.s && o->motion.s->count[0x2a + w] > 0;
    if (scripted && o->motion.wscript == 0x2a + w && !oke_motion_weapon_done(&o->motion))
        return;
    o->firing = w;
    o->burst_left = count > 0 ? count : 1;
    o->armed = true;
    o->pod_rounds = 0;
    if (scripted) {
        oke_motion_start_weapon(&o->motion, 0x2a + w);
        o->motion.loop_count = -1; /* *(oke + 0x20) = -1 in the chip handlers */
        o->armed = false;
    }
    o->lead_ok = fire_setting_spread(setting) == 0.0f; /* +0xa318 */
    set_fire_setting(o, setting);
}

/* FUN_0883bf74 / _bfd0 / _c034: the fire control goes to state 3 in that mode.
 * The chip's setting (start_fire) indexes the per-shot table at 0x08cce2c0 (FUN_0884299c;
 * filled at start-up by FUN_08855f0c: 0.4 and 2.4 degrees for settings 0 and 1, 0 for
 * 2); only a 0 entry lets the shot lead. Before 2026-12-20 the port read the table as the file holds it
 * and took settings 0, 1 and 4 as leading. */
static void aim_as(Oke *o, int mode, int which)
{
    /* the chip's own weapon (1-5; 0 = the readied one) goes to the sight (FUN_0883af30):
     * a script the sight doesn't hold yet sets +0x14 and the snap flag (+0x8), so the
     * next sight frame puts the mark straight on its point (FUN_0884a4d8) and the
     * mounts take their goal at once (FUN_088509bc). With none held, the sight takes
     * the readied weapon's (+0x14 = +0x10), without a snap. PPSSPP (Windows,
     * 2026-12-21: a pad-held Shoot Reticle with Avalanche, weapon 3): the mark sits on
     * the flyer from the first sight frame; before, the port's mark eased in from
     * where the sight had left it (20 a frame per axis, about 5 frames). */
    if (which >= 1 && which <= 5 && o->sight_script != 0x2f + which - 1) {
        o->sight_script = 0x2f + which - 1;
        o->aim_snap = true;
    }
    if (o->sight_script == -1 && o->readied >= 0)
        o->sight_script = 0x2f + o->readied;
    o->aiming = true;
    o->aim_mode = mode;
}

/* FUN_0883b1d0: the weapon put away, the fire control reset (state 0, mode 0) and the
 * sight back to straight ahead (FUN_0883ada0), the weapon layer dropped (FUN_088434a8). */
/* The height of the OKE's place (+0x60, FUN_0883b3e8 / FUN_0881efcc measure the sight
 * from it): the ground under its centre plus its leap or flight height. PPSSPP
 * (Windows, 2026-12-20): the sight's point sits at a flyer's altitude (body 25 at 17.4,
 * 27 at 21.9), not on the ground. */
static float place_height(const Oke *o)
{
    return ground_at(o->battle, o->x, o->y) + o->motion.h;
}

/* FUN_0883b3e8: a point along the sight keeps its pitch within 89.5 degrees. */
float battle_sight_pitch(float pitch)
{
    return SDL_clamp(pitch, -89.5f, 89.5f);
}

/* FUN_0883b3e8: the point at the sight's own angles and distance (x, world height, y). */
void battle_sight_point(const Oke *o, float out[3])
{
    float d[3];
    body_direction(o, o->sight_yaw, battle_sight_pitch(o->sight_pitch), d);
    out[0] = o->x + d[0] * o->sight_dist;
    out[1] = place_height(o) + d[1] * o->sight_dist;
    out[2] = o->y + d[2] * o->sight_dist;
}

/* FUN_0883c5a4 (for CIndicatorMarker's draw, FUN_089063f0): 0 while no weapon is
 * asked for (+0x10, FUN_0883c530). Bit 0: the sight's own point, FUN_0883b3e8 with the
 * sight's angles (+0x50, the pitch +0x54) at its distance (+0x1c) from the OKE's place
 * (+0x60; the port takes the ground under its centre, as for the mark), not the eased
 * mark. Bit 1, while the sight holds an aim script (+0x14, FUN_0883ae00: the port takes
 * the weapon layer playing an aim or fire script, 0x2a-0x33) for a weapon that isn't a
 * launcher (FUN_08842950): the slot's muzzle (+0x30) plus a direction times the
 * muzzle's distance to that point. The direction is the muzzle bone's z axis (+0x20)
 * for mount kind 6 (table 0x08bd4fac, FUN_0885669c, 5 words a body); kinds 0-5
 * (FUN_0883b73c) turn the OKE's own forward axis instead: 0 by -90 degrees about its up
 * axis, 1 by +90, 2 by -90 about its side axis, 3 by +90, 4 not at all, 5 by 180. The
 * port reads 2 as up and 3 as down (the flyers 25 and 27 have kind 3 on their slot 3
 * bomb bays), 0 as right and 1 as left (only bodies 37 and 38, kind 1): the rotation's
 * sense is inferred, not read from the VFPU code. */
bool battle_gun_sight(const Oke *o, float sight[3], bool *dot_on, float dot[3])
{
    *dot_on = false;
    if (o->readied < 0 || !oke_alive(o))
        return false;
    float g = ground_at(o->battle, o->x, o->y);
    battle_sight_point(o, sight);
    int ws = o->motion.wscript, slot = o->readied;
    const OkeScripts *sc = o->motion.s;
    if (ws < 0x2a || ws > 0x33 || slot > 4 || is_launcher(o->weapon[slot]) || !sc || !o->motion.skel_ok ||
        sc->mount_bone[slot] <= 0 || sc->mount_bone[slot] >= sc->n_bones)
        return true;
    float mz[3], dm[3], f[12];
    int kind = word_at(0x003D0FACu + (uint32_t)body_of(o) * 0x14 + (uint32_t)slot * 4, 6);
    if (kind == 6) {
        if (!oke_skel_frame(sc, &o->motion.cur, sc->mount_bone[slot], f))
            return true;
        dm[0] = f[6], dm[1] = f[7], dm[2] = f[8];
    } else {
        static const float k[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        if (kind < 0 || kind > 5)
            return true;
        dm[0] = k[kind][0], dm[1] = k[kind][1], dm[2] = k[kind][2];
    }
    float zero[3] = {0.0f, 0.0f, 0.0f}, a[3], c[3], dir[3];
    to_field(o, zero, a);
    to_field(o, dm, c);
    for (int i = 0; i < 3; i++)
        dir[i] = c[i] - a[i];
    muzzle_point(o, slot, mz);
    mz[1] += g; /* the model's heights are over the ground under the OKE */
    float dx = sight[0] - mz[0], dy = sight[1] - mz[1], dz = sight[2] - mz[2];
    float dist = sqrtf(dx * dx + dy * dy + dz * dz);
    for (int i = 0; i < 3; i++)
        dot[i] = mz[i] + dir[i] * dist;
    *dot_on = true;
    return true;
}

/* FUN_0883ada0 (the sight's constructor FUN_0883bdec and its reset FUN_0883b1d0):
 * the mark (+0x70) goes to (0, 0, 0), the world's origin: the middle of the field
 * at height 0. The mounts aim at it on the frame a weapon is readied (FUN_0883c298
 * takes the point before the sight first moves the mark; PPSSPP: Ferdiad's launcher
 * yaw goes to its 30 degree limit and the torso turns 3.6 degrees away on that frame). */
static void sight_mark_clear(Oke *o)
{
    o->mark_x = o->mark_y = FIELD * 0.5f;
    o->mark_z = 0.0f;
    /* FUN_0883ada0 zeroes the second mark (+0x80) with the first */
    o->mark2[0] = o->mark2[2] = FIELD * 0.5f;
    o->mark2[1] = 0.0f;
}

static void sight_reset(Oke *o)
{
    o->readied = -1;
    o->sight_script = -1; /* FUN_0883bdec */
    o->aiming = false;
    o->aim_mode = 0;
    o->sight_yaw = o->sight_goal = o->sight_goal_prev = o->sight_step = o->sight_bonus = 0.0f;
    o->sight_pitch = o->pitch_goal = o->pitch_goal_prev = o->pitch_step = o->pitch_bonus = 0.0f;
    o->mark_bonus = 0.0f;
    sight_mark_clear(o);
    oke_motion_clear_weapon(&o->motion);
}

/* The fire control's frame (FUN_0884a8d4), state 3 (a fire chip's): once the fire is
 * finished (CBattleOke vtable 0x08c8f1ac +0x44, FUN_0884421c: the state isn't 1 and
 * the weapon layer plays no fire script 0x2a-0x2e, FUN_0884cee8 category 4) the state
 * goes to 2 and the mode to 0; after Select and Fire or Firing Direction (mode 2 / 3)
 * the weapon layer is dropped and the state goes to 0 (FUN_088434a8), or, with no
 * weapon readied (+0x10 = -1, FUN_0883c530), the whole sight is reset (FUN_0883b1d0).
 * The port's `aiming` is state 3, so it ends here: the gun drops (FUN_088509bc: +0xb10c
 * = 0 outside state 3) and comes up again with the next fire chip (gap 2: body 27's
 * second burst fired 4 frames before PPSSPP's, the port's gun staying up). */
static void fire_control_frame(Oke *o)
{
    int ws = o->motion.wscript;
    if (!o->aiming || (ws >= 0x2a && ws <= 0x2e))
        return;
    int mode = o->aim_mode;
    o->aiming = false;
    o->aim_mode = 0;
    if (mode == 2 || mode == 3) {
        if (o->readied < 0)
            sight_reset(o);
        else
            oke_motion_clear_weapon(&o->motion);
    }
}

/* Start Reticle (FUN_088481b0 -> FUN_0883be40): 0-4 readies that weapon (8 if it
 * has broken off, 9 if the slot is empty, FUN_08843bf8), 5 puts it away and resets
 * the sight (FUN_0883b1d0), 6 readies the next usable one after the current
 * (FUN_0883b084), putting it away after the last. */
static int t_start_reticle(PgChipTarget *t, int which)
{
    Oke *o = O(t);
    if (which == 6) {
        int i = o->readied;
        do
            i = i < 0 ? 0 : i + 1;
        while (i < 5 && (o->weapon[i] <= 0 || weapon_lost(o, i)));
        which = i < 5 ? i : 5;
    }
    if (which == 5 || which < 0 || which > 4) {
        sight_reset(o);
        return 0;
    }
    if (reacting(o))
        return 0x10;
    if (weapon_lost(o, which))
        return 8;
    if (o->weapon[which] <= 0)
        return 9;
    o->readied = which;
    return 0;
}

/* FUN_0883c0d4, shared by Move Reticle and Counter-Type Reticle: the sight's goals
 * become yaw / 100 degrees (kept to +-180) and pitch / 100 (+-90, up positive), added
 * to where it points now when `rel` is 1, and the tracker is held off for 2 seconds. */
static void sight_to(Oke *o, int rel, int yaw, int pitch)
{
    float g = SDL_clamp((float)yaw * 0.01f, -180.0f, 180.0f);
    float p = SDL_clamp((float)pitch * 0.01f, -90.0f, 90.0f);
    if (rel == 1) {
        g = wrap180(g + o->sight_yaw);
        p = SDL_clamp(p + o->sight_pitch, -90.0f, 90.0f);
    }
    o->sight_goal = g;
    o->pitch_goal = p;
    o->sight_hold = 2.0f;
}

/* Move Reticle (FUN_088481d8 -> FUN_0883c0d4): needs a readied weapon; ignored
 * while firing in mode 2 or 3; Move Reticle's angle is unsigned, above 180 degrees
 * it wraps negative. */
static int t_move_reticle(PgChipTarget *t, int rel, int yaw, int pitch)
{
    Oke *o = O(t);
    if (o->readied < 0)
        return 0x11;
    if (o->aiming && (o->aim_mode == 2 || o->aim_mode == 3))
        return 0;
    int v = yaw & 0xffff;
    if (v > 18000)
        v -= 36000;
    sight_to(o, rel, v, pitch);
    return 0;
}

/* Shoot Reticle (FUN_08848288): fires weapon b2 (0: the readied one, which there must
 * be in any case) b4 times at the sight's mark, mode 1; b3 is the spread setting. */
static int t_shoot_reticle(PgChipTarget *t, int which, int spread, int count, int one)
{
    (void)one;
    Oke *o = O(t);
    if (o->readied < 0)
        return 0x11;
    int res = fire_refusal(o, which);
    if (res)
        return res;
    aim_as(o, 1, which);
    start_fire(o, which, count, spread);
    return 0;
}

static Oke *search_oke(Oke *o, PgChipRange r, int skip_side, int kind, int how);

/* Select and Fire (FUN_08845038): the nearest OKE of the other team in the range
 * (FUN_08841bd8), any kind, 0xd without one; asked after the weapon. */
static int t_select_fire(PgChipTarget *t, PgChipRange r, int a, int b, int c, int one)
{
    (void)one;
    Oke *o = O(t);
    int res = fire_refusal(o, a);
    if (res)
        return res;
    Oke *e = search_oke(o, r, o->side, 5, 0);
    if (!e)
        return 0xd;
    aim_as(o, 2, a); /* FUN_0883bfd0 */
    start_fire(o, a, b, c);
    o->attack_target = e->index; /* +0x9f78; the lock stays */
    return 0;
}

/* Firing Direction (FUN_088452c8): b2 x 2 degrees round from the body's front,
 * clockwise, and b3 x 2 up (signed; FUN_089fc4d4 doubles). FUN_08841ab8 turns the body's
 * matrix by the two once, here: the direction (+0x40) then stays put in the world while
 * the body turns. (Until 2026-12-27 the port took b3 for the turn and ignored b2, so
 * a chip set to fire upwards fired to the side.) */
static int t_firing_direction(PgChipTarget *t, int b2, int b3, int b4, int b5, int one)
{
    (void)one;
    Oke *o = O(t);
    int res = fire_refusal(o, b4);
    if (res)
        return res;
    aim_as(o, 3, b4);
    start_fire(o, b4, b5, 0);
    o->aim_angle = wrap180(o->heading + (float)b2 * 2.0f);
    o->aim_pitch = (float)b3 * 2.0f;
    if (tilted(o)) { /* kept as the direction in the world */
        float d[3];
        body_direction(o, (float)b2 * 2.0f, (float)b3 * 2.0f, d);
        o->aim_angle = atan2f(d[0], -d[2]) / DEG;
        o->aim_pitch = atan2f(d[1], hypotf(d[0], d[2])) / DEG;
    }
    return 0;
}

/* Firing Direction's direction in the field (x, height, y). */
static void fire_direction(const Oke *o, float out[3])
{
    float h = o->aim_angle * DEG, p = o->aim_pitch * DEG;
    out[0] = sinf(h) * cosf(p);
    out[1] = sinf(p);
    out[2] = -cosf(h) * cosf(p);
}

/* The end of CBattleOke::UpdateGameAfter (FUN_08851d30): the OKE's place (+0x70: x,
 * its ground and leap or flight height, y) goes into a ring of 10 (+0xaf90, index
 * +0xb0f0, zeros at the start), and the velocity the lead uses (+0xaf80, read by
 * FUN_0883f648) is the 9 steps between them summed / 9 x 30 x the factor of its main
 * script (0x08bd1a28, indexed by FUN_0883eff4: 0x5b while knocked down): 1 walking,
 * 0.3-0.5 in the hit reactions (0x0f-0x24), 0.1 or 0 in others. Before 2026-12-20
 * the port led by the last frame's move x 30 (a Windows recording, body 27: shot 5
 * left 0.43 degrees off PPSSPP's while the target slid after a hit). The port runs it
 * for every OKE before any sight of the frame (battle_sim_step), which sees the place
 * as the last frame left it, as the game's sight does. */
static void lead_velocity_frame(Oke *o)
{
    float *slot = o->place_ring[o->ring_i];
    slot[0] = o->x;
    slot[1] = place_height(o);
    slot[2] = o->y;
    o->ring_i = (o->ring_i + 1) % 10;
    int sc = o->down_left > 0.0f ? 0x5b : o->motion.script;
    float k = sc >= 0 && sc < 0x61 ? float_at(0x003CDA28u + (uint32_t)sc * 4, 1.0f) : 1.0f;
    if (!(k >= 0.0f && k < 100.0f))
        k = 1.0f;
    for (int c = 0; c < 3; c++) {
        float sum = 0.0f;
        /* the game sums the steps one by one (FUN_08851d30) */
        for (int i = 0, j = o->ring_i; i < 9; i++, j = (j + 1) % 10)
            sum += o->place_ring[(j + 1) % 10][c] - o->place_ring[j][c];
        o->lead_v[c] = sum * (1.0f / 9.0f) * (k * 30.0f);
    }
}

void battle_lead_velocity_frame(Oke *o) { lead_velocity_frame(o); }

/* FUN_0881efcc -> FUN_0883e2c4: the point the sight aims at, in the world (x,
 * height, y): the centre of the target's BODYBONE boxes, or of its sight location's
 * mount (aim_target_point), x and y as well as the height. Before 2026-12-20 the port
 * took x and y from the target's place: a Windows recording (body 27, frame 34) had
 * the sight point 0.255 off PPSSPP's, which turned the gun mount 0.089 degrees away
 * and moved the first hit. With a bullet speed the point moves on by the target's
 * velocity (FUN_0883f648) over the flight time, the 3D distance from slot `slot`'s
 * muzzle (+0x30) / speed (one pass), and stays above the ground there
 * (FUN_08840018). The velocity is the averaged one (lead_velocity_frame). */
static void aim_point(const Oke *o, const Oke *e, int slot, float speed, float out[3])
{
    Battle *b = o->battle;
    if (!aim_target_point(b, e->index, o->sight_part, out)) {
        out[0] = e->x;
        out[1] = root_height(e) + e->motion.h + ground_at(b, e->x, e->y);
        out[2] = e->y;
    }
    if (speed > 0.0f) {
        float mz[3];
        muzzle_point(o, slot >= 0 && slot < 5 ? slot : 0, mz);
        mz[1] += ground_at(b, o->x, o->y);
        float t = sqrtf((out[0] - mz[0]) * (out[0] - mz[0]) + (out[1] - mz[1]) * (out[1] - mz[1]) +
                        (out[2] - mz[2]) * (out[2] - mz[2])) / speed;
        out[0] += e->lead_v[0] * t;
        out[1] += e->lead_v[1] * t;
        out[2] += e->lead_v[2] * t;
        out[1] = fmaxf(out[1], ground_at(b, out[0], out[2]));
    }
}

/* One 30 Hz frame of the gun sight. FUN_0883baa4 aims at the locked target's
 * body (lead only applies to the reticle chips, mode 1: not used here) and gives
 * the distance, 200 without a lock; FUN_0884a1c8 turns the sight half the way per
 * frame, at most 30 degrees (body table +0x50), with up to 50% extra while it keeps
 * turning the same way; FUN_0883b300 / FUN_0883b214 keep it within a turn. */
static void sight_tick(Oke *o)
{
    Oke *e = lock_of(o) ? lock_of(o) : ENEMY(o); /* FUN_0883baa4 reads the lock (FUN_0883d540) */
    o->vel_x = (o->x - o->last_x) * 30.0f;
    o->vel_y = (o->y - o->last_y) * 30.0f;
    o->last_x = o->x;
    o->last_y = o->y;
    /* FUN_0884a8d4: the tracker, the sight's turn (FUN_0884a1c8) and the mark
     * (FUN_0884a4d8) run only while the sight holds an aim script (+0x14,
     * FUN_0883ae00) or a weapon is asked for (+0x10, FUN_0883c530); +0x14 is set by
     * Start Reticle's aim script or a fire chip's slot (FUN_0883af30), which the
     * port has as `readied` / `firing`. Until then the mark stays where the sight
     * left it (the world's origin at first, FUN_0883bdec / FUN_0883ada0). */
    if (o->readied < 0 && o->firing < 0)
        return;
    bool tracking = o->locked && oke_alive(e);
    if (tracking) {
        /* Shoot Reticle with the gun fully raised leads the target. */
        float speed = 0.0f;
        if (o->aiming && o->aim_mode == 1 && o->gun_raise >= 1.0f && o->lead_ok)
            speed = weapon_speed(o->weapon[o->firing >= 0 ? o->firing : o->readied]);
        float tp[3];
        aim_point(o, e, o->firing >= 0 ? o->firing : o->readied, speed, tp);
        /* FUN_0881efcc's point is in 3D: the angles (FUN_0887f530) and the distance
         * are taken from the OKE's own point (+0x60): the ground under its centre,
         * raised by its leap or flight height (a flyer's, PPSSPP 2026-12-20). */
        float tx = tp[0], ty = tp[2], th = tp[1];
        float base = place_height(o);
        float hd = hypotf(tx - o->x, ty - o->y);
        o->sight_dist = hypotf(hd, th - base);
        if (o->sight_hold > 0.0f) {
            o->sight_hold -= 1.0f / 30.0f;
        } else {
            o->sight_goal_prev = o->sight_goal;
            o->pitch_goal_prev = o->pitch_goal;
            body_angles(o, tx, th, ty, &o->sight_goal, &o->pitch_goal);
        }
    } else {
        /* FUN_0883baa4 without a target: 200, the angles' goals left as they are */
        o->sight_hold = 0.0f;
        o->sight_dist = 200.0f;
    }
    float goal = o->sight_goal;
    if (tracking && o->sight_hold <= 0.0f) /* one frame ahead */
        goal += wrap180(o->sight_goal - o->sight_goal_prev);
    float best = goal;
    for (int k = -1; k <= 1; k += 2)
        if (fabsf(goal + 360.0f * k - o->sight_yaw) < fabsf(best - o->sight_yaw))
            best = goal + 360.0f * k;
    goal = best;
    float limit = o->aim_speed > 0.0f ? o->aim_speed : 30.0f;
    float step = (goal - o->sight_yaw) * 0.5f;
    if (step > limit) step = limit;
    if (step < -limit) step = -limit;
    if (fabsf(step) < 0.0017453292f) {
        o->sight_yaw = goal;
        o->sight_step = 0.0f;
        o->sight_bonus = 0.0f;
    } else {
        if (o->sight_step * step > 0.0f) {
            o->sight_bonus = o->sight_bonus + 0.05f > 0.5f ? 0.5f : o->sight_bonus + 0.05f;
            step += (goal - o->sight_yaw) * o->sight_bonus;
        } else {
            o->sight_bonus = 0.0f;
        }
        o->sight_yaw += step;
        o->sight_step = step;
    }
    o->sight_yaw = wrap180(o->sight_yaw);

    /* FUN_0884a1c8's second half: the pitch eases the same way, but its momentum test
     * multiplies by the YAW's step of this frame (+0x68, just written above), not the
     * pitch's own (+0x6c, stored but never read): the pitch gains the extra only while
     * the yaw turns the same way. PPSSPP (Windows, Avalanche at a flyer straight
     * ahead, yaw step 0): the pitch's first step under the lead is exactly the 30
     * degree limit and the next ones exactly half the gap. Until 2026-12-21 the port
     * read the pitch's own step (taking the export for a slip), so its pitch overshot
     * by up to half the gap on top of the limit, the mark ran up and back towards the
     * shooter and the mount aimed higher sooner. The pitch itself goes up to 90 degrees; the
     * points taken along it stop at 89.5 (battle_sight_pitch). */
    float pgoal = o->pitch_goal;
    if (tracking && o->sight_hold <= 0.0f)
        pgoal += o->pitch_goal - o->pitch_goal_prev;
    float pstep = SDL_clamp((pgoal - o->sight_pitch) * 0.5f, -limit, limit);
    if (fabsf(pstep) < 0.0017453292f) {
        o->sight_pitch = pgoal;
        o->pitch_step = o->pitch_bonus = 0.0f;
    } else {
        if (o->sight_step * pstep > 0.0f) {
            o->pitch_bonus = o->pitch_bonus + 0.05f > 0.5f ? 0.5f : o->pitch_bonus + 0.05f;
            pstep += (pgoal - o->sight_pitch) * o->pitch_bonus;
        } else {
            o->pitch_bonus = 0.0f;
        }
        o->sight_pitch += pstep;
        o->pitch_step = pstep;
    }
    o->sight_pitch = SDL_clamp(o->sight_pitch, -90.0f, 90.0f); /* FUN_0883b214 */

    /* FUN_0884a4d8: the HUD mark follows the aim point at (0.5 + momentum) of the
     * way, at most 20 units a frame per axis (body table +0x54). While the sight's
     * pitch is held (+0x4, set by the mount loop when the mount can't pitch to the
     * point) the mark's point keeps the held pitch (+0x20), else +0x20 takes the
     * sight's pitch; the second mark (+0x80) follows the point at the sight's own
     * angles the same way (FUN_0883b3e8 for both). PPSSPP (Windows, 2026-12-21,
     * Avalanche at a flyer from bodies 7 and 16, whose backward mounts can't pitch to
     * it): once the gun was up and the lead lifted the point, the mark ran away along
     * the held pitch, 20 a frame across the ground, while the port's climbed
     * straight up; body 16's launch then turned up instead of down. */
    if (!o->pitch_held)
        o->held_pitch = o->sight_pitch;
    float pt[2][3];
    for (int k = 0; k < 2; k++) {
        float d[3];
        body_direction(o, o->sight_yaw, battle_sight_pitch(k == 0 ? o->held_pitch : o->sight_pitch), d);
        pt[k][0] = o->x + d[0] * o->sight_dist;
        pt[k][1] = o->y + d[2] * o->sight_dist;
        pt[k][2] = place_height(o) + d[1] * o->sight_dist;
    }
    /* FUN_0884a4d8: with the sight's snap flag set (+0x8: a new aim script this
     * frame, FUN_0883ae20) the marks jump to their points (PPSSPP: from the world's
     * origin to 200 ahead on Start Reticle's first sight frame) */
    if (o->aim_snap) {
        o->mark_x = pt[0][0], o->mark_y = pt[0][1], o->mark_z = pt[0][2];
        o->mark2[0] = pt[1][0], o->mark2[2] = pt[1][1], o->mark2[1] = pt[1][2];
        return;
    }
    float d[3] = {pt[0][0] - o->mark_x, pt[0][1] - o->mark_y, pt[0][2] - o->mark_z};
    float d2[3] = {pt[1][0] - o->mark2[0], pt[1][1] - o->mark2[2], pt[1][2] - o->mark2[1]}, f;
    if (sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) < 1.0f) {
        o->mark_bonus = 0.0f;
        f = 0.5f;
    } else {
        o->mark_bonus = o->mark_bonus + 0.05f > 0.5f ? 0.5f : o->mark_bonus + 0.05f;
        f = o->mark_bonus + 0.5f;
    }
    float ml = o->mark_speed > 0.0f ? o->mark_speed : 20.0f;
    for (int k = 0; k < 3; k++) {
        d[k] = SDL_clamp(d[k] * f, -ml, ml);
        d2[k] = SDL_clamp(d2[k] * (o->mark_bonus + 0.5f), -ml, ml);
    }
    o->mark_x += d[0];
    o->mark_y += d[1];
    o->mark_z += d[2];
    o->mark2[0] += d2[0];
    o->mark2[2] += d2[1];
    o->mark2[1] += d2[2];
}

/* The wait between a weapon's shots, FUN_0884299c's +0xa31c (FUN_088426c0) times the
 * fire setting's factor (FUN_0883a448: the table at 0x08bd1800, 1.0 / 0.8 / 1.6 /
 * 2.0 for settings 0-3): the weapon's frames (0x08bd5a34, 20 bytes a weapon) / 30
 * x the body's rate (+0x2c of the body table, percent, FUN_089ed8d0) x 0.7 with one
 * running option of part 8 (0.4 with two, FUN_08842760). */
#define WEAPON_INTERVAL 0x003D1A34u /* 0x08bd5a34 */
#define FIRE_SETTING_RATE 0x003CD800u /* 0x08bd1800 */
static float shot_interval(const Oke *o, int w)
{
    int id = o->weapon[w];
    float frames = (float)word_at(WEAPON_INTERVAL + (uint32_t)id * 20, 0);
    float body = (float)word_at(BODY_TABLE + (uint32_t)body_of(o) * 0x68 + 0x2c, 100);
    int n8 = 0;
    for (int i = 0; i < OKE_OPTIONS; i++)
        n8 += o->option_id[i] == 8 && o->option_left[i] > 0.0f;
    float opt = n8 == 0 ? 1.0f : n8 == 1 ? 0.7f : 0.4f;
    int k = o->fire_setting >= 0 && o->fire_setting < 4 ? o->fire_setting : 0;
    float set = float_at(FIRE_SETTING_RATE + 4u * (uint32_t)k, 1.0f);
    return frames * (1.0f / 30.0f) * (body / 100.0f) * opt * set;
}

/* FUN_0883a3e8 every frame for each slot with ammunition: the wait runs down; a
 * slot may shoot this frame only if its wait was already 0 when the frame began. */
static void weapon_cool_step(Oke *o, float dt, bool ready[5])
{
    for (int w = 0; w < 5; w++) {
        ready[w] = false;
        if (o->ammo[w] <= 0)
            continue;
        ready[w] = o->weapon_cool[w] == 0.0f;
        o->weapon_cool[w] -= dt;
        if (o->weapon_cool[w] < 1e-5f)
            o->weapon_cool[w] = 0.0f;
    }
}

/* Ability 9 (0x08bd5578, FUN_08842950): Napalm Rain, Cluster Hammer and Lightning
 * Stunner, the launchers that shoot volleys from the extra slot. */
#define WEAPON_ABILITY 0x003D1578u /* 0x08bd5578 */
static int main_script(const Oke *o);
#define WEAPON_TYPE 0x003D1574u    /* 0x08bd5574 (FUN_08855f54) */
static bool is_launcher(int weapon)
{
    return weapon > 0 && weapon < 60 && word_at(WEAPON_ABILITY + (uint32_t)weapon * 20, 0) == 9;
}

/* FUN_0884114c, asked each frame a slot's wait is over: may it shoot? Always for a
 * launcher, for fire setting 1 (the only one whose +0x14 value, 0x08bd1bc4, is 0)
 * and while the body plays scripts 0x27-0x29 (FUN_0884cee8 category 7, the bodies'
 * burst-fire actions). Otherwise the gun must be fully raised (+0xb10c) and, for
 * Firing Direction (state 3, mode 3), the mounts must have settled on the direction
 * for 2 frames (+0xaf78 / +0xaf74), or have been raised and still turning for
 * (8 - 2) / 30 s (+0xaf7c, 0x08bd1bcc - 0x08bd1bc4). */
static bool may_fire(const Oke *o, int w)
{
    if (o->motion.mod_add[1] == word_at(FIRE_SETTING_ADD + 4u, 0) && o->fire_setting == 1)
        return true;
    int sc = main_script(o);
    if (sc >= 0x27 && sc <= 0x29)
        return true;
    if (is_launcher(o->weapon[w]))
        return true;
    if (o->gun_raise < 1.0f)
        return false;
    if (o->aiming && o->aim_mode == 3)
        return o->settled ? o->settled_t >= 0.06666667f : o->raised_t >= 6.0f * 0.033333335f;
    return true;
}

static void spend_energy(Oke *o, float amount);

/* FUN_0883c298 picks the point the shot flies at and the mounts aim at (+0x40):
 * in fire state 3 with Select and Fire (mode 2, FUN_0883c508) the target itself,
 * leading it once the gun is fully raised; with Firing Direction (mode 3) the point
 * stays (the port: along its angle); otherwise (Shoot Reticle, a weapon only
 * readied, or the fire over: state 2, mode 0) the sight's mark (+0x70). */
static void shot_target(Oke *o, int slot, float speed, float *tx, float *ty, float *tz)
{
    const Oke *e = ENEMY(o);
    *tz = -1.0f;
    if (o->aiming && o->aim_mode == 2) {
        /* the target's aim point (FUN_0883e2c4: BODYBONE, or the sight location), all
         * three coordinates; tz is its height over the ground under it */
        float tp[3];
        aim_point(o, e, slot, o->gun_raise >= 1.0f && o->lead_ok ? speed : 0.0f, tp);
        *tx = tp[0];
        *ty = tp[2];
        *tz = tp[1] - ground_at(o->battle, tp[0], tp[2]);
    } else if (!o->aiming || o->aim_mode != 3) {
        /* the mark in 3D, so a target up a hill is shot at upwards */
        *tx = o->mark_x;
        *ty = o->mark_y;
        *tz = fmaxf(0.0f, o->mark_z - ground_at(o->battle, o->mark_x, o->mark_y));
    } else {
        float h = o->aim_angle * DEG;
        *tx = o->x + sinf(h) * 100.0f;
        *ty = o->y - cosf(h) * 100.0f;
    }
}

/* Angles of v (a direction in a bone's parent frame) as FUN_0887e66c / FUN_0887e76c
 * read them: yaw about y from +z (atan2 x, z), pitch about x (-atan2 y, z) once the
 * yaw is taken out (FUN_0887f078), so Ry(yaw) Rx(pitch) turns +z onto v. */
static void aim_angles(const float v[3], float *pitch, float *yaw)
{
    *yaw = atan2f(v[0], v[2]);
    *pitch = -atan2f(v[1], hypotf(v[0], v[2]));
}

/* v in frame m's own axes (m: 3x3 column-major rotation, then position). */
static void to_local(const float m[12], const float w[3], float out[3])
{
    float d[3] = {w[0] - m[9], w[1] - m[10], w[2] - m[11]};
    for (int c = 0; c < 3; c++)
        out[c] = m[c * 3 + 0] * d[0] + m[c * 3 + 1] * d[1] + m[c * 3 + 2] * d[2];
}

static void quat_axis(float angle, int axis, float q[4])
{
    q[0] = q[1] = q[2] = 0.0f;
    q[axis] = sinf(angle * 0.5f);
    q[3] = cosf(angle * 0.5f);
}

static void quat_mul(const float a[4], const float b[4], float out[4])
{
    float r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                  a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                  a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                  a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    memcpy(out, r, sizeof r);
}

/* FUN_088509bc's step of a stored angle towards `goal` (already in the bone's
 * limits): half the gap above 3 degrees, x 0.45 when the sight's target is within
 * 30 (FUN_0883c998), at most `max` a 1/30 s frame. */
static float turn_towards(float cur, float goal, float near, float max, float dt)
{
    float d = goal - cur;
    if (fabsf(d) > 3.0f * DEG)
        d *= 0.5f;
    d *= near;
    max *= dt * 30.0f;
    d = d > max ? max : d < -max ? -max : d;
    return cur + d;
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Whether bone b is `top` or hangs from it (FUN_08a6ad4c). */
static bool bone_under(const OkeScripts *s, int b, int top)
{
    for (int guard = 0; b >= 0 && b < s->n_bones && guard < OKE_BONES; guard++, b = s->parent[b])
        if (b == top)
            return true;
    return false;
}

/* CBattleOke::UpdateTurret (FUN_088509bc), the aiming of the model. While the fire
 * control is busy (FUN_08841864: energy left, and a weapon readied (the sight holds
 * its aim script, FUN_0883c468) or firing; not in scripts 0x5f/0x60) the weight +0xb108 rises at the gun's raise rate
 * (2 x body +0x38 / 100 a second), else it falls as fast and the aiming turns are off
 * at once. Each weapon mount whose slot is readied or firing turns, in its parent
 * bone's frame, to point at the sight's target (pitch about x, then yaw about y,
 * each kept in the bone's PARTS2 limits and stepped at most 4 x body +0x38 x 0.02
 * degrees a frame), and when that mount hangs from the turret bone the turret turns
 * (yaw only, at a quarter of that) to face it too. These go into COkeMotion's ext pose
 * with the weight +0xb108 (FUN_08a6c0f0 / FUN_08a6b6dc / FUN_08a6c04c). The aim poses
 * leave the gun bones out (their FLAG lines), so without this a raised arm's gun
 * points where the arm does.
 * The bone that turns is the mount's aim bone (WEAPON2's second number, +0x9794),
 * not the mount bone itself: they differ where a mount hangs from another gun.
 * The game aims only the sight's slot (FUN_0883c4a4) and those cases; the port also
 * aims the firing slot (a port choice, not changed).
 * Port's choices: the origin is the mount bone's pivot (the game uses the slot's
 * +0x30 point, from the previous frame's muzzle), the yaw is measured once the pitch
 * is applied as the game does, the frames are the skeleton as the last frame left
 * it (the game reads the model's matrices from the last draw); the
 * lock-on cases of the slot test (FUN_0885669c type 6 with FUN_0883a4d8, +0xb120) and
 * the sight's snap flag (FUN_0883c9a8) aren't modelled. */
/* Runs once a 30 Hz frame in the sight part of the frame (oke_sight_step), as
 * FUN_088509bc closes FUN_0884fa9c: before the chips, so a Start Reticle's weight
 * starts to rise the next frame (PPSSPP, 2026-12-20). */
/* A slot's +0x74 (FUN_08851d30 at 0x088525d0, each frame): the yaw of the muzzle
 * bone's (WEAPON2's first number, +0x9790) z axis in its parent bone's frame
 * (FUN_0887e66c: atan2 x, z; 0 when the axis is nearly straight up or down,
 * FUN_0887e4b4). FUN_088509bc passes it to FUN_0887f078 as the yaw to turn the aim
 * direction to before reading the pitch. 0 without a skeleton or muzzle bone. */
static float muzzle_yaw(const OkeScripts *sc, const OkeSkel *k, int slot)
{
    int b = slot >= 0 && slot < OKE_MOUNTS ? sc->mount_bone[slot] : -1;
    float bf[12], pf[12], l[3];
    if (b <= 0 || b >= sc->n_bones || !oke_skel_frame(sc, k, b, bf) || !oke_skel_frame(sc, k, sc->parent[b], pf))
        return 0.0f;
    for (int c = 0; c < 3; c++)
        l[c] = pf[c * 3 + 0] * bf[6] + pf[c * 3 + 1] * bf[7] + pf[c * 3 + 2] * bf[8];
    float len = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
    if (fabsf(len - fabsf(l[1])) <= 1e-5f)
        return 0.0f;
    return atan2f(l[0], l[2]);
}

/* FUN_0887f078's pitch: the direction from the pivot to `target` (body frame), with
 * its yaw in the parent bone's frame `local` (FUN_0887e66c: atan2 x, z) turned about
 * the WORLD's up axis (`up`, in the body frame: not the model's when a tank leans) to the
 * slot's +0x74 yaw `myaw` (FUN_08b53338), then read in the bone's frame again
 * (FUN_0887e76c: -atan2 y, z). */
static float mount_pitch_to(const float local[12], const float pivot[3], const float target[3], float myaw,
                            const float up[3])
{
    float v[3];
    to_local(local, target, v);
    float d[3] = {target[0] - pivot[0], target[1] - pivot[1], target[2] - pivot[2]};
    float t0 = myaw - atan2f(v[0], v[2]);
    float c0 = cosf(t0), s0 = sinf(t0);
    /* d turned by t0 about `up` */
    float k = (1.0f - c0) * (up[0] * d[0] + up[1] * d[1] + up[2] * d[2]), w[3];
    float dr[3] = {d[0] * c0 + (up[1] * d[2] - up[2] * d[1]) * s0 + up[0] * k,
                   d[1] * c0 + (up[2] * d[0] - up[0] * d[2]) * s0 + up[1] * k,
                   d[2] * c0 + (up[0] * d[1] - up[1] * d[0]) * s0 + up[2] * k};
    float zero[12];
    memcpy(zero, local, sizeof zero);
    zero[9] = zero[10] = zero[11] = 0.0f;
    to_local(zero, dr, w);
    return -atan2f(w[1], w[2]);
}

static void update_turret(Oke *o, float dt)
{
    OkeMotion *m = &o->motion;
    const OkeScripts *sc = m->s;
    if (!sc || !m->skel_ok)
        return;
    float rate = o->raise_rate * dt;
    int ms = m->script;
    /* the sight holds an aim script (+0x14 != -1, FUN_0883c468): a weapon readied */
    bool held = o->readied >= 0 && o->readied < 5 && o->weapon[o->readied] > 0 && !weapon_lost(o, o->readied);
    bool busy = o->energy > 0.0f && (held || o->firing >= 0) && ms != 0x5f && ms != 0x60 && o->hp > 0;
    memset(m->ext_w, 0, sizeof m->ext_w);
    if (!busy) {
        o->aim_w = fmaxf(0.0f, o->aim_w - rate);
        if (o->aim_w == 0.0f) {
            o->turret_turn = 0.0f;
            memset(o->mount_turn, 0, sizeof o->mount_turn);
        }
        return;
    }
    o->aim_w = fminf(1.0f, o->aim_w + rate);
    float tx, ty, tz;
    /* the sight's point (+0x40, FUN_0883c3f8), as FUN_0883c298 set it at the start
     * of this frame's sight part */
    tx = o->sight_pt[0], ty = o->sight_pt[1], tz = o->sight_pt[2];
    /* the target in the body frame (x left, y up, z forward) */
    float dx = tx - o->x, dy = ty - o->y;
    /* tz is the point's height over the ground there; the body frame stands on the
     * ground under the OKE (its height h above it), so the ground between the two
     * counts (the game aims in the world). Before 2026-12-20 the port left it out:
     * on a slope the mounts aimed as if the target stood on the OKE's own ground. */
    float tz_up = tz >= 0.0f ? tz + ground_at(o->battle, tx, ty) - ground_at(o->battle, o->x, o->y) : tz;
    float target[3], level = tz >= 0.0f ? tz_up - m->h : 0.0f;
    to_body(o, (const float[3]){dx, level, dy}, target);
    level = target[1];
    float up[3];
    to_body(o, (const float[3]){0.0f, 1.0f, 0.0f}, up);
    float near = hypotf(dx, dy) <= 30.0f ? 0.45f : 1.0f;
    float step = o->raise_rate * 50.0f * DEG * 0.02f; /* local_5c */
    int top = -1;
    /* Firing Direction's direction in the body frame */
    bool dir_mode = o->aiming && o->aim_mode == 3;
    float fire_world[3], fire_dir[3];
    fire_direction(o, fire_world);
    to_body(o, fire_world, fire_dir);
    /* FUN_088509bc: while the weapon layer plays a fire script 0x2a-0x2e (FUN_0884cee8
     * category 4) and the sight's weapon (slot 0 when it holds none, FUN_0883c448) is a
     * launcher (ability 9, FUN_08842950), no mount is aimed: the fire script's own pose
     * holds the launcher (Ferdiad's points it straight up), and the body turns to the
     * target instead (FUN_08841980). */
    int ws = m->wscript, sight = o->readied >= 0 && o->readied < 5 ? o->readied : 0;
    bool volley = ws >= 0x2a && ws <= 0x2e && is_launcher(o->weapon[sight]);
    for (int i = 0; i < OKE_MOUNTS && i < 6 && !volley; i++) {
        /* the mount's aim bone (WEAPON2's second number, +0x9794): the bone that
         * turns, its limits and whether it hangs from the turret all go by it */
        int bone = sc->mount_aim[i];
        if (bone <= 0 || bone >= sc->n_bones || (i != o->readied && i != o->firing))
            continue;
        float pf[12], pivot[3], v[3], pitch, yaw;
        if (!oke_skel_frame(sc, &m->cur, sc->parent[bone], pf))
            continue;
        /* the origin is the slot's +0x30 point, the muzzle as the last frame left it
         * (FUN_08851d30); the bone's pivot only without one */
        if (!muzzle_model(o, i, pivot))
            for (int r = 0; r < 3; r++)
                pivot[r] = pf[r] * sc->pivot[bone][0] + pf[3 + r] * sc->pivot[bone][1] +
                           pf[6 + r] * sc->pivot[bone][2] + pf[9 + r];
        target[1] = tz >= 0.0f ? level : pivot[1];
        if (dir_mode) /* a direction, not a point (FUN_0887f2fc) */
            for (int r = 0; r < 3; r++)
                target[r] = pivot[r] + fire_dir[r] * 100.0f;
        float local[12];
        memcpy(local, pf, sizeof local);
        memcpy(&local[9], pivot, sizeof pivot);
        to_local(local, target, v);
        /* FUN_0887f078: the yaw is read in the parent bone's frame (FUN_0887e66c:
         * atan2 x, z), then the direction is turned about the world's up axis by
         * (slot +0x74 - that yaw) (FUN_08b53338) and the pitch read in the bone's
         * frame again (FUN_0887e76c: -atan2 y, z) */
        yaw = atan2f(v[0], v[2]);
        float myaw = muzzle_yaw(sc, &m->cur, i);
        pitch = mount_pitch_to(local, pivot, target, myaw, up);
        const float(*lim)[3] = sc->lim[bone];
        if (!dir_mode && pitch < -1.7453293f) /* FUN_088509bc: a pitch past -100 degrees flips */
            pitch = -pitch;
        /* FUN_088509bc (FUN_0883c9a0): with a point to aim at (FUN_0883c3f8 = 1, not
         * Firing Direction's direction) a pitch to it on one of the mount's limits
         * holds the sight's pitch (+0x4 = 1), unless the pitch to the second mark
         * (+0x80, the sight's own angles; this one not flipped) is off both limits */
        if (o->aiming && o->aim_mode == 3) {
            o->pitch_held = false;
        } else {
            float pc = clampf(pitch, lim[0][0], lim[1][0]);
            if (pc == lim[0][0] || pc == lim[1][0]) {
                float mdx = o->mark2[0] - o->x, mdy = o->mark2[2] - o->y;
                float t2[3];
                to_body(o, (const float[3]){mdx, o->mark2[1] - ground_at(o->battle, o->x, o->y) - m->h, mdy}, t2);
                float p2 = clampf(mount_pitch_to(local, pivot, t2, myaw, up), lim[0][0], lim[1][0]);
                o->pitch_held = p2 == lim[0][0] || p2 == lim[1][0];
            } else {
                o->pitch_held = false;
            }
        }
        /* the sight's snap flag (+0x8, FUN_0883c9a8: read and cleared by the first
         * mount aimed), set when the sight starts an aim script (FUN_0883ae20): the
         * mount takes its goal at once instead of easing to it */
        bool snap = o->aim_snap;
        o->aim_snap = false;
        float pitch_goal = pitch;
        pitch = clampf(pitch, lim[0][0], lim[1][0]);
        float p = snap ? pitch : turn_towards(o->mount_turn[i][0], pitch, near, step * 4.0f, dt);
        o->mount_turn[i][0] = p = clampf(p, lim[0][0], lim[1][0]);
        if (fabsf(pitch_goal - p) > 10.0f * DEG) /* the goal before its limits */
            o->settled = false;
        /* the yaw again in the frame turned by the pitch (the second FUN_0887f078) */
        float qx[4], qy[4], q[4];
        quat_axis(p, 0, qx);
        float c = cosf(p), s = sinf(p);
        float v2[3] = {v[0], c * v[1] + s * v[2], -s * v[1] + c * v[2]};
        yaw = atan2f(v2[0], v2[2]);
        float yaw_goal = yaw;
        /* a yaw on or past either limit goes to 179.9 degrees, so the clamp puts it
         * on the upper limit, whichever side it left by (a bone with both yaw limits
         * 0 has no yaw) */
        if (!(lim[0][1] == 0.0f && lim[1][1] == 0.0f) && (yaw <= lim[0][1] || yaw >= lim[1][1]))
            yaw = 3.1398473f;
        yaw = clampf(yaw, lim[0][1], lim[1][1]);
        float y = snap ? yaw : turn_towards(o->mount_turn[i][1], yaw, near, step * 4.0f, dt);
        o->mount_turn[i][1] = y = clampf(y, lim[0][1], lim[1][1]);
        if (fabsf(yaw_goal - y) > 10.0f * DEG)
            o->settled = false;
        quat_axis(y, 1, qy);
        quat_mul(qx, qy, q);
        memcpy(m->ext_q[bone], q, sizeof q);
        m->ext_w[bone] = o->aim_w;
        if (sc->turret > 0 && bone != sc->turret && bone_under(sc, bone, sc->turret))
            top = i;
    }
    /* the turret faces the target from the mount that hangs from it */
    int tb = sc->turret;
    if (top >= 0 && tb > 0 && tb < sc->n_bones) {
        float pf[12], v[3], pitch, yaw;
        if (oke_skel_frame(sc, &m->cur, sc->parent[tb], pf)) {
            /* FUN_088509bc after the mount loop: the yaw is read from the turret's
             * parent bone (FUN_08a6ae60, FUN_0887e610); only when the mount that
             * hangs from it has both yaw limits 0 (local_7c) does the mount's +0x30
             * point (its muzzle) stand in for that bone's place */
            const float(*ml)[3] = sc->lim[sc->mount_aim[top]];
            float mz[3];
            if (ml[0][1] == 0.0f && ml[1][1] == 0.0f && muzzle_model(o, top, mz))
                memcpy(&pf[9], mz, sizeof mz);
            target[1] = tz >= 0.0f ? level : pf[10];
            if (dir_mode)
                for (int r = 0; r < 3; r++)
                    target[r] = pf[9 + r] + fire_dir[r] * 100.0f;
            to_local(pf, target, v);
            aim_angles(v, &pitch, &yaw);
            const float(*lim)[3] = sc->lim[tb];
            float y = turn_towards(o->turret_turn, clampf(yaw, lim[0][1], lim[1][1]), near, step, dt);
            o->turret_turn = y = clampf(y, lim[0][1], lim[1][1]);
            quat_axis(y, 1, m->ext_q[tb]);
            m->ext_w[tb] = o->aim_w;
        }
    }
}

/* One shot of slot `slot` (FUN_08851d30's weapon loop after FUN_0883a448): `rounds`
 * rounds of `id`, each GetWeaponNum (0x08bd5a24) bullets, all this frame. */
static void shoot(Oke *o, int slot, int id, int rounds)
{
    float speed = weapon_speed(id);
    int pellets = word_at(0x003D1A24u + (uint32_t)id * 20, 1);
    if (pellets < 1 || pellets > 16)
        pellets = 1;
    float tx, ty, tz;
    shot_target(o, slot, speed, &tx, &ty, &tz);
    for (int p = 0; p < pellets * rounds; p++)
        fire_at(o, slot, tx, ty, tz, speed, id, 0.0f, p == 0); /* the spread is the bullet's cone */
    /* GetWeaponShotCalorie (0x08bd5a30) heats the shooter (FUN_0883d960); a railgun
     * (type 8) spends 10 energy a shot (FUN_08856410 -> FUN_088414b8). */
    add_heat(o, word_at(0x003D1A30u + (uint32_t)id * 20, 0));
    if (word_at(WEAPON_TYPE + (uint32_t)id * 20, 0) == 8)
        spend_energy(o, 10.0f);
}

/* A launcher's trigger (FUN_08848a68 for slot w < 4 with ability 9): up to 4 of the
 * rounds still asked for move from the slot into the extra slot, which keeps the
 * weapon's number and fire setting and shoots them together without a wait. */
static void load_pod(Oke *o, int w)
{
    int n = o->ammo[w] < 4 ? o->ammo[w] : 4;
    if (o->burst_left < n)
        n = o->burst_left;
    if (n <= 0)
        return;
    o->ammo[w] -= n;
    if (o->ammo[w] < 1 && w >= 0 && w < 5) /* FUN_08848a68: SetWeaponEmpty (FUN_0883cd50) */
        o->ev_empty[w]++;
    o->burst_left -= n;
    o->pod_slot = body_of(o) == 0x23 ? 5 : 4;
    o->pod_rounds += n;
    o->pod_weapon = o->weapon[w];
}

static void fire_pod(Oke *o, int w)
{
    if (o->pod_rounds <= 0)
        return;
    const OkeScripts *sc = o->motion.s;
    int slot = sc && o->pod_slot < OKE_MOUNTS && sc->mount_bone[o->pod_slot] >= 0 ? o->pod_slot : w;
    shoot(o, slot, o->pod_weapon, o->pod_rounds);
    o->pod_rounds = 0;
}

static void fire_step(Oke *o, float dt)
{
    bool ready[5];
    weapon_cool_step(o, dt, ready);
    if (o->firing < 0 || o->energy <= 0.0f || o->stun_left > 0.0f) /* FUN_0884a8d4: stunned */
        return;
    int w = o->firing;
    bool scripted = o->motion.s && o->motion.s->count[0x2a + w] > 0;
    if (is_launcher(o->weapon[w]) && w < 4) {
        /* The launcher's script loads (0x20b w+1) and fires the volley (0x20b 0),
         * then loops while rounds are asked for (0x209, FUN_088418f8). */
        if (!scripted) {
            load_pod(o, w);
            fire_pod(o, w);
        } else {
            for (; o->motion.trigger[w] > 0; o->motion.trigger[w]--)
                load_pod(o, w);
            for (; o->motion.trigger_pod > 0; o->motion.trigger_pod--)
                fire_pod(o, w);
            if (oke_motion_weapon_done(&o->motion) || o->motion.wscript != 0x2a + w)
                o->burst_left = 0; /* the script ended: what's left stays unfired */
        }
        if ((o->burst_left <= 0 || o->ammo[w] <= 0) && o->pod_rounds <= 0)
            o->firing = -1;
        o->motion.weapon_busy = o->firing >= 0 && o->burst_left > 0 && o->ammo[w] > 0;
        return;
    }
    if (!o->armed) {
        if (o->motion.trigger[w] > 0) {
            o->motion.trigger[w]--;
            o->armed = true;
            /* a 0x20b with frames sets the rounds and fire setting 1 (FUN_08848a68) */
            if (o->motion.trigger_rounds[w] > 0) {
                o->burst_left = o->motion.trigger_rounds[w];
                set_fire_setting(o, 1);
            }
        } else if (o->motion.wscript != 0x2a + w || oke_motion_weapon_done(&o->motion)) {
            o->armed = true; /* the script ended (or was dropped) without a trigger command */
        } else {
            return;
        }
    }
    /* FUN_0883a448: one round a shot (the slot's +0x50 is 1), when the wait was 0
     * and FUN_0884114c allows it; then the wait starts again. */
    if (ready[w] && o->burst_left > 0 && o->ammo[w] > 0 && may_fire(o, w)) {
        shoot(o, w, o->weapon[w], 1);
        o->ammo[w]--;
        /* FUN_08851d30 after FUN_0883a448: the slot ran out (its +0x44 down to 0) ->
         * SetWeaponEmpty (FUN_0883cd50), unless it is the launchers' extra slot
         * (FUN_08842950: ability 9, slot 4 or 5) */
        if (o->ammo[w] < 1 && w >= 0 && w < 5)
            o->ev_empty[w]++;
        o->burst_left--;
        o->weapon_cool[w] = shot_interval(o, w);
    }
    if (o->burst_left <= 0 || o->ammo[w] <= 0)
        o->firing = -1;
    /* FUN_0883a4d8: the slot has shots to go once the trigger loaded them; the fire
     * scripts' closing 0x208 1 holds their last pose until then. */
    o->motion.weapon_busy = o->firing >= 0 && o->armed;
}

/* An OKE of the kind a chip asks for (FUN_0882098c): 5 any, 6 any but flying, else that
 * movement type (FUN_0883d694). */
static bool is_kind(const Oke *e, int kind)
{
    return kind == 5 || (kind == 6 && e->motion.move_type != 4) || e->motion.move_type == kind;
}

/* FUN_08860474 / FUN_08860498 (FUN_088203b4 / FUN_08820534): how many other OKEs still in
 * play, not of team `skip` (-1: none skipped) and of `kind`, are in the range and nearer
 * than `limit`. */
static int count_okes(Oke *o, PgChipRange r, int skip, int kind, float limit)
{
    Battle *b = o->battle;
    RangeFrame f = oke_frame(o);
    int n = 0;
    for (int i = 0; i < b->count; i++) {
        const Oke *e = &b->oke[i];
        n += e != o && !e->wrecked && (skip < 0 || e->side != skip) && is_kind(e, kind) &&
             oke_in_range(&f, r, limit, e);
    }
    return n;
}

#define SCAN_NEAR 0x003D35F4u /* 0x08bd75f4: 50 */

/* Scan for OKE (FUN_08854694): the number of OKEs in the range against `count`, compared
 * by `how`. `team` 0 the other team's, 1 its own, 2 both, seen up to 50 away however
 * short the search range (+0x9f8c) is, 3 the ones hidden from it: within 50 but outside
 * the search range (a Jamming Fog's). Until 2026-12-27 the port only asked whether any
 * enemy was in the range. */
static int t_scan_oke(PgChipTarget *t, PgChipRange r, int team, int kind, int count, int how)
{
    Oke *o = O(t);
    float reach = search_range(o), wide = fmaxf(reach, float_at(SCAN_NEAR, 50.0f));
    int n;
    if (team == 3)
        n = count_okes(o, r, -1, kind, wide) - count_okes(o, r, -1, kind, reach);
    else
        n = count_okes(o, r, team == 1 ? 1 - o->side : team == 2 ? -1 : o->side, kind, team == 2 ? wide : reach);
    return compare(n, count, how);
}

/* Assess Battle Area (FUN_08845840): 1 when the area isn't wholly on the map. */
static int t_judge_area(PgChipTarget *t, PgChipRange r) { return !range_on_map(O(t), r); }

static void turn_y(float a, float x, float z, float *ox, float *oz);

/* FUN_08aac064 (FUN_08aaca10): how high the object stands in its present state, the top
 * of its highest box over its own origin, at least 0. */
static float scenery_height(const Scenery *o)
{
    float top = 0.0f;
    for (int k = 0; k < o->n_box[o->state]; k++)
        top = fmaxf(top, o->box[o->state][k].c[1] + o->box[o->state][k].size[1] * 0.5f);
    return top;
}

/* Scan for Obstacles (FUN_08845ab4 -> FUN_08860504 / FUN_08860848): is one of the stage's
 * standing objects, at least `height` high (`most` 0) or at most (else), in the range
 * and nearer than the search range? By its middle or, when the OKE is within 50 of that
 * in 3D, by a corner of its model's bounding box (FUN_08862fd4) too. The map's edge
 * doesn't count (until 2026-12-27 the port looked for nothing else). */
static int t_scan_obstacles(PgChipTarget *t, PgChipRange r, int height, int most)
{
    const Oke *o = O(t);
    const Battle *b = o->battle;
    RangeFrame f = oke_frame(o);
    float reach = search_range(o);
    for (int i = 0; i < b->n_scenery; i++) {
        const Scenery *s = &b->scenery[i];
        if (s->state >= 2)
            continue;
        float h = scenery_height(s);
        if (most ? h > (float)height : h < (float)height)
            continue;
        if (in_frame_range(&f, r, reach, (const float[3]){s->x, s->ground, s->y}))
            return 1;
        float dx = o->x - s->x, dy = o->y - s->y, dh = place_height(o) - s->ground;
        if (!(dx * dx + dh * dh + dy * dy < 2500.0f))
            continue;
        for (int k = 0; k < 4; k++) {
            float wx, wy;
            turn_y(s->turn, s->bounds[(k & 1) ? 3 : 0], s->bounds[(k & 2) ? 5 : 2], &wx, &wy);
            if (in_frame_range(&f, r, reach, (const float[3]){s->x + wx, s->ground, s->y + wy}))
                return 1;
        }
    }
    return 0;
}

/* Does the Projectiles chip's `kind` take bullets of row kind k (0x08bcb1b4)?
 * FUN_088117a0: 11 all, 10 all but 18, else the kinds below. */
static bool bullet_is_kind(int kind, int k)
{
    switch (kind) {
    case 0: return k == 1 || (k >= 5 && k <= 8);
    case 1: case 2: case 3: return k == kind + 1;
    case 4: case 5: case 6: case 7: return k == kind + 5;
    case 10: return k != 0x12;
    default: return kind == 11;
    }
}

#define DISPENSER_KIND 0x003C78F4u /* 0x08bcb8f4, 0x34 bytes a dispenser: 13 ground, 14 aerial */

/* Scan for Projectiles (FUN_08845da0): how many are in the range and nearer than the
 * search range, against `count` by `how`. Bullets of either team (FUN_08811180 /
 * FUN_088112bc), those that fly towards the OKE (less than 90 degrees off its place,
 * FUN_088118b0), so its own count only when they come back; and the dispensers' mines
 * (FUN_08816490 / FUN_0881661c: kind 8 on the ground, 9 in the air, 11 both), whoever's
 * and whichever way they move. */
static int t_scan_projectiles(PgChipTarget *t, PgChipRange r, int kind, int count, int how)
{
    const Oke *o = O(t);
    RangeFrame f = oke_frame(o);
    float reach = search_range(o), h = place_height(o);
    int n = 0;
    for (int i = 0; i < MAX_SHOTS; i++) {
        const Shot *s = &o->battle->shots[i];
        if (!s->live || s->melee)
            continue;
        if (s->mine >= 0) {
            int k = word_at(DISPENSER_KIND + (uint32_t)s->mine * 0x34, s->hover ? 14 : 13);
            if (kind != 11 && !(kind == 8 && k == 13) && !(kind == 9 && k == 14))
                continue;
        } else {
            if (!bullet_is_kind(kind, s->bullet >= 0 ? bullet_own(s->bullet, 4) : 1))
                continue;
            if (!((o->x - s->x) * s->vx + (h - s->z) * s->vz + (o->y - s->y) * s->vy > 0.0f))
                continue;
        }
        n += in_frame_range(&f, r, reach, (const float[3]){s->x, s->z, s->y});
    }
    return compare(n, count, how);
}

/* FUN_088462a4: HP (0), fuel (1) or heat (2) as a percentage, then FUN_08a184f0. */
static int t_judge_status(PgChipTarget *t, int b2, int b3, int b4)
{
    int v = b2 == 1 ? oke_energy_percent(O(t)) : b2 == 2 ? oke_heat_percent(O(t)) : oke_hp_percent(O(t));
    return compare(v, b3, b4);
}

/* Action Assessment (FUN_08846040): 0-8 the OKE's action category (FUN_0884cee8; 2
 * asks 0x1c, so a queued turn counts): 0 still, 1 moving, 2 turning, 3 jumping or
 * firing, 4 firing, 5 attacking, 6 defending, 7 special move, 8 hit or down (the
 * waiting chips ask this one, and stop waiting). 9 nothing locked, 10-13 the option
 * in slot 1-4 runs, 14 a weapon is readied, 15 Auto Rotate is on, 16-20 weapon 1-5 is
 * the readied one. */
static int t_judge_action(PgChipTarget *t, int b2)
{
    Oke *o = O(t);
    if (b2 < 0)
        return 0;
    if (b2 < 9)
        return action_category(o, b2 == 2 ? 0x1c : b2);
    if (b2 == 9)
        return lock_of(o) == NULL;
    if (b2 <= 13)
        return b2 - 10 < OKE_OPTIONS && o->option_left[b2 - 10] > 0.0f;
    if (b2 == 14)
        return o->readied >= 0;
    if (b2 == 15)
        return o->auto_rot;
    return b2 <= 20 && o->readied == b2 - 16;
}

static int t_judge_random(PgChipTarget *t, int pct) { return (int)(rnd(O(t)->battle) % 100) < pct; }

/* The battle's time left, and the time gone as FUN_0885fc20 gives it: the difference of
 * the limit and the time left, each cut to tenths. */
static float time_left(const Battle *b) { return fmaxf(battle_time_limit(b) - b->time, 0.0f); }

static float time_gone(const Battle *b)
{
    return (float)((int)(battle_time_limit(b) * 10.0f) - (int)(time_left(b) * 10.0f)) / 10.0f;
}

/* Assess Time (FUN_088463a8): `which` 1 the time left (+0xd4b78, which counts down),
 * else the time gone, in tenths, against `secs` seconds by `how`. */
static int t_judge_time(PgChipTarget *t, int secs, int which, int how)
{
    const Battle *b = O(t)->battle;
    return compare((int)((which == 1 ? time_left(b) : time_gone(b)) * 10.0f), (secs & 0xffff) * 10, how);
}

/* The OKE search of the Lock On chip (FUN_08841bd8 / FUN_08841ed0 / FUN_088421c8 ->
 * FUN_0881f9ec / FUN_0881fb68 / FUN_0881fd00). Candidates: every other OKE still in
 * play (+0xb6a8: not wrecked) not of team `skip_side` (-1: none skipped), of `kind`
 * (FUN_0882098c: 5 any, 6 any but flying, else that movement type, FUN_0883d694),
 * inside the range and nearer than the search range (+0x9f8c, FUN_0887e86c). `how`
 * 0 takes the nearest, 1 the farthest, 2 the one least off the OKE's facing
 * (|FUN_0887e610|, from a start of 10 radians, so any). */
static Oke *search_oke(Oke *o, PgChipRange r, int skip_side, int kind, int how)
{
    Battle *b = o->battle;
    Oke *best = NULL;
    float bv = 0.0f, reach = search_range(o);
    RangeFrame f = oke_frame(o);
    for (int i = 0; i < b->count; i++) {
        Oke *e = &b->oke[i];
        if (e == o || e->wrecked || (skip_side >= 0 && e->side == skip_side))
            continue;
        if (!is_kind(e, kind) || !oke_in_range(&f, r, reach, e))
            continue;
        float d = hypotf(e->x - o->x, e->y - o->y);
        float v = how == 1 ? -d : how == 2 ? fabsf(bearing(o, e)) : d;
        if (!best || v < bv) {
            best = e;
            bv = v;
        }
    }
    return best;
}

/* Lock On (FUN_088464b0): b6's high nibble is the team (0 the other team, 1 its own,
 * 2 any), b7 the kind with 5 and 6 swapped (so the chip's 5 is "not flying" and 6
 * "any"), b6's low nibble how to pick (0 nearest, 1 farthest, 2 least off its
 * facing). A find becomes the lock; otherwise the old lock stays. Always accepted. */
static int t_lock_on(PgChipTarget *t, PgChipRange r, int team, int kind, int how)
{
    Oke *o = O(t);
    int skip = team == 1 ? 1 - o->side : team == 2 ? -1 : o->side;
    if (kind == 5)
        kind = 6;
    else if (kind == 6)
        kind = 5;
    Oke *e = how <= 2 ? search_oke(o, r, skip, kind, how) : NULL;
    if (e) {
        o->target = e->index;
        o->locked = true;
    }
    return 0;
}

/* FUN_088465dc: the lock goes (+0x9f74 = -1). */
static int t_cancel_lock_on(PgChipTarget *t)
{
    if (!lock_of(O(t))) /* FUN_08843708: refused (12) without a lock */
        return 0xC;
    O(t)->locked = false;
    O(t)->target = -1;
    O(t)->auto_rot = false; /* +0xb118 */
    return 0;
}

/* FUN_08846638 / FUN_088468f8 test the lock (+0x9f74), not the fire target, within 4096
 * instead of the search range, while it is still in play. */
#define LOCATION_LIMIT 4096.0f

static int t_judge_target_location(PgChipTarget *t, PgChipRange r)
{
    Oke *o = O(t), *e = lock_of(o);
    RangeFrame f = oke_frame(o);
    return e && !e->wrecked && oke_in_range(&f, r, LOCATION_LIMIT, e);
}

/* FUN_08843580: the frame of the OKE's turret bone (+0x96fc) as it is drawn, or the
 * body's own when it has none. */
static RangeFrame turret_frame(const Oke *o)
{
    RangeFrame r = oke_frame(o);
    const OkeScripts *sc = o->motion.s;
    float f[12], zero[3] = {0.0f, 0.0f, 0.0f}, a[3], x[3], z[3], at[3];
    if (!sc || !o->motion.skel_ok || sc->turret <= 0 || !oke_skel_frame(sc, &o->motion.cur, sc->turret, f))
        return r;
    to_field(o, zero, a);
    to_field(o, &f[0], x);
    to_field(o, &f[6], z);
    to_field(o, &f[9], at);
    r.x = at[0];
    r.y = at[2];
    for (int i = 0; i < 3; i++) {
        r.right[i] = a[i] - x[i]; /* the model's x axis points left */
        r.ahead[i] = z[i] - a[i];
    }
    return r;
}

/* Assess Location From Target: is this OKE in the range as the target sees it, from its
 * body (`turret` 0) or from its turret's direction? */
static int t_judge_location_from_target(PgChipTarget *t, PgChipRange r, int turret)
{
    Oke *o = O(t), *e = lock_of(o);
    if (!e)
        return 0;
    RangeFrame f = turret ? turret_frame(e) : oke_frame(e);
    return !o->wrecked && oke_in_range(&f, r, LOCATION_LIMIT, o);
}

/* Auto Rotate (FUN_08847064): refused (12) without a lock (+0x9f74, FUN_08843708).
 * Otherwise it turns the running mode off (+0xb118 = 0) and, when b6 is 1, on again
 * with the range's cone: b3 x 2 degrees wide (+0xb124) round the direction b5 x 2
 * degrees (+0xb128; FUN_089fc4d4 doubles). The range's distances aren't used. The
 * turning itself is auto_rotate_tick, every frame. */
static int t_auto_rotate(PgChipTarget *t, PgChipRange r, int b6)
{
    Oke *o = O(t);
    if (!lock_of(o))
        return 0xC;
    o->auto_rot = false;
    if (b6 == 1) {
        o->auto_rot = true;
        o->auto_half = (float)(r.b[1] * 2) * 0.5f;
        o->auto_dir = wrap180((float)(r.b[3] * 2));
    }
    return 0;
}

/* Set Flying Altitude (chip 0x2C, slot +0x98). Ghidra never made this a function, so
 * it was read from the EBOOT's machine code at 0x08844e54. Only a flying body
 * (movement type 4, CBattleOke +0xb6b0) takes it; any other body gets 6 and nothing
 * changes (a hovering body, type 2, too). Mode b3 2 sets the flying altitude
 * (+0xb68c) to b2; mode 0 raises it by 10 and any other mode lowers it by 10, kept to
 * 20..100. It is done at once (0): the flight step (FUN_0884df08) reads the altitude
 * every frame and climbs or sinks to it at the body's own limits. */
static int t_set_altitude(PgChipTarget *t, int mode, int value)
{
    OkeMotion *m = &O(t)->motion;
    if (m->move_type != 4)
        return 6;
    if (mode == 2) {
        m->altitude = (float)value; /* not clamped here, as in the game (the editor offers 20-100) */
        return 0;
    }
    float a = m->altitude + (mode == 0 ? 10.0f : -10.0f);
    m->altitude = a < 20.0f ? 20.0f : a < 100.0f ? a : 100.0f;
    return 0;
}

/* ---- the manual chips ---- */

/* Button Input (FUN_08848044): the pad's buttons without SELECT, START, HOME and HOLD
 * (mask 0xfffcfff6), latched into +0xb504. Without waiting it always latches; waiting,
 * only once the buttons differ from the last latched state. An OKE without the pad
 * reads no buttons. */
#define BUTTON_INPUT_MASK 0xFFFCFFF6u

/* The pad a manual OKE reads: in Network Play its player port's. */
static uint32_t oke_buttons(const Oke *o)
{
    const Battle *b = o->battle;
    if (b->net_pads)
        return o->pad_port >= 0 && o->pad_port < 6 ? b->port_buttons[o->pad_port] : 0;
    return b->pad_buttons;
}

static int oke_stick(const Oke *o, int axis)
{
    const Battle *b = o->battle;
    if (b->net_pads) {
        if (o->pad_port < 0 || o->pad_port >= 6)
            return 0x80;
        return axis == 0 ? b->port_lx[o->pad_port] : b->port_ly[o->pad_port];
    }
    return axis == 0 ? b->pad_lx : b->pad_ly;
}

static int t_button_input(PgChipTarget *t, int wait, int *pressed)
{
    Oke *o = O(t);
    uint32_t now = o->manual ? oke_buttons(o) & BUTTON_INPUT_MASK : 0;
    if (!wait || now != o->btn_cur) { /* FUN_0883c9e0, FUN_0883c9c8 */
        o->btn_prev = o->btn_cur;
        o->btn_cur = now;
        o->btn_valid = true;
        if (pressed)
            *pressed = 1;
    } else if (pressed) {
        *pressed = 0;
    }
    return 0;
}

/* The chip's ten button bits as PSP buttons (FUN_089fab24 / FUN_089facec, table at
 * 0x08c1c828): up, down, right, left, circle, cross, triangle, square, L, R. */
#define CHIP_BUTTONS 0x00418828u

static uint32_t chip_buttons(int bits)
{
    static const uint32_t k_fallback[10] = {0x10, 0x40, 0x20, 0x80, 0x2000, 0x4000, 0x1000, 0x8000, 0x100, 0x200};
    uint32_t mask = 0;
    for (int i = 0; i < 10; i++)
        if (bits & (1 << i))
            mask |= (uint32_t)word_at(CHIP_BUTTONS + 4u * (uint32_t)i, (int)k_fallback[i]);
    return mask;
}

/* Assign Button (FUN_08847e50) on the latched buttons: 0 all held, 1 any held, 2 newly
 * pressed, 3 released, 4 changed. 0x13 when Button Input hasn't latched yet. */
static int t_judge_button_assign(PgChipTarget *t, int bits, int mode)
{
    Oke *o = O(t);
    uint32_t m = chip_buttons(bits & 0x3FF), prev = o->btn_prev, cur = o->btn_cur;
    if (!o->btn_valid)
        return 0x13;
    switch (mode) {
    case 0: return (cur & m) == m;                 /* FUN_0883ca7c */
    case 1: return (cur & m) != 0;                 /* FUN_0883ca6c */
    case 2: return ((prev ^ cur) & cur & m) != 0;  /* FUN_0883ca90 */
    case 3: return ((prev ^ cur) & ~cur & m) != 0; /* FUN_0883caac */
    case 4: return ((prev ^ cur) & m) != 0;        /* FUN_0883cacc */
    default: return mode < 5 ? 0 : 0x13;
    }
}

/* The game's three-way comparison (FUN_08a184f0): 0 at least, 2 equal, else at most. */
static int compare(int value, int to, int how)
{
    return how == 2 ? value == to : how == 0 ? value >= to : value <= to;
}

/* Assess Analog (FUN_0884810c): the stick's x (b2 = 0) or y against b3 + 0x80, read
 * live from the pad; 0 for an OKE without the pad. */
static int t_judge_analog(PgChipTarget *t, int axis, int threshold, int how)
{
    Oke *o = O(t);
    if (!o->manual)
        return 0;
    int v = oke_stick(o, axis);
    return compare(v, threshold + 0x80, how);
}

/* ---- the counter chips ---- */

/* The OKE the counter chips mean by "the target": CBattleOke +0x9f74 looked up in the
 * manager (FUN_08843708, FUN_0881ec78). Unlike ENEMY(), no nearest-enemy fallback. */
static Oke *counter_target(Oke *o)
{
    Battle *b = o->battle;
    return o->target >= 0 && o->target < b->count ? &b->oke[o->target] : NULL;
}

/* x 100 and rounded half away from zero, as the speed sources do. */
static int32_t round_int(float f) { return (int32_t)(f >= 0.0f ? f + 0.5f : f - 0.5f); }

/* An OKE's speed in km/h, rounded (FUN_0883e244: the frame's displacement x 30, then
 * x 3.6 in FUN_08854c1c). */
static int32_t speed_kmh(const Oke *o)
{
    float v = sqrtf(o->vel_x * o->vel_x + o->vel_y * o->vel_y + o->motion.vz * o->motion.vz);
    return round_int(v * 3.6f);
}

int oke_speed_kmh(const Oke *o) { return (int)speed_kmh(o); }

/* The latched buttons as the chip's ten bits (FUN_0883c9f0 through the button table
 * Assign Button uses). */
static int32_t chip_bits_of(uint32_t buttons)
{
    int32_t bits = 0;
    for (int i = 0; i < 10; i++) {
        uint32_t m = chip_buttons(1 << i);
        if (m && (buttons & m) == m)
            bits |= 1 << i;
    }
    return bits;
}

/* What the OKE does as a number (FUN_0883f15c on FUN_0883f0b4's list): the main script,
 * or the turn waiting behind it when that is 0, plus 0x100 x (1-5) for the weapon whose
 * fire script plays and 0x1000 or 0x2000 for turn script 5 or 6, on top of a walk or
 * alone. */
static int action_code(const Oke *o)
{
    int first = main_script(o), last, queued = o->motion.turn_queue;
    if (queued != -1 && first == 0)
        first = queued;
    last = queued != -1 ? queued : first;
    int ws = o->motion.s ? o->motion.wscript : o->firing >= 0 ? 0x2a + o->firing : -1;
    int fire = ws >= 0x2a && ws <= 0x2e ? ws - 0x29 : 0;
    return (last == 5 || last == 6 ? (last - 4) * 0x1000 : 0) | fire << 8 | first;
}

/* FUN_08841a30 without a lead: the point aimed at on the target (the fire chip's, else
 * the lock with the sight location), in the world (x, height, y). */
static void target_aim_point(Oke *o, const Oke *lock, float out[3])
{
    const Oke *e = current_target(o);
    if (!e)
        e = lock;
    if (aim_target_point(o->battle, e->index, o->attack_target < 0 ? o->sight_part : -1, out))
        return;
    out[0] = e->x;
    out[1] = place_height(e);
    out[2] = e->y;
}

/* Input Counter (FUN_08854c1c): source b3 into counter b2, x 100. Sources 9-0x12 and
 * 0x1A need a target (0xC without one); source 8 writes 0 then. Places are the game's
 * world ones (+0x70): x and z from the map's middle and the height over 0, so the
 * ground's counts. A heading is 0 along +z (down the port's field), clockwise. */
/* An angle as Input Counter writes it: from radians in single precision, cut. */
static int64_t counter_angle(float degrees)
{
    return (int64_t)(degrees * DEG * 57.295776f * 100.0f);
}

/* The way it looks, 0 along +z (FUN_0887e4b4), -180 up to 180. */
static int64_t counter_heading(const Oke *o)
{
    float h = wrap180(o->heading + 180.0f);
    return counter_angle(h >= 180.0f ? h - 360.0f : h);
}

static int t_input_counter(PgChipTarget *t, int which, int source)
{
    Oke *o = O(t);
    Battle *b = o->battle;
    Oke *e = counter_target(o);
    which &= 0xFF;
    if (which >= PGCOUNTER_COUNT)
        return 0;
    switch (source) {
    case 8:
        if (!e) {
            o->counters[which] = 0;
            return 0;
        }
        break;
    case 9: case 10: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F: case 0x10:
    case 0x11: case 0x12: case 0x1A:
        if (!e)
            return 0xC;
        break;
    default:
        break;
    }
    const float c = FIELD * 0.5f;
    int64_t v = 0;
    switch (source) {
    case 0: { /* live team-mates, not counting itself */
        int n = battle_team_standing(b, o->side); /* FUN_0881f908: +0xb6a8 */
        v = n >= 1 ? (int64_t)n * 100 - 100 : 0;
        break;
    }
    case 1: v = (int64_t)battle_team_standing(b, 1 - o->side) * 100; break; /* live enemies */
    case 2: v = (int64_t)(time_gone(b) * 100.0f); break;
    case 3: v = (int64_t)((float)(rnd(b) % 100000u) * 100.0f); break;
    case 4: v = (int64_t)((o->x - c) * 100.0f); break;
    case 5: v = (int64_t)((o->y - c) * 100.0f); break;
    case 6: v = (int64_t)(place_height(o) * 100.0f); break;
    case 7: v = counter_heading(o); break;
    case 8: v = (int64_t)e->index * 100 + 100; break;
    case 9: case 10: { /* the turn and the elevation to the target's aim point */
        float p[3];
        target_aim_point(o, e, p);
        float turn, pitch;
        body_angles(o, p[0], p[1], p[2], &turn, &pitch);
        v = source == 9 ? counter_angle(turn) : counter_angle(pitch);
        break;
    }
    case 0x0B: v = (int64_t)((e->x - c) * 100.0f); break;
    case 0x0C: v = (int64_t)((e->y - c) * 100.0f); break;
    case 0x0D: v = (int64_t)(place_height(e) * 100.0f); break;
    case 0x0E: v = counter_heading(e); break;
    case 0x10: v = (int64_t)action_code(e) * 100; break;
    case 0x15: v = (int64_t)action_code(o) * 100; break;
    case 0x0F: v = (int64_t)body_of(e) * 100 + 100; break; /* the target's body type */
    case 0x11: { /* distance to the target, with height */
        float dx = o->x - e->x, dy = o->y - e->y, dh = place_height(o) - place_height(e);
        v = (int64_t)(sqrtf(dx * dx + dh * dh + dy * dy) * 100.0f);
        break;
    }
    case 0x12: v = (int64_t)(hypotf(o->x - e->x, o->y - e->y) * 100.0f); break;
    case 0x13: v = (int64_t)(time_left(b) * 100.0f); break; /* seconds left */
    case 0x14: v = (int64_t)o->index * 100 + 100; break;                          /* its own number */
    case 0x16: v = o->heat_max > 0 ? (int64_t)((float)o->heat / (float)o->heat_max * 10000.0f) : 0; break;
    case 0x17: v = o->hp_max > 0 ? (int64_t)((float)o->hp / (float)o->hp_max * 10000.0f) : 10000; break;
    case 0x18: v = o->energy_max > 0.0f ? (int64_t)(o->energy / o->energy_max * 10000.0f) : 0; break;
    case 0x19: v = (int64_t)speed_kmh(o) * 100; break;
    case 0x1A: v = (int64_t)speed_kmh(e) * 100; break;
    case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F: { /* ammo, 0 once broken off */
        int slot = source - 0x1B;
        v = weapon_lost(o, slot) ? 0 : (int64_t)o->ammo[slot] * 100;
        break;
    }
    case 0x24: v = (int64_t)(search_range(o) * 100.0f); break; /* +0x9f8c */
    case 0x25: v = 314; break;   /* pi, as the game writes it */
    case 0x26: v = (int64_t)chip_bits_of(o->btn_cur) * 100; break;
    case 0x27: v = o->manual ? (int64_t)oke_stick(o, 0) * 100 - 0x3200 : 0; break;
    case 0x28: v = o->manual ? (int64_t)oke_stick(o, 1) * 100 - 0x3200 : 0; break;
    case 0x29: v = (int64_t)(o->sight_yaw * 100.0f); break;
    case 0x2A: v = (int64_t)(o->sight_pitch * 100.0f); break;
    case 0x2B: v = (int64_t)(o->readied + 1) * 100; break;
    case 0x20: case 0x21: case 0x22: case 0x23: /* option slot uses left (FUN_0883dc68) */
        v = (int64_t)o->option_uses[source - 0x20] * 100;
        break;
    default: v = 0; break;
    }
    o->counters[which] = pgcounter_clamp(v);
    return 0;
}

/* Control Counter (FUN_088555ac). */
static int t_control_counter(PgChipTarget *t, int b2, int b4, int dest, int src, int op)
{
    return pgcounter_control(O(t)->counters, dest, src, pgcounter_value(b2, b4), op);
}

/* Assess Counter (FUN_08847c58): 1 branches. */
static int t_judge_counter(PgChipTarget *t, int b2, int b4, int which, int src, int how)
{
    return pgcounter_assess(O(t)->counters, which, src, pgcounter_value(b2, b4), how);
}

/* Send Counter (FUN_08847cd0): counter b2 into the team's channel b3. */
static int t_send_counter(PgChipTarget *t, int which, int channel)
{
    Oke *o = O(t);
    if (o->side >= 0 && o->side < 2)
        o->battle->channel[o->side][channel & 7] = o->counters[which & 7];
    return 0;
}

/* Receive Counter (FUN_08847d48): the team's channel b3 into counter b2. */
static int t_receive_counter(PgChipTarget *t, int which, int channel)
{
    Oke *o = O(t);
    if (o->side >= 0 && o->side < 2)
        o->counters[which & 7] = o->battle->channel[o->side][channel & 7];
    return 0;
}

/* Counter and Lock-On (FUN_088475a0): the OKE numbered by counter b2 (number = value
 * - 1) becomes the target, if it isn't itself, is still in play and is nearer than the
 * search range (+0x9f8c: FUN_088604e0 -> FUN_08820820 with a square that wide each way,
 * which the distance limit cuts to a circle). Otherwise 0xD. Any team. */
static int t_counter_lock_on(PgChipTarget *t, int which)
{
    Oke *o = O(t);
    Battle *b = o->battle;
    int n = pgcounter_oke_number(o->counters[which & 7]);
    if (n < 0 || n == o->index || n >= b->count)
        return 0xD;
    const Oke *e = &b->oke[n];
    if (e->wrecked || !(hypotf(e->x - o->x, e->y - o->y) < search_range(o)))
        return 0xD;
    o->target = n;
    o->locked = true;
    return 0;
}

/* Counter-Type Reticle (FUN_08847b3c): Move Reticle with the direction from counter
 * b2 (+-180 degrees) and the elevation from counter b3 (+-90); b4 = 1
 * is relative. Needs a readied weapon. */
static int t_counter_reticle(PgChipTarget *t, int rel, int dir, int elev)
{
    Oke *o = O(t);
    if (o->readied < 0)
        return 0x11;
    if (o->aiming && (o->aim_mode == 2 || o->aim_mode == 3))
        return 0;
    int32_t yaw = SDL_clamp(o->counters[dir & 7], -18000, 18000);
    int32_t pitch = SDL_clamp(o->counters[elev & 7], -9000, 9000);
    sight_to(o, rel, yaw, pitch);
    return 0;
}

/* ---- --debug-actions ---- */

bool g_battle_debug_actions;
void (*g_battle_chip_hook)(struct Battle *b, int oke);

/* ---- the target judges, options, line of fire, sight, alert and camera ----
 * Written from CBattleOke's CPgChipTarget slots in the Ghidra export; see
 * docs/battle.md, "The target judges and the other late chips". */

#define WEAPON_ABILITY 0x003D1578u /* 0x08bd5578: EQUIPMENT_ABILITY, 20 bytes a weapon (FUN_08855fb8) */
#define OPTION_USES 0x003D1FE0u    /* 0x08bd5fe0: uses per option part (FUN_0885685c) */
#define OPTION_FRAMES 0x003D200Cu  /* 0x08bd600c: frames one use runs (FUN_08856874) */
#define OPTION_PARTS 11            /* the two tables above hold 11 words each */
#define LOF_TEAM 0x003D3804u       /* 0x08bd7804: team for each team and choice (FUN_088612b0) */

static void to_field(const Oke *o, const float p[3], float out[3]);
static int field_boxes(const Oke *o, OkeObb out[OKE_BOXES]);

/* At battle start (after FUN_0883d4bc's weapon copy): each of the body's option slots
 * gets its part's uses (FUN_0883dc50), and nothing runs. */
static void setup_options(Oke *o)
{
    int slots = word_at(BODY_TABLE + (uint32_t)body_of(o) * 0x68 + 0x14, 0);
    o->option_slots = slots < 0 ? 0 : slots > OKE_OPTIONS ? OKE_OPTIONS : slots;
    for (int i = 0; i < OKE_OPTIONS; i++) {
        int32_t id;
        memcpy(&id, o->rec.hardware + 0x28c + 4 * i, sizeof id);
        o->option_id[i] = id;
        o->option_uses[i] = 0;
        o->option_left[i] = 0.0f;
        if (i < o->option_slots && id >= 0 && id < OPTION_PARTS)
            o->option_uses[i] = word_at(OPTION_USES + 4u * (uint32_t)id, 0);
    }
}

/* Is an option part of this type running (FUN_0883e0bc for type 9, FUN_0883dfec for 1)? */
static bool option_running(const Oke *o, int type)
{
    for (int i = 0; i < OKE_OPTIONS; i++)
        if (o->option_id[i] == type && o->option_left[i] > 0.0f)
            return true;
    return false;
}

/* The lock (+0x9f74): the target, or NULL when there is none (FUN_08843708's 0xC). */
static Oke *lock_target(Oke *o)
{
    Battle *b = o->battle;
    return o->locked && o->target >= 0 && o->target < b->count ? &b->oke[o->target] : NULL;
}

/* The script playing in the body's main layer (FUN_0883eff4 with 0): 0x5b while
 * knocked down. The port plays the fire scripts in the same layer (only the aim
 * scripts have the weapon layer), so layer 2's answer is the same number. */
static int main_script(const Oke *o)
{
    if (o->down_left > 0.0f)
        return 0x5b;
    return o->motion.s && o->motion.script > 0 ? o->motion.script : 0;
}

/* CBattleOke's action categories (FUN_0884cee8), by script number. For what the port
 * does without a script (bodies without motion scripts, and its stand-ins for Jump,
 * Defense and firing) the matching action kind counts too. */
static bool action_category(const Oke *o, int cat)
{
    int sc = main_script(o);
    bool walk = (sc >= 1 && sc <= 4) || (sc >= 7 && sc <= 10);
    bool move = walk || (sc >= 0x18 && sc <= 0x1f);
    bool turn = sc == 5 || sc == 6 || sc == 0x20 || sc == 0x21;
    bool jump = (sc >= 0xf && sc <= 0x17) || o->act == ACT_JUMP;
    int wsc = o->motion.s && o->motion.wscript >= 0 ? o->motion.wscript : sc; /* FUN_0883eff4(o, 2) */
    bool fire = (wsc >= 0x2a && wsc <= 0x2e) || (o->firing >= 0 && o->motion.s == NULL);
    bool queued = o->motion.s && o->motion.turn_queue != -1;
    if (!o->motion.s) {
        move = walk = o->act == ACT_MOVE;
        turn = o->act == ACT_TURN;
    }
    switch (cat) {
    case 0: return sc == 0 && (o->motion.s || (o->act == ACT_NONE && o->firing < 0));
    case 1: return move;
    case 2: return turn;
    case 3: /* the export's case 3 falls into case 4 when no jump plays */
        return jump || fire;
    case 4: return fire;
    case 5: return (sc >= 0x22 && sc <= 0x24) || o->act == ACT_ATTACK;
    case 6: return sc == 0x25 || sc == 0x26 || o->act == ACT_DEFEND;
    case 7: return (sc >= 0x27 && sc <= 0x29) || o->act == ACT_SPECIAL;
    case 8: return reacting(o);
    case 0x15: return walk;
    case 0x16: return queued || sc == 5 || sc == 6;
    case 0x17: return walk || jump;
    case 0x18: return sc == 5 || sc == 6;
    case 0x19: return jump;
    case 0x1a: return (wsc >= 0x2a && wsc <= 0x33) || o->firing >= 0;
    case 0x1b: return sc <= 10 || jump;
    case 0x1c: return queued || turn;
    default: return false;
    }
}

/* Determine Remaining (FUN_088456e4): b4 0 the readied weapon's rounds (0 with none
 * readied or its mount broken off), 1-5 that slot's rounds (0 if broken off), 6 and
 * up the uses left of option slot b4 - 6; against the 16-bit b2 (FUN_08a184f0). */
static int t_judge_remaining(PgChipTarget *t, int what, int value, int how)
{
    Oke *o = O(t);
    int n = 0;
    if (what == 0) {
        int w = o->readied;
        if (w >= 0 && w < 5 && !weapon_lost(o, w))
            n = o->ammo[w];
    } else if (what <= 5) {
        n = weapon_lost(o, what - 1) ? 0 : o->ammo[what - 1];
    } else if (what - 6 < OKE_OPTIONS) { /* the game reads past slot 3 unchecked */
        n = o->option_uses[what - 6];
    }
    return compare(n, value, how);
}

/* Assess Target Movement (FUN_08846c94), with a lock: b2 0-8 the target's action
 * category (2 means 0x1c: turning or a turn queued), 9 its shield option (type 9)
 * runs, 10 its heat is over the limit (FUN_0883d8e0 > 1), 11 it has this OKE locked. */
static int t_judge_target_movement(PgChipTarget *t, int what)
{
    Oke *o = O(t), *e = lock_target(o);
    if (!e)
        return 0;
    if (what < 9)
        return action_category(e, what == 2 ? 0x1c : what);
    if (what == 9)
        return option_running(e, 9);
    if (what == 10)
        return e->heat_max > 0 && (float)e->heat / (float)e->heat_max > 1.0f;
    if (what == 11)
        return e->locked && e->target == o->index;
    return 0;
}

/* Assess Target Code (FUN_08846de8): the target's body id (hardware +0x240) is b2, or
 * for b2 0x25 and up its body class (body table -4, FUN_089ee008) is b2 - 0x25.
 * Without a lock, a negative b2 (0x80-0xFF) is true. */
static int t_judge_target_code(PgChipTarget *t, int b2)
{
    Oke *o = O(t), *e = lock_target(o);
    int code = (int8_t)b2;
    if (!e)
        return code < 0;
    int32_t body;
    memcpy(&body, e->rec.hardware + 0x240, sizeof body);
    if (body == code)
        return 1;
    if (code > 0x24) {
        int cls = word_at(BODY_TABLE - 4 + (uint32_t)body_of(e) * 0x68, 5);
        return cls == code - 0x25;
    }
    return 0;
}

/* Assess Target Lock-On Alert (FUN_08846ed0 -> FUN_0881f400): how many live OKEs, of
 * either team, have this OKE as their lock; "at least" b2. */
static int t_judge_target_alert(PgChipTarget *t, int at_least)
{
    Oke *o = O(t);
    Battle *b = o->battle;
    int n = 0;
    for (int i = 0; i < b->count; i++) {
        const Oke *e = &b->oke[i];
        if (oke_alive(e) && e->locked && e->target == o->index)
            n++;
    }
    return compare(n, at_least, 0);
}

/* Assess Target Weapon (FUN_08846f34): the EQUIPMENT_ABILITY (weapon table +4) of
 * the target's weapon slot b2 is b3; b3 15 means any of 15-18, and b3 16 is also
 * true when that slot has a weapon whose mount is broken off. Slots past the body's
 * weapon count (body table +0x18) read 0. */
static int weapon_ability(const Oke *e, int slot)
{
    int count = word_at(BODY_TABLE + (uint32_t)body_of(e) * 0x68 + 0x18, 5);
    if (slot < 0 || slot >= count || slot >= 5)
        return 0;
    return word_at(WEAPON_ABILITY + (uint32_t)e->weapon[slot] * 20, 0);
}

static int t_judge_target_weapon(PgChipTarget *t, int b2, int want)
{
    Oke *o = O(t), *e = lock_target(o);
    int slot = (int8_t)b2;
    if (!e)
        return 0;
    int ability = weapon_ability(e, slot);
    if (want == 16 && ability != 0 && weapon_lost(e, slot))
        return 1;
    if (want == 15)
        return ability > 14 && ability < 19;
    return ability == want;
}

/* A segment against an oriented box (slabs along its three axes). */
static bool segment_hits_box(const float a[3], const float b[3], const OkeObb *box)
{
    float t0 = 0.0f, t1 = 1.0f;
    for (int k = 0; k < 3; k++) {
        const float *ax = box->ax[k];
        float pa = (a[0] - box->c[0]) * ax[0] + (a[1] - box->c[1]) * ax[1] + (a[2] - box->c[2]) * ax[2];
        float da = (b[0] - a[0]) * ax[0] + (b[1] - a[1]) * ax[1] + (b[2] - a[2]) * ax[2];
        if (fabsf(da) < 1e-6f) {
            if (fabsf(pa) > box->h[k])
                return false;
            continue;
        }
        float e0 = (-box->h[k] - pa) / da, e1 = (box->h[k] - pa) / da;
        if (e0 > e1) {
            float s = e0;
            e0 = e1;
            e1 = s;
        }
        t0 = fmaxf(t0, e0);
        t1 = fminf(t1, e1);
        if (t0 > t1)
            return false;
    }
    return true;
}

/* A bone's point in the field (x, height, y); the OKE's foot point without one. */
static void bone_point(const Oke *o, int bone, float out[3])
{
    float p[3];
    if (bone >= 0 && o->motion.skel_ok && oke_skel_bone(o->motion.s, &o->motion.cur, bone, p)) {
        to_field(o, p, out);
        return;
    }
    out[0] = o->x;
    out[1] = o->motion.h;
    out[2] = o->y;
}

/* FUN_08860f50: does the ground cross the segment (x, height, y)? The game tests the
 * land's triangles, from above only. The port follows the ground's height along the
 * segment every 0.5 units (a cell is far wider), so a ridge that sticks up less than its
 * slope makes in half of that can be missed. */
static bool ground_blocks(const Battle *b, const float from[3], const float to[3])
{
    int n = (int)(hypotf(to[0] - from[0], to[2] - from[2]) * 2.0f) + 1;
    float last = from[1] - ground_at(b, from[0], from[2]);
    for (int i = 1; i <= n; i++) {
        float u = (float)i / (float)n;
        float over = from[1] + (to[1] - from[1]) * u -
                     ground_at(b, from[0] + (to[0] - from[0]) * u, from[2] + (to[2] - from[2]) * u);
        if (last >= 0.0f && over <= 0.0f && over < last)
            return true;
        last = over;
    }
    return false;
}

/* FUN_088612b0: does the box round an OKE's hit boxes (+0xb164, FUN_0883f618) touch the
 * segment? Only OKEs of team 0x08bd7804[side][0] count, its own: a team-mate in the way
 * blocks, another enemy doesn't. */
static bool oke_blocks(const Oke *o, const float from[3], const float to[3])
{
    const Battle *b = o->battle;
    int team = word_at(LOF_TEAM + (uint32_t)o->side * 8, o->side);
    for (int i = 0; i < b->count; i++) {
        const Oke *c = &b->oke[i];
        if (c == o || c->wrecked || (team >= 0 && c->side != team))
            continue;
        float lo[3], hi[3], g = ground_at(b, c->x, c->y);
        oke_bounds(c, lo, hi);
        OkeObb box = {.ax = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        for (int k = 0; k < 3; k++) {
            box.c[k] = (lo[k] + hi[k]) * 0.5f + (k == 1 ? g : 0.0f);
            box.h[k] = (hi[k] - lo[k]) * 0.5f;
        }
        if (segment_hits_box(from, to, &box))
            return true;
    }
    return false;
}

static void scenery_obb_at(const Scenery *o, int k, float ground, OkeObb *out);

/* FUN_08861094: does a box of one of the stage's standing objects? */
static bool scenery_blocks(const Battle *b, const float from[3], const float to[3])
{
    for (int i = 0; i < b->n_scenery; i++) {
        const Scenery *s = &b->scenery[i];
        for (int k = 0; s->state < 2 && k < s->n_box[s->state]; k++) {
            OkeObb box;
            scenery_obb_at(s, k, 0.0f, &box);
            if (segment_hits_box(from, to, &box))
                return true;
        }
    }
    return false;
}

/* Assess Line of Fire (FUN_08847320): 0 without a lock. From the readied weapon's bone
 * (WEAPON2's second number, +0x9794; the BODYBONE, +0x9700, when none is readied) to
 * the point aimed at on the target (FUN_08841a30): b2 0 the ground in the way, 1 an OKE,
 * 2 one of the stage's objects, 3 any of them. */
static int t_judge_line_of_fire(PgChipTarget *t, int what)
{
    Oke *o = O(t), *e = lock_of(o);
    const Battle *b = o->battle;
    const OkeScripts *sc = o->motion.s;
    if (!e || what > 3)
        return 0;
    int w = o->readied;
    float from[3], to[3];
    bone_point(o, !sc ? -1 : w >= 0 && w < OKE_MOUNTS ? sc->mount_aim[w] : sc->body_bone, from);
    from[1] += ground_at(b, o->x, o->y);
    target_aim_point(o, e, to);
    return ((what == 0 || what == 3) && ground_blocks(b, from, to)) ||
           ((what == 1 || what == 3) && oke_blocks(o, from, to)) ||
           ((what == 2 || what == 3) && scenery_blocks(b, from, to));
}

/* Change Sight Location (FUN_088471f0): with a lock, +0x9f80 = b2 - 1; otherwise
 * refused (0xC). It is the part of the target the OKE aims at (FUN_0883e2c4, see
 * aim_target_point): -1 the body, 0-4 the weapon on that mount while it is fitted and
 * its part still has HP. The sight, the gun's aim height, the launcher lob and the
 * bullets' homing (+0x1ac) take it. */
static int t_sight_location(PgChipTarget *t, int b2)
{
    Oke *o = O(t);
    if (!lock_target(o))
        return 0xC;
    o->sight_part = b2 - 1;
    return 0;
}

/* Activate Option (FUN_08844f28): option slot b2. 10 with no uses left, 11 while it
 * still runs; otherwise a use is spent and the timer gains the part's frames / 30 s.
 * The body's option sound plays (FUN_089f26c0). */
static int t_activate_option(PgChipTarget *t, int slot)
{
    Oke *o = O(t);
    if (slot < 0 || slot >= OKE_OPTIONS || o->option_uses[slot] == 0)
        return 10;
    if (o->option_left[slot] > 0.0f)
        return 0xB;
    o->option_uses[slot]--;
    int id = o->option_id[slot];
    int frames = id >= 0 && id < OPTION_PARTS ? word_at(OPTION_FRAMES + 4u * (uint32_t)id, 0) : 0;
    o->option_left[slot] += (float)frames * (1.0f / 30.0f);
    emit_body(o, BODY_OPTION);
    return 0;
}

/* Alert (FUN_08848474 -> FUN_08900e1c on +0xb56c): display type b3 and sound type b2,
 * each for b4 seconds; 5 turns that one off. Always accepted. A sound of another type
 * than the last one starts at once and cuts the last one's beep off (battle_alert.c). */
static int t_alert(PgChipTarget *t, int sound, int display, int secs)
{
    Oke *o = O(t);
    o->alert_display = display == 5 ? -1 : display;
    o->alert_display_left = display == 5 ? 0.0f : (float)secs;
    if (sound == 5) {
        o->alert_sound = -1;
        o->alert_sound_left = 0.0f;
    } else {
        if (sound != o->alert_last)
            o->alert_new = true;
        o->alert_last = o->alert_sound = sound;
        o->alert_sound_left = (float)secs;
    }
    if (g_battle_debug_actions)
        SDL_Log("[actions] oke%d alert: display %d, sound %d, %d s", o->index, display, sound, secs);
    return 0;
}

/* Change Camera View (FUN_08847dbc): the camera manager's mode b2 (0-6; 7 steps to
 * the next one) with b3. The game acts only when the camera follows this OKE; the
 * port keeps the request for battle.c. Always accepted. */
static int t_camera_view(PgChipTarget *t, int mode, int b3)
{
    Oke *o = O(t);
    Battle *b = o->battle;
    b->camera_mode = mode == 7 ? (b->camera_mode < 0 ? 1 : (b->camera_mode + 1) % 7) : mode;
    b->camera_b3 = b3;
    b->camera_from = o->index;
    if (g_battle_debug_actions)
        SDL_Log("[actions] oke%d camera view: mode %d, %d", o->index, mode, b3);
    return 0;
}


/* Appends "name(args)=result" with the chip that asked for it to this frame's note. */
static int note_action(PgChipTarget *t, const char *name, int a, int b, int result)
{
    Oke *o = O(t);
    if (!g_battle_debug_actions)
        return result;
    const PgChipProgram *p = &o->vm.prog[o->vm.current];
    const PgChipCommand *c = p->chips && p->width > 0 ? &p->chips[p->current] : NULL;
    int left = (int)sizeof o->dbg - o->dbg_len;
    if (left > 1 && c) {
        int n = snprintf(o->dbg + o->dbg_len, (size_t)left, "%schip p%d (%d,%d) 0x%02X b2=%d b3=%d -> %s(%d,%d)=%d",
                         o->dbg_len ? "; " : "", p->id, p->current / p->width, p->current % p->width,
                         pgchip_type(c), c->b[2], c->b[3], name, a, b, result);
        o->dbg_len += n < left ? n : left - 1;
    }
    return result;
}

static int t_halt_action(PgChipTarget *t, int c) { return note_action(t, "halt", c, 0, do_halt_action(t, c)); }
static int t_move(PgChipTarget *t, int d, int n) { return note_action(t, "move", d, n, do_move(t, d, n)); }
static int t_rotate(PgChipTarget *t, int d, int n) { return note_action(t, "rotate", d, n, do_rotate(t, d, n)); }
static int t_jump(PgChipTarget *t, int d) { return note_action(t, "jump", d, 0, do_jump(t, d)); }
static int t_quick_move(PgChipTarget *t, int d) { return note_action(t, "quick_move", d, 0, do_quick_move(t, d)); }
static int t_quick_rotate(PgChipTarget *t, int d) { return note_action(t, "quick_rotate", d, 0, do_quick_rotate(t, d)); }
static int t_attack(PgChipTarget *t, int k) { return note_action(t, "attack", k, 0, do_attack(t, k)); }
static int t_defense(PgChipTarget *t, int k, int b3) { return note_action(t, "defense", k, b3, do_defense(t, k, b3)); }
static int t_special_move(PgChipTarget *t, int k) { return note_action(t, "special", k, 0, do_special_move(t, k)); }

/* At the start: who drives each OKE, and the chip that makes it manual. */
static void debug_control(const Oke *o)
{
    char why[64] = "no pad chip: the program alone";
    for (int p = 0; p < PGCHIP_PROGRAM_MAX && o->manual; p++) {
        PgChipArea a = pgchip_area((SoftwareDataBase *)&o->rec.software, p);
        for (int i = 0; i < a.width * a.width; i++) {
            int type = pgchip_type(&a.chips[i]);
            if (type == 9 || type == 0x1B || type == 0x1C || (type == 5 && a.chips[i].b[3] >= 0x26 && a.chips[i].b[3] <= 0x28)) {
                snprintf(why, sizeof why, "pad chip 0x%02X at p%d (%d,%d)", type, p, i / a.width, i % a.width);
                p = PGCHIP_PROGRAM_MAX;
                break;
            }
        }
    }
    SDL_Log("[actions] oke%d side %d \"%.24s\": %s (%s)", o->index, o->side, (const char *)o->rec.header + 4,
            o->manual ? "manual, the pad drives it" : "program", why);
}

/* After the OKE's step: one line when it ran an action chip, or its script, pose
 * command, queued turn or armed segments changed. */
static void debug_frame(Battle *b, Oke *o)
{
    /* An attack (scripts 0x22-0x24): a line every frame with the distance from where
     * it started, along its heading then and across, the height and the speeds. */
    int sc = o->motion.script;
    if (sc >= 0x22 && sc <= 0x24) {
        if (o->dbg_attack != sc) {
            o->dbg_attack = sc;
            o->dbg_attack_x = o->x;
            o->dbg_attack_y = o->y;
            o->dbg_attack_heading = o->heading;
            o->dbg_attack_top = 0.0f;
            o->dbg_attack_t0 = b->time;
        }
        float ah = o->dbg_attack_heading * DEG, dx = o->x - o->dbg_attack_x, dy = o->y - o->dbg_attack_y;
        float along = dx * sinf(ah) - dy * cosf(ah), across = dx * cosf(ah) + dy * sinf(ah);
        float vf = o->motion.vx * sinf(ah) - o->motion.vy * cosf(ah);
        o->dbg_attack_top = fmaxf(o->dbg_attack_top, o->motion.h);
        SDL_Log("[attack] t=%u oke%d script 0x%02X %.3f s pc %d | moved %.2f along, %.2f across | height %.2f "
                "(top %.2f) %s | speed along %.1f up %.1f",
                (unsigned)b->tick, o->index, sc, b->time - o->dbg_attack_t0, o->motion.pc, along, across, o->motion.h,
                o->dbg_attack_top, o->motion.airborne ? "airborne" : "grounded", vf, o->motion.vz);
    } else if (o->dbg_attack >= 0) {
        SDL_Log("[attack] t=%u oke%d script 0x%02X ended after %.3f s", (unsigned)b->tick, o->index, o->dbg_attack,
                b->time - o->dbg_attack_t0);
        o->dbg_attack = -1;
    }
    int segs = 0;
    for (int n = 0; n < OKE_ATTACKS; n++)
        segs |= (o->seg_on[n] ? 1 : 0) << n;
    int queue = o->motion.turn_queue;
    if (!o->dbg_len && o->motion.script == o->dbg_script && o->motion.pc == o->dbg_pc && queue == o->dbg_queue &&
        segs == o->dbg_segs)
        return;
    float fwd = 0.0f, left = 0.0f;
    float h = o->heading * DEG, f[2] = {sinf(h), -cosf(h)}, r[2] = {cosf(h), sinf(h)};
    for (int ch = 0; ch < 4; ch++)
        if (o->motion.push_t[ch] > 0.0f) {
            fwd += o->motion.push[ch][0] * f[0] + o->motion.push[ch][1] * f[1];
            left -= o->motion.push[ch][0] * r[0] + o->motion.push[ch][1] * r[1];
        }
    float spin = (o->motion.spin_t[0] > 0.0f ? o->motion.spin[0] : 0.0f) +
                 (o->motion.spin_t[1] > 0.0f ? o->motion.spin[1] : 0.0f);
    SDL_Log("[actions] t=%u oke%d %s pad=%04X | %s | script 0x%02X pc %d/%d turn-queue %d | push fwd %.0f left %.0f "
            "spin %.0f | segs 0x%X | at %.1f,%.1f heading %.1f",
            (unsigned)b->tick, o->index, o->manual ? "manual" : "program",
            o->manual ? (unsigned)(b->pad_buttons & 0xFFFF) : 0u, o->dbg_len ? o->dbg : "-", o->motion.script,
            o->motion.pc, o->motion.s && o->motion.script >= 0 ? o->motion.s->count[o->motion.script] : 0, queue, fwd,
            left, spin, segs, o->x, o->y, o->heading);
    o->dbg_len = 0;
    o->dbg[0] = 0;
    o->dbg_script = o->motion.script;
    o->dbg_pc = o->motion.pc;
    o->dbg_queue = queue;
    o->dbg_segs = segs;
}

static const PgChipTargetOps k_oke_ops = {
    .timestamp = t_timestamp,
    .halt_start = t_halt_start,
    .halt_finished = t_halt_finished,
    .action_finished = t_action_finished,
    .fire_finished = t_fire_finished,
    .halt_action = t_halt_action,
    .move = t_move,
    .rotate = t_rotate,
    .jump = t_jump,
    .quick_move = t_quick_move,
    .quick_rotate = t_quick_rotate,
    .attack = t_attack,
    .defense = t_defense,
    .special_move = t_special_move,
    .set_altitude = t_set_altitude,
    .select_fire = t_select_fire,
    .firing_direction = t_firing_direction,
    .activate_option = t_activate_option,
    .judge_remaining = t_judge_remaining,
    .judge_area = t_judge_area,
    .scan_oke = t_scan_oke,
    .scan_obstacles = t_scan_obstacles,
    .scan_projectiles = t_scan_projectiles,
    .judge_status = t_judge_status,
    .judge_action = t_judge_action,
    .judge_random = t_judge_random,
    .judge_time = t_judge_time,
    .lock_on = t_lock_on,
    .cancel_lock_on = t_cancel_lock_on,
    .judge_target_location = t_judge_target_location,
    .judge_location_from_target = t_judge_location_from_target,
    .judge_target_movement = t_judge_target_movement,
    .judge_target_code = t_judge_target_code,
    .judge_target_alert = t_judge_target_alert,
    .judge_target_weapon = t_judge_target_weapon,
    .auto_rotate = t_auto_rotate,
    .sight_location = t_sight_location,
    .judge_line_of_fire = t_judge_line_of_fire,
    .input_counter = t_input_counter,
    .control_counter = t_control_counter,
    .counter_lock_on = t_counter_lock_on,
    .counter_reticle = t_counter_reticle,
    .judge_counter = t_judge_counter,
    .send_counter = t_send_counter,
    .receive_counter = t_receive_counter,
    .camera_view = t_camera_view,
    .judge_button_assign = t_judge_button_assign,
    .button_input = t_button_input,
    .judge_analog = t_judge_analog,
    .start_reticle = t_start_reticle,
    .move_reticle = t_move_reticle,
    .shoot_reticle = t_shoot_reticle,
    .alert = t_alert,
};

/* The body's movement type and flight (FUN_08820d44 when the OKE is made, with
 * FUN_0884b7ec inside FUN_0883d088): movement type (body table word -4,
 * FUN_089ee008) 2 hovers at 1.5 (+0xb68c = 1.5), 4 flies at its start height clamped
 * to 20-100 and rounded up to tens; either is "flying" (+0xb688 = 1) unless the
 * stage's gravity kind is 2 (FUN_0885fcd4: the bullet gravity scale is above 1
 * there). k and the climb and sink caps (+0xb690 / +0xb694 / +0xb698) are the body
 * table's 0x08c14dc8 / dcc / dd0 (FUN_089ed8f8 / _920 / _948): +0x44 / +0x48 / +0x4c
 * of the port's row, which starts at 0x08c14d84 (before 2026-12-20 the port read
 * +0x48 / +0x4c / +0x50, one word late: body 25 got k 20, caps 20 / 30 instead of
 * 16, 20 / 20). Where it starts (FUN_08869a28): a flyer 10 over the land's highest
 * point (scene +0x4b84), everything else on the ground. It starts still and NOT in
 * the air (+0xb6ac = 0): FUN_0884b7ec sets +0xb6ac from +0xb68c before the
 * altitude is set, so a flyer climbs from there and overshoots (PPSSPP, Windows,
 * 2026-12-20: body 25 from 10.53 to 25.4 at 1.3 s, then settles near 20), and a
 * hover rises from the ground. */
static void flight_setup_oke(Oke *o, int body, float x, float y)
{
    OkeMotion *m = &o->motion;
    uint32_t row = BODY_TABLE + (uint32_t)body * 0x68;
    m->move_type = word_at(row - 4, 0);
    m->tilts = m->move_type == 3 && body_of(o) != 0x24; /* FUN_08840130 */
    m->alt_k = float_at(row + 0x44, 0.0f);
    m->alt_up = float_at(row + 0x48, 0.0f);
    m->alt_down = float_at(row + 0x4c, 0.0f);
    float ground = ground_at(o->battle, x, y);
    m->ground = ground;
    m->altitude = 0.0f;
    float start = ground;
    if (m->move_type == 2) {
        m->altitude = 1.5f;
    } else if (m->move_type == 4) {
        start = o->battle->land_top + 10.0f;
        int a = (int)start;
        a = a < 20 ? 20 : a > 100 ? 100 : a;
        m->altitude = (float)((a + 9) / 10 * 10);
    }
    m->flying = (m->move_type == 2 || m->move_type == 4) && !(o->battle->bullet_gravity > 1.0f);
    m->powered = true;
    if (m->s) {
        m->h = start > ground ? start - ground : 0.0f;
        m->vz = 0.0f;
        m->airborne = false;
        m->air_time = 0.0f;
    }
}

static void oke_init(Oke *o, Battle *b, int side, float x, float y, float heading)
{
    o->base.ops = &k_oke_ops;
    o->battle = b;
    o->side = side;
    o->x = x;
    o->y = y;
    o->heading = heading;
    int32_t body, hw_heat, armour_part;
    memcpy(&body, o->rec.hardware + 0x240, sizeof body); /* FUN_089ed210 */
    memcpy(&hw_heat, o->rec.hardware + 0x29c, sizeof hw_heat);
    memcpy(&armour_part, o->rec.hardware + 0x280, sizeof armour_part);
    memcpy(&o->armour_type, o->rec.hardware + 0x284, sizeof o->armour_type);
    /* The body table at 0x08c14d84 (0x68 per type): +0 max HP, +0x10 heat limit. */
    uint32_t bt = 0x00410D84u + (uint32_t)(body >= 0 && body < 64 ? body : 0) * 0x68;
    o->hp_max = word_at(bt, 800);
    if (o->hp_max <= 0)
        o->hp_max = 800;
    o->hp = o->hp_max;
    o->heat = 0;
    o->heat_max = word_at(bt + 0x10, 1000) * (200 - hw_heat) / 100; /* FUN_089ed718 */
    if (o->heat_max <= 0)
        o->heat_max = 1000;
    o->armour = armour_part >= 0 && armour_part < 12 ? word_at(0x003D1EDCu + (uint32_t)armour_part * 12, 0) : 0;
    o->stagger = word_at(bt + 0x30, 40);
    o->react_left = o->down_left = 0.0f;
    o->push_x = o->push_y = o->push_spin = 0.0f;
    float as = float_at(bt + 0x50, 30.0f), ms = float_at(bt + 0x54, 20.0f); /* FUN_089ed9c0 / _9e8 */
    o->aim_speed = as > 0.0f && as < 360.0f ? as : 30.0f;
    o->mark_speed = ms > 0.0f && ms < 1000.0f ? ms : 20.0f;
    o->sight_yaw = o->sight_goal = o->sight_goal_prev = o->sight_step = o->sight_bonus = 0.0f;
    o->sight_pitch = o->pitch_goal = o->pitch_goal_prev = o->pitch_step = o->pitch_bonus = 0.0f;
    o->sight_dist = 200.0f;
    o->readied = -1;
    o->sight_script = -1;
    o->pitch_held = false; /* FUN_0883bdec: +0x4 = 0 */
    o->held_pitch = 0.0f;
    o->aiming = false;
    o->aim_mode = 0;
    o->lead_ok = false;
    o->gun_raise = o->sight_hold = 0.0f;
    o->raise_rate = 2.0f * (float)word_at(bt + 0x38, 160) / 100.0f; /* FUN_089ed880 */
    o->settled = false;
    o->settled_t = o->raised_t = 0.0f;
    o->pod_slot = 4;
    o->pod_rounds = o->pod_weapon = 0;
    /* FUN_089eec7c(FUN_089ed6b0): the body's energy x the card's Energy setting. */
    o->energy = o->energy_max = (float)oke_energy_amount(&o->rec);
    if (o->energy_max <= 0.0f) /* every body has some; 0 only without the EBOOT's tables */
        o->energy = o->energy_max = 3000.0f;
    o->energy_clock = o->regen_clock = o->fire_clock = 0.0f;
    o->last_x = x;
    o->last_y = y;
    o->vel_x = o->vel_y = 0.0f;
    o->sight_clock = o->chip_clock = o->mark_bonus = 0.0f;
    sight_mark_clear(o);
    oke_motion_reset(&o->motion, oke_scripts_get(body));
    if (b->gravity > 0.0f) /* CBattleOke +0xb6b4 from the stage (FUN_0883eef8) */
        o->motion.gravity = b->gravity;
    flight_setup_oke(o, body, x, y);
    /* FUN_0883d088 -> CRagdoll::Setup (FUN_08a3a5fc): the stage's gravity, the card's
     * weight (FUN_089edebc), the movement type and the body */
    o->rag_on = false;
    o->rag_ok = ragdoll_setup(&o->rag, o->motion.s, o->motion.gravity, (float)oke_weight(&o->rec),
                              o->motion.move_type, body);
    /* FUN_089ed970 / FUN_089ed998: the body's turn during a walk, an int word read
     * as the turn command's value (FUN_08848844 converts it to float). */
    o->motion.walk_turn[0] = (float)word_at(BODY_TABLE + (uint32_t)body * 0x68 + 0x3c, 0);
    o->motion.walk_turn[1] = (float)word_at(BODY_TABLE + (uint32_t)body * 0x68 + 0x40, 0);
    o->dbg_queue = -2; /* the first frame is logged */
    o->dbg_attack = -1;
    o->scripted = false;
    memset(o->seg_ok, 0, sizeof o->seg_ok);
    memset(o->seg_on, 0, sizeof o->seg_on);
    o->overkill = 0;
    for (int k = 0; k < OKE_BONES; k++) {
        o->spark_wait[k] = SPARK_NEVER;
        o->spark_left[k] = 0.0f;
        o->spark_fx[k] = -1;
    }
    o->heat_fx = o->smoke_fx = o->flame_fx = 0.0f;
    o->wreck_left = -1.0f; /* +0xa094 starts at -1 (FUN_0884c... reset) */
    o->wrecked = o->escaped = false;
    o->melee_hits = 0;
    memset(o->counters, 0, sizeof o->counters);
    setup_options(o);
    o->sight_part = -1; /* +0x9f80 = -1 at the start */
    o->auto_rot = o->auto_turning = false; /* +0xb118 = 0 at the start */
    o->obs_move_on = o->obs_turn_on = false;
    o->alert_display = o->alert_sound = o->alert_last = -1;
    o->alert_new = false;
    memset(o->ev_empty, 0, sizeof o->ev_empty);
    memset(o->ev_broken, 0, sizeof o->ev_broken);
    o->ev_shield = 0;
    o->out_time = 0.0f;
    o->alert_display_left = o->alert_sound_left = 0.0f;
    o->home_t = 0.0f;
    o->attack_target = -1;
    for (int i = 0; i < 5; i++) {
        memcpy(&o->weapon[i], o->rec.hardware + 0x258 + 4 * i, sizeof(int32_t));
        memcpy(&o->ammo[i], o->rec.hardware + 0x26c + 4 * i, sizeof(int32_t));
        if (o->weapon[i] < 0 || o->weapon[i] >= 60)
            o->weapon[i] = 0;
    }
    o->firing = -1;
    setup_parts(o);
    int cpu = oke_cpu_part(&o->rec);
    o->cpu_part = cpu;
    pgchip_setup(&o->vm, &o->rec, battle_chip_speed(cpu));
    SDL_Log("[battle] side %d: CPU part %d, %d chips/s, main program %dx%d", side, cpu, o->vm.speed,
            o->vm.prog[0].width, o->vm.prog[0].width);
}


/* The load percent CBattleOke keeps at +0x10 (FUN_0884fa9c sets it every frame), which
 * scales the motion scripts (oke_script.c, OkeMotion.load).
 *   FUN_088415a0: the weight now x 100 / the payload (FUN_089ed624), with the part
 *   over or under 100 halved. The weight now is the body (FUN_089ed5fc), the energy
 *   (FUN_089edbd4: 200 per 1000), armour and added armour (FUN_089edcc0 with 0), each
 *   weapon slot with the ammunition left (FUN_089edc3c) and the options and CPU
 *   (FUN_089ede44).
 *   FUN_088416dc: from 100, +10 for each running option of part 2 or 3, -20 for one
 *   running part 6 (-40 for two or more), + (20 - HP%) under 20% HP; then
 *   x the weight percent / 100, held to 50-180.
 * The energy is what is left now (it used to be the card's before the port spent it). */
static int weight_percent(const Oke *o)
{
    const OkeDataBase *c = &o->rec;
    int body = body_of(o), payload = oke_payload(c);
    if (payload <= 0)
        return 100;
    /* FUN_089edbd4 with the energy left: 200 per 1000 */
    int w = body_weight(body) + (int)o->energy * 200 / 1000 + armor_weight(c, hw_get(c, 0x280)) +
            add_armor_weight(c, hw_get(c, 0x284));
    for (int i = 0; i < body_weapons(body) && i < 5; i++)
        w += weapon_weight(o->weapon[i], o->ammo[i]);
    for (int i = 0; i < o->option_slots; i++)
        w += option_weight(o->option_id[i]);
    w += cpu_weight(hw_get(c, 0x288));
    int pct = w * 100 / payload;
    if (pct < 100)
        pct = 100 - (100 - pct) / 2;
    else if (pct > 100)
        pct = (pct - 100) / 2 + 100;
    return pct;
}

static int load_percent(const Oke *o)
{
    int pct = weight_percent(o);
    int base = 100, fast = 0;
    for (int i = 0; i < OKE_OPTIONS; i++) {
        if (o->option_left[i] <= 0.0f)
            continue;
        if (o->option_id[i] == 6)
            fast++;
        else if (o->option_id[i] > 1 && o->option_id[i] < 4)
            base += 10;
    }
    if (fast > 0)
        base -= fast > 1 ? 40 : 20;
    int hp = oke_hp_percent(o);
    if (hp < 20)
        base += 20 - hp;
    int v = base * pct / 100;
    return v < 50 ? 50 : v < 180 ? v : 180;
}

/* ---- Energy (CBattleOke +8) ----
 * FUN_088414b8 spends `amount` x the engine output (FUN_089ed528: the card's Output
 * setting +0x2a0, plus (output - 100)^2 / 10 above 100) / 100 x (W + 2 (W - 100)^2
 * above 100) / 100, where W is the weight percent (+0xb160, FUN_088415a0); it stops at
 * 0. What spends it:
 *   - every 30 Hz frame (FUN_08851d30, FUN_088410ac): the entry of 0x08bd1870 (one
 *     float per script: 0.01 idle, 0.1 walks, 0.8 the 0xf-0x21 moves, 1.5 attacks...)
 *     for the body's script, the queued turn (+0xb59c) and the weapon script;
 *   - each push and turn command (oke_script.c, OkeMotion.energy_used);
 *   - a railgun round, 10 (shoot);
 *   - each running option of part 1 or 6-10, 0.5 a frame; at 0 it stops.
 * What gives it back, up to the start value (FUN_089ed6b0): a running Extra Energy
 * Tank (part 5), 2 a frame; Regeneration Armor (added armour 7), 8 each second
 * (+0xb134). */
#define ACTION_ENERGY 0x003CD870u /* 0x08bd1870 */
#define ACTION_ENERGY_COUNT 97

static void spend_energy(Oke *o, float amount)
{
    if (amount <= 0.0f)
        return;
    int out = hw_get(&o->rec, 0x2a0);
    if (out > 100)
        out += (out - 100) * (out - 100) / 10;
    float w = (float)weight_percent(o);
    float extra = w > 100.0f ? (w - 100.0f) * (w - 100.0f) * 2.0f : 0.0f;
    o->energy -= amount * ((float)out / 100.0f) * ((w + extra) / 100.0f);
    if (o->energy < 1e-5f)
        o->energy = 0.0f;
}

static float action_energy(int script)
{
    if (script < 0 || script >= ACTION_ENERGY_COUNT)
        return 0.0f;
    float v = float_at(ACTION_ENERGY + 4u * (uint32_t)script, 0.0f);
    return v >= 0.0f && v < 100.0f ? v : 0.0f;
}

static void energy_frame(Oke *o)
{
    if (o->hp <= 0)
        return;
    /* Regeneration Armor */
    if (o->armour_type == 7) {
        if (o->regen_clock >= 1.0f) {
            o->energy = fminf(o->energy + 8.0f, o->energy_max);
            o->regen_clock -= 1.0f;
        }
        o->regen_clock += 1.0f / 30.0f;
    }
    for (int i = 0; i < o->option_slots; i++)
        if (o->option_id[i] == 5 && o->option_left[i] > 0.0f)
            o->energy = fminf(o->energy + 2.0f, o->energy_max);
    /* Self-Repair (option 2, FUN_08851d30's 30 Hz loop): +1 HP a frame, up to the
     * body's HP (FUN_089ed5d4). */
    for (int i = 0; i < o->option_slots; i++)
        if (o->option_id[i] == 2 && o->option_left[i] > 0.0f && o->hp < o->hp_max)
            o->hp++;
    /* Cooling, each frame: the cooling part's value (0x08bd5ee0 + part x 0xc, the
     * card's +0x280), +1 with armour type 4, +10 for each running Self-Cooling
     * (option 3), and the stage's radiation (+0xb15c), off the heat, down to 0. */
    {
        int32_t part;
        memcpy(&part, o->rec.hardware + 0x280, sizeof part);
        int cool = part >= 0 && part < 64 ? word_at(0x003D1EE0u + (uint32_t)part * 0xc, 0) : 0;
        if (o->armour_type == 4)
            cool += 1;
        for (int i = 0; i < o->option_slots; i++)
            if (o->option_id[i] == 3 && o->option_left[i] > 0.0f)
                cool += 10;
        o->heat -= cool + o->battle->radiation;
        if (o->heat < 0)
            o->heat = 0;
    }
    /* Overheating (FUN_0884f... with the model's colour, then FUN_0883d7f4): over
     * the heat limit (FUN_089ed718) 1 HP a frame, at 119% or more 2. */
    if (o->heat > o->heat_max)
        lose_hp(o, o->heat >= o->heat_max * 0x77 / 100 ? 2 : 1);
    /* The scripts playing (FUN_088410ac): the main script, the queued turn and the
     * weapon layer's script (FUN_0883eff4(o, 1)), each charged, so a walk with a
     * fire script on top costs both. A readied weapon (Start Reticle) holds its aiming
     * pose 0x2f + slot in the weapon layer (aim_hold()) until it is put away, so that
     * script counts while no fire script plays (0.1 a frame). Checked against PPSSPP
     * 2026-12-07: a readied Moonlight standing still spent ~3.3 a second, idle alone
     * ~0.27. */
    int sc = main_script(o), body = sc, weapon = 0;
    if (!o->motion.s) {
        body = o->act == ACT_MOVE ? 1 : o->act == ACT_TURN ? 5 : 0; /* stand-in kinematics */
        if (o->firing >= 0)
            weapon = 0x2a + o->firing;
        else if (o->readied >= 0 && o->readied < 5)
            weapon = 0x2f + o->readied;
    } else if (o->motion.wscript > 0) {
        weapon = o->motion.wscript;
    }
    float cost = action_energy(body);
    if (o->motion.s && o->motion.turn_queue >= 0)
        cost += action_energy(o->motion.turn_queue);
    if (weapon > 0)
        cost += action_energy(weapon);
    cost += o->motion.energy_used;
    o->motion.energy_used = 0.0f;
    spend_energy(o, cost);
    /* FUN_08851d30's option loop: options 1 and 6-10 cost 0.5 energy (out of it,
     * the option stops) and 2 heat; Self-Destruct (4) 200 heat; once a Self-Destruct
     * has run out with no uses left, the OKE is destroyed (HP 0, FUN_08861d34). */
    for (int i = 0; i < o->option_slots; i++) {
        int id = o->option_id[i];
        if (o->option_left[i] > 0.0f) {
            if (id == 1 || (id >= 6 && id <= 10)) {
                spend_energy(o, 0.5f);
                if (o->energy <= 0.0f) {
                    o->option_left[i] = 0.0f;
                    continue;
                }
                add_heat(o, 2);
            } else if (id == 4) {
                add_heat(o, 200);
            }
        } else if (id == 4 && o->option_uses[i] == 0 && o->hp > 0) {
            SDL_Log("[battle] OKE %d self-destructs", o->index);
            lose_hp(o, o->hp);
        }
    }
}

/* Out of energy (FUN_0884fa9c): any script but the idle one is dropped every frame
 * (SetScript 0 through the vtable +0x4c), so the OKE can't move, turn, attack or play a
 * weapon script; the gun stops following (FUN_088503e4 / FUN_08840be4 skipped) and
 * the engine sound stops. The chip program keeps running (not checked in the game). */
static void out_of_energy(Oke *o)
{
    if (o->motion.s && o->motion.script > 0)
        oke_motion_stop(&o->motion);
    o->scripted = false;
    o->act = ACT_NONE;
    o->vx = o->vy = o->turn_rate = 0.0f;
    o->firing = -1;
    o->pod_rounds = 0;
}

/* FUN_08840db4, every frame: the lock (+0x9f74) and the fire / attack target
 * (+0x9f78) are dropped when that OKE is out of play (+0xb6a8 = 0, wrecked) or more
 * than 1.5 x the search range (+0x9f8c) away across the field (FUN_0881ee54). */
static bool target_gone(const Oke *o, int who)
{
    const Battle *b = o->battle;
    if (who < 0 || who >= b->count)
        return true;
    const Oke *e = &b->oke[who];
    return e->wrecked || hypotf(e->x - o->x, e->y - o->y) > search_range(o) * 1.5f;
}

static void drop_lost_targets(Oke *o)
{
    if (o->target >= 0 && target_gone(o, o->target)) {
        o->target = -1;
        o->locked = false;
        o->auto_rot = false; /* +0xb118 goes with the lock */
    }
    if (o->attack_target >= 0 && target_gone(o, o->attack_target))
        o->attack_target = -1;
}

/* The sight's part of the game's frame (FUN_0883e8a8 -> FUN_0884fa9c), run for every
 * OKE before any chips (FUN_0883eb2c -> FUN_08840494) and before the scripts, physics
 * and shots (FUN_0884c818): the lock check (FUN_08840db4), the fire control
 * (FUN_0884a8d4), the turn to the target (FUN_088503e4), the attack homing
 * (FUN_08840be4) and the gun's raise (FUN_088509bc). So what a chip does reaches them
 * the next frame (gap 2: the gun came up a frame early, and the fire turn began a
 * frame early before PR 209's latch). */
/* FUN_0884fa9c, once a game frame, before the sight and the chips: bone 0 past map
 * size / 2 on either axis counts +0xb130 up by the frame time on a map without a
 * barricade (FUN_0885fcc4 0); inside, 0. */
static void out_time_frame(Oke *o)
{
    const Battle *b = o->battle;
    float half = battle_map_size(b) * 0.5f;
    float c = FIELD * 0.5f, p[3] = {0.0f, root_height(o), 0.0f}, at[3];
    if (o->motion.s && o->motion.skel_ok)
        oke_skel_bone(o->motion.s, &o->motion.cur, 0, p);
    to_field(o, p, at);
    if (at[0] > c + half || at[0] < c - half || at[2] > c + half || at[2] < c - half) {
        if (b->barricade == 0)
            o->out_time += 1.0f / 30.0f;
    } else {
        o->out_time = 0.0f;
    }
}

/* FUN_08851d30, at the end of the frame: an OKE with hit points left that has been off
 * the map for longer than the limit (CBattleParam +0xc, scene +0xd4b80) is taken out of
 * the battle (+0xb6a8 = 0) as it is. It isn't destroyed (+0xb6a4 stays 1): no blast,
 * and the result screen shows ESCAPE (FUN_0883e1bc). FUN_08820a14 then takes it out of
 * the drawing and collision lists and never updates it again. Its thrusters and engine
 * stop (FUN_08842f5c, FUN_08b2797c). */
static void escape_frame(Oke *o)
{
    Battle *b = o->battle;
    float limit = b->off_map_limit > 0.0f ? b->off_map_limit : OFF_MAP_LIMIT;
    if (o->hp <= 0 || o->wrecked || !(o->out_time > limit))
        return;
    o->wrecked = o->escaped = true;
    memset(o->thrust, 0, sizeof o->thrust);
    if (o->dash_fx > 0 && b->fx_next - o->dash_fx < MAX_FX)
        b->fx[(o->dash_fx - 1) % MAX_FX].live = false;
    o->dash_fx = 0;
    SDL_Log("[battle] OKE %d is out of the battle: off the map for over %.0f s (%.1f s)", o->index, limit, b->time);
}

static void oke_sight_step(Oke *o, float dt)
{
    drop_lost_targets(o);
    for (o->sight_clock += dt; o->sight_clock >= 1.0f / 30.0f; o->sight_clock -= 1.0f / 30.0f) {
        out_time_frame(o);
        /* FUN_0883c298 before FUN_0884a8d4: the point is taken from the mark and the
         * fire state as the last frame left them, so the mounts (FUN_088509bc, later
         * in this frame) follow the sight one frame late (PPSSPP, Windows: +0x40
         * holds what +0x70 had a frame earlier). With Select and Fire, a raised gun
         * and a fire setting without spread the point leads the target by the speed of
         * the sight's weapon (slot 0 without one, FUN_0883c448), so the mounts aim ahead
         * too. Before 2026-12-27 only the shot led: a mine, which leaves along the
         * launcher, was thrown at where a walking target had been. A dispenser's speed
         * is its +0x2c as it stands, in units a frame (FUN_08815ff0). */
        int aim_slot = o->sight_script >= 0x2f && o->sight_script <= 0x33 ? o->sight_script - 0x2f : 0;
        shot_target(o, aim_slot, weapon_speed(o->weapon[aim_slot]), &o->sight_pt[0], &o->sight_pt[1], &o->sight_pt[2]);
        /* FUN_0884a8d4 first: with no aim or fire script in the weapon layer
         * (category 0x1a) the sight holds none (+0x14 = -1) */
        if (!action_category(o, 0x1a))
            o->sight_script = -1;
        aim_hold(o);
        if (o->stun_left <= 0.0f) { /* FUN_0884a8d4: no sight while stunned */
            fire_control_frame(o);
            sight_tick(o);
        }
        if (o->energy > 0.0f && o->stun_left <= 0.0f) { /* FUN_088503e4 + FUN_08840be4: energy, not stunned */
            auto_rotate_tick(o);
            home_tick(o);
        }
        /* FUN_088509bc, after them in the same frame: the gun rises by the frame's
         * step x 2 x body +0x38 / 100 while the fire control is in state 3 and drops
         * to 0 at once otherwise. */
        o->gun_raise = o->aiming ? fminf(1.0f, o->gun_raise + o->raise_rate / 30.0f) : 0.0f;
        /* The mounts have settled (+0xaf78) once the gun is up, every aimed mount is
         * within 10 degrees of its goal and the turret turned less than 1 degree this
         * frame. The two clocks count the settled (+0xaf74) and the unsettled time
         * (+0xaf7c, which a settled frame leaves alone); a lowered gun clears both. */
        float turret_was = o->turret_turn;
        o->settled = o->gun_raise >= 1.0f;
        update_turret(o, 1.0f / 30.0f);
        if (o->gun_raise < 1.0f) {
            o->settled_t = o->raised_t = 0.0f;
        } else if (!o->settled || fabsf(turret_was - o->turret_turn) >= 1.0f * DEG) {
            o->settled = false;
            o->settled_t = 0.0f;
            o->raised_t += 1.0f / 30.0f;
        } else {
            o->settled_t += 1.0f / 30.0f;
        }
    }
}

static void rag_frame(Oke *o, float dt);

static void thrusters_step(Oke *o);

static void oke_step(Oke *o, float dt)
{
    if (o->halt_left > 0.0f && (o->halt_left -= dt) < 1e-5f) /* spent under 1e-5 */
        o->halt_left = 0.0f;
    if (o->fire_left > 0.0f)
        o->fire_left -= dt;
    if (o->defend_left > 0.0f)
        o->defend_left -= dt;
    if (o->react_left > 0.0f)
        o->react_left -= dt;
    if (o->down_left > 0.0f)
        o->down_left -= dt;
    /* FUN_08851d30: the stun runs out by the frame time */
    if (o->stun_left > 0.0f && (o->stun_left -= dt) < 1e-5f)
        o->stun_left = 0.0f;
    /* Running options count down by the frame time (FUN_08851d30, the option loop
     * after the 30 Hz frames: +0xa2b0 - dt). */
    for (int i = 0; i < OKE_OPTIONS; i++)
        if (o->option_left[i] > 0.0f)
            o->option_left[i] = fmaxf(0.0f, o->option_left[i] - dt);
    /* FUN_08900c68, called there too: the alert runs out by the frame time (0 s: at once) */
    if (o->alert_display >= 0 && (o->alert_display_left -= dt) <= 0.0f)
        o->alert_display = -1;
    if (o->alert_sound >= 0 && (o->alert_sound_left -= dt) <= 0.0f)
        o->alert_sound = -1;
    /* Knock-back acts for one 30 Hz physics step (FUN_0884df08 adds +0xb040 /
     * +0xb050 to the accelerations, then they're cleared). Until 2026-12-27 it went
     * into the speed before the step, whose brake then took 0.4 of it at once: PPSSPP's
     * pushes were 1 / 0.6 of the port's. */
    o->motion.knock[0] += o->push_x;
    o->motion.knock[1] += o->push_y;
    o->motion.knock_spin += o->push_spin / DEG;
    o->push_x = o->push_y = o->push_spin = 0.0f;
    for (o->energy_clock += dt; o->energy_clock >= 1.0f / 30.0f; o->energy_clock -= 1.0f / 30.0f)
        energy_frame(o);
    /* Projectile Deflector (option 10, FUN_08851d30): bullets within 22 of bone 0
     * that fly at the OKE are bent away (FUN_08810af8). */
    if (o->hp > 0 && option_running(o, 10)) {
        float tp[3];
        if (target_point(o->battle, o->index, tp))
            deflect_shots(o->battle, o->index, tp[0], tp[1], tp[2], 22.0f, dt);
    }
    if (o->energy <= 0.0f && o->hp > 0)
        out_of_energy(o);
    for (; o->motion.swings > 0; o->motion.swings--) /* FUN_089f25ec */
        emit_body(o, BODY_SWING);
    const float from[3] = {o->x, ground_at(o->battle, o->x, o->y) + o->motion.h, o->y};
    if (o->rag_on) {
        memset(o->thrust, 0, sizeof o->thrust);
        o->motion.knock[0] = o->motion.knock[1] = o->motion.knock_spin = 0.0f;
        rag_frame(o, dt); /* FUN_088407a0 while down (+0xb6ac == 2): FUN_08840998 */
    } else if (o->motion.s && (o->act == ACT_NONE || o->scripted)) {
        o->motion.load = load_percent(o);
        o->motion.ground = ground_at(o->battle, o->x, o->y);
        o->motion.ground_fn = motion_ground;
        o->motion.normal_fn = motion_normal;
        o->motion.ground_ctx = o->battle;
        o->motion.powered = o->energy > 0.0f;
        unsigned frame0 = o->motion.frames;
        if (o->motion.move_type == 4) { /* +0xb168, as the last frame left it */
            float lo[3], hi[3];
            oke_bounds(o, lo, hi);
            o->motion.low = o->motion.ground + lo[1];
            o->motion.low_ok = true;
        }
        oke_motion_step(&o->motion, dt, &o->x, &o->y, &o->heading);
        for (; o->motion.ground_hits > 0; o->motion.ground_hits--)
            lose_hp(o, 80); /* a flyer on the ground (FUN_0884df08) */
        for (; o->motion.footsteps > 0; o->motion.footsteps--)
            emit_body(o, BODY_STEP);
        if (o->motion.queue_started)
            script_sound(o, o->motion.queue_started);
        o->motion.queue_started = 0;
        if (o->motion.frames != frame0) { /* the physics ran */
            o->hum_push = o->motion.step_pushes != 0;
            thrusters_step(o);
        }
        if (o->motion.landed)
            landing(o);
        sync_act(o);
    } else if (o->act != ACT_NONE) {
        o->x += o->vx * dt;
        o->y += o->vy * dt;
        o->heading = wrap180(o->heading + o->turn_rate * dt);
        o->act_left -= dt;
        if (o->act_left <= 0.0f) {
            o->act = ACT_NONE;
            o->vx = o->vy = o->turn_rate = 0.0f;
        }
    }
    /* +0xb030 (FUN_088407a0): the step the physics made */
    o->moved[0] += o->x - from[0];
    o->moved[1] += ground_at(o->battle, o->x, o->y) + o->motion.h - from[1];
    o->moved[2] += o->y - from[2];
    /* The weapon waits and shots run on the game's 30 Hz battle frames (CBattleScene's
     * update steps by the frame's own dt, 2/60 at the game's 30 fps; FUN_0883a3e8 lets a
     * slot shoot only when its wait was already 0 as the frame began). Stepped at the
     * display's 1/60 s the wait ran out half a frame sooner, so every gun fired a few
     * percent faster than in PPSSPP (gap 2, 2.12: about 3 rounds more in 20 s).
     * They run after the frame's scripts and physics, as FUN_08851d30 comes after
     * FUN_08859390 and FUN_088407a0 in FUN_0884c818: a 0x20b arms the weapon (or loads
     * or fires the launcher's volley) in its own frame, and a 0x208 1 sees the rounds
     * as the last frame's shots left them, so it holds its pose through the frame of
     * the last shot (gap 2: body 27's fire script ended a frame early, 35 frames
     * against PPSSPP's 36). */
    for (o->fire_clock += dt; o->fire_clock >= 1.0f / 30.0f; o->fire_clock -= 1.0f / 30.0f) {
        fire_step(o, 1.0f / 30.0f);
        escape_frame(o);
    }
}

static int percent(int v, int max) /* FUN_0883fc04 */
{
    float p = max > 0 ? (float)v / (float)max * 100.0f : 100.0f;
    if (p <= 0.01f)
        return 0;
    if (p >= 99.99f)
        return 100;
    int i = (int)(p + 0.5f);
    return i < 1 ? 1 : i > 99 ? 99 : i;
}

int oke_hp_percent(const Oke *o) { return percent(o->hp, o->hp_max); }
int oke_heat_percent(const Oke *o) { return percent(o->heat, o->heat_max); }
/* FUN_0883da1c: the energy left over the start value (FUN_089ed6b0), as a percentage. */
int oke_energy_percent(const Oke *o)
{
    float p = o->energy_max > 0.0f ? o->energy / o->energy_max * 100.0f : 0.0f;
    if (p <= 0.01f)
        return 0;
    if (p >= 99.99f)
        return 100;
    int i = (int)(p + 0.5f);
    return i < 1 ? 1 : i > 99 ? 99 : i;
}

static const float k_class_factor[3] = {1.0f, 0.7f, 0.1f}; /* 0x08bd1814 */
static const float k_class_weight[3] = {1.5f, 3.0f, 5.0f}; /* 0x08bd1820 */

static int box_class(int cls) { return cls < 0 || cls > 2 ? 0 : cls; }

/* Part armour at battle start (the loop after FUN_0883d4bc's weapon setup): each
 * bone's share of the class-weighted box volume, times twice the HP, plus 180 per
 * weapon mount on it, plus 5x the armour value once non-zero. */
static void setup_parts(Oke *o)
{
    memset(o->part_hp, 0, sizeof o->part_hp);
    const OkeScripts *s = o->motion.s;
    if (!s)
        return;
    float share[OKE_BONES] = {0}, total = 0.0f;
    for (int i = 0; i < s->n_boxes; i++) {
        const OkeBox *b = &s->box[i];
        if (b->bone < 0 || b->bone >= OKE_BONES)
            continue;
        float v = b->s[0] * b->s[1] * b->s[2] * k_class_weight[box_class(b->cls)];
        share[b->bone] += v;
        total += v;
    }
    for (int bone = 0; bone < OKE_BONES; bone++) {
        float sh = total > 0.0f ? share[bone] / total : 0.0f;
        int hp = (int)(o->hp * sh) * 2;
        if (sh > 0.0f && hp == 0)
            hp = 1;
        for (int m = 0; m < OKE_MOUNTS; m++)
            if (s->mount_bone[m] == bone)
                hp += 180;
        o->part_hp[bone] = hp > 0 ? hp + o->armour * 5 : hp;
    }
}

/* FUN_0883dd78: a weapon whose mount bone has broken off can't be used. */
static bool weapon_lost(const Oke *o, int slot)
{
    const OkeScripts *s = o->motion.s;
    if (!s || slot < 0 || slot >= OKE_MOUNTS)
        return false;
    int bone = s->mount_bone[slot];
    return bone >= 0 && bone < OKE_BONES && o->part_hp[bone] < 1;
}

bool oke_weapon_lost(const Oke *o, int slot) { return weapon_lost(o, slot); }

int oke_weapon_slots(const Oke *o)
{
    int n = word_at(BODY_TABLE + (uint32_t)body_of(o) * 0x68 + 0x18, 0);
    return n < 0 ? 0 : n > 5 ? 5 : n;
}

int oke_weapon_ammo_max(const Oke *o, int slot)
{
    int32_t v = 0;
    if (slot >= 0 && slot < 5)
        memcpy(&v, o->rec.hardware + 0x26c + 4 * slot, sizeof v);
    return v;
}

int oke_option_uses_max(int part)
{
    return part >= 0 && part < OPTION_PARTS ? word_at(OPTION_USES + 4u * (uint32_t)part, 0) : 0;
}

/* FUN_0884cee8 category 8 and FUN_088437d4: the body plays a hit reaction (scripts
 * 0x57-0x60) or is knocked down. The script alone decides, so orders are taken again the
 * frame after it ends. Before 2026-12-27 the port counted the frames of all its commands,
 * which overlap: 1.5 s for a flinch of 0.33 s. react_left serves bodies without scripts. */
bool oke_flinching(const Oke *o)
{
    return o->motion.s ? o->motion.script >= 0x57 && o->motion.script <= 0x60 : o->react_left > 0.0f;
}

static bool reacting(const Oke *o) { return o->down_left > 0.0f || oke_flinching(o); }

static bool refuses_orders(const Oke *o)
{
    if (reacting(o))
        return true;
    if (!o->motion.s)
        return false;
    if (!o->motion.airborne)
        return o->motion.landing; /* +0xb6a0, the frames after a hard landing (7) */
    int kind = body_type(body_of(o));
    return kind != 2 && kind != 4;
}

/* The fire control's frame (FUN_0884a8d4 -> FUN_0883b87c -> FUN_0883ae20): while a
 * weapon is readied (+0x10 = 0x2f + slot) and the body isn't hit (FUN_0884cee8 8) and
 * its main script stands, walks, turns or jumps (category 0x1b: 0-10, 0xf-0x17), the
 * weapon's aim script plays in the weapon layer (FUN_088433cc), the OKE leaning into
 * its aim. FUN_0883afe4 -> FUN_08843bf8 doesn't start it for an empty slot or a
 * broken-off mount. Asking again for the script that plays leaves it be; a finished
 * one starts over (from the pose it holds, so nothing moves). The game restarts it
 * only when the layer has no weapon script (0x1a) or in fire state 2 with another
 * weapon; the port also switches to the new weapon's pose as soon as another weapon
 * is readied (a guess for the state machine it doesn't have). */
static void aim_hold(Oke *o)
{
    int w = o->readied;
    if (!o->motion.s || w < 0 || w > 4 || o->hp <= 0)
        return;
    int sc = main_script(o);
    if (o->down_left > 0.0f || (sc >= 0x57 && sc <= 0x60))
        return;
    if (!(sc <= 10 || (sc >= 0xf && sc <= 0x17)))
        return;
    if (o->weapon[w] <= 0 || weapon_lost(o, w))
        return;
    /* a fire script in the layer (category 0x1a) plays on; it hands over to its own
     * aim script when it's done (FUN_08859390) */
    int ws = o->motion.wscript;
    if (ws >= 0x2a && ws <= 0x2e && !oke_motion_weapon_done(&o->motion))
        return;
    /* FUN_0883ae20: a new aim script (not the one the sight holds, +0x14) sets the
     * snap flag (+0x8) the mounts and the mark read (FUN_088509bc, FUN_0884a4d8) */
    if (o->sight_script != 0x2f + w) {
        o->aim_snap = true;
        o->sight_script = 0x2f + w;
    }
    oke_motion_start_weapon(&o->motion, 0x2f + w);
}

/* FUN_08843c90 / FUN_08843ce8: flinch scripts by side, knock-down script 0x5b. */
/* FUN_08842a94: the knock-back direction across the ground. Along the shot (ux, uy),
 * turned 30 degrees towards the line from the hit point to the body when that line
 * is more than 30 degrees off the shot (the side by the y of shot x line: 0.5 when
 * it's above 0), else along that line. The field's (x, y) is the game's (x, z), so
 * that y is uy ox - ux oy. */
static void knock_dir(const Oke *e, float ux, float uy, float hx, float hy, float *px, float *py)
{
    float ox = e->x - hx, oy = e->y - hy, ol = hypotf(ox, oy);
    *px = ux;
    *py = uy;
    if (ol > 1e-4f) {
        ox /= ol;
        oy /= ol;
        if (ux * ox + uy * oy < 0.866025f) {
            float side = uy * ox - ux * oy > 0.0f ? 0.5f : -0.5f;
            *px = ux * 0.866025f + uy * side;
            *py = uy * 0.866025f - ux * side;
        } else {
            *px = ox;
            *py = oy;
        }
    }
}

static uint32_t rag_rand(void *user) { return rnd((Battle *)user); }

/* While the ragdoll runs (FUN_08840998 after each step): the body's place is the
 * ragdoll's root bone, its velocity the ragdoll's, its pose the ragdoll's. The
 * port draws and tests a body by its place, heading and skeleton, so the heading is
 * set to 180 (the body frame then lines up with the world: x, height, y) and the
 * root offset cancels the root bone's own offset, which puts bone 0 on the place. */
static void rag_apply(Oke *o)
{
    const Ragdoll *r = &o->rag;
    const OkeScripts *sc = o->motion.s;
    o->x = r->place[0];
    o->y = r->place[2];
    float g = ground_at(o->battle, o->x, o->y);
    o->motion.ground = g;
    o->motion.h = r->place[1] - g;
    o->heading = 180.0f;
    o->motion.tilt[0] = o->motion.tilt[1] = 0.0f; /* the pose holds the whole turn */
    o->motion.low_ok = false;
    o->motion.vx = r->vel[0];
    o->motion.vy = r->vel[2];
    o->motion.vz = r->vel[1];
    OkeSkel k = r->pose;
    for (int i = 0; i < 3; i++)
        k.root[i] = sc ? -sc->pivot[0][i] : 0.0f;
    o->motion.cur = k;
}

/* A tilted body's turn as a quaternion (+0x80), from its axes. */
static void body_quat(const Oke *o, float q[4])
{
    float ax[3][3];
    oke_axes(o, ax);
    const float d[4] = {ax[0][0], ax[1][1], ax[2][2], ax[0][0] + ax[1][1] + ax[2][2]};
    int big = 3;
    for (int i = 0; i < 3; i++)
        if (d[i] > d[big])
            big = i;
    if (big == 3) {
        q[0] = ax[1][2] - ax[2][1];
        q[1] = ax[2][0] - ax[0][2];
        q[2] = ax[0][1] - ax[1][0];
        q[3] = 1.0f + d[3];
    } else {
        int j = (big + 1) % 3, k = (big + 2) % 3;
        q[big] = 1.0f + 2.0f * d[big] - d[3];
        q[j] = ax[big][j] + ax[j][big];
        q[k] = ax[big][k] + ax[k][big];
        q[3] = ax[j][k] - ax[k][j];
    }
    float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; i++)
        q[i] /= l;
}

/* FUN_08843ce8 for a body not yet down: two random numbers for a spin the start
 * then overwrites (+0x30), and CRagdoll::Start with the flight altitude (+0xb68c),
 * the heavier fall, the damage, the knock-back direction, the body's place and turn
 * (its heading as the game's yaw = 180 - heading) and its pose. */
static void rag_begin(Oke *e, float px, float py, int dmg, bool fall)
{
    Battle *b = e->battle;
    (void)rnd(b);
    (void)rnd(b);
    float yaw = (180.0f - e->heading) * DEG;
    float q[4] = {0.0f, sinf(yaw * 0.5f), 0.0f, cosf(yaw * 0.5f)};
    if (tilted(e))
        body_quat(e, q);
    float place[3] = {e->x, ground_at(b, e->x, e->y) + e->motion.h, e->y};
    float dir[3] = {px, 0.0f, py};
    ragdoll_start(&e->rag, e->motion.altitude, fall, dmg, dir, place, q, &e->motion.cur, rag_rand, b);
    e->rag_on = true;
    e->down_left = 1.0f; /* kept above 0 while the ragdoll runs: the body counts as down */
    e->motion.omega = e->motion.omega_l[0] = e->motion.omega_l[1] = 0.0f;
    e->push_x = e->push_y = e->push_spin = 0.0f;
    /* The body keeps its place, turn and pose until the ragdoll's first step on the next
     * frame. Until
     * 2026-12-30 the port showed the ragdoll at once, whose pose isn't worked out yet:
     * for one frame the body stood upright and faced along +y. */
}

/* The ground for the ragdoll's corners (world x, height, z = field x, height, y). */
static float rag_ground(void *user, float x, float z, float n[3])
{
    const Battle *b = user;
    if (n) {
        n[0] = n[2] = 0.0f;
        n[1] = 1.0f;
        if (b->ground_normal)
            b->ground_normal(b->ground_user, x, z, n);
    }
    return ground_at(b, x, z);
}

/* CBattleOke::UpdatePhysics while down (FUN_088407a0 -> FUN_08840998): the ragdoll
 * steps once a game frame, on the frames the scripts would have run, its box corners
 * meeting the map's ground. */
static void rag_frame(Oke *o, float dt)
{
    Ragdoll *r = &o->rag;
    OkeMotion *m = &o->motion;
    bool stepped = false;
    for (m->script_clock += dt; m->script_clock >= 1.0f / 30.0f - 1e-6f; m->script_clock -= 1.0f / 30.0f) {
        RagGround g = {rag_ground, o->battle};
        ragdoll_step(r, 1.0f / 30.0f, oke_energy_percent(o) > 0, &g);
        /* FUN_08840998: the landing level (0-5, FUN_08a38760) comes off the HP as it
         * is (FUN_0883d7f4 with part -1) */
        if (r->land_level > 0)
            lose_hp(o, r->land_level);
        if (r->flags & 0x800u) /* FUN_08a38768: it hit the ground this step */
            o->bump = true;
        m->frames++;
        stepped = true;
    }
    if (stepped)
        rag_apply(o);
    o->down_left = 1.0f;
    o->push_x = o->push_y = o->push_spin = 0.0f;
}

static void react(Oke *o, int script, float fallback);

/* FUN_0883e8a8, the frame after the ragdoll settled: up again (+0xb6ac = 0), with
 * the ragdoll's velocity, no spin, facing the way it settled (R +0x10), and the
 * stand-up script it picked. A body that doesn't fly is put on the ground
 * (FUN_08840018); a flyer stays where it is. */
static void rag_end(Oke *o)
{
    float q[4];
    int sc = ragdoll_getup(&o->rag, q);
    rag_apply(o);
    o->rag_on = false;
    o->down_left = 0.0f;
    float yaw = 2.0f * atan2f(q[1], q[3]);
    o->heading = wrap180(180.0f - yaw / DEG);
    if (o->motion.move_type != 4)
        o->motion.h = 0.0f;
    o->motion.omega = o->motion.omega_l[0] = o->motion.omega_l[1] = 0.0f;
    o->motion.airborne = false;
    react(o, sc, 0.0f);
}

static void react(Oke *o, int script, float fallback)
{
    o->firing = -1;
    o->scripted = false;
    o->act = ACT_NONE;
    float t = fallback;
    /* FUN_08843c90 / the knock-down: SetScript of a type 2 script drops the weapon
     * layer (flinches 0x57-0x5a included) */
    drop_weapon_layer(o, script);
    if (o->motion.s && o->motion.s->count[script] > 0) {
        o->motion.script = -1; /* restart even if it's already playing */
        oke_motion_start(&o->motion, script);
        script_sound(o, script);
        t = 0.0f;
        const OkeScripts *s = o->motion.s;
        for (int i = 0; i < s->count[script]; i++)
            t += s->cmds[s->first[script] + i].frames / 30.0f;
        if (t < fallback)
            t = fallback;
    }
    o->react_left = t;
}

/* CBattleOke's hit receiver (FUN_0884d284). `bone`/`cls` is the box that was hit
 * (-1: no geometry, treated as an armoured class-0 part); hx, hy the hit point. */
/* FUN_088412b0: a part on a weapon mount (+0x9790) loses HP only with Weapon Dam.
 * on, any other part only with Armor Dam. on (CBattleParam +0x1c / +0x20). The game
 * also asks that the mount's weapon is in use (+0xa300); the port takes every
 * mount, as part_hp's start does. */
static bool part_takes_damage(const Oke *o, int bone)
{
    bool weapon_part = false;
    if (o->motion.s)
        for (int m = 0; m < OKE_MOUNTS; m++)
            weapon_part |= o->motion.s->mount_bone[m] == bone;
    return !o->battle->damage_off[weapon_part ? 1 : 2];
}

/* FUN_0883de64: stun OKE `o` hit on part `part` at `rate` (a bullet's +0xc, 100 for
 * the melee case) unless it is stunned already or that part carries live type 5
 * additional armour. The time is (random % (rate x speed share / 100) + 5) / 30 s x the
 * CPU class's factor: the share is the CPU's chips per second x 200 / CPU 7's
 * (FUN_0885671c, 0x08bd5f88), the factor 0, 0.4, 0.7 or 1 by class (FUN_0885676c,
 * 0x08bd5fd0 by 0x08bd5f68), so a faster CPU stays stunned longer and class 0 not at
 * all. The game would divide by zero on a zero range; the port then takes 0. */
float battle_stun_time(int cpu, int rate, uint32_t random)
{
    if (cpu < 0 || cpu > 7)
        return 0.0f;
    int class = (int)gamedata_word(0x003D1F68u + 4u * (uint32_t)cpu, 0);
    int speed7 = (int)gamedata_word(0x003D1F88u + 4u * 7u, 240);
    int share = speed7 > 0 ? (int)gamedata_word(0x003D1F88u + 4u * (uint32_t)cpu, 0) * 200 / speed7 : 0;
    float factor = class >= 0 && class < 4 ? float_at(0x003D1FD0u + 4u * (uint32_t)class, 0.0f) : 0.0f;
    int range = rate * share / 100;
    uint32_t r = range > 0 ? random % (uint32_t)range : 0;
    return (float)(int)(r + 5) * 0.033333335f * factor;
}

static void stun(Oke *o, int part, int rate)
{
    if (o->stun_left > 0.0f)
        return;
    if (o->armour_type == 5 && part >= 0 && part < OKE_BONES && o->part_hp[part] > 0)
        return;
    o->stun_left += battle_stun_time(o->cpu_part, rate, rnd(o->battle));
    if (o->stun_left > 0.0f)
        SDL_Log("[battle] OKE %d stunned for %.2f s (rate %d)", o->index, o->stun_left, rate);
}

/* FUN_088412b0 when a part's armour reaches 0: the first weapon mount (+0x9790) on
 * that part whose slot holds a weapon (+0xa300), slots 4 and 5 only when it isn't a
 * launcher (FUN_08842950), is reported broken (SetWeaponBroken FUN_0883cdb4);
 * without one the part is reported on its own (FUN_0883ce18, the SHLD DMG row). The
 * game would write a slot 5 report over that flag (it checks < 5 only in a log): the
 * port does the same. */
static void report_part_break(Oke *o, int bone)
{
    const OkeScripts *sc = o->motion.s;
    for (int m = 0; sc && m < OKE_MOUNTS; m++) {
        if (sc->mount_bone[m] != bone)
            continue;
        int id = m < 5 ? o->weapon[m] : (o->pod_slot == 5 ? o->pod_weapon : 0);
        if (id == 0 || (m >= 4 && is_launcher(id)))
            continue;
        if (m < 5)
            o->ev_broken[m]++;
        else
            o->ev_shield++;
        return;
    }
    o->ev_shield++;
}

static void receive_hit(Oke *e, const Shot *s, int bone, int cls, float hx, float hy)
{
    int attack = s->attack, heat = s->heat;
    /* CBattleBulletManager::ResolveCollisionRecords: old shots weaken. */
    if (s->age > s->falloff_after) {
        float over = s->age - s->falloff_after;
        int a = attack - (int)(over * 60.0f), h = heat - (int)(over * 120.0f);
        attack = a < (int)(attack * 0.2f) ? (int)(attack * 0.2f) : a;
        heat = h < (int)(heat * 0.2f) ? (int)(heat * 0.2f) : h;
    }
    float k = k_class_factor[box_class(cls)];
    bool armoured = bone < 0 || e->part_hp[bone] > 0; /* +0xa010 */
    float hf = (float)heat;
    if (armoured) {
        if (e->armour_type == 4)
            hf *= 0.7f;
        hf *= k;
    }
    add_heat(e, hf > 0.0f ? (int)hf : 0);
    float d = (float)attack;
    /* Shield (option 9): x0.7 for each running one (FUN_0884... hit handler) */
    for (int i = 0; i < e->option_slots; i++)
        if (e->option_id[i] == 9 && e->option_left[i] > 0.0f)
            d *= 0.7f;
    if (armoured && (((s->flags & 1) && e->armour_type == 1) || ((s->flags & 2) && e->armour_type == 3) ||
                     ((s->flags & 0x10) && e->armour_type == 2)))
        d *= 0.7f;
    /* A Defense script plays: 0x25 cuts a segment's hit to 0.4 and a shot's to 0.7; 0x26
     * cuts any to 0.8, and one with flag 0x20 to half of that. */
    int guard = main_script(e);
    bool defending = guard == 0x25 || guard == 0x26 || e->defend_left > 0.0f;
    if (guard == 0x26)
        d *= (s->flags & 0x20) ? 0.8f * 0.5f : 0.8f;
    else if (defending)
        d *= s->melee ? 0.4f : 0.7f;
    if (armoured)
        d = d * k - d * k * (e->armour / 100.0f) - e->armour * 0.5f;
    if (d <= 1.0f)
        d = 1.0f;
    int dmg = (int)d;
    float push_d = d; /* the knock-back and spin take it before the rounding (FUN_0884d284) */
    log_damage(e, s->from, dmg); /* attacker: the hit record's +0x14 (FUN_0884d284) */
    e->hp -= dmg; /* FUN_0883d7f4: below 0, the rest adds to +0xa090 until the wreck starts */
    if (e->hp < 0) {
        if (e->wreck_left < 0.0f && !e->wrecked)
            e->overkill -= e->hp;
        e->hp = 0;
    }
    if (s->flags & 4) /* FUN_0884d284 after the heat: a stunning bullet */
        stun(e, bone, s->stun);
    if (s->flags & 8) /* then a burning one (Napalm, Black Panther): +0xb13c = word 3 / 30 */
        e->burn_left = (float)s->stun * 0.033333335f;
    bool part_damage = bone >= 0 && part_takes_damage(e, bone);
    if (bone >= 0 && e->part_hp[bone] > 0 && part_damage) {
        e->part_hp[bone] -= dmg;
        if (e->part_hp[bone] <= 0) {
            e->part_hp[bone] = 0;
            report_part_break(e, bone);
            /* the hit record's +0x30 vector: taken as the shot's velocity (guess) */
            add_break(e->battle, e, bone, s->vx, s->vz, s->vy);
            for (int w = 0; w < 5; w++)
                if (e->firing == w && weapon_lost(e, w))
                    e->firing = -1;
        }
    }
    if (e->hp <= 0)
        return;

    /* Reactions. */
    int t = e->stagger > 0 ? e->stagger : 40;
    if (defending)
        t *= 2;
    bool big = dmg > t, huge = dmg > 3 * t;
    Battle *b = e->battle;
    int mt = e->motion.move_type; /* +0xb6b0 */
    bool up = e->motion.airborne || e->down_left > 0.0f; /* +0xb6ac != 0 */
    /* FUN_0884d284: a big hit knocks down 1 in 8, or always when huge, or always on a
     * body off the ground that neither hovers (+0xb6b0 2) nor flies (4); any hit knocks
     * a flyer (+0xb6b0 4) down. A small hit flinches 1 in 20. Then, unless the hit is
     * huge, one more draw (1 in 8) picks the heavier fall (FUN_08843ce8's third
     * argument, which the ragdoll takes). Before 2026-12-20 the port had no
     * flyer or airborne rule: Windows (Avalanche on body 25) had PPSSPP's flyer knocked
     * down by all 40 hits, the port's by 10 of 59. */
    bool knock, flinch = big;
    if (big) {
        knock = (rnd(b) & 7) == 0 || huge;
        if (mt != 2 && mt != 4 && up)
            knock = true;
    } else {
        knock = false;
        if (rnd(b) % 20 == 0)
            flinch = true;
    }
    bool fall = big && huge;
    if (!fall)
        fall = (rnd(b) & 7) == 0;
    if (mt == 4)
        knock = true;
    /* An already knocked-down body (+0xb6ac 2) is knocked again: its ragdoll is pushed
     * (below). The stand-in (a body without a ragdoll) is left lying. */
    if (knock && e->down_left > 0.0f && !e->rag_on)
        knock = false;
    if (knock && b->damage_off[0]) {
        /* Knock Down off (CBattleParam +0x18, FUN_0887e260): no fall; it flinches
         * instead, unless off the ground (and not hovering) or a flyer */
        knock = false;
        flinch = !((up && mt != 2) || mt == 4);
    }
    /* No flinch off the ground (+0xb6ac) or while a script's lift runs (+0xb640, set
     * by 0x20e: push_t[4]), unless the body hovers (+0xb6b0 2). A knocked-down body
     * (+0xb6ac 2) doesn't flinch here (the port's rule; for a downed hover the game's
     * flinch path wasn't traced). */
    if (e->motion.move_type != 2 && (e->motion.airborne || e->motion.push_t[4] > 0.0f))
        flinch = false;
    if (e->down_left > 0.0f)
        flinch = false;
    float len = hypotf(s->vx, s->vy);
    float ux = len > 0.0f ? s->vx / len : 0.0f, uy = len > 0.0f ? s->vy / len : 0.0f;
    if (knock && e->rag_on) {
        /* FUN_08843ce8 on a body that is down: no new script or random numbers; its
         * ragdoll takes a push along the knock-back at the hit bone's place
         * (FUN_08a6ae3c on the model, the box's bone; bone 0 without one) */
        float px, py, at[3], p[3] = {0.0f, 0.0f, 0.0f};
        knock_dir(e, ux, uy, hx, hy, &px, &py);
        int hb = bone >= 0 && e->motion.s && bone < e->motion.s->n_bones ? bone : 0;
        if (e->motion.s && e->motion.skel_ok)
            oke_skel_bone(e->motion.s, &e->motion.cur, hb, p);
        to_field(e, p, at);
        float w[3] = {at[0], at[1] + ground_at(b, e->x, e->y), at[2]}, dir[3] = {px, 0.0f, py};
        ragdoll_hit(&e->rag, w, dmg, dir);
        return;
    }
    if (knock) {
        react(e, 0x5b, DOWN_TIME);
        if (e->rag_ok) {
            /* FUN_08843ce8: the ragdoll, thrown along the knock-back */
            float px, py;
            knock_dir(e, ux, uy, hx, hy, &px, &py);
            rag_begin(e, px, py, dmg, fall);
            /* its velocity (+0xb6e0) is the shot's direction, one unit long, for this frame */
            float l3 = sqrtf(s->vx * s->vx + s->vy * s->vy + s->vz * s->vz);
            e->motion.vx = l3 > 0.0f ? s->vx / l3 : 0.0f;
            e->motion.vy = l3 > 0.0f ? s->vy / l3 : 0.0f;
            e->motion.vz = l3 > 0.0f ? s->vz / l3 : 0.0f;
            return;
        }
        e->down_left = DOWN_TIME;
        /* The ragdoll starts with the shot's velocity; the body slides with it. */
        e->motion.vx += s->vx * 0.1f;
        e->motion.vy += s->vy * 0.1f;
        return;
    }
    if (flinch) {
        /* FUN_088436d0 -> SetScript, which starts a hit reaction (0x57-0x60) again even
         * while the same one plays (FUN_0884321c): each flinching hit restarts it.
         * The side: f = the shot's yaw - the body's yaw, yaw = atan2(x, z) of the hit
         * record's +0x30 vector and of the body's z row (+0x50). Over 135 degrees 0x57
         * (from the front), under 45 0x58 (from behind), then f <= 45 (so negative)
         * 0x5a, else 0x59. The port's heading is the game's yaw turned round (yaw =
         * 180 - heading), so f = -a. */
        float a = wrap180(atan2f(ux, -uy) / DEG - e->heading);
        int dir = fabsf(a) > 135.0f ? 0 : fabsf(a) < 45.0f ? 1 : -a <= 45.0f ? 3 : 2;
        react(e, 0x57 + dir, 0.3f);
    }
    /* Knock-back (FUN_08842a94): along the shot, turned 30 degrees towards the line
     * from the hit point to the body's centre when that line is more than 30 degrees
     * off the shot (the side by the y of shot x line: 0.5 when it's above 0), d / 3t x
     * 2500 for one physics step, d the damage before it was rounded down; plus a spin
     * (below). The field's (x, y) is the game's (x, z), so that y is uy ox - ux oy. */
    float px, py;
    knock_dir(e, ux, uy, hx, hy, &px, &py);
    float f = push_d / (float)(3 * t);
    e->push_x += px * f * 2500.0f;
    e->push_y += py * f * 2500.0f;
    /* The spin (FUN_0884d284, before FUN_08842a94): a = (hit point - bone 0's place) / 3
     * across the ground (its height 0), b = the shot's direction normalised in 3D x f;
     * a x b scaled to at most 100 in length (x 100), and only its upright part kept
     * (FUN_0883f760). Before 2026-12-20 the port took the arm from the body's place, the
     * direction across the ground only and capped the upright part alone: PPSSPP's spin
     * pushes were about 1% smaller (the cosine of the shot's pitch). */
    float bx = e->x, by = e->y;
    if (e->motion.s && e->motion.skel_ok) {
        float fr[12], w[3];
        if (oke_skel_frame(e->motion.s, &e->motion.cur, 0, fr)) {
            to_field(e, &fr[9], w);
            bx = w[0];
            by = w[2];
        }
    }
    float l3 = sqrtf(s->vx * s->vx + s->vy * s->vy + s->vz * s->vz);
    if (l3 > 0.0f) {
        float ax = (hx - bx) / 3.0f, az = (hy - by) / 3.0f;
        float vx = s->vx / l3 * f, vh = s->vz / l3 * f, vy = s->vy / l3 * f;
        /* game (x, y, z) = field (x, height, y); a = (ax, 0, az), b = (vx, vh, vy) */
        float cx = -az * vh, cy = az * vx - ax * vy, cz = ax * vh;
        float cl = sqrtf(cx * cx + cy * cy + cz * cz);
        if (cl > 0.001f) {
            float k = cl * 100.0f > 100.0f ? 100.0f : cl * 100.0f;
            /* the port's heading turns the other way round (yaw = 180 - heading) */
            e->push_spin += -cy * k / cl;
        }
    }
}

/* Where a shot at (x, y) meets the target's boxes, in the body frame (x left, z
 * forward); -1 when it misses. Without geometry, a 12-unit circle stands in. */
static int hit_box(const Oke *e, float x, float y, int *cls)
{
    *cls = 0;
    if (!e->motion.s || e->motion.s->n_boxes == 0)
        return hypotf(x - e->x, y - e->y) < OKE_RADIUS ? OKE_BONES : -1;
    float dx = x - e->x, dy = y - e->y;
    if (dx * dx + dy * dy > 40.0f * 40.0f)
        return -1;
    float h = e->heading * DEG;
    float fz = dx * sinf(h) - dy * cosf(h);   /* forward */
    float rx = dx * cosf(h) + dy * sinf(h);   /* right */
    int i = oke_body_box_at(e->motion.s, e->motion.pose, -rx, fz, NULL);
    if (i < 0)
        return -1;
    *cls = e->motion.s->box[i].cls;
    return e->motion.s->box[i].bone;
}

/* FUN_08b0ad60: the segment p0 -> p1 against box `o` (slab test in the box's own
 * frame, t from 0 to 1, a direction part under 1e-5 counts as parallel): the t where
 * the segment enters the box (0 when it starts inside), -1 when it misses. */
static float segment_box(const OkeObb *o, const float p0[3], const float p1[3])
{
    float t0 = 0.0f, t1 = 1.0f;
    for (int a = 0; a < 3; a++) {
        float at = 0.0f, d = 0.0f;
        for (int r = 0; r < 3; r++) {
            at += (p0[r] - o->c[r]) * o->ax[a][r];
            d += (p1[r] - p0[r]) * o->ax[a][r];
        }
        if (fabsf(d) < 1e-5f) {
            if (at < -o->h[a] || at > o->h[a])
                return -1.0f;
            continue;
        }
        float ta = (-o->h[a] - at) / d, tb = (o->h[a] - at) / d;
        if (tb < ta) {
            float x = ta;
            ta = tb;
            tb = x;
        }
        if (ta > t0)
            t0 = ta;
        if (tb < t1)
            t1 = tb;
        if (t1 < t0)
            return -1.0f;
    }
    return t0;
}

/* Every OKE's hit boxes once for this step's bullets (field_boxes; 0 without a
 * skeleton, where hit_box stands in). */
typedef struct ShotTargets {
    OkeObb box[MAX_OKES][OKE_BOXES];
    int n[MAX_OKES];
    float ground[MAX_OKES];
    float lo[MAX_OKES][3], hi[MAX_OKES][3]; /* its bounds, for the pair search */
} ShotTargets;

/* CBattleScene::Collision (FUN_08865a2c), the bullet-OKE pairs: the bullet's step,
 * from where it was (node +0x00, copied before the move in FUN_088125e0) to where it
 * is (+0x10), against each of the OKE's 32 boxes (FUN_08849684, bone -1 left out;
 * half sizes = the box's size x 0.5), the nearest entry wins (+0xdc). Only the OKE
 * that fired it (+0x1a4) is left out, and only while the bullet is 0.3 s old or less
 * (DAT_08bca558, the age after this step's move): there is no team test, so a
 * team-mate (and later the shooter) can be hit. Height is taken over the ground
 * under the OKE, as its boxes are. Returns the OKE's index and fills the box and the
 * step's t, or -1. */
static int shot_box_hit(const Battle *b, const ShotTargets *tg, const Shot *s, const float p0[3],
                        const float p1[3], float age, int *box, float *t_out)
{
    int who = -1;
    float best = 2.0f;
    for (int m = 0; m < b->count; m++) {
        const Oke *e = &b->oke[m];
        if (!oke_alive(e) || tg->n[m] == 0 || (m == s->from && age <= 0.3f))
            continue;
        /* broad test: the boxes lie within 40 of the OKE across the field */
        float sx = p1[0] - p0[0], sy = p1[2] - p0[2], l2 = sx * sx + sy * sy;
        float u = l2 > 1e-9f ? ((e->x - p0[0]) * sx + (e->y - p0[2]) * sy) / l2 : 0.0f;
        u = u < 0.0f ? 0.0f : u > 1.0f ? 1.0f : u;
        if (hypotf(p0[0] + sx * u - e->x, p0[2] + sy * u - e->y) > 40.0f)
            continue;
        float a[3] = {p0[0], p0[1] - tg->ground[m], p0[2]}, c[3] = {p1[0], p1[1] - tg->ground[m], p1[2]};
        float slo[3], shi[3];
        for (int r = 0; r < 3; r++) {
            slo[r] = fminf(a[r], c[r]);
            shi[r] = fmaxf(a[r], c[r]);
        }
        if (!battle_bounds_meet(slo, shi, tg->lo[m], tg->hi[m]))
            continue;
        for (int k = 0; k < tg->n[m]; k++) {
            int bone = e->motion.s->box[k].bone;
            if (bone < 0 || bone >= OKE_BONES)
                continue;
            float t = segment_box(&tg->box[m][k], a, c);
            if (t >= 0.0f && t < best) {
                best = t;
                who = m;
                *box = k;
            }
        }
    }
    *t_out = best;
    return who;
}

/* ---- CBattleScene::Collision (FUN_08865a2c), once a 30 Hz frame ---- */

static void add_fx(Battle *b, int effect, float x, float h, float y)
{
    add_fx_dir(b, effect, x, h, y, NULL);
}

/* A body-frame point (x left, y up, z forward) in the field: x, height, y. */
static void to_field(const Oke *o, const float p[3], float out[3])
{
    if (tilted(o)) { /* a tank on a slope */
        float ax[3][3];
        oke_axes(o, ax);
        for (int i = 0; i < 3; i++)
            out[i] = ax[0][i] * p[0] + ax[1][i] * p[1] + ax[2][i] * p[2];
        out[0] += o->x;
        out[1] += o->motion.h;
        out[2] += o->y;
        return;
    }
    float f[2];
    oke_body_to_field(o->x, o->y, o->heading, p, f);
    out[0] = f[0];
    out[1] = p[1] + o->motion.h; /* over the ground by the leap's height */
    out[2] = f[1];
}

/* The body's hit boxes in the field frame (x, height, y). */
static int field_boxes(const Oke *o, OkeObb out[OKE_BOXES])
{
    const OkeScripts *s = o->motion.s;
    if (!s || !o->motion.skel_ok)
        return 0;
    int n = oke_skel_boxes(s, &o->motion.cur, out);
    static const float k_zero[3] = {0, 0, 0};
    float origin[3];
    to_field(o, k_zero, origin);
    for (int i = 0; i < n; i++) {
        float c[3];
        to_field(o, out[i].c, c);
        memcpy(out[i].c, c, sizeof c);
        for (int a = 0; a < 3; a++) {
            float e[3];
            to_field(o, out[i].ax[a], e);
            for (int r = 0; r < 3; r++)
                out[i].ax[a][r] = e[r] - origin[r];
        }
    }
    return n;
}

/* FUN_08b0c9a8 as FUN_0883f7e0 calls it: a box's matrix has its scaled axes as rows,
 * and the half size on field axis r is added up along row r, not down column r as the
 * true box round it would need. The two agree when the box isn't turned or its sides are
 * equal; otherwise the game's is somewhat smaller or larger. The game's own slip:
 * the wall, the pair search, the blocked sight and the lock-on marker all use it. */
static void boxes_bounds(const Oke *o, const OkeObb *box, int n, float lo[3], float hi[3])
{
    bool any = false;
    for (int i = 0; i < n; i++)
        for (int r = 0; r < 3; r++) {
            const float *ax = box[i].ax[r];
            float half = box[i].h[r] * (fabsf(ax[0]) + fabsf(ax[1]) + fabsf(ax[2]));
            if (!any || box[i].c[r] - half < lo[r])
                lo[r] = box[i].c[r] - half;
            if (!any || box[i].c[r] + half > hi[r])
                hi[r] = box[i].c[r] + half;
            any |= r == 2;
        }
    if (any)
        return;
    float top = o->motion.s ? oke_body_height(o->motion.s) : 0.0f;
    lo[0] = o->x - OKE_RADIUS;
    hi[0] = o->x + OKE_RADIUS;
    lo[2] = o->y - OKE_RADIUS;
    hi[2] = o->y + OKE_RADIUS;
    lo[1] = o->motion.h;
    hi[1] = o->motion.h + (top > 0.0f ? top : 2.0f * OKE_RADIUS);
}

void oke_bounds(const Oke *o, float lo[3], float hi[3])
{
    OkeObb box[OKE_BOXES];
    boxes_bounds(o, box, field_boxes(o, box), lo, hi);
}

/* FUN_0883a5ac: the segment's ends now, the last frame's kept; armed while its 0x20a
 * time runs (+0x44 counted down a frame, +0x40 set while it was non-zero). */
static void track_segments(Oke *o)
{
    for (int n = 0; n < OKE_ATTACKS; n++) {
        float a[3], c[3];
        o->seg_on[n] = false;
        if (!o->motion.s || !oke_skel_attack(o->motion.s, &o->motion.cur, n, a, c)) {
            o->seg_ok[n] = false;
            continue;
        }
        memcpy(o->seg_prev[n], o->seg[n], sizeof o->seg[n]);
        to_field(o, a, o->seg[n][0]);
        to_field(o, c, o->seg[n][1]);
        for (int e = 0; e < 2; e++) /* heights in the world: the two OKEs, and two frames, can stand on different ground */
            o->seg[n][e][1] += ground_at(o->battle, o->x, o->y);
        if (!o->seg_ok[n])
            memcpy(o->seg_prev[n], o->seg[n], sizeof o->seg[n]);
        o->seg_ok[n] = true;
        float *t = &o->motion.attack_t[n];
        if (*t != 0.0f)
            o->seg_on[n] = true;
        *t -= 1.0f / 30.0f;
        if (*t < 1e-5f)
            *t = 0.0f;
    }
}

/* FUN_08b0afa0's test of the quad swept by a segment (last frame's ends to this
 * frame's) against a box, by sampling the quad every half unit. */
static bool sweep_hits(const float prev[2][3], const float now[2][3], const OkeObb *box, float at[3])
{
    float lp = 0.0f, ln = 0.0f, la = 0.0f, lb = 0.0f;
    for (int r = 0; r < 3; r++) {
        lp += (prev[1][r] - prev[0][r]) * (prev[1][r] - prev[0][r]);
        ln += (now[1][r] - now[0][r]) * (now[1][r] - now[0][r]);
        la += (now[0][r] - prev[0][r]) * (now[0][r] - prev[0][r]);
        lb += (now[1][r] - prev[1][r]) * (now[1][r] - prev[1][r]);
    }
    int nv = (int)(sqrtf(fmaxf(lp, ln)) / 0.5f) + 1, nu = (int)(sqrtf(fmaxf(la, lb)) / 0.5f) + 1;
    nv = nv > 32 ? 32 : nv;
    nu = nu > 32 ? 32 : nu;
    for (int iu = nu; iu >= 0; iu--) { /* this frame's end first */
        float u = (float)iu / (float)nu;
        for (int iv = 0; iv <= nv; iv++) {
            float v = (float)iv / (float)nv, p[3];
            for (int r = 0; r < 3; r++) {
                float a = prev[0][r] + (now[0][r] - prev[0][r]) * u, c = prev[1][r] + (now[1][r] - prev[1][r]) * u;
                p[r] = a + (c - a) * v;
            }
            if (oke_obb_contains(box, p)) {
                memcpy(at, p, 3 * sizeof(float));
                return true;
            }
        }
    }
    return false;
}

/* The bounds of all its armed segments, this frame's ends and the last one's (+0xb17c,
 * FUN_0883f9a0): what the pair search takes. Empty (they meet nothing) without one. */
static void swing_bounds(const Oke *o, float lo[3], float hi[3])
{
    for (int r = 0; r < 3; r++)
        lo[r] = 1e9f, hi[r] = -1e9f;
    for (int n = 0; n < OKE_ATTACKS; n++)
        for (int end = 0; end < 2 && o->seg_on[n]; end++)
            for (int r = 0; r < 3; r++) {
                lo[r] = fminf(lo[r], fminf(o->seg[n][end][r], o->seg_prev[n][end][r]));
                hi[r] = fmaxf(hi[r], fmaxf(o->seg[n][end][r], o->seg_prev[n][end][r]));
            }
}

/* Each armed segment of each OKE against every other live OKE's boxes, team-mates
 * too: the game pairs the attack segments' bounds (scene +0x84) with the bodies'
 * bounds (scene +0x58) in its AABB tree (FUN_08b0cc18 -> FUN_08b0cd68, bounds only)
 * and skips a pair only when both are the same OKE (FUN_08865a2c, +0x18 index);
 * there is no team check, as with bullets. The first box it meets takes a hit
 * record of the body's attack for that segment (body table +0x1c + 4n,
 * CBattleOke::GetAttack FUN_0883f1ec), no heat, flagged as melee, pushed along the
 * attacker's facing; sound 0x56 at the point. Every frame it overlaps is a hit, as
 * in the game. */
static void melee_frame(Battle *b)
{
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        if (!oke_alive(o))
            continue;
        float slo[3], shi[3];
        swing_bounds(o, slo, shi);
        for (int n = 0; n < OKE_ATTACKS; n++) {
            if (!o->seg_on[n])
                continue;
            for (int j = 0; j < b->count; j++) {
                Oke *e = &b->oke[j];
                if (j == i || !oke_alive(e))
                    continue;
                OkeObb boxes[OKE_BOXES];
                int nb = field_boxes(e, boxes);
                for (int k = 0; k < nb; k++) /* in the world, as the swing is */
                    boxes[k].c[1] += ground_at(b, e->x, e->y);
                float lo[3], hi[3];
                boxes_bounds(e, boxes, nb, lo, hi);
                if (!battle_bounds_meet(slo, shi, lo, hi))
                    continue;
                for (int k = 0; k < nb; k++) {
                    float at[3];
                    if (!sweep_hits(o->seg_prev[n], o->seg[n], &boxes[k], at))
                        continue;
                    Shot s = {0};
                    s.attack = word_at(BODY_TABLE + (uint32_t)body_of(o) * 0x68 + 0x1c + 4u * (uint32_t)n, 0);
                    s.falloff_after = 1e9f;
                    s.melee = true;
                    s.from = o->index;
                    float ax[3][3];
                    oke_axes(o, ax);
                    s.vx = ax[2][0];
                    s.vy = ax[2][2];
                    s.vz = ax[2][1];
                    const OkeBox *bx = &e->motion.s->box[k];
                    /* FUN_0883dfa0 / FUN_0883ddc0: type 6 armour on a part still on
                     * stuns the attacker, on its segment's part (FUN_08849860) */
                    bool shock = e->armour_type == 6 && bx->bone >= 0 && bx->bone < OKE_BONES &&
                                 e->part_hp[bx->bone] > 0;
                    receive_hit(e, &s, bx->bone, bx->cls, at[0], at[2]);
                    if (shock)
                        stun(o, o->motion.s ? o->motion.s->attack_bone[n] : -1, 100);
                    o->hits++;
                    o->melee_hits++;
                    SDL_Log("[battle] OKE %d's attack segment %d hits OKE %d (box %d) for %d: HP %d", o->index, n,
                            e->index, k, s.attack, e->hp);
                    emit(b, SE_MELEE_HIT, at[0], at[2]);
                    add_fx(b, FX_MELEE_HIT, at[0], at[1] - ground_at(b, at[0], at[2]), at[2]);
                    break; /* the next segment (LAB_08867d50) */
                }
            }
        }
    }
}

/* FUN_08865a2c works out the place of a box once per bone where it tests a second body
 * against a first one, or a standing body against scenery (its matrix list at -0x1950,
 * -0xfd0), but the place holds the first box's own middle: every later box on the same
 * bone is tested there, with its own size. The original's slip. */
static void boxes_share_bone_place(const Oke *o, OkeObb *box, int n)
{
    int first[OKE_BONES];
    for (int k = 0; k < OKE_BONES; k++)
        first[k] = -1;
    for (int k = 0; k < n; k++) {
        int bone = o->motion.s->box[k].bone;
        if (bone < 0 || bone >= OKE_BONES)
            continue;
        if (first[bone] < 0)
            first[bone] = k;
        else
            memcpy(box[k].c, box[first[bone]].c, sizeof box[k].c);
    }
}

void oke_frame_move(const Oke *o, float out[3])
{
    out[0] = o->motion.vx / 30.0f;
    out[1] = o->motion.vz / 30.0f;
    out[2] = o->motion.vy / 30.0f;
    if (!o->rag_on)
        for (int k = 0; k < 3; k++)
            out[k] += o->motion.walk[k];
}

/* CBattleScene::Collision (FUN_08865a2c), OKE pairs: two bodies touch when a hit box
 * of one overlaps a hit box of the other (FUN_08b0bec4), provided the pair search let
 * them through (battle_bounds_meet: a wide body at an angle has bounds narrower than its
 * boxes, so the touch comes later); boxes without a bone are
 * left out (FUN_08849684 slots with bone -1). The search stops at the first pair, the
 * first body's box outer; that box's centre is the contact point. With d = first's
 * point (+0x70) - second's and dv = first's velocity - second's (a downed body's is
 * its ragdoll's a second, +0xb6e0, else its move this frame, +0xb030: the game mixes the
 * two units), FUN_088628f0 runs for the first body with
 * (d, dv) and then for the second with (-d, -dv):
 * - a body standing gets a push of 500 (FUN_0883f688 with 0) along d across the
 *   ground (dv's, unnormalized if that is 0 too, when d is 0), turned by a random
 *   0-5 degrees, into its one-step acceleration (+0xb040), and d into its contact
 *   normal (+0xb060), which takes the velocity towards the other away;
 * - a body that is down (+0xb6ac == 2) pushes its ragdoll away from the other's point
 *   (FUN_08a38ae0 with 1) and, when d and dv point against each other, gives it an
 *   impact at the contact point against a surface facing d in 3D (-dv when d is 0;
 *   FUN_08a38a04). It draws no random number.
 * Bodies without boxes keep the old 12-unit circles. */
static void contact_frame(Battle *b)
{
    for (int i = 0; i < b->count; i++)
        b->oke[i].motion.contact[0] = b->oke[i].motion.contact[1] = 0.0f;
    for (int i = 0; i < b->count; i++)
        for (int j = i + 1; j < b->count; j++) {
            Oke *p = &b->oke[i], *q = &b->oke[j];
            if (p->escaped || q->escaped)
                continue;
            float dx = p->x - q->x, dy = p->y - q->y, d = hypotf(dx, dy);
            OkeObb bp[OKE_BOXES], bq[OKE_BOXES];
            int np = field_boxes(p, bp), nq = field_boxes(q, bq);
            if (!np || !nq) {
                if (d < 2 * OKE_RADIUS && d > 0.01f) {
                    float push = (2 * OKE_RADIUS - d) / 2;
                    p->x += dx / d * push; p->y += dy / d * push;
                    q->x -= dx / d * push; q->y -= dy / d * push;
                }
                continue;
            }
            if (d > 60.0f)
                continue;
            /* one height for both: over the ground under the first */
            float rise = ground_at(b, q->x, q->y) - ground_at(b, p->x, p->y);
            for (int c = 0; c < nq; c++)
                bq[c].c[1] += rise;
            float plo[3], phi[3], qlo[3], qhi[3];
            boxes_bounds(p, bp, np, plo, phi);
            boxes_bounds(q, bq, nq, qlo, qhi);
            if (!battle_bounds_meet(plo, phi, qlo, qhi))
                continue;
            boxes_share_bone_place(q, bq, nq);
            int touch = -1;
            for (int a = 0; a < np && touch < 0; a++) {
                if (p->motion.s->box[a].bone < 0)
                    continue;
                for (int c = 0; c < nq && touch < 0; c++)
                    if (q->motion.s->box[c].bone >= 0 && oke_obb_overlap(&bp[a], &bq[c]))
                        touch = a;
            }
            if (touch < 0)
                continue;
            p->bump = true; /* the first of the two only (FUN_0883e290 is called once) */
            float pp[3] = {p->x, ground_at(b, p->x, p->y) + p->motion.h, p->y};
            float pq[3] = {q->x, ground_at(b, q->x, q->y) + q->motion.h, q->y};
            float vp[3], vq[3];
            oke_frame_move(p, vp);
            oke_frame_move(q, vq);
            if (p->rag_on)
                memcpy(vp, p->rag.vel, sizeof vp);
            if (q->rag_on)
                memcpy(vq, q->rag.vel, sizeof vq);
            float at[3] = {bp[touch].c[0], bp[touch].c[1] + ground_at(b, p->x, p->y), bp[touch].c[2]};
            float d3[3], dv[3];
            for (int k = 0; k < 3; k++) {
                d3[k] = pp[k] - pq[k];
                dv[k] = vp[k] - vq[k];
            }
            for (int side = 0; side < 2; side++) {
                Oke *o = side ? q : p;
                const float *other = side ? pp : pq;
                float s = side ? -1.0f : 1.0f, sd[3], sv[3];
                for (int k = 0; k < 3; k++) {
                    sd[k] = s * d3[k];
                    sv[k] = s * dv[k];
                }
                if (o->rag_on) {
                    ragdoll_push_from(&o->rag, other, true);
                    if (sd[0] * sv[0] + sd[1] * sv[1] + sd[2] * sv[2] < 0.0f) {
                        float n[3], l = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
                        const float *src = sd;
                        float neg[3] = {-sv[0], -sv[1], -sv[2]};
                        if (l < 1e-5f) {
                            src = neg;
                            l = sqrtf(neg[0] * neg[0] + neg[1] * neg[1] + neg[2] * neg[2]);
                        }
                        for (int k = 0; k < 3; k++)
                            n[k] = l < 1e-5f ? src[k] : src[k] / l;
                        ragdoll_hit_plane(&o->rag, at, n);
                    }
                    continue;
                }
                float sx = sd[0], sy = sd[2], l = hypotf(sx, sy);
                if (l < 1e-5f) { /* on top of each other: along the relative velocity */
                    sx = sv[0];
                    sy = sv[2];
                    l = hypotf(sx, sy);
                }
                if (l >= 1e-5f) {
                    sx /= l;
                    sy /= l;
                }
                float a = (float)(rnd(b) & 0x7FFFFF) / 8388607.0f * 5.0f * DEG; /* FUN_08b047c0 x 5 deg */
                float px = sx * cosf(a) + sy * sinf(a), py = sy * cosf(a) - sx * sinf(a);
                o->push_x += px * 500.0f;
                o->push_y += py * 500.0f;
                o->motion.contact[0] += sx;
                o->motion.contact[1] += sy;
            }
        }
}

static void add_break(Battle *b, const Oke *o, int bone, float dx, float dh, float dy)
{
    b->breaks[b->break_next++ % MAX_BREAKS] = (BattleBreak){o->index, bone, {dx, dh, dy}, -1, -1, 0, 0, {0.0f, 0.0f, 0.0f}};
}

/* FUN_08842fa4: a random part that still has armour breaks off with effect 0x12 and
 * sound 0x2e at its bone. */
static void part_burst(Battle *b, Oke *o)
{
    const OkeScripts *s = o->motion.s;
    int parts[OKE_BONES], n = 0;
    for (int k = 0; s && k < s->n_bones && k < OKE_BONES; k++)
        if (o->part_hp[k] > 0)
            parts[n++] = k;
    float p[3] = {0.0f, root_height(o), 0.0f}, w[3];
    if (n) {
        int k = parts[rnd(b) % (uint32_t)n];
        if (part_takes_damage(o, k)) {
            o->part_hp[k] = 0; /* FUN_088412b0 with all its armour */
            report_part_break(o, k);
            add_break(b, o, k, o->vel_x * 0.2f, o->motion.vz * 0.2f, o->vel_y * 0.2f);
        }
        oke_skel_bone(s, &o->motion.cur, k, p);
    }
    to_field(o, p, w);
    emit(b, SE_PART_BURST, w[0], w[2]);
    add_fx_on(b, o, FX_PART_BURST, w, NULL);
    BattleFx *f = &b->fx[(b->fx_next - 1) % MAX_FX]; /* they drift with the body (FUN_08851d30) */
    f->vel[0] = o->vel_x * 0.2f;
    f->vel[1] = o->motion.vz * 0.2f;
    f->vel[2] = o->vel_y * 0.2f;
}

/* CBattleOke::Explosion (FUN_0884c24c), the wreck's end, with its wreck sound (body
 * sound table +0x10, FUN_089f2794):
 * - with n Self-Destruct parts fitted (option 4, running or not): effect 0x2d over
 *   the body (scaled 1.5 f: not drawn scaled) and a blast (FUN_0881f11c) of radius
 *   50 f, 20 f to 800 f damage, that spares only itself, f = 0x08bd28ec[n]
 *   (1, 1.5, 2, 2.5 for 1-4);
 * - without: up to 4 different bones at random each get effect 0x13 or 0x14 (at
 *   random), up to 1 unit off at random (upwards). */
static void final_blast(Battle *b, Oke *o)
{
    SDL_Log("[battle] OKE %d blows up (overkill %d)", o->index, o->overkill);
    o->wrecked = true;
    o->wreck_left = 0.0f;
    /* the parts fly apart after the blast (FUN_088f13dc), pushed by half the OKE's
     * velocity (+0xb6e0) */
    add_break(b, o, -1, o->vel_x, 0.0f, o->vel_y);
    float p[3] = {0.0f, root_height(o), 0.0f}, w[3];
    to_field(o, p, w);
    emit_body(o, BODY_WRECK);
    int crash = 0;
    for (int i = 0; i < o->option_slots; i++)
        crash += o->option_id[i] == 4;
    if (crash > 4)
        crash = 4;
    if (crash > 0) {
        uint32_t fw = gamedata_word(0x003CE8ECu + 4u * (uint32_t)crash, 0x3f800000u);
        float f;
        memcpy(&f, &fw, sizeof f);
        if (!(f > 0.0f && f < 100.0f))
            f = 1.0f;
        add_fx_on(b, o, FX_BLAST, w, NULL);
        float tp[3];
        if (o->motion.s && target_point(b, o->index, tp))
            area_hit(b, tp[0], tp[1], tp[2], 50.0f * f, o->index, 20.0f * f, 800.0f * f);
        else
            area_hit(b, w[0], w[1] + ground_at(b, o->x, o->y), w[2], 50.0f * f, o->index, 20.0f * f, 800.0f * f);
        return;
    }
    const OkeScripts *s = o->motion.s;
    int nb = s ? (s->n_bones < OKE_BONES ? s->n_bones : OKE_BONES) : 0;
    int order[OKE_BONES];
    for (int k = 0; k < nb; k++)
        order[k] = k;
    int n = nb < 4 ? nb : 4;
    for (int k = 0; k < n; k++) { /* shuffle the first four */
        int j = k + (int)(rnd(b) % (uint32_t)(nb - k)), tmp = order[k];
        order[k] = order[j];
        order[j] = tmp;
    }
    if (n == 0) { /* no skeleton: one at the body */
        add_fx_on(b, o, 0x13 + (int)(rnd(b) & 1), w, NULL);
        return;
    }
    for (int k = 0; k < n; k++) {
        float bp[3] = {0.0f, root_height(o), 0.0f}, bw[3];
        oke_skel_bone(s, &o->motion.cur, order[k], bp);
        float r[3] = {(float)((int32_t)rnd(b) / 2), (float)(rnd(b) & 0x7fffffff), (float)((int32_t)rnd(b) / 2)};
        float l = vlen3(r), m = (float)(rnd(b) % 10000) / 10000.0f;
        if (l < 1e-6f) {
            r[1] = 1.0f;
            l = 1.0f;
        }
        for (int c = 0; c < 3; c++)
            bp[c] += r[c] / l * m;
        to_field(o, bp, bw);
        add_fx_on(b, o, 0x13 + (int)(rnd(b) & 1), bw, NULL);
    }
}

/* After an OKE is destroyed (FUN_08851d30): the overkill o (damage past 0 HP) sets
 * 0.5 + (1 - o / 100) x 0.833 seconds of part bursts, one at once and then one
 * frame in five, before the blast; 100 or more blows it up at once. */
static void wreck_frame(Battle *b, Oke *o)
{
    if (o->hp > 0 || o->wrecked)
        return;
    if (o->wreck_left < 0.0f) {
        float f = SDL_clamp((float)o->overkill / 100.0f, 0.0f, 1.0f);
        float t = f >= 1.0f ? 0.0f : (1.0f - f) * 0.8333334f + 0.5f;
        if (t <= 0.0f) {
            final_blast(b, o);
        } else {
            o->wreck_left = t;
            part_burst(b, o);
        }
        return;
    }
    o->wreck_left -= 1.0f / 30.0f;
    if (o->wreck_left <= 0.0f)
        final_blast(b, o);
    else if (rnd(b) % 5 == 0)
        part_burst(b, o);
}


/* ---- the stage's scenery (CStageObject, CStageObjectMngr at CBattleScene +0x6588) ---- */

int battle_scenery_add(Battle *b, float x, float y, float ground, float turn, int model, bool breakable,
                       const SceneryBox *intact, int n_intact, bool quiet_intact, const SceneryBox *broken,
                       int n_broken, bool quiet_broken)
{
    if (!b || b->n_scenery >= MAX_SCENERY || n_intact < 1)
        return -1;
    Scenery *o = &b->scenery[b->n_scenery];
    memset(o, 0, sizeof *o);
    o->x = x;
    o->y = y;
    o->ground = ground;
    o->turn = turn;
    o->model = model;
    o->breakable = breakable;
    o->quiet[0] = quiet_intact;
    o->quiet[1] = quiet_broken;
    o->n_box[0] = SDL_min(n_intact, SCENERY_BOXES);
    o->n_box[1] = broken ? SDL_clamp(n_broken, 0, SCENERY_BOXES) : 0;
    memcpy(o->box[0], intact, (size_t)o->n_box[0] * sizeof *intact);
    if (o->n_box[1])
        memcpy(o->box[1], broken, (size_t)o->n_box[1] * sizeof *broken);
    /* FUN_08aab080: the sum of the intact boxes' volumes (each cut to a whole
     * number), at least 50 and at most 1200; the broken state starts full again. */
    int hp = 0;
    for (int k = 0; k < o->n_box[0]; k++)
        hp += (int)(o->box[0][k].size[0] * o->box[0][k].size[1] * o->box[0][k].size[2]);
    o->hp = o->hp_max = SDL_clamp(hp, 50, 1200);
    return b->n_scenery++;
}

/* sceGumRotateY's turn by angle a of (x, z): x' = c x + s z, z' = -s x + c z; the
 * inverse turns by -a. */
static void turn_y(float a, float x, float z, float *ox, float *oz)
{
    float c = cosf(a), sn = sinf(a);
    *ox = c * x + sn * z;
    *oz = -sn * x + c * z;
}

/* Box k of the object's current state holds field point x, y at height z, widened
 * by `margin`. The box's matrix is its own turn and centre, then the object's
 * (the stage model's matrix: its place on the ground, turned). */
static bool scenery_box_holds(const Scenery *o, int k, float x, float y, float z, float margin)
{
    const SceneryBox *bx = &o->box[o->state][k];
    float lx, lz;
    turn_y(-o->turn, x - o->x, y - o->y, &lx, &lz);
    float px, pz, py = z - o->ground - bx->c[1];
    turn_y(-bx->yaw, lx - bx->c[0], lz - bx->c[2], &px, &pz);
    return fabsf(px) <= bx->size[0] * 0.5f + margin && fabsf(py) <= bx->size[1] * 0.5f + margin &&
           fabsf(pz) <= bx->size[2] * 0.5f + margin;
}

/* The standing object (FUN_08aabe78: state 0, or 1 when it has a broken model;
 * state 1 exists only then) with a box at the point, or -1. */
static int scenery_near(const Battle *b, float x, float y, float z, float margin)
{
    for (int i = 0; i < b->n_scenery; i++) {
        const Scenery *o = &b->scenery[i];
        if (o->state >= 2 || hypotf(x - o->x, y - o->y) > 60.0f)
            continue;
        for (int k = 0; k < o->n_box[o->state]; k++)
            if (scenery_box_holds(o, k, x, y, z, margin))
                return i;
    }
    return -1;
}

void battle_mine_bounds(Battle *b, int disp, const float box[6])
{
    if (b && disp >= 0 && disp < (int)SDL_arraysize(b->mine_box))
        memcpy(b->mine_box[disp], box, sizeof b->mine_box[disp]);
}

void battle_scenery_bounds(Battle *b, int i, const float box[6])
{
    if (b && i >= 0 && i < b->n_scenery)
        memcpy(b->scenery[i].bounds, box, sizeof b->scenery[i].bounds);
}

int battle_scenery_at(const Battle *b, float x, float y, float z)
{
    return b ? scenery_near(b, x, y, z, 0.0f) : -1;
}

/* Box k's middle in the field (x, height, y). */
static void scenery_box_middle(const Scenery *o, int state, int k, float out[3])
{
    const SceneryBox *bx = &o->box[state][k];
    float wx, wz;
    turn_y(o->turn, bx->c[0], bx->c[2], &wx, &wz);
    out[0] = o->x + wx;
    out[1] = o->ground + bx->c[1];
    out[2] = o->y + wz;
}

/* CStageObject::SetCondition (FUN_08aac0b8) to `n`: 1 makes a breakable object
 * broken with its HP full again (and its broken part drawn, FUN_08aac784), any
 * other object gone; 2 makes it gone. */
static void scenery_set_state(Scenery *o, int n)
{
    if (n == 1 && o->breakable) {
        o->state = 1;
        o->hp = o->hp_max;
    } else if (n >= 1) {
        o->state = 2;
        o->hp = 0;
    }
}

/* CBattleScene::ExplodeStageObject (FUN_0886150c): at the middle of the object's
 * boxes, put on the ground (FUN_0885ff0c), every OKE within 40 takes a blast of
 * 40-180 (FUN_0881f11c, nobody spared), effect 0x2d and sound 0x33 play. */
static void scenery_explode(Battle *b, const Scenery *o)
{
    int n = o->n_box[o->state];
    if (n < 1)
        return;
    float c[3] = {0, 0, 0};
    for (int k = 0; k < n; k++) {
        float m[3];
        scenery_box_middle(o, o->state, k, m);
        for (int a = 0; a < 3; a++)
            c[a] += m[a] / (float)n;
    }
    float g = ground_at(b, c[0], c[2]);
    area_hit(b, c[0], g, c[2], 40.0f, -1, 40.0f, 180.0f);
    add_fx(b, 0x2d, c[0], 0.0f, c[2]);
    emit(b, 0x33, c[0], c[2]);
}

/* A hit of `damage` on object i (FUN_08aac39c with no condition change: the HP
 * stops at 0; nothing when the Test Program's Obst. Dam. is off), then, as
 * FUN_08813fa4 and the Collision's other hits go on: an object at 0 HP that still
 * stands throws its rubble (FUN_088f0408, the renderer's), blows up when it's intact
 * and its box file's first extra word is 0 (FUN_08aac27c), otherwise plays sound
 * 0x34 (at `at`, or the object when NULL), and takes its next state (FUN_08aac240).
 * True when it broke. */
static bool scenery_hit(Battle *b, int i, int damage, const float dir[3], const float at[3])
{
    if (i < 0 || i >= b->n_scenery)
        return false;
    Scenery *o = &b->scenery[i];
    if (o->state >= 2)
        return false;
    if (!b->damage_off[3]) {
        o->hp -= damage;
        if (o->hp < 1)
            o->hp = 0;
    }
    if (o->hp >= 1)
        return false;
    b->breaks[b->break_next++ % MAX_BREAKS] =
        (BattleBreak){-1, -1, {dir ? dir[0] : 0.0f, dir ? dir[1] : 0.0f, dir ? dir[2] : 0.0f}, i, o->state, 0, 0, {0.0f, 0.0f, 0.0f}};
    if (o->state == 0 && !o->quiet[0])
        scenery_explode(b, o);
    else
        emit(b, 0x34, at ? at[0] : o->x, at ? at[2] : o->y);
    scenery_set_state(o, o->state + 1);
    return true;
}

/* Collision (FUN_08865a2c), first, when the map has a barricade (FUN_0885fcc4): the
 * walls stand map size / 2 either side of the middle (FUN_0885fca4). Every OKE that
 * hasn't blown up yet (+0xb6a8, cleared by the final blast) is tested by the box
 * round its hit boxes (+0xb164, FUN_0883f618): its middle +- 0.8 x its half size
 * against each wall, x first (+ wall, else - wall), then y the same way. A wall it
 * reaches pushes it back in by FUN_0883f688(oke, n, 1) along the inward normal n:
 * 600, plus 30 x 30 x the outward part of this frame's move (the smaller of
 * n . +0xb030, the move, and n . +0xb5c0, the ground step; only a negative one
 * counts), so the push stops the body going out and turns it round. The push goes
 * to +0xb040 (FUN_0883f660), the same knock-back as a contact (500); the position is
 * never put back. Each wall reached plays the wall's effect (0x2e, or 0x2f on a
 * damaging barricade) facing in, at bone 0 (FUN_0883d5c0 +0x30) moved onto the wall,
 * and on a damaging barricade the OKE loses 50 HP (FUN_0883e2a4) once a frame.
 * The ground step is what a walker's planted feet carry it (OkeMotion.walk): until
 * 2026-12-27 the port took it as 0, and a walker walked on through the wall, where
 * PPSSPP's is turned back 36 times in 30 s. The move is the whole change of place
 * (oke_frame_move), not the glide alone. A knocked-down body (+0xb6ac 2) gets no
 * plain push: its ragdoll is pushed and bounced instead (FUN_08a38ae0 /
 * FUN_08a38a04, see the code below). */
float battle_wall_push(float move_in)
{
    float d = move_in < 0.0f ? move_in : 0.0f; /* min(n . +0xb5c0 = 0, n . +0xb030) */
    return 600.0f - d * 29.999998f * 29.999998f;
}

static void wall_frame(Battle *b)
{
    if (b->barricade <= 0)
        return;
    float half = battle_map_size(b) * 0.5f;
    float c = FIELD * 0.5f;
    int effect = b->barricade == 2 ? 0x2f : 0x2e;
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        if (o->wrecked)
            continue;
        float lo[3], hi[3];
        oke_bounds(o, lo, hi);
        float hx = (hi[0] - lo[0]) * 0.5f, hy = (hi[2] - lo[2]) * 0.5f;
        float mx = lo[0] + hx, my = lo[2] + hy;
        hx *= 0.8f;
        hy *= 0.8f;
        float move[3];
        oke_frame_move(o, move); /* the glide and the step together (+0xb030) */
        float vx = move[0], vy = move[2];
        const float *walk = o->motion.walk; /* and its step on planted feet (+0xb5c0) */
        float p[3] = {0.0f, root_height(o), 0.0f}, at[3];
        if (o->motion.s && o->motion.skel_ok)
            oke_skel_bone(o->motion.s, &o->motion.cur, 0, p);
        to_field(o, p, at);
        bool hit = false, wall_x = false, wall_y = false, out_x = false, out_y = false;
        float nx = 0.0f, ny = 0.0f; /* the walls' inward normals */
        if (mx + hx > c + half) {
            nx = -1.0f;
            o->push_x -= battle_wall_push(fminf(-vx, -walk[0]));
            add_fx_on(b, o, effect, (const float[3]){c + half, at[1], at[2]}, (const float[3]){-1.0f, 0.0f, 0.0f});
            hit = wall_x = true;
            out_x = vx > 0.0f;
        } else if (mx - hx < c - half) {
            nx = 1.0f;
            o->push_x += battle_wall_push(fminf(vx, walk[0]));
            add_fx_on(b, o, effect, (const float[3]){c - half, at[1], at[2]}, (const float[3]){1.0f, 0.0f, 0.0f});
            hit = wall_x = true;
            out_x = vx < 0.0f;
        }
        if (my + hy > c + half) {
            ny = -1.0f;
            o->push_y -= battle_wall_push(fminf(-vy, -walk[2]));
            add_fx_on(b, o, effect, (const float[3]){at[0], at[1], c + half}, (const float[3]){0.0f, 0.0f, -1.0f});
            hit = wall_y = true;
            out_y = vy > 0.0f;
        } else if (my - hy < c - half) {
            ny = 1.0f;
            o->push_y += battle_wall_push(fminf(vy, walk[2]));
            add_fx_on(b, o, effect, (const float[3]){at[0], at[1], c - half}, (const float[3]){0.0f, 0.0f, 1.0f});
            hit = wall_y = true;
            out_y = vy < 0.0f;
        }
        if (hit && o->rag_on) {
            /* a knocked-down body (+0xb6ac 2): no plain push; its ragdoll is pushed
             * from bone 0's place moved out through each wall (FUN_08a38ae0, the shift
             * of the first wall kept for the second), and when it moves outward it
             * bounces off the wall (FUN_08a38a04 at bone 0 with the inward normal) */
            Ragdoll *r = &o->rag;
            float bone0[3] = {r->place[0], r->place[1], r->place[2]}, from[3] = {bone0[0], bone0[1], bone0[2]};
            o->push_x = o->push_y = 0.0f;
            if (wall_x) {
                from[0] -= nx;
                ragdoll_push_from(r, from, true);
            }
            if (wall_y) {
                from[2] -= ny;
                ragdoll_push_from(r, from, true);
            }
            if (out_x)
                ragdoll_hit_plane(r, bone0, (const float[3]){nx, 0.0f, 0.0f});
            if (out_y)
                ragdoll_hit_plane(r, bone0, (const float[3]){0.0f, 0.0f, ny});
        }
        if (hit)
            o->bump = true;
        if (hit && b->barricade == 2)
            lose_hp(o, 50);
    }
}

/* Box k of object o's current state as a box in OKE e's field frame (x, height over
 * the ground under e, y): its matrix is its turn and centre, then the object's
 * (FUN_08aac00c's box, FUN_08b53338/FUN_08b532a8, times the model matrix). */
static void scenery_obb_at(const Scenery *o, int k, float ground, OkeObb *out)
{
    const SceneryBox *bx = &o->box[o->state][k];
    float m[3], a = o->turn + bx->yaw, c = cosf(a), sn = sinf(a);
    scenery_box_middle(o, o->state, k, m);
    out->c[0] = m[0];
    out->c[1] = m[1] - ground;
    out->c[2] = m[2];
    const float ax[3][3] = {{c, 0.0f, -sn}, {0.0f, 1.0f, 0.0f}, {sn, 0.0f, c}};
    memcpy(out->ax, ax, sizeof ax);
    for (int r = 0; r < 3; r++)
        out->h[r] = bx->size[r] * 0.5f;
}

static void scenery_bounds(const Scenery *o, float lo[3], float hi[3]);

static void scenery_obb(const Battle *b, const Scenery *o, int k, const Oke *e, OkeObb *out)
{
    scenery_obb_at(o, k, ground_at(b, e->x, e->y), out);
}

/* FUN_08b0c9a8: the bounds of the box `m` (low then high corner) at `at`, turned by the
 * axes `ax`, with the game's slip: field axis r is added up along row r of the matrix,
 * where the true bounds need column r. */
static void slip_bounds(const float at[3], const float ax[3][3], const float m[6], float lo[3], float hi[3])
{
    for (int r = 0; r < 3; r++) {
        lo[r] = hi[r] = at[r];
        for (int a = 0; a < 3; a++) {
            float p = ax[r][a] * m[a], q = ax[r][a] * m[3 + a];
            lo[r] += fminf(p, q);
            hi[r] += fmaxf(p, q);
        }
    }
}

/* A mine against the standing objects (FUN_08865a2c): its box, as large as its model's
 * bounds round its place, against every box of every object whose bounds meet the mine's.
 * Each box it overlaps plays its sound and effect once more (FUN_08816014); the object
 * takes nothing. True when it blew up. */
static bool mine_scenery(Battle *b, const Shot *s, uint32_t row)
{
    OkeObb mb = {{s->x, s->z, s->y}, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {1.0f, 1.0f, 1.0f}};
    memcpy(mb.ax, s->mine_ax, sizeof mb.ax);
    bool blown = false;
    float lo[3], hi[3];
    (void)mine_half(b, s, mb.h);
    mine_bounds_at(b, s, mb.c, mb.h, lo, hi);
    for (int i = 0; i < b->n_scenery; i++) {
        const Scenery *o = &b->scenery[i];
        float slo[3], shi[3];
        if (o->state >= 2)
            continue;
        scenery_bounds(o, slo, shi);
        if (!battle_bounds_meet(lo, hi, slo, shi))
            continue;
        for (int k = 0; k < o->n_box[o->state]; k++) {
            OkeObb box;
            scenery_obb_at(o, k, 0.0f, &box);
            if (!oke_obb_overlap(&mb, &box))
                continue;
            emit(b, word_at(row + 8, -1), s->x, s->y);
            add_fx(b, word_at(row + 4, -1), s->x, s->z - ground_at(b, s->x, s->y), s->y);
            blown = true;
        }
    }
    return blown;
}

/* Collision (FUN_08865a2c), a flying fragment against the standing objects: the
 * first object with a box that overlaps the fragment's box (FUN_08b0bec4), or -1. Its
 * bounds (FUN_088f0208: `whole`, the box round all its boxes in its own frame, by the
 * slip of FUN_08b0c9a8) must meet the object's first; NULL leaves that check out. */
int battle_scenery_touch(const Battle *b, const float c[3], const float ax[3][3], const float h[3],
                         const float whole[6])
{
    if (!b)
        return -1;
    OkeObb f;
    memcpy(f.c, c, sizeof f.c);
    memcpy(f.ax, ax, sizeof f.ax);
    memcpy(f.h, h, sizeof f.h);
    float lo[3], hi[3], slo[3], shi[3];
    if (whole)
        slip_bounds(c, ax, whole, lo, hi);
    for (int i = 0; i < b->n_scenery; i++) {
        const Scenery *o = &b->scenery[i];
        if (o->state >= 2)
            continue;
        if (whole) {
            scenery_bounds(o, slo, shi);
            if (!battle_bounds_meet(lo, hi, slo, shi))
                continue;
        }
        for (int k = 0; k < o->n_box[o->state]; k++) {
            OkeObb box;
            scenery_obb_at(o, k, 0.0f, &box);
            if (oke_obb_overlap(&f, &box))
                return i;
        }
    }
    return -1;
}

bool battle_scenery_strike(Battle *b, int i, int damage)
{
    return b ? scenery_hit(b, i, damage, NULL, NULL) : false;
}

/* Collision (FUN_08865a2c), a flying fragment against the OKEs: an OKE is in the
 * Collision's lists while it's updated (+0xb6a8, cleared by its final blast,
 * FUN_0884c24c), so a wreck that has blown up is left out (also the one the fragment
 * came from) and one at 0 HP that hasn't yet is not; any team. The first of its hit
 * boxes (FUN_08849684, bone -1 skipped) that overlaps the fragment's box
 * (FUN_08b0bec4) is the one hit. The bounds of both must meet first (`whole` as in
 * battle_scenery_touch). */
int battle_oke_touch(Battle *b, const float c[3], const float ax[3][3], const float h[3], const float whole[6],
                     int *box)
{
    if (!b)
        return -1;
    float reach = 40.0f + h[0] + h[1] + h[2];
    for (int i = 0; i < b->count; i++) {
        Oke *e = &b->oke[i];
        if (e->wrecked || !e->motion.s || hypotf(c[0] - e->x, c[2] - e->y) > reach)
            continue;
        OkeObb f, mine[OKE_BOXES];
        memcpy(f.c, c, sizeof f.c);
        f.c[1] = c[1] - ground_at(b, e->x, e->y);
        memcpy(f.ax, ax, sizeof f.ax);
        memcpy(f.h, h, sizeof f.h);
        int n = field_boxes(e, mine);
        if (whole) {
            float lo[3], hi[3], elo[3], ehi[3];
            slip_bounds(f.c, ax, whole, lo, hi);
            boxes_bounds(e, mine, n, elo, ehi);
            if (!battle_bounds_meet(lo, hi, elo, ehi))
                continue;
        }
        for (int k = 0; k < n; k++)
            if (e->motion.s->box[k].bone >= 0 && oke_obb_overlap(&mine[k], &f)) {
                if (box)
                    *box = k;
                return i;
            }
    }
    return -1;
}

/* The fragment's hit on OKE i's box (the Collision's record: the fragment's damage
 * (+0xb0) as the attack, no heat, no flags, the box, nobody's shot, at the box's
 * bone, the fragment's velocity (+0x70) as the push; the hit handler (vtable +0x1c,
 * receive_hit)), with effect 7 at the bone. */
void battle_fragment_hit(Battle *b, int i, int box, int damage, const float vel[3])
{
    if (!b || i < 0 || i >= b->count)
        return;
    Oke *e = &b->oke[i];
    if (!e->motion.s || box < 0 || box >= e->motion.s->n_boxes)
        return;
    const OkeBox *bx = &e->motion.s->box[box];
    float p[3] = {0.0f, root_height(e), 0.0f}, w[3];
    oke_skel_bone(e->motion.s, &e->motion.cur, bx->bone, p);
    to_field(e, p, w);
    add_fx_on(b, e, FX_MELEE_HIT, w, NULL);
    Shot s = {0};
    s.attack = damage;
    s.falloff_after = 1e9f;
    s.from = -1;
    s.vx = vel[0];
    s.vz = vel[1];
    s.vy = vel[2];
    int hp0 = e->hp;
    receive_hit(e, &s, bx->bone, bx->cls, w[0], w[2]);
    e->bump = true;
    SDL_Log("[battle] a fragment hits OKE %d (box %d) for %d: HP %d -> %d", e->index, box, damage, hp0, e->hp);
}

/* The downed body's branch of the same pass (FUN_0883f7b0 == 2), for one box of an
 * object: for each hit box of the body (a slot with a bone) its eight corners (in
 * the order of FUN_08b0acbc) are taken into the object box's frame; a corner inside
 * the box (FUN_08b0b1b0, edges included) marks a touch, and the first one inside
 * picks the face nearest it among the faces the box moved towards this step
 * (FUN_08b0b24c: the move is the model box's centre minus the ragdoll's box centre
 * from before the step, CRagdoll +0x4b40); that face's outward normal (0x08c8d0a0:
 * -x, +x, -y, +y, -z, +z, turned with the box) gives the ragdoll an impact at the
 * model box's centre (FUN_08a38a04), unless the ragdoll's box centre was inside the
 * object box (FUN_08b0b3a4 then answers 0). Every body box is tested. When any corner
 * touched, the ragdoll is pushed away from the object box's centre (FUN_08a38ae0 with
 * 0: only while a push time of 2/15 s or more is left). */
static void scenery_downed(Battle *b, Oke *e, const Scenery *o, int k, const OkeObb *mine, int nm)
{
    OkeObb box;
    scenery_obb_at(o, k, 0.0f, &box);
    float g = ground_at(b, e->x, e->y);
    bool any = false;
    for (int a = 0; a < nm && a < e->rag.n_boxes; a++) {
        if (e->motion.s->box[a].bone < 0)
            continue;
        const OkeObb *m = &mine[a];
        float c[3] = {m->c[0], m->c[1] + g, m->c[2]};
        float lc[3], lr[3], rel[3], rr[3];
        for (int r = 0; r < 3; r++) {
            rel[r] = c[r] - box.c[r];
            rr[r] = e->rag.box[a].cw[r] - box.c[r];
        }
        for (int r = 0; r < 3; r++) {
            lc[r] = rel[0] * box.ax[r][0] + rel[1] * box.ax[r][1] + rel[2] * box.ax[r][2];
            lr[r] = rr[0] * box.ax[r][0] + rr[1] * box.ax[r][1] + rr[2] * box.ax[r][2];
        }
        float move[3] = {lc[0] - lr[0], lc[1] - lr[1], lc[2] - lr[2]};
        /* FUN_08b0acbc: x min/max alternating; y max for the first four; z max, max,
         * min, min, min, min, max, max */
        static const signed char k_corner[8][3] = {{-1, 1, 1}, {1, 1, 1}, {-1, 1, -1}, {1, 1, -1},
                                                   {-1, -1, -1}, {1, -1, -1}, {-1, -1, 1}, {1, -1, 1}};
        int face = -1;
        bool touched = false;
        for (int q = 0; q < 8; q++) {
            float p[3], lp[3];
            for (int r = 0; r < 3; r++)
                p[r] = rel[r] + k_corner[q][0] * m->h[0] * m->ax[0][r] + k_corner[q][1] * m->h[1] * m->ax[1][r] +
                       k_corner[q][2] * m->h[2] * m->ax[2][r];
            for (int r = 0; r < 3; r++)
                lp[r] = p[0] * box.ax[r][0] + p[1] * box.ax[r][1] + p[2] * box.ax[r][2];
            bool in = true;
            for (int r = 0; r < 3 && in; r++)
                in = lp[r] - -box.h[r] >= 0.0f && box.h[r] - lp[r] >= 0.0f;
            if (!in)
                continue;
            touched = true;
            if (face >= 0)
                continue;
            /* FUN_08b0b24c: distances to the min x, max x, min y, max y, min z, max z
             * faces; a face counts when the move goes towards it */
            float dist[6] = {lp[0] + box.h[0], box.h[0] - lp[0], lp[1] + box.h[1],
                             box.h[1] - lp[1], lp[2] + box.h[2], box.h[2] - lp[2]};
            float best = 3.4028235e+38f;
            for (int f = 0; f < 6; f++) {
                float mv = move[f / 2];
                bool on = (f & 1) ? mv < 0.0f : mv > 0.0f;
                if (on && fabsf(dist[f]) < best) {
                    best = fabsf(dist[f]);
                    face = f;
                }
            }
        }
        any |= touched;
        bool inside = true;
        for (int r = 0; r < 3 && inside; r++)
            inside = lr[r] - -box.h[r] >= 0.0f && box.h[r] - lr[r] >= 0.0f;
        if (face >= 0 && !inside) {
            float sgn = (face & 1) ? 1.0f : -1.0f, n[3];
            for (int r = 0; r < 3; r++)
                n[r] = sgn * box.ax[face / 2][r];
            ragdoll_hit_plane(&e->rag, c, n);
        }
    }
    if (any)
        ragdoll_push_from(&e->rag, box.c, false);
}

/* The bounds the pair search takes for an object (FUN_08862edc, the scene's list +0x2c,
 * filled once before the battle): its model's box (FUN_08aabfc4), turned by the slip of
 * FUN_08b0c9a8, so the other way round, whatever state it's in. Without the model's box
 * (tests), the box round its current hit boxes. */
static void scenery_bounds(const Scenery *o, float lo[3], float hi[3])
{
    const float *m = o->bounds;
    if (m[3] > m[0]) {
        float c = cosf(o->turn), sn = sinf(o->turn);
        const float row[3][3] = {{c, 0.0f, -sn}, {0.0f, 1.0f, 0.0f}, {sn, 0.0f, c}};
        const float at[3] = {o->x, o->ground, o->y};
        slip_bounds(at, row, m, lo, hi);
        return;
    }
    for (int r = 0; r < 3; r++)
        lo[r] = 1e9f, hi[r] = -1e9f;
    for (int k = 0; k < o->n_box[o->state]; k++) {
        OkeObb box;
        scenery_obb_at(o, k, 0.0f, &box);
        for (int r = 0; r < 3; r++) {
            float ext = 0.0f;
            for (int a = 0; a < 3; a++)
                ext += fabsf(box.ax[a][r]) * box.h[a];
            lo[r] = fminf(lo[r], box.c[r] - ext);
            hi[r] = fmaxf(hi[r], box.c[r] + ext);
        }
    }
}

/* Whether the pair search pairs OKE e with the object (FUN_08b0cd68): do their bounds
 * meet? The OKE's can be smaller than its tilted boxes (oke_bounds). */
static bool scenery_bounds_meet(const Battle *b, const Oke *e, const Scenery *o)
{
    float lo[3], hi[3], slo[3], shi[3], g = ground_at(b, e->x, e->y);
    oke_bounds(e, lo, hi);
    lo[1] += g; /* oke_bounds: over the ground under the OKE */
    hi[1] += g;
    scenery_bounds(o, slo, shi);
    return battle_bounds_meet(lo, hi, slo, shi);
}

/* Collision (FUN_08865a2c), each OKE against each standing object (FUN_08aabe78)
 * whose bounds meet its own (scenery_bounds_meet). A knocked-down body (FUN_0883f7b0 == 2) takes scenery_downed for each
 * box of the object. Any other body:
 * for each box of the object, when any hit box of the body overlaps it
 * (FUN_08b0bec4), the body gets a push of 500 (FUN_0883f688 with 0) away from the
 * box's middle in the ground plane into its one-step acceleration (+0xb040,
 * FUN_0883f660), and the outward normal of the box's side face nearest the body's
 * position (FUN_08b0b57c: +-x, +-z of the box, table 0x08c46850) added to its
 * contact normal (+0xb060, FUN_0883f788). Runs after contact_frame, which clears the
 * contact normal. */
static void scenery_contact_frame(Battle *b)
{
    for (int i = 0; i < b->count; i++) {
        Oke *e = &b->oke[i];
        if (e->escaped)
            continue;
        OkeObb mine[OKE_BOXES];
        int nm = -1;
        for (int j = 0; j < b->n_scenery; j++) {
            const Scenery *o = &b->scenery[j];
            if (o->state >= 2 || !scenery_bounds_meet(b, e, o))
                continue;
            if (nm < 0) {
                nm = field_boxes(e, mine);
                if (nm > 0 && !e->rag_on)
                    boxes_share_bone_place(e, mine, nm);
            }
            for (int k = 0; k < o->n_box[o->state]; k++) {
                if (e->rag_on) {
                    /* the game marks the bump for every hit box it tests, touching or
                     * not, so what counts is that the two were paired */
                    e->bump = true;
                    scenery_downed(b, e, o, k, mine, nm);
                    continue;
                }
                OkeObb box;
                scenery_obb(b, o, k, e, &box);
                bool touch = false;
                for (int a = 0; a < nm && !touch; a++)
                    touch = oke_obb_overlap(&mine[a], &box);
                if (!touch)
                    continue;
                e->bump = true;
                float dx = e->x - box.c[0], dy = e->y - box.c[2], d = hypotf(dx, dy);
                if (d >= 1e-5f) {
                    dx /= d;
                    dy /= d;
                }
                e->push_x += dx * 500.0f;
                e->push_y += dy * 500.0f;
                /* the body's position in the box's frame, then the nearest of the
                 * four side faces */
                float rx = e->x - box.c[0], ry = e->y - box.c[2];
                float px = rx * box.ax[0][0] + ry * box.ax[0][2], pz = rx * box.ax[2][0] + ry * box.ax[2][2];
                float face[4] = {fabsf(box.h[0] - px), fabsf(-box.h[0] - px), fabsf(box.h[2] - pz),
                                 fabsf(-box.h[2] - pz)};
                int best = 0;
                for (int f = 1; f < 4; f++)
                    if (face[f] < face[best])
                        best = f;
                const float *axis = box.ax[best < 2 ? 0 : 2];
                float sign = (best & 1) ? -1.0f : 1.0f;
                e->motion.contact[0] += sign * axis[0];
                e->motion.contact[1] += sign * axis[2];
            }
        }
    }
}

/* Collision (FUN_08865a2c), each armed attack segment (+0x40 == 1) of each OKE
 * against the boxes of each standing object near it (FUN_08b0afa0): the first box
 * it meets takes the body's attack for the segment (FUN_0883f1ec, FUN_08aac39c).
 * At 0 HP the object breaks as a bullet breaks it (rubble, then blast or sound 0x34
 * at the segment, next state); otherwise sound 0x56 plays at the segment. Then the
 * next segment. Every frame it overlaps is a hit, as with bodies. No team check:
 * any OKE's swing hits. */
static void scenery_melee_frame(Battle *b)
{
    for (int i = 0; i < b->count; i++) {
        Oke *e = &b->oke[i];
        if (e->escaped)
            continue;
        float lo[3], hi[3];
        swing_bounds(e, lo, hi);
        for (int n = 0; n < OKE_ATTACKS; n++) {
            if (!e->seg_on[n])
                continue;
            bool done = false;
            for (int j = 0; j < b->n_scenery && !done; j++) {
                const Scenery *o = &b->scenery[j];
                float slo[3], shi[3];
                scenery_bounds(o, slo, shi);
                if (o->state >= 2 || !battle_bounds_meet(lo, hi, slo, shi))
                    continue;
                for (int k = 0; k < o->n_box[o->state]; k++) {
                    OkeObb box;
                    float at[3];
                    scenery_obb_at(o, k, 0.0f, &box);
                    if (!sweep_hits(e->seg_prev[n], e->seg[n], &box, at))
                        continue;
                    int attack = word_at(BODY_TABLE + (uint32_t)body_of(e) * 0x68 + 0x1c + 4u * (uint32_t)n, 0);
                    /* the rubble's push: from the body to the box, 75 long
                     * (FUN_088f18b4 doesn't use it) */
                    float dir[3] = {box.c[0] - e->x, 0.0f, box.c[2] - e->y}, l = hypotf(dir[0], dir[2]);
                    if (l >= 1e-4f)
                        dir[0] *= 75.0f / l, dir[2] *= 75.0f / l;
                    if (!scenery_hit(b, j, attack, dir, at))
                        emit(b, SE_MELEE_HIT, at[0], at[2]);
                    SDL_Log("[battle] OKE %d's attack segment %d hits scenery %d (box %d) for %d: HP %d, state %d",
                            e->index, n, j, k, attack, b->scenery[j].hp, b->scenery[j].state);
                    done = true; /* the next segment */
                    break;
                }
            }
        }
    }
}

/* An effect at a bone's place (FUN_08a6ae3c's matrix), moving with a fifth of the
 * OKE's velocity (FUN_08851d30: +0xb030 a frame x 30 x 0.2) and `up` more. */
static BattleFx *bone_fx(Battle *b, const Oke *o, int effect, int bone, float up)
{
    float p[3];
    bone_point(o, bone, p);
    float world = ground_at(b, o->x, o->y) + p[1]; /* bone_point: over the ground under the OKE */
    add_fx(b, effect, p[0], world - ground_at(b, p[0], p[2]), p[2]);
    BattleFx *f = &b->fx[(b->fx_next - 1) % MAX_FX];
    f->vel[0] = o->vel_x * 0.2f;
    f->vel[1] = o->motion.vz * 0.2f + up;
    f->vel[2] = o->vel_y * 0.2f;
    return f;
}

static uint32_t fx_rnd(Battle *b)
{
    b->fx_rng = b->fx_rng * 1103515245u + 12345u;
    return b->fx_rng >> 8;
}

/* The smoke of a broken part (FUN_08842ca4): effect 0x23 rising at 4 a second. */
static void part_smoke(Battle *b, const Oke *o, int bone)
{
    bone_fx(b, o, PART_SMOKE_FX, bone, 4.0f)->life = 4.0f;
}

/* The flame a broken part spits (FUN_08842d64): effect 0x1e thrown at 8 a second in a
 * random direction of the upper half, falling at 9.1 a second a second, for 1 s. */
static void part_flame(Battle *b, const Oke *o, int bone)
{
    float r[3];
    for (int k = 0; k < 3; k++) /* across: half of a signed number; up: an unsigned one */
        r[k] = (float)(fx_rnd(b) & 0xFFFFFFu) / 16777216.0f - (k == 1 ? 0.0f : 0.5f);
    r[0] *= 0.5f, r[2] *= 0.5f;
    float l = vlen3(r);
    BattleFx *f = bone_fx(b, o, FLAME_FX, bone, 0.0f);
    for (int k = 0; k < 3; k++)
        f->vel[k] += l > 1e-6f ? r[k] / l * 8.0f : (k == 1 ? 8.0f : 0.0f);
    f->life = 1.0f;
    f->fall = 9.1f;
}

/* What shows that a body is stunned, damaged or too hot (FUN_08851d30, once a game
 * frame until it blows up). They change nothing in the battle, so their random numbers
 * are their own (fx_rng; the game draws them from its one generator).
 * - Sparks (effect 0x1f) at a bone: at once while the OKE is stunned or going down,
 *   and 0.5 to 4.5 s apart on a broken part. New ones wait until the last ones end.
 *   They start at the bone and then follow it, at the far end (along its z) of the
 *   bone's first hit box.
 * - Smoke (0x1e, rising at 1) at a random bone every 0.1 s over the heat limit.
 * - Broken parts: every 0.1 s a random bone smokes and every 0.5 s one spits a flame,
 *   if it is broken; going down, any bone and both every 1/15 s. */
static void body_effects(Battle *b, Oke *o)
{
    const OkeScripts *s = o->motion.s;
    int bones = s ? (s->n_bones < OKE_BONES ? s->n_bones : OKE_BONES) : 0;
    if (bones == 0 || o->wrecked)
        return;
    const float dt = 1.0f / 30.0f;
    for (int k = 0; k < bones; k++) {
        if (o->spark_wait[k] == SPARK_NEVER) {
            if (o->part_hp[k] < 1)
                o->spark_wait[k] = (float)(fx_rnd(b) & 0xFFFFFFu) / 16777216.0f * 4.0f + 0.5f;
            if (o->stun_left > 0.0f || o->wreck_left >= 0.0f)
                o->spark_wait[k] = 0.0f;
        }
        o->spark_left[k] -= dt;
        if (o->spark_left[k] < 1e-5f) {
            if (o->spark_wait[k] != SPARK_NEVER)
                o->spark_wait[k] -= dt;
            if (o->spark_wait[k] <= 0.0f) {
                BattleFx *f = bone_fx(b, o, SPARK_FX, k, 0.0f);
                memset(f->vel, 0, sizeof f->vel);
                o->spark_fx[k] = b->fx_next - 1;
                o->spark_left[k] = SPARK_LENGTH;
                o->spark_wait[k] = SPARK_NEVER;
            }
        } else if (o->spark_fx[k] >= 0 && b->fx_next - o->spark_fx[k] <= MAX_FX) {
            float local[3] = {0.0f, 0.0f, 0.0f}, p[3], w[3];
            for (int i = 0; i < s->n_boxes; i++)
                if (s->box[i].bone == k) {
                    local[2] = s->box[i].c[2] + s->box[i].s[2] * 0.5f;
                    break;
                }
            if (o->motion.skel_ok && oke_skel_point(s, &o->motion.cur, k, local, p)) {
                BattleFx *f = &b->fx[o->spark_fx[k] % MAX_FX];
                to_field(o, p, w);
                f->x = w[0];
                f->h = ground_at(b, o->x, o->y) + w[1] - ground_at(b, w[0], w[2]);
                f->y = w[2];
            }
        }
    }
    if (o->heat > o->heat_max && (o->heat_fx -= dt) < 1e-5f) {
        bone_fx(b, o, FLAME_FX, (int)(fx_rnd(b) % (uint32_t)bones), 1.0f);
        o->heat_fx = 0.1f;
    }
    bool down = o->wreck_left > 0.0f;
    if ((o->smoke_fx -= dt) < 1e-5f) {
        int k = (int)(fx_rnd(b) % (uint32_t)bones);
        if (down || o->part_hp[k] < 1)
            part_smoke(b, o, k);
        o->smoke_fx = down ? 1.0f / 15.0f : 0.1f;
    }
    if ((o->flame_fx -= dt) < 1e-5f) {
        int k = (int)(fx_rnd(b) % (uint32_t)bones);
        if (down || o->part_hp[k] < 1)
            part_flame(b, o, k);
        o->flame_fx = down ? 1.0f / 15.0f : 0.5f;
    }
}

/* The dust of a moving body (FUN_08851d30, once a game frame).
 * - A tank (move type 3) whose pushes or turns ran this frame (+0xb19c): effect 0x2a
 *   every 5 units of way, between the third and fourth EARTH points, pointing the way
 *   the body moved; its size across is their distance x 0.357 and half of that up.
 *   Several in one frame lie 5 units apart along the way.
 * - A hovering body (type 2) less than 1 unit over the ground: the same at its own place,
 *   full size. It hovers at 1.5, so this shows only while it is down.
 * - A hovering body's quick move (scripts 0x1c-0x1f) shows effect 0x29 once, while a push
 *   runs. It stays with the body and points along the push, or the way the body faces. */
static void body_dust(Battle *b, Oke *o)
{
    if (o->wrecked)
        return;
    OkeMotion *m = &o->motion;
    const OkeScripts *s = m->s;
    float *v = o->moved, way = vlen3(v), under = ground_at(b, o->x, o->y);
    float p[3] = {o->x, m->h, o->y}, wide = 1.0f;
    bool dust = false;
    if (way > 0.0f && m->move_type == 3 && o->hum_push && !o->rag_on && s && m->skel_ok && s->n_feet == 4) {
        float at[2][3], f[3];
        dust = true;
        for (int i = 0; i < 2; i++) {
            dust = dust && oke_skel_point(s, &m->cur, s->foot_bone[2 + i], s->foot[2 + i], f);
            if (dust)
                to_field(o, f, at[i]);
        }
        if (dust) {
            float d[3] = {at[1][0] - at[0][0], at[1][1] - at[0][1], at[1][2] - at[0][2]};
            for (int k = 0; k < 3; k++)
                p[k] = at[0][k] + d[k] * 0.5f;
            wide = vlen3(d) * 0.357f;
        }
    } else if (way > 0.0f && m->move_type == 2 && m->h < 1.0f) {
        dust = true;
    }
    if (dust) {
        float dir[3] = {v[0] / way, v[1] / way, v[2] / way};
        for (o->dust_way += way; o->dust_way > 5.0f; o->dust_way -= 5.0f) {
            add_fx_dir(b, WAY_DUST_FX, p[0], under + p[1] - ground_at(b, p[0], p[2]), p[2], dir);
            if (m->move_type == 3) {
                BattleFx *f = &b->fx[(b->fx_next - 1) % MAX_FX];
                f->wide = wide;
                f->tall = wide * 0.5f;
            }
            for (int k = 0; k < 3; k++)
                p[k] += dir[k] * 5.0f;
        }
    }
    memset(o->moved, 0, sizeof o->moved);

    float dash[3] = {sinf(o->heading * DEG), 0.0f, -cosf(o->heading * DEG)};
    bool pushed = false;
    for (int i = 0; i < 6; i++) {
        if (m->push_t[i] <= 0.0f)
            continue;
        pushed = true;
        float a[3] = {i == 4 ? 0.0f : m->push[i][0], i == 4 ? m->lift : 0.0f, i == 4 ? 0.0f : m->push[i][1]};
        if (vlen3(a) > 0.0f)
            memcpy(dash, a, sizeof dash);
    }
    if (m->move_type == 2 && !o->rag_on && m->script >= 0x1c && m->script <= 0x1f && !m->dash_dust && pushed) {
        m->dash_dust = true;
        add_fx_dir(b, DASH_DUST_FX, o->x, m->h, o->y, dash);
        o->dash_fx = b->fx_next;
    }
    if (o->dash_fx > 0) {
        BattleFx *f = &b->fx[(o->dash_fx - 1) % MAX_FX];
        if (b->fx_next - o->dash_fx >= MAX_FX || !f->live) {
            o->dash_fx = 0;
        } else {
            f->x = o->x, f->h = m->h, f->y = o->y;
            memcpy(f->dir, dash, sizeof f->dir);
        }
    }
}

/* CBattleOkeThruster (FUN_0883a060, from the physics FUN_0884df08): a flame grows by 4 a
 * second while one of its push or turn channels ran in the step, and dies down as fast.
 * An OKE out of hit points keeps them as they are; a knock-down puts them out
 * (FUN_08843ce8 -> FUN_0883a130). */
static void thrusters_step(Oke *o)
{
    int body = body_of(o);
    if (o->hp <= 0 || body < 0 || body >= THRUSTER_BODIES)
        return;
    for (int i = 0; i < OKE_THRUSTERS; i++) {
        uint32_t row = THRUSTER_TABLE + (uint32_t)body * 0x100u + (uint32_t)i * 0x40u;
        if (word_at(row, -1) < 0)
            continue;
        float d = (word_at(row + 8, 0) & o->motion.step_pushes) ? 4.0f / 30.0f : -4.0f / 30.0f;
        o->thrust[i] = fminf(fmaxf(o->thrust[i] + d, 0.0f), 1.0f);
    }
}

/* Burning (CBattleOke::UpdateGameAfter, FUN_08851d30, once a game frame, after the
 * cooling): while +0xb13c is above 0 the OKE takes 12 heat a frame (6 with armour
 * type 4, card +0x284; FUN_0883d960, capped at 120%), the time runs down by the
 * frame's step (cut to 0 below 1e-5), and each time its flame clock (+0xb140) runs
 * out effect 0x21 (ef_fir01, camera facing) plays at a random bone of the model
 * (the global random % the model's bone count, FUN_08a6ae3c) and the clock starts
 * again at 0.1 s. The game's frame is a 30 Hz step at normal speed, as here. */
static void burn_frame(Battle *b, Oke *o)
{
    if (o->burn_left <= 0.0f)
        return;
    const float dt = 1.0f / 30.0f;
    add_heat(o, o->armour_type == 4 ? 6 : 12);
    o->burn_left -= dt;
    if (o->burn_left < 1e-5f)
        o->burn_left = 0.0f;
    o->burn_fx -= dt;
    if (o->burn_fx >= 1e-5f)
        return;
    int bones = o->motion.s ? o->motion.s->n_bones : 0;
    uint32_t r = rnd(b);
    bone_fx(b, o, BURN_FX, bones > 0 ? (int)(r % (uint32_t)bones) : -1, 0.0f);
    o->burn_fx = 0.1f;
}

static void collision_frame(Battle *b)
{
    /* FUN_08851d30, which runs before the frame's Collision: the bump sound when something
     * touched a body that nothing touched a frame ago. So a touch is heard one frame after
     * it (PPSSPP, 2026-12-30: a wall's effect at 9.600 s, its sound at 9.633). */
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        if (o->bump && !o->bump_last && !o->wrecked)
            emit_body(o, BODY_BUMP);
        o->bump_last = o->bump;
        o->bump = false;
    }
    for (int i = 0; i < b->count; i++)
        if (!b->oke[i].escaped)
            burn_frame(b, &b->oke[i]);
    wall_frame(b);
    for (int i = 0; i < b->count; i++)
        track_segments(&b->oke[i]);
    contact_frame(b);
    scenery_contact_frame(b);
    melee_frame(b);
    scenery_melee_frame(b);
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        if (!o->escaped) {
            body_effects(b, o);
            body_dust(b, o);
        }
        wreck_frame(b, o);
        engine_frame(o);
    }
}

/* FUN_08810af8(radius, bullet manager, who, matrix): every bullet not shot by OKE
 * `who` within `radius` of the point, flying within 60 degrees (0x3f860a92) of
 * straight at it, is turned away by 0.0698 rad (4 degrees, 0x08cce2b4) about the
 * axis between its flight and the way to the point (FUN_0881103c), keeping its
 * speed; once a frame (here scaled to the step). */
static void deflect_shots(Battle *b, int who, float x, float z, float y, float radius, float dt)
{
    for (int j = 0; j < MAX_SHOTS; j++) {
        Shot *s = &b->shots[j];
        if (!s->live || s->melee || s->mine >= 0 || s->from == who)
            continue;
        float to[3] = {x - s->x, z - s->z, y - s->y};
        if (vlen3(to) >= radius)
            continue;
        float v[3] = {s->vx, s->vz, s->vy}, l = vlen3(v);
        float dir[3], tl = vlen3(to);
        if (l < 1e-6f || tl < 1e-6f || !shot_nose(s, dir))
            continue;
        float c = (dir[0] * to[0] + dir[1] * to[1] + dir[2] * to[2]) / tl;
        if (acosf(SDL_clamp(c, -1.0f, 1.0f)) >= 1.0471976f)
            continue;
        /* turn away: towards the point by a negative angle */
        float away[3] = {2.0f * dir[0] - to[0] / tl, 2.0f * dir[1] - to[1] / tl, 2.0f * dir[2] - to[2] / tl};
        turn_towards_dir(dir, away, 0.0698132f * dt * 30.0f);
        s->vx = dir[0] * l;
        s->vz = dir[1] * l;
        s->vy = dir[2] * l;
        memcpy(s->nose, dir, sizeof s->nose);
        s->deflected = true;
    }
}

/* FUN_088125e0 for a Jamming Fog (bullet 0x2d): once it is 2/3 s old it lets its
 * cloud go, 28 ef_jfg00 puffs (effect 0x2c, camera-facing) at the bullet, each with
 * a velocity of 80 along the bullet's flight turned about its x axis by -4..4
 * degrees and about its y axis by -45, -30 .. +45 (four puffs each) plus -4..4,
 * a life of 1 s (Play's first argument) and the bullet's matrix x 0.25 (a guess
 * that it is a size: the matrix's diagonal is scaled). From then on every frame
 * it is out the battle's visibility drops by 10, down to 50 (FUN_088614d0). */
static void jamming_fog(Battle *b, Shot *s, float dt)
{
    if (s->bullet != 0x2d || s->melee || s->mine >= 0 || !s->live)
        return;
    if (!s->fog_open && s->age >= 2.0f / 3.0f) {
        float z[3] = {s->vx, s->vz, s->vy}, l = vlen3(z);
        if (l < 1e-6f) {
            z[0] = 0.0f;
            z[1] = 0.0f;
            z[2] = 1.0f;
        } else
            for (int k = 0; k < 3; k++)
                z[k] /= l;
        /* the bullet's axes: x level across the flight, y its up */
        float x[3] = {z[2], 0.0f, -z[0]}, xl = hypotf(x[0], x[2]);
        if (xl < 1e-6f) {
            x[0] = 1.0f;
            x[2] = 0.0f;
        } else {
            x[0] /= xl;
            x[2] /= xl;
        }
        float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
        const float deg = 3.14159265f / 180.0f;
        float h = s->z - ground_at(b, s->x, s->y);
        for (int i = 0; i < 28; i++) {
            float ax = (sim_frand(b) * 8.0f - 4.0f) * deg;
            float ay = ((float)(i / 4) * 15.0f - 45.0f + sim_frand(b) * 8.0f - 4.0f) * deg;
            /* (0, 0, 80) turned about y by ay, then about x by ax, in the bullet's axes */
            float lx = sinf(ay), lz = cosf(ay);
            float ly = -lz * sinf(ax);
            lz *= cosf(ax);
            float v[3];
            for (int k = 0; k < 3; k++)
                v[k] = (x[k] * lx + y[k] * ly + z[k] * lz) * 80.0f;
            BattleFx *f = &b->fx[b->fx_next++ % MAX_FX];
            *f = (BattleFx){true, 0x2c, s->x, h, s->y, {0.0f, 0.0f, 0.0f}, 0.0f, {v[0], v[1], v[2]}, 1.0f, 0.25f, 0.0f, 0.0f, 0.0f, 0, 0};
        }
        s->fog_open = true;
    }
    if (s->fog_open)
        b->visibility = fmaxf(b->visibility - 10.0f * 30.0f * dt, 50.0f);
}

/* FUN_088125e0 after the move: a Sonic Blaster wave (bullet 0x2c) and a Flying
 * Decoy (bullet 0x30) under 1.8 s old add the distance flown to +0x1a0; while that
 * is over 0, effect 0x30 (wave, every 16) or 0x2b (decoy, every 2.5) plays at the
 * bullet's matrix (its flight along +z), starting where the bullet now is and
 * stepping that far along its +z each time. The wave's visible rings are these. */
static void shot_trail(Battle *b, Shot *s, float step)
{
    if (s->melee || s->mine >= 0 || !(s->bullet == 0x2c || (s->bullet == 0x30 && s->age < 1.8f)))
        return;
    bool wave = s->bullet == 0x2c;
    int effect = wave ? 0x30 : 0x2b;
    float gap = wave ? 16.0f : 2.5f;
    float dir[3] = {0.0f, 0.0f, 0.0f};
    bool has = shot_nose(s, dir);
    float x = s->x, y = s->y, z = s->z;
    for (s->trail += step; s->trail > 0.0f; s->trail -= gap) {
        add_fx_dir(b, effect, x, z - ground_at(b, x, y), y, has ? dir : NULL);
        x += dir[0] * gap;
        z += dir[1] * gap;
        y += dir[2] * gap;
    }
}

/* The bullet manager's update (FUN_088125e0), first, for every Sonic Blaster wave
 * (bullet 0x2c) in flight:
 * - FUN_08810af8(30): bullets not its shooter's within 30 that fly at it are bent
 *   away (deflect_shots);
 * - FUN_0881098c(30): every bullet of ANY team within 30 that accelerates (+0x14 of
 *   0x08c69c74 over 0: the missiles), other waves aside, ends (state 2) with its
 *   ground hit's effect and sound (FUN_0881086c) where it is;
 * - FUN_08816138(30): every mine within 30 blows up. */
static void sonic_waves(Battle *b, float dt)
{
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *w = &b->shots[i];
        if (!w->live || w->mine >= 0 || w->melee || w->bullet != 0x2c)
            continue;
        deflect_shots(b, w->from, w->x, w->z, w->y, 30.0f, dt);
        for (int j = 0; j < MAX_SHOTS; j++) {
            Shot *s = &b->shots[j];
            if (!s->live || s == w || s->melee)
                continue;
            float dx = s->x - w->x, dy = s->y - w->y, dz = s->z - w->z;
            if (sqrtf(dx * dx + dy * dy + dz * dz) >= 30.0f)
                continue;
            if (s->mine >= 0) {
                blow_mines(b, w->x, w->y, w->z, NULL);
            } else if (s->bullet >= 0 && s->bullet < NO_BULLET && s->bullet != 0x2c &&
                       float_at(0x00465C74u + (uint32_t)s->bullet * 0x34 + 0x14, 0.0f) > 0.0f) {
                float dir[3] = {s->vx, s->vz, s->vy};
                emit(b, ground_se(s->bullet), s->x, s->y);
                add_fx_dir(b, ground_fx(s->bullet), s->x, s->z - ground_at(b, s->x, s->y), s->y, dir);
                end_shot(b, s, SHOT_END_WAVE);
            }
        }
    }
}

/* The scenery as this frame's bullets meet it. The game finds every bullet's hit before
 * any of them does damage (FUN_08813fa4 comes last), so an object that one bullet breaks
 * still stops the others of that frame: its state at the start of the bullets counts. */
typedef struct ShotScenery {
    bool ready; /* the bounds below, made when the first bullet needs them */
    int state[MAX_SCENERY];
    float lo[MAX_SCENERY][3], hi[MAX_SCENERY][3];
} ShotScenery;

/* The bullet-scenery pairs: the step p0 -> p1 (x, height, y) against each box of the
 * objects standing and with bounds that meet the step's (FUN_08862edc). Returns the object
 * it enters before *t and sets *t, or -1. */
static int shot_scenery_hit(const Battle *b, ShotScenery *sc, const float p0[3], const float p1[3], float *t)
{
    int hit = -1;
    float lo[3], hi[3];
    for (int r = 0; r < 3; r++) {
        lo[r] = fminf(p0[r], p1[r]);
        hi[r] = fmaxf(p0[r], p1[r]);
    }
    if (!sc->ready)
        for (int i = 0; i < b->n_scenery; i++)
            scenery_bounds(&b->scenery[i], sc->lo[i], sc->hi[i]);
    sc->ready = true;
    for (int i = 0; i < b->n_scenery; i++) {
        const Scenery *o = &b->scenery[i];
        if (sc->state[i] >= 2 || !battle_bounds_meet(lo, hi, sc->lo[i], sc->hi[i]))
            continue;
        Scenery was;
        if (o->state != sc->state[i]) {
            was = *o;
            was.state = sc->state[i];
            o = &was;
        }
        for (int k = 0; k < o->n_box[o->state]; k++) {
            OkeObb box;
            scenery_obb_at(o, k, 0.0f, &box);
            float u = segment_box(&box, p0, p1);
            if (u >= 0.0f && u < *t) {
                *t = u;
                hit = i;
            }
        }
    }
    return hit;
}

/* The bullet-land pairs (FUN_08b0c69c on the two triangles of each cell): where the step
 * goes through the land from above, before *t. From below it goes through freely. The map
 * ends at its edge: past it a bullet meets nothing and ends without a sound 500 from the
 * middle (PPSSPP, weapons 26-35: none of 716 impacts is off the map). The height is asked
 * at `n` places along the step, and the crossing is then closed in on. */
static bool shot_ground_hit(const Battle *b, const float p0[3], const float p1[3], int n, float *t)
{
    float from = 0.0f;
    bool above = p0[1] - land_at(b, p0[0], p0[2]) >= -1e-3f; /* a child starts on the ground, give or take rounding */
    for (int k = 1; k <= n; k++) {
        float u = (float)k / (float)n;
        float x = p0[0] + (p1[0] - p0[0]) * u, y = p0[2] + (p1[2] - p0[2]) * u;
        bool over = p0[1] + (p1[1] - p0[1]) * u >= land_at(b, x, y);
        if (above && !over) {
            float a = from, c = u;
            for (int i = 0; i < 20; i++) {
                float m = (a + c) * 0.5f;
                if (p0[1] + (p1[1] - p0[1]) * m >= land_at(b, p0[0] + (p1[0] - p0[0]) * m, p0[2] + (p1[2] - p0[2]) * m))
                    a = m;
                else
                    c = m;
            }
            if (a >= *t)
                return false;
            x = p0[0] + (p1[0] - p0[0]) * a;
            y = p0[2] + (p1[2] - p0[2]) * a;
            if (x >= 0.0f && x <= FIELD && y >= 0.0f && y <= FIELD) {
                *t = a;
                return true;
            }
        }
        above = over;
        from = u;
        if (from >= *t)
            return false;
    }
    return false;
}

/* One game frame of the bullets and mines (see battle_sim_step). */
static void shots_frame(Battle *b, float dt)
{
    sonic_waves(b, dt);
    static ShotTargets tg; /* rebuilt here every step */
    for (int m = 0; m < b->count; m++) {
        tg.n[m] = oke_alive(&b->oke[m]) ? field_boxes(&b->oke[m], tg.box[m]) : 0;
        tg.ground[m] = ground_at(b, b->oke[m].x, b->oke[m].y);
        boxes_bounds(&b->oke[m], tg.box[m], tg.n[m], tg.lo[m], tg.hi[m]);
    }
    /* CBattleScene's frame updates the dispensers (the mines, FUN_08815c54) before the
     * bullet manager (FUN_088125e0), so every bullet a mine's volley shoots this frame
     * also moves this frame. The port keeps both in one table: the mines run first,
     * then the bullets (before 2026-12-20 one loop ran them in slot order, so a volley's
     * children in slots below the mine waited a frame). */
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &b->shots[i];
        if (!s->live || s->mine < 0)
            continue;
        /* A mine runs and moves at 30 Hz in mine_tick (with the contact test). */
        for (s->clock += dt; s->clock >= 1.0f / 30.0f && s->live; s->clock -= 1.0f / 30.0f)
            mine_tick(b, s);
        if (!s->live)
            continue;
        if (s->hover) {
            if (fabsf(s->x - FIELD * 0.5f) > 500.0f || fabsf(s->y - FIELD * 0.5f) > 500.0f ||
                fabsf(s->z) > 500.0f) {
                end_shot(b, s, SHOT_END_FIELD);
                continue;
            }
        }
        s->age += dt;
    }
    mines_apart(b);
    static ShotScenery sc;
    sc.ready = false;
    for (int i = 0; i < b->n_scenery; i++)
        sc.state[i] = b->scenery[i].state;
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &b->shots[i];
        if (!s->live || s->mine >= 0)
            continue;
        if (s->mine < 0 && !s->melee && s->bullet >= 0) {
            /* FUN_088125e0 before the move: the split test (FUN_08811580 ends the
             * bullet), the fuse of a turning bullet (past 0x30 it bursts with its
             * hit effect, FUN_0881062c), then the steering and acceleration. */
            float dir[3];
            if (split_due(b, s, dir)) {
                split_shot(b, s, dir);
                continue;
            }
            /* bullet 0x44 within 30 of its mine splits there (FUN_088125e0 ->
             * FUN_08811580) */
            const Shot *hm = s->bullet == 0x44 ? home_mine_of(b, s) : NULL;
            if (hm) {
                float d[3] = {s->x - hm->x, s->z - hm->z, s->y - hm->y};
                if (vlen3(d) < 30.0f) {
                    if (!shot_nose(s, dir)) {
                        dir[0] = dir[2] = 0.0f;
                        dir[1] = 1.0f;
                    }
                    split_shot(b, s, dir);
                    continue;
                }
            }
            bool burnt = s->turn > 0.0f && s->fuse > 0.0f && s->age > s->fuse;
            if (burnt && s->bullet > 0x30) {
                float d[3] = {s->vx, s->vz, s->vy};
                add_fx_dir(b, impact_fx(s->bullet), s->x, s->z - ground_at(b, s->x, s->y), s->y, d);
                emit(b, impact_se(s->bullet), s->x, s->y);
                end_shot(b, s, SHOT_END_FUSE);
                continue;
            }
            /* a Flying Decoy (0x30) only stops turning then, and falls back */
            if (!burnt)
                steer_shot(b, s, dt);
        }
        /* A ballistic bullet's velocity takes its fall before it moves
         * (FUN_088125e0: +0x30 x the scale x the step, down, then the move). */
        float nose[3];
        bool points = shot_nose(s, nose);
        if (s->fall > 0.0f) {
            float down[3];
            fall_dir(b, s, down);
            s->vx += down[0] * s->fall * dt;
            s->vz += down[1] * s->fall * dt;
            s->vy += down[2] * s->fall * dt;
        }
        /* ... and its slowing (+0x18 a second along its nose), also before the move, on
         * its speed across the ground alone: that never goes under half its base speed
         * (+0xc), and is brought up to it when the climb of a turning bullet has eaten it
         * (the Flying Decoy speeds up as it climbs). The game leaves the slowing's own
         * upward part in the length it compares, as here. */
        if (s->drag > 0.0f && points) {
            float d = s->drag * dt;
            float vx = s->vx - nose[0] * d, vy = s->vy - nose[2] * d;
            float v = sqrtf(vx * vx + vy * vy + nose[1] * d * nose[1] * d);
            float up = v > 0.0f && v < s->min_speed ? s->min_speed / v : 1.0f;
            s->vx = vx * up;
            s->vy = vy * up;
        }
        float step = hypotf(hypotf(s->vx, s->vy), s->vz) * dt;
        int bone = -1, cls = 0;
        float hx = s->x, hy = s->y, hz = s->z;
        bool ground = false;
        int scen = -1; /* a scenery object's box it meets (the Collision's hit kind 2) */
        Oke *e = NULL; /* the OKE it meets */
        /* The Collision (FUN_08865a2c): the step's straight line against the OKEs' boxes,
         * then the scenery's, then the land's triangles; the nearest along the line wins, a
         * tie goes to the earlier. */
        float p0[3] = {s->x, s->z, s->y}, p1[3] = {s->x + s->vx * dt, s->z + s->vz * dt, s->y + s->vy * dt};
        if (!s->hover) {
            int obox = -1;
            float t = 2.0f;
            int ohit = shot_box_hit(b, &tg, s, p0, p1, s->age + dt, &obox, &t);
            if (ohit >= 0) {
                e = &b->oke[ohit];
                bone = e->motion.s->box[obox].bone;
                cls = e->motion.s->box[obox].cls;
            }
            /* OKEs without a skeleton: the old footprint test (hit_box) in half-unit samples */
            int n = (int)(step / 0.5f) + 1;
            for (int m = 0; m < b->count; m++) {
                Oke *f = &b->oke[m];
                if (tg.n[m] != 0 || !oke_alive(f) || (m == s->from && s->age + dt <= 0.3f))
                    continue;
                for (int k = 1; k <= n && (float)k / (float)n < t; k++) {
                    float u = (float)k / (float)n;
                    int c, at = hit_box(f, p0[0] + (p1[0] - p0[0]) * u, p0[2] + (p1[2] - p0[2]) * u, &c);
                    if (at < 0)
                        continue;
                    e = f;
                    bone = at;
                    cls = c;
                    t = u;
                }
            }
            if (!s->melee) {
                int at = shot_scenery_hit(b, &sc, p0, p1, &t);
                if (at >= 0) {
                    scen = at;
                    bone = -1;
                }
                if (shot_ground_hit(b, p0, p1, n, &t)) {
                    ground = true;
                    scen = bone = -1;
                }
            }
            if (bone >= 0 || scen >= 0 || ground) {
                hx = p0[0] + (p1[0] - p0[0]) * t;
                hz = p0[1] + (p1[1] - p0[1]) * t;
                hy = p0[2] + (p1[2] - p0[2]) * t;
            }
        }
        shot_trail(b, s, step); /* from where the bullet was: the first at the muzzle (PPSSPP) */
        s->x += s->vx * dt;
        s->y += s->vy * dt;
        s->z += s->vz * dt;
        jamming_fog(b, s, dt);
        s->age += dt;
        if (bone >= 0) {
            receive_hit(e, s, bone < OKE_BONES ? bone : -1, cls, hx, hy);
            emit(b, impact_se(s->bullet), hx, hy);
            float dir[3] = {s->vx, s->vz, s->vy};
            if (s->from >= 0 && s->from < b->count)
                b->oke[s->from].hits++;
            bullet_blast(b, s, hx, hz, hy, false, dir);
            add_fx_dir(b, impact_fx(s->bullet), hx, hz - ground_at(b, hx, hy), hy, dir);
            end_shot(b, s, SHOT_END_OKE);
            /* The next update (state 2, hit kind 1): a bullet with a split reach
             * over 1/6 s old still lets its children go, from where it hit. */
            if (s->bullet >= 0 && split_float(s->bullet, 4, NO_FLOAT) < NO_FLOAT && s->age > 1.0f / 6.0f &&
                s->split_at < NO_FLOAT) {
                float l = vlen3(dir);
                for (int k = 0; k < 3 && l > 1e-6f; k++)
                    dir[k] /= l;
                s->x = hx;
                s->y = hy;
                s->z = hz;
                split_shot(b, s, dir);
            }
        } else if (scen >= 0) {
            /* FUN_08813fa4, hit kind 2: the blast of a flag-0x20 bullet, then the
             * object takes the bullet's attack (the table's, before any fall-off:
             * FUN_08aac39c) and may break, then FUN_0881074c plays the bullet's hit
             * effect and sound (the same row as an OKE hit) where it struck. The
             * bullet ends; a scenery hit never lets children go (FUN_088125e0 skips
             * hit kind 2). */
            float dir[3] = {s->vx, s->vz, s->vy};
            bullet_blast(b, s, hx, hz, hy, false, dir);
            if (s->bullet >= 0 && s->bullet < NO_BULLET)
                scenery_hit(b, scen, word_at(0x003C71A4u + (uint32_t)s->bullet * 0x14, 0), dir, NULL);
            emit(b, impact_se(s->bullet), hx, hy);
            add_fx_dir(b, impact_fx(s->bullet), hx, hz - ground_at(b, hx, hy), hy, dir);
            end_shot(b, s, SHOT_END_SCENERY);
        } else if (ground) {
            /* FUN_0881086c: the ground hit's sound and effect, with the bullet's
             * matrix (its flight along +z); the bullet ends (+0x190 = 2). */
            float dir[3] = {s->vx, s->vz, s->vy};
            bullet_blast(b, s, hx, hz, hy, true, dir);
            emit(b, ground_se(s->bullet), hx, hy);
            add_fx_dir(b, ground_fx(s->bullet), hx, 0.0f, hy, dir);
            end_shot(b, s, SHOT_END_GROUND);
            /* The next update (state 2, hit kind 3): a bullet whose split row says
             * so (word 6 = 1: the launcher shells, the missiles' bomblets) turns
             * to the ground's up (FUN_08860018, FUN_08810edc by pi) and splits;
             * one with a reach (but not 10-12) over 1/6 s old splits along its
             * flight. */
            if (s->bullet >= 0) {
                bool reach = split_float(s->bullet, 4, NO_FLOAT) < NO_FLOAT;
                s->x = hx;
                s->y = hy;
                s->z = ground_at(b, hx, hy);
                if (split_word(s->bullet, 6, 0) == 1) {
                    float n[3];
                    ground_normal(b, hx, hy, n);
                    split_shot(b, s, n);
                } else if (reach && !(s->bullet >= 10 && s->bullet <= 12) && s->age > 1.0f / 6.0f &&
                           s->split_at < NO_FLOAT) {
                    float l = vlen3(dir);
                    for (int k = 0; k < 3 && l > 1e-6f; k++)
                        dir[k] /= l;
                    split_shot(b, s, dir);
                }
            }
        } else if (fabsf(s->x - FIELD * 0.5f) > 500.0f || fabsf(s->y - FIELD * 0.5f) > 500.0f ||
                   fabsf(s->z) > 500.0f) {
            /* The game frees a bullet once it is 500 units from the centre on any
             * axis; there's no time limit (the fuse at +0x1c / +0x20 is off for
             * every bullet). */
            end_shot(b, s, SHOT_END_FIELD);
        }
    }
}

static void enemies_return_frame(Battle *b, float dt);

void battle_sim_step(Battle *b, float dt)
{
    b->tick++;
    b->time += dt;
    b->n_dmg_log = 0; /* FUN_088689c8 -> FUN_089ecf34 */
    if (b->enemies_return)
        enemies_return_frame(b, dt);
    uint64_t perf_t0 = PERF_BEGIN();
    /* The chips run once a game frame with the frame's step (FUN_0883eb2c ->
     * FUN_08840494 -> CBattleOkePgChip::Update FUN_088573dc, 1/30 s at 30 fps), on the
     * same 30 Hz frames as the sight, the scripts and the shots. Run every 60 Hz step
     * a chip could act half a frame early, and a fire chip's turn started a frame
     * sooner than in PPSSPP (gap 2, after PR 209). */
    /* Every OKE's lead velocity is final before any sight runs (the game sets it at
     * the end of the previous frame, FUN_08851d30); run inside each OKE's own sight
     * step, an OKE aiming at a higher-numbered one led with a value a frame old
     * (Windows, PR 228: 0.09 degrees of mount yaw). */
    /* FUN_0883e8a8, first in each OKE's frame: a ragdoll that settled on the last
     * frame ends (up again) before the sight and the chips run. */
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        if (o->escaped)
            continue;
        if (o->rag_on && ragdoll_settled(&o->rag) && o->motion.script_clock + dt >= 1.0f / 30.0f - 1e-6f)
            rag_end(o);
    }
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        if (o->escaped)
            continue;
        for (float c = o->sight_clock + dt; c >= 1.0f / 30.0f; c -= 1.0f / 30.0f)
            lead_velocity_frame(o);
    }
    for (int i = 0; i < b->count; i++)
        if (!b->oke[i].escaped)
            oke_sight_step(&b->oke[i], dt);
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        for (o->chip_clock += dt; o->chip_clock >= 1.0f / 30.0f; o->chip_clock -= 1.0f / 30.0f) {
            if (g_battle_chip_hook)
                g_battle_chip_hook(b, i);
            if (!oke_alive(o) || o->stun_left > 0.0f) /* FUN_08840494: not while stunned */
                continue;
            if (o->motion.s)
                observer_frame(o);
            pgchip_update(&o->vm, 1.0f / 30.0f, &o->base, b->history[i]);
        }
    }
    psp_perf_end(PERF_CHIPS, perf_t0);
    for (int i = 0; i < b->count; i++)
        if (!b->oke[i].escaped)
            oke_step(&b->oke[i], dt);
    if (g_battle_debug_actions)
        for (int i = 0; i < b->count; i++)
            debug_frame(b, &b->oke[i]);
    for (b->collide_clock += dt; b->collide_clock >= 1.0f / 30.0f; b->collide_clock -= 1.0f / 30.0f)
        collision_frame(b);
    for (int i = 0; i < MAX_FX; i++) {
        BattleFx *f = &b->fx[i];
        if (f->live && (f->age += dt) > 4.0f) /* the longest effect is 2 s */
            f->live = false;
        if (f->live && f->follow > 0 && f->follow <= b->count) { /* the landing dust */
            f->x = b->oke[f->follow - 1].x;
            f->y = b->oke[f->follow - 1].y;
        }
    }
    /* The bullets (FUN_088125e0, then FUN_08865a2c's bullet tests) run once a game
     * frame with its whole step, after the OKEs (FUN_088689c8: FUN_08820a14, the
     * dispensers, then the bullets), so a shot fired in a frame moves a full 1/30 s
     * in it. Before 2026-12-20 the port moved them every 60 Hz step: a new shot (fired
     * on the frame's second step) moved only 1/60 s in its first frame and stayed
     * 4.6 units behind PPSSPP's (Windows, body 27), so some hits came a step late. */
    for (b->shot_clock += dt; b->shot_clock >= 1.0f / 30.0f; b->shot_clock -= 1.0f / 30.0f)
        shots_frame(b, 1.0f / 30.0f);
    /* FUN_088689c8 after the bullets: the visibility comes back up to 500. */
    b->visibility = fminf(b->visibility + b->visibility_rate * dt, 500.0f);
    for (int i = 0; i < b->count; i++)
        if (b->oke[i].hp < 0)
            b->oke[i].hp = 0;
    /* The judge (CBattleScene FUN_088689c8): the battle is over once a team has no
     * OKE left (FUN_0881f908: one that is still updated, +0xb6a8, which its final
     * blast clears, so a wreck counts until it blows up), at the time limit, or,
     * with Defeat Leader, once a leader has blown up (FUN_0881f860; the time kept at
     * +0xd4b94). From then on +0xd4b8c counts the seconds while the battle goes on;
     * the lights dim from 1 s (battle_end_fade) and the scene ends after 2 s
     * (FUN_08864c64: +0xd4b8c > 2). The winner by CBattleParam's
     * condition, at the end: battle_decide. */
    bool over = false;
    if (b->condition == 3)
        for (int side = 0; side < 2; side++)
            if (!battle_leader_alive(b, side)) {
                over = true;
                if (b->leader_down[side] < 0.0f)
                    b->leader_down[side] = (float)(int)(b->time * 10.0f) / 10.0f;
            }
    /* FUN_0881ed9c: every OKE still updated is out of energy. */
    bool powered = false;
    for (int i = 0; i < b->count; i++)
        powered |= !b->oke[i].wrecked && b->oke[i].energy > 0.0f;
    if (!powered)
        over = true;
    int alive0 = battle_team_standing(b, 0), alive1 = battle_team_standing(b, 1);
    if (b->enemies_return) /* the judge skips the team that comes back (FUN_0881ed80) */
        alive1 = 1;
    if (over || alive0 == 0 || alive1 == 0 || b->time >= battle_time_limit(b))
        b->over_t += dt;
    if (b->over_t > 2.0f)
        b->result = battle_decide(b);
}

int battle_team_standing(const Battle *b, int side)
{
    int n = 0;
    for (int i = 0; i < b->count; i++)
        n += b->oke[i].side == side && !b->oke[i].wrecked;
    return n;
}

/* The enemies' return (the first part of FUN_08820a14, before the OKEs update; the
 * enemy is the game's team 1 there, FUN_0881ed80). While one is out of play the wait
 * runs down (to 0 at once when all are); then the first one out comes back
 * (FUN_0881eb60) and the wait is 30 s again (FUN_0887e288 from FUN_08819478). It
 * comes back 150 from the middle on both axes, in the first quarter of the field
 * without an OKE of yours (FUN_0881f49c: a destroyed one still counts by its last
 * place), as new (FUN_0884b7ec), and keeps the way it faced. The game's third quarter
 * is never counted (FUN_0881f49c: x <= 0 and z <= 0 is the first one's test), so the
 * fourth is never used. */
#define ENEMY_RETURN_TIME 30.0f
static void enemies_return_frame(Battle *b, float dt)
{
    int first = -1, standing = 0;
    for (int i = b->count - 1; i >= 0; i--)
        if (b->oke[i].side == 1) {
            if (b->oke[i].wrecked)
                first = i;
            else
                standing++;
        }
    if (first < 0)
        return;
    if (standing == 0)
        b->enemy_wait = 0.0f;
    b->enemy_wait -= dt;
    if (b->enemy_wait >= 1e-05f)
        return;
    bool in[2] = {false, false};
    for (int i = 0; i < b->count; i++)
        if (b->oke[i].side == 0) {
            float gx = b->oke[i].x - FIELD * 0.5f, gz = b->oke[i].y - FIELD * 0.5f;
            if (gx <= 0.0f && gz <= 0.0f)
                in[0] = true;
            else if (gx > 0.0f && gz < 0.0f)
                in[1] = true;
        }
    float gx = in[0] && !in[1] ? 150.0f : -150.0f, gz = in[0] && in[1] ? 150.0f : -150.0f;
    Oke *o = &b->oke[first];
    Oke old = *o;
    memset(o, 0, sizeof *o);
    o->rec = old.rec;
    o->index = old.index;
    o->member = old.member;
    o->spot = old.spot;
    o->manual = old.manual;
    o->target = -1;
    oke_init(o, b, 1, FIELD * 0.5f + gx, FIELD * 0.5f + gz, old.heading);
    b->enemy_wait = ENEMY_RETURN_TIME;
    SDL_Log("[battle] OKE %d comes back at %.0f, %.0f (%.1f s)", first, gx, gz, b->time);
}

float battle_end_fade(const Battle *b)
{
    float f = b && b->over_t > 1.0f ? 1.0f - (b->over_t - 1.0f) : 1.0f;
    return f < 0.0f ? 0.0f : f;
}

bool battle_leader_alive(const Battle *b, int side)
{
    for (int i = 0; i < b->count; i++)
        if (b->oke[i].side == side && b->oke[i].member == 0)
            return !b->oke[i].wrecked; /* FUN_0881f860: +0xb6a8 */
    return false; /* FUN_0881f860: a team without one counts as beaten */
}

/* FUN_0885faf4: the mean of the members' durability, 0-1; one out of play counts 0. */
static float team_durability(const Battle *b, int side)
{
    float sum = 0.0f;
    int n = 0;
    for (int i = 0; i < b->count; i++)
        if (b->oke[i].side == side) {
            if (oke_alive(&b->oke[i]) && b->oke[i].hp_max > 0)
                sum += (float)b->oke[i].hp / (float)b->oke[i].hp_max;
            n++;
        }
    return n ? sum / (float)n : 0.0f;
}

/* The decision (FUN_08874ec0, by the condition: FUN_0889dfa0 / e054 / e07c / e0c4):
 * 0 you win, 1 you lose, 2 a draw. Under 0-3 a team with no OKE left loses. The
 * game's team 0 is the enemy (FUN_08819478), so its 0 and 1 are the other way round.
 * 4-6 test one team only: 4 and 5 (FUN_0889dfcc / dfec) are won with the enemy at 0 %
 * and lost otherwise, also when the time runs out (5 is a draw with both at 0), 6
 * (FUN_0889e034) is won while your team has any durability left. */
int battle_decide(const Battle *b)
{
    int alive0 = battle_team_standing(b, 0), alive1 = battle_team_standing(b, 1); /* FUN_0885fab0 */
    float pa = team_durability(b, 0), pc = team_durability(b, 1);                 /* FUN_0885faf4 */
    if (b->condition == 4)
        return pc <= 0.0f ? 0 : 1;
    if (b->condition == 5)
        return pa <= 0.0f && pc <= 0.0f ? 2 : pc <= 0.0f ? 0 : 1;
    if (b->condition == 6)
        return pa > 0.0f ? 0 : 1;
    if (alive0 == 0 && alive1 > 0)
        return 1;
    if (alive1 == 0 && alive0 > 0)
        return 0;
    int by_percent = pa > pc ? 0 : pa < pc ? 1 : 2;              /* FUN_0889dfa0 */
    int by_count = alive0 > alive1 ? 0 : alive0 < alive1 ? 1 : 2; /* FUN_0889e054 */
    switch (b->condition) {
    case 1: /* Remaining OKEs */
        return by_count;
    case 2: /* OKEs & Durability: FUN_0889e07c */
        return by_count != 2 ? by_count : by_percent;
    case 3: { /* Defeat Leader: FUN_0889e0c4 on the times the leaders fell (-1 standing) */
        float a = b->leader_down[0], c = b->leader_down[1];
        if (a < 0.0f && c < 0.0f)
            return 2;
        if (a < 0.0f)
            return 0;
        if (c < 0.0f)
            return 1;
        return a > c ? 0 : a < c ? 1 : 2;
    }
    default: /* Durability Left % */
        return by_percent;
    }
}

int battle_team_alive(const Battle *b, int side)
{
    int n = 0;
    for (int i = 0; i < b->count; i++)
        n += b->oke[i].side == side && oke_alive(&b->oke[i]);
    return n;
}

int battle_team_percent(const Battle *b, int side)
{
    int sum = 0, n = 0;
    for (int i = 0; i < b->count; i++)
        if (b->oke[i].side == side) {
            sum += oke_alive(&b->oke[i]) ? oke_hp_percent(&b->oke[i]) : 0;
            n++;
        }
    return n ? sum / n : 0;
}


float battle_time_limit(const Battle *b)
{
    return b->time_limit > 0.0f ? b->time_limit : TIME_LIMIT;
}

void battle_sim_start(Battle *b, uint32_t seed)
{
    memset(b->shots, 0, sizeof b->shots);
    memset(b->channel, 0, sizeof b->channel);
    b->camera_mode = -1;
    b->camera_b3 = 0;
    b->camera_from = -1;
    b->time = 0.0f;
    b->tick = 0;
    b->mine_next = b->mine_frames = 0;
    b->rng = seed;
    b->fx_rng = seed ^ 0x5bd1e995u;
    b->result = -1;
    b->visibility = 500.0f; /* FUN_08868e24 */
    if (!(b->visibility_rate > 0.0f))
        b->visibility_rate = 12.0f; /* the table's most common value, when the stage gave none */
    b->leader_down[0] = b->leader_down[1] = -1.0f;
    b->over_t = 0.0f;
    b->enemy_wait = ENEMY_RETURN_TIME;
    if (b->condition < 0 || b->condition > 6)
        b->condition = 0;
    if (b->count <= 0) { /* the 1-on-1 form: oke[0] yours, oke[1] theirs */
        b->count = 2;
        b->oke[0].side = 0;
        b->oke[1].side = 1;
        b->oke[0].member = b->oke[1].member = 0;
        b->oke[0].spot = b->oke[1].spot = -1;
    }
    if (b->count > MAX_OKES)
        b->count = MAX_OKES;
    /* CBattleScene's placement (FUN_08869a28): each member stands on its formation
     * spot, a point of the 3 x 3 grid at 0x08bd7d10 scaled by the map size
     * (CBattleParam +4, FUN_0887e2f0) / 540.
     * The game's team 0 (the enemy) keeps the point and faces +z; team 1 (yours)
     * takes it mirrored (-x, -z) and turned round. A member without a spot takes the
     * free ones in the order at 0x08c3e228 (FUN_08ac8eec): the middle of the second
     * row, then its right and left.
     * The game places your team (its team 1) first, then the enemy, each in member
     * order, and moves a place that is under 16 from a scenery object (CStageObjectMngr
     * +0x6588, the matrix's x and z) or an OKE already placed, first scenery then the
     * OKEs in the order they were made, until none is: 16 further back from the middle
     * while it is less than half the map size - 32 from the middle line, else 16 to
     * the game's +x. The scenery must be added before this (battle.c). */
    float scale = battle_map_size(b) / 540.0f;
    int order[MAX_OKES], n_order = 0;
    for (int side = 0; side < 2; side++)
        for (int m = 0; m < MAX_OKES; m++)
            for (int i = 0; i < b->count; i++)
                if (b->oke[i].side == side && b->oke[i].member == m)
                    order[n_order++] = i;
    for (int i = 0; i < b->count; i++) { /* anything left over (not expected) */
        bool seen = false;
        for (int k = 0; k < n_order; k++)
            seen |= order[k] == i;
        if (!seen)
            order[n_order++] = i;
    }
    float placed[MAX_OKES][2];
    for (int n = 0; n < n_order; n++) {
        int i = order[n];
        Oke *o = &b->oke[i];
        int spot = o->spot;
        if (spot < 0 || spot >= FORMATION_SPOTS)
            spot = word_at(0x0043A228u + 4u * (uint32_t)(o->member % FORMATION_SPOTS), (int[]){4, 3, 5, 1, 0, 2, 7, 6, 8}[o->member % FORMATION_SPOTS]);
        if (spot < 0 || spot >= FORMATION_SPOTS)
            spot = 4;
        static const float k_grid[3] = {60.0f, 0.0f, -60.0f};
        uint32_t at = 0x003D3D10u + (uint32_t)spot * 16;
        float fx = float_at(at, k_grid[spot % 3]) * scale;
        float fy = float_at(at + 4, 0.0f) * scale;
        float fz = float_at(at + 8, -60.0f * (float)(spot / 3 + 1)) * scale;
        /* the game's place: the enemy keeps the point, yours takes it mirrored; the
         * port's field point is the middle plus the game's x and z */
        float back = o->side == 0 ? 1.0f : -1.0f;
        float gx = o->side == 0 ? -fx : fx, gz = o->side == 0 ? -fz : fz;
        float edge = battle_map_size(b) * 0.5f - 32.0f;
        for (bool moved = true; moved;) {
            moved = false;
            for (int k = 0; k < b->n_scenery + n; k++) {
                float ox, oz;
                if (k < b->n_scenery) {
                    ox = b->scenery[k].x - FIELD * 0.5f;
                    oz = b->scenery[k].y - FIELD * 0.5f;
                } else {
                    ox = placed[k - b->n_scenery][0];
                    oz = placed[k - b->n_scenery][1];
                }
                float dx = ox - gx, dz = oz - gz;
                if (sqrtf(dx * dx + fy * fy + dz * dz) < 16.0f) {
                    if (fabsf(gz) < edge)
                        gz += back * 16.0f;
                    else
                        gx += 16.0f;
                    moved = true;
                }
            }
        }
        placed[n][0] = gx;
        placed[n][1] = gz;
        o->index = i;
        o->target = -1;
        if (o->side == 0)
            oke_init(o, b, 0, FIELD * 0.5f + gx, FIELD * 0.5f + gz, 0.0f);
        else
            oke_init(o, b, 1, FIELD * 0.5f + gx, FIELD * 0.5f + gz, 180.0f);
    }
    /* CBattleScene::ControllerSet (FUN_0885f244), local play: every OKE whose program
     * has a manual chip gets the pad, on either team. The game asserts there's at most
     * one ("iCount <= 1"). */
    b->manual_count = 0;
    for (int i = 0; i < b->count; i++) {
        Oke *o = &b->oke[i];
        o->manual = team_trade_manual(&o->rec);
        o->btn_prev = o->btn_cur = 0;
        o->btn_valid = false;
        b->manual_count += o->manual;
        if (g_battle_debug_actions)
            debug_control(o);
    }
    if (b->manual_count > 1)
        SDL_Log("[battle] %d manual OKEs: the game expects at most one", b->manual_count);
}
