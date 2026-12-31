/* Fights shipped preset designs against each other with the battle simulation
 * (src/game/battle_sim.c), headless and faster than real time, and checks that the
 * interpreter stays sane and the battles end.
 *
 *   chexa-battle-test [--disc DIR] [--elf FILE] [--mine PATH] [--theirs PATH] [--all] [-v]
 *
 * --all    your side: the test designs and tutorial answers; opponents: arena 01-10
 * --arena  every arena design against every other
 * --teams  three-OKE arena teams (opponents 51-75 against 76-100), on their spots
 * --manual the OKE Controls lesson's manual Agrios driven by held buttons: it must
 *          stand still without input, walk forward / back on up / down, turn right /
 *          left on right / left and slide on L / R
 * --melee  the same Agrios with a drone in reach: circle must play a swing whose
 *          attack segments hit, destroy the drone and set off its wreck sequence
 * --turn   holding right must turn the Agrios smoothly: the pose blends (no jump
 *          between poses) and the body doesn't jig back and forth
 * --contact the Agrios and a drone 15 units apart mustn't push each other; walking
 *          into the drone must stop at its hit boxes, not 24 units off
 * --circle the lesson battle as mission record 0 lays it out (the Agrios on spot 1,
 *          drones on spots 2 and 0, 180 m): Circle goes through Button Input and
 *          Button Assignment to the Attack chip (Auto); with the drones out of reach
 *          that's the Far lunge (0x22), which turns to the nearest drone; walked up to
 *          a drone it's the low swing (0x24) with its blade segment, and it hits
 * --attacks the lesson program's Attack chip set to Attack Low, High and Far in turn:
 *          each plays its own swing (0x24, 0x23, 0x22), Far lunges forward, not
 *          sideways, and the swings that reach the drone hit it
 * --rules  the Test Program's Damage Settings and Conditions in team battles: Knock
 *          Down off never knocks down, Weapon / Armor Dam. off keep those parts' HP,
 *          Defeat Leader stops the battle once a leader is destroyed
 * --replay three-OKE teams fought with uneven step lengths and a changing pad are
 *          recorded (replay.c) and fought again from the record: every step's
 *          replay_hash and the result must be the same (what Start Replay relies on);
 *          the record goes through a replay file's bytes first (replay_to_file /
 *          replay_from_file, as Save / Load Replay Data do)
 * Exits 77 (CTest "skipped") when the game files aren't there. Without the EBOOT
 * (--elf, default orig/EBOOT.elf) the chip speed and range scale use rough defaults. */
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle.h"
#include "battle_sim.h"
#include "gamedata.h"
#include "fileio.h"
#include "fx_light.h"
#include "gmo.h"
#include "okemodel.h"
#include "heap.h"
#include "missile_smoke.h"
#include "packfile.h"
#include "psp_shim.h"
#include "replay.h"
#include "replay_camera.h"
#include "shadow.h"
#include "terrain.h"

/* The start of a drill (one weapon, move or body tried out): its OKEs may stand and be
 * pushed off the map, so the 1 s limit there is off. Whole battles keep it. */
static void drill_start(Battle *b, uint32_t seed)
{
    battle_sim_start(b, seed);
    b->off_map_limit = 1e9f;
}

#define DT (1.0f / 60.0f)

static Pack g_pack;
static int g_trace; /* chips of side 0 to print */

static int load(const char *path, OkeDataBase *out)
{
    const PackEntry *e = pack_find(&g_pack, path);
    return e && pack_read(&g_pack, e, out, sizeof *out) == (long)sizeof *out;
}

static int fight(const char *mine, const char *theirs, int verbose, int *decided)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    if (!load(mine, &b.oke[0].rec) || !load(theirs, &b.oke[1].rec))
        return 0; /* not shipped in this version: skip */
    battle_sim_start(&b, 1);
    int steps = 0;
    while (b.result < 0 && steps < 60 * 200) {
        static PgChipHistory hist;
        int before = hist.count;
        if (g_trace) {
            /* The same step, with a history attached to side 0 for printing. */
            b.history[0] = &hist;
        }
        battle_sim_step(&b, DT);
        steps++;
        for (int k = before; g_trace > 0 && k < hist.count; k++, g_trace--) {
            const PgChipHistoryEntry *e = &hist.entries[k];
            const PgChipCommand *c = &oke_program_chips(&b.oke[0].rec, e->program)[e->position];
            printf("  %6.2f s  prog %d pos %3d  %-26s %02x %02x %02x %02x %02x %02x -> %d\n", b.time, e->program,
                   e->position, pgchip_type_name(pgchip_type(c)), c->b[2], c->b[3], c->b[4], c->b[5], c->b[6],
                   c->b[7], e->result);
        }
        for (int i = 0; i < 2; i++) {
            const PgChipVm *vm = &b.oke[i].vm;
            if (vm->depth < 0 || vm->depth > PGCHIP_STACK_MAX || vm->current < 0 || vm->current > 2) {
                printf("FAIL %s vs %s: interpreter state broken at %.2f s\n", mine, theirs, b.time);
                return -1;
            }
        }
    }
    if (b.result < 0) {
        printf("FAIL %s vs %s: no result after %d steps\n", mine, theirs, steps);
        return -1;
    }
    static const char *k_res[3] = {"win", "lose", "draw"};
    if (b.oke[0].hp == 0 || b.oke[1].hp == 0)
        (*decided)++;
    if (verbose)
        printf("%-34s vs %-28s %5.1f s  %-4s  HP %3d/%3d  shots %3d/%3d  hits %3d/%3d\n", mine, theirs, b.time,
               k_res[b.result], oke_hp_percent(&b.oke[0]), oke_hp_percent(&b.oke[1]), b.oke[0].shots_fired, b.oke[1].shots_fired,
               b.oke[0].hits, b.oke[1].hits);
    return 1;
}

/* Holds `buttons` for `seconds` on the lesson's manual OKE (Battle.pad_buttons, as
 * battle.c fills it from the pad each frame) and returns how it moved, in its own
 * frame at the start: forward, right (field units) and the turn (degrees, clockwise). */
static void drive(Battle *b, uint32_t buttons, float seconds, float *fwd, float *right, float *turn)
{
    Oke *o = &b->oke[0];
    float x = o->x, y = o->y, r = o->heading * 3.14159265f / 180.0f;
    *turn = 0.0f;
    for (float t = 0; t < seconds + 1.0f && b->result < 0; t += DT) { /* then let go: it stops */
        b->pad_buttons = t < seconds ? buttons : 0;
        float h = o->heading;
        battle_sim_step(b, DT);
        float d = o->heading - h;
        *turn += d > 180.0f ? d - 360.0f : d < -180.0f ? d + 360.0f : d;
    }
    b->pad_buttons = 0;
    float dx = o->x - x, dy = o->y - y;
    *fwd = dx * sinf(r) - dy * cosf(r);
    *right = dx * cosf(r) + dy * sinf(r);
}

static int manual_test(int verbose)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    if (!load("preset/lecture/oke_l00_1.bin", &b.oke[0].rec) || !load("preset/lecture/oke_l03_1.bin", &b.oke[1].rec)) {
        printf("FAIL: the OKE Controls lesson's designs aren't in the pack\n");
        return -1;
    }
    b.oke[1].side = 1;
    b.time_limit = 180.0f;
    battle_sim_start(&b, 1);
    if (!b.oke[0].manual || b.oke[1].manual || b.manual_count != 1) {
        printf("FAIL: manual flags %d %d (count %d), expected the Agrios only\n", b.oke[0].manual, b.oke[1].manual,
               b.manual_count);
        return -1;
    }
    static const struct { const char *name; uint32_t buttons; int axis; float sign; } k_moves[] = {
        {"nothing", 0, -1, 0}, {"up", 0x10, 0, 1}, {"down", 0x40, 0, -1}, {"right", 0x20, 2, 1},
        {"left", 0x80, 2, -1}, {"L", 0x100, 1, -1}, {"R", 0x200, 1, 1},
    };
    int fails = 0;
    for (size_t i = 0; i < sizeof k_moves / sizeof k_moves[0]; i++) {
        float m[3];
        drive(&b, k_moves[i].buttons, 2.0f, &m[0], &m[1], &m[2]);
        bool ok;
        if (k_moves[i].axis < 0)
            ok = fabsf(m[0]) < 0.5f && fabsf(m[1]) < 0.5f && fabsf(m[2]) < 1.0f;
        else /* clearly along its axis, and more than across */
            ok = m[k_moves[i].axis] * k_moves[i].sign > (k_moves[i].axis == 2 ? 30.0f : 5.0f) &&
                 (k_moves[i].axis == 2 || fabsf(m[k_moves[i].axis]) > 2.0f * fabsf(m[1 - k_moves[i].axis]));
        if (verbose || !ok)
            printf("%s %-7s forward %6.1f  right %6.1f  turn %7.1f\n", ok ? "  " : "FAIL", k_moves[i].name, m[0], m[1],
                   m[2]);
        fails += !ok;
    }
    return fails ? -1 : 1;
}

/* The OKE Controls lesson's battle with the drone (oke[1]) put `ahead` units in front
 * of the Agrios, facing it, and the other drone out of the way. */
/* The Attack chip's kind (b2: 0 Low, 1 High, 2 Far, 3 Auto, CSoftString 0x74 + kind)
 * for the lesson OKE's program; -1 leaves the lesson's (3). */
static int g_attack_kind = -1;

static bool lesson_battle(Battle *b, float ahead)
{
    memset(b, 0, sizeof *b);
    if (!load("preset/lecture/oke_l00_1.bin", &b->oke[0].rec) || !load("preset/lecture/oke_l03_1.bin", &b->oke[1].rec)) {
        printf("FAIL: the OKE Controls lesson's designs aren't in the pack\n");
        return false;
    }
    if (g_attack_kind >= 0) {
        uint8_t *sw = (uint8_t *)&b->oke[0].rec + 0xFE0; /* the software block, 8 bytes a chip */
        for (int i = 0; i < 225 + 2 * 49; i++)
            if ((sw[8 * i] & 0x3F) == 0x23)
                sw[8 * i + 2] = (uint8_t)g_attack_kind;
    }
    b->oke[1].side = 1;
    b->time_limit = 180.0f;
    b->map_size = 180.0f;
    drill_start(b, 1);
    Oke *a = &b->oke[0], *d = &b->oke[1];
    float h = a->heading * 3.14159265f / 180.0f;
    d->x = a->x + sinf(h) * ahead;
    d->y = a->y - cosf(h) * ahead;
    d->heading = a->heading + 180.0f;
    return true;
}

static int g_se[256];
static void count_sound(void *user, int se, int oke, float x, float y)
{
    (void)oke, (void)user; (void)x; (void)y;
    if (se >= 0 && se < 256)
        g_se[se]++;
}

static void step(Battle *b, uint32_t buttons, float seconds)
{
    b->pad_buttons = buttons;
    for (float t = 0; t < seconds; t += DT)
        battle_sim_step(b, DT);
    b->pad_buttons = 0;
}

/* Circle (the lesson's Attack, kind 3) with a drone in reach: the swing script plays,
 * its segments get armed, a hit lands for the body's attack (200 / 220), the drone
 * (180 HP) is destroyed and goes through its part bursts to the final blast. */
static int melee_test(int verbose)
{
    static Battle b;
    int fails = 0;
    for (float ahead = 6.0f; ahead <= 14.0f; ahead += 4.0f) {
        if (!lesson_battle(&b, ahead))
            return -1;
        memset(g_se, 0, sizeof g_se);
        b.sound = count_sound;
        Oke *a = &b.oke[0], *d = &b.oke[1];
        int hp0 = d->hp, script = -1, armed = 0;
        float destroyed_at = -1.0f, blast_at = -1.0f;
        b.pad_buttons = 0x2000; /* circle */
        for (float t = 0; t < 4.0f; t += DT) {
            if (t > 0.1f)
                b.pad_buttons = 0;
            battle_sim_step(&b, DT);
            if (a->motion.script >= 0x22 && a->motion.script <= 0x24 && script < 0)
                script = a->motion.script;
            for (int n = 0; n < OKE_ATTACKS; n++)
                armed |= a->seg_on[n] << n;
            if (d->hp <= 0 && destroyed_at < 0)
                destroyed_at = t;
            if (d->wrecked && blast_at < 0)
                blast_at = t;
        }
        bool ok = script == 0x24 && armed && a->melee_hits > 0 && d->hp <= 0 && blast_at > destroyed_at &&
                  g_se[0x44] > 0 && g_se[0x56] > 0 && g_se[0x49] > 0;
        if (verbose || !ok)
            printf("%s drone %4.1f ahead: script 0x%02x, segments armed 0x%x, %d hits, HP %d -> %d, destroyed %.2f s, "
                   "blast %.2f s; sounds swing %d hit %d burst %d wreck %d\n",
                   ok ? "  " : "FAIL", ahead, script, armed, a->melee_hits, hp0, d->hp, destroyed_at, blast_at,
                   g_se[0x44], g_se[0x56], g_se[0x2e], g_se[0x49]);
        fails += !ok;
    }
    /* Out of reach (40 ahead) the same button lunges: script 0x22. */
    if (!lesson_battle(&b, 40.0f))
        return -1;
    int script = -1;
    b.pad_buttons = 0x2000;
    for (float t = 0; t < 0.5f; t += DT) {
        battle_sim_step(&b, DT);
        if (b.oke[0].motion.script >= 0x22 && b.oke[0].motion.script <= 0x24 && script < 0)
            script = b.oke[0].motion.script;
    }
    if (verbose || script != 0x22)
        printf("%s drone 40.0 ahead: script 0x%02x (the lunge, 0x22, expected)\n", script == 0x22 ? "  " : "FAIL", script);
    fails += script != 0x22;
    return fails ? -1 : 1;
}

static void lesson_layout(Battle *b)
{
    memset(b, 0, sizeof *b);
    load("preset/lecture/oke_l00_1.bin", &b->oke[0].rec);
    load("preset/lecture/oke_l03_1.bin", &b->oke[1].rec);
    load("preset/lecture/oke_l03_1.bin", &b->oke[2].rec);
    b->count = 3;
    b->oke[0].spot = 1;
    b->oke[1].side = 1;
    b->oke[1].spot = 2;
    b->oke[2].side = 1;
    b->oke[2].spot = 0;
    b->oke[2].member = 1;
    b->map_size = 180.0f;
    b->time_limit = 180.0f;
    drill_start(b, 1);
}

/* What Circle runs: the script, the segments armed, the hits and how far the body
 * turned towards drone `d` (its bearing at the press and at the end). */
typedef struct CircleRun {
    int script, armed, hits, other_scripts;
    float bearing0, bearing1, hp;
} CircleRun;

static float bearing_to(const Oke *a, const Oke *d)
{
    float b = atan2f(d->x - a->x, -(d->y - a->y)) * 180.0f / 3.14159265f - a->heading;
    while (b > 180.0f) b -= 360.0f;
    while (b < -180.0f) b += 360.0f;
    return b;
}

static CircleRun press_circle(Battle *b, const Oke *d)
{
    Oke *a = &b->oke[0];
    CircleRun r = {-1, 0, 0, 0, bearing_to(a, d), 0, 0};
    int hits0 = a->melee_hits;
    b->pad_buttons = 0x2000;
    for (float t = 0; t < 1.8f; t += DT) {
        if (t > 0.1f)
            b->pad_buttons = 0;
        battle_sim_step(b, DT);
        int sc = a->motion.script;
        if (sc >= 0x22 && sc <= 0x24 && r.script < 0)
            r.script = sc;
        else if (sc > 0 && (sc < 0x22 || sc > 0x24))
            r.other_scripts++;
        for (int n = 0; n < OKE_ATTACKS; n++)
            r.armed |= a->seg_on[n] << n;
    }
    r.hits = a->melee_hits - hits0;
    r.bearing1 = bearing_to(a, d);
    r.hp = (float)d->hp;
    return r;
}

static int circle_test(int verbose)
{
    static Battle b;
    int fails = 0;
    lesson_layout(&b);
    Oke *a = &b.oke[0], *d1 = &b.oke[1], *d2 = &b.oke[2];
    float g1 = hypotf(d1->x - a->x, d1->y - a->y), g2 = hypotf(d2->x - a->x, d2->y - a->y);
    Oke *near = g1 <= g2 ? d1 : d2;
    step(&b, 0, 0.5f);
    CircleRun r = press_circle(&b, near);
    bool ok = r.script == 0x22 && (r.armed & 1) && r.other_scripts == 0 &&
              fabsf(r.bearing1) < fabsf(r.bearing0) - 5.0f;
    if (verbose || !ok)
        printf("%s at the start (drones %.1f and %.1f away, reach 25): script 0x%02x (Far, 0x22, expected), "
               "segments 0x%x, other scripts %d, the nearest drone from %.1f to %.1f degrees off\n",
               ok ? "  " : "FAIL", g1, g2, r.script, r.armed, r.other_scripts, r.bearing0, r.bearing1);
    fails += !ok;
    /* walked up: the drone 10 ahead, off to the side by 15 degrees */
    lesson_layout(&b);
    float h = (a->heading + 15.0f) * 3.14159265f / 180.0f;
    d1->x = a->x + sinf(h) * 10.0f;
    d1->y = a->y - cosf(h) * 10.0f;
    step(&b, 0, 0.5f);
    r = press_circle(&b, d1);
    ok = r.script == 0x24 && (r.armed & 2) && r.hits > 0 && r.hp <= 0 && r.other_scripts == 0;
    if (verbose || !ok)
        printf("%s a drone 10 ahead, 15 degrees right: script 0x%02x (Low, 0x24, expected), segments 0x%x, %d hits, "
               "drone HP %.0f, turned from %.1f to %.1f degrees off\n",
               ok ? "  " : "FAIL", r.script, r.armed, r.hits, r.hp, r.bearing0, r.bearing1);
    fails += !ok;
    return fails ? -1 : 1;
}

/* The four attacks (CBattleOke::Attack FUN_08844a88): Low plays 0x24, High 0x23,
 * Far 0x22 whatever the range; Far's 0x200 push lunges along the facing. */
static int attacks_test(int verbose)
{
    static Battle b;
    int fails = 0;
    static const struct { int kind, script; float ahead; bool must_hit; const char *name; } k[] = {
        {0, 0x24, 10.0f, true, "Attack Low"},
        {1, 0x23, 10.0f, true, "Attack High"},
        {2, 0x22, 18.0f, true, "Attack Far"},
        {3, 0x24, 10.0f, true, "Auto Attack"},
    };
    for (int i = 0; i < 4; i++) {
        g_attack_kind = k[i].kind;
        bool loaded = lesson_battle(&b, k[i].ahead);
        g_attack_kind = -1;
        if (!loaded)
            return -1;
        memset(g_se, 0, sizeof g_se);
        b.sound = count_sound;
        Oke *a = &b.oke[0], *d = &b.oke[1];
        float x0 = a->x, y0 = a->y, h = a->heading * 3.14159265f / 180.0f;
        int script = -1, armed = 0, hp0 = d->hp;
        float fwd = 0.0f, side = 0.0f, low = 1e9f, high = -1e9f;
        b.pad_buttons = 0x2000;
        for (float t = 0; t < 2.5f; t += DT) {
            if (t > 0.1f)
                b.pad_buttons = 0;
            battle_sim_step(&b, DT);
            if (a->motion.script >= 0x22 && a->motion.script <= 0x24 && script < 0)
                script = a->motion.script;
            for (int n = 0; n < OKE_ATTACKS; n++) {
                armed |= a->seg_on[n] << n;
                if (a->seg_on[n] && a->seg_ok[n])
                    for (int e = 0; e < 2; e++) {
                        low = fminf(low, a->seg[n][e][1]);
                        high = fmaxf(high, a->seg[n][e][1]);
                    }
            }
            float dx = a->x - x0, dy = a->y - y0;
            fwd = fmaxf(fwd, dx * sinf(h) - dy * cosf(h));
            side = fmaxf(side, fabsf(dx * cosf(h) + dy * sinf(h)));
        }
        bool ok = script == k[i].script && armed && g_se[0x44] > 0 && (!k[i].must_hit || (a->melee_hits > 0 && d->hp < hp0));
        if (k[i].kind == 2)
            ok = ok && fwd > 3.0f && side < fwd * 0.3f;
        if (verbose || !ok)
            printf("%s %-11s drone %4.1f ahead: script 0x%02x, segments 0x%x, %d hits, HP %d -> %d; moved %.2f forward, "
                   "%.2f sideways; the armed blade from %.1f to %.1f high\n",
                   ok ? "  " : "FAIL", k[i].name, k[i].ahead, script, armed, a->melee_hits, hp0, d->hp, fwd, side, low, high);
        fails += !ok;
    }
    return fails ? -1 : 1;
}

/* ---- The attack lunge (--lunge) ----
 * Each Attack chip on the lesson Agrios (body 31) with nothing in the way: the
 * distance along its facing and across, the highest point, the time airborne and the
 * frames the attack script runs. Expected values come from the game's rules, worked
 * out by hand (docs/battle.md, "The attack lunge"):
 *   Far 0x22: 0x20e pushes 11 x 67.5 up and 0x200 28 x 67.5 forward for 1/30 s
 *     (24.75 and 63 units/s); in the air gravity 117.6 and no brake, only the 0.3/s
 *     drag: top about 2.9 in the game's 1/30 s physics steps (2.88: the push frame,
 *     with no gravity yet, then gravity a frame; v^2 / 2g less the drag is 2.6;
 *     not compared with PPSSPP), airborne about 0.4 s, about 24
 *     forward in the air and 4.5 more braking on the ground; 4 pose frames before the
 *     leap, the script holds while airborne (0x208), 8 frames after landing (its
 *     last pose 0, 6 frames, isn't played: FUN_08858bb4).
 *   Low 0x24 / High 0x23: no push: never airborne; the script lasts its pose frames.
 * The scripts run on the game's 30 Hz frames and a pose of n frames lasts n frames
 * (FUN_08a6cd6c's 1e-5 rule); the last pose 0 isn't played (FUN_08858bb4 hands over
 * to the idle script); the few frames over the poses' sum are the 0x208 hold and the
 * first frame. */
typedef struct Lunge { int script, frames, air_frames; float along, across, top; } Lunge;

static int pose_frames(const OkeScripts *s, int script)
{
    int n = 0;
    for (int k = 0; k < s->count[script]; k++) {
        const OkeScriptCmd *c = &s->cmds[s->first[script] + k];
        /* a last pose 0 isn't played: the idle script takes over (FUN_08858bb4) */
        if (c->cmd < 0x200 && !(k == s->count[script] - 1 && c->cmd == 0))
            n += c->frames;
    }
    return n;
}

static bool lunge(int kind, float ahead, float gravity, Lunge *r)
{
    static Battle b;
    memset(r, 0, sizeof *r);
    r->script = -1;
    g_attack_kind = kind;
    bool loaded = lesson_battle(&b, ahead);
    g_attack_kind = -1;
    if (!loaded)
        return false;
    Oke *a = &b.oke[0];
    if (gravity > 0.0f)
        a->motion.gravity = gravity;
    float x0 = a->x, y0 = a->y, h = a->heading * 3.14159265f / 180.0f;
    b.pad_buttons = 0x2000;
    bool ended = false;
    for (float t = 0; t < 6.0f && !ended; t += DT) {
        if (t > 0.1f)
            b.pad_buttons = 0;
        battle_sim_step(&b, DT);
        int sc = a->motion.script;
        if (sc >= 0x22 && sc <= 0x24) {
            if (r->script < 0)
                r->script = sc;
            r->frames++;
        } else if (r->script >= 0) {
            ended = true;
        }
        if (r->script >= 0) {
            r->top = fmaxf(r->top, a->motion.h);
            r->air_frames += a->motion.airborne;
        }
    }
    step(&b, 0, 0.5f); /* until it stops sliding */
    float dx = a->x - x0, dy = a->y - y0;
    r->along = dx * sinf(h) - dy * cosf(h);
    r->across = dx * cosf(h) + dy * sinf(h);
    return r->script >= 0;
}

/* --muzzle: a gun's shot starts at its weapon mount's muzzle (FUN_08851d30: the
 * WEAPON2 bone moved by the line's offset), not at the body's centre on the ground.
 * Fights the arena presets until 20 shots have gone out and checks where each
 * started: off the centre, above the ground, and at the muzzle's height range. */
static int muzzle_test(int verbose)
{
    static Battle b;
    int checked = 0, bad = 0;
    for (int i = 1; i <= 50 && checked < 20; i++) {
        char a[48], t[48];
        snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
        snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", i % 50 + 1);
        memset(&b, 0, sizeof b);
        if (!load(a, &b.oke[0].rec) || !load(t, &b.oke[1].rec))
            continue;
        drill_start(&b, 1);
        bool seen[MAX_SHOTS] = {0};
        for (int steps = 0; b.result < 0 && steps < 60 * 60 && checked < 20; steps++) {
            battle_sim_step(&b, DT);
            for (int k = 0; k < MAX_SHOTS; k++) {
                const Shot *s = &b.shots[k];
                if (!s->live) {
                    seen[k] = false;
                    continue;
                }
                /* a fired shot has moved one game frame (1/30 s) in its first one; a
                 * split's children start where the split happened (age 0) */
                if (seen[k] || s->mine >= 0 || s->melee || s->from < 0 || s->age <= 0.0f ||
                    s->age > 1.0f / 30.0f + 1e-4f)
                    continue;
                /* the game moves a new bullet a whole game frame in the frame it is fired
                 * (FUN_088125e0 runs after the OKE manager); before 2026-12-20 the port moved
                 * it only 1/60 s and it flew 4.6 units behind PPSSPP's */
                bool full_frame = fabsf(s->age - 1.0f / 30.0f) < 1e-5f;
                if (!full_frame) {
                    printf("FAIL shot from %s first seen at age %.4f s (want 1/30)\n", s->from ? t : a, s->age);
                    bad++;
                }
                seen[k] = true;
                const Oke *o = &b.oke[s->from];
                float sx = s->x - s->vx * s->age, sy = s->y - s->vy * s->age, sz = s->z - s->vz * s->age;
                float off = hypotf(sx - o->x, sy - o->y);
                /* a body in the air (a Jump chip's leap) shoots from that much higher */
                bool ok = off > 0.3f && sz > 0.5f && sz < 40.0f + o->motion.h;
                if (verbose || !ok)
                    printf("%s %-28s shot from %5.2f off the centre, %5.2f up (body at %.1f, %.1f, %.1f in the air)\n",
                           ok ? "  " : "FAIL", s->from ? t : a, off, sz, o->x, o->y, o->motion.h);
                bad += !ok;
                checked++;
            }
        }
    }
    if (checked < 5) {
        printf("FAIL muzzle: only %d shots seen\n", checked);
        return -1;
    }
    printf("muzzle: %d shots checked, %d bad\n", checked, bad);
    return bad ? -1 : 1;
}



/* --ground-shots: bullets fly straight in the world, not along the ground
 * (CBattleBulletManager FUN_088125e0 moves them in 3D), and one that meets the
 * ground ends there with its bullet row's ground effect (+0x10) and sound (+0x18)
 * (FUN_0881086c). The arena presets fight over rolling hills (up to 30 units); each
 * shot's height must change only by its own speed while the ground under it rises
 * and falls, no live bullet may be under the ground unless it started there (the land's
 * triangles stop a bullet only from above, FUN_08b0c69c), and the railgun's ground hit
 * (bullets 18-19: ef_skw01, sound 50) must be in the table. */
static float hills(void *user, float x, float y)
{
    (void)user;
    return 15.0f + 15.0f * sinf(x * 0.05f) * cosf(y * 0.04f);
}

static int g_ground_sounds;
static void ground_sound(void *user, int se, int oke, float x, float y)
{
    (void)oke, (void)user, (void)x, (void)y;
    g_ground_sounds += se == 50;
}

static int ground_shots_test(int verbose)
{
    static Battle b;
    int straight = 0, bent = 0, buried = 0, ground_fx = 0, shots = 0, from_below = 0;
    for (int i = 1; i <= 50; i++) {
        char a[48], t[48];
        snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
        snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", i % 50 + 1);
        memset(&b, 0, sizeof b);
        if (!load(a, &b.oke[0].rec) || !load(t, &b.oke[1].rec))
            continue;
        b.ground = hills;
        b.sound = ground_sound;
        battle_sim_start(&b, 1);
        static Shot last[MAX_SHOTS];
        memset(last, 0, sizeof last);
        bool seen_fx[MAX_FX] = {0}, low[MAX_SHOTS] = {0};
        for (int steps = 0; b.result < 0 && steps < 60 * 40; steps++) {
            battle_sim_step(&b, DT);
            for (int k = 0; k < MAX_SHOTS; k++) {
                const Shot *s = &b.shots[k], *l = &last[k];
                /* the same bullet, flying unsteered (turning and accelerating ones are
                 * checked by --split) */
                if (s->live && l->live && s->mine < 0 && !s->melee && s->serial == l->serial && s->turn == 0.0f && !s->deflected &&
                    s->accel == 0.0f) {
                    /* a ballistic bullet's vz takes its fall first (FUN_088125e0); the
                     * bullets move once a game frame (1/30 s), so on the other 60 Hz
                     * step they stay put */
                    float fd = s->age - l->age;
                    float want = l->z + s->vz * fd, ground = hills(NULL, s->x, s->y);
                    bool ok = fabsf(s->z - want) < 1e-3f && fabsf(s->vz - (l->vz - s->fall * fd)) < 1e-3f &&
                              (fd < 1e-6f || fabsf(fd - 1.0f / 30.0f) < 1e-5f);
                    straight += ok;
                    bent += !ok;
                    /* the map's ground ends at its edge */
                    if (!low[k] && s->z < ground - 1e-3f && s->x >= 0.0f && s->x <= 720.0f && s->y >= 0.0f && s->y <= 720.0f) {
                        buried++;
                        if (verbose)
                            printf("FAIL bullet %d at %.1f under the ground at %.1f\n", s->bullet, s->z, ground);
                    }
                }
                if (s->live && (!l->live || s->serial != l->serial) && s->mine < 0 && !s->melee) {
                    shots++;
                    float x0 = s->x - s->vx * s->age, y0 = s->y - s->vy * s->age;
                    low[k] = s->z - s->vz * s->age < hills(NULL, x0, y0) - 1e-3f;
                    from_below += low[k];
                }
                last[k] = *s;
            }
            for (int k = 0; k < MAX_FX; k++) {
                const BattleFx *f = &b.fx[k];
                if (!f->live || f->age > DT * 1.5f) {
                    seen_fx[k] = f->live;
                    continue;
                }
                if (!seen_fx[k] && (f->effect == 0x10 || f->effect == 0x11 || (f->effect >= 0x26 && f->effect <= 0x28)))
                    ground_fx++;
                seen_fx[k] = true;
            }
        }
    }
    int rail_fx = (int)gamedata_word(0x003C659Cu + 18u * 0x28u + 0x10u, 0);
    int rail_se = (int)gamedata_word(0x003C659Cu + 18u * 0x28u + 0x18u, 0);
    printf("ground-shots: %d shots, %d steps straight, %d bent, %d under the ground, %d ground effects, "
           "%d sound-50 plays; railgun ground effect 0x%X sound %d; %d shots started under it\n",
           shots, straight, bent, buried, ground_fx, g_ground_sounds, rail_fx, rail_se, from_below);
    return shots < 20 || bent || buried || ground_fx < 5 || rail_fx != 0x11 || rail_se != 50 ? -1 : 1;
}

/* --bullet-models: every bullet row (0x08bca59c, 0x28 a row) names models from the
 * bullet model list (0x08c7a498, 61 names) that load from the disc, as battle.c's
 * draw_bullet3d needs; the missile smoke's model 0x3c too. */
static int bullet_models_test(int verbose)
{
    enum { MODELS = 0x3d, ROWS = BATTLE_BULLET_ROWS }; /* every bullet row, the dispensers' children too */
    static int loaded[MODELS]; /* 0 untried, 1 loaded, -1 failed */
    int bad = 0, used = 0;
    static uint8_t heap_mem[8 << 20]; /* the model loader's heap and file index, as oke_view_test */
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx")) {
        printf("FAIL bullet-models: can't read the pack index\n");
        return -1;
    }
    for (int r = 0; r <= ROWS; r++) {
        for (int k = 0; k < 2; k++) {
            int m = r == ROWS ? (k ? -1 : 0x3c) /* the smoke model */
                              : (int)gamedata_word(0x003C659Cu + (uint32_t)r * 0x28u + 4u * (uint32_t)k, 0xFFFFFFFFu);
            if (m == MODELS || m < 0)
                continue; /* none */
            if (m > MODELS) {
                printf("FAIL bullet row %d model %d out of range\n", r, m);
                bad++;
                continue;
            }
            if (!loaded[m]) {
                uint32_t p = gamedata_word(0x00476498u + 4u * (uint32_t)m, 0);
                if (p >= 0x08804000u)
                    p -= 0x08804000u;
                const char *name = p ? gamedata_string(p) : NULL;
                Gmo *g = name ? gmo_load(name) : NULL;
                loaded[m] = g && gmo_part_count(g) > 0 ? 1 : -1;
                if (verbose || loaded[m] < 0)
                    printf("%s model %2d %s\n", loaded[m] > 0 ? "  " : "FAIL", m, name ? name : "(no name)");
                gmo_free(g);
                used++;
                bad += loaded[m] < 0;
            }
        }
    }
    printf("bullet-models: %d models used, %d bad\n", used, bad);
    return bad || used < 5 ? -1 : 1;
}

/* --smoke: the missile smoke ring (missile_smoke.c, CMissileSmokeMgr) without game
 * files: a smoke starts with one point, keeps a point every third update and at most
 * 10, its points age out after 0.5 s (0.2 s when thinner than 0.6), and it ends once
 * its bullet is gone and the tail has caught up. */
static int smoke_test(int verbose)
{
    MissileSmoke m;
    float p[3] = {0, 10, 0}, v[3] = {0, 0, -50};
    int bad = 0;
#define SMOKE_CHECK(cond, what)                                                                                        \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL smoke: %s\n", what);                                                                         \
            bad++;                                                                                                     \
        } else if (verbose)                                                                                            \
            printf("   smoke: %s\n", what);                                                                           \
    } while (0)
    missile_smoke_start(&m, 3, 1.0f, p, v);
    SMOKE_CHECK(m.live && m.count == 1 && m.life == 0.5f && m.shot == 3, "starts with one point, life 0.5 s");
    missile_smoke_add(&m, p, v);
    SMOKE_CHECK(m.count == 2, "the first update keeps a point");
    missile_smoke_add(&m, p, v);
    missile_smoke_add(&m, p, v);
    SMOKE_CHECK(m.count == 2, "two more updates only move the newest point");
    missile_smoke_add(&m, p, v);
    SMOKE_CHECK(m.count == 3, "the third keeps another");
    for (int k = 0; k < 60; k++) {
        p[2] -= 1.0f;
        missile_smoke_add(&m, p, v);
    }
    SMOKE_CHECK(m.count == SMOKE_POINTS, "never more than 10 points");
    int newest = (m.start + m.count - 1) % SMOKE_POINTS;
    SMOKE_CHECK(m.pos[newest][2] == p[2], "the newest point is at the bullet");
    missile_smoke_age(&m, 0.1f);
    float v0 = m.vel[m.start][2];
    SMOKE_CHECK(fabsf(v0 - -50.0f * 0.9f) < 1e-3f && m.vel[newest][2] == -50.0f, "old points slow to 0.9, the newest does not");
    m.attached = false; /* the bullet hit */
    for (int k = 0; k < 6 && m.live; k++)
        missile_smoke_age(&m, 0.1f);
    SMOKE_CHECK(!m.live, "ends after the life once the bullet is gone");
    missile_smoke_start(&m, 0, 0.5f, p, v);
    SMOKE_CHECK(m.life == 0.2f, "a thin smoke lives 0.2 s");
#undef SMOKE_CHECK
    printf("smoke: %d bad\n", bad);
    return bad ? 1 : 0;
}

/* --effects: the effect library (battle.c draw_fx3d, battle_sim.c add_fx_dir).
 * Every model effect named in the list at 0x08c7b204 loads and has a motion short
 * enough for the 4 s an effect is kept; ef_dm03's scale curve gives its keys (0, 6,
 * 0 at frames 0, 1, 2) and the halfway value; and the arena presets' fights play
 * muzzle flashes (0-6) and hit effects. */
static int effects_test(int verbose)
{
    static uint8_t heap_mem[8 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx")) {
        printf("FAIL effects: can't read the pack index\n");
        return -1;
    }
    int bad = 0;
    for (int id = 0; id < 0x31; id++) {
        uint32_t p = gamedata_word(0x00477204u + 8u * (uint32_t)id, 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u;
        const char *name = p ? gamedata_string(p) : NULL;
        Gmo *g = name ? gmo_load(name) : NULL;
        float len = gmo_motion_length(g);
        bool loops = gmo_motion_loops(g);
        bool ok = g && gmo_has_motion(g) && len > 0.0f && (loops || len <= 4.0f);
        if (verbose || !ok)
            printf("%s effect 0x%02X %-22s motion %.3f s%s\n", ok ? "  " : "FAIL", id, name ? name : "(no name)", len,
                   loops ? " repeats" : "");
        bad += !ok;
        gmo_free(g);
    }
    Gmo *g = gmo_load("effect/ef_dm03.gmo");
    static const float when[4][2] = {{0.0f, 0.0f}, {1.0f, 6.0f}, {1.5f, 3.0f}, {2.0f, 0.0f}}; /* frame, scale */
    for (int k = 0; k < 4; k++) {
        float t[3], r[4], sc[3];
        gmo_set_motion_time(g, when[k][0] / 30.0f);
        bool ok = gmo_bone_trs(g, 0, t, r, sc) && fabsf(sc[0] - when[k][1]) < 1e-3f && fabsf(sc[2] - when[k][1]) < 1e-3f;
        if (verbose || !ok)
            printf("%s ef_dm03 frame %.1f scale %.3f (want %.1f)\n", ok ? "  " : "FAIL", when[k][0], ok ? sc[0] : -1.0f,
                   when[k][1]);
        bad += !ok;
    }
    gmo_free(g);
    static Battle b;
    int muzzle = 0, hits = 0, odd = 0;
    for (int i = 1; i <= 50 && (muzzle < 10 || hits < 10); i++) {
        char a[48], t[48];
        snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
        snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", i % 50 + 1);
        memset(&b, 0, sizeof b);
        if (!load(a, &b.oke[0].rec) || !load(t, &b.oke[1].rec))
            continue;
        drill_start(&b, 1);
        bool seen[MAX_FX] = {0};
        for (int steps = 0; b.result < 0 && steps < 60 * 60; steps++) {
            battle_sim_step(&b, DT);
            for (int k = 0; k < MAX_FX; k++) {
                const BattleFx *f = &b.fx[k];
                if (!f->live || f->age > DT * 1.5f) {
                    seen[k] = f->live;
                    continue;
                }
                if (seen[k])
                    continue;
                seen[k] = true;
                if (f->effect < 0 || f->effect >= 0x31 + 8)
                    odd++;
                else if (f->effect <= 6)
                    muzzle++;
                else if (f->effect != FX_PART_BURST && f->effect != FX_BLAST && f->effect != 0x22)
                    hits++;
            }
        }
    }
    printf("effects: %d models bad, %d muzzle flashes, %d hits, %d odd numbers\n", bad, muzzle, hits, odd);
    return bad || odd || muzzle < 10 || hits < 10 ? -1 : 1;
}

/* --muzzle-light: a gun's muzzle flash also plays a fading white light on the
 * shooter's own model (FUN_0884cc40 -> CEffectLightUser::Play FUN_08b1837c on
 * CBattleOke +0xf0). 1. the light list (fx_light.c): 8 at most, the oldest drawn
 * first, two drawn, faded by the time left over the life each update and taken off
 * once out of time; 2. in arena battles every muzzle flash (effects 0-6) is marked
 * for its shooter and nothing else is; 3. the flash models' lengths (the lights'
 * lives, FUN_08b10420). */
static int muzzle_light_test(int verbose)
{
    int bad = 0;
    FxLightUser u;
    fx_light_clear(&u);
    const float d[3] = {0.0f, 0.0f, 1.0f};
    int played = 0;
    for (int i = 0; i < 9; i++)
        played += fx_light_play(&u, 1.0f + (float)i, 1, 0, 6, d, 0xFF000000u, 0xFFFFFFFFu, 0xFFFFFFFFu);
    bool ok = played == 8 && u.count == 8 && !fx_light_play(&u, 0.0f, 1, 0, 6, d, 0, 0, 0) &&
              fx_light_drawn(&u, 0) == &u.light[0] && fx_light_drawn(&u, 1) == &u.light[1] && !fx_light_drawn(&u, 2) &&
              u.light[0].life == 1.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s light list: %d of 9 played, %d kept, drawn: the two oldest\n", ok ? "  " : "FAIL", played, u.count);
    /* one light of 1 s at 1/4 s steps: drawn at 1, 3/4, 1/2, 1/4, then gone */
    fx_light_clear(&u);
    fx_light_play(&u, 1.0f, 1, 0, 6, d, 0xFF000000u, 0xFFFFFFFFu, 0xFFFFFFFFu);
    static const uint32_t want[4] = {0xFFFFFFFFu, 0xFFBFBFBFu, 0xFF7F7F7Fu, 0xFF3F3F3Fu};
    for (int f = 0; f < 5; f++) {
        fx_light_update(&u, 0.25f);
        const FxLight *l = fx_light_drawn(&u, 0);
        ok = f < 4 ? l && l->color[0] == 0xFF000000u && l->color[1] == want[f] && l->color[2] == want[f] : !l;
        bad += !ok;
        if (verbose || !ok)
            printf("%s update %d: %s %08X %08X %08X\n", ok ? "  " : "FAIL", f + 1, l ? "drawn" : "gone",
                   l ? l->color[0] : 0, l ? l->color[1] : 0, l ? l->color[2] : 0);
    }
    /* 2. the flashes in battle */
    static Battle b;
    int marked = 0, wrong = 0;
    for (int i = 1; i <= 50 && marked < 20; i++) {
        char a[48], t[48];
        snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
        snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", i % 50 + 1);
        memset(&b, 0, sizeof b);
        if (!load(a, &b.oke[0].rec) || !load(t, &b.oke[1].rec))
            continue;
        drill_start(&b, 1);
        for (int steps = 0; b.result < 0 && steps < 60 * 60; steps++) {
            int fired[2] = {b.oke[0].shots_fired, b.oke[1].shots_fired}, from = b.fx_next;
            battle_sim_step(&b, DT);
            for (int k = from; k < b.fx_next; k++) {
                const BattleFx *f = &b.fx[k % MAX_FX];
                int o = f->light_oke - 1;
                if (o < 0)
                    continue;
                marked++;
                if (o > 1 || f->effect < 0 || f->effect > 6 || b.oke[o].shots_fired == fired[o])
                    wrong++;
            }
        }
    }
    ok = marked >= 20 && wrong == 0;
    bad += !ok;
    if (verbose || !ok)
        printf("%s battles: %d flashes light their shooter, %d wrong\n", ok ? "  " : "FAIL", marked, wrong);
    /* 3. the flash models' lengths */
    static uint8_t heap_mem[8 << 20];
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx")) {
        printf("FAIL muzzle light: can't read the pack index\n");
        return -1;
    }
    for (int id = 0; id <= 6; id++) {
        uint32_t p = gamedata_word(0x00477204u + 8u * (uint32_t)id, 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u;
        const char *name = p ? gamedata_string(p) : NULL;
        Gmo *g = name ? gmo_load(name) : NULL;
        float len = g ? gmo_motion_length(g) : 0.0f;
        ok = len > 0.0f;
        bad += !ok;
        if (verbose || !ok)
            printf("%s flash 0x%02X %-14s: light %.3f s\n", ok ? "  " : "FAIL", id, name ? name : "?", len);
        gmo_free(g);
    }
    printf("muzzle light: %d failures\n", bad);
    return bad ? -1 : 1;
}

/* --lock-box: the box the lock-on reticle frames (CBattleOke +0xb164, FUN_0883f7e0:
 * the box round all hit boxes on their bones). For the arena presets after a second
 * of battle, each OKE's box must hold its own position, stand on the ground and be a
 * sensible size. Flying bodies (33 on) stand partly under the ground in the port (a
 * known flyer height gap, not checked here), so only 2 units of height are asked. */
static int lock_box_test(int verbose)
{
    static Battle b;
    int checked = 0, bad = 0;
    for (int i = 1; i <= 50; i++) {
        char a[48];
        snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
        memset(&b, 0, sizeof b);
        if (!load(a, &b.oke[0].rec) || !load(a, &b.oke[1].rec))
            continue;
        drill_start(&b, 1);
        for (int steps = 0; steps < 60; steps++)
            battle_sim_step(&b, DT);
        const Oke *o = &b.oke[0];
        float lo[3], hi[3];
        oke_bounds(o, lo, hi);
        /* flyers (movement type 4) hold 20 or more over the ground, hovers 1.5:
         * the box's bottom is measured from that height */
        float up = o->motion.h;
        bool ok = o->motion.skel_ok && lo[0] <= o->x && o->x <= hi[0] && lo[2] <= o->y && o->y <= hi[2] &&
                  lo[1] > up - 5.0f && lo[1] < up + 10.0f && hi[1] - lo[1] > 2.0f && hi[1] - lo[1] < 80.0f &&
                  hi[0] - lo[0] < 100.0f && hi[2] - lo[2] < 100.0f;
        if (verbose || !ok)
            printf("%s %-28s box x %6.1f..%6.1f  h %5.1f..%5.1f  y %6.1f..%6.1f (at %.1f, %.1f)\n", ok ? "  " : "FAIL",
                   a, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], o->x, o->y);
        bad += !ok;
        checked++;
    }
    if (checked < 5) {
        printf("FAIL lock-box: only %d presets loaded\n", checked);
        return -1;
    }
    printf("lock-box: %d bodies checked, %d bad\n", checked, bad);
    return bad ? -1 : 1;
}

/* FUN_0884df08 keeps the body's height in the world (+0x74) and tests it against
 * the ground under where the step ends (FUN_08840018), so a leap that takes off
 * above the ground it lands on falls further. PPSSPP (Windows, 2026-12-21, Ferdiad
 * Attack Far): the first press took off 0.117 higher than the ground it came down
 * on (0.267) and landed one game frame later (+16 not +15) and 1.955 further on;
 * the port kept the height over the ground under it, so its leap was the same on
 * any ground. Here the start is a 0.4 high step of radius r round the start point
 * and 0.267 elsewhere. */
static float g_ledge_x, g_ledge_y, g_ledge_r;
static float ledge_ground(void *user, float x, float y)
{
    (void)user;
    return hypotf(x - g_ledge_x, y - g_ledge_y) < g_ledge_r ? 0.4f : 0.267f;
}

static bool ledge_leap(float r, int *land, float *along)
{
    static Battle b;
    g_attack_kind = 2;
    bool loaded = lesson_battle(&b, 200.0f);
    g_attack_kind = -1;
    if (!loaded)
        return false;
    Oke *a = &b.oke[0];
    g_ledge_x = a->x;
    g_ledge_y = a->y;
    g_ledge_r = r;
    b.ground = ledge_ground;
    step(&b, 0, 0.5f);
    float x0 = a->x, y0 = a->y, h = a->heading * 3.14159265f / 180.0f;
    int start = -1;
    bool flew = false;
    *land = -1;
    b.pad_buttons = 0x2000;
    for (int f = 0; f * DT < 3.0f; f++) {
        if (f * DT > 0.1f)
            b.pad_buttons = 0;
        battle_sim_step(&b, DT);
        if (start < 0 && a->motion.script == 0x22)
            start = f;
        flew |= a->motion.airborne;
        if (flew && !a->motion.airborne && *land < 0)
            *land = f - start;
    }
    *along = (a->x - x0) * sinf(h) - (a->y - y0) * cosf(h);
    return start >= 0 && *land > 0;
}

static int ledge_leap_test(int verbose)
{
    int flat_land, step_land, under_land;
    float flat_along, step_along, under_along;
    /* r 0: flat 0.267; r 10: the drop is under the leap (it takes off about 3.6 on);
     * r 1: the drop is passed on the ground before it takes off */
    if (!ledge_leap(0.0f, &flat_land, &flat_along) || !ledge_leap(10.0f, &step_land, &step_along) ||
        !ledge_leap(1.0f, &under_land, &under_along)) {
        printf("FAIL ledge leap: no leap\n");
        return -1;
    }
    float frame = 30.0f * DT; /* game frames per test step */
    float later = (float)(step_land - flat_land) * frame;
    bool ok = fabsf(later - 1.0f) < 0.01f && step_along - flat_along > 1.5f && step_along - flat_along < 2.2f &&
              under_land == flat_land && fabsf(under_along - flat_along) < 0.01f;
    if (verbose || !ok)
        printf("%s ledge leap: flat lands after %.0f game frames, moved %.3f; off a 0.133 step %+.0f frames, %+.3f "
               "further; step passed on the ground %+.0f frames, %+.3f\n",
               ok ? "  " : "FAIL", flat_land * frame, flat_along, later, step_along - flat_along,
               (float)(under_land - flat_land) * frame, under_along - flat_along);
    return ok ? 1 : -1;
}

static int lunge_test(int verbose)
{
    if (ledge_leap_test(verbose) < 0)
        return -1;
    const OkeScripts *s = oke_scripts_get(31);
    if (!s)
        return -1;
    int fails = 0;
    static const struct { int kind; float ahead, gravity; int script; const char *name; } k[] = {
        {0, 200.0f, 0, 0x24, "Attack Low"},  {1, 200.0f, 0, 0x23, "Attack High"}, {2, 200.0f, 0, 0x22, "Attack Far"},
        {3, 200.0f, 0, 0x22, "Auto (far)"}, {3, 10.0f, 0, 0x24, "Auto (near)"},
        {2, 400.0f, 19.6f, 0x22, "Far, g 19.6"}, /* map 7's gravity (CStageSetup kind 1) */
    };
    for (int i = 0; i < 6; i++) {
        Lunge r;
        bool ran = lunge(k[i].kind, k[i].ahead, k[i].gravity, &r);
        bool ok = ran && r.script == k[i].script;
        float air = r.air_frames * DT;
        int f30 = (int)(r.frames * DT * 30.0f + 0.5f); /* the game's 30 Hz frames */
        if (r.script == 0x22 && k[i].gravity > 0.0f) {
            /* v^2 / 2g = 15.6 less the drag; about 2 v / g = 2.5 s up and down */
            ok = ok && r.top > 12.0f && r.top < 16.0f && air > 2.0f && air < 2.6f;
        } else if (r.script == 0x22) {
            ok = ok && r.top > 2.1f && r.top < 3.0f && air > 0.33f && air < 0.47f && r.along > 25.0f && r.along < 34.0f &&
                 fabsf(r.across) < 1.0f && f30 >= 21 && f30 <= 30;
        } else if (ran) {
            int want = pose_frames(s, r.script);
            /* never airborne; the body stands as high as its deepest planted foot
             * (+0xb104, up to 0.9 here; not compared with PPSSPP) */
            ok = ok && r.top < 1.5f && r.air_frames == 0 && f30 >= want && f30 <= want + 5;
            /* FUN_0884f434 counts a planted foot by its height before the step's pose
             * change (under the ground + 0.3), not against the lowest foot: Attack
             * High's swinging foot dips under the planted one, so the port dropped
             * the planted foot and came up about 10% short (PPSSPP, Windows
             * 2026-12-20: High 21.02, port 19.11; Low 10.57 / 10.39). Here High went
             * 18.57 -> 20.86, Low 10.03 -> 10.19. */
            if (r.script == 0x23)
                ok = ok && r.along > 20.0f && r.along < 22.0f;
        }
        if (verbose || !ok)
            printf("%s %-11s target %5.1f ahead: script 0x%02X, %d frames at 30 Hz (%.2f s), airborne %.2f s, top %.2f, moved %.2f "
                   "along, %.2f across\n",
                   ok ? "  " : "FAIL", k[i].name, k[i].ahead, r.script, f30, r.frames * DT, air, r.top, r.along,
                   r.across);
        fails += !ok;
    }
    return fails ? -1 : 1;
}

/* ---- Walking and turning together (the play-test report: Up + Right did only one) ----
 * The lesson OKE's program runs Rotate, then Move, every pass (both no-wait). In the
 * game a Rotate while a walk plays doesn't replace it: it queues the turn (+0xb59c,
 * FUN_088445b0 with FUN_0884cee8 category 0x15), a Move while a turn plays keeps the
 * turn queued (FUN_08844450, category 0x18), and each of the walk's pose commands
 * turns the body with the body table's +0x3C (FUN_08848844). */
/* moved: the distance walked along the body's own facing, frame by frame (walking
 * while turning goes round a circle, so the end point alone says little); away: how
 * far the end point is from the start. */
typedef struct Held { float moved, away, turned; int queue_frames; } Held;

static Held hold(uint32_t buttons, float seconds)
{
    static Battle b;
    Held r = {0, 0, 0, 0};
    if (!lesson_battle(&b, 200.0f))
        return r;
    Oke *a = &b.oke[0];
    step(&b, 0, 0.3f);
    float x0 = a->x, y0 = a->y;
    float prev = a->heading;
    b.pad_buttons = buttons;
    for (float t = 0; t < seconds; t += DT) {
        float px = a->x, py = a->y, h = a->heading * 3.14159265f / 180.0f;
        battle_sim_step(&b, DT);
        r.moved += (a->x - px) * sinf(h) - (a->y - py) * cosf(h);
        float d = a->heading - prev;
        while (d > 180.0f) d -= 360.0f;
        while (d < -180.0f) d += 360.0f;
        r.turned += d;
        prev = a->heading;
        r.queue_frames += a->motion.turn_queue >= 0;
    }
    b.pad_buttons = 0;
    r.away = hypotf(a->x - x0, a->y - y0);
    return r;
}

static int move_turn_test(int verbose)
{
    int fails = 0;
    Held up = hold(0x10, 2.0f), right = hold(0x20, 2.0f), down = hold(0x40, 2.0f), left = hold(0x80, 2.0f);
    Held ur = hold(0x10 | 0x20, 2.0f), ul = hold(0x10 | 0x80, 2.0f), dr = hold(0x40 | 0x20, 2.0f),
         dl = hold(0x40 | 0x80, 2.0f);
    struct { const char *name; Held r, walk, turn; int fsign, tsign; } k[] = {
        {"Up + Right", ur, up, right, 1, 1},
        {"Up + Left", ul, up, left, 1, -1},
        {"Down + Right", dr, down, right, -1, 1},
        {"Down + Left", dl, down, left, -1, -1},
    };
    if (verbose)
        printf("   alone: Up moves %.1f (turns %.1f), Down %.1f, Right turns %.1f (moves %.1f), Left %.1f\n", up.moved,
               up.turned, down.moved, right.turned, right.moved, left.turned);
    bool base = up.moved > 5.0f && down.moved < -2.0f && right.turned > 20.0f && left.turned < -20.0f;
    if (!base)
        printf("FAIL  one button alone: Up %.1f, Down %.1f, Right %.1f, Left %.1f degrees\n", up.moved, down.moved,
               right.turned, left.turned);
    fails += !base;
    for (int i = 0; i < 4; i++) {
        Held r = k[i].r;
        bool ok = r.moved * (float)k[i].fsign > 0.5f * fabsf(k[i].walk.moved) &&
                  r.turned * (float)k[i].tsign > 10.0f && r.queue_frames > 0;
        if (verbose || !ok)
            printf("%s %-12s 2 s: walked %.1f along its facing (alone %.1f), ended %.1f from the start, turned "
                   "%.1f degrees (alone %.1f), the turn queued on %d frames\n",
                   ok ? "  " : "FAIL", k[i].name, r.moved, k[i].walk.moved, r.away, r.turned, k[i].turn.turned,
                   r.queue_frames);
        fails += !ok;
    }
    return fails ? -1 : 1;
}

/* ---- One Attack chip on a program-driven OKE (the play-test's Software Setup card) ----
 * Card 2 of a new story (preset/lecture/oke_l00_2.bin: an Agrios with a blank
 * program) with one chip at the start cell: Attack, kind b2, exit down into a Return.
 * No pad chip, so the battle doesn't give it the pad (ControllerSet / FUN_089ee26c):
 * held buttons must change nothing. */
static bool one_chip_battle(Battle *b, int kind, float ahead)
{
    memset(b, 0, sizeof *b);
    if (!load("preset/lecture/oke_l00_2.bin", &b->oke[0].rec) || !load("preset/lecture/oke_l03_1.bin", &b->oke[1].rec)) {
        printf("FAIL: the story's card 2 or the lesson drone isn't in the pack\n");
        return false;
    }
    PgChipCommand *c = b->oke[0].rec.software.main; /* program 0, width 6 (compact), start 0 */
    memset(&c[0], 0, sizeof c[0]);
    c[0].b[0] = 0xC0 | 0x23; /* live Attack */
    c[0].b[1] = 0x44;        /* exits down (4) */
    c[0].b[2] = (uint8_t)kind;
    c[0].b[3] = 0;           /* wait for it to finish */
    memset(&c[6], 0, sizeof c[6]);
    c[6].b[0] = 0x80 | PGCHIP_RETURN;
    c[6].b[1] = 0x40;
    b->oke[0].rec.software.start[0] = 0;
    b->oke[1].side = 1;
    b->time_limit = 180.0f;
    b->map_size = 180.0f;
    drill_start(b, 1);
    Oke *a = &b->oke[0], *d = &b->oke[1];
    float h = a->heading * 3.14159265f / 180.0f;
    d->x = a->x + sinf(h) * ahead;
    d->y = a->y - cosf(h) * ahead;
    d->heading = a->heading + 180.0f;
    return true;
}

/* What a script asks for: the segments 0x20a arms, the push channels 0x200-0x203 it
 * starts, its pose time (no loops in the attacks). */
typedef struct ScriptWants { int segs, pushes; float seconds; int fwd; bool loops; } ScriptWants;

static ScriptWants script_wants(const OkeScripts *s, int script)
{
    ScriptWants w = {0, 0, 0.0f, 0, false};
    const OkeScriptCmd *c = s->cmds + s->first[script];
    for (int i = 0; i < s->count[script]; i++) {
        if (c[i].cmd == 0x20a && c[i].value >= 1 && c[i].value <= OKE_ATTACKS && c[i].frames)
            w.segs |= 1 << (c[i].value - 1);
        else if (c[i].cmd >= 0x200 && c[i].cmd <= 0x203 && c[i].frames) {
            w.pushes |= 1 << (c[i].cmd - 0x200);
            w.fwd += (c[i].cmd == 0x200 ? 1 : c[i].cmd == 0x201 ? -1 : 0) * c[i].value * c[i].frames;
        } else if (c[i].cmd == 0x209)
            w.loops = true;
        else if (c[i].cmd < 0x200 && !(i == s->count[script] - 1 && c[i].cmd == 0))
            /* a last pose 0 isn't played: the idle script takes over (FUN_08858bb4) */
            w.seconds += c[i].frames / 30.0f;
    }
    return w;
}

typedef struct ChipRun {
    int script, segs, pushes, hits, other;
    float played, moved, side, x, y, heading;
    bool manual;
} ChipRun;

static ChipRun run_chip(int kind, float ahead, uint32_t pad)
{
    static Battle b;
    ChipRun r = {-1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, false};
    if (!one_chip_battle(&b, kind, ahead))
        return r;
    Oke *a = &b.oke[0];
    r.manual = a->manual;
    float x0 = a->x, y0 = a->y, h = a->heading * 3.14159265f / 180.0f;
    bool playing = false, done = false;
    b.pad_buttons = pad;
    for (float t = 0; t < 3.0f; t += DT) {
        battle_sim_step(&b, DT);
        int sc = a->motion.script;
        if (r.script < 0 && sc >= 0x22 && sc <= 0x24) {
            r.script = sc;
            playing = true;
        }
        if (playing && !done) {
            if (sc == r.script && oke_motion_busy(&a->motion)) {
                r.played += DT;
                for (int n = 0; n < OKE_ATTACKS; n++)
                    r.segs |= (a->motion.attack_t[n] > 0.0f) << n;
                for (int ch = 0; ch < 4; ch++)
                    r.pushes |= (a->motion.push[ch][0] != 0.0f || a->motion.push[ch][1] != 0.0f) << ch;
            } else {
                done = true;
                float dx = a->x - x0, dy = a->y - y0;
                r.moved = dx * sinf(h) - dy * cosf(h);
                r.side = dx * cosf(h) + dy * sinf(h);
            }
        }
        if (sc > 0 && (sc < 0x22 || sc > 0x24))
            r.other++;
    }
    r.hits = a->melee_hits;
    r.x = a->x;
    r.y = a->y;
    r.heading = a->heading;
    return r;
}

static int chip_attacks_test(int verbose)
{
    static const struct { int kind; float ahead; int script; const char *name; } k[] = {
        {0, 10.0f, 0x24, "Attack Low"},
        {1, 10.0f, 0x23, "Attack High"},
        {2, 18.0f, 0x22, "Attack Far"},
        {3, 10.0f, 0x24, "Auto (near)"},
        {3, 40.0f, 0x22, "Auto (far)"},
    };
    const OkeScripts *s = NULL;
    {
        static Battle b;
        if (!one_chip_battle(&b, 0, 10.0f))
            return -1;
        s = b.oke[0].motion.s;
    }
    if (!s) {
        printf("FAIL: no motion scripts for the Agrios\n");
        return -1;
    }
    int fails = 0;
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        ChipRun r = run_chip(k[i].kind, k[i].ahead, 0);
        ChipRun p = run_chip(k[i].kind, k[i].ahead, 0x10 | 0x20 | 0x2000); /* Up + Right + Circle held */
        ScriptWants w = script_wants(s, k[i].script);
        bool ok = r.script == k[i].script && !r.manual && r.segs == w.segs && r.pushes == w.pushes &&
                  (w.loops || r.played >= w.seconds - 0.1f) && r.other == 0 &&
                  (w.fwd <= 0 || r.moved > 0.5f) && (w.fwd >= 0 || r.moved < -0.5f) &&
                  p.x == r.x && p.y == r.y && p.heading == r.heading;
        if (verbose || !ok)
            printf("%s %-11s drone %4.1f ahead: script 0x%02x (0x%02x expected), manual %d; segments armed 0x%x "
                   "(script arms 0x%x), push channels 0x%x (script 0x%x, forward %+d), played %.2f s (poses %.2f s), "
                   "moved %.2f forward %.2f sideways, %d hits; with the pad held: %s\n",
                   ok ? "  " : "FAIL", k[i].name, k[i].ahead, r.script, k[i].script, r.manual, r.segs, w.segs, r.pushes,
                   w.pushes, w.fwd, r.played, w.seconds, r.moved, r.side, r.hits,
                   p.x == r.x && p.y == r.y && p.heading == r.heading ? "the same run" : "DIFFERENT");
        fails += !ok;
    }
    /* The other case: the lesson OKE has pad chips, so it gets the pad and Up walks it. */
    {
        static Battle b;
        if (!lesson_battle(&b, 200.0f))
            return -1;
        Oke *a = &b.oke[0];
        float y0 = a->y, x0 = a->x;
        step(&b, 0x10, 1.5f);
        float moved = hypotf(a->x - x0, a->y - y0);
        bool ok = a->manual && moved > 5.0f;
        if (verbose || !ok)
            printf("%s the lesson OKE (pad chips): manual %d, Up held 1.5 s moved it %.1f\n", ok ? "  " : "FAIL",
                   a->manual, moved);
        fails += !ok;
    }
    return fails ? -1 : 1;
}

/* Holding right turns the Agrios with script 5. The drawn skeleton must change
 * smoothly from frame to frame (the pose blend), where snapping from pose to pose
 * moves bones by much more, and the body mustn't jig back and forth. */
static int turn_test(int verbose)
{
    static Battle b;
    if (!lesson_battle(&b, 200.0f))
        return -1;
    Oke *a = &b.oke[0];
    const OkeScripts *s = a->motion.s;
    if (!s) {
        printf("FAIL: no motion scripts for the Agrios\n");
        return -1;
    }
    float prev[OKE_BONES][3], jump = 0.0f, path = 0.0f, pdx = 0.0f, pdy = 0.0f, turned = 0.0f;
    int reversals = 0, steps = 0;
    for (int k = 0; k < s->n_bones; k++)
        oke_skel_bone(s, &a->motion.cur, k, prev[k]);
    b.pad_buttons = 0x20;
    for (float t = 0; t < 2.0f; t += DT) {
        float x = a->x, y = a->y, h = a->heading;
        battle_sim_step(&b, DT);
        float d = a->heading - h;
        turned += d > 180.0f ? d - 360.0f : d < -180.0f ? d + 360.0f : d;
        for (int k = 0; k < s->n_bones; k++) {
            float p[3];
            oke_skel_bone(s, &a->motion.cur, k, p);
            float j = sqrtf((p[0] - prev[k][0]) * (p[0] - prev[k][0]) + (p[1] - prev[k][1]) * (p[1] - prev[k][1]) +
                            (p[2] - prev[k][2]) * (p[2] - prev[k][2]));
            jump = fmaxf(jump, j);
            memcpy(prev[k], p, sizeof p);
        }
        float dx = a->x - x, dy = a->y - y;
        path += hypotf(dx, dy);
        if (steps++ > 0 && dx * pdx + dy * pdy < 0.0f && hypotf(dx, dy) > 1e-4f)
            reversals++;
        pdx = dx;
        pdy = dy;
    }
    b.pad_buttons = 0;
    /* What snapping between the turn script's poses would move a bone by. */
    float snap = 0.0f;
    int last = 0;
    for (int i = 0; i < s->count[5]; i++) {
        int c = s->cmds[s->first[5] + i].cmd;
        if (c >= 0x200)
            continue;
        OkeSkel ka, kb;
        oke_skel_pose(s, last, &ka);
        oke_skel_pose(s, c, &kb);
        for (int k = 0; k < s->n_bones; k++) {
            float p[3], q[3];
            oke_skel_bone(s, &ka, k, p);
            oke_skel_bone(s, &kb, k, q);
            snap = fmaxf(snap, sqrtf((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2])));
        }
        last = c;
    }
    /* At most one small back-step per pose change (12 five-frame poses in 2 s), where
     * the planted foot changes over; more would be a jig. */
    bool ok = turned > 180.0f && jump < snap * 0.25f && reversals <= 12 && path < 12.0f;
    if (verbose || !ok)
        printf("%s turned %.0f deg in 2 s; largest bone move in a frame %.3f (snapping poses: %.3f); body path %.2f, "
               "%d reversals\n",
               ok ? "  " : "FAIL", turned, jump, snap, path, reversals);
    return ok ? 1 : -1;
}

/* OKEs touch when their hit boxes overlap (CBattleScene::Collision). 15 units apart
 * they don't, so nothing moves; walking into the drone stops the Agrios against it. */
static int contact_test(int verbose)
{
    static Battle b;
    int fails = 0;
    if (!lesson_battle(&b, 15.0f))
        return -1;
    Oke *a = &b.oke[0], *d = &b.oke[1];
    float ax = a->x, ay = a->y, dx = d->x, dy = d->y;
    step(&b, 0, 1.0f);
    float moved = hypotf(a->x - ax, a->y - ay) + hypotf(d->x - dx, d->y - dy);
    bool ok = moved < 0.05f;
    if (verbose || !ok)
        printf("%s 15 units apart, standing: moved %.3f in 1 s (the old 12-unit circles pushed them to 24)\n",
               ok ? "  " : "FAIL", moved);
    fails += !ok;

    /* Walking at it: contact starts when the boxes meet, the walk's part into the
     * drone is dropped from then on, and the Agrios never reaches its centre. Off
     * centre, the push and the dropped part turn the walk aside along it. */
    for (float off = 0.0f; off <= 2.0f; off += 2.0f) {
        if (!lesson_battle(&b, 15.0f))
            return -1;
        d->x += off;
        dx = d->x;
        dy = d->y;
        float first = -1.0f, closest = 1e9f;
        b.pad_buttons = 0x10; /* up */
        for (float t = 0; t < 4.0f; t += DT) {
            battle_sim_step(&b, DT);
            float gap = hypotf(d->x - a->x, d->y - a->y);
            closest = fminf(closest, gap);
            if (first < 0.0f && (a->motion.contact[0] != 0.0f || a->motion.contact[1] != 0.0f))
                first = gap;
        }
        b.pad_buttons = 0;
        float shoved = hypotf(d->x - dx, d->y - dy);
        ok = first > 2.0f && first < 9.0f && closest > 3.0f;
        if (verbose || !ok)
            printf("%s walking at it (%.0f off centre): touched %.2f from its centre, came no closer than %.2f; "
                   "the drone was pushed %.2f\n",
                   ok ? "  " : "FAIL", off, first, closest, shoved);
        fails += !ok;
    }
    fails += !ok;
    return fails ? -1 : 1;
}

/* An arena opponent's team (CBattleSettingInfo in the EBOOT: count +4, records at
 * +0x14 + 0x40 n, spots at +0xD4 + 4 n) as one side. */
#define ARENA_RECORDS 0x0044DC10u
#define ARENA_STRIDE 0x3C0u

static int load_team(Battle *b, int side, int opponent)
{
    uint32_t rec = ARENA_RECORDS + (uint32_t)opponent * ARENA_STRIDE;
    int n = (int)gamedata_word(rec + 4, 1);
    for (int m = 0; m < n && m < TEAM_SIZE; m++) {
        const char *path = gamedata_string(rec + 0x14u + 0x40u * (uint32_t)m);
        Oke *o = &b->oke[b->count];
        if (!path || !load(path, &o->rec))
            return 0;
        o->side = side;
        o->member = m;
        o->spot = (int)gamedata_word(rec + 0xD4u + 4u * (uint32_t)m, (uint32_t)-1);
        b->count++;
    }
    return n;
}

static int fight_teams(int mine, int theirs, int verbose, int *decided)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    if (!gamedata_available() || !load_team(&b, 0, mine) || !load_team(&b, 1, theirs))
        return 0;
    battle_sim_start(&b, 1);
    int steps = 0;
    while (b.result < 0 && steps < 60 * 200) {
        battle_sim_step(&b, DT);
        steps++;
    }
    int a0 = battle_team_alive(&b, 0), a1 = battle_team_alive(&b, 1);
    bool powered = false; /* every OKE standing out of energy also ends it (FUN_0881ed9c) */
    for (int i = 0; i < b.count; i++)
        powered |= b.oke[i].hp > 0 && b.oke[i].energy > 0.0f;
    if (b.result < 0 || (b.time < battle_time_limit(&b) - 0.5f && a0 > 0 && a1 > 0 && powered)) {
        printf("FAIL team %d vs %d: no proper end (result %d after %.1f s, %d/%d left)\n", mine + 1, theirs + 1,
               b.result, b.time, a0, a1);
        return -1;
    }
    if (a0 == 0 || a1 == 0)
        (*decided)++;
    static const char *k_res[3] = {"win", "lose", "draw"};
    if (verbose)
        printf("team %3d vs team %3d  %5.1f s  %-4s  left %d/%d  durability %3d/%3d\n", mine + 1, theirs + 1, b.time,
               k_res[b.result], a0, a1, battle_team_percent(&b, 0), battle_team_percent(&b, 1));
    return 1;
}

/* --replay: one team battle recorded, then played back from the record. */
static int replay_teams(int mine, int theirs, int verbose)
{
    static Battle b;
    static uint32_t hashes[60 * 400];
    memset(&b, 0, sizeof b);
    if (!gamedata_available() || !load_team(&b, 0, mine) || !load_team(&b, 1, theirs))
        return 0;
    BattleSetup set;
    memset(&set, 0, sizeof set);
    uint32_t seed = 0x1234u + (uint32_t)mine;
    battle_sim_start(&b, seed);
    replay_record_begin(&set, &b, seed);
    uint32_t r = 99;
    int n = 0;
    while (b.result < 0 && n < (int)(sizeof hashes / sizeof hashes[0])) {
        r = r * 1103515245u + 12345u;
        float dt = (1.0f / 120.0f) + (float)(r >> 16 & 0xFF) / 255.0f * (1.0f / 30.0f - 1.0f / 120.0f);
        b.pad_buttons = r >> 8 & 0xF3F9; /* buttons and directions */
        b.pad_lx = (uint8_t)(r >> 3);
        b.pad_ly = (uint8_t)(r >> 11);
        replay_record_step(dt, b.pad_buttons, b.pad_lx, b.pad_ly);
        battle_sim_step(&b, dt);
        replay_record_second(&b);
        hashes[n++] = replay_hash(&b);
    }
    replay_record_end(&b);
    const Replay *last = replay_last();
    if (!last || last->steps != n) {
        printf("FAIL replay %d vs %d: %d steps recorded of %d\n", mine + 1, theirs + 1, last ? last->steps : -1, n);
        return -1;
    }
    /* through a replay file's bytes (Save Replay Data, then Load Replay Data) */
    static Replay loaded;
    size_t size = replay_file_size(last);
    uint8_t *file = malloc(size);
    bool read_back = file != NULL;
    if (file) {
        replay_to_file(last, file);
        replay_free(&loaded);
        read_back = replay_from_file(&loaded, file, size);
        /* a cut file and a wrong magic must be refused */
        static Replay bad;
        if (read_back && (replay_from_file(&bad, file, size - 1) || (file[0] ^= 1, replay_from_file(&bad, file, size))))
            read_back = false;
        free(file);
    }
    if (read_back && (last->seconds < 1 || loaded.seconds != last->seconds ||
                      memcmp(loaded.sec, last->sec, sizeof loaded.sec) || (last->sec[0][0].flags & 0x3FFu) == 0)) {
        printf("FAIL replay %d vs %d: the per-second data didn't record or read back (%d s)\n", mine + 1, theirs + 1,
               last->seconds);
        return -1;
    }
    for (int b = 0; b < 36; b++) {
        /* the bodies' camera pitch, stored by the game's start-up code: -7 to -12
         * degrees (body 0 is -9) */
        float deg = battle_body_cam_pitch(b) * 57.29578f;
        if (deg > -6.5f || deg < -12.5f || (b == 0 && fabsf(deg + 9.0f) > 0.01f)) {
            printf("FAIL camera pitch of body %d is %.2f degrees\n", b, deg);
            return -1;
        }
    }
    for (int i = 0; i < last->count; i++) {
        /* the per-second places are in world units (FUN_08861a30), standing on the
         * ground at the start: the editor's preview films them there */
        const ReplaySecond *c = &last->sec[i][0];
        float x = (float)c->pos[0] / 32.0f, y = (float)c->pos[1] / 32.0f, z = (float)c->pos[2] / 32.0f;
        float ground = battle_ground_height(x, z);
        if (fabsf(x) > 361.0f || fabsf(z) > 361.0f || fabsf(y - ground) > 1.0f) {
            printf("FAIL replay %d vs %d: OKE %d's first place (%.1f, %.1f, %.1f) isn't in world units (ground %.1f)\n",
                   mine + 1, theirs + 1, i, x, y, z, ground);
            return -1;
        }
    }
    {   /* the battle's own camera (replay_camera_auto): frames that don't overlap, on
         * OKEs of the battle, 1-30 s long, and every second of the battle filmed */
        int covered = 0, frames = 0;
        bool bad_frame = false;
        for (int t = 0; t < REPLAY_CAMERA_SLOTS; t++) {
            uint32_t w = last->camera[t];
            if (!(w & CAM_USED))
                continue;
            frames++;
            int len = (int)CAM_LEN(w);
            if (len < 1 || len > 30 || (int)CAM_ROW(w) >= last->count || (w & 0xF) >= 5)
                bad_frame = true;
            for (int k = t + 1; k < t + len && k < REPLAY_CAMERA_SLOTS; k++)
                if (last->camera[k] & CAM_USED)
                    bad_frame = true;
            covered += len;
        }
        if (!frames || bad_frame || memcmp(loaded.camera, last->camera, sizeof loaded.camera)) {
            printf("FAIL replay %d vs %d: the battle's camera frames are wrong (%d frames, %d s of %d)\n", mine + 1,
                   theirs + 1, frames, covered, last->seconds);
            return -1;
        }
        printf("  camera: %d frames over %d s (battle %d s)\n", frames, covered, last->seconds);
    }
    if (!read_back || loaded.steps != n || loaded.seed != last->seed || loaded.count != last->count) {
        printf("FAIL replay %d vs %d: the replay file didn't read back (%zu bytes)\n", mine + 1, theirs + 1, size);
        return -1;
    }
    const Replay *rp = &loaded;
    /* again, from the file's record alone */
    memset(&b, 0, sizeof b);
    b.count = rp->count;
    for (int i = 0; i < rp->count; i++) {
        b.oke[i].rec = rp->rec[i];
        b.oke[i].side = rp->side[i];
        b.oke[i].member = rp->member[i];
        b.oke[i].spot = rp->spot[i];
    }
    battle_sim_start(&b, rp->seed);
    for (int i = 0; i < rp->steps; i++) {
        const ReplayStep *st = &rp->step[i];
        b.pad_buttons = st->buttons;
        b.pad_lx = st->lx;
        b.pad_ly = st->ly;
        battle_sim_step(&b, st->dt);
        if (replay_hash(&b) != hashes[i]) {
            printf("FAIL replay %d vs %d: out of step at step %d of %d (%.2f s)\n", mine + 1, theirs + 1, i, n,
                   b.time);
            return -1;
        }
    }
    if (b.result != rp->result || replay_hash(&b) != rp->end_hash) {
        printf("FAIL replay %d vs %d: ended %d, recorded %d\n", mine + 1, theirs + 1, b.result, rp->result);
        return -1;
    }
    if (verbose)
        printf("replay team %3d vs team %3d  %5d steps  %5.1f s  result %d  same (file %zu bytes)\n", mine + 1,
               theirs + 1, n, b.time, b.result, size);
    return 1;
}

/* ---- Top speed of a tank driven by the pad (Bad Dream, body 20) ----
 * The OKE Controls lesson's Agrios card with its body swapped for Bad Dream's. Its
 * Forward script (1) pushes 2 x 67.5 for 8 frames with a 0x206 brake of 0.14 for 8
 * frames, twice, then loops. With the brake the speed settles where the push and
 * the brake meet, about 135 / (0.14 x 30 + 0.3) = 30 units/s (108 km/h) before the
 * load percent; PPSSPP showed the owner's Bad Dream at 110-114 km/h. Without the
 * brake it ran up past 370 km/h. The load percent (OkeMotion.load) stays 50-180. */
static int tank_speed_test(int verbose)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    if (!load("preset/lecture/oke_l00_1.bin", &b.oke[0].rec) || !load("preset/lecture/oke_l03_1.bin", &b.oke[1].rec)) {
        printf("FAIL: the OKE Controls lesson's designs aren't in the pack\n");
        return -1;
    }
    int32_t body = 20;
    memcpy(b.oke[0].rec.hardware + 0x240, &body, sizeof body);
    b.oke[1].side = 1;
    b.time_limit = 180.0f;
    b.map_size = 1000.0f;
    drill_start(&b, 1);
    Oke *a = &b.oke[0];
    int top = 0, sum = 0, n = 0;
    b.pad_buttons = 0x10; /* Up */
    for (float t = 0; t < 4.0f && b.result < 0; t += DT) {
        battle_sim_step(&b, DT);
        int v = oke_speed_kmh(a);
        if (v > top)
            top = v;
        if (t >= 2.0f) {
            sum += v;
            n++;
        }
    }
    b.pad_buttons = 0;
    int mean = n ? sum / n : 0;
    bool ok = a->motion.s && a->motion.load >= 50 && a->motion.load <= 180 && top >= 70 && top <= 160 && mean >= 60;
    if (verbose || !ok)
        printf("%s Bad Dream, Up held 4 s: load %d%%, top %d km/h, mean over the last 2 s %d km/h\n", ok ? "  " : "FAIL",
               a->motion.load, top, mean);
    return ok ? 1 : -1;
}

/* --jump: the Jump chip (CBattleOke FUN_08844808) plays the body's jump script for
 * the direction (0x08bd24c0: 0-7, 8 on the spot -> scripts 0x13, 0x12, 0x10, 0x11,
 * 0x15, 0x14, 0x17, 0x16, 0xF). The script's 0x20e lifts the body off the ground and
 * gravity brings it back. Before the fix the port slid the OKE along the ground at
 * 1.5 x its walking speed (the owner saw 270 km/h) without leaving it. One Jump chip
 * at the start cell, waiting for it to finish, then Return; every body that has the
 * script must leave the ground (over 2 units), land again, then finish the chip; a
 * forward jump must carry it forward (over 10) and one on the spot leave it there
 * (under 3). The top ground speed is printed, not checked: no PPSSPP number yet.
 * Landing (2026-12-18, FUN_0884df08 +0xb198 -> FUN_08851d30): touching down after
 * over 0.1 s in the air plays the body's landing sound (0x08c83f40 + body x 0x20)
 * once and its dust (0x08bd1c00 by body, 0x26-0x28) at the OKE, on the ground,
 * moving with it while it plays. */
static bool jump_battle(Battle *b, int body, int dir)
{
    memset(b, 0, sizeof *b);
    if (!load("preset/lecture/oke_l00_2.bin", &b->oke[0].rec) || !load("preset/lecture/oke_l03_1.bin", &b->oke[1].rec))
        return false;
    int32_t bd = body;
    memcpy(b->oke[0].rec.hardware + 0x240, &bd, sizeof bd);
    PgChipCommand *c = b->oke[0].rec.software.main;
    memset(&c[0], 0, sizeof c[0]);
    c[0].b[0] = 0xC0 | 0x20; /* live Jump */
    c[0].b[1] = 0x44;        /* exits down (4) */
    c[0].b[2] = (uint8_t)dir;
    c[0].b[3] = 0;           /* wait for it to finish */
    memset(&c[6], 0, sizeof c[6]);
    c[6].b[0] = 0x80 | PGCHIP_RETURN;
    c[6].b[1] = 0x40;
    b->oke[0].rec.software.start[0] = 0;
    b->oke[1].side = 1;
    b->time_limit = 180.0f;
    b->map_size = 1000.0f;
    drill_start(b, 1);
    b->oke[1].x = b->oke[0].x + 300.0f; /* out of the way */
    return true;
}

static int jump_test(int verbose)
{
    static const int k_script[9] = {0x13, 0x12, 0x10, 0x11, 0x15, 0x14, 0x17, 0x16, 0xF};
    static Battle b;
    int fails = 0, tried = 0;
    for (int body = 0; body < 0x25; body++)
        for (int dir = 2; dir <= 8; dir += 6) { /* forward, on the spot */
            if (!jump_battle(&b, body, dir)) {
                printf("FAIL: the story's card 2 or the lesson drone isn't in the pack\n");
                return -1;
            }
            Oke *a = &b.oke[0];
            if (!a->motion.s || a->motion.s->count[k_script[dir]] == 0)
                continue;
            tried++;
            float top = 0.0f, x0 = a->x, y0 = a->y, t_air = -1.0f, t_land = -1.0f, fast = 0.0f, t_done = -1.0f;
            float px = a->x, py = a->y;
            bool played = false;
            int want_fx = (int)gamedata_word(0x003CDC00u + 4u * (uint32_t)body, 0xFFFFFFFFu);
            int want_se = (int)gamedata_word(0x0047FF40u + 0x20u * (uint32_t)body, 0xFFFFFFFFu);
            memset(g_se, 0, sizeof g_se);
            b.sound = count_sound;
            int dust = -1;
            bool dust_follows = true;
            for (float t = 0; t < 4.0f && t_done < 0.0f; t += DT) {
                battle_sim_step(&b, DT);
                played |= a->motion.script == k_script[dir];
                if (a->motion.h > top)
                    top = a->motion.h;
                float v = hypotf(a->x - px, a->y - py) / DT * 3.6f; /* along the ground, km/h */
                px = a->x;
                py = a->y;
                if (t_land < 0.0f && v > fast)
                    fast = v;
                if (t_air < 0.0f && a->motion.airborne)
                    t_air = t;
                if (t_air >= 0.0f && t_land < 0.0f && !a->motion.airborne)
                    t_land = t;
                if (dust < 0)
                    for (int i = 0; i < MAX_FX; i++)
                        if (b.fx[i].live && b.fx[i].follow == 1)
                            dust = i;
                if (dust >= 0 && b.fx[dust].live && b.fx[dust].follow == 1 &&
                    (b.fx[dust].effect != want_fx || b.fx[dust].h != 0.0f || b.fx[dust].x != a->x || b.fx[dust].y != a->y))
                    dust_follows = false;
                if (played && a->act == ACT_NONE)
                    t_done = t; /* the chip's wait is over */
            }
            float moved = hypotf(a->x - x0, a->y - y0);
            int landed_se = want_se >= 0 && want_se < 256 ? g_se[want_se] : -1;
            bool ok = played && t_air >= 0.0f && t_land > t_air && top > 2.0f && t_done >= t_land &&
                      (dir == 8 ? moved < 3.0f : moved > 10.0f) && dust >= 0 && dust_follows &&
                      want_fx >= 0x26 && want_fx <= 0x28 && landed_se >= 1;
            if (verbose || !ok)
                printf("%s body %2d jump %d (script 0x%02X): up %.2f, in the air %.2f-%.2f s, chip done %.2f s, moved %.1f, "
                       "top %.0f km/h along the ground, dust 0x%02X %s, landing sound 0x%02X x%d\n",
                       ok ? "  " : "FAIL", body, dir, k_script[dir], top, t_air, t_land, t_done, moved, fast,
                       dust >= 0 ? b.fx[dust].effect : -1, dust_follows ? "on the OKE" : "OFF the OKE", want_se, landed_se);
            fails += !ok;
        }
    if (!tried) {
        printf("FAIL: no body has a jump script\n");
        return -1;
    }
    return fails ? -1 : 1;
}

/* --shadow: the OKE shadow spot (CShadowObj, FUN_08a711a8 / FUN_08a713cc /
 * FUN_08a718e0). For every body, under a bone 0 at (10, 5, 20) facing +z and then
 * turned a quarter: the spot is twice the body's box, centred on the box's middle
 * (turned with the body), the picture's u, v run 0..1 across its corners, and the
 * land cells picked on map 2 cover the spot. */
static int shadow_test(int verbose)
{
    int fails = 0, n = 0;
    Terrain *land = terrain_load(2);
    for (int body = 0; body < 37; body++) {
        ShadowBody sb;
        if (!shadow_body(body, &sb)) {
            printf("FAIL: shadow table not readable (body %d)\n", body);
            return -1;
        }
        for (int turn = 0; turn < 2; turn++) {
            /* column-major: x, y, z columns then the place */
            ScePspFMatrix4 m = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 5, 20, 1}};
            if (turn) { /* z axis along +x, x axis along -z */
                m.m[0] = 0; m.m[2] = -1;
                m.m[8] = 1; m.m[10] = 0;
            }
            ShadowSpot s;
            bool ok = shadow_spot(body, &m, &s);
            float cx = 0, cz = 0, w = 0, l = 0;
            if (ok) {
                for (int c = 0; c < 4; c++) {
                    cx += s.corners[c][0] / 4;
                    cz += s.corners[c][1] / 4;
                }
                w = hypotf(s.corners[1][0] - s.corners[0][0], s.corners[1][1] - s.corners[0][1]);
                l = hypotf(s.corners[2][0] - s.corners[0][0], s.corners[2][1] - s.corners[0][1]);
                /* the box's middle in the body's frame: across (x) and along (z) */
                float mx = (sb.min[0] + sb.max[0]) / 2, mz = (sb.min[1] + sb.max[1]) / 2;
                float wx = turn ? 10 + mz : 10 + mx, wz = turn ? 20 - mx : 20 + mz;
                ok = fabsf(cx - wx) < 0.01f && fabsf(cz - wz) < 0.01f &&
                     fabsf(w - 2 * (sb.max[0] - sb.min[0])) < 0.01f && fabsf(l - 2 * (sb.max[1] - sb.min[1])) < 0.01f;
                static const float k_uv[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
                for (int c = 0; c < 4 && ok; c++) {
                    float u = s.tex[0] * s.corners[c][0] + s.tex[1] * s.corners[c][1] + s.tex[2];
                    float v = s.tex[3] * s.corners[c][0] + s.tex[4] * s.corners[c][1] + s.tex[5];
                    ok = fabsf(u - k_uv[c][0]) < 0.001f && fabsf(v - k_uv[c][1]) < 0.001f;
                }
                if (ok && land) {
                    int u0, u1, v0, v1, nx, nz;
                    float e[4];
                    shadow_cells(land, &s, &u0, &u1, &v0, &v1);
                    terrain_extent(land, e);
                    terrain_cells(land, &nx, &nz);
                    for (int c = 0; c < 4 && ok; c++) {
                        float fu = (s.corners[c][0] - e[0]) * nx / e[2], fv = (s.corners[c][1] - e[1]) * nz / e[3];
                        ok = fu >= u0 && fu <= u1 && fv >= v0 && fv <= v1;
                    }
                }
            }
            if (verbose || !ok)
                printf("%s body %2d turn %d: picture %d, spot middle %.2f %.2f, %.1f x %.1f\n", ok ? "  " : "FAIL", body,
                       turn, sb.type, cx, cz, w, l);
            fails += !ok;
            n++;
        }
    }
    if (!land)
        printf("note: map 2's land didn't load, cells not checked\n");
    terrain_free(land);
    printf("shadow: %d spots, %d failures\n", n, fails);
    return fails ? -1 : 1;
}

/* --altitude: Set Flying Altitude (chip 0x2C, read from the EBOOT's machine code at
 * 0x08844e54). A program of the chip alone, run again every frame through Return:
 * mode 0 raises the flying altitude by 10 each run up to 100, mode 1 lowers it to
 * 20, mode 2 sets it to the chip's value. A flying body (movement type 4) climbs or
 * sinks to it; a walker or a hovering body refuses (6) and keeps its altitude. */
static bool altitude_battle(Battle *b, int body, int mode, int value, float land_top)
{
    memset(b, 0, sizeof *b);
    b->land_top = land_top;
    if (!load("preset/lecture/oke_l00_2.bin", &b->oke[0].rec) || !load("preset/lecture/oke_l03_1.bin", &b->oke[1].rec))
        return false;
    int32_t bd = body;
    memcpy(b->oke[0].rec.hardware + 0x240, &bd, sizeof bd);
    PgChipCommand *c = b->oke[0].rec.software.main;
    memset(&c[0], 0, sizeof c[0]);
    c[0].b[0] = 0xC0 | 0x2C; /* live Set Flying Altitude */
    c[0].b[1] = 0x44;        /* exits down (4) */
    c[0].b[2] = (uint8_t)value;
    c[0].b[3] = (uint8_t)mode;
    memset(&c[6], 0, sizeof c[6]);
    c[6].b[0] = 0x80 | PGCHIP_RETURN;
    c[6].b[1] = 0x40;
    b->oke[0].rec.software.start[0] = 0;
    b->oke[1].side = 1;
    b->time_limit = 180.0f;
    b->map_size = 1000.0f;
    drill_start(b, 1);
    b->oke[1].x = b->oke[0].x + 300.0f; /* out of the way */
    return true;
}

static int altitude_test(int verbose)
{
    static Battle b;
    static const struct { int mode, value; float want; } k_case[] = {
        {0, 0, 100.0f}, {1, 0, 20.0f}, {2, 60, 60.0f}, {2, 30, 30.0f},
    };
    int fails = 0, flyers = 0, others = 0;
    for (int body = 0; body < 0x25; body++)
        for (size_t k = 0; k < sizeof k_case / sizeof k_case[0]; k++) {
            if (!altitude_battle(&b, body, k_case[k].mode, k_case[k].value, 0.0f)) {
                printf("FAIL: the story's card 2 or the lesson drone isn't in the pack\n");
                return -1;
            }
            Oke *a = &b.oke[0];
            int type = a->motion.move_type;
            float start = a->motion.altitude, h0 = a->motion.h;
            float lo = 1e9f, hi = -1e9f;
            for (float t = 0; t < 16.0f; t += DT) {
                battle_sim_step(&b, DT);
                if (t > 12.0f) {
                    lo = fminf(lo, a->motion.h);
                    hi = fmaxf(hi, a->motion.h);
                }
            }
            float alt = a->motion.altitude, h = a->motion.h;
            bool ok;
            if (type == 4) {
                /* the ground is flat at 0 here, so the height is the world height.
                 * After 12 s it swings round the altitude (by up to 2.5 at 100 with
                 * the port's flight step; not compared with PPSSPP): its middle must
                 * be within 2 of it and the swing under 8 */
                ok = alt == k_case[k].want && fabsf((lo + hi) * 0.5f - alt) < 2.0f && hi - lo < 8.0f;
                flyers += k == 0;
            } else {
                ok = alt == start && fabsf(h - h0) < 3.0f;
                others += k == 0;
            }
            if (verbose || !ok)
                printf("%s body %2d (type %d) mode %d value %3d: altitude %.0f -> %.0f, height %.1f -> %.1f "
                       "(last 4 s %.1f..%.1f)\n",
                       ok ? "  " : "FAIL", body, type, k_case[k].mode, k_case[k].value, start, alt, h0, h, lo, hi);
            fails += !ok;
        }
    /* The start (FUN_08869a28 / FUN_08820d44 / FUN_0884b7ec): a flyer starts 10 over
     * the land's highest point, still and not in the air, and climbs to its altitude
     * with the body table's k and caps (FUN_089ed8f8 / _920 / _948), overshooting,
     * one physics step a 30 Hz frame (FUN_0884c818 -> FUN_088407a0). PPSSPP (Windows,
     * 2026-12-20, stage 2, land top 0.533, empty program): world height at 30 Hz
     * frames 10, 40, 60, 90, 150 and 300. */
    static const struct { int body; float y[6]; } k_climb[] = {
        {25, {13.152f, 25.390f, 19.138f, 18.418f, 18.351f, 19.488f}},
        {27, {12.968f, 23.295f, 22.742f, 18.680f, 20.760f, 19.883f}},
    };
    static const int k_frame[6] = {10, 40, 60, 90, 150, 300};
    for (size_t k = 0; k < 2; k++) {
        if (!altitude_battle(&b, k_climb[k].body, 2, 20, 0.53333f))
            return -1;
        Oke *a = &b.oke[0];
        float h0 = a->motion.h, y[6] = {0}, worst = 0.0f;
        bool was_air = a->motion.airborne;
        for (int f = 1, n = 0; f <= 300; f++) {
            battle_sim_step(&b, DT);
            battle_sim_step(&b, DT);
            if (f == k_frame[n]) {
                y[n] = a->motion.ground + a->motion.h;
                worst = fmaxf(worst, fabsf(y[n] - k_climb[k].y[n]));
                n++;
            }
        }
        bool ok = !was_air && fabsf(h0 - 10.53333f) < 0.001f && worst < 0.05f;
        if (verbose || !ok)
            printf("%s body %d climb: starts at %.3f (want 10.533) %s; frames 10/40/60/90/150/300 at %.3f %.3f %.3f %.3f "
                   "%.3f %.3f, PPSSPP %.3f %.3f %.3f %.3f %.3f %.3f (worst gap %.3f, want under 0.05)\n",
                   ok ? "  " : "FAIL", k_climb[k].body, h0, was_air ? "in the air (want not)" : "not in the air",
                   y[0], y[1], y[2], y[3], y[4], y[5], k_climb[k].y[0], k_climb[k].y[1], k_climb[k].y[2],
                   k_climb[k].y[3], k_climb[k].y[4], k_climb[k].y[5], worst);
        fails += !ok;
    }
    printf("altitude: %d flying bodies, %d others, %d failures\n", flyers, others, fails);
    if (!flyers) {
        printf("FAIL: no flying body found\n");
        return -1;
    }
    return fails ? -1 : 1;
}

/* --stun: the stun (+0xb144, FUN_0883de64). Its time by the CPU (class 0 never,
 * faster ones longer) and, in a battle, that a stunned OKE's chip program and fire
 * control stop until it runs out (FUN_08840494 / FUN_0884a8d4). */
static int stunner_test(int verbose);

static int stun_test(int verbose)
{
    int fails = 0;
    /* (random % (rate x share / 100) + 5) / 30 x class factor */
    struct { int cpu, rate; uint32_t r; float want; } k[] = {
        {0, 100, 0, 0.0f},                       /* TP-16: class 0, factor 0 */
        {7, 100, 0, 5.0f / 30.0f},               /* the fastest at the least */
        {7, 100, 199, 204.0f / 30.0f},           /* share 200: range 200 */
        {7, 40, 79, 84.0f / 30.0f},              /* rate 40: range 80 */
        {1, 40, 1000, (float)(1000 % 30 + 5) / 30.0f * 0.4f}, /* 90 c/s: share 75, range 30, class 1 */
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        float t = battle_stun_time(k[i].cpu, k[i].rate, k[i].r);
        bool ok = fabsf(t - k[i].want) < 1e-4f;
        if (verbose || !ok)
            printf("%s stun time cpu %d rate %d random %u: %.4f (want %.4f)\n", ok ? "  " : "FAIL", k[i].cpu,
                   k[i].rate, k[i].r, t, k[i].want);
        fails += !ok;
    }
    static Battle b;
    if (!altitude_battle(&b, 1, 2, 60, 0.0f)) {
        printf("FAIL: the story's card 2 or the lesson drone isn't in the pack\n");
        return -1;
    }
    Oke *a = &b.oke[0];
    for (float t = 0; t < 0.5f; t += DT)
        battle_sim_step(&b, DT);
    a->stun_left = 1.0f;
    PgChipVm before = a->vm;
    int fired = a->shots_fired;
    for (float t = 0; t < 0.9f; t += DT)
        battle_sim_step(&b, DT);
    bool frozen = memcmp(&before, &a->vm, sizeof before) == 0 && a->shots_fired == fired && a->stun_left > 0.0f;
    for (float t = 0; t < 0.5f; t += DT)
        battle_sim_step(&b, DT);
    bool runs = a->stun_left == 0.0f && memcmp(&before, &a->vm, sizeof before) != 0;
    if (verbose || !frozen || !runs)
        printf("%s stunned for 1 s: program %s while stunned, %s after\n", frozen && runs ? "  " : "FAIL",
               frozen ? "held" : "RAN", runs ? "runs" : "STILL HELD");
    fails += !frozen || !runs;
    fails += stunner_test(verbose);
    printf("stun: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --rules: the Test Program's Damage Settings and Conditions (CBattleParam +0x18 /
 * +0) in team battles. With Knock Down off no OKE ever falls; with Weapon Dam. off the
 * parts on weapon mounts keep their HP, with Armor Dam. off every other part does;
 * with Defeat Leader the battle stops the step a leader (member 0) is destroyed. */
static bool mount_part(const Oke *o, int bone)
{
    if (!o->motion.s)
        return false;
    for (int m = 0; m < OKE_MOUNTS; m++)
        if (o->motion.s->mount_bone[m] == bone)
            return true;
    return false;
}

static int rules_fight(int mine, int theirs, int condition, int off, int verbose)
{
    static Battle b;
    static int start_hp[MAX_OKES][OKE_BONES];
    memset(&b, 0, sizeof b);
    if (!gamedata_available() || !load_team(&b, 0, mine) || !load_team(&b, 1, theirs))
        return 0;
    b.condition = condition;
    b.damage_off[off] = off >= 0;
    drill_start(&b, 1);
    for (int i = 0; i < b.count; i++)
        memcpy(start_hp[i], b.oke[i].part_hp, sizeof start_hp[i]);
    int steps = 0, falls = 0, lost[2] = {0, 0}, bad = 0;
    bool leader_seen_down = false;
    int steps_after_leader = 0;
    while (b.result < 0 && steps < 60 * 200) {
        bool l0 = battle_leader_alive(&b, 0), l1 = battle_leader_alive(&b, 1);
        /* the judge finds the battle over when a leader falls (FUN_0881f860) and ends it
         * 2 s later (+0xd4b8c > 2): more steps than that is a bug */
        if (condition == 3 && (!l0 || !l1) && ++steps_after_leader > (int)(2.1f / DT))
            leader_seen_down = true;
        battle_sim_step(&b, DT);
        steps++;
        for (int i = 0; i < b.count; i++) {
            const Oke *o = &b.oke[i];
            falls += o->down_left > 0.0f && o->hp > 0;
            for (int k = 0; k < OKE_BONES; k++)
                if (o->part_hp[k] < start_hp[i][k]) {
                    lost[mount_part(o, k) ? 0 : 1]++;
                    start_hp[i][k] = o->part_hp[k];
                }
        }
    }
    if (b.result < 0)
        bad++;
    if (off == 0 && falls)
        bad++;
    if (off == 1 && lost[0])
        bad++;
    if (off == 2 && lost[1])
        bad++;
    if (leader_seen_down)
        bad++;
    if (condition == 3 && b.result >= 0 && battle_leader_alive(&b, 0) && battle_leader_alive(&b, 1) &&
        b.time < battle_time_limit(&b) - 0.5f && battle_team_standing(&b, 0) && battle_team_standing(&b, 1))
        bad++; /* stopped early with both leaders standing */
    static const char *k_res[3] = {"win", "lose", "draw"};
    if (verbose || bad)
        printf("%s team %3d vs %3d  cond %d  off %2d  %5.1f s  %-4s  fall-steps %5d  weapon-part hits %3d  other-part hits %3d"
               "  leaders %d/%d\n",
               bad ? "FAIL" : "ok  ", mine + 1, theirs + 1, condition, off, b.time, b.result >= 0 ? k_res[b.result] : "-",
               falls, lost[0], lost[1], battle_leader_alive(&b, 0), battle_leader_alive(&b, 1));
    return bad ? -1 : 1;
}

static int rules_test(int verbose, int *fought)
{
    int failures = 0;
    for (int i = 50; i < 56; i++) {
        static const int k_off[] = {-1, 0, 1, 2};
        for (int k = 0; k < 4; k++) {
            int r = rules_fight(i, i + 25, 0, k_off[k], verbose);
            *fought += r > 0;
            failures += r < 0;
        }
        int r = rules_fight(i, i + 25, 3, -1, verbose);
        *fought += r > 0;
        failures += r < 0;
    }
    return failures;
}

/* ---- Time between a weapon's shots (--fire-rate) ----
 * Arena fights; each time a slot's ammunition goes down the time since its last
 * shot is noted. The game waits the weapon's frames (0x08bd5a34) / 30 x the body's
 * rate (+0x2c) x the fire setting (0.8-2.0) x 0.7 / 0.4 with option 8 running
 * (FUN_0884299c / FUN_088426c0 / FUN_0883a448), so no gap may be shorter than the
 * frames / 30 x body x 0.8 x 0.4. The port used to wait 0.1 s for every weapon. */
static int fire_rate_test(int verbose)
{
    static Battle b;
    int gaps = 0, bad = 0;
    for (int i = 1; i <= 30; i++) {
        char a[48], t[48];
        snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
        snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", i % 50 + 1);
        memset(&b, 0, sizeof b);
        if (!load(a, &b.oke[0].rec) || !load(t, &b.oke[1].rec))
            continue;
        drill_start(&b, 1);
        float last[2][5];
        int ammo[2][5];
        float least[2][5];
        for (int k = 0; k < 2; k++)
            for (int w = 0; w < 5; w++) {
                last[k][w] = -1.0f;
                ammo[k][w] = b.oke[k].ammo[w];
                least[k][w] = 1e9f;
            }
        for (int steps = 0; b.result < 0 && steps < 60 * 60; steps++) {
            battle_sim_step(&b, DT);
            for (int k = 0; k < 2; k++)
                for (int w = 0; w < 5; w++) {
                    const Oke *o = &b.oke[k];
                    if (o->ammo[w] < ammo[k][w]) {
                        if (last[k][w] >= 0.0f && b.time - last[k][w] < least[k][w])
                            least[k][w] = b.time - last[k][w];
                        last[k][w] = b.time;
                    }
                    ammo[k][w] = o->ammo[w];
                }
        }
        for (int k = 0; k < 2; k++)
            for (int w = 0; w < 5; w++) {
                if (least[k][w] > 1e8f)
                    continue;
                const Oke *o = &b.oke[k];
                int32_t body;
                memcpy(&body, o->rec.hardware + 0x240, sizeof body);
                float frames = (float)gamedata_word(0x003D1A34u + (uint32_t)o->weapon[w] * 20, 0);
                float rate = (float)gamedata_word(0x00410D84u + (uint32_t)body * 0x68 + 0x2c, 100) / 100.0f;
                float floor = frames / 30.0f * rate * 0.8f * 0.4f - DT * 0.5f;
                bool ok = least[k][w] >= floor;
                if (verbose || !ok)
                    printf("%s %-28s slot %d weapon %2d (%2.0f frames, body x%.2f): shortest gap %.3f s\n",
                           ok ? "  " : "FAIL", k ? t : a, w + 1, o->weapon[w], frames, rate, least[k][w]);
                gaps++;
                bad += !ok;
            }
    }
    if (gaps < 5) {
        printf("FAIL fire rate: only %d weapons fired twice\n", gaps);
        return -1;
    }
    printf("fire rate: %d weapons checked, %d too fast\n", gaps, bad);
    return bad ? -1 : 1;
}

/* ---- Launcher volleys and the fire check (--launcher) ----
 * A launcher (ability 9: weapons 21-23) on body 1, whose weapon script 0x2A loads the
 * extra slot (0x20b 1), fires it (0x20b 0) and loops while rounds are asked for: 8
 * rounds must leave as two volleys of 4 bullets, each volley in one frame
 * (FUN_08848a68 / FUN_0883a448). A plain gun (weapon 1) with fire setting 0 must not
 * shoot before the gun is fully raised (FUN_0884114c); with setting 1 it may. */
/* A fire chip starts the weapon's fire script (start_fire -> oke_motion_start_weapon):
 * the fire control stays in state 3 (`aiming`) only while it plays (FUN_0884421c), so a
 * test that sets the state by hand starts it too. */
static void test_fire_script(Oke *o, int slot)
{
    if (o->motion.s && o->motion.s->count[0x2a + slot] > 0 && o->motion.wscript != 0x2a + slot)
        oke_motion_start_weapon(&o->motion, 0x2a + slot);
}

static void fire_setup(Battle *b, int weapon, int ammo)
{
    memset(b, 0, sizeof *b);
    load("preset/lecture/oke_l00_1.bin", &b->oke[0].rec);
    load("preset/lecture/oke_l03_1.bin", &b->oke[1].rec);
    int32_t body = 1, w = weapon, a = ammo;
    memcpy(b->oke[0].rec.hardware + 0x240, &body, sizeof body);
    memcpy(b->oke[0].rec.hardware + 0x258, &w, sizeof w);
    memcpy(b->oke[0].rec.hardware + 0x26c, &a, sizeof a);
    b->oke[1].side = 1;
    b->time_limit = 180.0f;
    drill_start(b, 1);
    for (int i = 0; i < 2; i++)
        b->oke[i].vm.speed = 0; /* no chips: the test drives the fire control */
}

static int live_shots(const Battle *b, int side)
{
    int n = 0;
    for (int i = 0; i < MAX_SHOTS; i++) /* the launcher's shells, not the bomblets they split into */
        n += b->shots[i].live && b->shots[i].owner == side && b->shots[i].bullet >= 0x14 && b->shots[i].bullet <= 0x16;
    return n;
}

/* --empty-event: a gun that shoots its last round reports its slot empty once
 * (FUN_08851d30 -> FUN_0883cd50 after FUN_0883a448's out flag), which the warning HUD
 * shows as "WPN n NoAMO"; a launcher reports when its last rounds are loaded. */
static int empty_event_test(int verbose)
{
    static Battle b;
    int bad = 0;
    const int weapons[2] = {1, 21}, ammo[2] = {3, 4};
    for (int k = 0; k < 2; k++) {
        fire_setup(&b, weapons[k], ammo[k]);
        Oke *o = &b.oke[0];
        o->firing = 0;
        o->burst_left = 10;
        o->armed = weapons[k] != 21;
        o->aiming = true;
        o->aim_mode = 2;
        o->target = 1;
        o->locked = true;
        test_fire_script(o, 0);
        int before_out = -1;
        for (int f = 0; f < 60 * 8; f++) {
            battle_sim_step(&b, DT);
            if (o->ammo[0] > 0 && o->ev_empty[0] != 0 && before_out < 0)
                before_out = f;
        }
        bool ok = o->ammo[0] == 0 && o->ev_empty[0] == 1 && before_out < 0;
        for (int i = 1; i < 5; i++)
            ok = ok && o->ev_empty[i] == 0;
        bad += !ok;
        if (verbose || !ok)
            printf("%s weapon %d with %d rounds: %d left, slot 1 reported empty %d time(s)%s\n", ok ? "  " : "FAIL",
                   weapons[k], ammo[k], o->ammo[0], o->ev_empty[0], before_out >= 0 ? " (before running out)" : "");
    }
    printf("empty event: %d failures\n", bad);
    return bad ? -1 : 1;
}

/* --fire-frames: the wait between a gun's shots runs on the game's 30 Hz battle
 * frames (FUN_0883a3e8 at each update of 2/60 s: a slot may shoot only when its wait
 * was already 0 as the frame began). Stepped at 1/60 s, as the port's display runs,
 * every gap must still be the game's: (frames until the wait reaches 0, + 1) / 30. */
static float game_gap(float wait)
{
    int n = 0;
    while (wait != 0.0f) {
        wait -= 1.0f / 30.0f;
        if (wait < 1e-5f)
            wait = 0.0f;
        n++;
    }
    return (float)(n + 1) / 30.0f;
}

static int fire_frames_test(int verbose)
{
    static Battle b;
    const int weapons[] = {1, 2, 3, 6, 9};
    int bad = 0, checked = 0;
    for (size_t k = 0; k < sizeof weapons / sizeof weapons[0]; k++) {
        fire_setup(&b, weapons[k], 200);
        Oke *o = &b.oke[0];
        o->firing = 0;
        o->burst_left = 1000;
        o->armed = true;
        o->aiming = true;
        o->aim_mode = 2;
        o->target = 1;
        o->locked = true;
        o->fire_setting = 1; /* no gun-raised gate (FUN_0884114c) */
        int ammo = o->ammo[0], shots = 0;
        float last = -1.0f, least = 1e9f, most = 0.0f;
        for (int f = 0; f < 60 * 10; f++) {
            battle_sim_step(&b, DT);
            if (o->ammo[0] < ammo) {
                if (last >= 0.0f) {
                    least = fminf(least, b.time - last);
                    most = fmaxf(most, b.time - last);
                }
                last = b.time;
                shots++;
            }
            ammo = o->ammo[0];
        }
        if (shots < 3)
            continue;
        checked++;
        float frames = (float)gamedata_word(0x003D1A34u + (uint32_t)weapons[k] * 20, 0);
        float rate = (float)gamedata_word(0x00410D84u + 1u * 0x68 + 0x2c, 100) / 100.0f;
        float set = 0.8f;
        uint32_t w = gamedata_word(0x003CD800u + 4u, 0);
        memcpy(&set, &w, sizeof set);
        float g = game_gap(frames * (1.0f / 30.0f) * rate * set);
        bool ok = fabsf(least - g) < 0.002f && fabsf(most - g) < 0.002f;
        bad += !ok;
        if (verbose || !ok)
            printf("%s weapon %d (%2.0f frames, body x%.2f, setting x%.2f): %d shots, gaps %.4f..%.4f s, game %.4f s\n",
                   ok ? "  " : "FAIL", weapons[k], frames, rate, set, shots, least, most, g);
    }
    if (checked < 3) {
        printf("FAIL fire frames: only %d weapons fired\n", checked);
        return -1;
    }
    printf("fire frames: %d weapons, %d failures\n", checked, bad);
    return bad ? -1 : 1;
}

static int launcher_test(int verbose)
{
    static Battle b;
    int bad = 0;
    fire_setup(&b, 21, 8);
    Oke *o = &b.oke[0];
    if (!o->motion.s || o->motion.s->count[0x2a] == 0) {
        printf("FAIL: body 1 has no weapon script 0x2A\n");
        return -1;
    }
    o->firing = 0;
    o->burst_left = 8;
    o->armed = false;
    o->aiming = true;
    o->aim_mode = 2;
    oke_motion_start_weapon(&o->motion, 0x2a); /* fire scripts play in the weapon layer */
    int volleys[8] = {0}, nv = 0, last = 0;
    for (int f = 0; f < 60 * 6 && nv < 8; f++) {
        battle_sim_step(&b, DT);
        int n = live_shots(&b, 0);
        if (n > last)
            volleys[nv++] = n - last;
        last = n;
    }
    bool ok = nv == 2 && volleys[0] == 4 && volleys[1] == 4 && o->ammo[0] == 0 && o->firing < 0;
    bad += !ok;
    if (verbose || !ok)
        printf("%s Napalm Rain x8 on body 1: %d volleys (%d, %d), ammo left %d\n", ok ? "  " : "FAIL", nv, volleys[0],
               volleys[1], o->ammo[0]);

    for (int setting = 0; setting < 2; setting++) {
        fire_setup(&b, 1, 50);
        o = &b.oke[0];
        o->firing = 0;
        o->burst_left = 3;
        o->armed = true;
        o->aiming = true;
        o->aim_mode = 2;
        o->fire_setting = setting;
        test_fire_script(o, 0);
        float first = -1.0f, raise_at = -1.0f;
        for (int f = 0; f < 60 * 4 && o->firing >= 0; f++) {
            int before = o->ammo[0];
            battle_sim_step(&b, DT);
            if (raise_at < 0.0f && o->gun_raise >= 1.0f)
                raise_at = b.time;
            if (first < 0.0f && o->ammo[0] < before)
                first = b.time;
        }
        bool early = first >= 0.0f && (raise_at < 0.0f || first < raise_at);
        ok = first >= 0.0f && (setting == 1 ? early : !early);
        bad += !ok;
        if (verbose || !ok)
            printf("%s Tungsten Shell, fire setting %d: first round at %.3f s, gun up at %.3f s\n", ok ? "  " : "FAIL",
                   setting, first, raise_at);
    }
    return bad ? -1 : 1;
}

/* --shell-gravity: a launcher shell (Napalm Rain, bullet 0x14) lobs onto its target
 * (FUN_08811940: base speed along the aim plus 0.5 x +0x30 x the flight time up) and
 * falls by +0x30 a second (FUN_088125e0). On a stage of gravity kind 2 the bullet
 * gravity scale (15) makes it fall 15 times faster, but the lob isn't scaled. */
static int shell_flight(Battle *b, float scale, float *peak_rise, float *miss, int *bad_steps, float *fall)
{
    fire_setup(b, 21, 4);
    b->bullet_gravity = scale;
    Oke *o = &b->oke[0];
    const Oke *e = &b->oke[1];
    o->firing = 0;
    o->burst_left = 4;
    o->armed = false;
    o->aiming = true;
    o->aim_mode = 2;
    oke_motion_start_weapon(&o->motion, 0x2a);
    int k = -1;
    float z0 = 0.0f, top = -1e9f;
    Shot last = {0};
    *bad_steps = 0;
    *miss = 1e9f;
    *fall = 0.0f;
    for (int f = 0; f < 60 * 12; f++) {
        battle_sim_step(b, DT);
        if (k < 0) {
            for (int i = 0; i < MAX_SHOTS; i++)
                if (b->shots[i].live && b->shots[i].owner == 0 && b->shots[i].bullet == 0x14) {
                    k = i;
                    z0 = b->shots[i].z;
                    *fall = b->shots[i].fall;
                    break;
                }
            if (k >= 0)
                last = b->shots[k];
            continue;
        }
        const Shot *s = &b->shots[k];
        if (!s->live || s->serial != last.serial) { /* (its bomblets may take its slot) */
            /* where it ended: the last place seen, against the target's centre, unless
             * it came down through the aim point's height (the target's BODYBONE
             * boxes, FUN_0883e2c4) on the way: then where it did */
            if (*miss > 1e8f)
                *miss = hypotf(last.x - e->x, last.y - e->y);
            break;
        }
        float tp[3];
        if (*miss > 1e8f && s->vz < 0.0f && battle_aim_point(b, 1, -1, tp) && last.z >= tp[1] && s->z < tp[1])
            *miss = hypotf(s->x - e->x, s->y - e->y);
        /* once a game frame (1/30 s); still on the other 60 Hz step */
        float fd = s->age - last.age;
        if (fabsf(s->vz - (last.vz - s->fall * fd)) > 1e-3f || (fd > 1e-6f && fabsf(fd - 1.0f / 30.0f) > 1e-5f))
            (*bad_steps)++;
        top = fmaxf(top, s->z);
        last = *s;
    }
    *peak_rise = top - z0;
    return k;
}

static int shell_gravity_test(int verbose)
{
    static Battle b;
    int bad = 0, bad_steps;
    float rise, miss, fall;
    int k = shell_flight(&b, 1.0f, &rise, &miss, &bad_steps, &fall);
    float dist = hypotf(b.oke[1].x - b.oke[0].x, b.oke[1].y - b.oke[0].y);
    /* the shells leave turned off the aim by up to 8 degrees (their cone, FUN_08810cd8) */
    float cone = dist * sinf(8.0f * 3.14159265f / 180.0f);
    bool ok = k >= 0 && fall > 48.0f && fall < 50.0f && bad_steps == 0 && rise > 2.0f && miss < 12.0f + cone;
    bad += !ok;
    if (verbose || !ok)
        printf("%s Napalm Rain shell, scale 1: fall %.1f/s^2, rises %.1f, comes down %.1f from the target %.0f away, "
               "%d bad steps\n",
               ok ? "  " : "FAIL", fall, rise, miss, dist, bad_steps);
    k = shell_flight(&b, 15.0f, &rise, &miss, &bad_steps, &fall);
    ok = k >= 0 && fall > 700.0f && fall < 770.0f && bad_steps == 0 && miss > 12.0f + cone;
    bad += !ok;
    if (verbose || !ok)
        printf("%s Napalm Rain shell, scale 15: fall %.1f/s^2, rises %.1f, ends %.1f from the target, %d bad steps\n",
               ok ? "  " : "FAIL", fall, rise, miss, bad_steps);
    return bad ? -1 : 1;
}

/* ---- Splitting bullets (--split) ----
 * The bullet table at 0x08c69c74 is finished at start-up (FUN_08814920, run by
 * gamedata.c): Odin's missile (weapon 44, bullet 43) turns at 2.618 rad/s and its
 * children (bullet 66) leave in a cone of up to 90 degrees. The bullet update
 * (FUN_088125e0) splits Odin's missile (FUN_08811580) once an OKE of its target's
 * team is within 50 across the ground and 45 degrees of its heading, or after its
 * split time (cut short of the ground along its flight, so about 50-80 out here):
 * 10 children, each homing on the target. A Napalm Rain shell (bullet
 * 0x14, split row word 6 = 1) splits where it meets the ground into 4 bomblets
 * (bullet 52) thrown 75-85 degrees off the ground's up, and plays the fire
 * billboard (effect 0x31) there; the bomblets play it too where they land. */
static float angle_deg(const float a[3], const float c[3])
{
    float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lc = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (la < 1e-6f || lc < 1e-6f)
        return 0.0f;
    float d = (a[0] * c[0] + a[1] * c[1] + a[2] * c[2]) / (la * lc);
    return acosf(d > 1.0f ? 1.0f : d < -1.0f ? -1.0f : d) * 180.0f / 3.14159265f;
}

typedef struct SplitSeen {
    int parents, children, child_hits_target, fire_fx;
    float parent_dir[3], parent_at[3], target_dist, min_angle, max_angle;
} SplitSeen;

/* Fires `weapon` from OKE 0 at OKE 1 and watches the bullets `parent` and `child`
 * for 8 seconds. For a child, the angle is measured off the parent's last flight
 * (`off_up`: off straight up instead). */
static void watch_split(Battle *b, int weapon, int ammo, int parent, int child, bool off_up, int mode, SplitSeen *w)
{
    fire_setup(b, weapon, ammo);
    Oke *o = &b->oke[0];
    o->firing = 0;
    o->burst_left = 1;
    o->armed = !(weapon >= 21 && weapon <= 23);
    o->aiming = true;
    o->aim_mode = mode;
    o->target = 1; /* a Search chip's find (+0x9f74): every shot takes it */
    o->locked = true;
    test_fire_script(o, 0);
    memset(w, 0, sizeof *w);
    w->min_angle = 1e9f;
    static uint32_t seen[MAX_SHOTS];
    memset(seen, 0, sizeof seen);
    static Shot last[MAX_SHOTS];
    memset(last, 0, sizeof last);
    bool fx_seen[MAX_FX] = {0};
    int hp0 = b->oke[1].hp;
    for (int f = 0; f < 60 * 8; f++) {
        battle_sim_step(b, DT);
        for (int i = 0; i < MAX_SHOTS; i++) {
            const Shot *s = &b->shots[i];
            if (last[i].live && last[i].bullet == parent && (!s->live || s->serial != last[i].serial)) {
                /* the parent ended: where and which way it was going */
                w->parent_dir[0] = last[i].vx;
                w->parent_dir[1] = last[i].vz;
                w->parent_dir[2] = last[i].vy;
                w->parent_at[0] = last[i].x;
                w->parent_at[1] = last[i].z;
                w->parent_at[2] = last[i].y;
                w->target_dist = hypotf(last[i].x - b->oke[1].x, last[i].y - b->oke[1].y);
            }
            if (s->live && s->serial != seen[i]) {
                seen[i] = s->serial;
                if (s->bullet == parent)
                    w->parents++;
                if (s->bullet == child) {
                    w->children++;
                    float v[3] = {s->vx, s->vz, s->vy}, up[3] = {0.0f, 1.0f, 0.0f};
                    float a = angle_deg(v, off_up ? up : w->parent_dir);
                    w->min_angle = fminf(w->min_angle, a);
                    w->max_angle = fmaxf(w->max_angle, a);
                    w->child_hits_target += s->target == 1;
                }
            }
            last[i] = *s;
        }
        for (int k = 0; k < MAX_FX; k++) {
            const BattleFx *x = &b->fx[k];
            if (x->live && !fx_seen[k] && x->effect == 0x31)
                w->fire_fx++;
            fx_seen[k] = x->live;
        }
    }
    w->target_dist = w->parents ? w->target_dist : -1.0f;
    (void)hp0;
}

static int split_test(int verbose)
{
    static Battle b;
    int bad = 0;
    uint32_t turn_bits = gamedata_word(0x00465C74u + 43u * 0x34u + 0x20u, 0);
    float turn;
    memcpy(&turn, &turn_bits, sizeof turn);
    bool ok = turn > 2.61f && turn < 2.63f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s bullet table after FUN_08814920: Odin's missile turns %.3f rad/s\n", ok ? "  " : "FAIL", turn);

    SplitSeen w;
    watch_split(&b, 44, 1, 43, 66, false, 2, &w);
    int hp_left = b.oke[1].hp;
    ok = w.parents == 1 && w.children == 10 && w.child_hits_target == 10 && w.max_angle < 96.0f &&
         w.target_dist > 0.0f && w.target_dist < 80.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s Odin: %d missile, split %.1f from the target into %d children aimed at it %d times, "
               "%.1f-%.1f degrees off its flight; target HP now %d\n",
               ok ? "  " : "FAIL", w.parents, w.target_dist, w.children, w.child_hits_target, w.min_angle, w.max_angle,
               hp_left);

    /* the same with Shoot Reticle (sight mode 1): the missile still takes the
     * searched target, so it splits near it rather than at a hill */
    watch_split(&b, 44, 1, 43, 66, false, 1, &w);
    ok = w.parents == 1 && w.children == 10 && w.child_hits_target == 10 && w.target_dist > 0.0f &&
         w.target_dist < 80.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s Odin by Shoot Reticle: split %.1f from the target, %d children, %d aimed at it\n", ok ? "  " : "FAIL",
               w.target_dist, w.children, w.child_hits_target);

    watch_split(&b, 21, 1, 0x14, 52, true, 2, &w);
    ok = w.parents == 1 && w.children == 4 && w.min_angle > 74.0f && w.max_angle < 86.0f && w.fire_fx >= 5;
    bad += !ok;
    if (verbose || !ok)
        printf("%s Napalm Rain: %d shell, %d bomblets %.1f-%.1f degrees off up, %d fire billboards\n",
               ok ? "  " : "FAIL", w.parents, w.children, w.min_angle, w.max_angle, w.fire_fx);
    return bad ? -1 : 1;
}

/* ---- Uphill aim (--uphill) ----
 * The gun sight (+0xb470) has a pitch as well as a yaw (FUN_0883baa4 takes both
 * angles to the target's 3D point, FUN_0884a1c8 eases both, FUN_0884a4d8 puts the
 * mark +0x70 along them), so a Shoot Reticle shot at a target up a slope rises to it. */
static float g_slope_x0, g_slope_x1;
static float slope_ground(void *user, float x, float y)
{
    (void)user;
    (void)y;
    float t = (x - g_slope_x0) / (g_slope_x1 - g_slope_x0);
    return 60.0f * (t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t);
}

/* FUN_088509bc / FUN_0884a4d8: a mount that can't pitch to the sight's point (its
 * pitch on a limit) holds the sight's pitch (+0x4, +0x20), and the mark keeps that
 * pitch at the sight's distance while the sight itself turns on. PPSSPP (Windows,
 * 2026-12-21, Avalanche at a flyer from bodies 7 and 16, whose slot 2 points
 * backwards): when the point rose, the mark ran out along the held pitch (body 16:
 * up 16.4 -> 25.5 while it went 50 further away in 4 frames); the port's climbed
 * straight up. Body 31's slot 2 faces forwards and follows the sight (until the
 * point passes its own pitch limit). */
static void sw_setup(Battle *b, int body, int slot, int weapon, int ammo);
static int held_pitch_case(int verbose)
{
    static Battle b;
    int bad = 0;
    for (int body = 7; body != 0; body = body == 7 ? 31 : 0) {
        sw_setup(&b, body, 2, 54, 12);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        float hd = o->heading * 0.017453292f;
        e->x = o->x + sinf(hd) * 80.0f;
        e->y = o->y - cosf(hd) * 80.0f;
        o->target = 1;
        o->locked = true;
        int r1 = o->base.ops->start_reticle(&o->base, 2);
        int r2 = o->base.ops->shoot_reticle(&o->base, 3, 2, 1, 0);
        bool held_low = false;
        for (int f = 0; f < 60 * 2; f++) {
            e->motion.h = 15.0f;
            battle_sim_step(&b, DT);
        }
        held_low = o->pitch_held;
        float p_low = o->sight_pitch, hp = o->held_pitch;
        float top = -1e9f;
        for (int f = 0; f < 60; f++) {
            e->motion.h = 90.0f; /* the point jumps up */
            battle_sim_step(&b, DT);
            top = fmaxf(top, o->mark_z);
        }
        bool ok;
        if (body == 7)
            ok = r1 == 0 && r2 == 0 && held_low && o->pitch_held && fabsf(o->held_pitch - hp) < 1e-4f &&
                 o->sight_pitch > hp + 20.0f && top < 40.0f;
        else
            ok = r1 == 0 && r2 == 0 && !held_low && top > 60.0f; /* up to its own limit, then held too */
        bad += !ok;
        if (verbose || !ok)
            printf("%s held sight pitch, body %d slot 2: held %s then %s, sight pitch %.1f -> %.1f, held %.1f, mark's top "
                   "%.1f (target raised to 90)\n",
                   ok ? "  " : "FAIL", body, held_low ? "yes" : "no", o->pitch_held ? "yes" : "no", p_low,
                   o->sight_pitch, o->held_pitch, top);
    }
    return bad;
}

static int uphill_test(int verbose)
{
    static Battle b;
    int bad = 0;
    /* Ferdiad (31): its gun's mount (bone 15) pitches -60..80 degrees; a gun shot
     * leaves along its mount (FUN_08851d30), so only a mount that aims can shoot up */
    fire_setup(&b, 1, 50);
    {
        int32_t body = 31;
        memcpy(b.oke[0].rec.hardware + 0x240, &body, sizeof body);
        drill_start(&b, 1);
        b.oke[0].vm.speed = b.oke[1].vm.speed = 0;
    }
    Oke *o = &b.oke[0], *e = &b.oke[1];
    /* the enemy 150 to the east, 60 higher */
    e->x = o->x + 150.0f;
    e->y = o->y;
    o->heading = 90.0f;
    g_slope_x0 = o->x + 20.0f;
    g_slope_x1 = e->x - 20.0f;
    b.ground = slope_ground;
    o->target = 1;
    o->locked = true;
    /* Start Reticle: the mounts come up and aim at the mark (FUN_088509bc); a gun's
     * shot leaves along its mount (FUN_08851d30), so the barrel must point up */
    o->base.ops->start_reticle(&o->base, 0);
    o->aiming = true;
    o->aim_mode = 1;
    for (int f = 0; f < 60; f++) /* let the sight settle, nothing fired */
        battle_sim_step(&b, DT);
    float pitch = o->sight_pitch, mz = o->mark_z;
    /* Shoot Reticle, fire setting 2 (no spread), one round */
    int res = o->base.ops->shoot_reticle(&o->base, 0, 2, 1, 0);
    float rise = -1e9f;
    for (int f = 0; f < 90 && rise == -1e9f; f++) {
        battle_sim_step(&b, DT);
        for (int i = 0; i < MAX_SHOTS; i++)
            if (b.shots[i].live && b.shots[i].owner == 0) {
                float hs = hypotf(b.shots[i].vx, b.shots[i].vy);
                rise = atan2f(b.shots[i].vz, hs) * 180.0f / 3.14159265f;
                break;
            }
    }
    /* from the OKE's ground point the target (60 up, 150 away) is about 22 degrees up */
    bool ok = res == 0 && pitch > 20.0f && pitch < 40.0f && mz > 40.0f && rise > 15.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s uphill: chip %d, sight pitch %.1f deg, mark at height %.1f, shot rising %.1f deg\n", ok ? "  " : "FAIL",
               res, pitch, mz, rise);

    /* FUN_0884a1c8: the sight's pitch gains its momentum extra only while the YAW's
     * step of the same frame (+0x68) has the pitch step's sign; with the target
     * straight ahead the yaw doesn't turn, so each pitch step is exactly half the gap
     * to the goal (one frame ahead), at most the limit. PPSSPP (Avalanche at a
     * flyer, 2026-12-21): 15.25 -> 45.25 (the 30 limit) -> 57.91 -> 63.49, no extra. */
    fire_setup(&b, 1, 50);
    {
        int32_t body = 31;
        memcpy(b.oke[0].rec.hardware + 0x240, &body, sizeof body);
        drill_start(&b, 1);
        b.oke[0].vm.speed = b.oke[1].vm.speed = 0;
    }
    e->x = o->x + 40.0f;
    e->y = o->y;
    o->heading = 90.0f;
    g_slope_x0 = 1e9f; /* flat: slope_ground gives 0 before x0 */
    g_slope_x1 = 2e9f;
    b.ground = slope_ground;
    o->target = 1;
    o->locked = true;
    o->base.ops->start_reticle(&o->base, 0);
    o->aiming = true;
    o->aim_mode = 1;
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, DT);
    /* the target's ground jumps 60 up, 40 away: a climb past the 30 degree limit */
    g_slope_x0 = e->x - 10.0f;
    g_slope_x1 = e->x - 9.0f;
    int ticks = 0, wrong = 0;
    float first = 0.0f, worst = 0.0f, limit = o->aim_speed > 0.0f ? o->aim_speed : 30.0f;
    for (int f = 0; f < 20 && ticks < 5; f++) {
        float p0 = o->sight_pitch;
        battle_sim_step(&b, DT);
        if (o->sight_pitch == p0)
            continue;
        float half = (2.0f * o->pitch_goal - o->pitch_goal_prev - p0) * 0.5f;
        float want = p0 + (half > limit ? limit : half < -limit ? -limit : half);
        float d = fabsf(o->sight_pitch - want);
        if (ticks == 0)
            first = o->sight_pitch - p0;
        worst = d > worst ? d : worst;
        wrong += d > 1e-3f || o->sight_step != 0.0f;
        ticks++;
    }
    ok = ticks == 5 && wrong == 0 && first > 5.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s sight pitch without yaw turn: %d steps, %d with an extra (worst %.3f deg off half the gap), first %.2f deg (limit %.0f)\n",
               ok ? "  " : "FAIL", ticks, wrong, worst, first, limit);

    /* FUN_0883bf74 -> FUN_0883af30: Shoot Reticle naming a weapon the sight doesn't
     * hold sets the snap flag, so on the first sight frame the mark lands on the
     * target (FUN_0884a4d8) instead of easing in 20 a frame per axis. PPSSPP
     * (Windows, 2026-12-21, pad-held Shoot Reticle with Avalanche): the mark sits on
     * the flyer from the first frame. */
    fire_setup(&b, 1, 50);
    {
        int32_t body = 31;
        memcpy(b.oke[0].rec.hardware + 0x240, &body, sizeof body);
        drill_start(&b, 1);
        b.oke[0].vm.speed = b.oke[1].vm.speed = 0;
    }
    e->x = o->x + 150.0f;
    e->y = o->y;
    o->heading = 90.0f;
    g_slope_x0 = 1e9f;
    g_slope_x1 = 2e9f;
    o->target = 1;
    o->locked = true;
    float mx0 = o->mark_x, my0 = o->mark_y;
    int res2 = o->base.ops->start_reticle(&o->base, 0);
    int res3 = o->base.ops->shoot_reticle(&o->base, 1, 2, 1, 0);
    float off = -1.0f;
    for (int f = 0; f < 8 && off < 0.0f; f++) {
        battle_sim_step(&b, DT);
        if (o->mark_x != mx0 || o->mark_y != my0)
            off = hypotf(o->mark_x - e->x, o->mark_y - e->y);
    }
    ok = res2 == 0 && res3 == 0 && off >= 0.0f && off < 3.0f && hypotf(mx0 - e->x, my0 - e->y) > 40.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s fire chip snap: mark %.1f from the target on its first move (started %.1f away)\n", ok ? "  " : "FAIL", off,
               hypotf(mx0 - e->x, my0 - e->y));
    bad += held_pitch_case(verbose);
    return bad ? -1 : 1;
}

/* ---- Energy (--energy) ----
 * CBattleOke +8: spent every 30 Hz frame by the scripts playing (0x08bd1870), by each
 * push / turn command and by running options (FUN_088414b8); given back by Regeneration
 * Armor (8 a second) and the Extra Energy Tank. At 0 the OKE drops to its idle script
 * and stays put; when every OKE standing is at 0 the battle ends. */
static int energy_test(int verbose)
{
    static Battle b;
    int bad = 0;
    fire_setup(&b, 1, 50); /* a gun in slot 1: Start Reticle readies only a fitted weapon */
    Oke *o = &b.oke[0];
    float e0 = o->energy;
    for (int f = 0; f < 60 * 10; f++)
        battle_sim_step(&b, DT);
    float idle = (e0 - o->energy) / 10.0f; /* 0.01 a frame x 30 x the factors */
    bool ok = e0 > 0.0f && e0 == o->energy_max && idle > 0.1f && idle < 1.5f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s idle: %.0f at the start, %.2f a second\n", ok ? "  " : "FAIL", e0, idle);

    /* A readied weapon holds its aiming pose (script 0x2f + slot, 0.1 a frame). */
    o->readied = 0;
    float er = o->energy;
    for (int f = 0; f < 60 * 10; f++)
        battle_sim_step(&b, DT);
    float ready = (er - o->energy) / 10.0f;
    o->readied = -1;
    oke_motion_clear_weapon(&o->motion); /* put away (FUN_0883b1d0 -> FUN_088434a8) */
    ok = ready > idle * 8.0f && ready < idle * 14.0f; /* (0.01 + 0.1) / 0.01 = 11 */
    bad += !ok;
    if (verbose || !ok)
        printf("%s weapon readied: %.2f a second (idle %.2f)\n", ok ? "  " : "FAIL", ready, idle);

    float e1 = o->energy;
    oke_motion_start(&o->motion, 1); /* walk forward */
    for (int f = 0; f < 60 * 3; f++) {
        battle_sim_step(&b, DT);
        if (o->motion.script != 1)
            oke_motion_start(&o->motion, 1);
    }
    float walk = (e1 - o->energy) / 3.0f;
    ok = walk > idle * 3.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s walking: %.2f a second (idle %.2f)\n", ok ? "  " : "FAIL", walk, idle);

    o->energy = 0.5f;
    for (int f = 0; f < 60; f++) {
        if (o->motion.script != 1)
            oke_motion_start(&o->motion, 1);
        battle_sim_step(&b, DT);
    }
    float x = o->x, y = o->y;
    for (int f = 0; f < 60 * 2; f++) {
        oke_motion_start(&o->motion, 1);
        battle_sim_step(&b, DT);
    }
    float moved = hypotf(o->x - x, o->y - y);
    ok = o->energy == 0.0f && o->motion.script == 0 && moved < 1.0f && b.result < 0;
    bad += !ok;
    if (verbose || !ok)
        printf("%s out of energy: energy %.2f, script 0x%02x, moved %.2f in 2 s while asked to walk\n",
               ok ? "  " : "FAIL", o->energy, o->motion.script, moved);

    /* CBattleScene FUN_088689c8: the battle is over at once, but it ends 2 s later
     * (+0xd4b8c > 2, FUN_08864c64) */
    b.oke[1].energy = 0.0f;
    battle_sim_step(&b, DT);
    int early = b.result;
    float t0 = b.time;
    while (b.result < 0 && b.time < t0 + 3.0f)
        battle_sim_step(&b, DT);
    ok = early < 0 && b.result >= 0 && b.time - t0 > 1.9f && b.time - t0 < 2.2f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s both out of energy: result %d at %.1f s (2 s after, first step %d)\n", ok ? "  " : "FAIL", b.result, b.time, early);

    fire_setup(&b, 0, 0);
    o = &b.oke[0];
    o->armour_type = 7; /* Regeneration Armor */
    o->energy = o->energy_max - 200.0f;
    float r0 = o->energy;
    for (int f = 0; f < 60 * 5; f++)
        battle_sim_step(&b, DT);
    float gain = o->energy - r0;
    ok = gain > 8.0f * 4.0f - idle * 5.0f - 1.0f && gain < 8.0f * 5.0f + 1.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s Regeneration Armor: %+.1f in 5 s\n", ok ? "  " : "FAIL", gain);

    /* arena fights: never below 0 or above the start */
    int odd = 0;
    for (int i = 1; i <= 10; i++) {
        char a[48], t[48];
        snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
        snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", i + 10);
        memset(&b, 0, sizeof b);
        if (!load(a, &b.oke[0].rec) || !load(t, &b.oke[1].rec))
            continue;
        drill_start(&b, 1);
        for (int f = 0; b.result < 0 && f < 60 * 120; f++) {
            battle_sim_step(&b, DT);
            for (int k = 0; k < 2; k++)
                odd += b.oke[k].energy < 0.0f || b.oke[k].energy > b.oke[k].energy_max + 0.01f;
        }
        if (verbose)
            printf("   %s vs %s: %.0f s, energy left %.0f / %.0f and %.0f / %.0f\n", a, t, b.time, b.oke[0].energy,
                   b.oke[0].energy_max, b.oke[1].energy, b.oke[1].energy_max);
    }
    ok = odd == 0;
    bad += !ok;
    if (!ok)
        printf("FAIL energy out of range in %d frames\n", odd);
    return bad ? -1 : 1;
}

/* ---- Aim lean (--aim) ----
 * A readied weapon holds its aim script 0x2f + slot in the weapon layer: the pose's
 * FLAG lines leave the legs out, so only the upper body leans into the aim while the
 * main layer goes on (COkeMotion::Animate, FUN_08a6cd6c). Putting it away drops the
 * layer (FUN_088434a8). */
static float quat_gap(const float a[4], const float b[4])
{
    float d = fabsf(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]);
    return 1.0f - (d > 1.0f ? 1.0f : d);
}

static int aim_test(int verbose)
{
    static Battle b;
    int bad = 0;
    /* every body: its first aim script's pose leaves some bones out */
    int bodies = 0, masked = 0;
    for (int id = 0; id <= OKE_ID_MAX; id++) {
        const OkeScripts *sc = oke_scripts_get(id);
        if (!sc || sc->count[0x2f] == 0)
            continue;
        bodies++;
        int pose = sc->cmds[sc->first[0x2f]].cmd;
        masked += pose >= 0 && pose < sc->n_poses && sc->pose_skip[pose] != 0;
    }
    bool ok = bodies > 0 && masked == bodies;
    bad += !ok;
    if (verbose || !ok)
        printf("%s aim poses with FLAG bones: %d of %d bodies\n", ok ? "  " : "FAIL", masked, bodies);

    fire_setup(&b, 1, 50); /* a gun in slot 1 */
    Oke *o = &b.oke[0];
    const OkeScripts *sc = o->motion.s;
    if (!sc || sc->count[0x2f] == 0) {
        printf("FAIL: body 1 has no aim script 0x2F\n");
        return -1;
    }
    int pose = sc->cmds[sc->first[0x2f]].cmd;
    uint32_t skip = sc->pose_skip[pose];
    for (int f = 0; f < 30; f++)
        battle_sim_step(&b, DT);
    OkeSkel idle = o->motion.cur, aim;
    oke_skel_pose(sc, pose, &aim);

    o->readied = 0;
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, DT);
    float lean = 0.0f, legs = 0.0f;
    for (int k = 0; k < sc->n_bones; k++) {
        if (skip & (1u << k))
            legs = fmaxf(legs, quat_gap(o->motion.cur.q[k], idle.q[k]));
        else
            lean = fmaxf(lean, quat_gap(o->motion.cur.q[k], aim.q[k]));
    }
    float moved = 0.0f;
    for (int k = 0; k < sc->n_bones; k++)
        if (!(skip & (1u << k)))
            moved = fmaxf(moved, quat_gap(o->motion.cur.q[k], idle.q[k]));
    ok = o->motion.wlayer && o->motion.wscript == 0x2f && lean < 1e-4f && legs < 1e-4f && moved > 1e-3f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s readied: layer %d script 0x%02x pose %d (skip %08x), aim bones off the pose %.5f, "
               "moved %.4f; left-out bones off idle %.5f\n",
               ok ? "  " : "FAIL", o->motion.wlayer, o->motion.wscript, pose, skip, lean, moved, legs);

    /* walking with it readied: the legs walk, the aim bones stay on the aim pose */
    float legs_walk = 0.0f, lean_walk = 0.0f;
    for (int f = 0; f < 60; f++) {
        if (o->motion.script != 1)
            oke_motion_start(&o->motion, 1);
        battle_sim_step(&b, DT);
        for (int k = 0; k < sc->n_bones; k++) {
            if (skip & (1u << k))
                legs_walk = fmaxf(legs_walk, quat_gap(o->motion.cur.q[k], idle.q[k]));
            else
                lean_walk = fmaxf(lean_walk, quat_gap(o->motion.cur.q[k], aim.q[k]));
        }
    }
    ok = legs_walk > 1e-3f && lean_walk < 1e-4f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s walking readied: legs off idle %.4f, aim bones off the pose %.5f\n", ok ? "  " : "FAIL",
               legs_walk, lean_walk);
    oke_motion_stop(&o->motion);

    /* put away: the layer goes off and the idle script blends the arms back */
    o->readied = -1;
    oke_motion_clear_weapon(&o->motion);
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, DT);
    float back = 0.0f;
    for (int k = 0; k < sc->n_bones; k++)
        back = fmaxf(back, quat_gap(o->motion.cur.q[k], idle.q[k]));
    ok = !o->motion.wlayer && back < 1e-4f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s put away: layer %d, bones off idle %.5f\n", ok ? "  " : "FAIL", o->motion.wlayer, back);
    return bad ? -1 : 1;
}

/* ---- Walk and shoot (--walk-fire) ----
 * The fire scripts (0x2a-0x2e) are type 1 in 0x08bd693c, so SetScript plays them in
 * the weapon layer (FUN_0883ed94 -> FUN_088433cc) while a Move's walk goes on in the
 * main layer: the OKE walks and fires at once, and each frame pays for both scripts
 * (FUN_088410ac). A Move asked for while the fire script plays doesn't drop it; a
 * type 2 script (an attack) does. */
static int walk_fire_test(int verbose)
{
    static Battle b;
    int bad = 0;
    fire_setup(&b, 1, 50); /* Tungsten Shell in slot 1 */
    Oke *o = &b.oke[0];
    const PgChipTargetOps *ops = o->base.ops;
    if (!o->motion.s || o->motion.s->count[0x2a] == 0) {
        printf("FAIL: body 1 has no fire script 0x2A\n");
        return -1;
    }
    o->readied = 0;
    for (int f = 0; f < 30; f++)
        battle_sim_step(&b, DT);

    /* walking only: energy a second */
    float e0 = o->energy, wx0 = o->x, wy0 = o->y;
    for (int f = 0; f < 60 * 2; f++) {
        ops->move(&o->base, 2, 0);
        battle_sim_step(&b, DT);
        if (f == 59) {
            wx0 = o->x;
            wy0 = o->y;
        }
    }
    float walk_cost = (e0 - o->energy) / 2.0f;
    float walk_speed = hypotf(o->x - wx0, o->y - wy0); /* the second second, units/s */

    /* walk, then fire: the walk keeps playing, the fire script plays on top */
    float x0 = o->x, y0 = o->y;
    int ammo0 = o->ammo[0], fire_res = -1, walk_frames = 0, fire_frames = 0, frames = 0;
    float e1 = o->energy;
    for (int f = 0; f < 60 * 3; f++) {
        ops->move(&o->base, 2, 0); /* a held Move every pass */
        int r = ops->firing_direction(&o->base, 0, 0, 1, 3, 1);
        if (f == 0)
            fire_res = r;
        battle_sim_step(&b, DT);
        frames++;
        walk_frames += o->motion.script == 1;
        fire_frames += o->motion.wscript >= 0x2a && o->motion.wscript <= 0x2e;
    }
    float both_cost = (o->energy < e1 ? e1 - o->energy : 0.0f) / 3.0f;
    float moved = hypotf(o->x - x0, o->y - y0);
    int fired = ammo0 - o->ammo[0];
    bool ok = fire_res == 0 && walk_frames > frames * 9 / 10 && fire_frames > 0 && fired >= 3 && moved > 10.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s walk + fire: walk script on %d of %d frames, fire script on %d, %d rounds, moved %.1f (%.1f a second; "
               "walking alone %.1f)\n",
               ok ? "  " : "FAIL", walk_frames, frames, fire_frames, fired, moved, moved / 3.0f, walk_speed);
    ok = both_cost > walk_cost * 1.2f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s energy: walking %.2f a second, walking and firing %.2f\n", ok ? "  " : "FAIL", walk_cost, both_cost);

    /* Halt movement (1) stops the walk; the weapon layer plays on */
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, DT);
    ops->firing_direction(&o->base, 0, 0, 1, 2, 1);
    ops->move(&o->base, 2, 0);
    battle_sim_step(&b, DT);
    ops->halt_action(&o->base, 1);
    battle_sim_step(&b, DT);
    ok = o->motion.script == 0 && o->motion.wscript == 0x2a;
    bad += !ok;
    if (verbose || !ok)
        printf("%s halt movement: main script 0x%02x, weapon layer 0x%02x\n", ok ? "  " : "FAIL", o->motion.script,
               o->motion.wscript);

    /* an attack (type 2) drops the weapon layer */
    for (int f = 0; f < 60 * 2; f++)
        battle_sim_step(&b, DT);
    ops->firing_direction(&o->base, 0, 0, 1, 2, 1);
    int before = o->motion.wscript;
    ops->attack(&o->base, 0);
    ok = before == 0x2a && (o->motion.script < 0x22 || o->motion.script > 0x24 || o->motion.wscript == -1);
    bad += !ok;
    if (verbose || !ok)
        printf("%s attack: main script 0x%02x, weapon layer 0x%02x -> 0x%02x\n", ok ? "  " : "FAIL",
               o->motion.script, before, o->motion.wscript);
    return bad ? -1 : 1;
}

/* ---- Gun aiming (--gun-aim) ----
 * CBattleOke::UpdateTurret (FUN_088509bc) turns the readied weapon's mount bone to
 * point at the target, through COkeMotion's ext pose. The Agrios' aim pose raises
 * its gun arm and leaves the gun bone (15) out, so without the aiming the gun points
 * up; with it the barrel (the bone's +z, its WEAPON2 muzzle is along +z) points at a
 * target straight ahead. */
static int gun_aim_test(int verbose)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    load("preset/lecture/oke_l00_1.bin", &b.oke[0].rec); /* the Agrios, body 31 */
    load("preset/lecture/oke_l03_1.bin", &b.oke[1].rec);
    b.oke[1].side = 1;
    b.time_limit = 180.0f;
    drill_start(&b, 1);
    for (int i = 0; i < 2; i++)
        b.oke[i].vm.speed = 0;
    Oke *o = &b.oke[0];
    const OkeScripts *sc = o->motion.s;
    if (!sc || sc->mount_bone[0] < 0) {
        printf("FAIL: the Agrios has no weapon mount 1\n");
        return -1;
    }
    int bone = sc->mount_bone[0];
    const PgChipTargetOps *ops = o->base.ops;
    float worst_up = 0.0f, best = 180.0f;
    int bad = 0;
    for (int f = 0; f < 60 * 3; f++) {
        o->readied = 0;
        ops->firing_direction(&o->base, 0, 0, 1, 1, 1); /* straight ahead */
        battle_sim_step(&b, DT);
        float fr[12];
        if (f > 60 && oke_skel_frame(sc, &o->motion.cur, bone, fr)) {
            float z[3] = {fr[6], fr[7], fr[8]};
            float off = acosf(fminf(1.0f, fmaxf(-1.0f, z[2]))) * 57.29578f; /* from the body's +z */
            best = fminf(best, off);
            worst_up = fmaxf(worst_up, off);
        }
    }
    bool ok = o->aim_w >= 1.0f && worst_up < 20.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s aiming ahead: weight %.2f, barrel %.1f..%.1f degrees off the target's direction\n",
               ok ? "  " : "FAIL", o->aim_w, best, worst_up);
    /* weapon 2 (mount bone 16) sits on weapon 1's gun (bone 15) and can't turn
     * itself: its WEAPON2 line's second number names bone 15, which the game aims
     * (+0x9794), so the gun still points at the target and not up the raised arm */
    int bone2 = sc->mount_bone[1];
    if (bone2 >= 0 && sc->mount_aim[1] != bone2) {
        static Battle b2;
        memset(&b2, 0, sizeof b2);
        load("preset/lecture/oke_l00_1.bin", &b2.oke[0].rec);
        load("preset/lecture/oke_l03_1.bin", &b2.oke[1].rec);
        int32_t w = 11, a = 10; /* Particle Explosive in weapon 2 */
        memcpy(b2.oke[0].rec.hardware + 0x258 + 4, &w, sizeof w);
        memcpy(b2.oke[0].rec.hardware + 0x26c + 4, &a, sizeof a);
        b2.oke[1].side = 1;
        b2.time_limit = 180.0f;
        drill_start(&b2, 1);
        for (int i = 0; i < 2; i++)
            b2.oke[i].vm.speed = 0;
        Oke *o2 = &b2.oke[0];
        float worst2 = 0.0f;
        for (int f = 0; f < 60 * 3; f++) {
            o2->readied = 1;
            o2->base.ops->firing_direction(&o2->base, 2, 0, 1, 1, 1);
            battle_sim_step(&b2, DT);
            float fr[12];
            if (f > 60 && oke_skel_frame(sc, &o2->motion.cur, bone2, fr))
                worst2 = fmaxf(worst2, acosf(fminf(1.0f, fmaxf(-1.0f, fr[8]))) * 57.29578f);
        }
        ok = sc->mount_aim[1] == 15 && worst2 < 20.0f;
        bad += !ok;
        if (verbose || !ok)
            printf("%s weapon 2 (aim bone %d): barrel at most %.1f degrees off the target's direction\n",
                   ok ? "  " : "FAIL", sc->mount_aim[1], worst2);
    } else {
        bad++;
        printf("FAIL: the Agrios' weapon 2 has no separate aim bone\n");
    }
    /* put away: the aiming turns go off at the next game frame (FUN_088509bc runs
     * once a 30 Hz frame, in the sight part: two 1/60 s steps) */
    o->readied = -1;
    o->aiming = false;
    o->firing = -1;
    battle_sim_step(&b, DT);
    battle_sim_step(&b, DT);
    ok = o->motion.ext_w[bone] == 0.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s put away: gun bone weight %.2f\n", ok ? "  " : "FAIL", o->motion.ext_w[bone]);
    return bad ? -1 : 1;
}

/* ---- Aerial mines (--avalanche) ----
 * Avalanche (weapon 54) launches dispenser 5, an aerial mine (+0x18 = 14,
 * CBattleDispenser::Update FUN_088167a8): it flies out, climbs 30-50 over the
 * muzzle and hovers; with a FLYING enemy (move type 4: the search FUN_088151f8 is
 * called with 4) within 50 it takes the enemy's bone 0 height (at least 15 over
 * the ground), and once the enemy stands within 35 and 8 of its height it fires 12
 * of bullet 73 at it in one volley (effect 0x20), then ends (effect 0x22). Over a
 * walking OKE it just hovers at its own height. */
static float ground_at_test(const Battle *b, float x, float y)
{
    return b->ground ? b->ground(b->ground_user, x, y) : 0.0f;
}

/* On a stage of gravity kind 2 (FUN_0885fcd4) the aerial mine doesn't climb: each
 * frame it gains (1 - 9.8) / 30 a frame of upward speed, moves, and blows up where
 * it meets the ground (its effect +4 and sound +8, 2 pieces, ended). */
static int log_sound_count;
static void avalanche_sound(void *user, int se, int oke, float x, float y)
{
    (void)oke, (void)user, (void)x, (void)y;
    if (se == (int)gamedata_word(0x003C78DCu + 5u * 0x34u + 8u, 0xFFFFFFFFu))
        log_sound_count++;
}

static int avalanche_heavy_gravity(int verbose)
{
    static Battle b;
    fire_setup(&b, 54, 1);
    b.gravity_kind2 = true;
    b.sound = avalanche_sound;
    log_sound_count = 0;
    Oke *o = &b.oke[0], *e = &b.oke[1];
    o->heading = 90.0f;
    e->x = o->x + 60.0f;
    e->y = o->y;
    o->target = 1;
    o->locked = true;
    o->readied = 0;
    o->aiming = true;
    o->aim_mode = 2;
    o->firing = 0;
    o->burst_left = 1;
    o->armed = true;
    o->gun_raise = 1.0f;
    test_fire_script(o, 0);
    int mine = -1, frames = 0, blast_fx = 0, effect = (int)gamedata_word(0x003C78DCu + 5u * 0x34u + 4u, 0xFFFFFFFFu);
    float start = 0.0f, top = -1e9f, last_h = 0.0f;
    bool ended = false, seen_fx[MAX_FX] = {0};
    int breaks0 = b.break_next;
    for (int f = 0; f < 60 * 8 && !ended; f++) {
        battle_sim_step(&b, DT);
        for (int i = 0; i < MAX_SHOTS && mine < 0; i++)
            if (b.shots[i].live && b.shots[i].mine == 5) {
                mine = i;
                start = b.shots[i].z;
            }
        if (mine >= 0) {
            const Shot *m = &b.shots[mine];
            if (m->live && m->mine == 5) {
                top = fmaxf(top, m->z - start);
                last_h = m->z - ground_at_test(&b, m->x, m->y);
                frames++;
            } else
                ended = true;
        }
        for (int k = 0; k < MAX_FX; k++) {
            if (b.fx[k].live && !seen_fx[k] && b.fx[k].effect == effect)
                blast_fx++;
            seen_fx[k] = b.fx[k].live;
        }
    }
    const BattleBreak *last = b.break_next > breaks0 ? &b.breaks[(b.break_next - 1) % MAX_BREAKS] : NULL;
    bool ok = mine >= 0 && ended && top < 25.0f && frames < 60 * 4 && blast_fx == 1 && log_sound_count == 1 &&
              last && last->scenery == -2 && last->pieces == 2 && last->hop == 0;
    if (verbose || !ok)
        printf("%s gravity kind 2: mine %s after %.2f s, rose %.1f (no 30-50 climb), last %.1f over the ground, "
               "%d blast effects (0x%X), %d blast sounds, %s\n",
               ok ? "  " : "FAIL", ended ? "landed and ended" : "still up", frames / 60.0f, top, last_h, blast_fx,
               effect, log_sound_count, last && last->scenery == -2 ? "2 pieces" : "no pieces");
    return !ok;
}


/* The launch (FUN_08851d30 -> FUN_08815948): the mine leaves along the third row of
 * the same muzzle matrix a gun's shot gets (the mount's axis, turned towards the
 * sight by the body's limit, the fire setting's spread), in 3D, at the dispenser's
 * speed (+0x2c, 2.5 a frame). So each body's mount sends it its own way (some
 * forwards and level, some up, some back and down), and the drones of a volley rest
 * in different places. Fired by the chips (Start Reticle, Select and Fire) from the
 * Avalanche's own slot, fire setting 2 (no spread); the first frame it is seen it has
 * had one aerial frame: across x0.95, up +1 a frame's worth, clamped to 0.5 a frame. */
static void sw_setup(Battle *b, int body, int slot, int weapon, int ammo);
static PgChipRange sw_range(void);

static int avalanche_launch_dir(int verbose)
{
    static Battle b;
    static const int cases[][2] = {{1, 2}, {7, 2}, {17, 2}, {28, 2}, {33, 3}};
    int bad = 0, pitched = 0;
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        int body = cases[k][0], slot = cases[k][1];
        sw_setup(&b, body, slot, 54, 1);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        float hd = o->heading * 0.017453292f;
        e->x = o->x + sinf(hd) * 30.0f;
        e->y = o->y - cosf(hd) * 30.0f;
        o->fire_setting = 2;
        const PgChipTargetOps *ops = o->base.ops;
        ops->start_reticle(&o->base, slot);
        int res = ops->select_fire(&o->base, sw_range(), slot + 1, 1, 0, 0);
        float d[3] = {0}, got[3] = {0};
        bool have_d = false, seen = false;
        for (int f = 0; f < 300 && !seen && res == 0; f++) {
            have_d = battle_gun_shot_dir(o, slot, e->x, e->y, 0.0f, d);
            battle_sim_step(&b, DT);
            for (int i = 0; i < MAX_SHOTS && !seen; i++)
                if (b.shots[i].live && b.shots[i].mine == 5) {
                    got[0] = b.shots[i].vx, got[1] = b.shots[i].vz, got[2] = b.shots[i].vy;
                    seen = true;
                }
        }
        float v = 75.0f;
        float want[3] = {d[0] * v * 0.95f, fminf(15.0f, fmaxf(-15.0f, d[1] * v + 1.0f)), d[2] * v * 0.95f};
        bool ok = res == 0 && seen && have_d;
        for (int i = 0; i < 3; i++)
            ok &= fabsf(got[i] - want[i]) < 2.0f;
        pitched += ok && fabsf(d[1]) > 0.2f;
        bad += !ok;
        if (verbose || !ok)
            printf("%s launch along the muzzle, body %d slot %d: velocity %.1f %.1f %.1f (x, up, y), muzzle wants "
                   "%.1f %.1f %.1f\n",
                   ok ? "  " : "FAIL", body, slot, got[0], got[1], got[2], want[0], want[1], want[2]);
    }
    if (pitched < 3) { /* the case list must hold launches that aren't level */
        printf("FAIL launch along the muzzle: only %d pitched launches checked\n", pitched);
        bad++;
    }
    return bad;
}

/* The glide out (FUN_088167a8, +0x18 = 14): each frame the mine moves by its
 * velocity and only then damps the push across the ground x0.95, so from any frame
 * on it still glides velocity x 20 frames (1 + 0.95 + 0.95^2 + ...). Damping before
 * the move (the port until 2026-12-20) left x19, 5% short (Windows: drones rested 2
 * units short of PPSSPP's, 42.9 against 45.1). */
/* The scene's frame runs the dispensers (FUN_08815c54) before the bullets
 * (FUN_088125e0): a volley's bullets move in the frame they are shot, whatever their
 * slot. The mine is put in the last slot so every child lands in a lower one. */
static int avalanche_volley_moves(int verbose)
{
    static Battle b;
    fire_setup(&b, 54, 1);
    Oke *o = &b.oke[0], *e = &b.oke[1];
    o->heading = 90.0f;
    e->x = o->x + 60.0f;
    e->y = o->y;
    o->target = 1;
    o->locked = true;
    o->readied = 0;
    o->aiming = true;
    o->aim_mode = 2;
    o->firing = 0;
    o->burst_left = 1;
    o->armed = true;
    o->gun_raise = 1.0f;
    test_fire_script(o, 0);
    bool moved_mine = false;
    int seen = 0, still = 0;
    float near = 1e9f;
    static uint32_t known[MAX_SHOTS];
    memset(known, 0, sizeof known);
    for (int f = 0; f < 60 * 16 && seen == 0; f++) {
        e->motion.h = 20.0f;
        e->motion.move_type = 4;
        float mx = 0.0f, my = 0.0f, mz = 0.0f;
        for (int i = 0; i < MAX_SHOTS; i++)
            if (b.shots[i].live && b.shots[i].mine == 5) {
                if (!moved_mine && i != MAX_SHOTS - 1) {
                    b.shots[MAX_SHOTS - 1] = b.shots[i];
                    b.shots[i].live = false;
                    moved_mine = true;
                }
                const Shot *m = &b.shots[moved_mine ? MAX_SHOTS - 1 : i];
                mx = m->x, my = m->y, mz = m->z;
                break;
            }
        for (int i = 0; i < MAX_SHOTS; i++)
            known[i] = b.shots[i].live ? b.shots[i].serial : 0;
        battle_sim_step(&b, DT);
        for (int i = 0; i < MAX_SHOTS - 1; i++) {
            const Shot *s = &b.shots[i];
            if (!s->live || s->bullet != 73 || s->serial == known[i])
                continue;
            seen++;
            float d = sqrtf((s->x - mx) * (s->x - mx) + (s->y - my) * (s->y - my) + (s->z - mz) * (s->z - mz));
            near = fminf(near, d);
            still += d < 1.0f;
        }
    }
    bool ok = moved_mine && seen == 12 && still == 0;
    if (verbose || !ok)
        printf("%s volley from the last slot: %d of bullet 73 in lower slots, %d not moved in their first frame, "
               "nearest %.1f from the mine (want 12, 0, about 6)\n",
               ok ? "  " : "FAIL", seen, still, near);
    return !ok;
}

static int avalanche_glide(int verbose)
{
    static Battle b;
    fire_setup(&b, 54, 1);
    Oke *o = &b.oke[0], *e = &b.oke[1];
    o->heading = 90.0f;
    e->x = o->x + 200.0f; /* out of its reach: nothing steers it */
    e->y = o->y;
    o->target = 1;
    o->locked = true;
    o->readied = 0;
    o->aiming = true;
    o->aim_mode = 2;
    o->firing = 0;
    o->burst_left = 1;
    o->armed = true;
    o->gun_raise = 1.0f;
    test_fire_script(o, 0);
    int mine = -1;
    float x0 = 0.0f, y0 = 0.0f, v1 = 0.0f;
    for (int f = 0; f < 60 * 6; f++) {
        battle_sim_step(&b, DT);
        for (int i = 0; i < MAX_SHOTS && mine < 0; i++)
            if (b.shots[i].live && b.shots[i].mine == 5) {
                mine = i;
                x0 = b.shots[i].x, y0 = b.shots[i].y;
                v1 = hypotf(b.shots[i].vx, b.shots[i].vy) / 30.0f; /* a frame's */
            }
    }
    const Shot *m = mine >= 0 ? &b.shots[mine] : NULL;
    float glide = m && m->live ? hypotf(m->x - x0, m->y - y0) : 0.0f;
    float frames = v1 > 0.0f ? glide / v1 : 0.0f;
    bool ok = m && m->live && v1 > 1.0f && fabsf(frames - 20.0f) < 0.3f;
    if (verbose || !ok)
        printf("%s glide: %.1f units after its first frame at %.2f a frame = %.2f frames' worth (want 20, "
               "move then damp)\n",
               ok ? "  " : "FAIL", glide, v1, frames);
    return !ok;
}

static int avalanche_test(int verbose)
{
    static Battle b;
    int bad = 0;
    fire_setup(&b, 54, 1);
    Oke *o = &b.oke[0], *e = &b.oke[1];
    o->heading = 90.0f;
    e->x = o->x + 60.0f;
    e->y = o->y;
    o->target = 1;
    o->locked = true;
    o->readied = 0;
    o->aiming = true;
    o->aim_mode = 2;
    o->firing = 0;
    o->burst_left = 1;
    o->armed = true;
    o->gun_raise = 1.0f;
    test_fire_script(o, 0);
    float top = -1e9f, start = 0.0f;
    int mine = -1, children = 0, volley_fx = 0;
    bool ended = false, seen_fx[MAX_FX] = {0};
    static uint32_t seen[MAX_SHOTS];
    memset(seen, 0, sizeof seen);
    float hold_lo = 1e9f, hold_hi = -1e9f;
    for (int f = 0; f < 60 * 16 && !ended; f++) {
        if (f >= 60 * 8) { /* from 8 s the target flies, 15 over the ground */
            e->motion.h = 15.0f;
            e->motion.move_type = 4;
        }
        battle_sim_step(&b, DT);
        if (mine >= 0 && f >= 60 * 6 && f < 60 * 8 && b.shots[mine].live) { /* held over a walker */
            hold_lo = fminf(hold_lo, b.shots[mine].z - ground_at_test(&b, b.shots[mine].x, b.shots[mine].y));
            hold_hi = fmaxf(hold_hi, b.shots[mine].z - ground_at_test(&b, b.shots[mine].x, b.shots[mine].y));
        }
        if (f == 60 * 8 - 1 && (children > 0 || ended))
            break; /* it shot at the walker */
        for (int i = 0; i < MAX_SHOTS; i++) {
            const Shot *s = &b.shots[i];
            if (s->live && s->serial != seen[i]) {
                seen[i] = s->serial;
                if (s->mine == 5 && mine < 0) {
                    mine = i;
                    start = s->z;
                }
                children += s->bullet == 73;
            }
        }
        if (mine >= 0) {
            if (b.shots[mine].live && b.shots[mine].mine == 5)
                top = fmaxf(top, b.shots[mine].z - start);
            else
                ended = true;
        }
        for (int k = 0; k < MAX_FX; k++) {
            if (b.fx[k].live && !seen_fx[k] && b.fx[k].effect == 0x20)
                volley_fx++;
            seen_fx[k] = b.fx[k].live;
        }
    }
    bool ok = mine >= 0 && top > 25.0f && top < 60.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s launch: aerial mine %s, climbed %.1f over the muzzle\n", ok ? "  " : "FAIL",
               mine >= 0 ? "out" : "never launched", top);
    ok = hold_lo > 25.0f && hold_hi < 70.0f;
    bad += !ok;
    if (verbose || !ok)
        printf("%s over the walking target: held %.1f-%.1f over the ground (its own height, bobbing)\n",
               ok ? "  " : "FAIL", hold_lo, hold_hi);
    ok = children == 12 && volley_fx == 1 && ended;
    bad += !ok;
    if (verbose || !ok)
        printf("%s target in the air: %d of bullet 73, %d volley effects, mine %s\n", ok ? "  " : "FAIL", children,
               volley_fx, ended ? "ended" : "still up");
    /* the spent mine throws 2 pieces, not across the ground (+0x18 = 14, not 13) */
    const BattleBreak *last = b.break_next > 0 ? &b.breaks[(b.break_next - 1) % MAX_BREAKS] : NULL;
    ok = last && last->oke == -1 && last->scenery == -2 && last->pieces == 2 && last->hop == 0;
    bad += !ok;
    if (verbose || !ok)
        printf("%s spent: %s\n", ok ? "  " : "FAIL", ok ? "2 pieces thrown (FUN_088f04a8, no hop)" : "no pieces");
    bad += avalanche_heavy_gravity(verbose);
    bad += avalanche_launch_dir(verbose);
    bad += avalanche_glide(verbose);
    bad += avalanche_volley_moves(verbose);
    return bad ? -1 : 1;
}

/* ---- The weapon sweep (--weapon-sweep [--body N] [--weapon N], --weapon-list) ----
 * Every weapon the game lets each body carry in each slot (the slot capacity table
 * 0x08bd2fe0 as OKE Configuration's part list reads it, FUN_088d9b8c), fired once
 * with the chips off at an enemy 50 units ahead that can't be destroyed. Each case
 * checks what the battle shows and plays against the game's own tables:
 *   MOUNT  the slot has a WEAPON2 mount (else the shot starts at the body's centre)
 *   AIM    the mount's aim bone (WEAPON2's second number, FUN_088509bc +0x9794)
 *          points within 20 degrees of the target once raised, where its PARTS2
 *          limits let it turn at all
 *   FIRE   a shot left (the weapon script's trigger, FUN_08848a68)
 *   MUZZLE the shot starts at the mount's muzzle (FUN_08851d30), not elsewhere
 *   COUNT  a round sends GetWeaponNum (0x08bd5a24) bullets, or one mine
 *   SPLIT  a split sends its row's count of children (0x08c69408, FUN_08811580)
 *   MODEL  every live bullet and mine has a model to draw (no coloured line)
 *   FX     the muzzle flash (FUN_0884cc40), the hit (+0x0c), ground (+0x10), split
 *          (row word 0) and blast (flag 0x20: 0x30 / 0x10) effects of 0x08bca59c play
 *   NAN    no position or velocity goes NaN or infinite
 *   STUCK  no bullet (mines aside) lives longer than 20 s
 *   BLAST  a flag-0x20 bullet (FUN_08813fa4) that meets the ground within 20 units of
 *          the enemy hurts it (the 30-unit area blast, FUN_0881f11c)
 * A failure prints one line: body, slot, weapon, check and what was seen, so the
 * output reads as a to-do list. --weapon-list prints the inventory the sweep works
 * from, with the names read from your EBOOT. */
#define SW_DT (1.0f / 30.0f)
#define SW_AHEAD 50.0f
enum { SW_MOUNT, SW_AIM, SW_FIRE, SW_MUZZLE, SW_COUNT, SW_SPLIT, SW_MODEL, SW_FX, SW_NAN, SW_STUCK, SW_BLAST, SW_CHECKS };
static const char *const k_sw_check[SW_CHECKS] = {"MOUNT", "AIM", "FIRE", "MUZZLE", "COUNT",
                                                  "SPLIT", "MODEL", "FX", "NAN", "STUCK", "BLAST"};

/* from oke_parts.h (which defines OKE_OPTIONS as the 11 option parts, not slots) */
const char *oke_weapon_name(int weapon);
int body_weapons(int body);
int weapon_type(int weapon);
int slot_capacity(const OkeDataBase *card, int slot, int type);

static int sw_word(uint32_t splat, int fallback) { return (int)gamedata_word(splat, (uint32_t)fallback); }
#define SW_WEAPON(w, off) sw_word(0x003D1574u + (uint32_t)(w) * 20u + (off), -1)
#define SW_SPLITW(b, k) sw_word(0x00465408u + (uint32_t)(b) * 0x1cu + 4u * (k), -1)
#define SW_FXROW(b, off) sw_word(0x003C659Cu + (uint32_t)(b) * 0x28u + (off), -1)
#define SW_FLAGS(b) sw_word(0x003C71A4u + (uint32_t)(b) * 0x14u + 8u, 0)
#define SW_KIND(b) sw_word(0x003C71A4u + (uint32_t)(b) * 0x14u + 0x10u, 0)

/* FUN_0884cc40's muzzle flash by weapon (the test's own reading of it). */
static int sw_muzzle_fx(int weapon)
{
    int n = weapon - 1;
    if (n < 0 || n >= 20)
        return -1;
    return n <= 2 ? 0 : n <= 5 ? n : n == 16 || n == 17 ? 2 : n >= 18 ? 6 : 1;
}

/* Bullet models load once (the renderer's own cache is in battle.c). */
static int g_sw_model[BATTLE_BULLET_MODELS]; /* 0 untried, 1 loads, -1 doesn't */
static bool sw_model_ok(int m)
{
    if (m < 0 || m >= BATTLE_BULLET_MODELS)
        return false;
    if (!g_sw_model[m]) {
        uint32_t p = gamedata_word(0x00476498u + 4u * (uint32_t)m, 0);
        if (p >= 0x08804000u)
            p -= 0x08804000u;
        const char *name = p ? gamedata_string(p) : NULL;
        Gmo *g = name ? gmo_load(name) : NULL;
        g_sw_model[m] = g && gmo_part_count(g) > 0 ? 1 : -1;
        gmo_free(g);
    }
    return g_sw_model[m] > 0;
}

typedef struct SweepCase {
    int body, slot, weapon;
    unsigned fail; /* bit per check */
    char why[SW_CHECKS][96];
} SweepCase;

static void sw_fail(SweepCase *c, int check, const char *fmt, ...)
{
    if (c->fail & (1u << check))
        return;
    c->fail |= 1u << check;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->why[check], sizeof c->why[check], fmt, ap);
    va_end(ap);
}

static bool sw_finite3(float a, float b, float c) { return isfinite(a) && isfinite(b) && isfinite(c); }

/* The card: the lesson Agrios' record with body `body`, only `weapon` in `slot`, no
 * options; the opponent the lesson drone. */
static int g_sw_enemy_body = -1; /* the enemy's body, -1 the lesson record's own */
static float g_sw_ahead = SW_AHEAD;

static void sw_setup(Battle *b, int body, int slot, int weapon, int ammo)
{
    memset(b, 0, sizeof *b);
    load("preset/lecture/oke_l00_1.bin", &b->oke[0].rec);
    load("preset/lecture/oke_l03_1.bin", &b->oke[1].rec);
    int32_t v = body, zero = 0;
    memcpy(b->oke[0].rec.hardware + 0x240, &v, sizeof v);
    for (int s = 0; s < 5; s++) {
        memcpy(b->oke[0].rec.hardware + 0x258 + 4 * s, &zero, sizeof zero);
        memcpy(b->oke[0].rec.hardware + 0x26c + 4 * s, &zero, sizeof zero);
    }
    for (int s = 0; s < 4; s++)
        memcpy(b->oke[0].rec.hardware + 0x28c + 4 * s, &zero, sizeof zero);
    v = weapon;
    memcpy(b->oke[0].rec.hardware + 0x258 + 4 * slot, &v, sizeof v);
    v = ammo;
    memcpy(b->oke[0].rec.hardware + 0x26c + 4 * slot, &v, sizeof v);
    if (g_sw_enemy_body >= 0) {
        v = g_sw_enemy_body;
        memcpy(b->oke[1].rec.hardware + 0x240, &v, sizeof v);
    }
    b->oke[1].side = 1;
    b->time_limit = 600.0f;
    drill_start(b, 1);
    for (int i = 0; i < 2; i++)
        b->oke[i].vm.speed = 0; /* no chips: the test drives the fire control */
    Oke *o = &b->oke[0], *e = &b->oke[1];
    float h = o->heading * 0.017453292f;
    /* g_sw_ahead can lie past the land: 12 units inside its edge then, and nobody is
     * taken out of the battle for standing off the map there (drill_start) */
    e->x = fminf(fmaxf(o->x + sinf(h) * g_sw_ahead, 12.0f), FIELD - 12.0f);
    e->y = fminf(fmaxf(o->y - cosf(h) * g_sw_ahead, 12.0f), FIELD - 12.0f);
    e->heading = o->heading + 180.0f;
    e->hp = e->hp_max = 1000000; /* it stays to be shot at */
}

/* Burning (FUN_0884d284 flag 8, FUN_08851d30): a hit by a flag-8 bullet sets the
 * target's burn time to the bullet's word 3 / 30 s (Napalm Rain's shell 120 = 4 s,
 * its bomblets and Black Panther's 80 = 2.67 s); while it burns it takes 12 heat a
 * 30 Hz frame (6 with armour type 4) and a flame (effect 0x21) every 0.1 s. */
static PgChipRange sw_range(void);

static int burning_test(int verbose)
{
    static Battle b, c;
    int fails = 0;
    /* 1. the clock, the heat and the flames, against the same battle not burning */
    for (int armour = 0; armour < 2; armour++) {
        sw_setup(&b, 0, 1, 1, 0);
        sw_setup(&c, 0, 1, 1, 0);
        Oke *e = &b.oke[1], *ce = &c.oke[1];
        if (armour)
            e->armour_type = ce->armour_type = 4;
        e->burn_left = 1.0f;
        /* half heat on both, so cooling never stops at 0 and only the burning differs */
        e->heat = ce->heat = e->heat_max / 2;
        int flames = 0, heat0 = e->heat;
        float last = 0.0f, gap_min = 1.0f, gap_max = 0.0f;
        for (int f = 0; f < 45; f++) {
            int fx0 = b.fx_next;
            battle_sim_step(&b, SW_DT);
            battle_sim_step(&c, SW_DT);
            for (int k = fx0; k < b.fx_next; k++)
                if (b.fx[k % MAX_FX].effect == BURN_FX) {
                    float t = (float)(f + 1) * SW_DT;
                    if (flames) {
                        gap_min = fminf(gap_min, t - last);
                        gap_max = fmaxf(gap_max, t - last);
                    }
                    last = t;
                    flames++;
                }
        }
        int extra = (e->heat - heat0) - (ce->heat - heat0);
        int want = 30 * (armour ? 6 : 12);
        /* 1 s at 30 Hz: 30 frames burning; a flame at once and then every 4th frame
         * (0.1 s run down by 1/30 three times leaves 1e-8, under 1e-5) */
        bool ok = e->burn_left == 0.0f && extra == want && flames >= 8 && flames <= 11 && gap_min > 0.09f &&
                  gap_max < 0.14f;
        if (verbose || !ok)
            printf("%s burning 1 s, armour type %d: %d extra heat (want %d), %d flames %.3f-%.3f s apart, %.3f s "
                   "left\n",
                   ok ? "  " : "FAIL", armour ? 4 : 0, extra, want, flames, gap_min, gap_max, e->burn_left);
        fails += !ok;
    }
    /* 2. Black Panther (weapon 27) sets it from its bullets' hits (bullet 56: flags 8,
     * word 3 80 = 2.667 s) */
    {
        Oke *o = &b.oke[0], *e = &b.oke[1];
        g_sw_ahead = 60.0f;
        sw_setup(&b, 0, 1, 27, 3);
        g_sw_ahead = SW_AHEAD;
        const PgChipTargetOps *ops = o->base.ops;
        ops->start_reticle(&o->base, 1);
        ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
        float set[8];
        int n = 0;
        for (int f = 0; f < 20 * 30; f++) {
            float before = e->burn_left;
            battle_sim_step(&b, SW_DT);
            if (e->burn_left > before + 1e-4f && n < 8)
                set[n++] = e->burn_left; /* set after this step's burning frame */
        }
        bool ok = n > 0;
        for (int i = 0; i < n; i++)
            ok = ok && fabsf(set[i] - 80.0f / 30.0f) < 1e-3f;
        if (verbose || !ok) {
            printf("%s Black Panther: %d burn starts:", ok ? "  " : "FAIL", n);
            for (int i = 0; i < n; i++)
                printf(" %.3f", set[i]);
            printf(" s\n");
        }
        fails += !ok;
    }
    /* 3. Napalm Rain's shell (bullet 0x14) and bomblets (0x34) take the same path: their
     * rows (0x08bcb1a4, 0x14 a row) carry flag 8 and word 3 120 / 80 (4 s / 2.667 s).
     * A real Napalm hit isn't checked here: in this test's set-up the shell lands short
     * and the bomblets scatter past the target. */
    {
        const int rows[2] = {0x14, 0x34}, want3[2] = {120, 80};
        for (int i = 0; i < 2; i++) {
            uint32_t r = 0x003C71A4u + (uint32_t)rows[i] * 0x14;
            int flags = (int)gamedata_word(r + 8, 0), w3 = (int)gamedata_word(r + 12, 0);
            bool ok = (flags & 8) && w3 == want3[i];
            if (verbose || !ok)
                printf("%s Napalm Rain bullet 0x%x: flags 0x%x, word 3 %d (burns %.3f s)\n", ok ? "  " : "FAIL",
                       rows[i], flags, w3, w3 / 30.0f);
            fails += !ok;
        }
    }
    printf("burning: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* Sonic Blaster (weapon 45, bullet 0x2c): each step its wave ends every missile
 * (a bullet that accelerates) within 30 units, of either side (FUN_0881098c), and
 * blows up every mine within 30 (FUN_08816138); a missile 60 away and a gun shot
 * (no acceleration) 10 away are left alone. */

/* Jamming Fog (weapon 46, bullet 0x2d): 2/3 s after it leaves the gun it lets 28
 * ef_jfg00 puffs (effect 0x2c) go, flying out at 80 a second for 1 s; while it is
 * out the visibility (every OKE's search range) drops 10 a frame to 50; once it is
 * gone the visibility comes back by the stage's rate up to 500. */
static int jamming_fog_test(int verbose)
{
    static Battle b;
    g_sw_enemy_body = 25; /* a flyer: the shot climbs instead of meeting the ground first */
    sw_setup(&b, 0, 1, 46, 10);
    g_sw_enemy_body = -1;
    Oke *o = &b.oke[0];
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, 1);
    if (ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0) != 0) {
        printf("FAIL fog: Select and Fire refused\n");
        return -1;
    }
    int fails = 0, puffs = 0, opened = -1;
    float low = 500.0f;
    bool fast = true;
    bool moved = false;
    for (int f = 0; f < 300; f++) {
        battle_sim_step(&b, SW_DT);
        for (int i = 0; i < MAX_SHOTS && !moved; i++)
            if (b.shots[i].live && b.shots[i].bullet == 0x2d) {
                /* the enemy steps back 250 so the fog opens before it gets there */
                Oke *e = &b.oke[1];
                float dx = e->x - o->x, dy = e->y - o->y, l = hypotf(dx, dy);
                e->x += dx / l * 250.0f;
                e->y += dy / l * 250.0f;
                moved = true;
            }
        for (int i = 0; i < MAX_SHOTS; i++)
            if (b.shots[i].live && b.shots[i].bullet == 0x2d && b.shots[i].fog_open && opened < 0)
                opened = f;
        if (opened == f) {
            for (int i = 0; i < MAX_FX; i++)
                if (b.fx[i].live && b.fx[i].effect == 0x2c) {
                    puffs++;
                    float v = sqrtf(b.fx[i].vel[0] * b.fx[i].vel[0] + b.fx[i].vel[1] * b.fx[i].vel[1] +
                                    b.fx[i].vel[2] * b.fx[i].vel[2]);
                    fast = fast && fabsf(v - 80.0f) < 0.5f && b.fx[i].life == 1.0f;
                }
        }
        low = fminf(low, b.visibility);
    }
    if (opened < 0) {
        printf("FAIL fog: the Jamming Fog never let its cloud go\n");
        return -1;
    }
    if (puffs != 28 || !fast) {
        printf("FAIL fog: %d puffs (want 28 at 80 a second for 1 s)\n", puffs);
        fails++;
    }
    if (low < 50.0f || low > 51.0f) { /* 50, plus the frame's way back after the bullets */
        printf("FAIL fog: visibility went down to %.1f (want 50)\n", low);
        fails++;
    }
    bool out = false;
    for (int i = 0; i < MAX_SHOTS; i++)
        out = out || (b.shots[i].live && b.shots[i].bullet == 0x2d);
    for (int f = 0; f < 60 * 30 && !out && b.visibility < 500.0f; f++)
        battle_sim_step(&b, SW_DT);
    if (!out && b.visibility != 500.0f) {
        printf("FAIL fog: visibility back only to %.1f a minute after the fog\n", b.visibility);
        fails++;
    }
    if (verbose && !fails)
        printf("fog: opened at frame %d, %d puffs, visibility down to %.0f, then back to %.0f%s\n", opened, puffs, low,
               b.visibility, out ? " (fog still out)" : "");
    return fails ? -1 : 1;
}

/* The barricade (Collision FUN_08865a2c): an OKE whose box reaches past the map's
 * wall (map size / 2 from the middle) is pushed back in (FUN_0883f688: 600, plus
 * 900 x its outward move a frame), never put back by its position; it plays
 * ef_wal00 (0x2e) on the wall, or on a damaging barricade ef_wal01 (0x2f) and loses
 * 50 HP. An OKE driven out at 30 units/s must turn round, leave the wall within a
 * second, and the wall's effect must stop. */
static int walls_test(int verbose)
{
    static Battle b;
    int fails = 0;
    if (fabsf(battle_wall_push(0.0f) - 600.0f) > 0.01f || fabsf(battle_wall_push(0.5f) - 600.0f) > 0.01f ||
        fabsf(battle_wall_push(-1.0f) - 1500.0f) > 0.1f) {
        printf("FAIL walls: push %.1f / %.1f / %.1f, want 600 / 600 / 1500\n", battle_wall_push(0.0f),
               battle_wall_push(0.5f), battle_wall_push(-1.0f));
        fails++;
    }
    for (int run = 0; run < 4; run++) {
        int kind = 1 + (run & 1), body = run < 2 ? 0 : 27; /* a walker, then a flyer (Mockingbird) */
        sw_setup(&b, body, 1, 1, 10);
        b.barricade = kind;
        b.map_size = 360.0f;
        Oke *o = &b.oke[0];
        float wall = FIELD * 0.5f + 180.0f;
        int effect = kind == 2 ? 0x2f : 0x2e;
        o->x = wall - 1.0f;
        o->motion.vx = 30.0f;
        int hp = o->hp, first = -1, last = -1;
        float far_x = o->x;
        for (int f = 0; f < 90; f++) {
            float before[MAX_FX];
            for (int i = 0; i < MAX_FX; i++)
                before[i] = b.fx[i].live && b.fx[i].effect == effect ? b.fx[i].age : -1.0f;
            battle_sim_step(&b, SW_DT);
            for (int i = 0; i < MAX_FX; i++)
                if (b.fx[i].live && b.fx[i].effect == effect && fabsf(b.fx[i].x - wall) < 0.01f &&
                    b.fx[i].dir[0] < -0.5f && (before[i] < 0.0f || b.fx[i].age < before[i])) {
                    if (first < 0)
                        first = f;
                    last = f;
                }
            if (o->x > far_x)
                far_x = o->x;
        }
        float lo[3], hi[3];
        oke_bounds(o, lo, hi);
        float reach = (lo[0] + hi[0]) * 0.5f + (hi[0] - lo[0]) * 0.4f;
        if (first < 0) {
            printf("FAIL walls: body %d, barricade %d played no wall effect\n", body, kind);
            fails++;
        }
        if (last >= 30 || reach >= wall) {
            printf("FAIL walls: body %d, barricade %d still at the wall: last effect frame %d, box to %.1f (wall %.1f), "
                   "vx %.1f\n", body, kind, last, reach, wall, o->motion.vx);
            fails++;
        }
        int lost = hp - o->hp, hits = 0;
        for (int f = first; first >= 0 && f <= last; f++)
            hits++;
        if (kind == 1 ? lost != 0 : (lost < 50 || lost > 50 * hits)) {
            printf("FAIL walls: body %d, barricade %d took %d HP\n", body, kind, lost);
            fails++;
        }
        if (verbose)
            printf("walls: body %d, barricade %d: effect frames %d-%d, out to %.1f (wall %.1f), now box to %.1f, "
                   "vx %.1f, %d HP lost\n", body, kind, first, last, far_x, wall, reach, o->motion.vx, lost);
    }
    return fails ? -1 : 1;
}

/* An OKE off the map (FUN_0884fa9c, FUN_08851d30): without a barricade it is taken out
 * of the battle once it has been outside for longer than the limit (1 s unless the
 * rules say otherwise), undamaged: it escaped. Back inside, the clock starts again; a
 * barricade never counts. PPSSPP (2026-12-31, eight battles): gone on the 30th frame. */
static int escape_test(int verbose)
{
    static Battle b;
    int fails = 0;
    for (int run = 0; run < 4; run++) {
        sw_setup(&b, 14, 1, 1, 10);
        b.map_size = 540.0f;
        b.time_limit = 60.0f;
        b.barricade = run == 1 ? 1 : 0;
        b.off_map_limit = run == 2 ? 3.0f : 0.0f; /* the rule on (0 means 1 s) */
        Oke *o = &b.oke[0], *e = &b.oke[1];
        e->x = 360.0f, e->y = 360.0f;
        o->x = 360.0f + 280.0f, o->y = 360.0f;
        int hp = o->hp, frames = 0, want = run == 1 ? -1 : run == 2 ? 91 : run == 3 ? 40 : 30, at = -1;
        for (int f = 1; f <= 200 && at < 0; f++) {
            if (run == 3 && f == 10)
                o->x = 360.0f; /* one frame back inside */
            if (run == 3 && f == 11)
                o->x = 360.0f + 280.0f;
            if (run == 1)
                o->x = 360.0f + 280.0f;
            battle_sim_step(&b, SW_DT);
            frames = f;
            if (o->wrecked)
                at = f;
        }
        /* 3 s: 90 frames add up to 3.0000005 or 2.9999993 by the float's rounding */
        bool ok = run == 2 ? at == 90 || at == want : at == want;
        ok = ok && o->escaped == (at > 0) && (run == 1 || o->hp == hp);
        fails += !ok;
        if (!ok || verbose)
            printf("%s escape %d: out of play at frame %d of %d (want %d), escaped %d, hp %d of %d\n", ok ? "  " : "FAIL", run, at,
                   frames, want, o->escaped, o->hp, hp);
        if (run != 0)
            continue;
        /* out of play: it stands still, nothing finds it, no blast hits it, its team has
         * lost and the battle ends 2 s later */
        float x = o->x, y = o->y;
        e->target = 0;
        e->locked = true;
        o->motion.vx = 30.0f;
        int over = 0;
        for (; b.result < 0 && over < 200; over++)
            battle_sim_step(&b, SW_DT);
        ok = o->x == x && o->y == y && o->hp == hp && !e->locked && battle_team_standing(&b, 0) == 0 &&
             battle_team_percent(&b, 0) == 0 && b.result == 1 && over >= 58 && over <= 62;
        fails += !ok;
        if (!ok || verbose)
            printf("%s after it: moved %.2f, hp %d, enemy's lock %d, standing %d, result %d after %d frames\n", ok ? "  " : "FAIL",
                   hypotf(o->x - x, o->y - y), o->hp, e->locked, battle_team_standing(&b, 0), b.result, over);
    }
    return fails ? -1 : 1;
}

/* Earthquake (weapon 47) and Polar Bear (48): their children (bullets 0x43 / 0x44)
 * home on the ground mines (dispenser +0x18 = 13) / aerial mines (14) within 100 of
 * where they split (FUN_08816218 / FUN_08816354, +0x1c0). A mine of each kind is
 * put out ahead; the children must take it as their mine and the mine must end. */
static void mh_end(void *user, const Shot *s, int why)
{
    (void)why;
    if (s->mine >= 0 && s->serial == 70000u)
        *(int *)user = 1;
}

/* A mine as it leaves the gun: not turned. */
static void unturned(Shot *m)
{
    memset(m->mine_ax, 0, sizeof m->mine_ax);
    m->mine_ax[0][0] = m->mine_ax[1][1] = m->mine_ax[2][2] = 1.0f;
}

static int mine_homing_test(int verbose)
{
    static Battle b;
    int fails = 0;
    for (int w = 47; w <= 48; w++) {
        g_sw_enemy_body = 25; /* a flyer: the shell climbs instead of meeting the ground first */
        sw_setup(&b, 0, 1, w, 10);
        g_sw_enemy_body = -1;
        Oke *o = &b.oke[0], *e = &b.oke[1];
        int gone = 0, homed = 0;
        b.shot_end = mh_end;
        b.shot_end_user = &gone;
        /* the mine: an enemy one between the two, Caracalla (0, ground) or Avalanche (5, aerial) */
        Shot *m = &b.shots[MAX_SHOTS - 1];
        memset(m, 0, sizeof *m);
        m->live = true;
        m->owner = 0; /* its own side's: it leaves its shooter alone */
        m->from = 0;
        m->bullet = -1;
        m->mine = w == 47 ? 0 : 5;
        unturned(m);
        m->hover = w == 48;
        m->rounds = 1;
        m->cool = 100.0f;
        m->target = -1;
        m->split_at = m->falloff_after = m->fuse = 3.4e38f;
        m->serial = 70000u;
        m->x = (o->x + e->x) * 0.5f;
        m->y = (o->y + e->y) * 0.5f;
        m->z = w == 48 ? 25.0f : 0.5f;
        const PgChipTargetOps *ops = o->base.ops;
        ops->start_reticle(&o->base, 1);
        if (ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0) != 0) {
            printf("FAIL mine homing: weapon %d refused\n", w);
            fails++;
            continue;
        }
        bool moved = false;
        for (int f = 0; f < 300 && !gone; f++) {
            battle_sim_step(&b, SW_DT);
            for (int i = 0; i < MAX_SHOTS && !moved; i++)
                if (b.shots[i].live && b.shots[i].bullet == w - 1) {
                    /* the enemy steps back 250 so the shell splits on its time */
                    float dx = e->x - o->x, dy = e->y - o->y, l = hypotf(dx, dy);
                    e->x += dx / l * 250.0f;
                    e->y += dy / l * 250.0f;
                    moved = true;
                }
            for (int i = 0; i < MAX_SHOTS; i++)
                if (b.shots[i].live && b.shots[i].home_mine == 70000u)
                    homed++;
        }
        b.shot_end = NULL;
        if (!homed || !gone) {
            printf("FAIL mine homing: weapon %d: %d child-frames homed, mine %s\n", w, homed, gone ? "ended" : "still out");
            fails++;
        } else if (verbose)
            printf("mine homing: weapon %d: children homed on the mine (%d child-frames), the mine ended\n", w, homed);
    }
    return fails ? -1 : 1;
}

/* Scenery (CStageObject): a 10 x 20 x 10 box stands half way to the enemy and the
 * gun fires at it. (a) a hit takes the bullet's attack off its HP (1200: the volume,
 * cut to 50-1200) and the shot ends on it; (b) at 1 HP, a hit blows it up (effect
 * 0x2d, a scenery break for the rubble) and it's gone; (c) with a broken model and
 * the file's quiet word it turns broken, full HP again, with no blow-up; (d) with
 * Obst. Dam. off it keeps its HP; (e) a mine put into its box blows up. */
static void sc_end(void *user, const Shot *s, int why)
{
    if (why == SHOT_END_SCENERY && s->mine < 0)
        (*(int *)user)++;
    if (why == SHOT_END_MINE && s->serial == 70001u)
        (*(int *)user) += 1000;
}

static int scenery_test(int verbose)
{
    static Battle b;
    int fails = 0;
    for (int c = 0; c < 5; c++) {
        sw_setup(&b, 0, 1, 1, 10);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        SceneryBox box = {{0.0f, 5.0f, 0.0f}, {10.0f, 20.0f, 10.0f}, 0.0f};
        float mx = (o->x + e->x) * 0.5f, my = (o->y + e->y) * 0.5f;
        int i = battle_scenery_add(&b, mx, my, 0.0f, 0.3f, 0, c == 2, &box, 1, c == 2, &box, 1, false);
        Scenery *sc = i >= 0 ? &b.scenery[i] : NULL;
        if (!sc || sc->hp != 1200) {
            printf("FAIL scenery: case %c: added %d with HP %d (want 1200)\n", 'a' + c, i, sc ? sc->hp : -1);
            fails++;
            continue;
        }
        if (c == 1 || c == 2)
            sc->hp = 1;
        if (c == 3)
            b.damage_off[3] = true;
        int ended = 0, blasts = 0, breaks = b.break_next;
        b.shot_end = sc_end;
        b.shot_end_user = &ended;
        if (c == 4) {
            Shot *m = &b.shots[MAX_SHOTS - 1];
            memset(m, 0, sizeof *m);
            m->live = true;
            m->owner = 1;
            m->from = 1;
            m->bullet = -1;
            m->mine = 0;
            unturned(m);
            m->rounds = 1;
            m->cool = 100.0f;
            m->target = -1;
            m->split_at = m->falloff_after = m->fuse = 3.4e38f;
            m->serial = 70001u;
            m->x = mx + 2.0f;
            m->y = my;
            m->z = 1.0f;
            m->mstate = 3; /* landed */
            for (int f = 0; f < 3 && ended < 1000; f++)
                battle_sim_step(&b, SW_DT);
        } else {
            const PgChipTargetOps *ops = o->base.ops;
            ops->start_reticle(&o->base, 1);
            ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
            for (int f = 0; f < 120 && !ended; f++) {
                battle_sim_step(&b, SW_DT);
                for (int k = 0; k < MAX_FX; k++)
                    if (b.fx[k].live && b.fx[k].effect == 0x2d && b.fx[k].h < 0.01f)
                        blasts++;
            }
        }
        b.shot_end = NULL;
        b.damage_off[3] = false;
        bool ok = true;
        switch (c) {
        case 0: ok = ended == 1 && sc->state == 0 && sc->hp < 1200 && sc->hp > 0; break;
        case 1: ok = ended == 1 && sc->state == 2 && blasts > 0 && b.break_next == breaks + 1 &&
                     b.breaks[breaks % MAX_BREAKS].scenery == i; break;
        case 2: ok = ended == 1 && sc->state == 1 && sc->hp == 1200 && blasts == 0; break;
        case 3: ok = ended == 1 && sc->state == 0 && sc->hp == 1200; break;
        case 4: ok = ended >= 1000 && sc->state == 0; break;
        }
        if (!ok) {
            printf("FAIL scenery: case %c: %d shots ended on it, state %d, HP %d, %d blasts, %d breaks\n", 'a' + c,
                   ended, sc->state, sc->hp, blasts, b.break_next - breaks);
            fails++;
        } else if (verbose)
            printf("scenery: case %c: state %d, HP %d, %d blast frames, %d breaks\n", 'a' + c, sc->state, sc->hp, blasts,
                   b.break_next - breaks);
    }
    return fails ? -1 : 1;
}

/* Solid scenery: the lesson's Agrios (manual) with the drone sent far away and a
 * 10 x 20 x 10 box `ahead` in front. (a) walking at it (up, 3 s) the body is pushed
 * back and stops at the box: it never gets to the box's middle, and it ends up
 * further back than it gets with no box; (b) circle with the box 8 ahead swings and
 * the segment takes the body's attack off the box's HP, with sound 0x56 for each
 * hit that doesn't break it; (c) see below. */
static int scenery_block_test(int verbose)
{
    static Battle b;
    int fails = 0;
    for (int c = 0; c < 3; c++) {
        float ahead = c == 2 ? 8.0f : 25.0f;
        if (!lesson_battle(&b, 300.0f))
            return -1;
        Oke *a = &b.oke[0];
        float h = a->heading * 3.14159265f / 180.0f, fx = sinf(h), fy = -cosf(h);
        float x0 = a->x, y0 = a->y;
        SceneryBox box = {{0.0f, 10.0f, 0.0f}, {10.0f, 20.0f, 10.0f}, 0.0f};
        int i = -1;
        if (c != 1)
            i = battle_scenery_add(&b, a->x + fx * ahead, a->y + fy * ahead, 0.0f,
                                   0.0f, 0, false, &box, 1, false, &box, 1, false);
        memset(g_se, 0, sizeof g_se);
        b.sound = count_sound;
        if (c < 2) {
            float most = 0.0f;
            b.pad_buttons = 0x10; /* up */
            for (float t = 0; t < 3.0f; t += DT) {
                battle_sim_step(&b, DT);
                float f = (a->x - x0) * fx + (a->y - y0) * fy;
                most = fmaxf(most, f);
            }
            b.pad_buttons = 0;
            static float free_run;
            if (c == 1) {
                bool ok = free_run < most - 5.0f && free_run < ahead;
                if (verbose || !ok)
                    printf("%s scenery block: box %.0f ahead stops the walk at %.1f; with no box it gets to %.1f\n",
                           ok ? "  " : "FAIL", ahead, free_run, most);
                fails += !ok;
            } else
                free_run = most;
            continue;
        }
        int hp0 = b.scenery[i].hp;
        b.pad_buttons = 0x2000; /* circle */
        for (float t = 0; t < 3.0f; t += DT) {
            if (t > 0.1f)
                b.pad_buttons = 0;
            battle_sim_step(&b, DT);
        }
        const Scenery *sc = &b.scenery[i];
        bool ok = (sc->hp < hp0 || sc->state > 0) && (g_se[0x56] > 0 || sc->state > 0);
        if (verbose || !ok)
            printf("%s scenery melee: box 8 ahead, HP %d -> %d, state %d, %d hit sounds\n", ok ? "  " : "FAIL", hp0, sc->hp,
                   sc->state, g_se[0x56]);
        fails += !ok;
    }
    /* (c) a flying fragment's box (battle.c's debris): one overlapping the box's top
     * edge, turned 45 degrees, meets it; one beside it doesn't; 60 damage (an OKE's
     * fragment at most) takes 60 HP off; at 1 HP it breaks (state 2, a break). */
    {
        memset(&b, 0, sizeof b);
        SceneryBox box = {{0.0f, 10.0f, 0.0f}, {10.0f, 20.0f, 10.0f}, 0.0f};
        int i = battle_scenery_add(&b, 300.0f, 300.0f, 5.0f, 0.0f, 0, false, &box, 1, false, &box, 1, false);
        float k = 0.70710678f, ax[3][3] = {{k, k, 0.0f}, {-k, k, 0.0f}, {0.0f, 0.0f, 1.0f}}, h[3] = {1.5f, 1.5f, 1.5f};
        float on[3] = {305.5f, 26.0f, 300.0f}, off[3] = {308.0f, 26.0f, 300.0f}, above[3] = {300.0f, 29.0f, 300.0f};
        int t_on = battle_scenery_touch(&b, on, (const float (*)[3])ax, h, NULL);
        int t_off = battle_scenery_touch(&b, off, (const float (*)[3])ax, h, NULL);
        int t_up = battle_scenery_touch(&b, above, (const float (*)[3])ax, h, NULL);
        int hp0 = b.scenery[i].hp;
        bool broke1 = battle_scenery_strike(&b, i, 60);
        int hp1 = b.scenery[i].hp;
        b.scenery[i].hp = 1;
        int br = b.break_next;
        bool broke2 = battle_scenery_strike(&b, i, 60);
        bool ok = t_on == i && t_off < 0 && t_up < 0 && !broke1 && hp1 == hp0 - 60 && broke2 && b.scenery[i].state == 2 &&
                  b.break_next == br + 1;
        if (verbose || !ok)
            printf("%s scenery fragment: touch on %d, beside %d, above %d; HP %d -> %d (broke %d), then broke %d, state %d\n",
                   ok ? "  " : "FAIL", t_on, t_off, t_up, hp0, hp1, broke1, broke2, b.scenery[i].state);
        fails += !ok;
    }
    /* (d) a fragment's box at the drone's middle meets one of its hit boxes, and its
     * hit (60) takes HP off; 30 units away it meets nothing; once the drone has
     * blown up (wrecked) it's out of the Collision. */
    {
        if (!lesson_battle(&b, 20.0f))
            return -1;
        battle_sim_step(&b, DT);
        Oke *d = &b.oke[1];
        float ax[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, h[3] = {1.0f, 1.0f, 1.0f};
        float lo[3], hi[3];
        oke_bounds(d, lo, hi);
        float at[3] = {(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f};
        float far[3] = {at[0] + 30.0f, at[1], at[2]};
        int box = -1, hit = battle_oke_touch(&b, at, (const float (*)[3])ax, h, NULL, &box);
        int miss = battle_oke_touch(&b, far, (const float (*)[3])ax, h, NULL, NULL);
        int hp0 = d->hp;
        float vel[3] = {10.0f, 0.0f, 0.0f};
        if (hit == 1)
            battle_fragment_hit(&b, 1, box, 60, vel);
        int hp1 = d->hp;
        d->wrecked = true;
        int gone = battle_oke_touch(&b, at, (const float (*)[3])ax, h, NULL, NULL);
        bool ok = hit == 1 && box >= 0 && miss < 0 && hp1 < hp0 && gone < 0;
        if (verbose || !ok)
            printf("%s fragment vs OKE: touch %d (box %d), 30 away %d, HP %d -> %d, wrecked %d\n", ok ? "  " : "FAIL",
                   hit, box, miss, hp0, hp1, gone);
        fails += !ok;
    }
    return fails ? -1 : 1;
}

/* The ground mines (weapons 49-53, dispensers 0-4, FUN_088167a8 +0x18 = 13) thrown
 * at an enemy 20 ahead, a walker (the lesson record's body) and a flyer (body 25):
 * they land; the pop-up (+0x20 = 1) jumps and fires; the roller (0) jumps at the
 * walker and blows up on it; the gun (2) fires; the anti-air ones (+0x1c = 0) leave
 * the walker alone and fire at the flyer. Every one that fires or touches hurts. */
static void gm_shot_end(void *user, const Shot *s, int why)
{
    if (s->mine >= 0 && why == SHOT_END_MINE)
        *(int *)user = 1;
}

static int ground_mines_test(int verbose)
{
    static Battle b;
    int fails = 0;
    for (int target = 0; target < 2; target++)
        for (int d = 0; d < 5; d++) {
            int w = 49 + d;
            g_sw_enemy_body = target ? 25 : -1;
            /* a flyer at 20 stands too steeply over the flak: its bullets keep at least half
             * their speed across the ground (FUN_088125e0) and pass beside it */
            g_sw_ahead = target ? 30.0f : 20.0f;
            sw_setup(&b, 0, 1, w, 1);
            g_sw_enemy_body = -1;
            g_sw_ahead = SW_AHEAD;
            Oke *o = &b.oke[0], *e = &b.oke[1];
            const PgChipTargetOps *ops = o->base.ops;
            ops->start_reticle(&o->base, 1);
            ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
            int hp0 = e->hp, landed = 0, jumped = 0, children = 0, mines = 0, fired = 0;
            /* launch smoke (FUN_088167a8): 0x22 each 30 Hz frame of a mine's first 0.15 s
             * (5 frames), life 1.5, half size; the jump / pop-up smoke (0x22 too,
             * FUN_088167a8's other Play calls) stays full size with no life limit */
            int smoke = 0, smoke_bad = 0;

            static uint8_t seen[1 << 16];
            memset(seen, 0, sizeof seen);
            b.shot_end = gm_shot_end;
            b.shot_end_user = &fired;
            for (int f = 0; f < 20 * 30; f++) {
                int fx0 = b.fx_next;
                battle_sim_step(&b, SW_DT);
                for (int k = fx0; k < b.fx_next; k++) { /* the effects played this step */
                    const BattleFx *fx = &b.fx[k % MAX_FX];
                    if (fx->effect != MINE_SMOKE_FX)
                        continue;
                    if (fx->scale == MINE_SMOKE_SCALE && fx->life == MINE_SMOKE_LIFE)
                        smoke++;
                    else if (fx->scale != 0.0f || fx->life != 0.0f)
                        smoke_bad++;
                }
                for (int i = 0; i < MAX_SHOTS; i++) {
                    const Shot *s = &b.shots[i];
                    if (!s->live)
                        continue;
                    if (s->mine >= 0) {
                        mines = 1;
                        landed |= s->mstate == 1;
                        jumped |= s->jumped;
                    } else if (!seen[s->serial & 0xFFFF] && s->owner == 0) {
                        children++;
                        seen[s->serial & 0xFFFF] = 1;
                    }
                }
            }
            int mode = (int)gamedata_word(0x003C78DCu + (uint32_t)d * 0x34u + 0x20u, 0);
            int search = (int)gamedata_word(0x003C78DCu + (uint32_t)d * 0x34u + 0x1cu, 0);
            bool hurt = e->hp < hp0;
            if (verbose)
                printf("mine %d (weapon %d) vs %s: mode %d search %d landed %d jumped %d children %d hurt %d\n", d,
                       w, target ? "flyer" : "walker", mode, search, landed, jumped, children, hurt);
            const char *why = NULL;
            /* search 1 looks -10 to 8 of the mine's height: not at a flyer */
            bool want_hurt = search == 1 ? !target : target != 0;
            landed |= fired; /* a mine that fires is down (it may fire and end in one frame) */
            if (!mines)
                why = "no mine left the gun";
            else if (!landed)
                why = "never came down to the ground";
            else if (mode == 0 && !target && !jumped)
                why = "the roller never jumped at the walker";
            else if (mode == 1 && want_hurt && !jumped)
                why = "the pop-up never popped";
            else if (want_hurt && !hurt)
                why = "did no harm";
            else if (search == 0 && !target && (hurt || children))
                why = "the anti-air mine fired at a walker";
            else if (smoke == 0 || smoke % 5 || smoke_bad)
                why = "launch smoke not 5 half-size puffs with a 1.5 s life a mine";
            if (verbose)
                printf("  launch smoke: %d half-size puffs, %d sized wrong\n", smoke, smoke_bad);
            if (why) {
                printf("FAIL ground mine %d vs %s: %s\n", d, target ? "flyer" : "walker", why);
                fails++;
            }
        }
    return fails ? -1 : 1;
}

/* Missiles and decoys (FUN_088125e0 aim): a homing missile
 * fired at an enemy 50 ahead (weapon 36, bullet 35: one that turns)
 * - turns to a Flying Decoy (kind 0x12) that its target let go of, 25 to the side;
 * - when its target (stepped 20 aside) runs Interference (option 1) turns only
 *   every 0.2 s; without it, it turns every step. */
static int missile_run(int mode, float *to_decoy, int *turns)
{
    static Battle b;
    sw_setup(&b, 0, 1, 36, 10);
    Oke *o = &b.oke[0], *e = &b.oke[1];
    if (mode == 2) {
        e->option_id[0] = 1;
        e->option_left[0] = 30.0f;
    }
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, 1);
    ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
    Shot *m = NULL;
    for (int f = 0; f < 300 && !m; f++) {
        battle_sim_step(&b, SW_DT);
        for (int i = 0; i < MAX_SHOTS; i++)
            if (b.shots[i].live && b.shots[i].bullet == 35)
                m = &b.shots[i];
    }
    if (!m)
        return -1;
    float dx = e->x - m->x, dy = e->y - m->y, l = hypotf(dx, dy);
    float side[2] = {-dy / l, dx / l};
    float decoy[3] = {m->x + dx / l * 15.0f + side[0] * 25.0f, m->y + dy / l * 15.0f + side[1] * 25.0f, m->z};
    if (mode == 0 || mode == 2) { /* the target steps aside: a homing missile has to turn */
        e->x += side[0] * 20.0f;
        e->y += side[1] * 20.0f;
    }
    if (mode == 1)
        for (int i = 0; i < MAX_SHOTS; i++)
            if (!b.shots[i].live) {
                Shot *d = &b.shots[i];
                memset(d, 0, sizeof *d);
                d->live = true;
                d->owner = 1;
                d->from = 1;
                d->bullet = 48;
                d->mine = -1;
                d->target = -1;
                d->split_at = d->fuse = d->falloff_after = 3.4e38f;
                d->serial = 61000u;
                d->x = decoy[0];
                d->y = decoy[1];
                d->z = decoy[2];
                break;
            }
    float last[3] = {m->vx, m->vy, m->vz};
    *turns = 0;
    float best = 1e9f;
    for (int f = 0; f < 30 && m->live && m->bullet == 35; f++) {
        battle_sim_step(&b, SW_DT);
        if (!m->live)
            break;
        float d = hypotf(m->x - decoy[0], m->y - decoy[1]);
        best = fminf(best, d);
        float c = (last[0] * m->vx + last[1] * m->vy + last[2] * m->vz) /
                  (sqrtf(last[0] * last[0] + last[1] * last[1] + last[2] * last[2]) *
                   sqrtf(m->vx * m->vx + m->vy * m->vy + m->vz * m->vz) + 1e-9f);
        *turns += c < 0.99999f;
        last[0] = m->vx;
        last[1] = m->vy;
        last[2] = m->vz;
    }
    *to_decoy = best;
    return 1;
}

static int missiles_test(int verbose)
{
    float plain_d, decoy_d, jam_d, moved_d;
    int plain_t, decoy_t, jam_t, moved_t, fails = 0;
    if (missile_run(3, &plain_d, &plain_t) < 0 || missile_run(1, &decoy_d, &decoy_t) < 0 ||
        missile_run(2, &jam_d, &jam_t) < 0 || missile_run(0, &moved_d, &moved_t) < 0) {
        printf("FAIL missiles: no missile left the gun\n");
        return -1;
    }
    if (verbose)
        printf("missiles: closest to the decoy's place %.1f plain, %.1f with the decoy; steps that turned "
               "%d plain, %d jammed\n",
               plain_d, decoy_d, moved_t, jam_t);
    if (!(decoy_d < plain_d - 5.0f)) {
        printf("FAIL missiles: the decoy didn't draw the missile (%.1f vs %.1f)\n", decoy_d, plain_d);
        fails++;
    }
    if (!(jam_t < moved_t && jam_t <= 6)) {
        printf("FAIL missiles: under Interference it turned on %d steps (plain %d), the game every 0.2 s\n", jam_t,
               moved_t);
        fails++;
    }
    return fails ? -1 : 1;
}

/* Option parts in battle (FUN_08851d30, the hit handler, CBattleOke::Explosion):
 * Self-Repair +1 HP a frame; Self-Cooling +10 cooling a frame; overheating costs
 * 1-2 HP a frame; a spent Self-Destruct destroys its OKE and the wreck's blast
 * (radius 50) hurts the OKE next to it; a Shield cuts a hit to 0.7; a Projectile
 * Deflector bends shots at it. */
static void opt_give(Oke *o, int id, float secs, int uses)
{
    o->option_slots = o->option_slots < 1 ? 1 : o->option_slots;
    o->option_id[0] = id;
    o->option_left[0] = secs;
    o->option_uses[0] = uses;
}

static int options_test(int verbose)
{
    static Battle b;
    int fails = 0;
    /* Self-Repair */
    sw_setup(&b, 0, 1, 1, 0);
    Oke *o = &b.oke[0], *e = &b.oke[1];
    o->hp = o->hp_max - 200;
    opt_give(o, 2, 1.0f, 0);
    for (int f = 0; f < 30; f++)
        battle_sim_step(&b, SW_DT);
    int repaired = o->hp - (o->hp_max - 200);
    if (verbose)
        printf("options: Self-Repair gave %d HP in 1 s (30)\n", repaired);
    if (repaired < 28 || repaired > 31) {
        printf("FAIL options: Self-Repair gave %d HP in 1 s, the game 30\n", repaired);
        fails++;
    }
    /* cooling with and without Self-Cooling */
    int cooled[2];
    for (int k = 0; k < 2; k++) {
        sw_setup(&b, 0, 1, 1, 0);
        o = &b.oke[0];
        o->heat = o->heat_max / 2;
        if (k)
            opt_give(o, 3, 2.0f, 0);
        for (int f = 0; f < 15; f++)
            battle_sim_step(&b, SW_DT);
        cooled[k] = o->heat_max / 2 - o->heat;
    }
    if (verbose)
        printf("options: cooled %d in 0.5 s, %d with Self-Cooling (+150)\n", cooled[0], cooled[1]);
    if (cooled[1] - cooled[0] < 140 || cooled[1] - cooled[0] > 160) {
        printf("FAIL options: Self-Cooling added %d cooling in 15 frames, the game 150\n", cooled[1] - cooled[0]);
        fails++;
    }
    /* overheating */
    sw_setup(&b, 0, 1, 1, 0);
    o = &b.oke[0];
    o->heat = o->heat_max * 120 / 100;
    int hp0 = o->hp;
    for (int f = 0; f < 10; f++)
        battle_sim_step(&b, SW_DT);
    if (verbose)
        printf("options: overheated, lost %d HP in 10 frames (2 a frame at 119%%+, then 1 as cooling lowers heat)\n", hp0 - o->hp);
    if (hp0 - o->hp < 10 || hp0 - o->hp > 20) {
        printf("FAIL options: overheated OKE lost %d HP in 10 frames, the game 10-20\n", hp0 - o->hp);
        fails++;
    }
    /* Self-Destruct: runs 0.5 s, then the OKE is gone and its blast hurts its neighbour */
    sw_setup(&b, 0, 1, 1, 0);
    o = &b.oke[0];
    e = &b.oke[1];
    e->x = o->x + 10.0f;
    e->y = o->y;
    int ehp = e->hp;
    opt_give(o, 4, 0.5f, 0);
    for (int f = 0; f < 120 && !o->wrecked; f++)
        battle_sim_step(&b, SW_DT);
    for (int f = 0; f < 10; f++)
        battle_sim_step(&b, SW_DT);
    if (verbose)
        printf("options: Self-Destruct: OKE hp %d wrecked %d, neighbour lost %d\n", o->hp, o->wrecked, ehp - e->hp);
    if (o->hp != 0 || !o->wrecked || ehp - e->hp < 20) {
        printf("FAIL options: Self-Destruct: hp %d, wrecked %d, neighbour lost %d (want 0, 1, 20+)\n", o->hp,
               o->wrecked, ehp - e->hp);
        fails++;
    }
    /* Shield: the same gun's first hit with and without it */
    int dmg[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
        sw_setup(&b, 0, 1, 1, 10);
        o = &b.oke[0];
        e = &b.oke[1];
        e->hp = e->hp_max = 1000000;
        if (k)
            opt_give(e, 9, 30.0f, 0);
        const PgChipTargetOps *ops = o->base.ops;
        ops->start_reticle(&o->base, 1);
        ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
        for (int f = 0; f < 300 && e->hp == e->hp_max; f++)
            battle_sim_step(&b, SW_DT);
        dmg[k] = e->hp_max - e->hp;
    }
    if (verbose)
        printf("options: first hit %d, %d with a Shield\n", dmg[0], dmg[1]);
    if (!(dmg[0] > 0 && dmg[1] > 0 && dmg[1] < dmg[0]))
        printf("FAIL options: Shield: first hit %d without, %d with\n", dmg[0], dmg[1]), fails++;
    /* Projectile Deflector */
    sw_setup(&b, 0, 1, 1, 10);
    o = &b.oke[0];
    e = &b.oke[1];
    e->hp = e->hp_max = 1000000;
    opt_give(e, 10, 30.0f, 0);
    e->energy = e->energy_max = 1e6f;
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, 1);
    ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
    int bent = 0;
    for (int f = 0; f < 300; f++) {
        battle_sim_step(&b, SW_DT);
        for (int i = 0; i < MAX_SHOTS; i++)
            bent += b.shots[i].live && b.shots[i].deflected;
    }
    if (verbose)
        printf("options: Projectile Deflector bent shots on %d shot-steps\n", bent);
    if (bent == 0)
        printf("FAIL options: the Projectile Deflector bent nothing\n"), fails++;
    return fails ? -1 : 1;
}

static int sonic_test(int verbose)
{
    static Battle b;
    sw_setup(&b, 0, 1, 45, 10);
    Oke *o = &b.oke[0];
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, 1);
    if (ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0) != 0) {
        printf("FAIL sonic: Select and Fire refused\n");
        return -1;
    }
    const Shot *wave = NULL;
    for (int f = 0; f < 300 && !wave; f++) {
        battle_sim_step(&b, SW_DT);
        for (int i = 0; i < MAX_SHOTS; i++)
            if (b.shots[i].live && b.shots[i].bullet == 0x2c)
                wave = &b.shots[i];
    }
    if (!wave) {
        printf("FAIL sonic: no wave left the gun\n");
        return -1;
    }
    int slot[4], n = 0;
    for (int i = 0; i < MAX_SHOTS && n < 4; i++)
        if (!b.shots[i].live)
            slot[n++] = i;
    if (n < 4)
        return -1;
    float ux = wave->vx, uy = wave->vy, l = hypotf(ux, uy);
    ux /= l;
    uy /= l;
    Shot *near = &b.shots[slot[0]], *mine = &b.shots[slot[1]], *far = &b.shots[slot[2]], *gun = &b.shots[slot[3]];
    for (int k = 0; k < 4; k++) {
        Shot *s = &b.shots[slot[k]];
        memset(s, 0, sizeof *s);
        s->live = true;
        s->owner = 1;
        s->from = 1;
        s->bullet = 26; /* a missile */
        s->mine = -1;
        s->target = -1;
        s->split_at = 3.4e38f;
        s->falloff_after = 3.4e38f;
        s->fuse = 3.4e38f;
        s->serial = 60000u + (uint32_t)k;
        float d = k == 2 ? 60.0f : 10.0f;
        s->x = wave->x + ux * d;
        s->y = wave->y + uy * d;
        s->z = wave->z;
    }
    gun->bullet = 0;
    mine->bullet = -1;
    mine->mine = 0;
    unturned(mine);
    mine->rounds = 1;
    mine->cool = 1.0f;
    battle_sim_step(&b, SW_DT);
    int fails = 0;
    if (near->live) {
        printf("FAIL sonic: an enemy missile 10 from the wave is still flying\n");
        fails++;
    }
    if (mine->live) {
        printf("FAIL sonic: a mine 10 from the wave did not blow up\n");
        fails++;
    }
    if (!far->live) {
        printf("FAIL sonic: a missile 60 from the wave ended\n");
        fails++;
    }
    if (!gun->live) {
        printf("FAIL sonic: a gun shot (no acceleration) 10 from the wave ended\n");
        fails++;
    }
    /* FUN_088125e0: the wave leaves effect 0x30 every 16 units it flies. */
    for (int f = 0; f < 15 && wave->live; f++)
        battle_sim_step(&b, SW_DT);
    int rings = 0;
    for (int i = 0; i < MAX_FX; i++)
        if (b.fx[i].live && b.fx[i].effect == 0x30 && fabsf(b.fx[i].dir[1]) < 0.5f &&
            hypotf(b.fx[i].dir[0], b.fx[i].dir[2]) > 0.5f)
            rings++;
    float flown = wave->age * hypotf(wave->vx, wave->vy);
    if (rings < 2 || rings > (int)(flown / 16.0f) + 2) {
        printf("FAIL sonic: %d wave rings (effect 0x30) for %.0f units flown\n", rings, flown);
        fails++;
    } else if (verbose)
        printf("sonic: %d wave rings (effect 0x30) for %.0f units flown\n", rings, flown);
    if (verbose && !fails)
        printf("sonic: wave cleared the missile and the mine within 30, left the gun shot and the far missile\n");
    return fails ? -1 : 1;
}

/* The biggest Select and Fire range step: a full circle out to the field's edge. */
static PgChipRange sw_range(void)
{
    int step = 0;
    while (step < 63 && battle_range_distance(step + 1) > battle_range_distance(step))
        step++;
    PgChipRange r = {{0, 180, (uint8_t)step, 0}};
    return r;
}

/* The angle between the aim bone's +z (the axis UpdateTurret turns towards the
 * target) and the line from that bone to the target's bone 0, in the body's frame. */
static float sw_aim_off(const Oke *o, const Oke *e, int bone)
{
    const OkeScripts *sc = o->motion.s, *es = e->motion.s;
    float fr[12], tp[3] = {0.0f, 0.0f, 0.0f};
    if (!sc || !oke_skel_frame(sc, &o->motion.cur, bone, fr))
        return -1.0f;
    if (es)
        oke_skel_bone(es, &e->motion.cur, 0, tp);
    float d = hypotf(e->x - o->x, e->y - o->y);
    float to[3] = {-fr[9], tp[1] + e->motion.h - o->motion.h - fr[10], d - fr[11]};
    float z[3] = {fr[6], fr[7], fr[8]};
    return angle_deg(z, to);
}

/* What one case saw: shots by bullet row (and mines), how they ended, the first
 * primary shot's start. Shots are noted when the scan finds them after a step or,
 * for one that ends in the step it was made in, when it ends. */
typedef struct SweepRun {
    Battle *b;
    const Oke *o;
    int bullet, disp, fire_slot;
    int born[BATTLE_BULLET_ROWS + 1], ended_oke[BATTLE_BULLET_ROWS], ended_ground[BATTLE_BULLET_ROWS];
    int primaries;
    float start_off, muzzle_reach, start_under;
    int hp_before, blast_missed, blast_seen; /* the enemy's HP before the step */
    uint8_t seen[1 << 16]; /* by serial */
} SweepRun;
static SweepRun g_sw;

static void sw_birth(const Shot *s)
{
    SweepRun *r = &g_sw;
    if (r->seen[s->serial & 0xFFFF])
        return;
    r->seen[s->serial & 0xFFFF] = 1;
    if (s->mine >= 0)
        r->born[BATTLE_BULLET_ROWS]++;
    else if (s->bullet >= 0 && s->bullet < BATTLE_BULLET_ROWS)
        r->born[s->bullet]++;
    bool primary = r->disp != 10 ? s->mine == r->disp : s->bullet == r->bullet;
    if (!primary || s->owner != 0 || r->primaries++ > 0)
        return;
    /* how far from the mount bone it started (the muzzle is the bone moved by the
     * WEAPON2 offset, a multi-barrel mount stepping half its width and height):
     * back along its flight to where it was put down */
    const Oke *o = r->o;
    const OkeScripts *sc = o->motion.s;
    float bp[3], fp[2];
    if (sc && r->fire_slot < OKE_MOUNTS && sc->mount_bone[r->fire_slot] >= 0 &&
        oke_skel_bone(sc, &o->motion.cur, sc->mount_bone[r->fire_slot], bp)) {
        oke_body_to_field(o->x, o->y, o->heading, bp, fp);
        const Battle *b = r->b;
        float gz = b->ground ? b->ground(b->ground_user, o->x, o->y) : 0.0f;
        float d[3] = {s->x - s->vx * s->age - fp[0], s->z - s->vz * s->age - (bp[1] + o->motion.h + gz),
                      s->y - s->vy * s->age - fp[1]};
        r->start_off = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        float sx = s->x - s->vx * s->age, sy = s->y - s->vy * s->age;
        r->start_under = (b->ground ? b->ground(b->ground_user, sx, sy) : 0.0f) - (s->z - s->vz * s->age);
        const float *ofs = sc->mount_ofs[r->fire_slot], *sp = sc->mount_spread[r->fire_slot];
        r->muzzle_reach = sqrtf(ofs[0] * ofs[0] + ofs[1] * ofs[1] + ofs[2] * ofs[2]) + 0.5f * (sp[0] + sp[1]) + 1.5f;
        if (s->mine >= 0 && !s->hover && s->mstate != 0) {
            /* a ground mine thrown down along a low mount lands in its first frame:
             * stopped there, it can't be traced back, so it must lie within one
             * frame's throw (the dispenser's +0x2c a frame) of the muzzle */
            uint32_t bits = gamedata_word(0x003C78DCu + (uint32_t)s->mine * 0x34u + 0x2cu, 0);
            float per_frame;
            memcpy(&per_frame, &bits, sizeof per_frame);
            r->muzzle_reach += per_frame * s->age * 30.0f;
        }
    }
}

static void sw_shot_end(void *user, const Shot *s, int why)
{
    (void)user;
    sw_birth(s);
    if (s->mine >= 0 || s->bullet < 0 || s->bullet >= BATTLE_BULLET_ROWS)
        return;
    if (why == SHOT_END_OKE)
        g_sw.ended_oke[s->bullet]++;
    else if (why == SHOT_END_GROUND) {
        g_sw.ended_ground[s->bullet]++;
        const Battle *b = g_sw.b;
        const Oke *e = &b->oke[1];
        float gz = b->ground ? b->ground(b->ground_user, s->x, s->y) : 0.0f;
        if ((SW_FLAGS(s->bullet) & 0x20) && SW_KIND(s->bullet) != 0x11 && e->hp > 0 &&
            hypotf(e->x - s->x, e->y - s->y) < 20.0f && fabsf(s->z - gz) < 5.0f) {
            g_sw.blast_seen++;
            if (e->hp == g_sw.hp_before)
                g_sw.blast_missed++;
        }
    }
}

static void sweep_case(SweepCase *c, PgChipRange range)
{
    static Battle b;
    int w = c->weapon, slot = c->slot;
    int bullet = SW_WEAPON(w, 8), disp = SW_WEAPON(w, 12);
    bool launcher = SW_WEAPON(w, 4) == 9;
    sw_setup(&b, c->body, slot, w, 10);
    Oke *o = &b.oke[0], *e = &b.oke[1];
    const OkeScripts *sc = o->motion.s;
    int fire_slot = slot;
    if (launcher) /* the volley leaves from the pod's mount (slot 4; 5 on body 35) */
        fire_slot = c->body == 0x23 ? 5 : 4;
    if (!sc || fire_slot >= OKE_MOUNTS || sc->mount_bone[fire_slot] < 0) {
        sw_fail(c, SW_MOUNT, "mount %d has no WEAPON2 bone", fire_slot + 1);
        if (sc && fire_slot != slot && slot < OKE_MOUNTS && sc->mount_bone[slot] >= 0)
            fire_slot = slot; /* the port then fires from the slot's own mount */
    }
    int aim = sc && slot < OKE_MOUNTS ? sc->mount_aim[slot] : -1;
    bool can_aim = false;
    if (sc && aim > 0 && aim < sc->n_bones)
        for (int k = 0; k < 2; k++)
            can_aim |= sc->lim[aim][0][k] != 0.0f || sc->lim[aim][1][k] != 0.0f;
    SweepRun *r = &g_sw;
    memset(r, 0, sizeof *r);
    r->b = &b;
    r->o = o;
    r->bullet = bullet;
    r->disp = disp;
    r->fire_slot = fire_slot;
    r->start_off = -1.0f;
    b.shot_end = sw_shot_end;
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, slot);
    int res = ops->select_fire(&o->base, range, slot + 1, 1, 0, 0);
    if (res != 0)
        sw_fail(c, SW_FIRE, "Select and Fire refused (0x%x)", res);
    int pellets = sw_word(0x003D1A24u + (uint32_t)w * 20u, 1);
    if (pellets < 1)
        pellets = 1;
    int fx_count[64] = {0};
    float best_aim = 1e9f;
    bool at_stop = false; /* the bone turned as far as its PARTS2 limits let it */
    int fx_next = b.fx_next, quiet = 0;
    for (int f = 0; f < (int)(40.0f / SW_DT); f++) {
        r->hp_before = e->hp;
        battle_sim_step(&b, SW_DT);
        for (; fx_next < b.fx_next; fx_next++) {
            const BattleFx *x = &b.fx[fx_next % MAX_FX];
            if (x->effect >= 0 && x->effect < 64)
                fx_count[x->effect]++;
            if (!sw_finite3(x->x, x->h, x->y))
                sw_fail(c, SW_NAN, "effect 0x%02x at a NaN point", x->effect);
        }
        if (can_aim && o->aim_w >= 0.99f && f * SW_DT < 8.0f && (o->firing == slot || o->readied == slot)) {
            float a = sw_aim_off(o, e, aim);
            if (a >= 0.0f)
                best_aim = fminf(best_aim, a);
            for (int k = 0; k < 2; k++)
                at_stop |= fabsf(o->mount_turn[slot][k] - sc->lim[aim][0][k]) < 0.01f ||
                           fabsf(o->mount_turn[slot][k] - sc->lim[aim][1][k]) < 0.01f;
        }
        int live = 0;
        for (int i = 0; i < MAX_SHOTS; i++) {
            const Shot *s = &b.shots[i];
            if (!s->live)
                continue;
            live++;
            sw_birth(s);
            if (!sw_finite3(s->x, s->y, s->z) || !sw_finite3(s->vx, s->vy, s->vz))
                sw_fail(c, SW_NAN, "bullet %d at a NaN point or speed", s->bullet);
            int m[2];
            if (battle_shot_models(s, m) == 0 || (!(m[0] >= 0 && sw_model_ok(m[0])) && !(m[1] >= 0 && sw_model_ok(m[1]))))
                sw_fail(c, SW_MODEL, "%s %d has no model (drawn as a line)", s->mine >= 0 ? "mine" : "bullet",
                        s->mine >= 0 ? s->mine : s->bullet);
            if (s->mine < 0 && s->age > 20.0f)
                sw_fail(c, SW_STUCK, "bullet %d still flying after %.0f s", s->bullet, s->age);
        }
        quiet = live == 0 && o->firing < 0 && o->pod_rounds <= 0 ? quiet + 1 : 0;
        if (f * SW_DT > 4.0f && quiet > 15)
            break;
    }
    if (r->primaries == 0) {
        sw_fail(c, SW_FIRE, "nothing left the gun in 40 s");
        return;
    }
    /* one round: GetWeaponNum bullets (a dispenser's one mine) */
    int want = disp != 10 ? 1 : pellets;
    if (r->primaries != want)
        sw_fail(c, SW_COUNT, "%d %s for one round, the table says %d", r->primaries, disp != 10 ? "mines" : "bullets",
                want);
    if (r->start_off >= 0.0f && r->start_under > 0.05f)
        sw_fail(c, SW_MUZZLE, "first shot starts %.1f under the ground (the body's height?)", r->start_under);
    else if (r->start_off >= 0.0f && r->start_off > r->muzzle_reach)
        sw_fail(c, SW_MUZZLE, "first shot %.1f from the mount bone (muzzle within %.1f)", r->start_off,
                r->muzzle_reach);
    if (can_aim && best_aim > 20.0f && !at_stop)
        sw_fail(c, SW_AIM, best_aim > 1e8f ? "aim bone %d never raised" : "aim bone %d at best %.0f deg off the target",
                aim, best_aim);
    /* the effects the game plays for what happened */
    int mz = sw_muzzle_fx(w);
    if (mz >= 0 && fx_count[mz] == 0)
        sw_fail(c, SW_FX, "no muzzle flash 0x%02x", mz);
    if (disp != 10 && fx_count[0x22] == 0)
        sw_fail(c, SW_FX, "no launch smoke 0x22 for the mine");
    if (r->blast_missed > 0)
        sw_fail(c, SW_BLAST, "%d of %d ground blasts next to the enemy did it no harm", r->blast_missed,
                r->blast_seen);
    for (int k = 0; k < BATTLE_BULLET_ROWS; k++) {
        if (!r->born[k])
            continue;
        int child = SW_SPLITW(k, 2), n = SW_SPLITW(k, 3), sfx = SW_SPLITW(k, 0);
        if (child >= 0 && child < BATTLE_BULLET_ROWS && child != k && n > 0 && r->born[child] > 0) {
            if (r->born[child] % n != 0)
                sw_fail(c, SW_SPLIT, "bullet %d split into %d of bullet %d, its row says %d each", k,
                        r->born[child], child, n);
            if (sfx >= 0 && sfx < 0x31 && fx_count[sfx] == 0)
                sw_fail(c, SW_FX, "bullet %d split without its effect 0x%02x", k, sfx);
        }
        int gfx = SW_FXROW(k, 0x10), hfx = SW_FXROW(k, 0x0c);
        if (r->ended_ground[k] > 0 && gfx >= 0 && gfx < 64 && fx_count[gfx] == 0)
            sw_fail(c, SW_FX, "bullet %d met the ground without effect 0x%02x", k, gfx);
        if (r->ended_ground[k] > 0 && (SW_FLAGS(k) & 0x20) && fx_count[0x10] == 0)
            sw_fail(c, SW_FX, "bullet %d (flag 0x20) met the ground without blast 0x10", k);
        if (r->ended_oke[k] > 0 && hfx >= 0 && hfx < 64 && fx_count[hfx] == 0)
            sw_fail(c, SW_FX, "bullet %d hit without effect 0x%02x", k, hfx);
        if (r->ended_oke[k] > 0 && (SW_FLAGS(k) & 0x20) && fx_count[0x30] == 0)
            sw_fail(c, SW_FX, "bullet %d (flag 0x20) hit without blast 0x30", k);
    }
}

/* The Lightning Stunner (weapon 23, bullet 0x16: flag 4, rate 100) lobs its shells
 * onto the target OKE (FUN_08811940 -> FUN_0881efcc) and a shell that lands on the
 * body stuns it. Fired at a standing OKE 50, 100 and 150 ahead from body 1's pod, a
 * volley a range: at least one shell of all of them must hit and stun (the shells'
 * 8 degree cone lets some land beside the body, as in the game). */
static int stunner_test(int verbose)
{
    static Battle b;
    static const float k_ahead[] = {50.0f, 100.0f, 150.0f};
    int hits = 0, stuns = 0, fired = 0;
    for (size_t k = 0; k < sizeof k_ahead / sizeof k_ahead[0]; k++) {
        g_sw_ahead = k_ahead[k];
        sw_setup(&b, 1, 0, 23, 40);
        g_sw_ahead = SW_AHEAD;
        Oke *o = &b.oke[0], *e = &b.oke[1];
        const PgChipTargetOps *ops = o->base.ops;
        ops->start_reticle(&o->base, 0);
        int h = 0, st = 0;
        bool was = false;
        for (int f = 0; f < (int)(20.0f / SW_DT); f++) {
            if (o->firing < 0 && o->pod_rounds <= 0 && f % 15 == 0)
                ops->select_fire(&o->base, sw_range(), 1, 1, 0, 0);
            int hp = e->hp;
            battle_sim_step(&b, SW_DT);
            h += e->hp < hp;
            bool now = e->stun_left > 0.0f;
            st += now && !was;
            was = now;
        }
        if (verbose)
            printf("  stunner at %3.0f: %d shells, %d hits, %d stuns\n", k_ahead[k], o->shots_fired, h, st);
        hits += h;
        stuns += st;
        fired += o->shots_fired;
    }
    bool ok = fired > 0 && hits > 0 && stuns > 0;
    if (verbose || !ok)
        printf("%s Lightning Stunner: %d shells, %d hits, %d stuns\n", ok ? "  " : "FAIL", fired, hits, stuns);
    return ok ? 0 : 1;
}

/* --damage-log: the scene's damage history (COkeDamageHistory, FUN_0883d7f4 ->
 * FUN_089ecf80), which the HUD's HIT / DAMAGE list sums: each step's list holds only
 * that step's losses, a shell's hit is recorded with the shooter as the attacker and
 * its amount is the HP the target lost; overheating is recorded without an attacker. */
static int damage_log_test(int verbose)
{
    static Battle b;
    g_sw_ahead = 50.0f;
    sw_setup(&b, 1, 0, 23, 40);
    g_sw_ahead = SW_AHEAD;
    Oke *o = &b.oke[0], *e = &b.oke[1];
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, 0);
    int hits = 0, bad = 0;
    for (int f = 0; f < (int)(20.0f / SW_DT); f++) {
        if (o->firing < 0 && o->pod_rounds <= 0 && f % 15 == 0)
            ops->select_fire(&o->base, sw_range(), 1, 1, 0, 0);
        int hp = e->hp;
        battle_sim_step(&b, SW_DT);
        int sum = 0;
        for (int k = 0; k < b.n_dmg_log; k++) {
            const BattleDamage *d = &b.dmg_log[k];
            if (d->victim == 1 && d->attacker == 0)
                sum += d->amount;
            else if (d->victim != 1 || d->attacker != -1)
                bad++;
        }
        if (e->hp > 0 && sum != hp - e->hp)
            bad++;
        hits += sum > 0;
    }
    /* overheating (FUN_0884fa9c): 1 a step, no attacker */
    int n0 = 0;
    e->heat = e->heat_max * 2; /* (the step cools it first) */
    battle_sim_step(&b, SW_DT);
    for (int k = 0; k < b.n_dmg_log; k++)
        n0 += b.dmg_log[k].victim == 1 && b.dmg_log[k].attacker == -1 && b.dmg_log[k].amount >= 1;
    bool ok = hits > 0 && bad == 0 && n0 == 1;
    if (verbose || !ok)
        printf("%s damage log: %d steps with hits by OKE 0, %d wrong entries, overheat entries %d\n", ok ? "  " : "FAIL",
               hits, bad, n0);
    return ok ? 1 : -1;
}

/* --aim-part: where an OKE is aimed at (FUN_0883e2c4). Without a sight location the
 * centre of the target's BODYBONE bone's boxes; with Change Sight Location's part
 * (+0x9f80) the boxes of that weapon mount's bone while a weapon is fitted there and
 * the part has HP, else the body again. A fired bullet carries the part (+0x1ac). */
static int aim_part_test(int verbose)
{
    static Battle b;
    int fails = 0;
    sw_setup(&b, 1, 0, 23, 10);
    Oke *o = &b.oke[0], *e = &b.oke[1];
    battle_sim_step(&b, SW_DT);
    const OkeScripts *sc = e->motion.s;
    if (!sc || sc->body_bone < 0) {
        printf("FAIL aim part: the target body %d has no BODYBONE line\n", sc ? sc->body : -1);
        return -1;
    }
    float body[3], p[3];
    if (!battle_aim_point(&b, 1, -1, body)) {
        printf("FAIL aim part: no aim point on the target\n");
        return -1;
    }
    int part = -1;
    for (int k = 0; k < 5 && part < 0; k++)
        if (e->weapon[k] != 0 && sc->mount_bone[k] >= 0 && sc->mount_bone[k] != sc->body_bone &&
            e->part_hp[sc->mount_bone[k]] > 0)
            part = k;
    if (part < 0) {
        printf("FAIL aim part: the target has no weapon mount apart from its body bone\n");
        return -1;
    }
    battle_aim_point(&b, 1, part, p);
    float d = sqrtf((p[0] - body[0]) * (p[0] - body[0]) + (p[1] - body[1]) * (p[1] - body[1]) +
                    (p[2] - body[2]) * (p[2] - body[2]));
    bool moved = d > 0.5f;
    if (verbose || !moved)
        printf("%s body %d: BODYBONE %d at (%.1f %.1f %.1f), W%d (bone %d) at (%.1f %.1f %.1f), %.1f apart\n",
               moved ? "  " : "FAIL", sc->body, sc->body_bone, body[0], body[1], body[2], part + 1,
               sc->mount_bone[part], p[0], p[1], p[2], d);
    fails += !moved;
    int keep = e->part_hp[sc->mount_bone[part]];
    e->part_hp[sc->mount_bone[part]] = 0;
    battle_aim_point(&b, 1, part, p);
    bool broken = p[0] == body[0] && p[1] == body[1] && p[2] == body[2];
    e->part_hp[sc->mount_bone[part]] = keep;
    int w = e->weapon[part];
    e->weapon[part] = 0;
    battle_aim_point(&b, 1, part, p);
    bool empty = p[0] == body[0] && p[1] == body[1] && p[2] == body[2];
    e->weapon[part] = w;
    if (verbose || !broken || !empty)
        printf("%s W%d broken -> %s, no weapon -> %s\n", broken && empty ? "  " : "FAIL", part + 1,
               broken ? "body" : "STILL THE PART", empty ? "body" : "STILL THE PART");
    fails += !broken + !empty;
    /* a shot fired with the sight on that part carries it */
    o->sight_part = part;
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, 0);
    ops->select_fire(&o->base, sw_range(), 1, 1, 0, 0);
    int carried = -2;
    for (int f = 0; f < (int)(6.0f / SW_DT) && carried == -2; f++) {
        battle_sim_step(&b, SW_DT);
        for (int i = 0; i < MAX_SHOTS; i++)
            if (b.shots[i].live && b.shots[i].mine < 0 && !b.shots[i].melee) {
                carried = b.shots[i].target_part;
                break;
            }
    }
    if (verbose || carried != part)
        printf("%s shot fired with sight location W%d carries part %d\n", carried == part ? "  " : "FAIL", part + 1,
               carried);
    fails += carried != part;
    printf("aim-part: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --bullet-boxes: a bullet meets an OKE where its step (old -> new position) enters
 * one of the OKE's 3D hit boxes (CBattleScene::Collision FUN_08865a2c, FUN_08b0ad60),
 * not anywhere over its footprint; only the shooter is left out, for the bullet's
 * first 0.3 s, so a team-mate's bullet hits. Then Avalanche (weapon 54) against a
 * flyer (body 27, Mockingbird) 80 ahead: how many bomblets hit (printed only: the
 * PPSSPP side is compared on Windows). */
static uint32_t g_bb_serial;
static int g_bb_why, g_bb_bomblet_hits;
static void bb_end(void *user, const Shot *s, int why)
{
    (void)user;
    if (s->serial == g_bb_serial)
        g_bb_why = why;
    if (s->bullet == 73 && why == SHOT_END_OKE)
        g_bb_bomblet_hits++;
}

/* One bullet `ahead` before OKE 1 at `height` over its ground, flying through it
 * along the line from OKE 0; returns how it ended (0 = still flying after 1 s). */
static int bb_shot(Battle *b, int owner, int from, float age, float height, float ahead)
{
    Oke *o = &b->oke[0], *e = &b->oke[1];
    float dx = e->x - o->x, dy = e->y - o->y, l = hypotf(dx, dy);
    dx /= l;
    dy /= l;
    Shot *s = NULL;
    for (int i = 0; i < MAX_SHOTS && !s; i++)
        if (!b->shots[i].live)
            s = &b->shots[i];
    if (!s)
        return -1;
    memset(s, 0, sizeof *s);
    s->live = true;
    s->owner = owner;
    s->from = from;
    s->bullet = 0;
    s->mine = -1;
    s->target = -1;
    s->attack = 1;
    s->split_at = 3.4e38f;
    s->falloff_after = 3.4e38f;
    s->fuse = 3.4e38f;
    s->age = age;
    s->serial = g_bb_serial = 70000u + (uint32_t)(b->tick & 0xFFFF);
    s->x = e->x - dx * ahead;
    s->y = e->y - dy * ahead;
    s->z = ground_at_test(b, e->x, e->y) + height;
    s->vx = dx * 150.0f;
    s->vy = dy * 150.0f;
    g_bb_why = 0;
    for (int f = 0; f < 30 && s->live; f++)
        battle_sim_step(b, SW_DT);
    if (s->live)
        s->live = false;
    return g_bb_why;
}

static int bullet_boxes_test(int verbose)
{
    static Battle b;
    int fails = 0;
    sw_setup(&b, 1, 0, 0, 0);
    b.shot_end = bb_end;
    battle_sim_step(&b, SW_DT);
    Oke *e = &b.oke[1];
    float lo[3], hi[3];
    oke_bounds(e, lo, hi);
    if (!e->motion.skel_ok || hi[1] - lo[1] < 2.0f) {
        printf("FAIL bullet boxes: the target has no hit boxes\n");
        return -1;
    }
    float mid = (lo[1] + hi[1]) * 0.5f;
    struct {
        const char *what;
        int owner, from;
        float age, height, ahead;
        bool hit;
    } k_case[] = {
        {"enemy bullet through the body", 0, 0, 1.0f, mid, 15.0f, true},
        {"enemy bullet 5 over the top box", 0, 0, 1.0f, hi[1] + 5.0f, 15.0f, false},
        {"enemy bullet 30 over the top box", 0, 0, 1.0f, hi[1] + 30.0f, 15.0f, false},
        {"team-mate's bullet through the body", 1, 0, 1.0f, mid, 15.0f, true},
        {"its own bullet, 0.3 s old or less", 1, 1, 0.0f, mid, 15.0f, false},
        {"its own bullet, 1 s old", 1, 1, 1.0f, mid, 15.0f, true},
    };
    for (size_t c = 0; c < sizeof k_case / sizeof k_case[0]; c++) {
        int why = bb_shot(&b, k_case[c].owner, k_case[c].from, k_case[c].age, k_case[c].height, k_case[c].ahead);
        bool ok = (why == SHOT_END_OKE) == k_case[c].hit;
        fails += !ok;
        if (verbose || !ok)
            printf("%s %-38s (height %5.1f, boxes %.1f..%.1f): %s\n", ok ? "  " : "FAIL", k_case[c].what,
                   k_case[c].height, lo[1], hi[1], why == SHOT_END_OKE ? "hit" : "missed");
    }
    /* Avalanche against a flyer 80 ahead */
    g_sw_enemy_body = 27;
    g_sw_ahead = 80.0f;
    sw_setup(&b, 1, 0, 54, 1);
    g_sw_ahead = SW_AHEAD;
    g_sw_enemy_body = -1;
    b.shot_end = bb_end;
    g_bb_bomblet_hits = 0;
    Oke *o = &b.oke[0];
    e = &b.oke[1];
    const PgChipTargetOps *ops = o->base.ops;
    ops->start_reticle(&o->base, 0);
    int bomblets = 0, dmg = 0;
    static uint32_t seen[MAX_SHOTS];
    memset(seen, 0, sizeof seen);
    for (int f = 0; f < (int)(15.0f / SW_DT); f++) {
        if (o->firing < 0 && f % 15 == 0 && bomblets == 0)
            ops->select_fire(&o->base, sw_range(), 1, 1, 0, 0);
        battle_sim_step(&b, SW_DT);
        for (int i = 0; i < MAX_SHOTS; i++)
            if (b.shots[i].live && b.shots[i].serial != seen[i]) {
                seen[i] = b.shots[i].serial;
                bomblets += b.shots[i].bullet == 73;
            }
        for (int k = 0; k < b.n_dmg_log; k++)
            if (b.dmg_log[k].victim == 1 && b.dmg_log[k].attacker == 0)
                dmg += b.dmg_log[k].amount;
    }
    printf("   Avalanche vs flyer (body %d, %.0f over the ground, 80 ahead): %d bomblets, %d hit it, %d damage "
           "(not compared with PPSSPP here)\n",
           e->motion.s ? e->motion.s->body : -1, e->motion.h, bomblets, g_bb_bomblet_hits, dmg);
    bool ok = bomblets > 0;
    fails += !ok;
    if (!ok)
        printf("FAIL bullet boxes: Avalanche let no bomblets go\n");
    printf("bullet-boxes: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --hit-reactions: what a hit does to the target after its damage (FUN_0884d284).
 * 1. A flinching hit starts the flinch again even while one plays (SetScript ->
 *    FUN_0884321c restarts the reaction scripts 0x57-0x60), so hit after hit keeps the
 *    target staggering.
 * 2. The flinch's side, by the game's own rule: f = yaw(shot) - yaw(body), yaw =
 *    atan2(x, z) with the field's (x, y) as the game's (x, z); |f| > 135 0x57, < 45
 *    0x58, f <= 45 0x5a, else 0x59.
 * 3. The knock-back turns 30 degrees towards the line from the hit point to the
 *    body's centre when that line is more than 30 degrees off the shot (FUN_08842a94).
 * 4. No flinch while a script's lift runs (+0xb640, 0x20e).
 * Knock Down is off for the test, so a big hit flinches instead of falling. */
static float g_hr_hit[2];
static int g_hr_why;
static float g_hr_vz;     /* the shot's climb, units a second (0: level) */
static float g_hr_v[3];   /* the shot's velocity when it ended */
static void hr_end(void *user, const Shot *s, int why)
{
    (void)user;
    g_hr_why = why;
    g_hr_v[0] = s->vx;
    g_hr_v[1] = s->vz;
    g_hr_v[2] = s->vy;
}

/* One bullet of `attack` flying along field direction `deg` (0 = -y, 90 = +x, the
 * port's heading) through a point `lateral` to the right of OKE 1's centre, at the
 * height of its boxes' middle. Returns how it ended. */
static int hr_shot(Battle *b, float deg, float lateral, int attack, float height)
{
    Oke *e = &b->oke[1];
    float d[2] = {sinf(deg * 0.017453292f), -cosf(deg * 0.017453292f)}, r[2] = {-d[1], d[0]};
    Shot *s = NULL;
    for (int i = 0; i < MAX_SHOTS && !s; i++)
        if (!b->shots[i].live)
            s = &b->shots[i];
    if (!s)
        return -1;
    memset(s, 0, sizeof *s);
    s->live = true;
    s->owner = 0;
    s->from = 0;
    s->bullet = 0;
    s->mine = -1;
    s->target = -1;
    s->attack = attack;
    s->split_at = 3.4e38f;
    s->falloff_after = 3.4e38f;
    s->fuse = 3.4e38f;
    s->age = 1.0f;
    s->x = e->x + r[0] * lateral - d[0] * 12.0f;
    s->y = e->y + r[1] * lateral - d[1] * 12.0f;
    s->z = ground_at_test(b, e->x, e->y) + height - g_hr_vz * 12.0f / 150.0f;
    s->vx = d[0] * 150.0f;
    s->vy = d[1] * 150.0f;
    s->vz = g_hr_vz;
    g_hr_why = 0;
    for (int f = 0; f < 10 && s->live && g_hr_why == 0; f++) {
        int fx0 = b->fx_next;
        battle_sim_step(b, SW_DT);
        /* the hit point: the impact effect, the last one the hit adds */
        if (g_hr_why == SHOT_END_OKE && b->fx_next != fx0) {
            const BattleFx *fx = &b->fx[(b->fx_next + MAX_FX - 1) % MAX_FX];
            g_hr_hit[0] = fx->x;
            g_hr_hit[1] = fx->y;
        }
    }
    s->live = false;
    return g_hr_why;
}

static void hr_setup(Battle *b)
{
    sw_setup(b, 1, 0, 0, 0);
    b->shot_end = hr_end;
    b->damage_off[0] = true; /* Knock Down off: big hits flinch */
    b->oke[0].x -= 200.0f;   /* the shooter well out of the way */
    battle_sim_step(b, SW_DT);
}

static int hit_reactions_test(int verbose)
{
    static Battle b;
    int fails = 0;
    hr_setup(&b);
    Oke *e = &b.oke[1];
    float lo[3], hi[3];
    oke_bounds(e, lo, hi);
    float mid = (lo[1] + hi[1]) * 0.5f;
    /* 1. restart */
    {
        int why = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
        int alone = 0, left = 0;
        while (oke_flinching(e) && alone < 90) {
            battle_sim_step(&b, SW_DT);
            alone++;
        }
        /* the script alone keeps the body from orders (FUN_088437d4): Move is taken the
         * frame after it ends. PPSSPP: body 14 flinches 10 frames and may walk again; the
         * port refused for 1.5 s until 2026-12-27 */
        int moved = e->base.ops->move(&e->base, 2, 20);
        hr_setup(&b);
        e = &b.oke[1];
        hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
        int refused = e->base.ops->move(&e->base, 2, 20);
        for (int f = 0; f < alone - 3; f++)
            battle_sim_step(&b, SW_DT);
        /* such a hit throws the body off the field, faster than the bullet flies: back to a stand */
        e->x = 360.0f, e->y = 200.0f, e->motion.vx = e->motion.vy = 0.0f;
        int why2 = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
        while (oke_flinching(e) && left < 90) {
            battle_sim_step(&b, SW_DT);
            left++;
        }
        bool ok = why == SHOT_END_OKE && why2 == SHOT_END_OKE && alone > 5 && alone < 30 && left > 5;
        fails += !ok;
        if (verbose || !ok)
            printf("%s a second big hit near the end of a flinch starts it again: %d frames alone, %d after the second\n",
                   ok ? "  " : "FAIL", alone, left);
        ok = refused != 0 && moved == 0;
        fails += !ok;
        if (verbose || !ok)
            printf("%s Move during a flinch answers %d (want a refusal), right after it %d (want 0)\n", ok ? "  " : "FAIL", refused,
                   moved);
    }
    /* the box round the tilted body has the game's sizes (FUN_08b0c9a8: a box's half
     * height is its up axis's half size times that axis's three parts added up), not the
     * true ones; PPSSPP's wall touches agree with it on 118 of 119 frames, 2026-12-27 */
    {
        hr_setup(&b);
        e = &b.oke[1];
        hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
        float worst = 0.0f, apart = 0.0f;
        int frames = 0;
        for (; oke_flinching(e) && frames < 60; frames++) {
            OkeObb box[OKE_BOXES];
            int n = oke_skel_boxes(e->motion.s, &e->motion.cur, box);
            float want = -1e9f, round = -1e9f;
            for (int i = 0; i < n; i++) {
                float f[2], sum = fabsf(box[i].ax[1][1]), up = 0.0f;
                oke_body_to_field(0.0f, 0.0f, e->heading, box[i].ax[1], f);
                sum += fabsf(f[0]) + fabsf(f[1]);
                for (int a = 0; a < 3; a++)
                    up += fabsf(box[i].ax[a][1]) * box[i].h[a];
                want = fmaxf(want, box[i].c[1] + box[i].h[1] * sum + e->motion.h);
                round = fmaxf(round, box[i].c[1] + up + e->motion.h);
            }
            oke_bounds(e, lo, hi);
            worst = fmaxf(worst, fabsf(hi[1] - want));
            apart = fmaxf(apart, fabsf(want - round));
            battle_sim_step(&b, SW_DT);
        }
        bool ok = frames > 5 && worst < 0.001f && apart > 0.05f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s the outline's top in a flinch, %d frames: off the game's by at most %.4f (want 0), the true box up to %.2f away\n",
                   ok ? "  " : "FAIL", frames, worst, apart);
    }
    /* 2. the side, shots from eight directions round the body */
    for (int k = 0; k < 8; k++) {
        hr_setup(&b);
        e = &b.oke[1];
        float deg = e->heading + 22.5f + 45.0f * (float)k;
        float sv = sinf(deg * 0.017453292f), sz = -cosf(deg * 0.017453292f);
        float bv = sinf(e->heading * 0.017453292f), bz = -cosf(e->heading * 0.017453292f);
        float f = (atan2f(sv, sz) - atan2f(bv, bz)) / 0.017453292f;
        while (f > 180.0f)
            f -= 360.0f;
        while (f < -180.0f)
            f += 360.0f;
        int want = fabsf(f) > 135.0f ? 0x57 : fabsf(f) < 45.0f ? 0x58 : f <= 45.0f ? 0x5a : 0x59;
        int why = hr_shot(&b, deg, 0.0f, 3000, mid);
        int got = e->motion.script;
        bool ok = why == SHOT_END_OKE && got == want;
        fails += !ok;
        if (verbose || !ok)
            printf("%s shot travelling %5.1f off the body's facing (game f %6.1f): script 0x%x (want 0x%x)\n",
                   ok ? "  " : "FAIL", 22.5f + 45.0f * (float)k, f, got, want);
    }
    /* 3. the knock-back's turn, a hit off to either side of the centre */
    int turned = 0;
    for (int k = 0; k < 4; k++) {
        hr_setup(&b);
        e = &b.oke[1];
        /* 0.9 off the centre the line to it is about 37 degrees off the shot, 0.6
         * about 27 (the push then goes along that line) */
        static const float k_lat[4] = {0.9f, -0.9f, 0.6f, -0.9f};
        float deg = e->heading + (k < 3 ? 180.0f : 90.0f);
        float lat = k_lat[k];
        int why = hr_shot(&b, deg, lat, 3000, mid);
        float dx = sinf(deg * 0.017453292f), dy = -cosf(deg * 0.017453292f);
        float ox = e->x - g_hr_hit[0], oy = e->y - g_hr_hit[1], ol = hypotf(ox, oy);
        float px = e->push_x, py = e->push_y, pl = hypotf(px, py);
        if (why != SHOT_END_OKE || ol < 1e-3f || pl < 1e-3f) {
            printf("FAIL knock-back case %d: no hit or no push (why %d, push %.1f)\n", k, why, pl);
            fails++;
            continue;
        }
        ox /= ol;
        oy /= ol;
        px /= pl;
        py /= pl;
        float off = acosf(fminf(1.0f, dx * ox + dy * oy)) / 0.017453292f;
        float side_o = dx * oy - dy * ox, side_p = dx * py - dy * px;
        float turn = acosf(fminf(1.0f, dx * px + dy * py)) / 0.017453292f;
        bool ok;
        if (off > 30.0f) {
            turned++;
            ok = side_o * side_p > 0.0f && fabsf(turn - 30.0f) < 1.0f;
        } else {
            ok = fabsf(px - ox) < 1e-3f && fabsf(py - oy) < 1e-3f;
        }
        fails += !ok;
        if (verbose || !ok)
            printf("%s hit %.1f to the %s, centre line %.1f off the shot: push turned %.1f towards %s\n", ok ? "  " : "FAIL",
                   fabsf(lat), lat > 0 ? "right" : "left", off, turn, side_o * side_p > 0.0f ? "it" : "the other side");
    }
    if (turned == 0) {
        printf("FAIL knock-back: no case had the centre line more than 30 degrees off the shot\n");
        fails++;
    }
    /* 5. the knock-back takes the damage before it's rounded down, and the spin
     * (FUN_0884d284) is (hit - bone 0) / 3 across the ground crossed with the shot's
     * direction normalised in 3D x f, scaled to at most 100, upright part kept
     * (PPSSPP, body 27 at Ferdiad: the port's spins were 1% too big, the cosine of
     * the shot's pitch, and its pushes 0.6% too small, 58 for 58.36). */
    {
        hr_setup(&b);
        e = &b.oke[1];
        g_hr_vz = 150.0f * tanf(10.0f * 0.017453292f);
        int hp0 = e->hp;
        int why = hr_shot(&b, e->heading + 180.0f, 0.5f, 2345, mid);
        g_hr_vz = 0.0f;
        float b0[3];
        bool have = battle_bone_place(e, 0, b0);
        int t = e->stagger > 0 ? e->stagger : 40;
        float pl = hypotf(e->push_x, e->push_y), f = pl / 2500.0f, d = f * 3.0f * (float)t;
        int dmg = hp0 - e->hp;
        float l3 = sqrtf(g_hr_v[0] * g_hr_v[0] + g_hr_v[1] * g_hr_v[1] + g_hr_v[2] * g_hr_v[2]);
        float want = 0.0f;
        if (have && l3 > 0.0f) {
            float ax = (g_hr_hit[0] - b0[0]) / 3.0f, az = (g_hr_hit[1] - b0[2]) / 3.0f;
            float vx = g_hr_v[0] / l3 * f, vh = g_hr_v[1] / l3 * f, vy = g_hr_v[2] / l3 * f;
            float cx = -az * vh, cy = az * vx - ax * vy, cz = ax * vh, cl = sqrtf(cx * cx + cy * cy + cz * cz);
            float k = cl * 100.0f > 100.0f ? 100.0f : cl * 100.0f;
            want = cl > 0.001f ? -cy * k / cl : 0.0f;
        }
        bool ok = why == SHOT_END_OKE && have && dmg > 0 && d > (float)dmg + 0.01f && d < (float)dmg + 1.0f &&
                  fabsf(g_hr_v[1]) > 10.0f && fabsf(e->push_spin - want) < 1e-3f && fabsf(want) > 0.01f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s climbing shot (end %d): damage %d, push as %.2f (want the unrounded damage, between %d and %d), spin "
                   "%.4f (want %.4f, from bone 0 and the 3D direction)\n",
                   ok ? "  " : "FAIL", why, dmg, d, dmg, dmg + 1, e->push_spin, want);
    }
    /* 4. a lift running: no flinch */
    {
        hr_setup(&b);
        e = &b.oke[1];
        e->motion.push_t[4] = 1.0f;
        int why = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
        bool ok = why == SHOT_END_OKE && !oke_flinching(e);
        fails += !ok;
        if (verbose || !ok)
            printf("%s a big hit while a lift (0x20e) runs: %s\n", ok ? "  " : "FAIL",
                   oke_flinching(e) ? "flinched" : "no flinch");
    }
    /* 6. a flyer (+0xb6b0 4, body 25) is knocked down by every hit, even a small one
     * (FUN_0884d284); with Knock Down off it neither falls nor flinches. PPSSPP
     * (Windows, Avalanche on body 25): all 40 hits on a flyer that wasn't down put it
     * down; the port's before 2026-12-20 only 10 of 59. */
    for (int off = 0; off < 2; off++) {
        g_sw_enemy_body = 25;
        hr_setup(&b);
        g_sw_enemy_body = -1;
        b.damage_off[0] = off != 0;
        e = &b.oke[1];
        oke_bounds(e, lo, hi);
        float fmid = (lo[1] + hi[1]) * 0.5f; /* the bounds stand at its flight height */
        int why = hr_shot(&b, e->heading + 180.0f, 0.0f, 20, fmid);
        int mt = e->motion.move_type;
        bool ok = why == SHOT_END_OKE && mt == 4 &&
                  (off ? e->down_left <= 0.0f && e->motion.script != 0x57 : e->down_left > 0.0f);
        fails += !ok;
        if (verbose || !ok)
            printf("%s a small hit on a flyer (move type %d)%s: %s (script 0x%x, %.2f s down; hit %d)\n",
                   ok ? "  " : "FAIL", mt, off ? " with Knock Down off" : "",
                   e->down_left > 0.0f ? "knocked down" : "not knocked down", e->motion.script, e->down_left, why);
    }
    printf("hit-reactions: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --ragdoll: the knock-down ragdoll (CRagdoll at CBattleOke +0x20e0), part 1: the
 * set-up (FUN_08a39074, FUN_08a3ba3c), the throw (FUN_08a3b6d4) and the free flight
 * of a flyer (FUN_08a3c378). Numbers from the machine code, not compared with
 * PPSSPP:
 * 1. Each part's mass is its boxes' share of the card's weight by volume, so the
 *    parts with boxes add up to the weight; the first axis with both turn limits 0
 *    (Y, else X, else Z) is locked (flags 8 / 0x20 / 0x10).
 * 2. The throw speed is 70 at damage 30 to 100 at 200 (clamped), x 1.5 when the
 *    random number & 7 is 0, along the knock-back direction; the spin 720 degrees a
 *    second about a random axis.
 * 3. A flyer's ragdoll hovers and ends after 0.5 s (1 s when it falls: 0.5 s, then
 *    hover mode for 0.5 s more), standing up with script 0x60.
 * 4. In a battle a flyer's knock-down runs the ragdoll and stands up after it; a
 *    walker still uses the stand-in (its ground contacts aren't ported yet). */
static uint32_t g_rag_seq[8];
static int g_rag_n;
static uint32_t rag_test_rand(void *user)
{
    (void)user;
    return g_rag_seq[g_rag_n++ & 7];
}

static int ragdoll_test(int verbose)
{
    int fails = 0, bodies = 0;
    static Ragdoll r;
    /* 1. every body */
    for (int body = 0; body < 0x25; body++) {
        const OkeScripts *s = oke_scripts_get(body);
        if (!s)
            continue;
        if (!ragdoll_setup(&r, s, 9.8f, 2000.0f, 1, body)) {
            printf("FAIL body %d: no ragdoll\n", body);
            fails++;
            continue;
        }
        bodies++;
        float sum = 0.0f;
        int bad_flags = 0;
        for (int i = 0; i < r.n_parts; i++) {
            const RagPart *p = &r.part[i];
            sum += p->r.mass;
            uint32_t want = 0;
            if (s->lim[i][0][1] == 0.0f && s->lim[i][1][1] == 0.0f)
                want = 8;
            else if (s->lim[i][0][0] == 0.0f && s->lim[i][1][0] == 0.0f)
                want = 0x20;
            else if (s->lim[i][0][2] == 0.0f && s->lim[i][1][2] == 0.0f)
                want = 0x10;
            bad_flags += (p->flags & 0x38) != want;
        }
        bool ok = fabsf(sum - 2000.0f) < 0.5f && bad_flags == 0;
        fails += !ok;
        if ((verbose && body == 25) || !ok)
            printf("%s body %2d: %d parts, %d boxes, part masses add up to %.2f (want 2000), %d lock flags wrong\n",
                   ok ? "  " : "FAIL", body, r.n_parts, r.n_boxes, sum, bad_flags);
    }
    const OkeScripts *s25 = oke_scripts_get(25);
    if (!s25) {
        printf("FAIL: no scripts for body 25\n");
        return -1;
    }
    /* 2. the throw */
    static const struct { int dmg; uint32_t r0; float want; } k_throw[] = {
        {10, 1, 70.0f}, {30, 1, 70.0f}, {115, 1, 85.0f}, {200, 1, 100.0f}, {500, 1, 100.0f}, {30, 8, 105.0f},
        {200, 16, 150.0f},
    };
    float place[3] = {500.0f, 30.0f, 500.0f}, q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float dir[3] = {0.6f, 0.0f, 0.8f};
    OkeSkel pose;
    oke_skel_pose(s25, -1, &pose);
    for (size_t k = 0; k < sizeof k_throw / sizeof k_throw[0]; k++) {
        ragdoll_setup(&r, s25, 9.8f, 2000.0f, 4, 25);
        g_rag_n = 0;
        g_rag_seq[0] = k_throw[k].r0;
        g_rag_seq[1] = 0x4000; /* a quarter turn */
        g_rag_seq[2] = 0x1234;
        ragdoll_start(&r, 30.0f, false, k_throw[k].dmg, dir, place, q, &pose, rag_test_rand, NULL);
        float v = sqrtf(r.b.vel[0] * r.b.vel[0] + r.b.vel[1] * r.b.vel[1] + r.b.vel[2] * r.b.vel[2]);
        float w = sqrtf(r.b.spin[0] * r.b.spin[0] + r.b.spin[1] * r.b.spin[1] + r.b.spin[2] * r.b.spin[2]);
        bool along = fabsf(r.b.vel[0] - v * dir[0]) < 1e-3f && fabsf(r.b.vel[2] - v * dir[2]) < 1e-3f &&
                     fabsf(r.b.vel[1]) < 1e-6f;
        bool ok = fabsf(v - k_throw[k].want) < 1e-3f && along && fabsf(w - 720.0f * 0.017453292f) < 1e-3f &&
                  g_rag_n == 3;
        fails += !ok;
        if (verbose || !ok)
            printf("%s damage %3d, random & 7 = %u: thrown at %.3f (want %.0f) %s, spin %.2f deg/s (want 720), "
                   "%d random numbers (want 3)\n",
                   ok ? "  " : "FAIL", k_throw[k].dmg, k_throw[k].r0 & 7, v, k_throw[k].want,
                   along ? "along the push" : "NOT along the push", w / 0.017453292f, g_rag_n);
    }
    /* 3. free flight of a flyer */
    for (int fall = 0; fall < 2; fall++) {
        ragdoll_setup(&r, s25, 9.8f, 2000.0f, 4, 25);
        g_rag_n = 0;
        g_rag_seq[0] = 1;
        ragdoll_start(&r, 30.0f, fall != 0, 30, dir, place, q, &pose, rag_test_rand, NULL);
        int steps = 0;
        float lo = 1e9f, hi = -1e9f;
        while (!ragdoll_settled(&r) && steps < 300) {
            ragdoll_step(&r, 1.0f / 30.0f, true, NULL);
            steps++;
            lo = fminf(lo, r.place[1]);
            hi = fmaxf(hi, r.place[1]);
        }
        float qn = sqrtf(r.q[0] * r.q[0] + r.q[1] * r.q[1] + r.q[2] * r.q[2] + r.q[3] * r.q[3]);
        int want_lo = fall ? 30 : 15;
        bool upright = fabsf(r.q[0]) < 1e-5f && fabsf(r.q[2]) < 1e-5f && fabsf(qn - 1.0f) < 1e-4f;
        bool ok = steps >= want_lo && steps <= want_lo + 1 && ragdoll_getup(&r, NULL) == 0x60 && upright &&
                  isfinite(lo) && isfinite(hi);
        fails += !ok;
        if (verbose || !ok)
            printf("%s flyer %s: ends after %d frames (want %d-%d), stands up with 0x%x (want 0x60), facing %s, "
                   "root height %.2f..%.2f (started at 30)\n",
                   ok ? "  " : "FAIL", fall ? "falling" : "hovering", steps, want_lo, want_lo + 1,
                   ragdoll_getup(&r, NULL), upright ? "a yaw only" : "NOT a yaw only", lo, hi);
    }
    /* 4. in a battle */
    static Battle b;
    for (int k = 0; k < 2; k++) {
        g_sw_enemy_body = k == 0 ? 25 : -1;
        sw_setup(&b, 1, 0, 0, 0);
        g_sw_enemy_body = -1;
        b.shot_end = hr_end;
        b.oke[0].x -= 200.0f;
        for (int f = 0; f < 240; f++) /* 8 s: the flyer is up at its altitude */
            battle_sim_step(&b, SW_DT);
        Oke *e = &b.oke[1];
        float lo[3], hi[3];
        oke_bounds(e, lo, hi);
        float mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
        int why = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
        bool rag = e->rag_on, falling = (e->rag.flags & 0x200) != 0;
        int frames = 0;
        while (e->rag_on && frames < 600) {
            battle_sim_step(&b, SW_DT);
            frames++;
        }
        bool ok;
        if (k == 0) {
            /* the hit is seen a frame after the shot moves; the ragdoll ends on the
             * frame after it settles (FUN_0883e8a8) */
            ok = why == SHOT_END_OKE && rag && !e->rag_on && e->motion.script == 0x60 && e->down_left <= 0.0f &&
                 frames > 0 && frames * SW_DT < (falling ? 1.2f : 0.7f);
            /* a second knock-down of the same flyer, 2 s after it stood up: no frame
             * may move it farther than the fastest throw allows (150 x 1.5 / 30 = 7.5,
             * plus a margin). Windows, PR 230 first build: the root place carried over
             * from the first fall threw it 429-1441 units in one frame. */
            for (int f = 0; f < 60; f++)
                battle_sim_step(&b, SW_DT);
            oke_bounds(e, lo, hi);
            mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
            float px = e->x, py = e->y, pz = e->motion.h, jump = 0.0f;
            int why2 = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
            bool rag2 = e->rag_on;
            int frames2 = 0;
            for (;;) {
                float d = sqrtf((e->x - px) * (e->x - px) + (e->y - py) * (e->y - py) +
                                (e->motion.h - pz) * (e->motion.h - pz));
                jump = fmaxf(jump, d);
                px = e->x;
                py = e->y;
                pz = e->motion.h;
                if (!e->rag_on || frames2 >= 600)
                    break;
                battle_sim_step(&b, SW_DT);
                frames2++;
            }
            bool ok2 = why2 == SHOT_END_OKE && rag2 && !e->rag_on && jump < 12.0f;
            if (verbose || !ok2)
                printf("%s same flyer knocked down again: %s, up after %.2f s, biggest move in one frame %.1f "
                       "(want under 12)\n",
                       ok2 ? "  " : "FAIL", rag2 ? "ragdoll" : "NO ragdoll", frames2 * SW_DT, jump);
            fails += !ok2;
            if (verbose || !ok)
                printf("%s flyer (body 25) hit by 3000: %s, %s, up again %.2f s later (want under %.1f) with "
                       "script 0x%x (want 0x60), height %.1f, place (%.1f, %.1f)\n",
                       ok ? "  " : "FAIL", rag ? "ragdoll" : "NO ragdoll", falling ? "falling" : "hovering",
                       frames * SW_DT, falling ? 1.2f : 0.7f,
                       e->motion.script, e->motion.h, e->x, e->y);
        } else {
            ok = why == SHOT_END_OKE && rag && !e->rag_on && e->motion.h == 0.0f && frames > 0 && frames < 90;
            if (verbose || !ok)
                printf("%s ground body (move type %d) hit by 3000: %s, up again %.2f s later with 0x%x, height %.2f "
                       "(want 0: put on the ground)\n",
                       ok ? "  " : "FAIL", e->motion.move_type, rag ? "ragdoll" : "NO ragdoll", frames * SW_DT,
                       e->motion.script, e->motion.h);
        }
        fails += !ok;
    }
    /* 5. every body knocked down on flat ground: it comes to rest and stands up, its
     * numbers stay finite and it doesn't sink into the ground. In the frame of the hit it
     * still stands as it did, facing 60 (the ragdoll shows from its first step on). */
    for (int body = 0; body < 0x25; body++) {
        if (!oke_scripts_get(body))
            continue;
        g_sw_enemy_body = body;
        sw_setup(&b, 1, 0, 0, 0);
        g_sw_enemy_body = -1;
        b.shot_end = hr_end;
        b.oke[0].x -= 200.0f;
        for (int f = 0; f < 240; f++)
            battle_sim_step(&b, SW_DT);
        Oke *e = &b.oke[1];
        float lo[3], hi[3];
        oke_bounds(e, lo, hi);
        float mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
        e->heading = 60.0f;
        for (int f = 0; f < 4; f++) /* the planted feet of body 2 pull it to its new place */
            battle_sim_step(&b, SW_DT);
        float x0 = e->x, y0 = e->y;
        /* some bodies have a gap at their middle: try a little higher and lower */
        int why = 0;
        static const float k_up[4] = {0.0f, 0.25f, -0.25f, 0.4f};
        for (int t = 0; t < 4 && why != SHOT_END_OKE; t++)
            why = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid + k_up[t] * (hi[1] - lo[1]));
        bool rag = e->rag_on, stands = fabsf(e->heading - 60.0f) < 1.0f && hypotf(e->x - x0, e->y - y0) < 1.0f;
        float face = e->heading, off = hypotf(e->x - x0, e->y - y0);
        int frames = 0;
        float low = 1e9f, top = -1e9f;
        bool finite = true;
        while (e->rag_on && frames < 300) {
            battle_sim_step(&b, SW_DT);
            frames++;
            low = fminf(low, e->rag.b.pos[1]);
            top = fmaxf(top, e->rag.b.pos[1]);
            finite &= isfinite(e->rag.b.pos[0]) && isfinite(e->rag.b.pos[1]) && isfinite(e->rag.b.pos[2]);
        }
        float moved = hypotf(e->x - x0, e->y - y0);
        bool ok = why == SHOT_END_OKE && rag && !e->rag_on && finite && low > -3.0f && moved < 120.0f && stands;
        fails += !ok;
        if (verbose || !ok)
            printf("%s body %2d (move type %d, shot end %d): %s, up after %.2f s with 0x%x, root %.1f..%.1f, moved %.1f, "
                   "facing %.0f and %.2f off at the hit\n",
                   ok ? "  " : "FAIL", body, e->motion.move_type, why, rag ? "ragdoll" : "NO ragdoll", frames * SW_DT,
                   e->motion.script, low, top, moved, face, off);
    }
    /* 6. a knocked-down body thrown at the barricade (map 180, walls 90 either side of
     * the middle) bounces off it (FUN_08865a2c -> FUN_08a38ae0 / FUN_08a38a04). PPSSPP
     * (Windows, PR 231): no downed body's root past 90.6 from the middle; the port
     * without the bounce reached 176.5. */
    for (int k = 0; k < 2; k++) {
        sw_setup(&b, 1, 0, 0, 0);
        b.shot_end = hr_end;
        b.map_size = 180.0f;
        b.barricade = 1;
        Oke *o = &b.oke[0], *e = &b.oke[1];
        float c = FIELD * 0.5f;
        o->x = c;
        o->y = c;
        e->x = c + (k == 0 ? 70.0f : 0.0f);
        e->y = c + (k == 0 ? 0.0f : 70.0f);
        for (int f = 0; f < 30; f++)
            battle_sim_step(&b, SW_DT);
        float lo[3], hi[3];
        oke_bounds(e, lo, hi);
        float mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
        float deg = k == 0 ? 90.0f : 180.0f; /* towards +x, towards +y */
        int why = 0;
        static const float k_up[4] = {0.0f, 0.25f, -0.25f, 0.4f};
        for (int t = 0; t < 4 && why != SHOT_END_OKE; t++)
            why = hr_shot(&b, deg, 0.0f, 3000, mid + k_up[t] * (hi[1] - lo[1]));
        bool rag = e->rag_on;
        float far = 0.0f;
        int frames = 0;
        while (e->rag_on && frames < 300) {
            battle_sim_step(&b, SW_DT);
            frames++;
            far = fmaxf(far, fmaxf(fabsf(e->rag.place[0] - c), fabsf(e->rag.place[2] - c)));
        }
        bool ok = why == SHOT_END_OKE && rag && !e->rag_on && far < 100.0f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s thrown at the %s wall: %s, root at most %.1f from the middle (wall 90, want under 100), up "
                   "after %.2f s\n",
                   ok ? "  " : "FAIL", k == 0 ? "+x" : "+y", rag ? "ragdoll" : "NO ragdoll", far, frames * SW_DT);
    }
    /* 7. a hit on a body that is down (FUN_08a38800): the whole body's velocity
     * changes by (70 + 30 f (1 - w)) x 0.5 along the push, f = (damage - 30) / 170,
     * w = (mass - 1800) / 36400; the down timer starts again and a flyer falls */
    static const struct { int dmg; float mass, want; } k_hit[] = {
        {30, 1000.0f, 35.0f}, {200, 1000.0f, 50.0f}, {115, 1000.0f, 42.5f}, {200, 19999.0f, 42.5f},
        {200, 50000.0f, 35.0f},
    };
    for (size_t k = 0; k < sizeof k_hit / sizeof k_hit[0]; k++) {
        ragdoll_setup(&r, s25, 9.8f, k_hit[k].mass, 4, 25);
        g_rag_n = 0;
        g_rag_seq[0] = 1;
        ragdoll_start(&r, 30.0f, false, 30, dir, place, q, &pose, rag_test_rand, NULL);
        for (int f = 0; f < 5; f++)
            ragdoll_step(&r, 1.0f / 30.0f, true, NULL);
        float v0[3] = {r.b.vel[0], r.b.vel[1], r.b.vel[2]};
        float push[3] = {0.0f, 0.0f, -1.0f};
        ragdoll_hit(&r, r.b.comw, k_hit[k].dmg, push);
        float dv[3] = {r.b.vel[0] - v0[0], r.b.vel[1] - v0[1], r.b.vel[2] - v0[2]};
        bool ok = fabsf(dv[2] + k_hit[k].want) < 1e-3f && fabsf(dv[0]) < 1e-4f && fabsf(dv[1]) < 1e-4f &&
                  r.down_t == 0.0f && (r.flags & 0x200) && !(r.flags & 0x20);
        fails += !ok;
        if (verbose || !ok)
            printf("%s downed flyer (mass %.0f) hit for %d: velocity changes by %.3f (want %.1f) along the push, down "
                   "timer %.2f, %s\n",
                   ok ? "  " : "FAIL", k_hit[k].mass, k_hit[k].dmg, -dv[2], k_hit[k].want, r.down_t,
                   (r.flags & 0x200) ? "falling" : "NOT falling");
    }
    /* 8. in a battle: a second big hit on the downed flyer pushes it again (not ignored),
     * and a ground body loses the landing levels off its HP (FUN_08840998 ->
     * FUN_0883d7f4: 1-5 a step, by the biggest impulse / mass, 20-50) */
    {
        g_sw_enemy_body = 25;
        sw_setup(&b, 1, 0, 0, 0);
        g_sw_enemy_body = -1;
        b.shot_end = hr_end;
        b.oke[0].x -= 200.0f;
        for (int f = 0; f < 240; f++)
            battle_sim_step(&b, SW_DT);
        Oke *e = &b.oke[1];
        float lo[3], hi[3];
        oke_bounds(e, lo, hi);
        float mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
        int why = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid);
        for (int f = 0; f < 3; f++)
            battle_sim_step(&b, SW_DT);
        float t0 = e->rag.down_t, vx0 = e->rag.b.vel[0], vz0 = e->rag.b.vel[2];
        oke_bounds(e, lo, hi);
        mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
        /* the body flies off at about 90: shoot it head-on, against its motion */
        float against = atan2f(-vx0, vz0) / 0.017453292f;
        int why2 = 0;
        static const float k_up[4] = {0.0f, 0.25f, -0.25f, 0.4f};
        for (int t = 0; t < 4 && why2 != SHOT_END_OKE && e->rag_on; t++)
            why2 = hr_shot(&b, against, 0.0f, 3000, mid + k_up[t] * (hi[1] - lo[1]));
        float dv = hypotf(e->rag.b.vel[0] - vx0, e->rag.b.vel[2] - vz0);
        bool ok = why == SHOT_END_OKE && why2 == SHOT_END_OKE && e->rag_on && e->rag.down_t < t0 && dv > 20.0f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s downed flyer hit again: %s, velocity across the ground changed by %.1f (a push of 35-50), "
                   "down timer %.2f -> %.2f (starts again)\n",
                   ok ? "  " : "FAIL", e->rag_on ? "still down" : "NOT down", dv, t0, e->rag.down_t);
    }
    {
        int total = 0, events = 0, worst = 0, levels_ok = 1, hp_ok = 1;
        for (int body = 0; body < 0x25; body++) {
            if (!oke_scripts_get(body) || body == 25 || body == 26 || body == 27 || body == 28 || body == 29 ||
                body == 34)
                continue;
            g_sw_enemy_body = body;
            sw_setup(&b, 1, 0, 0, 0);
            g_sw_enemy_body = -1;
            b.shot_end = hr_end;
            b.oke[0].x -= 200.0f;
            for (int f = 0; f < 60; f++)
                battle_sim_step(&b, SW_DT);
            Oke *e = &b.oke[1];
            float lo[3], hi[3];
            oke_bounds(e, lo, hi);
            float mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
            static const float k_up[4] = {0.0f, 0.25f, -0.25f, 0.4f};
            int why = 0;
            for (int t = 0; t < 4 && why != SHOT_END_OKE; t++)
                why = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid + k_up[t] * (hi[1] - lo[1]));
            int hp = e->hp;
            for (int f = 0; f < 300 && e->rag_on; f++) {
                battle_sim_step(&b, SW_DT);
                int lv = e->rag.land_level;
                if (lv > 0) {
                    events++;
                    levels_ok &= lv <= 5;
                    worst = lv > worst ? lv : worst;
                }
            }
            total += hp - e->hp;
            hp_ok &= hp - e->hp >= 0;
        }
        bool ok = levels_ok && hp_ok && events > 0 && total >= events;
        fails += !ok;
        if (verbose || !ok)
            printf("%s ground bodies' falls: %d landing steps, highest level %d, %d HP lost to landings in all "
                   "(PPSSPP, Windows: about 4-7 a fall; not compared one by one)\n",
                   ok ? "  " : "FAIL", events, worst, total);
    }
    /* 9. an OKE standing on a downed body (FUN_08865a2c -> FUN_088628f0): the body's
     * ragdoll is pushed away from the OKE's point (FUN_08a38ae0: flag 0x100, +0x6520),
     * gets no plain push or contact normal, and the standing OKE still gets its push of
     * 500 away from the body */
    {
        sw_setup(&b, 1, 0, 0, 0);
        b.shot_end = hr_end;
        b.oke[0].x -= 200.0f;
        for (int f = 0; f < 60; f++)
            battle_sim_step(&b, SW_DT);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        float lo[3], hi[3];
        oke_bounds(e, lo, hi);
        float mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
        static const float k_up[4] = {0.0f, 0.25f, -0.25f, 0.4f};
        int why = 0;
        for (int t = 0; t < 4 && why != SHOT_END_OKE; t++)
            why = hr_shot(&b, e->heading + 180.0f, 0.0f, 3000, mid + k_up[t] * (hi[1] - lo[1]));
        battle_sim_step(&b, SW_DT);
        int touched = 0, away = 0, plain = 0, pushed = 0, frames = 0;
        float gap0 = 0.0f, gap = 0.0f;
        while (e->rag_on && frames < 20) {
            o->x = e->rag.b.comw[0] - 4.0f; /* the OKE stands over the body */
            o->y = e->rag.b.comw[2];
            o->motion.vx = o->motion.vy = 0.0f;
            if (frames == 0)
                gap0 = hypotf(e->rag.b.comw[0] - o->x, e->rag.b.comw[2] - o->y);
            battle_sim_step(&b, SW_DT);
            frames++;
            if (!e->rag_on)
                break;
            if (e->rag.flags & 0x100) {
                touched++;
                float dx = e->rag.b.comw[0] - o->x, dz = e->rag.b.comw[2] - o->y;
                away += e->rag.push[0] * dx + e->rag.push[2] * dz > 0.0f;
                plain += e->motion.contact[0] != 0.0f || e->motion.contact[1] != 0.0f;
                pushed += o->push_x * (o->x - e->x) + o->push_y * (o->y - e->y) > 0.0f &&
                          fabsf(hypotf(o->push_x, o->push_y) - 500.0f) < 1.0f;
            }
            gap = hypotf(e->rag.b.comw[0] - o->x, e->rag.b.comw[2] - o->y);
        }
        bool ok = why == SHOT_END_OKE && touched > 0 && away == touched && plain == 0 && pushed == touched;
        fails += !ok;
        if (verbose || !ok)
            printf("%s OKE over a downed body: touching %d of %d frames, ragdoll pushed away %d, plain contact %d "
                   "(want 0), OKE pushed 500 away %d, gap %.1f -> %.1f\n",
                   ok ? "  " : "FAIL", touched, frames, away, plain, pushed, gap0, gap);
    }
    /* 10. a body knocked down towards a block of scenery (FUN_08865a2c's downed
     * branch -> FUN_08b0b3a4 / FUN_08a38a04 / FUN_08a38ae0): it stops at the block
     * instead of flying through it. The same throw with no block shows how far it
     * would go. */
    {
        float far[2] = {0.0f, 0.0f}, face = 0.0f;
        int hits[2] = {0, 0};
        bool thrown[2] = {false, false};
        for (int k = 0; k < 2; k++) {
            sw_setup(&b, 1, 0, 0, 0);
            b.shot_end = hr_end;
            Oke *o = &b.oke[0], *e = &b.oke[1];
            float c = FIELD * 0.5f;
            o->x = c - 60.0f;
            o->y = c;
            e->x = c;
            e->y = c;
            for (int f = 0; f < 30; f++)
                battle_sim_step(&b, SW_DT);
            float bx = e->x + 22.0f;
            face = bx - 5.0f;
            if (k == 1) {
                SceneryBox blk = {{0.0f, 20.0f, 0.0f}, {10.0f, 40.0f, 80.0f}, 0.0f};
                battle_scenery_add(&b, bx, e->y, ground_at_test(&b, bx, e->y), 0.0f, 0, false, &blk, 1, false, &blk, 1,
                                   false);
            }
            float lo[3], hi[3];
            oke_bounds(e, lo, hi);
            float mid = (lo[1] + hi[1]) * 0.5f - ground_at_test(&b, e->x, e->y);
            static const float k_up[4] = {0.0f, 0.25f, -0.25f, 0.4f};
            int why = 0;
            for (int t = 0; t < 4 && why != SHOT_END_OKE; t++)
                why = hr_shot(&b, 90.0f, 0.0f, 3000, mid + k_up[t] * (hi[1] - lo[1]));
            thrown[k] = why == SHOT_END_OKE && e->rag_on;
            for (int f = 0; f < 300 && e->rag_on; f++) {
                battle_sim_step(&b, SW_DT);
                far[k] = fmaxf(far[k], e->rag.b.comw[0] - face);
                hits[k] += (e->rag.flags & 0x100) != 0;
            }
        }
        bool ok = thrown[0] && thrown[1] && far[0] > 5.0f && far[1] < 5.0f && hits[1] > 0 && hits[0] == 0;
        fails += !ok;
        if (verbose || !ok)
            printf("%s thrown at a block of scenery: centre of mass at most %.1f past its near face (it is 10 thick; "
                   "want under 5), %.1f with no block; pushed by it on %d frames\n",
                   ok ? "  " : "FAIL", far[1], far[0], hits[1]);
    }
    printf("ragdoll: %d bodies, %d failures\n", bodies, fails);
    return fails || bodies == 0 ? -1 : 1;
}

/* --move-rules: four rules of the body's movement that only OKE EDIT's preview had until
 * 2026-12-25. Read from the export, not compared with PPSSPP. */
static int move_rules_test(int verbose)
{
    static Battle b;
    int fails = 0;
    const float st = 1.0f / 30.0f;
#define MR_CHECK(cond, ...)                                                                                         \
    do {                                                                                                              \
        bool ok_ = (cond);                                                                                            \
        fails += !ok_;                                                                                                \
        if (verbose || !ok_) {                                                                                        \
            printf("%s ", ok_ ? "  " : "FAIL");                                                                       \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
        }                                                                                                             \
    } while (0)
    /* 1. The ground brake of a rolling body (type 3, FUN_0884df08): 0.4 x (0.07 + 0.93 x
     * min(1, 2 (1 - |facing . velocity|))). Speed 30 at an angle to the facing, one step;
     * a walker (body 1) brakes the same in every direction. */
    static const struct { int body; float angle, share; } k_roll[] = {
        {20, 0.0f, 0.07f}, {20, 180.0f, 0.07f}, {20, 90.0f, 1.0f}, {20, 30.0f, 0.3192f}, {30, 0.0f, 0.07f}, {1, 0.0f, 1.0f}};
    for (size_t k = 0; k < sizeof k_roll / sizeof *k_roll; k++) {
        sw_setup(&b, k_roll[k].body, 1, 1, 0);
        OkeMotion m = b.oke[0].motion;
        m.ground_fn = NULL;
        m.airborne = false;
        m.h = m.vz = 0.0f;
        m.wait = 1.0f; /* holds the idle script, whose own 0x206 brake would add to it */
        m.brake_t = 0.0f;
        float x = 0.0f, y = 0.0f, h = 40.0f, a = (h + k_roll[k].angle) * 0.017453292f;
        m.vx = sinf(a) * 30.0f;
        m.vy = -cosf(a) * 30.0f;
        m.omega = 50.0f;
        oke_motion_step(&m, st, &x, &y, &h);
        float brake = 0.4f * 29.999998f * k_roll[k].share * st;
        float want = 30.0f * (1.0f - brake) * expf(-0.3f * st), turn = 50.0f * (1.0f - brake) * expf(-1.0f * st);
        float got = hypotf(m.vx, m.vy);
        MR_CHECK(fabsf(got - want) < 0.01f && fabsf(m.omega - turn) < 0.02f,
                 "body %d, moving %.0f degrees off its facing: 30 -> %.2f (want %.2f), turn 50 -> %.2f (want %.2f)", k_roll[k].body,
                 k_roll[k].angle, got, want, m.omega, turn);
    }
    /* 2. SetScript (FUN_0884321c): a jump, or any new body script during a fire script,
     * cuts the turn to 0.4; the script that is playing already changes nothing. */
    sw_setup(&b, 1, 1, 1, 0);
    OkeMotion m = b.oke[0].motion;
    m.omega = 100.0f;
    oke_motion_start(&m, 1);
    float walk = m.omega;
    oke_motion_start(&m, 0xf);
    float jump = m.omega;
    oke_motion_start(&m, 0xf);
    float again = m.omega;
    m.omega = 100.0f;
    oke_motion_start_weapon(&m, 0x2a);
    oke_motion_start(&m, 2);
    float fire = m.omega;
    oke_motion_stop(&m);
    float stop = m.omega;
    MR_CHECK(walk == 100.0f && fabsf(jump - 40.0f) < 0.001f && again == jump && fabsf(fire - 40.0f) < 0.001f &&
                 fabsf(stop - 16.0f) < 0.001f,
             "turn 100: a walk keeps %.0f, a jump %.0f, the same jump again %.0f; while firing a walk %.0f, then a stop %.0f",
             walk, jump, again, fire, stop);
    /* 3. The planted feet move the body at most 55.55555 / 30 a frame during a script's
     * first two poses (FUN_0884f434, +0xb684). Every walk of every walker, at load 50. */
    int over = 0, held = 0, walks = 0;
    float top = 0.0f;
    for (int body = 0; body <= OKE_ID_MAX; body++) {
        const OkeScripts *s = oke_scripts_get(body);
        if (!s || s->n_feet == 0)
            continue;
        for (int script = 1; script <= 10; script++) {
            if (script == 5 || script == 6 || s->count[script] == 0)
                continue;
            oke_motion_reset(&m, s);
            m.load = 50;
            float x = 0.0f, y = 0.0f, h = 0.0f;
            for (int f = 0; f < 10; f++)
                oke_motion_step(&m, st, &x, &y, &h);
            oke_motion_start(&m, script);
            walks++;
            for (int f = 0; f < 40 && m.script == script; f++) {
                oke_motion_step(&m, st, &x, &y, &h);
                float v = sqrtf(m.walk[0] * m.walk[0] + m.walk[1] * m.walk[1] + m.walk[2] * m.walk[2]) * 30.0f;
                if (m.walk_cap > 0) {
                    over += v > 55.56f;
                    held += v > 55.55f && v <= 55.56f;
                } else {
                    top = fmaxf(top, v);
                }
            }
        }
    }
    MR_CHECK(over == 0 && walks > 0, "walk cap: %d walks, %d frames over it, held on %d frames; top speed after it %.1f units/s",
             walks, over, held, top);
    /* 4. A pose of 0 frames (the fire scripts' aiming pose at fire setting 1) takes no
     * frame: the trigger comes in the frame the pose before it ends, at +2 (setting 0)
     * two frames later (one frame until 2026-12-25). */
    const OkeScripts *s4 = oke_scripts_get(4);
    int before = s4->cmds[s4->first[0x2a]].frames;
    int at[2] = {-1, -1};
    for (int k = 0; k < 2; k++) {
        oke_motion_reset(&m, s4);
        m.mod_add[1] = k ? 2 : 0;
        oke_motion_start_weapon(&m, 0x2a);
        float x = 0.0f, y = 0.0f, h = 0.0f;
        for (int f = 0; f < 20 && at[k] < 0; f++) {
            oke_motion_step(&m, st, &x, &y, &h);
            if (m.trigger[0])
                at[k] = f;
        }
    }
    MR_CHECK(at[0] == before && at[1] == before + 2,
             "fire script 0x2a of body 4 (first pose %d frames): trigger on frame %d at setting 1, %d at setting 0", before, at[0],
             at[1]);
#undef MR_CHECK
    printf("move-rules: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --orders: what an order does by the body's scripts (FUN_08843b74), Defense, the special
 * moves and the turn queued behind a jump (2026-12-26). Read from the export; the
 * PPSSPP comparison is in docs/battle.md, "Orders and the body's scripts". */
static int orders_test(int verbose)
{
    static Battle b;
    int fails = 0;
#define OR_CHECK(cond, ...)                                                                                         \
    do {                                                                                                              \
        bool ok_ = (cond);                                                                                            \
        fails += !ok_;                                                                                                \
        if (verbose || !ok_) {                                                                                        \
            printf("%s ", ok_ ? "  " : "FAIL");                                                                       \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
        }                                                                                                             \
    } while (0)
    /* 1. An order whose script the body doesn't have is refused with 3 and moves nothing. */
    static const int k_move[8] = {4, 3, 1, 2, 8, 7, 10, 9}, k_jump[9] = {19, 18, 16, 17, 21, 20, 23, 22, 15},
                     k_quick[8] = {31, 30, 28, 29, 25, 24, 27, 26}, k_attack[3] = {0x24, 0x23, 0x22};
    int asked = 0, refused = 0, wrong = 0;
    for (int body = 0; body <= OKE_ID_MAX; body++) {
        sw_setup(&b, body, 1, 1, 0);
        const OkeScripts *s = b.oke[0].motion.s;
        if (!s)
            continue;
        for (int k = 0; k < 8 + 9 + 8 + 3 + 2 + 3; k++) {
            sw_setup(&b, body, 1, 1, 0);
            for (int f = 0; f < 10; f++)
                battle_sim_step(&b, SW_DT); /* on the ground */
            Oke *o = &b.oke[0];
            const PgChipTargetOps *op = o->base.ops;
            int n = k, r, sc;
            if (n < 8) sc = k_move[n], r = op->move(&o->base, n, 50);
            else if ((n -= 8) < 9) sc = k_jump[n], r = op->jump(&o->base, n);
            else if ((n -= 9) < 8) sc = k_quick[n], r = op->quick_move(&o->base, n);
            else if ((n -= 8) < 3) sc = k_attack[n], r = op->attack(&o->base, n);
            else if ((n -= 3) < 2) sc = 0x25 + n, r = op->defense(&o->base, n, 30);
            else n -= 2, sc = 0x27 + n, r = op->special_move(&o->base, n);
            asked++;
            refused += r == 3;
            bool ok = s->count[sc] > 0 ? r == 0 && o->motion.script == sc : r == 3 && o->motion.script <= 0 && o->act == ACT_NONE;
            if (!ok && wrong++ < 5)
                printf("FAIL body %d order %d (script 0x%02X, %d commands): answer %d, script %d\n", body, k, sc, s->count[sc], r,
                       o->motion.script);
        }
    }
    OR_CHECK(wrong == 0 && refused > 0 && refused < asked, "%d orders, %d refused for want of a script, %d wrong", asked, refused, wrong);
    /* 2. Defense: b3 more frames of guard, then the chip is done; the damage while it plays. */
    int len[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
        sw_setup(&b, 1, 1, 1, 0);
        Oke *o = &b.oke[0];
        for (int f = 0; f < 10; f++)
            battle_sim_step(&b, SW_DT);
        o->base.ops->defense(&o->base, 0, k ? 60 : 30);
        while (o->act != ACT_NONE && len[k] < 600) {
            battle_sim_step(&b, 1.0f / 30.0f);
            len[k]++;
        }
    }
    OR_CHECK(len[1] - len[0] == 30, "guard of 30 lasts %d frames, of 60 %d", len[0], len[1]);
    /* 3. A turn kept through a jump adds no spin off the ground (FUN_08848844). */
    sw_setup(&b, 31, 1, 1, 0);
    Oke *o = &b.oke[0];
    for (int f = 0; f < 10; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    o->base.ops->rotate(&o->base, 0, 180);
    for (int f = 0; f < 12; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    o->base.ops->jump(&o->base, 8);
    float before = -1.0f, grew = 0.0f;
    int air = 0;
    for (int f = 0; f < 60 && o->motion.script == 0xf; f++) {
        battle_sim_step(&b, 1.0f / 30.0f);
        if (!o->motion.airborne) {
            before = -1.0f;
            continue;
        }
        air++;
        if (before >= 0.0f && air > 6) /* the push a pose on the ground gave has run out */
            grew = fmaxf(grew, fabsf(o->motion.omega) - before);
        before = fabsf(o->motion.omega);
    }
    OR_CHECK(air > 10 && grew <= 0.0f, "jump during a turn: %d frames in the air, the spin grew by %.2f there", air, grew);
    /* 4. That turn's own watch goes on through the jump (FUN_0883ac64): it still ends at
     * 180. PPSSPP (Windows, 2026-12-26, body 1): script 6 again after the landing, the
     * spin never past 8 rad/s, the Jump chip held about 8 frames on the ground. */
    sw_setup(&b, 1, 1, 1, 0);
    o = &b.oke[0];
    for (int f = 0; f < 10; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    float last = o->heading, turned = 0.0f, fastest = 0.0f;
    int held = 0, ended = 0;
    bool jumped = false, landed = false;
    o->base.ops->rotate(&o->base, 0, 180);
    for (int f = 0; f < 240; f++) {
        if (f == 12)
            jumped = o->base.ops->jump(&o->base, 8) == 0;
        battle_sim_step(&b, 1.0f / 30.0f);
        turned += remainderf(o->heading - last, 360.0f);
        last = o->heading;
        fastest = fmaxf(fastest, fabsf(o->motion.omega));
        if (f > 20 && !o->motion.airborne)
            landed = true;
        if (landed && !ended && !o->base.ops->action_finished(&o->base, 4))
            held++;
        else if (landed)
            ended = 1;
    }
    OR_CHECK(jumped && turned < -179.0f && turned > -200.0f && o->motion.script <= 0,
             "Rotate 180 with a jump in it turned %.1f degrees", turned);
    OR_CHECK(fastest < 8.0f * 57.29578f + 1.0f, "its spin reached %.0f degrees/s", fastest);
    OR_CHECK(held >= 5 && held <= 12, "the Jump chip is held %d frames on the ground", held);
    /* 5. Rotate during a walk turns by its amount, and the walk goes on. */
    sw_setup(&b, 1, 1, 1, 0);
    o = &b.oke[0];
    for (int f = 0; f < 10; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    o->base.ops->move(&o->base, 2, 300);
    for (int f = 0; f < 6; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    float from = o->heading;
    int busy = o->base.ops->rotate(&o->base, 1, 30) == 0 && !o->base.ops->action_finished(&o->base, 2), steps = 0;
    while (!o->base.ops->action_finished(&o->base, 2) && steps < 200) {
        battle_sim_step(&b, 1.0f / 30.0f);
        steps++;
    }
    float at = remainderf(o->heading - from, 360.0f);
    bool walks = o->motion.script == 1 && !o->base.ops->action_finished(&o->base, 1);
    OR_CHECK(busy && at >= 29.5f && at < 40.0f && walks, "Rotate 30 in a walk ends at %.1f after %d frames, the walk %s", at, steps,
             walks ? "goes on" : "stopped");
    /* 6. Select and Fire is done when its script is, some frames after the shot. */
    sw_setup(&b, 1, 1, 1, 20);
    o = &b.oke[0];
    for (int f = 0; f < 10; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    int shot = -1, done = -1, r = o->base.ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
    bool calls = o->base.ops->judge_action(&o->base, 4) && o->base.ops->judge_action(&o->base, 0);
    for (int f = 0; f < 200 && done < 0; f++) {
        battle_sim_step(&b, 1.0f / 30.0f);
        if (shot < 0 && o->shots_fired > 0)
            shot = f;
        if (o->base.ops->fire_finished(&o->base))
            done = f;
    }
    OR_CHECK(r == 0 && shot >= 0 && done >= shot + 2, "Select and Fire: answer %d, shot on frame %d, done on frame %d", r, shot, done);
    /* 7. Action Assessment (FUN_08846040): firing while standing is both 4 and 0 (the
     * body's own script stands); a walk 1; nothing locked 9; hit 8. */
    const PgChipTargetOps *q = o->base.ops;
    bool idle = q->judge_action(&o->base, 0) && !q->judge_action(&o->base, 1) && !q->judge_action(&o->base, 4);
    q->move(&o->base, 2, 50);
    bool walk = !q->judge_action(&o->base, 0) && q->judge_action(&o->base, 1) && !q->judge_action(&o->base, 2);
    q->rotate(&o->base, 1, 30);
    bool queued = q->judge_action(&o->base, 1) && q->judge_action(&o->base, 2);
    o->locked = false;
    bool none = q->judge_action(&o->base, 9);
    bool calm = !q->judge_action(&o->base, 8);
    o->motion.script = 0x57;
    bool hit = q->judge_action(&o->base, 8);
    OR_CHECK(calls && idle && walk && queued && none && calm && hit,
             "Action Assessment: firing %d, idle %d, walking %d, turn queued %d, no lock %d, not hit %d, hit %d", calls, idle, walk,
             queued, none, calm, hit);
#undef OR_CHECK
    printf("orders: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --keep-target: the lock (+0x9f74) is set only by Lock On (FUN_088464b0); Scan for
 * OKE leaves it, Select and Fire (FUN_08845038) and Attack (FUN_08844a88) set the
 * fire / attack target (+0x9f78) instead, Attack prefers the lock while it is inside
 * its 50-unit, 90-degree range (FUN_088424c0), the judges of the target's place read
 * the lock (FUN_08846638), Cancel Lock On clears it (FUN_088465dc), and both are
 * dropped past 1.5 x the search range (FUN_08840db4). Three enemies: A 60 ahead, B 40
 * behind (the nearest), C 200 ahead. */
static void kt_place(Battle *b, int who, float ahead, float right)
{
    Oke *o = &b->oke[0], *e = &b->oke[who];
    float h = o->heading * 0.017453292f;
    e->x = o->x + sinf(h) * ahead + cosf(h) * right;
    e->y = o->y - cosf(h) * ahead + sinf(h) * right;
}

static int keep_target_test(int verbose)
{
    static Battle b;
    int fails = 0;
    sw_setup(&b, 1, 0, 1, 200);
    /* two more enemies, copies of the first */
    b.oke[2] = b.oke[1];
    b.oke[3] = b.oke[1];
    b.oke[2].index = 2;
    b.oke[3].index = 3;
    b.count = 4;
    kt_place(&b, 1, 60.0f, 0.0f);   /* A */
    kt_place(&b, 2, -40.0f, 1.0f);  /* B: not dead behind, which no sector takes in (its edge is open) */
    kt_place(&b, 3, 200.0f, 10.0f); /* C */
    Oke *o = &b.oke[0];
    const PgChipTargetOps *ops = o->base.ops;
    PgChipRange all = sw_range(), front = all, back = all;
    front.b[1] = 45; /* 45 degrees either side of straight ahead */
    back.b[1] = 45;
    back.b[3] = 90; /* centred behind (b3 x 2 degrees) */
#define KT_CHECK(cond, ...)                                                                                         \
    do {                                                                                                              \
        bool ok_ = (cond);                                                                                            \
        fails += !ok_;                                                                                                \
        if (verbose || !ok_) {                                                                                        \
            printf("%s ", ok_ ? "  " : "FAIL");                                                                       \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
        }                                                                                                             \
    } while (0)
    ops->lock_on(&o->base, front, 0, 6, 0);
    KT_CHECK(o->locked && o->target == 1, "Lock On ahead locks A (lock %d, locked %d)", o->target, o->locked);
    /* the 2.12 program's Lock On: 90 degrees wide, out to step 0x6e, b6 = 02, b7 = 06
     * (the other team, any kind, the one least off the facing): A straight ahead at
     * 60 wins over D 30 ahead and 25 to the side, though D is nearer */
    {
        Oke keep = b.oke[3];
        kt_place(&b, 3, 30.0f, 25.0f);
        PgChipRange prog = {{0x00, 0x2d, 0x6e, 0x00}};
        ops->cancel_lock_on(&o->base);
        ops->lock_on(&o->base, prog, 0, 6, 2);
        int by_angle = o->target;
        ops->lock_on(&o->base, prog, 0, 6, 0);
        int nearest = o->target;
        ops->lock_on(&o->base, prog, 0, 6, 1);
        int farthest = o->target;
        ops->lock_on(&o->base, prog, 1, 6, 0);
        int own = o->target;
        b.oke[3] = keep;
        KT_CHECK(by_angle == 1 && nearest == 3 && farthest == 1 && own == farthest,
                 "Lock On picks by angle A (%d), nearest D (%d), farthest A (%d); own team finds none, the lock stays (%d)",
                 by_angle, nearest, farthest, own);
        ops->lock_on(&o->base, front, 0, 6, 0);
    }
    int seen = ops->scan_oke(&o->base, all, 0, 0, 0, 0);
    KT_CHECK(seen == 1 && o->target == 1, "Scan for OKE finds an enemy (%d) and the lock stays on A (%d)", seen,
             o->target);
    KT_CHECK(ops->judge_target_location(&o->base, front) == 1 && ops->judge_target_location(&o->base, back) == 0,
             "the target's place is judged by the lock, A ahead");
    int res = ops->select_fire(&o->base, all, 1, 1, 0, 0);
    KT_CHECK(res == 0 && o->attack_target == 2 && o->target == 1,
             "Select and Fire (%d) aims at the nearest, B (fire target %d), the lock stays on A (%d)", res,
             o->attack_target, o->target);
    KT_CHECK(ops->judge_target_location(&o->base, back) == 0, "the place judge still reads the lock (A), not B");
    for (int f = 0; f < 4; f++)
        battle_sim_step(&b, SW_DT);
    kt_place(&b, 2, -800.0f, 0.0f);
    battle_sim_step(&b, SW_DT);
    KT_CHECK(o->attack_target == -1 && o->target == 1, "B past 1.5 x 500 drops the fire target (%d), not the lock (%d)",
             o->attack_target, o->target);
    kt_place(&b, 1, 800.0f, 0.0f);
    battle_sim_step(&b, SW_DT);
    KT_CHECK(o->target == -1 && !o->locked, "A past 750 drops the lock (%d)", o->target);
    kt_place(&b, 1, 60.0f, 0.0f);
    ops->lock_on(&o->base, front, 0, 6, 0);
    ops->cancel_lock_on(&o->base);
    KT_CHECK(o->target == -1 && !o->locked, "Cancel Lock On clears the lock (%d)", o->target);
    /* Attack: the lock wins inside 50 units / 90 degrees over a nearer enemy */
    kt_place(&b, 1, 30.0f, 0.0f);
    kt_place(&b, 2, 10.0f, 15.0f);
    kt_place(&b, 3, 400.0f, 0.0f);
    /* the gun hits A meanwhile: with Knock Down on its ragdoll would throw it out of
     * the 50 units (since the walkers' ragdoll, 2026-12-20); this case is about the pick */
    b.damage_off[0] = true;
    ops->lock_on(&o->base, front, 0, 6, 0);
    int lock = o->target;
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, SW_DT);
    o->firing = -1;
    /* A is a Target Drone, which rolls: one hit sends it back out of the 50 units */
    kt_place(&b, 1, 30.0f, 0.0f);
    res = ops->attack(&o->base, 3);
    KT_CHECK(lock == 1 && res == 0 && o->attack_target == 1 && o->target == 1,
             "Attack (%d) picks the lock %d over a nearer enemy (attack target %d)", res, lock, o->attack_target);
#undef KT_CHECK
    printf("keep-target: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --map-size: the formation spots scale with the map size (CBattleParam +4) / 540
 * (FUN_08869a28), and the battle takes the size with no range check: two OKEs on
 * the default middle spots stand 240 apart at 540, 80 at 180 and 400 at 900 (an
 * edited save's size; PPSSPP put the enemy at 400 m with it). */
static int map_size_test(int verbose)
{
    static Battle b;
    int fails = 0;
    static const float k_size[4] = {180.0f, 360.0f, 540.0f, 900.0f};
    for (int k = 0; k < 4; k++) {
        memset(&b, 0, sizeof b);
        load("preset/lecture/oke_l00_1.bin", &b.oke[0].rec);
        load("preset/lecture/oke_l03_1.bin", &b.oke[1].rec);
        b.oke[1].side = 1;
        b.map_size = k_size[k];
        drill_start(&b, 1);
        float d = hypotf(b.oke[0].x - b.oke[1].x, b.oke[0].y - b.oke[1].y);
        float want = 240.0f * k_size[k] / 540.0f;
        bool ok = fabsf(d - want) < 0.5f && fabsf(battle_map_size(&b) - k_size[k]) < 1e-3f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s map size %.0f: the teams stand %.1f apart (want %.1f)\n", ok ? "  " : "FAIL", k_size[k], d, want);
    }
    memset(&b, 0, sizeof b);
    bool ok = battle_map_size(&b) == 540.0f;
    fails += !ok;
    if (verbose || !ok)
        printf("%s an unset size counts as %.0f\n", ok ? "  " : "FAIL", battle_map_size(&b));
    /* FUN_08869a28: a place under 16 from scenery or an OKE placed before moves 16
     * back from the middle while under half the size - 32 from the middle line, else
     * 16 to the game's +x. PPSSPP (Windows, 2026-12-21, Ferdiad at spot 4, a mate
     * at spot 1, the enemy at spot 1; game x, z): size 90 mate (16, 26), size 126
     * mate (0, 46); the port had the mate at (0, 10) / (0, 14), between the player
     * and the enemy. Port field point = 360 + game x, 360 + game z. */
    static const struct { float size, mx, mz, px, pz, ex, ez; } k_apart[2] = {
        {90.0f, 16.0f, 26.0f, 0.0f, 20.0f, 0.0f, -10.0f},
        {126.0f, 0.0f, 46.0f, 0.0f, 28.0f, 0.0f, -14.0f},
    };
    for (int k = 0; k < 2; k++) {
        memset(&b, 0, sizeof b);
        load("preset/lecture/oke_l00_1.bin", &b.oke[0].rec);
        load("preset/lecture/oke_l00_1.bin", &b.oke[1].rec);
        load("preset/lecture/oke_l03_1.bin", &b.oke[2].rec);
        b.count = 3;
        b.oke[0].side = 0, b.oke[0].member = 0, b.oke[0].spot = 4;
        b.oke[1].side = 0, b.oke[1].member = 1, b.oke[1].spot = 1;
        b.oke[2].side = 1, b.oke[2].member = 0, b.oke[2].spot = 1;
        b.map_size = k_apart[k].size;
        drill_start(&b, 1);
        float h = FIELD * 0.5f;
        const Oke *p = &b.oke[0], *m = &b.oke[1], *e = &b.oke[2];
        ok = fabsf(p->x - h - k_apart[k].px) < 0.01f && fabsf(p->y - h - k_apart[k].pz) < 0.01f &&
             fabsf(m->x - h - k_apart[k].mx) < 0.01f && fabsf(m->y - h - k_apart[k].mz) < 0.01f &&
             fabsf(e->x - h - k_apart[k].ex) < 0.01f && fabsf(e->y - h - k_apart[k].ez) < 0.01f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s size %.0f, a mate on spot 1: player (%.1f, %.1f), mate (%.1f, %.1f), enemy (%.1f, %.1f); PPSSPP mate (%.0f, %.0f)\n",
                   ok ? "  " : "FAIL", k_apart[k].size, p->x - h, p->y - h, m->x - h, m->y - h, e->x - h, e->y - h,
                   k_apart[k].mx, k_apart[k].mz);
    }
    /* scenery comes first: an object on the player's spot (size 540: game z 120)
     * moves it to 136; the enemy's spot is clear */
    memset(&b, 0, sizeof b);
    load("preset/lecture/oke_l00_1.bin", &b.oke[0].rec);
    load("preset/lecture/oke_l03_1.bin", &b.oke[1].rec);
    b.count = 2;
    b.oke[0].spot = 4;
    b.oke[1].side = 1;
    b.oke[1].spot = 4;
    SceneryBox box = {{0.0f, 2.0f, 0.0f}, {4.0f, 4.0f, 4.0f}, 0.0f};
    battle_scenery_add(&b, FIELD * 0.5f, FIELD * 0.5f + 120.0f, 0.0f, 0.0f, 0, false, &box, 1, false, NULL, 0, false);
    drill_start(&b, 1);
    ok = fabsf(b.oke[0].y - FIELD * 0.5f - 136.0f) < 0.01f && fabsf(b.oke[1].y - FIELD * 0.5f + 120.0f) < 0.01f;
    fails += !ok;
    if (verbose || !ok)
        printf("%s scenery on the player's spot: player at game z %.1f (want 136), enemy %.1f (want -120)\n",
               ok ? "  " : "FAIL", b.oke[0].y - FIELD * 0.5f, b.oke[1].y - FIELD * 0.5f);
    printf("map-size: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* --melee-mate: a swing hits a team-mate in its way. The game pairs attack
 * segments with every body in its AABB tree and skips only the attacker itself
 * (FUN_08865a2c), so the lesson Agrios's swing (circle, drone 10 ahead) still hits
 * the drone after the drone joins the Agrios's team at the swing's start. */
static int melee_mate_test(int verbose)
{
    static Battle b;
    if (!lesson_battle(&b, 10.0f))
        return -1;
    Oke *a = &b.oke[0], *d = &b.oke[1];
    int hp0 = d->hp, script = -1;
    b.pad_buttons = 0x2000; /* circle */
    for (float t = 0; t < 2.0f; t += DT) {
        if (t > 0.1f)
            b.pad_buttons = 0;
        battle_sim_step(&b, DT);
        if (a->motion.script >= 0x22 && a->motion.script <= 0x24 && script < 0) {
            script = a->motion.script;
            d->side = a->side; /* now a team-mate */
        }
    }
    bool ok = script == 0x24 && d->side == a->side && a->melee_hits > 0 && d->hp < hp0;
    if (verbose || !ok)
        printf("%s team-mate 10 ahead: script 0x%02x, %d hits, HP %d -> %d\n", ok ? "  " : "FAIL", script,
               a->melee_hits, hp0, d->hp);
    printf("melee-mate: %d failures\n", !ok);
    return ok ? 1 : -1;
}

/* --auto-rotate: Auto Rotate's running mode (FUN_08847064 / FUN_088503e4). Refused (12)
 * without a lock; with one and b6 = 1 the body turns, standing, by its turn script
 * until the target is inside the cone (b3 x 2 wide round b5 x 2 degrees), then the
 * script stops; b6 = 0 turns the mode off; during a walk the turn is the turning push
 * and the walk goes on; Cancel Lock On turns the mode off. The target is held still. */
static float ar_bearing(const Oke *o, const Oke *e)
{
    float h = atan2f(e->x - o->x, -(e->y - o->y)) / 0.017453292f - o->heading;
    while (h > 180.0f) h -= 360.0f;
    while (h < -180.0f) h += 360.0f;
    return h;
}

static int auto_rotate_test(int verbose)
{
    static Battle b;
    int fails = 0;
#define AR_CHECK(cond, ...)                                                                                         \
    do {                                                                                                              \
        bool ok_ = (cond);                                                                                            \
        fails += !ok_;                                                                                                \
        if (verbose || !ok_) {                                                                                        \
            printf("%s ", ok_ ? "  " : "FAIL");                                                                       \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
        }                                                                                                             \
    } while (0)
    static const struct {
        const char *name;
        float ahead, right; /* where the target stands */
        int half, dir2;     /* b3, b5 */
        int b6;
        bool walk;
    } k[] = {
        {"standing, target 90 right, cone 15 ahead", 0.0f, 80.0f, 15, 0, 1, false},
        {"standing, target 90 left, cone 15 ahead", 0.0f, -80.0f, 15, 0, 1, false},
        {"standing, target ahead, cone 15 round 90 right", 80.0f, 0.0f, 15, 45, 1, false},
        {"mode off (b6 0), target 90 right", 0.0f, 80.0f, 15, 0, 0, false},
        {"walking forward, target 90 right, cone 15 ahead", 0.0f, 80.0f, 15, 0, 1, true},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        sw_setup(&b, 0, 1, 1, 0);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        const PgChipTargetOps *ops = o->base.ops;
        kt_place(&b, 1, k[i].ahead, k[i].right);
        float ex = e->x, ey = e->y, h0 = o->heading;
        PgChipRange r = {{0, (uint8_t)k[i].half, 0, (uint8_t)k[i].dir2}};
        if (i == 0) {
            int res = ops->auto_rotate(&o->base, r, 1);
            AR_CHECK(res == 0xC && !o->auto_rot, "no lock: refused (%d), mode %d", res, o->auto_rot);
        }
        o->locked = true;
        o->target = 1;
        int res = ops->auto_rotate(&o->base, r, k[i].b6);
        bool on = o->auto_rot, turned_script = false, walked = false;
        if (k[i].walk)
            ops->move(&o->base, 0, 400);
        for (int f = 0; f < 120; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            turned_script |= o->motion.script == 5 || o->motion.script == 6;
            walked |= o->motion.script >= 1 && o->motion.script <= 4;
        }
        float a = ar_bearing(o, e) - (float)(k[i].dir2 * 2);
        while (a > 180.0f) a -= 360.0f;
        while (a < -180.0f) a += 360.0f;
        bool still = o->motion.script != 5 && o->motion.script != 6 && !o->auto_turning;
        if (k[i].b6 != 1)
            AR_CHECK(res == 0 && !on && fabsf(o->heading - h0) < 0.5f && !turned_script,
                     "%s: result %d, mode %d, turned %.1f degrees", k[i].name, res, on, o->heading - h0);
        else if (k[i].walk)
            /* walking on, the bearing drifts back out of the cone, which turns it in
             * again: it rides the cone's edge (within half a degree) */
            AR_CHECK(res == 0 && on && walked && !turned_script && fabsf(a) < (float)k[i].half + 0.5f,
                     "%s: walked %d, turn script %d, target %.1f off the cone's centre (half %d)", k[i].name, walked,
                     turned_script, a, k[i].half);
        else
            AR_CHECK(res == 0 && on && turned_script && still && fabsf(a) < (float)k[i].half,
                     "%s: turn script %d, stopped %d, target %.1f off the cone's centre (half %d)", k[i].name,
                     turned_script, still, a, k[i].half);
    }
    /* A turn that Auto Rotate stops in the middle of a turning push (SetScript 0 ->
     * FUN_0884321c -> FUN_08849334) ends that push: the body coasts only on the spin
     * it has. Body 31, cone 15 either side of straight back, target 80 ahead and 70
     * right: the stop lands on the turn script's push right after it wraps (pc 2),
     * the timing seen on Windows. Before the fix the push played out and the body
     * turned about 20 degrees past the stop (147.7 in all); now about 7 (133.9). */
    sw_setup(&b, 31, 1, 1, 0);
    {
        Oke *o = &b.oke[0], *e = &b.oke[1];
        kt_place(&b, 1, 80.0f, 70.0f);
        float ex = e->x, ey = e->y, h0 = o->heading, at_stop = -1.0f, push_left = -1.0f;
        o->locked = true;
        o->target = 1;
        PgChipRange r = {{0, 15, 0, 90}};
        o->base.ops->auto_rotate(&o->base, r, 1);
        bool was_turning = false;
        for (int f = 0; f < 180; f++) {
            battle_sim_step(&b, SW_DT / 2);
            e->x = ex, e->y = ey;
            bool turning = o->motion.script == 5 || o->motion.script == 6;
            if (was_turning && !turning && at_stop < 0.0f) {
                at_stop = fabsf(remainderf(o->heading - h0, 360.0f));
                push_left = o->motion.spin_t[0] + o->motion.spin_t[1];
            }
            was_turning |= turning;
        }
        float end = fabsf(remainderf(o->heading - h0, 360.0f));
        AR_CHECK(at_stop > 0.0f && push_left == 0.0f && end - at_stop < 10.0f,
                 "stopped mid-push: stop at %.1f degrees, push time left %.3f s, ends at %.1f (coast %.1f, want under 10)",
                 at_stop, push_left, end, end - at_stop);
    }
    /* Cancel Lock On turns the mode off; again with no lock it's refused (12) */
    sw_setup(&b, 0, 1, 1, 0);
    {
        Oke *o = &b.oke[0];
        const PgChipTargetOps *ops = o->base.ops;
        o->locked = true;
        o->target = 1;
        PgChipRange r = {{0, 15, 0, 0}};
        ops->auto_rotate(&o->base, r, 1);
        int c1 = ops->cancel_lock_on(&o->base), c2 = ops->cancel_lock_on(&o->base);
        AR_CHECK(c1 == 0 && c2 == 0xC && !o->auto_rot, "Cancel Lock On: %d then %d, mode %d", c1, c2, o->auto_rot);
    }
#undef AR_CHECK
    printf("auto-rotate: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* ---- Standing turn speed (--turn-speed) ----
 * Rotate 135 and Rotate 45 on body 31 standing in the open. Compared with PPSSPP on
 * Windows (2026-12-19, the same body): 20 -> 100 degrees at about 125 degrees/s, ending
 * at 139.5 (Rotate 135) and 51.5 (Rotate 45) once the coast after the stop is over.
 * Three game rules set the pace:
 *   - the scripts run once a 30 Hz game frame (FUN_08859390 from FUN_0884c818);
 *   - a pose's time counts as spent under 1e-5 (FUN_08a6cd6c), so a 5-frame pose
 *     lasts 5 frames;
 *   - the turning push fades out towards its cap, value x 0.2667 (+0xb678, FUN_0884df08),
 *     and a turn's observer that is done ends both pushes (FUN_08840494).
 * Before these the port turned at about 170 degrees/s (Rotate 135 ended at 175). */
static int turn_speed_test(int verbose)
{
    static Battle b;
    static const struct { int deg; float lo, hi; } k[] = {{135, 137.0f, 147.0f}, {45, 48.0f, 58.0f}};
    int fails = 0;
    for (int i = 0; i < 2; i++) {
        sw_setup(&b, 31, 1, 1, 0);
        Oke *o = &b.oke[0];
        b.oke[1].x = o->x + 300.0f; /* out of the way */
        float h0 = o->heading, t20 = -1.0f, t100 = -1.0f;
        o->base.ops->rotate(&o->base, 1, k[i].deg);
        /* the port's normal speed: one step per 1/60 s display frame */
        for (int f = 0; f < 240; f++) {
            battle_sim_step(&b, SW_DT / 2.0f);
            float t = (float)(f + 1) * SW_DT / 2.0f, a = fabsf(o->heading - h0);
            if (a > 180.0f)
                a = 360.0f - a;
            if (t20 < 0.0f && a >= 20.0f)
                t20 = t;
            if (t100 < 0.0f && a >= 100.0f)
                t100 = t;
        }
        float a = fabsf(o->heading - h0);
        if (a > 180.0f)
            a = 360.0f - a;
        float rate = t20 >= 0.0f && t100 > t20 ? 80.0f / (t100 - t20) : 0.0f;
        bool ok = a > k[i].lo && a < k[i].hi && (k[i].deg < 100 || (rate > 110.0f && rate < 140.0f));
        fails += !ok;
        if (verbose || !ok) {
            printf("%s Rotate %d: ended at %.1f degrees (want %.0f..%.0f)", ok ? "  " : "FAIL", k[i].deg, a, k[i].lo, k[i].hi);
            if (k[i].deg >= 100)
                printf(", 20 -> 100 at %.0f degrees/s (want 110..140)", rate);
            printf("\n");
        }
    }
    return fails ? -1 : 1;
}

/* The body's sounds (0x08c83f28, 0x20 a body; docs/battle.md, "Battle sounds"): every
 * body walks, jumps, touches the drone, uses an option and runs out of energy; the
 * events are compared with the body's row of the table. */
static int g_body_se[256], g_body_other;
static void body_sound_count(void *user, int se, int oke, float x, float y)
{
    (void)user, (void)x, (void)y;
    if (oke == 0 && se >= 0 && se < 256)
        g_body_se[se]++;
    g_body_other += oke == 1;
}

static bool body_sound_battle(Battle *b, int body)
{
    if (!jump_battle(b, body, 2))
        return false;
    for (int i = 0; i < 2; i++) { /* no programs */
        memset(&b->oke[i].rec.software.main[0], 0, sizeof b->oke[i].rec.software.main[0]);
        b->oke[i].rec.software.main[0].b[0] = 0x80 | PGCHIP_RETURN;
        b->oke[i].rec.software.main[0].b[1] = 0x40;
    }
    drill_start(b, 1);
    b->oke[1].x = b->oke[0].x + 300.0f;
    b->sound = body_sound_count;
    memset(g_body_se, 0, sizeof g_body_se);
    g_body_other = 0;
    for (int f = 0; f < 60; f++)
        battle_sim_step(b, DT);
    return true;
}

static int body_sounds_test(int verbose)
{
    static Battle b;
    int fails = 0, walkers = 0, engines = 0;
    for (int body = 0; body <= 36; body++) {
        int se[8];
        for (int k = 0; k < 8; k++)
            se[k] = (int)gamedata_word(0x0047FF28u + 0x20u * (uint32_t)body + 4u * (uint32_t)k, 0xFFFFFFFFu);
#define HEARD(k) (se[k] >= 0 && se[k] < 256 ? g_body_se[se[k]] : 0)
        if (!body_sound_battle(&b, body)) {
            printf("FAIL: the cards aren't in the pack\n");
            return -1;
        }
        Oke *o = &b.oke[0];
        if (!o->motion.s)
            continue;
        bool walks = se[0] > 0;
        float bend = 0.0f, top_bend = 0.0f;
        /* standing: silent but for the engine */
        bool ok = HEARD(0) == 0 && HEARD(1) == 0 && HEARD(2) == 0;
        ok = ok && oke_engine_sound(o, &bend) == se[7] && bend == 0.0f && (se[7] >= 0) == !walks;
        /* 2 s of walking: footsteps on a body that has them, no start sound */
        o->base.ops->move(&o->base, 2, 0);
        /* the feet a new script plants first are silent (all four count as down when it
         * starts, FUN_08849334): the first sound comes with another foot */
        bool planted = false, first[4] = {false, false, false, false}, new_foot = !walks;
        for (int f = 0; f < 120; f++) {
            if (!oke_motion_busy(&o->motion))
                o->base.ops->move(&o->base, 2, 0);
            int heard = HEARD(0);
            battle_sim_step(&b, DT);
            for (int i = 0; i < 4 && !planted; i++)
                first[i] = o->motion.foot_t[i] > 0.0f;
            planted = planted || first[0] || first[1] || first[2] || first[3];
            if (heard == 0 && HEARD(0) > 0)
                for (int i = 0; i < 4; i++)
                    new_foot |= o->motion.foot_down[i] && !first[i];
            oke_engine_sound(o, &bend);
            top_bend = fmaxf(top_bend, bend);
        }
        int steps = HEARD(0), start0 = HEARD(1);
        ok = ok && new_foot && (walks ? steps >= 2 && steps <= 32 : steps == 0) && start0 == 0 && top_bend == 0.0f;
        /* a jump, a dash: the start sound once on a walker; else the engine rises */
        int starts[2] = {-1, -1};
        for (int k = 0; k < 2; k++) {
            body_sound_battle(&b, body);
            int r = k ? o->base.ops->quick_move(&o->base, 2) : o->base.ops->jump(&o->base, 2);
            if (r != 0)
                continue;
            float rise = 0.0f;
            for (int f = 0; f < 90; f++) {
                battle_sim_step(&b, DT);
                oke_engine_sound(o, &bend);
                rise = fmaxf(rise, bend);
            }
            starts[k] = HEARD(1);
            top_bend = fmaxf(top_bend, rise);
            ok = ok && starts[k] == (walks ? 1 : 0) && rise == (walks ? 0.0f : 0.25f) && bend == 0.0f;
        }
        /* an attack starts with the sound on every body */
        int attack = -1;
        body_sound_battle(&b, body);
        for (int kind = 0; kind < 3 && attack < 0; kind++)
            if (o->motion.s->count[0x22 + kind] > 0) {
                b.oke[1].x = o->x; /* something to attack in front */
                b.oke[1].y = o->y - 40.0f;
                o->heading = 0.0f;
                if (o->base.ops->attack(&o->base, kind) == 0) {
                    for (int f = 0; f < 6; f++)
                        battle_sim_step(&b, DT);
                    attack = HEARD(1);
                }
            }
        ok = ok && (attack < 0 || attack == 1);
        /* the drone put on top of it: one bump while they touch, from OKE 0 only */
        body_sound_battle(&b, body);
        b.oke[1].x = o->x + 1.0f;
        b.oke[1].y = o->y;
        b.oke[1].motion.h = o->motion.h;
        for (int f = 0; f < 4; f++)
            battle_sim_step(&b, DT);
        int bumps = HEARD(2);
        ok = ok && bumps == 1 && g_body_other == 0;
        /* an option, then no energy: the engine stops and stays off */
        body_sound_battle(&b, body);
        int option = -1;
        if (o->option_slots > 0) {
            o->option_id[0] = 2;
            o->option_uses[0] = 1;
            int r1 = o->base.ops->activate_option(&o->base, 0), r2 = o->base.ops->activate_option(&o->base, 0);
            option = HEARD(4);
            ok = ok && r1 == 0 && r2 != 0 && option == 1;
        }
        float energy = o->energy;
        o->energy = 0.0f;
        for (int f = 0; f < 4; f++)
            battle_sim_step(&b, DT);
        int off = oke_engine_sound(o, NULL);
        o->energy = energy;
        for (int f = 0; f < 4; f++)
            battle_sim_step(&b, DT);
        ok = ok && off == -1 && oke_engine_sound(o, NULL) == -1;
        fails += !ok;
        walkers += walks;
        engines += se[7] >= 0;
        if (verbose || !ok)
            printf("%s body %2d: %d footsteps in 2 s%s, %d start sounds while walking, %d on a jump, %d on a dash, %d on an attack, "
                   "%d bump, %d option, engine %d bend %.2f\n",
                   ok ? "  " : "FAIL", body, steps, new_foot ? "" : " (the first one heard)", start0, starts[0], starts[1], attack, bumps, option, se[7],
                   top_bend);
#undef HEARD
    }
    printf("body sounds: %d bodies with footsteps, %d with an engine, %d failures\n", walkers, engines, fails);
    return fails ? -1 : 1;
}

/* --pair-search: the Collision tests hit boxes only of pairs whose bounds meet
 * (FUN_08b0cd68), and the bounds of a wide body at an angle are narrower than its boxes:
 * no touch, no hit there. And two bodies on ground of different height touch only where
 * they really are. */
static float g_step_x; /* the ground is 40 higher from here on */
static float step_ground(void *user, float x, float y)
{
    (void)user, (void)y;
    return x > g_step_x ? 40.0f : 0.0f;
}

static int pair_boxes(const Oke *o, OkeObb out[OKE_BOXES])
{
    int n = oke_skel_boxes(o->motion.s, &o->motion.cur, out);
    for (int i = 0; i < n; i++) {
        float f[2], c = out[i].c[1];
        oke_body_to_field(o->x, o->y, o->heading, out[i].c, f);
        out[i].c[0] = f[0], out[i].c[1] = c + o->motion.h, out[i].c[2] = f[1];
        for (int a = 0; a < 3; a++) {
            oke_body_to_field(0.0f, 0.0f, o->heading, out[i].ax[a], f);
            out[i].ax[a][0] = f[0], out[i].ax[a][2] = f[1];
        }
    }
    return n;
}

static int pair_search_test(int verbose)
{
    static Battle b;
    int fails = 0, apart = 0, wrong = 0, touched = 0;
    /* body 31 (wide) at three angles, body 4 put ever nearer to its side */
    for (int step = 0; step < 240; step++) {
        body_sound_battle(&b, 4);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        int32_t body = 31;
        memcpy(b.oke[1].rec.hardware + 0x240, &body, sizeof body);
        drill_start(&b, 1);
        e->x = 360.0f;
        o->y = e->y = 320.0f;
        o->x = e->x + 14.0f - (float)(step / 3) * 0.15f;
        o->heading = 0.0f;
        e->heading = 30.0f + 30.0f * (float)(step % 3);
        battle_sim_step(&b, DT);
        battle_sim_step(&b, DT);
        OkeObb bo[OKE_BOXES], be[OKE_BOXES];
        int no = pair_boxes(o, bo), ne = pair_boxes(e, be);
        bool boxes = false;
        for (int i = 0; i < no; i++)
            for (int k = 0; k < ne; k++)
                boxes |= oke_obb_overlap(&bo[i], &be[k]);
        float alo[3], ahi[3], blo[3], bhi[3];
        oke_bounds(o, alo, ahi);
        oke_bounds(e, blo, bhi);
        bool meet = battle_bounds_meet(alo, ahi, blo, bhi);
        bool touch = hypotf(o->motion.contact[0], o->motion.contact[1]) > 0.0f;
        apart += boxes && !meet;
        touched += touch;
        wrong += touch != (boxes && meet);
    }
    bool ok = apart >= 4 && touched > 5 && wrong == 0;
    fails += !ok;
    if (verbose || !ok)
        printf("%s bodies: %d touches, %d places where only the hit boxes meet, %d wrong\n", ok ? "  " : "FAIL", touched, apart,
               wrong);
    /* two bodies side by side, one 40 higher */
    for (int high = 0; high < 2; high++) {
        body_sound_battle(&b, 14);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        o->x = 358.0f;
        e->x = 362.0f;
        o->y = e->y = 360.0f;
        g_step_x = high ? 360.0f : 1e9f;
        b.ground = step_ground;
        battle_sim_step(&b, DT);
        battle_sim_step(&b, DT);
        bool touch = hypotf(o->motion.contact[0], o->motion.contact[1]) > 0.0f;
        ok = touch == !high;
        fails += !ok;
        if (verbose || !ok)
            printf("%s 4 apart, %s: %s\n", ok ? "  " : "FAIL", high ? "one 40 higher" : "same height", touch ? "touch" : "no touch");
    }
    return fails ? -1 : 1;
}

/* Two slips of the original in its box tests, and the push of a mine (--box-slips):
 * - FUN_08b0bec4 takes both boxes turned the other way round;
 * - where two bodies are tested, later boxes on a bone of the second one stand at the
 *   middle of the bone's first box;
 * - a mine throws a body backwards, whatever way the mine moved. */
static int box_slips_test(int verbose)
{
    int fails = 0;
    /* a long box turned by 45 degrees, a small one off each of its ends */
    const float c = 0.70710678f;
    OkeObb lng = {{0, 0, 0}, {{c, 0, -c}, {0, 1, 0}, {c, 0, c}}, {10, 1, 1}};
    for (int side = -1; side <= 1; side += 2) {
        OkeObb dot = {{5, 0, 5.0f * (float)side}, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {0.5f, 0.5f, 0.5f}};
        float p[3] = {dot.c[0], dot.c[1], dot.c[2]};
        bool really = oke_obb_contains(&lng, p), game = oke_obb_overlap(&lng, &dot), other = oke_obb_overlap(&dot, &lng);
        bool ok = really == (side < 0) && game == (side > 0) && other == game;
        fails += !ok;
        if (verbose || !ok)
            printf("%s box end %+d: really in it %d, the game's test %d / %d\n", ok ? "  " : "FAIL", side, really, game, other);
    }
    /* body 4 put ever nearer to body 17, which has bones with several boxes */
    int shared = 0, wrong = 0;
    for (int step = 0; step < 240; step++) {
        static Battle b;
        body_sound_battle(&b, 4);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        int32_t body = 17;
        memcpy(b.oke[1].rec.hardware + 0x240, &body, sizeof body);
        drill_start(&b, 1);
        e->x = 360.0f;
        o->y = e->y = 320.0f;
        o->x = e->x + 14.0f - (float)(step / 3) * 0.15f;
        o->heading = 0.0f;
        e->heading = 30.0f + 30.0f * (float)(step % 3);
        battle_sim_step(&b, DT);
        battle_sim_step(&b, DT);
        OkeObb bo[OKE_BOXES], be[OKE_BOXES], bs[OKE_BOXES];
        int no = pair_boxes(o, bo), ne = pair_boxes(e, be);
        const OkeBox *line = e->motion.s->box;
        bool own = false, first = false;
        for (int k = 0; k < ne; k++) {
            bs[k] = be[k];
            for (int j = 0; j < k; j++)
                if (line[j].bone == line[k].bone) {
                    memcpy(bs[k].c, be[j].c, sizeof bs[k].c);
                    break;
                }
            for (int i = 0; i < no; i++) {
                own |= oke_obb_overlap(&bo[i], &be[k]);
                first |= oke_obb_overlap(&bo[i], &bs[k]);
            }
        }
        float alo[3], ahi[3], blo[3], bhi[3];
        oke_bounds(o, alo, ahi);
        oke_bounds(e, blo, bhi);
        bool touch = hypotf(o->motion.contact[0], o->motion.contact[1]) > 0.0f;
        shared += own != first;
        wrong += touch != (first && battle_bounds_meet(alo, ahi, blo, bhi));
    }
    bool good = shared > 0 && wrong == 0;
    fails += !good;
    if (verbose || !good)
        printf("%s boxes on one bone: %d places where it matters, %d wrong\n", good ? "  " : "FAIL", shared, wrong);
    /* a mine on the ground under a body that faces four ways */
    for (int turn = 0; turn < 4; turn++) {
        static Battle b;
        g_sw_enemy_body = 22; /* low: its boxes reach the ground */
        sw_setup(&b, 0, 1, 52, 1);
        g_sw_enemy_body = -1;
        static const float k_size[6] = {-3.0f, 0.0f, -3.0f, 3.0f, 3.0f, 3.0f};
        battle_mine_bounds(&b, 3, k_size); /* weapon 52's; the model isn't loaded here */
        Oke *o = &b.oke[0], *e = &b.oke[1];
        const PgChipTargetOps *ops = o->base.ops;
        ops->start_reticle(&o->base, 1);
        ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
        bool put = false, hit = false;
        float head = 90.0f * (float)turn, x = 0.0f, y = 0.0f;
        int hp = e->hp;
        for (int f = 0; f < 20 * 30 && !hit; f++) {
            for (int i = 0; i < MAX_SHOTS && !put; i++)
                if (b.shots[i].live && b.shots[i].mine >= 0 && b.shots[i].mstate == 1) {
                    e->x = b.shots[i].x + 0.5f;
                    e->y = b.shots[i].y + 0.5f;
                    e->heading = head;
                    put = true;
                    hp = e->hp;
                }
            x = e->x;
            y = e->y;
            battle_sim_step(&b, SW_DT);
            hit = put && e->hp < hp;
        }
        for (int f = 0; f < 4; f++)
            battle_sim_step(&b, SW_DT);
        float back = -((e->x - x) * sinf(head * 0.017453293f) - (e->y - y) * cosf(head * 0.017453293f));
        float way = hypotf(e->x - x, e->y - y);
        /* the push is turned by up to 30 degrees towards the line from the mine */
        bool ok = hit && way > 1.0f && back > 0.8f * way;
        fails += !ok;
        if (verbose || !ok)
            printf("%s mine under a body facing %3.0f: hit %d, thrown %.1f, backwards %.1f\n", ok ? "  " : "FAIL", head, hit, way, back);
    }
    return fails ? -1 : 1;
}

/* One step of body `body`, standing at field point (360 + dx, 320) turned to `heading`,
 * beside object `box` with the model bounds `mb`, turned by `turn`: 1 when the step
 * marked a touch. *over: its hit boxes (each at its bone's first box's middle) meet the
 * object's box; *near: its outline meets the bounds of an unturned object. */
static bool outline_step(int32_t body, float dx, float heading, SceneryBox box, const float mb[6], float turn,
                         bool *over, bool *near)
{
    static Battle b;
    body_sound_battle(&b, 4);
    Oke *o = &b.oke[0];
    memcpy(o->rec.hardware + 0x240, &body, sizeof body);
    drill_start(&b, 1);
    int i = battle_scenery_add(&b, 360.0f, 320.0f, 0.0f, turn, 0, false, &box, 1, false, &box, 1, false);
    battle_scenery_bounds(&b, i, mb);
    b.oke[1].y = 500.0f;
    o->x = 360.0f + dx;
    o->y = 320.0f;
    o->heading = heading;
    battle_sim_step(&b, DT);
    battle_sim_step(&b, DT);
    OkeObb bo[OKE_BOXES];
    int no = pair_boxes(o, bo);
    const OkeBox *line = o->motion.s->box;
    float c = cosf(turn), sn = sinf(turn);
    OkeObb rock = {{360.0f + c * box.c[0] + sn * box.c[2], box.c[1], 320.0f - sn * box.c[0] + c * box.c[2]},
                   {{c, 0, -sn}, {0, 1, 0}, {sn, 0, c}},
                   {box.size[0] * 0.5f, box.size[1] * 0.5f, box.size[2] * 0.5f}};
    *over = false;
    for (int k = 0; k < no; k++) {
        OkeObb at = bo[k];
        for (int j = 0; j < k; j++)
            if (line[j].bone == line[k].bone) {
                memcpy(at.c, bo[j].c, sizeof at.c);
                break;
            }
        *over |= oke_obb_overlap(&at, &rock);
    }
    float lo[3], hi[3];
    oke_bounds(o, lo, hi);
    const float mlo[3] = {360.0f + mb[0], mb[1], 320.0f + mb[2]}, mhi[3] = {360.0f + mb[3], mb[4], 320.0f + mb[5]};
    *near = battle_bounds_meet(lo, hi, mlo, mhi);
    return hypotf(o->motion.contact[0], o->motion.contact[1]) > 0.0f;
}

/* A body and a rock touch only when the body's outline (oke_bounds) meets the bounds of
 * the rock's model (FUN_08862edc, FUN_08b0cd68). (a) Wide bodies at an angle next to a
 * rock whose model is as large as its box: at some places the hit boxes overlap and the
 * outlines don't, and there's no touch. (b) A model that reaches to one side only, turned
 * by a quarter: the game turns its bounds the other way, so a body at its far end walks
 * through; unturned it is touched there. */
static int scenery_outline_test(int verbose)
{
    int fails = 0, apart = 0, touched = 0, wrong = 0;
    const SceneryBox cube = {{0, 10, 0}, {8, 20, 8}, 0};
    const float cube_mb[6] = {-4, 0, -4, 4, 20, 4};
    for (int body = 0; body < 34; body++)
        for (int step = 0; step < 24; step++) {
            bool over, near;
            bool touch = outline_step(body, 14.0f - (float)(step / 2) * 0.6f, step % 2 ? 45.0f : 30.0f, cube, cube_mb, 0.0f,
                                      &over, &near);
            apart += over && !near;
            touched += touch;
            wrong += touch != (over && near);
        }
    bool ok = apart > 0 && touched > 0 && wrong == 0;
    fails += !ok;
    if (verbose || !ok)
        printf("%s rock outline: %d touches, %d places where only the outlines are apart, %d wrong\n", ok ? "  " : "FAIL",
               touched, apart, wrong);
    const SceneryBox arm = {{0, 10, 20}, {8, 20, 40}, 0};
    const float arm_mb[6] = {-4, 0, 0, 4, 20, 40};
    bool over, near;
    bool turned = outline_step(14, 30.0f, 0.0f, arm, arm_mb, 1.5707964f, &over, &near); /* z of the model lies along +x */
    const SceneryBox side = {{20, 10, 0}, {40, 20, 8}, 0};
    const float side_mb[6] = {0, 0, -4, 40, 20, 4};
    bool over2;
    bool plain = outline_step(14, 30.0f, 0.0f, side, side_mb, 0.0f, &over2, &near);
    ok = over && !turned && over2 && plain;
    fails += !ok;
    if (verbose || !ok)
        printf("%s lopsided rock: turned by a quarter touch %d (in it %d), unturned touch %d (in it %d)\n", ok ? "  " : "FAIL",
               turned, over, plain, over2);
    return fails ? -1 : 1;
}

/* ---- Bullets, mines and flying pieces against scenery (--scenery-shots) ---- */
static int g_ss_scenery, g_ss_ground, g_ss_mine;
static void ss_end(void *user, const Shot *s, int why)
{
    (void)user, (void)s;
    g_ss_scenery += why == SHOT_END_SCENERY;
    g_ss_ground += why == SHOT_END_GROUND;
    g_ss_mine += why == SHOT_END_MINE;
}

static float ss_hill(void *user, float x, float y) /* a cliff-like slope from x = 370 on */
{
    (void)user, (void)y;
    return x < 370.0f ? 0.0f : (x - 370.0f) * 2.0f;
}

/* Two bodies far off, no scenery. */
static void ss_setup(Battle *b)
{
    sw_setup(b, 0, 1, 1, 0);
    b->oke[0].x = b->oke[0].y = 60.0f;
    b->oke[1].x = b->oke[1].y = 100.0f;
    b->shot_end = ss_end;
    g_ss_scenery = g_ss_ground = g_ss_mine = 0;
}

static Shot *ss_shot(Battle *b, int slot, float x, float y, float z, float vx, float vz)
{
    Shot *s = &b->shots[slot];
    memset(s, 0, sizeof *s);
    s->live = true;
    s->owner = s->from = 0;
    s->mine = s->target = -1;
    unturned(s);
    s->bullet = 5;
    s->split_at = s->falloff_after = 3.4e38f;
    s->serial = 70001u + (uint32_t)slot;
    s->x = x;
    s->y = y;
    s->z = z;
    s->vx = vx;
    s->vz = vz;
    return s;
}

/* The place of the one effect that isn't there before the step, and how many there are. */
static int ss_frame(Battle *b, float at[3])
{
    int n = 0;
    memset(b->fx, 0, sizeof b->fx);
    for (int f = 0; f < 2; f++) {
        battle_sim_step(b, 1.0f / 60.0f);
        for (int k = 0; k < MAX_FX; k++)
            if (b->fx[k].live && b->fx[k].age < 1.0f / 60.0f + 1e-4f && f == 1) {
                at[0] = b->fx[k].x;
                at[1] = b->fx[k].h;
                at[2] = b->fx[k].y;
            }
    }
    for (int k = 0; k < MAX_FX; k++)
        n += b->fx[k].live;
    return n;
}

/* CBattleScene::Collision (FUN_08865a2c): a bullet's step is one straight line, the
 * nearest of a scenery box and the land's triangles ends it, exactly where it enters;
 * all of a frame's bullets are tested before any does damage; a mine is as large as its
 * model and blows up once for every box it touches; and before any of these the bounds
 * must meet the ones of the object's model, turned the wrong way round (FUN_08862edc). */
static int scenery_shots_test(int verbose)
{
    static Battle b;
    int fails = 0;
    float at[3] = {0.0f, 0.0f, 0.0f};
#define SS_CHECK(cond, ...)                      \
    do {                                         \
        bool ok_ = (cond);                       \
        fails += !ok_;                           \
        if (verbose || !ok_) {                   \
            printf("%s ", ok_ ? "  " : "FAIL");  \
            printf(__VA_ARGS__);                 \
            printf("\n");                        \
        }                                        \
    } while (0)
    const SceneryBox cube = {{0, 10, 0}, {8, 20, 8}, 0}, thin = {{0, 10, 0}, {0.1f, 20, 8}, 0};
    /* (a) where a bullet enters a box, (b) a box thinner than half a unit */
    ss_setup(&b);
    battle_scenery_add(&b, 367.13f, 360.0f, 0.0f, 0.0f, 0, false, &cube, 1, false, &cube, 1, false);
    ss_shot(&b, 0, 360.0f, 360.0f, 5.0f, 300.0f, 0.0f);
    ss_frame(&b, at);
    SS_CHECK(g_ss_scenery == 1 && fabsf(at[0] - 363.13f) < 2e-3f, "bullet enters the box at x %.3f (want 363.130)", at[0]);
    ss_setup(&b);
    battle_scenery_add(&b, 365.27f, 360.0f, 0.0f, 0.0f, 0, false, &thin, 1, false, &thin, 1, false);
    ss_shot(&b, 0, 360.0f, 360.0f, 5.0f, 300.0f, 0.0f);
    ss_frame(&b, at);
    SS_CHECK(g_ss_scenery == 1, "a wall 0.1 thick stops %d of 1 bullets", g_ss_scenery);
    /* (c) the land from above, at its exact height, (d) from below not at all, (e) a box in front of it */
    ss_setup(&b);
    ss_shot(&b, 0, 360.0f, 360.0f, 3.07f, 300.0f, -300.0f);
    ss_frame(&b, at);
    SS_CHECK(g_ss_ground == 1 && fabsf(at[0] - 363.07f) < 2e-3f, "bullet meets the ground at x %.3f (want 363.070)", at[0]);
    ss_setup(&b);
    b.ground = ss_hill;
    ss_shot(&b, 0, 375.0f, 360.0f, 5.0f, -300.0f, 0.0f); /* starts in the hill, 5 under */
    ss_frame(&b, at);
    SS_CHECK(g_ss_ground == 0 && b.shots[0].live, "a bullet that starts under the ground flies out of it (%d stopped)",
             g_ss_ground);
    ss_setup(&b);
    battle_scenery_add(&b, 365.0f, 360.0f, 0.0f, 0.0f, 0, false, &thin, 1, false, &thin, 1, false);
    ss_shot(&b, 0, 360.0f, 360.0f, 5.1f, 300.0f, -300.0f);
    ss_frame(&b, at);
    SS_CHECK(g_ss_scenery == 1 && g_ss_ground == 0, "a box just before the ground wins (box %d, ground %d)", g_ss_scenery,
             g_ss_ground);
    /* (f) two bullets in one frame at a box with 1 hit point */
    ss_setup(&b);
    int i = battle_scenery_add(&b, 367.0f, 360.0f, 0.0f, 0.0f, 0, false, &cube, 1, false, &cube, 1, false);
    b.scenery[i].hp = 1;
    ss_shot(&b, 0, 360.0f, 360.0f, 5.0f, 300.0f, 0.0f);
    ss_shot(&b, 1, 360.0f, 361.0f, 5.0f, 300.0f, 0.0f);
    ss_frame(&b, at);
    SS_CHECK(g_ss_scenery == 2 && b.scenery[i].state == 2, "two bullets at a box with 1 HP: %d stopped by it, state %d",
             g_ss_scenery, b.scenery[i].state);
    /* (g) a mine 2.5 off a box of two halves: its model, 6 wide, touches both; one 2 wide doesn't */
    const SceneryBox halves[2] = {{{0, 10, -2}, {8, 20, 4}, 0}, {{0, 10, 2}, {8, 20, 4}, 0}};
    for (int wide = 0; wide < 2; wide++) {
        ss_setup(&b);
        const float w = wide ? 3.0f : 1.0f, mb[6] = {-w, -1.0f, -w, w, 1.0f, w};
        battle_mine_bounds(&b, 0, mb);
        battle_scenery_add(&b, 366.5f, 360.0f, 0.0f, 0.0f, 0, false, halves, 2, false, halves, 2, false);
        Shot *m = ss_shot(&b, 0, 360.0f, 360.0f, 1.0f, 0.0f, 0.0f);
        m->bullet = -1;
        m->mine = 0;
        m->rounds = 1;
        m->cool = 100.0f;
        m->age = 1.0f; /* past its launch smoke */
        m->mstate = 1;
        int fx = ss_frame(&b, at);
        SS_CHECK(g_ss_mine == wide && fx == 2 * wide, "a mine %.0f wide, 2.5 off two boxes: %d blown up, %d explosions", w * 2.0f,
                 g_ss_mine, fx);
    }
    /* (h) an object that reaches to one side only, turned by a quarter: the game turns the
     * bounds the other way, so bullets and pieces go through its far end; unturned they hit */
    const SceneryBox arm = {{0, 10, 20}, {8, 20, 40}, 0};
    const float arm_mb[6] = {-4, 0, 0, 4, 20, 40}, ax[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const float h[3] = {1, 1, 1}, whole[6] = {-1, -1, -1, 1, 1, 1};
    for (int turn = 0; turn < 2; turn++) {
        ss_setup(&b);
        i = battle_scenery_add(&b, 360.0f, 360.0f, 0.0f, turn ? 1.5707964f : 0.0f, 0, false, &arm, 1, false, &arm, 1, false);
        battle_scenery_bounds(&b, i, arm_mb);
        float x = turn ? 390.0f : 360.0f, y = turn ? 360.0f : 390.0f; /* 30 out along the arm */
        ss_shot(&b, 0, x, y, 25.0f, 0.0f, -300.0f);
        ss_frame(&b, at);
        const float c[3] = {x, 10.0f, y};
        int box = battle_scenery_touch(&b, c, ax, h, NULL), piece = battle_scenery_touch(&b, c, ax, h, whole);
        SS_CHECK(g_ss_scenery == !turn && box == i && piece == (turn ? -1 : i),
                 "lopsided object, turned %d: bullet hits %d, piece in its box %d, touches %d", turn, g_ss_scenery, box == i,
                 piece == i);
    }
#undef SS_CHECK
    return fails ? -1 : 1;
}

/* A plane that falls `g_fall[0]` a unit towards +x and `g_fall[1]` towards +y. */
static float g_fall[2];
static float fall_ground(void *user, float x, float y)
{
    (void)user;
    return -g_fall[0] * (x - 360.0f) - g_fall[1] * (y - 360.0f);
}
static void fall_normal(void *user, float x, float y, float n[3])
{
    (void)user, (void)x, (void)y;
    float l = sqrtf(g_fall[0] * g_fall[0] + 1.0f + g_fall[1] * g_fall[1]);
    n[0] = g_fall[0] / l;
    n[1] = 1.0f / l;
    n[2] = g_fall[1] / l;
}

/* ---- Mines that turn (--mine-turn) ----
 * FUN_088156c8 / FUN_088167a8: a thrown mine isn't turned; it lands with its model's
 * lowest point on the ground and its up axis along the ground's; one that rolls turns
 * forwards by its way / half its height; its push follows the slope; and its box turns
 * with it. */
static Shot *mt_mine(Battle *b, int row, int state, const float box[6])
{
    ss_setup(b);
    b->ground = fall_ground;
    b->ground_normal = fall_normal;
    battle_mine_bounds(b, row, box);
    Shot *m = ss_shot(b, 0, 360.0f, 360.0f, 0.0f, 0.0f, 0.0f);
    m->bullet = -1;
    m->mine = row;
    m->rounds = 1;
    m->cool = 100.0f;
    m->age = 1.0f; /* past its launch smoke */
    m->mstate = state;
    m->z = -box[1];
    return m;
}

static float mt_off(const Shot *m, const float want[3][3])
{
    float d = 0.0f;
    for (int i = 0; i < 9; i++)
        d = fmaxf(d, fabsf(m->mine_ax[i / 3][i % 3] - want[i / 3][i % 3]));
    return d;
}

static int mine_turn_test(int verbose)
{
    static Battle b;
    int fails = 0;
    static float at[3];
    const float box[6] = {-1.0f, -0.5f, -1.0f, 1.0f, 1.5f, 1.0f}; /* 2 high, its place 0.5 up */
    const float flat[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
#define MT_CHECK(ok, ...)                                                                                              \
    do {                                                                                                               \
        bool ok_ = (ok);                                                                                               \
        if (verbose || !ok_)                                                                                           \
            printf("%s", ok_ ? "ok   " : "FAIL "), printf(__VA_ARGS__), printf("\n");                                  \
        fails += !ok_;                                                                                                 \
    } while (0)
    /* (a) thrown down onto a slope that falls 0.5 a unit towards +x */
    for (int row = 0; row < 3; row++) {
        g_fall[0] = 0.5f, g_fall[1] = 0.0f;
        Shot *m = mt_mine(&b, row, 0, box);
        m->z = 6.0f;
        m->vz = -30.0f;
        float air = 0.0f;
        for (int f = 0; f < 60 && m->live && m->mstate == 0; f++) {
            air = fmaxf(air, mt_off(m, flat));
            battle_sim_step(&b, SW_DT);
        }
        const float c = 2.0f / sqrtf(5.0f), sn = 1.0f / sqrtf(5.0f);
        const float want[3][3] = {{c, -sn, 0}, {sn, c, 0}, {0, 0, 1}};
        float up = m->z - fall_ground(NULL, m->x, m->y);
        MT_CHECK(m->live && m->mstate == 1 && air < 1e-6f && fabsf(up - 0.5f) < 1e-4f && mt_off(m, want) < 1e-4f,
                 "mine %d lands on a slope: off by %.5f in the air, %.5f down, its place %.4f up", row, air,
                 mt_off(m, want), up);
    }
    /* (b) one kicked along +x (state 3) and a roller (row 1, state 1) that glides on +y: it
     * turns forwards, its top goes the way it moves */
    g_fall[0] = 0.0f;
    for (int kind = 0; kind < 2; kind++) {
        Shot *m = mt_mine(&b, 1, kind ? 1 : 3, box);
        if (kind)
            m->vy = 9.0f;
        else
            m->vx = 9.0f;
        float was[3] = {m->x, m->z, m->y}, angle = 0.0f;
        for (int f = 0; f < 6; f++) {
            battle_sim_step(&b, SW_DT);
            float way = hypotf(m->x - was[0], m->y - was[2]);
            if (way > 0.0f) /* the kicked one takes 1/60 of its speed a frame */
                angle += kind ? way : hypotf(m->vx, m->vy) / 60.0f;
            was[0] = m->x, was[2] = m->y;
        }
        const float *up = m->mine_ax[1];
        float got = atan2f(kind ? up[2] : up[0], up[1]);
        MT_CHECK(m->live && angle > 0.1f && fabsf(got - angle) < 1e-3f && fabsf(kind ? up[0] : up[2]) < 1e-5f,
                 "%s: turned forwards by %.4f, its way asks for %.4f", kind ? "a rolling mine" : "a kicked mine", got, angle);
    }
    /* (c) a robot 25 away up the slope: the roller's push climbs with the ground */
    g_fall[0] = -0.2f;
    Shot *m = mt_mine(&b, 1, 1, box);
    b.oke[1].x = 385.0f, b.oke[1].y = 360.0f;
    for (int f = 0; f < 4 && m->push_x == 0.0f; f++)
        battle_sim_step(&b, SW_DT);
    float len = sqrtf(m->push_x * m->push_x + m->push_y * m->push_y + m->push_z * m->push_z);
    MT_CHECK(fabsf(len - 1.5f) < 1e-3f && fabsf(m->push_z - 0.2f * m->push_x) < 1e-3f,
             "the push up a slope of 0.2: %.3f across, %.3f up, %.3f long", m->push_x, m->push_z, len);
    /* (d) a mine 12 long and 2 wide, 4 off a rock: only turned along it does it touch */
    const float bar[6] = {-1.0f, -1.0f, -6.0f, 1.0f, 1.0f, 6.0f};
    const SceneryBox rock = {{0, 10, 0}, {4, 20, 4}, 0};
    g_fall[0] = 0.0f;
    for (int turn = 0; turn < 2; turn++) {
        m = mt_mine(&b, 0, 0, bar);
        battle_scenery_add(&b, 366.0f, 360.0f, 0.0f, 0.0f, 0, false, &rock, 1, false, &rock, 1, false);
        m->z = 8.0f; /* in the air: it keeps its turn */
        if (turn) {
            const float ax[3][3] = {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}};
            memcpy(m->mine_ax, ax, sizeof ax);
        }
        ss_frame(&b, at);
        MT_CHECK(g_ss_mine == turn, "a long mine beside a rock, turned %d: blown up %d", turn, g_ss_mine);
    }
    /* a roller jumps on the frame its move brings it within 12 of its target (PPSSPP, 2026-12-30:
     * 16 of 16 first jumps), and both the jump and its landing smoke; so does a pop-up's landing */
    g_fall[0] = g_fall[1] = 0.0f;
    for (int kind = 0; kind < 2; kind++) {
        Shot *m = mt_mine(&b, kind ? 0 : 1, 1, box); /* rows 0 and 1: weapons 49 and 50 */
        Oke *e = &b.oke[1];
        e->x = m->x + (kind ? 6.0f : 12.5f);
        e->y = m->y;
        m->vx = kind ? 0.0f : 25.0f; /* across 0.79 with this frame's 0.95 */
        int first = b.fx_next;
        battle_sim_step(&b, SW_DT);
        int up = b.fx_next - first;
        bool jumped = m->jumped;
        for (int f = 0; f < 200 && m->live && m->jumped; f++) {
            first = b.fx_next;
            m->rounds = 0;
            e->x = m->x + 200.0f; /* out of its reach */
            battle_sim_step(&b, SW_DT);
        }
        int down = 0;
        for (int k = first; k < b.fx_next; k++)
            down += b.fx[k % MAX_FX].effect == MINE_SMOKE_FX;
        MT_CHECK(jumped && up >= 1 && m->live && !m->jumped && down == 1, "%s: up at once %d, smoke %d; landed %d, smoke %d",
                 kind ? "pop-up" : "roller coming within 12", jumped, up, !m->jumped, down);
    }
#undef MT_CHECK
    return fails ? -1 : 1;
}

/* `body`, facing -y, stands or walks forward for 2 s on the plane, kept gliding ahead at
 * `push` units/s: its move across (x) and forward. */
static void fall_walk(int body, bool walk, float push, float fx, float fy, float *across, float *ahead)
{
    static Battle b;
    g_fall[0] = fx;
    g_fall[1] = fy;
    sw_setup(&b, body, 1, 1, 0);
    b.ground = fall_ground;
    b.ground_normal = fall_normal;
    Oke *o = &b.oke[0];
    b.oke[1].x = o->x + 300.0f;
    o->heading = 0.0f;
    if (walk)
        o->base.ops->move(&o->base, 2, 2000);
    float x0 = o->x, y0 = o->y;
    for (int f = 0; f < 2 * 60; f++) {
        if (push > 0.0f)
            o->motion.vy = -push;
        battle_sim_step(&b, SW_DT / 2.0f);
    }
    *across = o->x - x0;
    *ahead = y0 - o->y;
}

/* Slopes (FUN_0884f434, FUN_0884df08): a walker's step downhill is turned away from the
 * ground's up direction until it runs along the ground, so on a slope that also falls to
 * one side it drifts to the other; uphill it doesn't. The planted feet are measured from
 * the ground under the place after the glide, so body 14, whose second foot is just over
 * the limit, takes shorter steps while it is pushed uphill. A hovering body slides down,
 * and stays on level ground. */
static int slope_walk_test(int verbose)
{
    int fails = 0;
    float a0, f0, a1, f1, a2, f2, a3, f3;
    fall_walk(13, true, 0.0f, 0.0f, 0.0f, &a0, &f0);
    fall_walk(13, true, 0.0f, 0.2f, -0.2f, &a1, &f1); /* down ahead and to the right */
    fall_walk(13, true, 0.0f, 0.2f, 0.2f, &a2, &f2);  /* up ahead, down to the right */
    bool ok = a1 - a0 < -1.0f && fabsf(a2 - a0) < 0.3f && f1 < f0;
    fails += !ok;
    if (verbose || !ok)
        printf("%s walk: level %.2f across %.2f ahead, downhill %.2f / %.2f, uphill %.2f / %.2f\n", ok ? "  " : "FAIL", a0,
               f0, a1, f1, a2, f2);
    fall_walk(14, true, 15.0f, 0.0f, 0.0f, &a0, &f0);
    fall_walk(14, true, 15.0f, 0.0f, 0.1f, &a3, &f3);
    ok = f3 < f0 * 0.95f;
    fails += !ok;
    if (verbose || !ok)
        printf("%s body 14 pushed ahead: %.2f on level ground, %.2f uphill\n", ok ? "  " : "FAIL", f0, f3);
    fall_walk(16, false, 0.0f, 0.0f, 0.0f, &a0, &f0);
    fall_walk(16, false, 0.0f, 0.2f, 0.0f, &a1, &f1);
    fall_walk(13, false, 0.0f, 0.2f, 0.0f, &a2, &f2);
    ok = fabsf(a0) < 0.01f && a1 > 0.1f && fabsf(a2) < 0.01f;
    fails += !ok;
    if (verbose || !ok)
        printf("%s standing: hover on level ground %.2f, on a slope %.2f; walker on the slope %.2f\n", ok ? "  " : "FAIL", a0,
               a1, a2);
    return fails ? -1 : 1;
}

/* ---- A leaning tank's aim (--lean-aim) ----
 * FUN_0887f078 / FUN_08b53338: before a mount's pitch is read, the direction to the
 * target is turned to the mount's yaw about the WORLD's up axis, whatever way the tank
 * leans. PPSSPP (Windows, 2026-12-30): the mines a leaning tank throws leave so. Worked
 * out here in the field's axes, for the mounts whose parent bone isn't turned. */
static void la_axis(const float ax[3][3], const float fr[12], int c, float out[3]) /* a bone's axis in the field */
{
    for (int k = 0; k < 3; k++)
        out[k] = fr[c * 3] * ax[0][k] + fr[c * 3 + 1] * ax[1][k] + fr[c * 3 + 2] * ax[2][k];
}

static float la_dot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static int lean_aim_test(int verbose)
{
    static Battle b;
    int fails = 0, seen = 0, told = 0;
    for (int body = 0; body < 0x24; body++)
        for (int slot = 0; slot < 3; slot++) {
            g_fall[0] = 0.15f;
            g_fall[1] = -0.1f;
            sw_setup(&b, body, slot, 1, 200);
            Oke *o = &b.oke[0], *e = &b.oke[1];
            const OkeScripts *sc = o->motion.s;
            if (!sc || o->motion.move_type != 3 || !o->weapon[slot] || sc->mount_aim[slot] <= 0)
                continue;
            b.ground = fall_ground;
            b.ground_normal = fall_normal;
            o->heading = 40.0f;
            e->x = o->x + 60.0f; /* to its side */
            e->y = o->y + 20.0f;
            o->target = 1;
            o->locked = true;
            if (o->base.ops->start_reticle(&o->base, slot))
                continue;
            for (int f = 0; f < 90; f++)
                battle_sim_step(&b, SW_DT);
            int bone = sc->mount_aim[slot], muzzle = sc->mount_bone[slot];
            float pf[12], mf[12], mp[12], place[3], ax[3][3], p[3][3], q[3][3], z[3], d[3], r[3];
            if (!oke_skel_frame(sc, &o->motion.cur, sc->parent[bone], pf) ||
                !oke_skel_frame(sc, &o->motion.cur, muzzle, mf) ||
                !oke_skel_frame(sc, &o->motion.cur, sc->parent[muzzle], mp) || !battle_bone_place(o, muzzle, place))
                continue;
            oke_axes(o, ax);
            for (int c = 0; c < 3; c++) {
                la_axis(ax, pf, c, p[c]);
                la_axis(ax, mp, c, q[c]);
            }
            la_axis(ax, mf, 2, z);
            const float *pt = o->sight_pt; /* field x, y, height over the ground there */
            d[0] = pt[0] - place[0];
            d[1] = pt[2] + fall_ground(NULL, pt[0], pt[1]) - fall_ground(NULL, o->x, o->y) - place[1];
            d[2] = pt[1] - place[2];
            float t = atan2f(la_dot(z, q[0]), la_dot(z, q[2])) - atan2f(la_dot(d, p[0]), la_dot(d, p[2]));
            r[0] = d[0] * cosf(t) + d[2] * sinf(t); /* about the field's up axis */
            r[1] = d[1];
            r[2] = d[2] * cosf(t) - d[0] * sinf(t);
            const float(*lim)[3] = sc->lim[bone];
            float want = -atan2f(la_dot(r, p[1]), la_dot(r, p[2])), got = o->mount_turn[slot][0];
            want = fminf(fmaxf(want, lim[0][0]), lim[1][0]);
            /* the turn about the tank's own up axis, as the port had it: 3 degrees and more
             * beside it for a gun turned well away from its bone's front */
            float level = -atan2f(la_dot(d, p[1]), hypotf(la_dot(d, p[0]), la_dot(d, p[2])));
            level = fminf(fmaxf(level, lim[0][0]), lim[1][0]);
            told += fabsf(level - want) * 57.29578f > 2.5f;
            /* the muzzle's point isn't the bone's, hence up to 0.6 */
            bool ok = fabsf(got - want) * 57.29578f < 1.0f;
            fails += !ok;
            if (verbose || !ok)
                printf("%s body %2d slot %d, target %5.1f degrees off its front: pitch %6.2f, want %6.2f\n",
                       ok ? "  " : "FAIL", body, slot, fabsf(t) * 57.29578f, got * 57.29578f, want * 57.29578f);
            seen++;
        }
    printf("lean aim: %d mounts, %d of them tell, %d failures\n", seen, told, fails);
    return fails || told < 3 ? -1 : 1;
}

/* ---- The land round the field (--land-round) ----
 * FUN_0885ff0c / FUN_08860018 over every map: the field's land from its second cell to
 * its last but one, on its outermost ring and beyond the heights of the map's
 * _distant.dlg, past those 0 and level. PPSSPP (Windows, 2026-12-30): a tank aims where
 * its line of sight meets that ground, 1400 out on map 20. The file is read again here. */
static float lr_float(const uint8_t *p)
{
    float f;
    memcpy(&f, p, sizeof f);
    return f;
}

static float lr_high(void *user, float x, float y)
{
    (void)user, (void)x, (void)y;
    return 10.0f;
}

static float lr_low(void *user, float x, float y)
{
    (void)user, (void)x, (void)y;
    return 0.0f;
}

static int land_round_test(int verbose)
{
    int fails = 0, maps = 0;
    /* a bullet meets the field's own triangles (FUN_08862ce4), not that ground */
    static Battle b;
    body_sound_battle(&b, 1);
    b.ground = lr_high;
    b.land = lr_low;
    Shot drop = {.live = true, .x = 600.0f, .y = 700.0f, .z = 14.0f, .vz = -30.0f, .bullet = 55, .mine = -1, .from = -1,
                 .target = -1, .target_part = -1, .split_at = 3.4e38f, .falloff_after = 3.4e38f, .max_speed = 3.4e38f,
                 .owner = 2};
    b.shots[0] = drop;
    float low = 14.0f;
    for (int f = 0; f < 60 && b.shots[0].live; f++) {
        low = fminf(low, b.shots[0].z);
        battle_sim_step(&b, 1.0f / 30.0f);
    }
    bool met = !b.shots[0].live && low < 2.0f;
    fails += !met;
    if (verbose || !met)
        printf("%s bullet over land at 0 with ground at 10: last seen at %.1f\n", met ? "  " : "FAIL", low);
    for (int map = 0; map < 25; map++) {
        char param[64];
        snprintf(param, sizeof param, "land/param/map%02d_a.mpp", map);
        static uint8_t p[TERRAIN_PARAMS];
        uint32_t name = gamedata_word(0x00476EE8u + 4u * (uint32_t)map, 0);
        const char *path = name ? gamedata_string(name >= 0x08804000u ? name - 0x08804000u : name) : NULL;
        int32_t size = path ? fileio_file_size(path) : 0;
        Terrain *t = terrain_load(map);
        uint8_t *d = size > 0 ? malloc((size_t)size) : NULL;
        if (!t || !d || fileio_read_file(path, d, (uint32_t)size) != size ||
            fileio_read_file(param, p, sizeof p) < (int32_t)sizeof p) {
            printf("FAIL map %02d: no land, or no file for the land round it\n", map);
            fails++;
            free(d);
            terrain_free(t);
            continue;
        }
        maps++;
        int32_t nx, nz;
        memcpy(&nx, d + 0x40, 4);
        memcpy(&nz, d + 0x44, 4);
        float x0 = lr_float(d + 0x50), z0 = lr_float(d + 0x58), w = lr_float(d + 0x5C), h = lr_float(d + 0x64), e[4];
        float base = p[0x5E] ? lr_float(p + 0x48) + lr_float(p + 0x54) * p[0x5E] / 255.0f - (p[0x5F] ? 0.0f : 0.6f) : 0.0f;
        terrain_extent(t, e);
        float off = 0.0f, inner = 0.0f, bend = 0.0f, border = 0.0f;
        int out = 0;
        /* a third of the way into every cell, on both of its triangles */
        for (int v = 0; v < nz - 1; v++)
            for (int u = 0; u < nx - 1; u++)
                for (int far = 0; far < 2; far++) {
                    const uint8_t *q = d + 0x68 + 4 * (v * nx + u);
                    float a = far ? 0.7f : 0.2f, b = far ? 0.6f : 0.3f;
                    float x = x0 + ((float)u + a) * 30.0f, z = z0 + ((float)v + b) * 30.0f;
                    float h00 = lr_float(q), h10 = lr_float(q + 4), h01 = lr_float(q + 4 * nx), h11 = lr_float(q + 4 * nx + 4);
                    float want = base + (far ? h11 * (a + b - 1.0f) + h01 * (1.0f - a) + h10 * (1.0f - b)
                                             : h00 * (1.0f - a - b) + h10 * a + h01 * b);
                    float got = terrain_ground(t, x, z), n[3];
                    bool in = x > e[0] + 30.0f && x < e[0] + e[2] - 30.0f && z > e[1] + 30.0f && z < e[1] + e[3] - 30.0f;
                    if (in) {
                        inner = fmaxf(inner, fabsf(got - terrain_height(t, x, z)));
                        continue;
                    }
                    out++;
                    off = fmaxf(off, fabsf(got - want));
                    if (x > e[0] && x < e[0] + e[2] && z > e[1] && z < e[1] + e[3])
                        border = fmaxf(border, fabsf(terrain_height(t, x, z) - want));
                    terrain_ground_normal(t, x, z, n);
                    float sx = (terrain_ground(t, x + 1.0f, z) - got) * n[1] + n[0];
                    float sz = (terrain_ground(t, x, z + 1.0f) - got) * n[1] + n[2];
                    bend = fmaxf(bend, fmaxf(fabsf(sx), fabsf(sz)) + fabsf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] - 1.0f));
                }
        float n[3];
        terrain_ground_normal(t, x0 - 5.0f, z0 + 50.0f, n);
        bool past = terrain_ground(t, x0 - 5.0f, 0.0f) == 0.0f && terrain_ground(t, x0 + w, 0.0f) == 0.0f &&
                    terrain_ground(t, 0.0f, z0) == 0.0f && terrain_ground(t, 0.0f, z0 + h + 5.0f) == 0.0f && n[1] == 1.0f;
        bool ok = out > 0 && off < 0.01f && inner == 0.0f && bend < 0.01f && past;
        fails += !ok;
        if (verbose || !ok)
            printf("%s map %02d: %3d x %3d points, base %6.2f; heights off by %.4f, slopes by %.4f, in the field by %.4f; "
                   "on the outermost ring the field's own land is up to %.2f away; past it %s\n",
                   ok ? "  " : "FAIL", map, nx, nz, base, off, bend, inner, border, past ? "0" : "not 0");
        free(d);
        terrain_free(t);
    }
    printf("land round the field: %d maps, %d failures\n", maps, fails);
    return fails || maps == 0 ? -1 : 1;
}

/* ---- Tanks tilt with the ground (--tank-tilt), flyers can't stand on it (--flyer-ground) ---- */
static float tilt_ridge(void *user, float x, float y) /* level left of x = 400, then rising */
{
    (void)user;
    (void)y;
    return x > 400.0f ? (x - 400.0f) * 0.2f : 0.0f;
}

static bool axes_square(const float ax[3][3])
{
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            float d = ax[i][0] * ax[j][0] + ax[i][1] * ax[j][1] + ax[i][2] * ax[j][2];
            if (fabsf(d - (i == j ? 1.0f : 0.0f)) > 1e-4f)
                return false;
        }
    return true;
}

/* A tank (move type 3) on the ground is turned the shortest way until its up axis is square
 * to the plane through three of its four foot points, the lowest left out (FUN_08840130);
 * no other body is, nor body 0x24. Its boxes and muzzles go with it. In the air it is upright. */
static int tank_tilt_test(int verbose)
{
    static Battle b;
    int fails = 0, tanks = 0;
    for (int body = 0; body < 0x25; body++) {
        g_fall[0] = 0.1f;
        g_fall[1] = -0.15f;
        sw_setup(&b, body, 1, 1, 0);
        Oke *o = &b.oke[0];
        if (!o->motion.s)
            continue;
        b.oke[1].x = o->x + 300.0f;
        b.ground = fall_ground;
        b.ground_normal = fall_normal;
        o->heading = 40.0f;
        for (int f = 0; f < 4; f++)
            battle_sim_step(&b, SW_DT / 2.0f);
        float n[3], ax[3][3];
        fall_normal(NULL, o->x, o->y, n);
        oke_axes(o, ax);
        bool tank = o->motion.move_type == 3 && body != 0x24;
        tanks += tank;
        float want[3] = {tank ? n[0] : 0.0f, tank ? n[1] : 1.0f, tank ? n[2] : 0.0f}, off = 0.0f;
        for (int k = 0; k < 3; k++)
            off = fmaxf(off, fabsf(ax[1][k] - want[k]));
        /* the shortest turn: the front it had less the part along (upright + leaning up axis) */
        float h = 40.0f * 0.017453292f, f0[3] = {sinf(h), 0.0f, -cosf(h)};
        float t = (f0[0] * want[0] + f0[2] * want[2]) / (1.0f + want[1]), fo = 0.0f;
        for (int k = 0; k < 3; k++)
            fo = fmaxf(fo, fabsf(ax[2][k] - (f0[k] - t * (want[k] + (k == 1 ? 1.0f : 0.0f)))));
        bool ok = off < 2e-3f && axes_square(ax) && (!tank || fo < 3e-3f);
        fails += !ok;
        if (!ok || (verbose && tank))
            printf("%s body %2d (type %d): up %.4f %.4f %.4f, off by %.5f, front off by %.5f\n", ok ? "  " : "FAIL", body,
                   o->motion.move_type, ax[1][0], ax[1][1], ax[1][2], off, fo);
        if (!tank)
            continue;
        /* the boxes lean too: their outline differs from the upright body's */
        float lo[3], hi[3], lo2[3], hi2[3];
        oke_bounds(o, lo, hi);
        Oke level = *o;
        level.motion.tilt[0] = level.motion.tilt[1] = 0.0f;
        oke_bounds(&level, lo2, hi2);
        ok = fabsf(lo[1] - lo2[1]) + fabsf(hi[0] - hi2[0]) > 0.05f;
        /* and in the air it stands upright at once */
        o->motion.airborne = true;
        o->motion.h = 20.0f;
        for (int f = 0; f < 2; f++)
            battle_sim_step(&b, SW_DT / 2.0f);
        ok = ok && fabsf(o->motion.tilt[0]) + fabsf(o->motion.tilt[1]) < 1e-5f;
        fails += !ok;
        if (!ok)
            printf("FAIL body %d: its boxes don't lean, or it leans in the air\n", body);
    }
    /* a kink: the plane is the three higher points' own, not the ground's under the middle */
    sw_setup(&b, 20, 1, 1, 0);
    Oke *o = &b.oke[0];
    b.oke[1].x = o->x + 300.0f;
    o->x = 400.0f;
    b.ground = tilt_ridge;
    o->heading = 0.0f;
    for (int f = 0; f < 2; f++)
        battle_sim_step(&b, SW_DT / 2.0f);
    /* feet at x -3 and +3: one side at 0, the other at 0.6, so a slope of 0.1 */
    bool ok = fabsf(o->motion.tilt[0] + 0.1f / sqrtf(1.01f)) < 2e-3f && fabsf(o->motion.tilt[1]) < 2e-3f;
    fails += !ok;
    if (verbose || !ok)
        printf("%s on a kink: tilt %.4f %.4f\n", ok ? "  " : "FAIL", o->motion.tilt[0], o->motion.tilt[1]);
    /* the turn onto the ground's direction starts from the axis before the spin: a spin about
     * a level axis (30 degrees/s, 1 degree a frame) leaves the body that much beside it */
    b.ground = fall_ground;
    for (int f = 0; f < 4; f++)
        battle_sim_step(&b, SW_DT / 2.0f);
    float rest[2] = {o->motion.tilt[0], o->motion.tilt[1]};
    o->motion.omega_l[0] = 30.0f;
    for (int f = 0; f < 2; f++)
        battle_sim_step(&b, SW_DT / 2.0f);
    float beside = hypotf(o->motion.tilt[0] - rest[0], o->motion.tilt[1] - rest[1]);
    ok = beside > 0.005f && beside < 0.02f;
    fails += !ok;
    if (verbose || !ok)
        printf("%s a level spin leaves it %.4f beside the ground's direction\n", ok ? "  " : "FAIL", beside);
    o->motion.omega_l[0] = 0.0f;
    /* level ground: a turning tank stays upright and turns as before */
    g_fall[0] = g_fall[1] = 0.0f;
    b.ground = fall_ground;
    for (int f = 0; f < 4; f++)
        battle_sim_step(&b, SW_DT / 2.0f);
    float before = o->heading;
    o->motion.omega = 30.0f;
    for (int f = 0; f < 2; f++)
        battle_sim_step(&b, SW_DT / 2.0f);
    ok = o->motion.tilt[0] == 0.0f && o->motion.tilt[1] == 0.0f && o->heading > before + 0.1f;
    fails += !ok;
    if (verbose || !ok)
        printf("%s level ground: turned from %.3f to %.3f\n", ok ? "  " : "FAIL", before, o->heading);
    printf("tank tilt: %d tanks, %d failures\n", tanks, fails);
    return fails || tanks == 0 ? -1 : 1;
}

/* ---- Heights are the world's (--world-heights) ----
 * An effect's height is kept over the ground under it, an OKE's points over the ground
 * under the OKE, and a swing meets boxes that stand on other ground. */
static float terrace_ground(void *user, float x, float y)
{
    (void)user, (void)y;
    return x > g_fall[0] ? g_fall[1] : 0.0f;
}

static int world_heights_test(int verbose)
{
    static Battle b;
    int fails = 0;
    /* the arena wall on a slope: its effect plays at bone 0's height, and the bump is heard
     * one frame after the touch (PPSSPP, 2026-12-30) */
    sw_setup(&b, 14, 1, 1, 10);
    g_fall[0] = 0.4f;
    g_fall[1] = 0.0f;
    b.ground = fall_ground;
    b.ground_normal = fall_normal;
    b.barricade = 1;
    b.map_size = 360.0f;
    b.sound = body_sound_count;
    Oke *o = &b.oke[0];
    int bump = (int)gamedata_word(0x0047FF28u + 0x20u * 14u + 8u, 0xFFFFFFFFu);
    float wall = FIELD * 0.5f + 180.0f, off = 1e9f, apart = 0.0f;
    o->x = wall - 1.0f;
    b.oke[1].x = wall - 200.0f;
    o->motion.vx = 30.0f;
    memset(g_body_se, 0, sizeof g_body_se);
    int touch = -1, heard = -1;
    for (int f = 0; f < 30 && heard < 0; f++) {
        int next = b.fx_next;
        battle_sim_step(&b, SW_DT);
        if (bump >= 0 && bump < 256 && g_body_se[bump])
            heard = f;
        for (; next < b.fx_next && touch < 0; next++) {
            const BattleFx *x = &b.fx[next % MAX_FX];
            if (x->effect != 0x2e)
                continue;
            touch = f;
            float p[3];
            oke_skel_bone(o->motion.s, &o->motion.cur, 0, p);
            off = x->h + fall_ground(NULL, x->x, x->y) - (p[1] + o->motion.h + fall_ground(NULL, o->x, o->y));
            apart = fabsf(x->x - o->x);
        }
    }
    bool ok = touch >= 0 && fabsf(off) < 0.01f && apart > 0.2f && heard == touch + 1;
    fails += !ok;
    if (verbose || !ok)
        printf("%s wall on a slope: effect %.2f off bone 0's height, %.1f away from it; touched in frame %d, heard in %d\n",
               ok ? "  " : "FAIL", off, apart, touch, heard);
    /* a swing against a drone on the same height, then on a terrace 40 lower */
    for (int low = 0; low < 2; low++) {
        g_attack_kind = 0;
        bool loaded = lesson_battle(&b, 10.0f);
        g_attack_kind = -1;
        if (!loaded)
            return -1;
        Oke *a = &b.oke[0], *d = &b.oke[1];
        /* the lesson fights across the field: put the edge of the terrace between the two */
        a->x = 360.0f, a->y = 360.0f, a->heading = 90.0f;
        d->x = 370.0f, d->y = 360.0f;
        g_fall[0] = 365.0f;
        g_fall[1] = low ? -40.0f : 0.0f;
        b.ground = terrace_ground;
        b.pad_buttons = 0x2000;
        for (float t = 0; t < 2.5f; t += DT) {
            if (t > 0.1f)
                b.pad_buttons = 0;
            battle_sim_step(&b, DT);
        }
        ok = low ? a->melee_hits == 0 : a->melee_hits > 0;
        fails += !ok;
        if (verbose || !ok)
            printf("%s a swing at a drone %s: %d hits\n", ok ? "  " : "FAIL", low ? "40 lower" : "level", a->melee_hits);
    }
    g_fall[0] = g_fall[1] = 0.0f;
    printf("world heights: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* On a stage of heavy gravity (bullet gravity over 1) a flyer falls. The bottom of its
 * outline box stops it, and each frame on the ground takes 80 hit points (FUN_0884df08).
 * PPSSPP (Windows, 2026-12-30, body 27): 640 hit points last eight frames. */
static int flyer_ground_test(int verbose)
{
    static Battle b;
    int fails = 0, seen = 0;
    for (int heavy = 0; heavy < 2; heavy++) {
        g_fall[0] = g_fall[1] = 0.0f;
        sw_setup(&b, 27, 1, 1, 0);
        Oke *o = &b.oke[0];
        if (!o->motion.s || o->motion.move_type != 4)
            return 77;
        b.oke[1].x = o->x + 300.0f;
        b.ground = fall_ground;
        o->motion.flying = !heavy;
        int hp = o->hp, touched = 0, wrong = 0;
        for (int f = 0; f < 120 && o->hp > 0; f++) {
            for (int k = 0; k < 2; k++)
                battle_sim_step(&b, SW_DT / 2.0f);
            int lost = hp - o->hp;
            hp = o->hp;
            touched += lost > 0;
            wrong += lost != 0 && lost != 80 && o->hp > 0;
            wrong += touched > 0 && lost == 0;
        }
        float lo[3], hi[3];
        oke_bounds(o, lo, hi);
        bool ok = heavy ? touched == (o->hp_max + 79) / 80 && wrong == 0 && fabsf(lo[1]) < 0.3f : touched == 0;
        fails += !ok;
        seen += touched;
        if (verbose || !ok)
            printf("%s %s gravity: %d frames on the ground, %d of %d hit points left, box bottom %.2f\n", ok ? "  " : "FAIL",
                   heavy ? "heavy" : "usual", touched, o->hp, o->hp_max, lo[1]);
    }
    return fails || !seen ? -1 : 1;
}

/* Every body has all the PARTS2 bones and BBOX2 boxes of its file (okeedit/, --body-bones).
 * Until 2026-12-27 the port stopped at 24 bones and body 33 lost the end of its tail. */
static int body_bones_test(int verbose)
{
    int fails = 0, most = 0;
    for (int body = 0; body <= OKE_ID_MAX; body++) {
        const OkeScripts *s = oke_scripts_get(body);
        if (!s)
            continue;
        const char *path = gamedata_string(gamedata_word(0x0041666Cu + (uint32_t)body * 16, 0)); /* COkeFile */
        const PackEntry *e = path ? pack_find(&g_pack, path) : NULL;
        static char text[1 << 20];
        long n = e ? pack_read(&g_pack, e, text, sizeof text - 1) : 0;
        if (n <= 0) {
            printf("FAIL body %d: its file can't be read\n", body);
            fails++;
            continue;
        }
        text[n] = 0;
        int bones = 0, boxes = 0, lost = 0;
        for (char *l = strtok(text, "\r\n"); l; l = strtok(NULL, "\r\n")) {
            bones += !strcmp(l, "PARTS2");
            boxes += !strcmp(l, "BBOX2");
        }
        for (int i = 0; i < s->n_boxes; i++)
            lost += s->box[i].bone >= s->n_bones;
        bool ok = bones == s->n_bones && boxes == s->n_boxes && lost == 0;
        fails += !ok;
        most = bones > most ? bones : most;
        if (verbose || !ok)
            printf("%s body %2d: %d bones (file %d), %d boxes (file %d), %d on a missing bone\n", ok ? "  " : "FAIL", body,
                   s->n_bones, bones, s->n_boxes, boxes, lost);
    }
    printf("body bones: at most %d, %d failures\n", most, fails);
    return fails || most < 29 ? -1 : 1;
}

/* ---- Thrusters and the dust of moving bodies (--move-effects) ----
 * Read from the export; compared with PPSSPP (docs/battle.md, "Thrusters and dust"). */
static uint32_t no_random(void *user)
{
    (void)user;
    return 0;
}

static int move_effects_test(int verbose)
{
    static Battle b;
    Oke *o = &b.oke[0];
    int fails = 0, with = 0;
#define CASE(ok, ...)                                                                              \
    do {                                                                                           \
        bool ok_ = (ok);                                                                           \
        fails += !ok_;                                                                             \
        if (verbose || !ok_) {                                                                     \
            printf("%s ", ok_ ? "  " : "FAIL");                                                    \
            printf(__VA_ARGS__);                                                                   \
        }                                                                                          \
    } while (0)
    for (int body = 0; body < THRUSTER_BODIES; body++) {
        if (!body_sound_battle(&b, body)) {
            printf("FAIL: the cards aren't in the pack\n");
            return -1;
        }
        if (!o->motion.s)
            continue;
        int bone[OKE_THRUSTERS], mask[OKE_THRUSTERS], n = 0;
        for (int i = 0; i < OKE_THRUSTERS; i++) {
            uint32_t row = THRUSTER_TABLE + 0x100u * (uint32_t)body + 0x40u * (uint32_t)i;
            bone[i] = (int)gamedata_word(row, 0xFFFFFFFFu);
            mask[i] = (int)gamedata_word(row + 8u, 0);
            n += bone[i] >= 0;
        }
        with += n > 0;
        int type = o->motion.move_type, next = b.fx_next, clouds = 0, wrong = 0, seen = 0;
        float way = 0.0f, top = 0.0f, cloud_at[3] = {0}, least = 1e9f, most = 0.0f;
        o->base.ops->move(&o->base, 2, 0);
        for (int f = 0; f < 60; f++) {
            float was[OKE_THRUSTERS], x = o->x, y = o->y, h = o->motion.h;
            memcpy(was, o->thrust, sizeof was);
            battle_sim_step(&b, 1.0f / 30.0f);
            if (o->hum_push)
                way += sqrtf((o->x - x) * (o->x - x) + (o->y - y) * (o->y - y) + (o->motion.h - h) * (o->motion.h - h));
            for (int i = 0; i < OKE_THRUSTERS; i++) {
                float d = (o->motion.step_pushes & mask[i]) ? 4.0f / 30.0f : -4.0f / 30.0f;
                float want = bone[i] < 0 ? 0.0f : fminf(fmaxf(was[i] + d, 0.0f), 1.0f);
                wrong += fabsf(o->thrust[i] - want) > 1e-5f;
                top = fmaxf(top, o->thrust[i]);
            }
            for (; next < b.fx_next; next++) {
                const BattleFx *fx = &b.fx[next % MAX_FX];
                if (fx->effect != WAY_DUST_FX)
                    continue;
                if (seen++) {
                    float d = hypotf(fx->x - cloud_at[0], fx->y - cloud_at[2]);
                    least = fminf(least, d), most = fmaxf(most, d);
                }
                cloud_at[0] = fx->x, cloud_at[2] = fx->y;
                clouds++;
                if (type == 3)
                    wrong += !(fx->wide > 0.0f) || fabsf(fx->tall - 0.5f * fx->wide) > 1e-5f;
                else /* full size, and only from a hovering body that dips under 1 unit */
                    wrong += type != 2 || fx->wide != 0.0f || fx->h >= 1.0f;
            }
        }
        /* a cloud every 5 units (the first and last stretch are shorter) */
        bool dust = type == 3 ? clouds > 0 && abs(clouds - (int)(way / 5.0f)) <= 1 : type == 2 || clouds == 0;
        CASE(wrong == 0 && dust && (n > 0) == (top > 0.99f) && (n > 0 || top == 0.0f),
             "body %2d (type %d): %d thrusters, brightest %.2f, %d clouds in %.1f units, %d wrong\n", body, type, n, top, clouds,
             way, wrong);
        if (type == 3 && seen > 2 && verbose)
            printf("      clouds %.2f to %.2f apart\n", least, most);
        if (n > 0) { /* a knock-down puts them out */
            float feet[3] = {o->x, ground_at_test(&b, o->x, o->y) + o->motion.h, o->y}, q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
            float back[3] = {0.0f, 0.0f, 1.0f}, lit = 0.0f;
            for (int i = 0; i < OKE_THRUSTERS; i++)
                lit += o->thrust[i];
            ragdoll_start(&o->rag, o->motion.altitude, false, 3000, back, feet, q, &o->motion.cur, no_random, NULL);
            o->rag_on = true;
            o->down_left = 1.0f;
            battle_sim_step(&b, 1.0f / 30.0f);
            float left = 0.0f;
            for (int i = 0; i < OKE_THRUSTERS; i++)
                left += o->thrust[i];
            CASE(lit > 0.0f && left == 0.0f, "body %2d knocked down: %.2f before, %.2f after\n", body, lit, left);
        }
        /* A quick move: one dust on a hovering body, which stays with it; none on others.
         * The next one has it only after a weapon script (0x2a on) has begun: nothing else
         * clears the mark (+0xb194: FUN_088494a4). */
        body_sound_battle(&b, body);
        if (o->motion.s->count[0x1e] <= 0 && o->motion.s->count[0x1c] <= 0)
            continue;
        for (int again = 0; again < 3; again++) {
            for (int f = 0; f < 90 && (o->motion.script > 0 || f < 1); f++)
                battle_sim_step(&b, 1.0f / 30.0f);
            if (again == 2) {
                int fire = 0x2a;
                while (fire < 0x2e && o->motion.s->count[fire] <= 0)
                    fire++;
                if (o->motion.s->count[fire] <= 0)
                    break;
                oke_motion_start_weapon(&o->motion, fire);
            }
            next = b.fx_next;
            int r = o->base.ops->quick_move(&o->base, 2), dash = 0, off = 0;
            for (int f = 0; f < 12; f++) {
                battle_sim_step(&b, 1.0f / 30.0f);
                for (; next < b.fx_next; next++)
                    dash += b.fx[next % MAX_FX].effect == DASH_DUST_FX;
                if (dash > 0) { /* the newest one */
                    int k = b.fx_next - 1;
                    while (b.fx[k % MAX_FX].effect != DASH_DUST_FX)
                        k--;
                    off += hypotf(b.fx[k % MAX_FX].x - o->x, b.fx[k % MAX_FX].y - o->y) > 0.01f;
                }
            }
            CASE(r != 0 || (dash == (type == 2 && again != 1) && off == 0), "body %2d quick move %d: answer %d, %d dust, %d frames off its place\n",
                 body, again + 1, r, dash, off);
        }
    }
    CASE(with == 6, "%d bodies with thrusters\n", with);
#undef CASE
    printf("move effects: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* ---- What a hit does and shows (--weapon-hits) ----
 * Found on 2026-12-27 by comparing 20 weapons with PPSSPP (docs/battle.md, "Weapons
 * compared with PPSSPP"): the push of a hit, a splitting bullet's own damage, mines
 * that lay on top of each other, and the effects of stunned, broken and hot bodies. */
static int fx_seen(const Battle *b, int *next, int effect)
{
    int n = 0;
    if (*next < b->fx_next - MAX_FX)
        *next = b->fx_next - MAX_FX;
    for (; *next < b->fx_next; ++*next)
        n += b->fx[*next % MAX_FX].effect == effect;
    return n;
}

static int weapon_hits_test(int verbose)
{
    static Battle b;
    Oke *o = &b.oke[0];
    int fails = 0;
#define CASE(ok, ...)                                                                              \
    do {                                                                                           \
        bool ok_ = (ok);                                                                           \
        fails += !ok_;                                                                             \
        if (verbose || !ok_) {                                                                     \
            printf("%s ", ok_ ? "  " : "FAIL");                                                    \
            printf(__VA_ARGS__);                                                                   \
        }                                                                                          \
    } while (0)

    /* The push: a hit's acceleration acts for one physics step, and the ground's brake
     * in that step takes the speed from before it. */
    if (!body_sound_battle(&b, 1)) {
        printf("FAIL: the cards aren't in the pack\n");
        return -1;
    }
    float x0 = o->x, y0 = o->y;
    o->motion.knock[0] = 900.0f; /* 900 / 30 = 30 units a second */
    battle_sim_step(&b, DT);
    battle_sim_step(&b, DT);
    float first = hypotf(o->x - x0, o->y - y0);
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, DT);
    float all = hypotf(o->x - x0, o->y - y0);
    CASE(first > 0.95f && first < 1.01f && all > 1.3f && all < 1.5f,
         "push of 30 a second: %.3f in the first frame (want 0.99), %.3f in all\n", first, all);

    /* A walker that walks at the arena's wall is turned back by it, over and over, though
     * its planted feet and not its speed carry it (PPSSPP, body 14: 36 bumps in 30 s,
     * footsteps never past 277). Before, it walked on through the wall. */
    body_sound_battle(&b, 14);
    b.map_size = 180.0f;
    b.barricade = 1;
    drill_start(&b, 1);
    b.oke[1].x = 360.0f;
    b.oke[1].y = 320.0f;
    o->x = 300.0f;
    o->y = 400.0f;
    o->heading = 0.0f;
    int bump = (int)gamedata_word(0x0047FF28u + 0x20u * 14u + 8u, 0xFFFFFFFFu);
    memset(g_body_se, 0, sizeof g_body_se);
    float low = o->x, was = o->x, move_off = 0.0f, push_off = 0.0f;
    int both = 0, pushed = 0, bumps = 0;
    for (int f = 0; f < 60 * 20; f++) {
        if (f == 600)
            bumps = bump >= 0 && bump < 256 ? g_body_se[bump] : 0;
        if (f >= 600 && f % 30 == 0)
            o->motion.knock[0] -= 900.0f; /* then shoved out as well, 30 a second */
        if (!oke_motion_busy(&o->motion))
            o->base.ops->move(&o->base, 0, 150);
        battle_sim_step(&b, DT);
        if (f < 600)
            low = fminf(low, o->x);
        if (!(f & 1))
            continue;
        /* a 30 Hz frame is over: its move is the whole change of place, and the wall
         * pushes against that, or against the step alone if that goes further out (PPSSPP, weapon 17 against a walker, 10.933 s: 1.34 out, of
         * which the glide is 0.36 and the step 0.97, and a push that fits 1.34) */
        float move[3], went = o->x - was;
        was = o->x;
        oke_frame_move(o, move);
        move_off = fmaxf(move_off, fabsf(move[0] - went));
        if (o->push_x > 0.0f) {
            pushed++;
            both += o->motion.walk[0] < -0.05f && went < o->motion.walk[0] - 0.05f;
            push_off = fmaxf(push_off, fabsf(o->push_x - battle_wall_push(fminf(went, o->motion.walk[0]))));
        }
    }
    CASE(low > 265.0f && low < 280.0f && bumps >= 10, "walking at the wall for 10 s: x down to %.1f (the wall is at 270), %d bumps\n",
         low, bumps);
    CASE(move_off < 0.01f && push_off < 1.0f && pushed >= 10 && both > 0,
         "the wall pushes against the whole move: %d frames, %d with glide and step both outward, off by at most %.2f (move %.4f)\n", pushed,
         both, push_off, move_off);

    /* A fired bullet carries its own row's numbers, whatever it would split into. */
    int splitters = 0, wrong = 0;
    for (int w = 24; w <= 48; w++) {
        sw_setup(&b, 28, 1, w, 4);
        b.oke[1].x = o->x;
        b.oke[1].y = o->y - 60.0f;
        o->target = 1;
        o->locked = true;
        const Shot *s = NULL;
        for (int f = 0; f < 60 * 6 && !s; f++) {
            if (f % 20 == 0)
                o->base.ops->select_fire(&o->base, sw_range(), 2, 1, 0, 0);
            battle_sim_step(&b, DT);
            for (int k = 0; k < MAX_SHOTS && !s; k++)
                if (b.shots[k].live && b.shots[k].from == 0 && b.shots[k].mine < 0 && b.shots[k].bullet >= 0)
                    s = &b.shots[k];
        }
        if (!s)
            continue;
        uint32_t row = 0x003C71A4u + (uint32_t)s->bullet * 0x14u;
        bool child = gamedata_word(0x00465414u + (uint32_t)s->bullet * 0x1cu, 0) != 0;
        splitters += child;
        if (s->attack != (int)gamedata_word(row, 0) || s->heat != (int)gamedata_word(row + 4, 0)) {
            wrong++;
            printf("FAIL weapon %d: bullet %d hits for %d / heat %d, its row differs\n", w, s->bullet, s->attack,
                   s->heat);
        }
    }
    CASE(wrong == 0 && splitters >= 3, "own damage: %d weapons with splitting bullets, %d wrong\n", splitters, wrong);

    /* Two mines of a kind laid on the same spot push each other apart. */
    body_sound_battle(&b, 1);
    static const float box[6] = {-0.75f, -0.5f, -0.75f, 0.75f, 0.5f, 0.75f};
    battle_mine_bounds(&b, 0, box);
    for (int i = 0; i < 2; i++) {
        Shot *m = &b.shots[i];
        m->live = true;
        m->x = o->x - 200.0f + 0.1f * (float)i;
        m->y = o->y;
        m->mstate = 1;
        unturned(m);
        m->rounds = 1;
        m->bullet = m->target = m->target_part = -1;
        m->mine_id = (uint32_t)i;
    }
    b.mine_next = 2;
    for (int f = 0; f < 120; f++)
        battle_sim_step(&b, DT);
    float gap = hypotf(b.shots[0].x - b.shots[1].x, b.shots[0].y - b.shots[1].y);
    CASE(b.shots[0].live && b.shots[1].live && gap > 1.45f && gap < 1.8f,
         "two mines 1.5 wide, laid 0.1 apart: %.2f apart after 2 s\n", gap);

    /* An undamaged body shows nothing. */
    body_sound_battle(&b, 1);
    int bones = o->motion.s ? o->motion.s->n_bones : 0, next = b.fx_next;
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, DT);
    CASE(b.fx_next == next, "undamaged: %d effects in 1 s\n", b.fx_next - next);

    /* Stunned: sparks on every bone at once, again every 4 frames (30 a second). */
    int at[32] = {0}, bursts = 0, uneven = 0;
    o->stun_left = 1.0f;
    for (int g = 0; g < 45; g++) {
        battle_sim_step(&b, DT);
        battle_sim_step(&b, DT);
        int n = fx_seen(&b, &next, SPARK_FX);
        if (n && bursts < 32)
            at[bursts++] = g;
        uneven += n != 0 && n != bones;
    }
    bool four = true;
    for (int i = 1; i < bursts; i++)
        four = four && at[i] - at[i - 1] == 4;
    CASE(bones > 0 && uneven == 0 && four && bursts >= 7 && bursts <= 8,
         "stunned 1 s: %d bursts of %d sparks, %s 4 frames apart\n", bursts, bones, four ? "each" : "NOT");

    /* One broken part: sparks 0.5 to 4.5 s apart, and now and then smoke and a flame. */
    body_sound_battle(&b, 1);
    o->part_hp[2] = 0;
    next = b.fx_next;
    int sparks = 0, smoke = 0, flames = 0;
    float last = 0.0f;
    bool spaced = true;
    for (int g = 0; g < 60 * 30; g++) {
        battle_sim_step(&b, DT);
        battle_sim_step(&b, DT);
        int from = next, n = fx_seen(&b, &next, SPARK_FX);
        smoke += fx_seen(&b, &(int){from}, PART_SMOKE_FX);
        flames += fx_seen(&b, &(int){from}, FLAME_FX);
        sparks += n;
        if (n) {
            float wait = b.time - last;
            spaced = spaced && n == 1 && wait > 0.45f && wait < 4.75f;
            last = b.time;
        }
    }
    /* 600 smoke and 120 flame draws of one bone in `bones` */
    float ps = 600.0f / (float)bones, pf = 120.0f / (float)bones;
    CASE(spaced && sparks >= 15 && sparks <= 40 && smoke > ps * 0.4f && smoke < ps * 1.7f && flames > 0 &&
             flames < pf * 3.0f,
         "one part of %d broken, 60 s: %d sparks, %d smoke (about %.0f), %d flames (about %.0f)\n", bones, sparks, smoke,
         ps, flames, pf);

    /* Too hot: smoke every 0.1 s, rising at 1 a second. */
    body_sound_battle(&b, 1);
    next = b.fx_next;
    int hot = 0;
    bool rise = true;
    for (int g = 0; g < 30; g++) {
        o->heat = o->heat_max * 115 / 100;
        battle_sim_step(&b, DT);
        battle_sim_step(&b, DT);
        int n = fx_seen(&b, &next, FLAME_FX);
        hot += n;
        rise = rise && (!n || fabsf(b.fx[(b.fx_next - 1) % MAX_FX].vel[1] - 1.0f) < 0.01f);
    }
    CASE(hot == 10 && rise, "over the heat limit 1 s: %d smoke (want 10)\n", hot);
    /* A Flying Decoy (bullet 0x30): its nose turns up by 0.785 a second and doesn't
     * follow its fall, so it speeds up as it climbs. PPSSPP, frame 147 to 201 of weapon
     * 59: 38.92 up and 39.74 along. */
    body_sound_battle(&b, 1);
    Shot decoy = {.live = true, .x = 360.0f, .y = 600.0f, .z = 5.0f, .bullet = 0x30, .mine = -1, .from = -1,
                  .target = -1, .target_part = -1, .split_at = 3.4e38f, .falloff_after = 3.4e38f,
                  .max_speed = 3.4e38f, .drag = 10.0f, .min_speed = 17.5f, .fall = 9.8f, .turn = 0.7853982f,
                  .fuse = 3.0f, .vy = -35.0f * cosf(0.058f), .vz = 35.0f * sinf(0.058f), .owner = 2};
    b.shots[0] = decoy;
    for (int f = 0; f < 54; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    CASE(b.shots[0].live && fabsf(b.shots[0].z - 5.0f - 38.92f) < 0.3f && fabsf(600.0f - b.shots[0].y - 39.74f) < 0.3f,
         "decoy after 1.8 s: %.2f up, %.2f along (PPSSPP 38.92, 39.74)\n", b.shots[0].z - 5.0f, 600.0f - b.shots[0].y);
    for (int f = 0; f < 60; f++)
        battle_sim_step(&b, 1.0f / 30.0f);
    CASE(b.shots[0].live && b.shots[0].vz < 80.0f, "decoy after its fuse: %s\n", b.shots[0].live ? "flies on" : "gone");

    /* Mjolnir's bomb (bullet 24) falls towards its target, up to 60 degrees off straight
     * down; PPSSPP, weapon 25: dropped 32 away it lands on the target. */
    float best = 1e9f;
    body_sound_battle(&b, 1);
    Shot bomb = {.live = true, .x = b.oke[1].x + 15.0f, .y = b.oke[1].y, .z = 25.0f, .bullet = 24, .mine = -1,
                 .from = 0, .target = 1, .target_part = -1, .split_at = 3.4e38f, .falloff_after = 3.4e38f,
                 .max_speed = 3.4e38f, .fall = 196.0f};
    b.shots[0] = bomb;
    for (int f = 0; f < 60 && b.shots[0].live; f++) {
        best = fminf(best, hypotf(b.shots[0].x - b.oke[1].x, b.shots[0].y - b.oke[1].y));
        battle_sim_step(&b, 1.0f / 30.0f);
    }
    CASE(!b.shots[0].live && best < 5.0f, "bomb dropped 15 beside its target: ends %.1f from it\n", best);

    /* A bullet that leaves the map meets no ground there and ends unheard, 500 from the
     * middle. */
    for (int in = 0; in < 2; in++) {
        body_sound_battle(&b, 1);
        Shot out = {.live = true, .x = in ? 600.0f : 715.0f, .y = 700.0f, .z = 3.0f, .vx = 100.0f, .vz = -20.0f,
                    .bullet = 55, .mine = -1, .from = -1, .target = -1, .target_part = -1, .split_at = 3.4e38f,
                    .falloff_after = 3.4e38f, .max_speed = 3.4e38f, .owner = 2};
        b.shots[0] = out;
        next = b.fx_next;
        for (int f = 0; f < 120 && b.shots[0].live; f++)
            battle_sim_step(&b, 1.0f / 30.0f);
        CASE(!b.shots[0].live && (b.fx_next != next) == (in == 1), "bullet landing %s the map: %d effects\n",
             in ? "on" : "off", b.fx_next - next);
    }

    /* A target that comes to stand straight behind while a body turns to fire at it:
     * it turns left. */
    sw_setup(&b, 27, 1, 1, 200);
    kt_place(&b, 1, 80.0f, 0.0f);
    o->locked = true;
    o->target = 1;
    o->base.ops->start_reticle(&o->base, 1);
    int res = o->base.ops->select_fire(&o->base, sw_range(), 2, 60, 0, 0);
    for (int f = 0; f < 30; f++)
        battle_sim_step(&b, SW_DT);
    float turned = 0.0f;
    for (int f = 0; f < 30 && fabsf(turned) < 5.0f; f++) {
        if (f == 0)
            o->heading = 0.0f;
        float at[3]; /* its aim point straight behind, to the last bit, for the first turn */
        b.oke[1].y = o->y + 80.0f;
        b.oke[1].heading = 0.0f;
        for (int k = 0; k < 4 && turned == 0.0f && battle_aim_point(&b, 1, -1, at); k++)
            b.oke[1].x += o->x - at[0];
        battle_sim_step(&b, SW_DT);
        turned = remainderf(o->heading, 360.0f);
    }
    CASE(res == 0 && turned < -4.0f, "target straight behind: chip %d, turned %.1f (left is below 0)\n", res, turned);
#undef CASE
    printf("weapon hits: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* ---- A gun's shot leaves along its mount (--gun-mount) ----
 * FUN_08851d30: a gun's bullet (not a launcher's) starts along the mount's matrix by
 * the mount kind (0x08bd4fac), is turned towards the sight's point by at most the
 * body's angle for that mount (0x08cce2d8, filled at start-up by FUN_0885691c: 0 for
 * most, 10 degrees for body 27's slot 3), then tilted at random by the fire setting's
 * spread (0x08cce2c0 by FUN_08855f0c: 0.4 and 2.4 degrees for settings 0 and 1, none
 * for 2); only setting 2 leads. Before 2026-12-20 the port aimed every bullet at the
 * point: PPSSPP (Windows, 2026-12-20) hit with 3 of body 27's 9 gun rounds, the
 * port with all 9. */
static int gun_mount_test(int verbose)
{
    static Battle b;
    int fails = 0;
    /* body 27's gun in slot 2 (index 1): turned by 0, so two points give one line */
    {
        sw_setup(&b, 27, 1, 1, 200);
        Oke *o = &b.oke[0];
        for (int f = 0; f < 10; f++)
            battle_sim_step(&b, SW_DT);
        o->fire_setting = 2;
        float h = o->heading * 0.017453292f, d1[3], d2[3];
        bool ok1 = battle_gun_shot_dir(o, 1, o->x + sinf(h) * 100.0f, o->y - cosf(h) * 100.0f, 0.0f, d1);
        bool ok2 = battle_gun_shot_dir(o, 1, o->x + cosf(h) * 100.0f, o->y + sinf(h) * 100.0f, 0.0f, d2);
        float a = ok1 && ok2 ? angle_deg(d1, d2) : -1.0f;
        bool ok = ok1 && ok2 && a < 0.01f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s body 27 slot 2 gun: shots towards points ahead and to the side part by %.3f degrees (want 0)\n",
                   ok ? "  " : "FAIL", a);
    }
    /* body 27's slot 3 (index 2, kind 3: straight down): turned by at most 10 degrees */
    {
        sw_setup(&b, 27, 2, 1, 200);
        Oke *o = &b.oke[0];
        for (int f = 0; f < 10; f++)
            battle_sim_step(&b, SW_DT);
        o->fire_setting = 2;
        float h = o->heading * 0.017453292f, down[3] = {0.0f, -1.0f, 0.0f}, far[3], near[3];
        bool ok1 = battle_gun_shot_dir(o, 2, o->x + sinf(h) * 300.0f, o->y - cosf(h) * 300.0f, 0.0f, far);
        /* the point under the body's centre: the bay is about 1.7 behind it and 12 up,
         * about 8 degrees off straight down, so the shot goes right at it */
        bool ok2 = battle_gun_shot_dir(o, 2, o->x, o->y, 0.0f, near);
        float a1 = ok1 ? angle_deg(far, down) : -1.0f, a2 = ok2 ? angle_deg(near, down) : -1.0f;
        bool ok = ok1 && ok2 && fabsf(a1 - 10.0f) < 0.01f && a2 > 1.0f && a2 < 9.9f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s body 27 slot 3 (down, up to 10 degrees): a far point ahead %.2f degrees off straight down (want "
                   "10), the point under its centre %.2f (want under 10)\n",
                   ok ? "  " : "FAIL", a1, a2);
    }
    /* the fire settings' spread, and which leads */
    {
        sw_setup(&b, 27, 1, 1, 200);
        Oke *o = &b.oke[0];
        for (int f = 0; f < 10; f++)
            battle_sim_step(&b, SW_DT);
        float h = o->heading * 0.017453292f, tx = o->x + sinf(h) * 100.0f, ty = o->y - cosf(h) * 100.0f;
        float base[3], most[3] = {0.0f, 0.0f, 0.0f};
        o->fire_setting = 2;
        battle_gun_shot_dir(o, 1, tx, ty, 0.0f, base);
        for (int k = 0; k < 2; k++) {
            o->fire_setting = k;
            for (int n = 0; n < 200; n++) {
                float d[3];
                battle_gun_shot_dir(o, 1, tx, ty, 0.0f, d);
                most[k] = fmaxf(most[k], angle_deg(d, base));
            }
        }
        o->locked = true;
        o->target = 1;
        o->base.ops->start_reticle(&o->base, 1);
        bool lead[3];
        for (int k = 0; k < 3; k++) {
            o->base.ops->halt_action(&o->base, 0); /* a setting counts only when the fire script starts */
            o->base.ops->shoot_reticle(&o->base, 0, k, 1, 0);
            lead[k] = o->lead_ok;
        }
        bool ok = most[0] > 0.2f && most[0] <= 0.401f && most[1] > 1.5f && most[1] <= 2.401f && !lead[0] && !lead[1] &&
                  lead[2];
        fails += !ok;
        if (verbose || !ok)
            printf("%s fire settings: spread up to %.2f / %.2f degrees (want 0.4 / 2.4 for settings 0 / 1), lead %d %d %d"
                   " (want only setting 2)\n",
                   ok ? "  " : "FAIL", most[0], most[1], lead[0], lead[1], lead[2]);
    }
    /* FUN_0884114c: Firing Direction shoots on the 2nd frame that the raised mounts are
     * settled on the direction, or, when they can't reach it (straight behind), after
     * 6 x 1/30 s with the gun up: the 7th frame, as six steps of 1/30 add up to a hair
     * less than 6 x 1/30 in single precision, in the game's sum too. PPSSPP (Windows,
     * 2026-12-27, Agrios, five directions it can reach): the chip takes 12 frames; the
     * port always waited the 0.2 s and took 17. Behind: not compared with PPSSPP. */
    for (int k = 0; k < 2; k++) {
        static Battle probe;
        load("preset/lecture/oke_l00_1.bin", &probe.oke[0].rec);
        int32_t body;
        memcpy(&body, probe.oke[0].rec.hardware + 0x240, sizeof body);
        sw_setup(&b, body, 0, 1, 200);
        Oke *o = &b.oke[0];
        o->base.ops->start_reticle(&o->base, 0);
        for (int f = 0; f < 60; f++)
            battle_sim_step(&b, SW_DT);
        int res = o->base.ops->firing_direction(&o->base, k ? 90 : 0, 0, 1, 1, 0), ammo = o->ammo[0];
        int up = 0, want = k ? 7 : 2; /* 30 Hz frames with the gun up, the shot's included */
        float clock = o->sight_clock;
        for (int f = 0; f < 120 && o->ammo[0] == ammo; f++) {
            battle_sim_step(&b, SW_DT);
            up += o->gun_raise >= 1.0f && o->sight_clock <= clock;
            clock = o->sight_clock;
        }
        bool ok = res == 0 && o->ammo[0] == ammo - 1 && up == want && o->settled == !k;
        fails += !ok;
        if (verbose || !ok)
            printf("%s Firing Direction %s: shot on frame %d of the raised gun (want %d), settled %d, chip result %d\n",
                   ok ? "  " : "FAIL", k ? "behind" : "ahead", up, want, o->settled, res);
    }
    return fails ? -1 : 1;
}

/* ---- Walking speed (--walk-speed) ----
 * Body 31 walks on its feet alone (script 1: four 5-frame poses, each planting a foot
 * with 0x20F; load 80 makes them 4 frames). The game moves the body by the planted
 * feet (FUN_0884f434) and counts a foot's time as spent under 1e-5. Measured on
 * Windows (2026-12-19, Ferdiad = body 31): PPSSPP 22.5-22.9 units/s by the HUD
 * distance, no frame under 80 km/h on the HUD; the port 21.5, dipping to 42 km/h once
 * every 8 frames, where the foot just lifted stayed planted one more step (float dust)
 * and the mean of the two feet nearly stopped the body. Forward and back, 2-4 s. */
static int walk_speed_test(int verbose)
{
    static Battle b;
    int fails = 0;
    for (int dir = 2; dir <= 3; dir++) {
        sw_setup(&b, 31, 1, 1, 0);
        Oke *o = &b.oke[0];
        b.oke[1].x = o->x + 300.0f; /* out of the way */
        o->base.ops->move(&o->base, dir, 2000);
        /* the last 2 s; the slowest 1/30 s frame (two display steps), as the HUD's
         * speed would show it */
        float x0 = 0.0f, y0 = 0.0f, fx = 0.0f, fy = 0.0f, low = 1e9f;
        for (int f = 0; f < 4 * 60; f++) {
            if (f == 2 * 60) {
                x0 = o->x;
                y0 = o->y;
            }
            if (f % 2 == 0) {
                fx = o->x;
                fy = o->y;
            }
            battle_sim_step(&b, SW_DT / 2.0f);
            if (f >= 2 * 60 && f % 2 == 1)
                low = fminf(low, hypotf(o->x - fx, o->y - fy) * 30.0f * 3.6f);
        }
        float speed = hypotf(o->x - x0, o->y - y0) / 2.0f;
        bool ok = speed > 22.0f && speed < 23.2f && low > 60.0f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s walk %s: %.2f units/s (want 22.0..23.2), slowest frame %.0f km/h (want over 60)\n", ok ? "  " : "FAIL",
                   dir == 2 ? "forward" : "back", speed, low);
    }
    /* FUN_0884f434 / FUN_0884df08: the planted feet move the body up and down too, and
     * a touching body stands as high as its deepest planted foot is under its place
     * (+0xb104). PPSSPP (Windows, 2026-12-20), steady forward walk: body 1 30.59,
     * body 14 57.89 (its height swinging by 0.32 a step), body 32 44.99 units/s. Before,
     * the port kept walkers at height 0 and counted feet against the lowest foot:
     * 24.89 / 57.85 / 44.19 (main), 30.56 / 51.80 / 43.78 with the foot rule alone. */
    static const struct { int body; float want; } k_walk[] = {{1, 30.59f}, {14, 57.89f}, {32, 44.99f}};
    for (size_t k = 0; k < 3; k++) {
        sw_setup(&b, k_walk[k].body, 1, 1, 0);
        Oke *o = &b.oke[0];
        b.oke[1].x = o->x + 300.0f;
        o->base.ops->move(&o->base, 2, 2000);
        float x0 = 0.0f, y0 = 0.0f, hl = 1e9f, hh = -1e9f;
        for (int f = 0; f < 3 * 60; f++) {
            if (f == 60) {
                x0 = o->x;
                y0 = o->y;
            }
            battle_sim_step(&b, SW_DT / 2.0f);
            if (f >= 60) {
                hl = fminf(hl, o->motion.h);
                hh = fmaxf(hh, o->motion.h);
            }
        }
        float speed = hypotf(o->x - x0, o->y - y0) / 2.0f;
        bool ok = fabsf(speed - k_walk[k].want) < 0.3f && (k_walk[k].body != 14 || fabsf(hh - hl - 0.32f) < 0.05f);
        fails += !ok;
        if (verbose || !ok)
            printf("%s walk body %d: %.2f units/s (PPSSPP %.2f), height %.2f..%.2f\n", ok ? "  " : "FAIL", k_walk[k].body,
                   speed, k_walk[k].want, hl, hh);
    }
    /* CBattleOkeObserver (FUN_0883a768): a Move ends when the 3D path its place took
     * (sway and bob included) reaches the amount - 0.5, so it stops short of the
     * amount in a straight line. PPSSPP (Windows, 2026-12-20), Move 150 forward: Ferdiad
     * 6.40 s, body 1 4.67 s, body 14 2.53 s, body 32 3.37 s, 141-149 units. Before, the
     * port measured the straight line: 6.63 / 4.97 / 2.63 / 3.40 s, all ~150 units. */
    static const struct { int body; float want; } k_move[] = {{31, 6.40f}, {1, 4.67f}, {14, 2.53f}, {32, 3.37f}};
    for (size_t k = 0; k < 4; k++) {
        sw_setup(&b, k_move[k].body, 1, 1, 0);
        Oke *o = &b.oke[0];
        b.oke[1].x = o->x + 300.0f;
        o->base.ops->move(&o->base, 2, 150);
        float x0 = o->x, y0 = o->y;
        int f;
        for (f = 0; f < 20 * 60 && o->act != ACT_NONE; f++)
            battle_sim_step(&b, SW_DT / 2.0f);
        /* the watch ends the walk just before the chips, ahead of that frame's scripts:
         * the last frame counted here doesn't walk any more */
        float t = (float)(f - 2) / 60.0f, d = hypotf(o->x - x0, o->y - y0);
        bool ok = fabsf(t - k_move[k].want) < 0.05f && d > 140.0f && d < 149.5f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s move 150 body %d: %.3f s (PPSSPP %.2f), %.2f units in a line\n", ok ? "  " : "FAIL", k_move[k].body,
                   t, k_move[k].want, d);
    }
    return fails ? -1 : 1;
}

/* ---- Turning to the target while firing (--fire-turn) ----
 * FUN_088503e4: while the weapon the sight holds (slot 0 when none) has rounds to fire
 * (FUN_088418f8) and the body may turn for it (FUN_08841980: no TURRET line, or a
 * turret firing a launcher), the body turns towards the target by a one-frame turning
 * push at body table +0x38 x 0.2 x min(1, |2a| / pi), with or without Auto Rotate. */
/* A fire chip issued where the chips run (g_battle_chip_hook: the chip phase of the
 * next 30 Hz frame, after every OKE's sight), once, for OKE 0. */
static int (*g_chip_fn)(Oke *o);
static int g_chip_res = -1;
static void chip_once(Battle *b, int oke)
{
    if (oke != 0 || !g_chip_fn)
        return;
    g_chip_res = g_chip_fn(&b->oke[0]);
    g_chip_fn = NULL;
    g_battle_chip_hook = NULL;
}
static void chip_next_frame(int (*fn)(Oke *o))
{
    g_chip_fn = fn;
    g_chip_res = -1;
    g_battle_chip_hook = chip_once;
}
static int shoot_launcher_3(Oke *o) { return o->base.ops->shoot_reticle(&o->base, 1, 0, 3, 0); }
static int ready_slot1(Oke *o) { return o->base.ops->start_reticle(&o->base, 0); }
static int move_right45(Oke *o) { return o->base.ops->move_reticle(&o->base, 0, 4500, 0); }
static int shoot_slot2_6(Oke *o) { return o->base.ops->shoot_reticle(&o->base, 2, 0, 6, 0); }

static int fire_turn_test(int verbose)
{
    static Battle b;
    int fails = 0;
    /* Bodies 25, 27 and 28 have no TURRET line; Ferdiad (31) has one (bone 1), as
     * do most bodies. Weapon 1 is a gun, 23 (Lightning Stunner) a launcher. */
    static const struct {
        const char *name;
        int body, weapon, ammo;
        int readied; /* Start Reticle's slot (1-5), 0 none */
        int fire;    /* Select and Fire's slot (1-5) */
        bool turns;
    } k[] = {
        {"no turret (27), gun readied and fired", 27, 1, 200, 2, 2, true},
        {"no turret (27), nothing readied, slot 2 fired (the sight's slot 1 has no rounds)", 27, 1, 200, 0, 2, false},
        {"no turret (27), nothing readied, slot 1 fired (the sight's slot)", 27, 1, 200, 0, 1, true},
        {"turret (31), gun readied and fired", 31, 1, 200, 1, 1, false},
        {"turret (31), launcher readied and fired", 31, 23, 20, 1, 1, true},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        sw_setup(&b, k[i].body, k[i].fire - 1, k[i].weapon, k[i].ammo);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        const PgChipTargetOps *ops = o->base.ops;
        kt_place(&b, 1, 80.0f, 80.0f);
        float ex = e->x, ey = e->y, h0 = o->heading;
        o->locked = true;
        o->target = 1;
        if (k[i].readied)
            ops->start_reticle(&o->base, k[i].readied - 1);
        int res = ops->select_fire(&o->base, sw_range(), k[i].fire, 60, 0, 0);
        float most = 0.0f;
        for (int f = 0; f < 90; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            float t = remainderf(o->heading - h0, 360.0f);
            if (fabsf(t) > fabsf(most))
                most = t;
        }
        float off = remainderf(atan2f(ex - o->x, -(ey - o->y)) / 0.017453292f - o->heading, 360.0f);
        bool ok = res == 0 && (k[i].turns ? most > 30.0f && fabsf(off) < 10.0f : fabsf(most) < 0.5f);
        fails += !ok;
        if (verbose || !ok)
            printf("%s %s: chip %d, turned %.1f degrees at most, target %.1f off the facing at 1.5 s (want %s)\n",
                   ok ? "  " : "FAIL", k[i].name, res, most, off, k[i].turns ? "turned to it" : "no turn");
    }
    /* FUN_088509bc runs in the sight part of the game's frame (FUN_0884fa9c), before
     * the chips, once a 30 Hz frame: Start Reticle's aim weight (+0xb108) starts to
     * rise the frame after the chip's and the mounts step a whole frame at a time.
     * PPSSPP, Ferdiad, Lightning Stunner, Start Reticle alone (2026-12-20): weight 0,
     * 0.12, 0.24 at the end of frames 0-2, the launcher's pitch within 0.2 degrees of
     * its end at frame 10; the port raised it in the chip's own frame and was done
     * at 8. */
    {
        sw_setup(&b, 31, 0, 23, 20);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        kt_place(&b, 1, 0.0f, 120.0f);
        float ex = e->x, ey = e->y;
        for (int f = 0; f < 40; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
        }
        chip_next_frame(ready_slot1);
        float w[3] = {-1.0f, -1.0f, -1.0f}, pitch[24];
        for (int f = 0; f < 24; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            if (f < 3)
                w[f] = o->aim_w;
            pitch[f] = o->mount_turn[0][0];
        }
        int done = -1;
        for (int f = 23; f >= 0 && fabsf(pitch[f] - pitch[23]) < 0.2f * 0.017453292f; f--)
            done = f;
        bool ok = g_chip_res == 0 && fabsf(w[0]) < 1e-4f && fabsf(w[1] - 0.12f) < 1e-4f &&
                  fabsf(w[2] - 0.24f) < 1e-4f && done == 10;
        fails += !ok;
        if (verbose || !ok)
            printf("%s Ferdiad readies its launcher: aim weight %.3f %.3f %.3f at the end of frames 0-2 (want 0, 0.12, "
                   "0.24), launcher pitch settled at frame %d (want 10)\n",
                   ok ? "  " : "FAIL", w[0], w[1], w[2], done);
    }
    /* FUN_0883c298 sets the sight's point (+0x40) before the fire control and the
     * sight move (FUN_0884a8d4), from the mark as the last frame left it, and the
     * mounts aim at that point (FUN_088509bc), so they follow a Move Reticle one frame
     * after the mark does. PPSSPP (Windows, 2026-12-20, Ferdiad readying Lightning
     * Stunner, then Move Reticle 45 degrees right on the next frame): the mounts
     * are the same as with Start Reticle alone up to frame 2 and part at frame 3;
     * the port parted at frame 2. */
    {
        float pitch[2][6], yaw[2][6];
        for (int run = 0; run < 2; run++) {
            sw_setup(&b, 31, 0, 23, 20);
            Oke *o = &b.oke[0], *e = &b.oke[1];
            kt_place(&b, 1, 85.0f, 85.0f);
            float ex = e->x, ey = e->y;
            for (int f = 0; f < 40; f++) {
                battle_sim_step(&b, SW_DT);
                e->x = ex, e->y = ey;
            }
            chip_next_frame(ready_slot1);
            for (int f = 0; f < 6; f++) {
                battle_sim_step(&b, SW_DT);
                e->x = ex, e->y = ey;
                if (f == 0 && run == 1)
                    chip_next_frame(move_right45);
                pitch[run][f] = o->mount_turn[0][0];
                yaw[run][f] = o->mount_turn[0][1];
            }
        }
        int parted = -1;
        for (int f = 0; f < 6 && parted < 0; f++)
            if (fabsf(pitch[0][f] - pitch[1][f]) > 1e-4f || fabsf(yaw[0][f] - yaw[1][f]) > 1e-4f)
                parted = f;
        bool ok = g_chip_res == 0 && parted == 3;
        fails += !ok;
        if (verbose || !ok)
            printf("%s Ferdiad's launcher after a Move Reticle on the next frame: parts from Start Reticle alone at "
                   "frame %d (want 3)\n",
                   ok ? "  " : "FAIL", parted);
    }
    /* The same with the world's origin 45 degrees to the right, as in PPSSPP's Test
     * Program (Ferdiad at world -40, 40 facing -z; Windows, 2026-12-20): on Start
     * Reticle's next frame the mounts aim at the origin (launcher yaw to its 30 degree
     * limit, torso 3.6 degrees right), and the mark then jumps to 200 ahead
     * (FUN_0884a4d8 with the snap flag) instead of easing out from the origin. With a
     * Move Reticle 45 degrees right on the frame after, PPSSPP reads these launcher
     * yaws and torso turns at frames 1-11. */
    {
        static const float want_yaw[11] = {30.0f, 18.4f, 9.2f, -0.3f, -11.9f, -19.0f, -23.3f, -25.5f, -22.9f, -20.6f, -17.7f};
        static const float want_torso[11] = {-3.6f, -1.8f, -4.1f, -7.7f, -11.3f, -14.9f, -18.5f, -22.1f, -25.7f, -29.3f, -32.9f};
        sw_setup(&b, 31, 0, 23, 20);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        o->x = o->last_x = FIELD * 0.5f - 40.0f;
        o->y = o->last_y = FIELD * 0.5f + 40.0f;
        kt_place(&b, 1, 85.0f, 85.0f);
        float ex = e->x, ey = e->y;
        for (int f = 0; f < 40; f++) { battle_sim_step(&b, SW_DT); e->x = ex, e->y = ey; }
        chip_next_frame(ready_slot1);
        float worst_yaw = 0.0f, worst_torso = 0.0f, mark1[2] = {0};
        for (int f = 0; f < 12; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            if (f == 0) chip_next_frame(move_right45);
            if (f == 1) mark1[0] = o->mark_x, mark1[1] = o->mark_y;
            if (f >= 1) {
                worst_yaw = fmaxf(worst_yaw, fabsf(o->mount_turn[0][1] * 57.29578f - want_yaw[f - 1]));
                worst_torso = fmaxf(worst_torso, fabsf(o->turret_turn * 57.29578f - want_torso[f - 1]));
            }
        }
        bool ok = worst_yaw < 4.0f && worst_torso < 0.5f && fabsf(mark1[0] - o->x) < 0.01f &&
                  fabsf(mark1[1] - (o->y - 200.0f)) < 0.01f;
        if (!ok) fails++;
        if (verbose || !ok)
            printf("%s Ferdiad with the origin 45 degrees right: mark on the first sight frame (%.1f, %.1f) (want 200 "
                   "ahead, %.1f, %.1f); frames 1-11 launcher yaw at most %.1f from PPSSPP (want under 4), torso %.2f "
                   "(want under 0.5)\n",
                   ok ? "  " : "FAIL", mark1[0], mark1[1], o->x, o->y - 200.0f, worst_yaw, worst_torso);
    }
    /* FUN_0883c5a4: the HUD gun sight shows only once a weapon is asked for, at the
     * sight's own point; its second mark (where the held weapon's muzzle points)
     * only for a weapon that isn't a launcher. Ferdiad, gun (weapon 1) and Lightning
     * Stunner (23), sight straight ahead: once the arm is up the gun's mark sits on
     * the sight's point. */
    for (int k = 0; k < 2; k++) {
        int wpn = k ? 23 : 1;
        sw_setup(&b, 31, 0, wpn, 20);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        kt_place(&b, 1, 85.0f, 85.0f);
        float ex = e->x, ey = e->y, sp[3], dp[3];
        bool dot = false;
        for (int f = 0; f < 40; f++) { battle_sim_step(&b, SW_DT); e->x = ex, e->y = ey; }
        bool before = battle_gun_sight(o, sp, &dot, dp);
        chip_next_frame(ready_slot1);
        for (int f = 0; f < 40; f++) { battle_sim_step(&b, SW_DT); e->x = ex, e->y = ey; }
        bool after = battle_gun_sight(o, sp, &dot, dp);
        float gap = dot ? hypotf(hypotf(dp[0] - sp[0], dp[1] - sp[1]), dp[2] - sp[2]) : -1.0f;
        float ahead = hypotf(sp[0] - o->x, sp[2] - o->y);
        bool ok = !before && after && fabsf(ahead - 200.0f) < 1.0f && (k ? !dot : (dot && gap < 6.0f));
        if (!ok) fails++;
        if (verbose || !ok)
            printf("%s HUD gun sight, Ferdiad with weapon %d: before Start Reticle %s, after %s, %.1f ahead (want "
                   "200), second mark %s (gap to the sight %.1f; want %s)\n",
                   ok ? "  " : "FAIL", wpn, before ? "shown" : "hidden", after ? "shown" : "hidden", ahead,
                   dot ? "on" : "off", gap, k ? "off for a launcher" : "on, within 6");
    }
    /* The sight's point is measured from the OKE's place, a flyer's altitude included
     * (PPSSPP: body 27's sight at 21.9 high, the port's on the ground before). */
    {
        sw_setup(&b, 27, 0, 1, 200);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        kt_place(&b, 1, 85.0f, 85.0f);
        float ex = e->x, ey = e->y, sp[3], dp[3];
        bool dot = false;
        for (int f = 0; f < 60; f++) { battle_sim_step(&b, SW_DT); e->x = ex, e->y = ey; }
        chip_next_frame(ready_slot1);
        for (int f = 0; f < 4; f++) { battle_sim_step(&b, SW_DT); e->x = ex, e->y = ey; }
        bool shown = battle_gun_sight(o, sp, &dot, dp);
        bool ok = shown && o->motion.h > 5.0f && fabsf(sp[1] - o->motion.h) < 0.5f && fabsf(o->mark_z - o->motion.h) < 0.5f;
        if (!ok) fails++;
        if (verbose || !ok)
            printf("%s flyer 27: HUD sight at height %.2f, mark %.2f, the flyer at %.2f (want the flyer's height)\n",
                   ok ? "  " : "FAIL", sp[1], o->mark_z, o->motion.h);
    }
    /* FUN_0883ada0: the sight's mark starts at the world's origin (the field's middle,
     * height 0) and FUN_0884a8d4 moves it only once a weapon is asked for, so the
     * mounts aim at the origin on the frame after Start Reticle (FUN_0883c298 copies
     * the mark before the sight moves it). And FUN_088509bc's turret reads its yaw
     * from its parent bone, not the launcher's muzzle (Ferdiad's launcher has yaw
     * limits): with Start Reticle alone PPSSPP settles at mount yaw 0.59, torso 0.00
     * (2026-12-20). */
    {
        sw_setup(&b, 31, 0, 23, 20);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        kt_place(&b, 1, 85.0f, 85.0f);
        float ex = e->x, ey = e->y;
        for (int f = 0; f < 40; f++) { battle_sim_step(&b, SW_DT); e->x = ex, e->y = ey; }
        float m0[3] = {o->mark_x, o->mark_y, o->mark_z}, p1[3] = {0}, p2[3] = {0};
        chip_next_frame(ready_slot1);
        for (int f = 0; f < 24; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            if (f == 1) memcpy(p1, o->sight_pt, sizeof p1);
            if (f == 3) memcpy(p2, o->sight_pt, sizeof p2);
        }
        float c = FIELD * 0.5f, yaw = o->mount_turn[0][1] * 57.29578f, torso = o->turret_turn * 57.29578f;
        bool ok = m0[0] == c && m0[1] == c && m0[2] == 0.0f && p1[0] == c && p1[1] == c && p1[2] == 0.0f &&
                  (p2[0] != c || p2[1] != c) && fabsf(yaw - 0.59f) < 0.1f && fabsf(torso) < 0.05f;
        if (!ok) fails++;
        if (verbose || !ok)
            printf("%s Ferdiad's sight mark before any weapon (%.1f, %.1f, %.1f), point on Start Reticle's next frame "
                   "(%.1f, %.1f, %.1f), two frames on (%.1f, %.1f) (want the origin %.0f, %.0f, 0, then moving); settled "
                   "mount yaw %.2f, torso %.2f (PPSSPP 0.59, 0.00)\n",
                   ok ? "  " : "FAIL", m0[0], m0[1], m0[2], p1[0], p1[1], p1[2], p2[0], p2[1], c, c, yaw, torso);
    }
    /* FUN_088509bc / FUN_0887f078: the mount's pitch is measured from the muzzle after
     * un-turning the direction about the model's up axis, and the aim script start sets
     * the sight's snap flag (+8). PPSSPP (2026-12-20, Ferdiad, Lightning Stunner, Start
     * Reticle then Move Reticle 45 deg right) reads 50.6, 60.6, 65.3, 67.4 deg at frames
     * 6-9 of the arm raise; the port read ~11 deg lower before. */
    {
        static const float want[4] = {50.6f, 60.6f, 65.3f, 67.4f};
        sw_setup(&b, 31, 0, 23, 20);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        kt_place(&b, 1, 85.0f, 85.0f);
        float ex = e->x, ey = e->y;
        for (int f = 0; f < 40; f++) { battle_sim_step(&b, SW_DT); e->x = ex, e->y = ey; }
        chip_next_frame(ready_slot1);
        float got[4] = {0};
        for (int f = 0; f < 10; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            if (f == 0) chip_next_frame(move_right45);
            if (f >= 6) got[f - 6] = o->mount_turn[0][0] * 57.29578f;
        }
        int ok = 1;
        for (int i = 0; i < 4; i++) if (fabsf(got[i] - want[i]) > 3.0f) ok = 0;
        if (!ok) fails++;
        if (verbose || !ok)
            printf("%s Ferdiad's launcher pitch while the arm rises, frames 6-9 %.1f %.1f %.1f %.1f (PPSSPP %.1f %.1f %.1f %.1f, "
                   "within 3)\n", ok ? "  " : "FAIL", got[0], got[1], got[2], got[3],
                   want[0], want[1], want[2], want[3]);
    }
    /* FUN_088509bc: while the launcher's fire script plays, no mount is aimed, so the
     * launcher's bone (left out of the weapon poses) shows the body layer's: Ferdiad's
     * points straight up (PPSSPP, 2026-12-19); the port used to aim it level. The idle
     * script plays from the start (FUN_08859200) and restarts its 6-frame pose 0 every
     * frame from the skeleton as it stands, so the launcher eases up from where the aim
     * left it, over about 0.4 s (PPSSPP 0.4-0.5 s), instead of snapping up at once.
     * Measured: the launcher mount's aim bone's +z (the barrel) in the world, its
     * upward part on the fire script's first frame and at its highest. */
    {
        sw_setup(&b, 31, 0, 23, 20);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        const PgChipTargetOps *ops = o->base.ops;
        kt_place(&b, 1, 120.0f, 0.0f);
        float ex = e->x, ey = e->y;
        o->locked = true;
        o->target = 1;
        ops->start_reticle(&o->base, 0);
        for (int f = 0; f < 30; f++) { /* the gun comes up, aimed */
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
        }
        const OkeScripts *sc = o->motion.s;
        int bone = sc ? sc->mount_aim[0] : -1;
        float pf[12], before = -2.0f, first = -2.0f, up = -2.0f;
        if (bone > 0 && oke_skel_frame(sc, &o->motion.cur, bone, pf))
            before = pf[7];
        int res = ops->select_fire(&o->base, sw_range(), 1, 3, 0, 0);
        for (int f = 0; f < 90; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            if (bone > 0 && o->motion.wscript == 0x2a && oke_skel_frame(sc, &o->motion.cur, bone, pf)) {
                if (first < -1.0f)
                    first = pf[7];
                up = fmaxf(up, pf[7]);
            }
        }
        bool ok = res == 0 && first > -1.0f && first < 0.5f && up > 0.85f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s Ferdiad's launcher while its fire script plays: barrel's upward part %.2f aimed, %.2f on the "
                   "script's first frame, %.2f at most (want under 0.5, then over 0.85: easing up)\n",
                   ok ? "  " : "FAIL", before, first, up);
    }
    /* The game's frame (FUN_0883e8a8 then FUN_0883eb2c then FUN_0884c818 for every OKE):
     * the turn (FUN_088503e4) runs before the chips and the scripts, so it starts the
     * frame after the fire chip's, and the launcher's 0x20b loads the volley inside the
     * script run (FUN_0885910c -> FUN_08848a68), so the next frame's turn finds no rounds.
     * The turning push (1/30 s, still on after a 60 Hz step only on a game frame's step)
     * must run from the frame after the fire script's first to the 0x20b's frame (PPSSPP,
     * 2026-12-19: 12 frames for Ferdiad; the port pushed 14 and turned 6 degrees past). */
    {
        sw_setup(&b, 31, 0, 23, 20);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        const PgChipTargetOps *ops = o->base.ops;
        kt_place(&b, 1, 80.0f, 80.0f);
        float ex = e->x, ey = e->y;
        o->locked = true;
        o->target = 1;
        ops->start_reticle(&o->base, 0);
        for (int f = 0; f < 36; f++) {
            battle_sim_step(&b, 1.0f / 60.0f);
            e->x = ex, e->y = ey;
        }
        const OkeScripts *sc = o->motion.s;
        int at = -1; /* the fire script's 0x20b 1 */
        for (int c = 0; sc && c < sc->count[0x2a]; c++)
            if (sc->cmds[sc->first[0x2a] + c].cmd == 0x20b && sc->cmds[sc->first[0x2a] + c].value == 1)
                at = c;
        chip_next_frame(shoot_launcher_3);
        int first_run = -1, passed = -1, loaded = -1, push_first = -1, push_last = -1, pushes = 0, ammo = o->ammo[0];
        for (int f = 0; f < 60; f++) {
            battle_sim_step(&b, 1.0f / 60.0f);
            e->x = ex, e->y = ey;
            if (first_run < 0 && o->motion.wscript == 0x2a && o->motion.wwait > 0.0f)
                first_run = f;
            if (passed < 0 && o->motion.wscript == 0x2a && at >= 0 && o->motion.wpc > at)
                passed = f;
            if (loaded < 0 && o->ammo[0] < ammo)
                loaded = f;
            if (o->motion.step_pushes & 0xC0) {
                if (push_first < 0)
                    push_first = f;
                push_last = f;
                pushes++;
            }
        }
        int res = g_chip_res;
        bool ok = res == 0 && at >= 0 && first_run >= 0 && passed > first_run && loaded == passed &&
                  push_first == first_run + 2 && push_last == passed && pushes == (passed - first_run) / 2;
        fails += !ok;
        if (verbose || !ok)
            printf("%s Ferdiad's launcher volley: script's first frame at step %d, its 0x20b at %d, rounds loaded at %d, "
                   "turning push steps %d-%d (%d frames; want %d-%d, %d frames)\n",
                   ok ? "  " : "FAIL", first_run, passed, loaded, push_first, push_last, pushes, first_run + 2, passed,
                   (passed - first_run) / 2);
        /* FUN_0883c298: once the fire is over (state 2, mode 0) the sight's point
         * (+0x40), which the mounts and the turret aim at (FUN_088509bc), is the mark
         * (+0x70), on the target. The port aimed at the Firing Direction angle when
         * the launcher's slot still had rounds loaded (Ferdiad's volley fires none),
         * and the torso turned away from the target (Windows, PR 212). */
        for (int f = 0; f < 120; f++) {
            battle_sim_step(&b, 1.0f / 60.0f);
            e->x = ex, e->y = ey;
        }
        float bearing = remainderf(atan2f(ex - o->x, -(ey - o->y)) / 0.017453292f - o->heading, 360.0f);
        float turned = -o->turret_turn / 0.017453292f;
        bool ok2 = !o->aiming && o->motion.wscript == 0x2f && fabsf(bearing) > 10.0f && fabsf(turned - bearing) < 3.0f;
        fails += !ok2;
        if (verbose || !ok2)
            printf("%s Ferdiad after the volley (aim script %#x, aiming %d): torso turned %.1f degrees, target %.1f "
                   "off the facing (want the torso on the target)\n",
                   ok2 ? "  " : "FAIL", o->motion.wscript, o->aiming, turned, bearing);
    }
    /* The shots (FUN_08851d30) come after the scripts in the game's frame
     * (FUN_0884c818): the 0x20b arms the gun in its own frame, and the closing 0x208 1
     * still finds the last round loaded in the frame it is shot, so the fire script
     * ends the frame after the last shot (PPSSPP, body 27: 36 frames; the port ended
     * it in the last shot's frame, 35). Body 27, a gun, 6 rounds, at 1/60 s steps. */
    {
        sw_setup(&b, 27, 1, 1, 200);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        const PgChipTargetOps *ops = o->base.ops;
        kt_place(&b, 1, 80.0f, 80.0f);
        float ex = e->x, ey = e->y;
        o->locked = true;
        o->target = 1;
        ops->start_reticle(&o->base, 1);
        for (int f = 0; f < 37; f++) {
            battle_sim_step(&b, 1.0f / 60.0f);
            e->x = ex, e->y = ey;
        }
        const OkeScripts *sc = o->motion.s;
        int at = -1; /* the fire script's 0x20b */
        for (int c = 0; sc && c < sc->count[0x2b]; c++)
            if (sc->cmds[sc->first[0x2b] + c].cmd == 0x20b)
                at = c;
        chip_next_frame(shoot_slot2_6);
        int passed = -1, armed = -1, last_shot = -1, ended = -1, ammo = o->ammo[1];
        for (int f = 0; f < 160 && ended < 0; f++) {
            battle_sim_step(&b, 1.0f / 60.0f);
            e->x = ex, e->y = ey;
            if (passed < 0 && o->motion.wscript == 0x2b && at >= 0 && o->motion.wpc > at)
                passed = f;
            if (armed < 0 && o->armed && o->motion.wscript == 0x2b)
                armed = f;
            if (o->ammo[1] < ammo) {
                ammo = o->ammo[1];
                last_shot = f;
            }
            if (last_shot >= 0 && o->motion.wscript != 0x2b)
                ended = f;
        }
        /* FUN_0884a8d4: the next frame the fire is finished (no fire script), the fire
         * control leaves state 3 and FUN_088509bc drops the gun to 0; the next fire chip
         * raises it again by 2 x body +0x38 / 100 / 30 a frame (72: 0.048), and the
         * gun fires once it is up (FUN_0884114c). PPSSPP, body 27: drop 1 frame after
         * the aim script starts, up again in 21 frames. */
        int dropped = -1;
        for (int f = ended + 1; f < ended + 6 && dropped < 0; f++) {
            battle_sim_step(&b, 1.0f / 60.0f);
            e->x = ex, e->y = ey;
            if (o->gun_raise == 0.0f)
                dropped = f;
        }
        int res = g_chip_res;
        chip_next_frame(shoot_slot2_6);
        float step_up = -1.0f, prev = o->gun_raise;
        int up = -1, first2 = -1, ammo2 = o->ammo[1], frames_up = 0;
        for (int f = 0; f < 120 && first2 < 0; f++) {
            battle_sim_step(&b, 1.0f / 60.0f);
            e->x = ex, e->y = ey;
            if (o->gun_raise > prev && step_up < 0.0f)
                step_up = o->gun_raise - prev;
            if (o->gun_raise != prev)
                frames_up++;
            prev = o->gun_raise;
            if (up < 0 && o->gun_raise >= 1.0f)
                up = f;
            if (o->ammo[1] < ammo2)
                first2 = f;
        }
        int res2 = g_chip_res;
        bool ok2 = res2 == 0 && dropped == ended + 2 && fabsf(step_up - 0.048f) < 1e-4f && frames_up == 21 &&
                   up >= 0 && first2 >= up;
        fails += !ok2;
        if (verbose || !ok2)
            printf("%s body 27's gun between bursts: dropped to 0 at step %d (want %d), raised %.4f a frame over %d "
                   "frames (want 0.048 over 21), up at step %d, next burst's first shot at %d\n",
                   ok2 ? "  " : "FAIL", dropped, ended + 2, step_up, frames_up, up, first2);
        bool ok = res == 0 && passed >= 0 && armed == passed && last_shot >= 0 && ended == last_shot + 2 &&
                  o->ammo[1] <= 194;
        fails += !ok;
        if (verbose || !ok)
            printf("%s body 27's gun: 0x20b at step %d, armed at %d, last of %d rounds at %d, fire script ended at %d "
                   "(want armed at the 0x20b, the end one frame (2 steps) after the last shot)\n",
                   ok ? "  " : "FAIL", passed, armed, 200 - o->ammo[1], last_shot, ended);
    }
    /* FUN_0884df08's two brakes (0.4 x 30 a second on the ground): a turning push
     * stops the spin's brake only while the body doesn't spin against it, and a
     * walker (+0xb6b0 0 or 1) keeps its velocity's brake. PPSSPP (Windows,
     * 2026-12-19, Ferdiad's launcher turn): with the turning push now against the
     * spin past the target, the spin fell 3.36 -> 1.92 -> 1.04 deg/s a frame, as the
     * brake does; the port let it coast and turned 0.9 past. One frame from 100
     * deg/s (and 10 units/s forward), push 5 deg/s/s for 1/30 s. */
    {
        float got[2][2];
        for (int against = 0; against < 2; against++) {
            sw_setup(&b, 31, 0, 1, 200);
            Oke *o = &b.oke[0], *e = &b.oke[1];
            e->x = o->x + 300.0f;
            for (int f = 0; f < 40; f++)
                battle_sim_step(&b, SW_DT);
            o->motion.omega = 100.0f;
            o->motion.vx = 10.0f;
            o->motion.vy = 0.0f;
            oke_motion_walk_turn(&o->motion, !against, 5.0f * 0.017453292f, SW_DT);
            battle_sim_step(&b, SW_DT);
            got[against][0] = o->motion.omega;
            got[against][1] = o->motion.vx;
        }
        float drag = expf(-1.0f / 30.0f), k = (0.26666668f * 5.0f - 100.0f) < 0.0f ? 0.0f : 1.0f;
        float want_along = (100.0f + 5.0f * k / 30.0f) * drag;
        float want_against = (100.0f + (-5.0f - 12.0f * 100.0f) / 30.0f) * drag;
        bool ok = fabsf(got[0][0] - want_along) < 0.05f && fabsf(got[1][0] - want_against) < 0.05f &&
                  got[0][1] < 9.0f && got[1][1] < 9.0f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s Ferdiad's brakes under a turning push: spin %.2f along (want %.2f), %.2f against (want %.2f) "
                   "deg/s; forward speed %.2f / %.2f (want braked from 10)\n",
                   ok ? "  " : "FAIL", got[0][0], want_along, got[1][0], want_against, got[0][1], got[1][1]);
    }
    /* FUN_088503e4 measures the turn to the target's aim point (+0xaf60, refreshed by
     * FUN_0884fa9c through FUN_08841a30: the centre of its BODYBONE boxes), not to its
     * place. PPSSPP, body 27 firing at a target 56.6 away: every push 0.0146 rad/s^2 over
     * 0.16 x the angle to the place (0.09 degrees). The body settles facing the point. */
    {
        g_sw_enemy_body = 1; /* its body bone's boxes sit 0.1 units off its place */
        sw_setup(&b, 27, 0, 1, 200);
        g_sw_enemy_body = -1;
        Oke *o = &b.oke[0], *e = &b.oke[1];
        kt_place(&b, 1, 40.0f, 40.0f);
        e->heading = o->heading + 90.0f; /* side on: its body bone sits off its place */
        float ex = e->x, ey = e->y;
        o->locked = true;
        o->target = 1;
        int res = o->base.ops->select_fire(&o->base, sw_range(), 1, 60, 0, 0);
        for (int f = 0; f < 240; f++) {
            battle_sim_step(&b, SW_DT);
            e->x = ex, e->y = ey;
            /* the shots end before they reach it, so no hit reaction moves its boxes
             * (which shot flinches it is down to the random draws) */
            for (int i = 0; i < MAX_SHOTS; i++)
                b.shots[i].live = false;
        }
        float tp[3] = {0.0f, 0.0f, 0.0f};
        bool have = battle_aim_point(&b, 1, -1, tp);
        float to_pt = remainderf(atan2f(tp[0] - o->x, -(tp[2] - o->y)) / 0.017453292f - o->heading, 360.0f);
        float to_place = remainderf(atan2f(ex - o->x, -(ey - o->y)) / 0.017453292f - o->heading, 360.0f);
        bool ok = res == 0 && have && fabsf(to_pt) < 0.03f && fabsf(to_place) > 0.05f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s body 27 settles on the target's aim point: %.3f degrees off it, %.3f off its place (want under "
                   "0.03 off the point, the place apart)\n",
                   ok ? "  " : "FAIL", to_pt, to_place);
        /* and the sight's point (+0x40, FUN_0883c298 -> FUN_0881efcc -> FUN_0883e2c4),
         * which the mounts and the shots aim at, is that same point in x and y, not
         * the target's place (the port's before 2026-12-20: 0.255 off PPSSPP's) */
        float off_pt = hypotf(o->sight_pt[0] - tp[0], o->sight_pt[1] - tp[2]);
        float off_place = hypotf(o->sight_pt[0] - ex, o->sight_pt[1] - ey);
        ok = have && off_pt < 0.01f && off_place > 0.05f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s body 27's sight point is the target's aim point: %.3f off it, %.3f off its place (want under "
                   "0.01 off the point, the place apart)\n",
                   ok ? "  " : "FAIL", off_pt, off_place);
    }
    /* The sight's point leads a moving target once the gun is up, with a fire setting
     * without spread (FUN_0883c298: +0xb10c = 1 and the slot's +0x58 = 0), so the mounts
     * aim ahead as well. Before 2026-12-27 they aimed where the target was, and a ground
     * mine thrown at a walker lay up to 1.2 off PPSSPP's place. */
    for (int setting = 1; setting <= 2; setting++) {
        static Battle b;
        sw_setup(&b, 27, 0, 1, 200);
        Oke *o = &b.oke[0], *e = &b.oke[1];
        o->locked = true;
        o->target = 1;
        int res = o->base.ops->select_fire(&o->base, sw_range(), 1, 60, setting, 0);
        float x0 = o->x - 60.0f, y0 = o->y - 60.0f, ahead = 0.0f, side = 0.0f, flight = 0.0f, pace = 0.0f;
        float speed = battle_weapon_speed(o->weapon[0]);
        for (int f = 0; f < 120; f++) {
            e->x = x0 + 0.5f * (float)f; /* 15 a second */
            e->y = y0;
            battle_sim_step(&b, SW_DT);
            for (int i = 0; i < MAX_SHOTS; i++)
                b.shots[i].live = false;
            float tp[3];
            if (o->aiming && o->gun_raise >= 1.0f && battle_aim_point(&b, 1, -1, tp)) {
                ahead = o->sight_pt[0] - tp[0];
                side = o->sight_pt[1] - tp[2];
                flight = hypotf(tp[0] - o->x, tp[2] - o->y) / speed;
                pace = e->lead_v[0];
            }
        }
        float want = setting == 2 ? pace * flight : 0.0f;
        bool ok = res == 0 && flight > 0.0f && pace > 10.0f && fabsf(ahead - want) < 1.0f && fabsf(side) < 0.5f;
        fails += !ok;
        if (verbose || !ok)
            printf("%s fire setting %d: the sight's point is %.2f ahead of a target moving at %.1f, %.2f beside it "
                   "(want %.2f within 1, and under 0.5)\n",
                   ok ? "  " : "FAIL", setting, ahead, pace, side, want);
    }
    /* The lead's velocity (+0xaf80, the end of FUN_08851d30): the place's last 9
     * frame steps (a ring of 10 that starts as zeros) / 9 x 30 x the main script's
     * factor (0x08bd1a28; FUN_0883eff4, 0x5b while knocked down). A body moving 1 unit
     * a frame: 30 a second walking (script 1, factor 1), 12 in a hit reaction (0x18,
     * 0.4), 3 knocked down (0.1); the first frame jumps from the zeros. Before
     * 2026-12-20 the port led by the last frame's move x 30 alone. */
    {
        static const struct { int script; bool down; float want; } c[] = {{1, false, 30.0f}, {0x18, false, 12.0f}, {1, true, 3.0f}};
        for (size_t n = 0; n < sizeof c / sizeof c[0]; n++) {
            memset(&b, 0, sizeof b);
            Oke *o = &b.oke[0];
            o->battle = &b;
            o->motion.script = c[n].script;
            o->down_left = c[n].down ? 1.0f : 0.0f;
            o->x = 100.0f;
            battle_lead_velocity_frame(o);
            float first = o->lead_v[0];
            for (int f = 0; f < 12; f++) {
                o->x += 1.0f;
                battle_lead_velocity_frame(o);
            }
            float k = c[n].want / 30.0f;
            bool ok = fabsf(o->lead_v[0] - c[n].want) < 1e-3f && fabsf(o->lead_v[2]) < 1e-6f &&
                      fabsf(first - 100.0f / 9.0f * 30.0f * k) < 1e-2f;
            fails += !ok;
            if (verbose || !ok)
                printf("%s lead velocity, script 0x%x%s: %.3f a second (want %.3f), first frame %.2f (want %.2f)\n",
                       ok ? "  " : "FAIL", c[n].script, c[n].down ? " knocked down" : "", o->lead_v[0], c[n].want,
                       first, 100.0f / 9.0f * 30.0f * k);
        }
    }
    printf("fire-turn: %d failures\n", fails);
    return fails ? -1 : 1;
}

/* The chips run once a 30 Hz game frame (FUN_0883eb2c -> FUN_08840494 -> FUN_088573dc
 * with the frame's step), on the frames the sight, scripts and shots run; between
 * them, on the display's other 60 Hz step, the program doesn't move. The lesson OKEs'
 * own programs, stepped at 1/60 s for 4 s. */
static int chip_frames_test(int verbose)
{
    static Battle b;
    memset(&b, 0, sizeof b);
    load("preset/lecture/oke_l00_1.bin", &b.oke[0].rec);
    load("preset/lecture/oke_l03_1.bin", &b.oke[1].rec);
    b.oke[1].side = 1;
    b.time_limit = 600.0f;
    drill_start(&b, 1);
    int fails = 0, frames = 0, moved = 0, between = 0;
    for (int f = 0; f < 240; f++) {
        float before[2];
        for (int i = 0; i < 2; i++)
            before[i] = b.oke[i].vm.accum + (float)b.oke[i].vm.prog[b.oke[i].vm.current].current * 4096.0f +
                        (float)b.oke[i].vm.current * 1048576.0f;
        float sight = b.oke[0].sight_clock;
        battle_sim_step(&b, 1.0f / 60.0f);
        bool frame = b.oke[0].sight_clock < sight; /* the 30 Hz frame came round this step */
        frames += frame;
        for (int i = 0; i < 2; i++) {
            float now = b.oke[i].vm.accum + (float)b.oke[i].vm.prog[b.oke[i].vm.current].current * 4096.0f +
                        (float)b.oke[i].vm.current * 1048576.0f;
            if (now != before[i]) {
                moved++;
                between += !frame;
            }
        }
    }
    bool ok = b.oke[0].vm.speed > 0 && frames == 120 && moved > 0 && between == 0;
    fails += !ok;
    if (verbose || !ok)
        printf("%s chips: speed %d, %d game frames in 240 steps, the programs moved %d times, %d of them between frames "
               "(want 120 frames, none between)\n",
               ok ? "  " : "FAIL", (int)b.oke[0].vm.speed, frames, moved, between);
    printf("chip-frames: %d failures\n", fails);
    return fails ? -1 : 1;
}

static int weapon_sweep(int verbose, int only_body, int only_weapon, bool list)
{
    static uint8_t heap_mem[8 << 20]; /* the model loader's heap and file index, as oke_view_test */
    heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
    fileio_init();
    if (!packindex_read("chexa.idx")) {
        printf("FAIL weapon-sweep: can't read the pack index\n");
        return -1;
    }
    if (!gamedata_available()) {
        printf("SKIP weapon-sweep: needs the EBOOT (--elf)\n");
        exit(77);
    }
    static OkeDataBase card;
    if (list) {
        for (int w = 1; w < 60; w++) {
            int bl = SW_WEAPON(w, 8), d = SW_WEAPON(w, 12);
            printf("weapon %2d %-20s type %2d ability %2d category %2d %s %d", w, oke_weapon_name(w), SW_WEAPON(w, 0),
                   SW_WEAPON(w, 4), SW_WEAPON(w, 16), d != 10 ? "dispenser" : "bullet", d != 10 ? d : bl);
            if (d == 10 && bl >= 0 && bl < BATTLE_BULLET_ROWS)
                printf(" models %d/%d hit fx %d ground fx %d split -> %d x %d", SW_FXROW(bl, 0), SW_FXROW(bl, 4),
                       SW_FXROW(bl, 0xc), SW_FXROW(bl, 0x10), SW_SPLITW(bl, 2), SW_SPLITW(bl, 3));
            printf("\n");
        }
        for (int body = 0; body < 37; body++) {
            const OkeScripts *sc = oke_scripts_get(body);
            int32_t v = body;
            memcpy(card.hardware + 0x240, &v, sizeof v);
            printf("body %2d %-5s %d slots, turret bone %d\n", body, okemodel_type_name(body), body_weapons(body),
                   sc ? sc->turret : -1);
            for (int s = 0; s < 5 && sc; s++) {
                if (sc->mount_bone[s] < 0)
                    continue;
                printf("  mount %d bone %d aim %d types", s + 1, sc->mount_bone[s], sc->mount_aim[s]);
                for (int t = 1; t < 22; t++)
                    if (slot_capacity(&card, s, t) > 0)
                        printf(" %d", t);
                printf("\n");
            }
        }
        return 1;
    }
    PgChipRange range = sw_range();
    int cases = 0, failed = 0, per_check[SW_CHECKS] = {0}, blasts = 0;
    for (int body = 0; body < 37; body++) {
        if (only_body >= 0 && body != only_body)
            continue;
        int32_t v = body;
        memcpy(card.hardware + 0x240, &v, sizeof v);
        int slots = body_weapons(body);
        for (int slot = 0; slot < slots && slot < 5; slot++)
            for (int w = 1; w < 60; w++) {
                if ((only_weapon >= 0 && w != only_weapon) || slot_capacity(&card, slot, weapon_type(w)) <= 0)
                    continue;
                static SweepCase c;
                memset(&c, 0, sizeof c);
                c.body = body;
                c.slot = slot;
                c.weapon = w;
                sweep_case(&c, range);
                blasts += g_sw.blast_seen;
                cases++;
                failed += c.fail != 0;
                for (int k = 0; k < SW_CHECKS; k++)
                    if (c.fail & (1u << k)) {
                        per_check[k]++;
                        printf("FAIL body %2d %-5s slot %d weapon %2d %-20s %-6s %s\n", body, okemodel_type_name(body),
                               slot + 1, w, oke_weapon_name(w), k_sw_check[k], c.why[k]);
                    }
                if (verbose && !c.fail)
                    printf("  ok body %2d slot %d weapon %2d %s\n", body, slot + 1, w, oke_weapon_name(w));
            }
    }
    printf("weapon-sweep: %d cases, %d with failures:", cases, failed);
    for (int k = 0; k < SW_CHECKS; k++)
        printf(" %s %d", k_sw_check[k], per_check[k]);
    printf(" (ground blasts checked: %d)\n", blasts);
    return cases == 0 || failed ? -1 : 1;
}

int main(int argc, char **argv)
{
    int dump_body = -1, dump_script = -1;
    const char *disc = getenv("CHEXA_DISC"), *elf = "orig/EBOOT.elf";
    const char *mine = "preset/oke_t01_1.bin", *theirs = "preset/arena/oke_b01_1.bin";
    int all = 0, verbose = 0, sweep_body = -1, sweep_weapon = -1;
    if (!disc)
        disc = "/mnt/c/psp/chexa";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--disc") && i + 1 < argc) disc = argv[++i];
        else if (!strcmp(argv[i], "--elf") && i + 1 < argc) elf = argv[++i];
        else if (!strcmp(argv[i], "--mine") && i + 1 < argc) mine = argv[++i];
        else if (!strcmp(argv[i], "--theirs") && i + 1 < argc) theirs = argv[++i];
        else if (!strcmp(argv[i], "--all")) all = 1;
        else if (!strcmp(argv[i], "--arena")) all = 2;
        else if (!strcmp(argv[i], "--teams")) all = 3;
        else if (!strcmp(argv[i], "--manual")) all = 4;
        else if (!strcmp(argv[i], "--melee")) all = 5;
        else if (!strcmp(argv[i], "--turn")) all = 6;
        else if (!strcmp(argv[i], "--contact")) all = 7;
        else if (!strcmp(argv[i], "--attacks")) all = 8;
        else if (!strcmp(argv[i], "--circle")) all = 9;
        else if (!strcmp(argv[i], "--move-turn")) all = 10;
        else if (!strcmp(argv[i], "--chip-attacks")) all = 11;
        else if (!strcmp(argv[i], "--lunge")) all = 12;
        else if (!strcmp(argv[i], "--replay")) all = 13;
        else if (!strcmp(argv[i], "--muzzle")) all = 14;
        else if (!strcmp(argv[i], "--lock-box")) all = 15;
        else if (!strcmp(argv[i], "--smoke")) return smoke_test(1);
        else if (!strcmp(argv[i], "--bullet-models")) all = 16;
        else if (!strcmp(argv[i], "--effects")) all = 17;
        else if (!strcmp(argv[i], "--rules")) all = 18;
        else if (!strcmp(argv[i], "--tank-speed")) all = 19;
        else if (!strcmp(argv[i], "--move-rules")) all = 65;
        else if (!strcmp(argv[i], "--orders")) all = 66;
        else if (!strcmp(argv[i], "--fire-rate")) all = 20;
        else if (!strcmp(argv[i], "--ground-shots")) all = 21;
        else if (!strcmp(argv[i], "--launcher")) all = 22;
        else if (!strcmp(argv[i], "--energy")) all = 23;
        else if (!strcmp(argv[i], "--aim")) all = 24;
        else if (!strcmp(argv[i], "--walk-fire")) all = 25;
        else if (!strcmp(argv[i], "--gun-aim")) all = 26;
        else if (!strcmp(argv[i], "--shell-gravity")) all = 27;
        else if (!strcmp(argv[i], "--split")) all = 28;
        else if (!strcmp(argv[i], "--uphill")) all = 29;
        else if (!strcmp(argv[i], "--avalanche")) all = 30;
        else if (!strcmp(argv[i], "--weapon-sweep")) all = 31;
        else if (!strcmp(argv[i], "--jump")) all = 42;
        else if (!strcmp(argv[i], "--altitude")) all = 43;
        else if (!strcmp(argv[i], "--shadow")) all = 44;
        else if (!strcmp(argv[i], "--stun")) all = 45;
        else if (!strcmp(argv[i], "--muzzle-light")) all = 48;
        else if (!strcmp(argv[i], "--aim-part")) all = 46;
        else if (!strcmp(argv[i], "--empty-event")) all = 49;
        else if (!strcmp(argv[i], "--burning")) all = 47;
        else if (!strcmp(argv[i], "--damage-log")) all = 50;
        else if (!strcmp(argv[i], "--fire-frames")) all = 51;
        else if (!strcmp(argv[i], "--bullet-boxes")) all = 52;
        else if (!strcmp(argv[i], "--hit-reactions")) all = 54;
        else if (!strcmp(argv[i], "--ragdoll")) all = 64;
        else if (!strcmp(argv[i], "--map-size")) all = 55;
        else if (!strcmp(argv[i], "--melee-mate")) all = 56;
        else if (!strcmp(argv[i], "--auto-rotate")) all = 57;
        else if (!strcmp(argv[i], "--turn-speed")) all = 58;
        else if (!strcmp(argv[i], "--walk-speed")) all = 59;
        else if (!strcmp(argv[i], "--gun-mount")) all = 63;
        else if (!strcmp(argv[i], "--body-sounds")) all = 67;
        else if (!strcmp(argv[i], "--weapon-hits")) all = 68;
        else if (!strcmp(argv[i], "--move-effects")) all = 69;
        else if (!strcmp(argv[i], "--body-bones")) all = 70;
        else if (!strcmp(argv[i], "--pair-search")) all = 71;
        else if (!strcmp(argv[i], "--box-slips")) all = 72;
        else if (!strcmp(argv[i], "--scenery-outline")) all = 73;
        else if (!strcmp(argv[i], "--slope-walk")) all = 74;
        else if (!strcmp(argv[i], "--scenery-shots")) all = 75;
        else if (!strcmp(argv[i], "--tank-tilt")) all = 76;
        else if (!strcmp(argv[i], "--flyer-ground")) all = 77;
        else if (!strcmp(argv[i], "--world-heights")) all = 78;
        else if (!strcmp(argv[i], "--mine-turn")) all = 79;
        else if (!strcmp(argv[i], "--lean-aim")) all = 80;
        else if (!strcmp(argv[i], "--land-round")) all = 81;
        else if (!strcmp(argv[i], "--escape")) all = 82;
        else if (!strcmp(argv[i], "--fire-turn")) all = 60;
        else if (!strcmp(argv[i], "--chip-frames")) all = 62;
        else if (!strcmp(argv[i], "--keep-target")) all = 53;
        else if (!strcmp(argv[i], "--sonic")) all = 33;
        else if (!strcmp(argv[i], "--ground-mines")) all = 34;
        else if (!strcmp(argv[i], "--missiles")) all = 35;
        else if (!strcmp(argv[i], "--options")) all = 36;
        else if (!strcmp(argv[i], "--jamming-fog")) all = 37;
        else if (!strcmp(argv[i], "--walls")) all = 38;
        else if (!strcmp(argv[i], "--mine-homing")) all = 39;
        else if (!strcmp(argv[i], "--scenery")) all = 40;
        else if (!strcmp(argv[i], "--scenery-block")) all = 41;
        else if (!strcmp(argv[i], "--weapon-list")) all = 32;
        else if (!strcmp(argv[i], "--body") && i + 1 < argc) sweep_body = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--weapon") && i + 1 < argc) sweep_weapon = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--debug-actions")) g_battle_debug_actions = true;
        else if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "--trace") && i + 1 < argc) g_trace = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-script") && i + 2 < argc) {
            dump_body = atoi(argv[++i]);
            dump_script = (int)strtol(argv[++i], NULL, 0);
        }
        else {
            fprintf(stderr, "usage: %s [--disc DIR] [--elf FILE] [--mine PATH] [--theirs PATH] [--all] [--arena] [--teams] [-v] [--trace N]\n",
                    argv[0]);
            return 2;
        }
    }
    if (!psp_io_mount_disc(disc)) {
        printf("SKIP: game files not found at %s\n", disc);
        return 77;
    }
    if (pack_open(&g_pack, "disc0:/PSP_GAME/USRDIR") < 0) {
        printf("FAIL: can't open the pack index\n");
        return 1;
    }
    gamedata_open(elf);
    if (dump_body >= 0) { /* --dump-script BODY ID: a motion script's commands */
        const OkeScripts *sc = oke_scripts_get(dump_body);
        if (!sc || dump_script < 0 || dump_script >= OKE_SCRIPTS) {
            printf("no script %d for body %d\n", dump_script, dump_body);
            return 1;
        }
        printf("body %d script 0x%02X: %d commands\n", dump_body, dump_script, sc->count[dump_script]);
        for (int k = 0; k < sc->count[dump_script]; k++) {
            const OkeScriptCmd *c = &sc->cmds[sc->first[dump_script] + k];
            printf("  %2d  cmd 0x%03X  mod %d  value %u  frames %u\n", k, (unsigned)(uint16_t)c->cmd, c->mod, c->value,
                   c->frames);
        }
        return 0;
    }
    int fought = 0, failures = 0, decided = 0;
    if (all == 18) {
        failures += rules_test(verbose, &fought);
    } else if ((all >= 4 && all <= 12) || all >= 14) {
        int r = all == 4   ? manual_test(verbose)
                : all == 5 ? melee_test(verbose)
                : all == 6 ? turn_test(verbose)
                : all == 7 ? contact_test(verbose)
                : all == 8 ? attacks_test(verbose)
                : all == 9 ? circle_test(verbose)
                : all == 10 ? move_turn_test(verbose)
                : all == 11 ? chip_attacks_test(verbose)
                : all == 12 ? lunge_test(verbose)
                : all == 14 ? muzzle_test(verbose)
                : all == 15 ? lock_box_test(verbose)
                : all == 17 ? effects_test(verbose)
                : all == 19 ? tank_speed_test(verbose)
                : all == 42 ? jump_test(verbose)
                : all == 43 ? altitude_test(verbose)
                : all == 44 ? shadow_test(verbose)
                : all == 45 ? stun_test(verbose)
                : all == 46 ? aim_part_test(verbose)
                : all == 49 ? empty_event_test(verbose)
                : all == 48 ? muzzle_light_test(verbose)
                : all == 47 ? burning_test(verbose)
                : all == 50 ? damage_log_test(verbose)
                : all == 51 ? fire_frames_test(verbose)
                : all == 52 ? bullet_boxes_test(verbose)
                : all == 54 ? hit_reactions_test(verbose)
                : all == 64 ? ragdoll_test(verbose)
                : all == 55 ? map_size_test(verbose)
                : all == 56 ? melee_mate_test(verbose)
                : all == 57 ? auto_rotate_test(verbose)
                : all == 58 ? turn_speed_test(verbose)
                : all == 63 ? gun_mount_test(verbose)
                : all == 67 ? body_sounds_test(verbose)
                : all == 68 ? weapon_hits_test(verbose)
                : all == 69 ? move_effects_test(verbose)
                : all == 70 ? body_bones_test(verbose)
                : all == 71 ? pair_search_test(verbose)
                : all == 72 ? box_slips_test(verbose)
                : all == 73 ? scenery_outline_test(verbose)
                : all == 74 ? slope_walk_test(verbose)
                : all == 75 ? scenery_shots_test(verbose)
                : all == 76 ? tank_tilt_test(verbose)
                : all == 77 ? flyer_ground_test(verbose)
                : all == 78 ? world_heights_test(verbose)
                : all == 79 ? mine_turn_test(verbose)
                : all == 80 ? lean_aim_test(verbose)
                : all == 81 ? land_round_test(verbose)
                : all == 82 ? escape_test(verbose)
                : all == 59 ? walk_speed_test(verbose)
                : all == 62 ? chip_frames_test(verbose)
                : all == 60 ? fire_turn_test(verbose)
                : all == 53 ? keep_target_test(verbose)
                : all == 20 ? fire_rate_test(verbose)
                : all == 21 ? ground_shots_test(verbose)
                : all == 22 ? launcher_test(verbose)
                : all == 23 ? energy_test(verbose)
                : all == 24 ? aim_test(verbose)
                : all == 65 ? move_rules_test(verbose)
                : all == 66 ? orders_test(verbose)
                : all == 25 ? walk_fire_test(verbose)
                : all == 26 ? gun_aim_test(verbose)
                : all == 27 ? shell_gravity_test(verbose)
                : all == 28 ? split_test(verbose)
                : all == 29 ? uphill_test(verbose)
                : all == 30 ? avalanche_test(verbose)
                : all == 31 ? weapon_sweep(verbose, sweep_body, sweep_weapon, false)
                : all == 32 ? weapon_sweep(verbose, -1, -1, true)
                : all == 33 ? sonic_test(verbose)
                : all == 34 ? ground_mines_test(verbose)
                : all == 35 ? missiles_test(verbose)
                : all == 36 ? options_test(verbose)
                : all == 37 ? jamming_fog_test(verbose)
                : all == 38 ? walls_test(verbose)
                : all == 39 ? mine_homing_test(verbose)
                : all == 40 ? scenery_test(verbose)
                : all == 41 ? scenery_block_test(verbose)
                            : bullet_models_test(verbose);
        fought += r > 0;
        failures += r < 0;
    } else if (all == 13) {
        for (int i = 50; i < 56; i++) {
            int r = replay_teams(i, i + 25, verbose);
            fought += r > 0;
            failures += r < 0;
        }
    } else if (all == 3) {
        for (int i = 50; i < 75; i++) {
            int r = fight_teams(i, i + 25, verbose, &decided);
            fought += r > 0;
            failures += r < 0;
        }
    } else if (all == 2) {
        char a[48], t[48];
        for (int i = 1; i <= 50; i++)
            for (int j = 1; j <= 50; j++) {
                snprintf(a, sizeof a, "preset/arena/oke_b%02d_1.bin", i);
                snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", j);
                int r = i == j ? 0 : fight(a, t, verbose, &decided);
                fought += r > 0;
                failures += r < 0;
            }
    } else if (all) {
        char a[48], t[48];
        for (int i = -2; i < 30; i++) {
            if (i < 0)
                snprintf(a, sizeof a, "preset/oke_t01_%d.bin", i + 3);
            else
                snprintf(a, sizeof a, "preset/lecture/oke_l%02d_a.bin", i);
            for (int j = 1; j <= 10; j++) {
                snprintf(t, sizeof t, "preset/arena/oke_b%02d_1.bin", j);
                int r = fight(a, t, verbose, &decided);
                fought += r > 0;
                failures += r < 0;
            }
        }
    } else {
        int r = fight(mine, theirs, 1, &decided);
        fought += r > 0;
        failures += r < 0;
    }
    pack_close(&g_pack);
    printf("%d battles, %d ended by destruction, %d failures\n", fought, decided, failures);
    printf("%s\n", failures || !fought ? "FAILED" : "OK");
    return failures || !fought ? 1 : 0;
}
