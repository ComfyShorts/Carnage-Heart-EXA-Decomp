#include "replay.h"

#include "replay_camera.h"
#include "battle.h"

#include <stddef.h>
#include <string.h>

#include <SDL3/SDL.h>

/* g_rec is the battle being recorded, g_last the last one that was (Start Replay's).
 * A battle replaying records nothing. */
static Replay g_rec, g_last;

/* The second being gathered (CReplayCenter +0x3a050) and what the steps saw last. */
static ReplaySecond g_cur[MAX_OKES];
static int g_prev_shots[MAX_OKES], g_prev_hp[MAX_OKES];
static ActKind g_prev_act[MAX_OKES];

static void second_clear(int i)
{
    memset(&g_cur[i], 0, sizeof g_cur[i]);
    g_cur[i].flags = 0xE000; /* no lock */
}

const char *replay_build(void) { return "chexa-pc " __DATE__ " " __TIME__; }

bool replay_build_matches(const Replay *r) { return r && strcmp(r->build, replay_build()) == 0; }

static uint32_t mix(uint32_t h, uint32_t v)
{
    h ^= v;
    h *= 16777619u; /* FNV-1a's prime */
    return h;
}

static uint32_t float_bits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

uint32_t replay_hash(const Battle *b)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < b->count; i++) {
        const Oke *o = &b->oke[i];
        h = mix(h, float_bits(o->x));
        h = mix(h, float_bits(o->y));
        h = mix(h, float_bits(o->heading));
        h = mix(h, (uint32_t)o->hp);
        h = mix(h, (uint32_t)o->heat);
    }
    return mix(h, (uint32_t)b->tick);
}

static void free_steps(Replay *r)
{
    SDL_free(r->step);
    r->step = NULL;
    r->steps = r->cap = 0;
}

void replay_record_begin(const BattleSetup *set, const Battle *b, uint32_t seed)
{
    free_steps(&g_rec);
    memset(&g_rec, 0, sizeof g_rec);
    SDL_strlcpy(g_rec.build, replay_build(), sizeof g_rec.build);
    g_rec.setup = *set;
    g_rec.count = b->count;
    for (int i = 0; i < b->count; i++) {
        g_rec.rec[i] = b->oke[i].rec;
        g_rec.side[i] = b->oke[i].side;
        g_rec.member[i] = b->oke[i].member;
        g_rec.spot[i] = b->oke[i].spot;
    }
    g_rec.seed = seed;
    g_rec.gravity = b->gravity;
    g_rec.result = -1;
    g_rec.valid = true;
    for (int i = 0; i < MAX_OKES; i++) {
        second_clear(i);
        g_prev_shots[i] = i < b->count ? b->oke[i].shots_fired : 0;
        g_prev_hp[i] = i < b->count ? b->oke[i].hp : 0;
        g_prev_act[i] = i < b->count ? b->oke[i].act : ACT_NONE;
    }
}

static int16_t clamp16(float v)
{
    int x = (int)v;
    return (int16_t)(x > 0x7FFF ? 0x7FFF : x < -0x8000 ? -0x8000 : x);
}

static float wrap_pi(float a)
{
    const float pi = 3.14159265f;
    while (a > pi)
        a -= 2.0f * pi;
    while (a < -pi)
        a += 2.0f * pi;
    return a;
}

void replay_record_second(const Battle *b)
{
    if (!g_rec.valid)
        return;
    for (int i = 0; i < b->count && i < MAX_OKES; i++) {
        const Oke *o = &b->oke[i];
        ReplaySecond *c = &g_cur[i];
        /* FUN_08861a30: HP percent (0 once destroyed), the lock, the place and facing */
        float hp = oke_alive(o) && o->hp_max > 0 ? 100.0f * (float)o->hp / (float)o->hp_max : 0.0f;
        if (hp > 100.0f)
            hp = 100.0f;
        int lock = o->locked && o->target >= 0 && o->target < MAX_OKES ? o->target : 7;
        c->flags = (uint16_t)((c->flags & 0x1C00u) | ((unsigned)(hp * 10.0f) & 0x3FFu) | (unsigned)lock << 13);
        if (c->pos[0] == 0 && c->pos[1] == 0 && c->pos[2] == 0) {
            /* world units, not the port's field units: the editor's preview and the
             * auto director place the camera with them */
            float w[3];
            battle_oke_world_pos(i, w); /* b is the running battle */
            c->pos[0] = clamp16(w[0] * 32.0f);
            c->pos[1] = clamp16(w[1] * 32.0f);
            c->pos[2] = clamp16(w[2] * 32.0f);
        }
        if (c->rot[0] == 0 && c->rot[1] == 0) {
            float face = wrap_pi(o->heading * 3.14159265f / 180.0f);
            float turret = wrap_pi((o->heading + o->sight_yaw) * 3.14159265f / 180.0f);
            if (face == 0.0f && turret == 0.0f)
                face = 0.0017453292f;
            c->rot[0] = clamp16(face * 1024.0f);
            c->rot[1] = clamp16(turret * 1024.0f);
        }
        /* FUN_08a576e4: 1 a weapon fired (FUN_0884299c), 2 a melee attack (FUN_08844a88) */
        if (o->shots_fired != g_prev_shots[i])
            c->flags |= 1u << 10;
        if (o->act == ACT_ATTACK && g_prev_act[i] != ACT_ATTACK)
            c->flags |= 2u << 10;
        /* FUN_08a57784: damage taken (FUN_0883d7f4 with damage > 0) */
        if (o->hp < g_prev_hp[i])
            c->flags |= 0x1000u;
        g_prev_shots[i] = o->shots_fired;
        g_prev_act[i] = o->act;
        g_prev_hp[i] = o->hp;
    }
    /* FUN_08a57b04: each whole second, the gathered data is kept and cleared (a
     * destroyed OKE's stays as it is) */
    while (g_rec.seconds < REPLAY_SECONDS && b->time >= (float)(g_rec.seconds + 1)) {
        for (int i = 0; i < MAX_OKES; i++) {
            g_rec.sec[i][g_rec.seconds] = g_cur[i];
            if (g_cur[i].flags & 0x3FFu)
                second_clear(i);
        }
        g_rec.seconds++;
    }
}

Replay *replay_last_edit(void) { return g_last.valid ? &g_last : NULL; }

void replay_record_step(float dt, uint32_t buttons, uint8_t lx, uint8_t ly)
{
    if (!g_rec.valid)
        return;
    if (g_rec.steps == g_rec.cap) {
        int cap = g_rec.cap ? g_rec.cap * 2 : 8192;
        ReplayStep *s = SDL_realloc(g_rec.step, sizeof *s * (size_t)cap);
        if (!s) { /* out of memory: keep what there is */
            SDL_Log("[replay] out of memory after %d steps; the recording stops", g_rec.steps);
            g_rec.valid = false;
            return;
        }
        g_rec.step = s;
        g_rec.cap = cap;
    }
    g_rec.step[g_rec.steps++] = (ReplayStep){dt, buttons, lx, ly, {0, 0}};
}

void replay_record_end(const Battle *b)
{
    if (!g_rec.valid && !g_rec.step)
        return;
    g_rec.valid = true;
    g_rec.result = b->result;
    g_rec.end_time = b->time;
    g_rec.end_hash = replay_hash(b);
    /* FUN_08a57c6c: the second the battle ended in is kept too */
    if (g_rec.seconds < REPLAY_SECONDS && b->time > (float)g_rec.seconds) {
        for (int i = 0; i < MAX_OKES; i++)
            g_rec.sec[i][g_rec.seconds] = g_cur[i];
        g_rec.seconds++;
    }
    /* FUN_0887b410: the game's own camera frames for the battle (not after a replay,
     * which records nothing) */
    replay_camera_auto(&g_rec);
    if (SDL_getenv("CHEXA_DUMP_CAMERA"))
        for (int t = 0; t < REPLAY_CAMERA_SLOTS; t++)
            if (g_rec.camera[t] & CAM_USED)
                SDL_Log("[replay] camera %3d s: OKE %u, %u s, type %u, settings %u %u %u", t, CAM_ROW(g_rec.camera[t]),
                        CAM_LEN(g_rec.camera[t]), CAM_PARAM(g_rec.camera[t], 0), CAM_PARAM(g_rec.camera[t], 1),
                        CAM_PARAM(g_rec.camera[t], 2), CAM_PARAM(g_rec.camera[t], 3));
    free_steps(&g_last);
    g_last = g_rec; /* hands the steps over */
    memset(&g_rec, 0, sizeof g_rec);
    SDL_Log("[replay] recorded %d steps, %.1f s, result %d (hash %08x)", g_last.steps, g_last.end_time,
            g_last.result, g_last.end_hash);
}

const Replay *replay_last(void) { return g_last.valid ? &g_last : NULL; }

void replay_clear(void)
{
    free_steps(&g_rec);
    free_steps(&g_last);
    memset(&g_rec, 0, sizeof g_rec);
    memset(&g_last, 0, sizeof g_last);
}

/* ---- files ---- */

#define FILE_MAGIC "CHEXA-PC REPLAY"   /* 16 bytes with its NUL */
#define FILE_VERSION 3u  /* 1: no seconds / camera; 2: places in field units */
#define HEADER_BASE (16u + 4u + 48u + 4u * 8u)
#define HEADER_SIZE (HEADER_BASE + (uint32_t)sizeof(BattleSetup))
/* Replays saved before BattleSetup had the condition and damage switches: their
 * setup ends at kind; the rest reads as 0 (the game's defaults). */
#define OLD_SETUP_SIZE ((uint32_t)offsetof(BattleSetup, condition))
/* Replays saved before BattleSetup had the land seed: theirs reads as the map file's
 * seed, the land the port built then. */
#define OLD_SETUP_SIZE2 ((uint32_t)offsetof(BattleSetup, land_seed_set))
/* Replays saved before BattleSetup had the battle seed (the replay keeps the seed it
 * played with on its own, so nothing changes for them). */
#define OLD_SETUP_SIZE3 ((uint32_t)offsetof(BattleSetup, battle_seed_set))
/* Replays saved before BattleSetup had the enemies' return. */
#define OLD_SETUP_SIZE4 ((uint32_t)offsetof(BattleSetup, enemies_return))
/* Replays saved before BattleSetup had the off-map limit. */
#define OLD_SETUP_SIZE5 ((uint32_t)offsetof(BattleSetup, off_map_limit))
#define OKE_SIZE (12u + (uint32_t)sizeof(OkeDataBase))

static void put32(uint8_t **p, uint32_t v)
{
    (*p)[0] = (uint8_t)v;
    (*p)[1] = (uint8_t)(v >> 8);
    (*p)[2] = (uint8_t)(v >> 16);
    (*p)[3] = (uint8_t)(v >> 24);
    *p += 4;
}

static uint32_t get32(const uint8_t **p)
{
    uint32_t v = (uint32_t)(*p)[0] | (uint32_t)(*p)[1] << 8 | (uint32_t)(*p)[2] << 16 | (uint32_t)(*p)[3] << 24;
    *p += 4;
    return v;
}

static void putbytes(uint8_t **p, const void *src, size_t n)
{
    memcpy(*p, src, n);
    *p += n;
}

/* Version 2's tail: the seconds kept, each OKE's 300 seconds, the camera words. */
static size_t extra_size(int count)
{
    return 4u + (size_t)count * REPLAY_SECONDS * 12u + REPLAY_CAMERA_SLOTS * 4u;
}

static void put16(uint8_t **p, uint16_t v)
{
    (*p)[0] = (uint8_t)v;
    (*p)[1] = (uint8_t)(v >> 8);
    *p += 2;
}

static uint16_t get16(const uint8_t **p)
{
    uint16_t v = (uint16_t)((*p)[0] | (*p)[1] << 8);
    *p += 2;
    return v;
}

size_t replay_file_size(const Replay *r)
{
    return HEADER_SIZE + OKE_SIZE * (size_t)r->count + 12u * (size_t)r->steps + extra_size(r->count);
}

void replay_to_file(const Replay *r, uint8_t *out)
{
    uint8_t *p = out;
    char magic[16] = FILE_MAGIC;
    putbytes(&p, magic, 16);
    put32(&p, FILE_VERSION);
    putbytes(&p, r->build, 48);
    put32(&p, (uint32_t)sizeof(BattleSetup));
    put32(&p, (uint32_t)r->count);
    put32(&p, r->seed);
    put32(&p, float_bits(r->gravity));
    put32(&p, (uint32_t)r->result);
    put32(&p, float_bits(r->end_time));
    put32(&p, r->end_hash);
    put32(&p, (uint32_t)r->steps);
    putbytes(&p, &r->setup, sizeof r->setup); /* the port's own struct, same build */
    for (int i = 0; i < r->count; i++) {
        put32(&p, (uint32_t)r->side[i]);
        put32(&p, (uint32_t)r->member[i]);
        put32(&p, (uint32_t)r->spot[i]);
        putbytes(&p, &r->rec[i], sizeof r->rec[i]);
    }
    for (int i = 0; i < r->steps; i++) {
        const ReplayStep *st = &r->step[i];
        put32(&p, float_bits(st->dt));
        put32(&p, st->buttons);
        *p++ = st->lx;
        *p++ = st->ly;
        *p++ = 0;
        *p++ = 0;
    }
    put32(&p, (uint32_t)r->seconds);
    for (int i = 0; i < r->count; i++)
        for (int t = 0; t < REPLAY_SECONDS; t++) {
            const ReplaySecond *c = &r->sec[i][t];
            put16(&p, c->flags);
            for (int k = 0; k < 3; k++)
                put16(&p, (uint16_t)c->pos[k]);
            for (int k = 0; k < 2; k++)
                put16(&p, (uint16_t)c->rot[k]);
        }
    for (int t = 0; t < REPLAY_CAMERA_SLOTS; t++)
        put32(&p, r->camera[t]);
}

static float bits_float(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

bool replay_from_file(Replay *r, const uint8_t *data, size_t size)
{
    memset(r, 0, sizeof *r);
    if (size < HEADER_BASE || memcmp(data, FILE_MAGIC, 16))
        return false;
    const uint8_t *p = data + 16;
    uint32_t version = get32(&p);
    if (version < 1u || version > FILE_VERSION)
        return false;
    memcpy(r->build, p, 48);
    r->build[47] = 0;
    p += 48;
    uint32_t setup_size = get32(&p);
    if (setup_size != sizeof(BattleSetup) && setup_size != OLD_SETUP_SIZE && setup_size != OLD_SETUP_SIZE2 &&
        setup_size != OLD_SETUP_SIZE3 && setup_size != OLD_SETUP_SIZE4 &&
        setup_size != OLD_SETUP_SIZE5)
        return false;
    size_t header = HEADER_BASE + setup_size;
    uint32_t count = get32(&p);
    r->seed = get32(&p);
    r->gravity = bits_float(get32(&p));
    r->result = (int)get32(&p);
    r->end_time = bits_float(get32(&p));
    r->end_hash = get32(&p);
    uint32_t steps = get32(&p);
    if (count < 2 || count > MAX_OKES || steps > (1u << 24) ||
        size != header + OKE_SIZE * count + 12u * (size_t)steps + (version >= 2u ? extra_size((int)count) : 0u))
        return false;
    memset(&r->setup, 0, sizeof r->setup);
    memcpy(&r->setup, p, setup_size);
    p += setup_size;
    r->count = (int)count;
    for (uint32_t i = 0; i < count; i++) {
        r->side[i] = (int)get32(&p);
        r->member[i] = (int)get32(&p);
        r->spot[i] = (int)get32(&p);
        if (r->side[i] < 0 || r->side[i] > 1 || r->member[i] < 0 || r->member[i] >= SETUP_TEAM_MAX)
            return false;
        memcpy(&r->rec[i], p, sizeof r->rec[i]);
        p += sizeof r->rec[i];
    }
    r->step = steps ? SDL_malloc(sizeof *r->step * steps) : NULL;
    if (steps && !r->step)
        return false;
    r->steps = r->cap = (int)steps;
    for (uint32_t i = 0; i < steps; i++) {
        ReplayStep *st = &r->step[i];
        st->dt = bits_float(get32(&p));
        st->buttons = get32(&p);
        st->lx = p[0];
        st->ly = p[1];
        p += 4;
    }
    if (version >= 2u) {
        uint32_t secs = get32(&p);
        r->seconds = secs > REPLAY_SECONDS ? REPLAY_SECONDS : (int)secs;
        for (uint32_t i = 0; i < count; i++)
            for (int t = 0; t < REPLAY_SECONDS; t++) {
                ReplaySecond *c = &r->sec[i][t];
                c->flags = get16(&p);
                for (int k = 0; k < 3; k++)
                    c->pos[k] = (int16_t)get16(&p);
                for (int k = 0; k < 2; k++)
                    c->rot[k] = (int16_t)get16(&p);
            }
        for (int t = 0; t < REPLAY_CAMERA_SLOTS; t++)
            r->camera[t] = get32(&p);
    }
    r->valid = true;
    return true;
}

void replay_free(Replay *r) { free_steps(r); }

void replay_oke_name(const Replay *r, int i, char *out, size_t n)
{
    if (!n)
        return;
    out[0] = 0;
    if (i < 0 || i >= r->count)
        return;
    const char *name = (const char *)r->rec[i].header + 4;
    size_t len = strnlen(name, 0x1C);
    if (len >= n)
        len = n - 1;
    size_t k = 0;
    for (size_t j = 0; j < len; j++) /* the presets fill unused bytes with 0xCD/0xFF */
        if ((uint8_t)name[j] >= 0x20 && (uint8_t)name[j] < 0x7F)
            out[k++] = name[j];
    out[k] = 0;
}

void replay_set_last(const Replay *r)
{
    if (r == &g_last)
        return;
    free_steps(&g_last);
    g_last = *r;
    g_last.step = NULL;
    g_last.steps = g_last.cap = 0;
    if (r->steps > 0) {
        g_last.step = SDL_malloc(sizeof *g_last.step * (size_t)r->steps);
        if (!g_last.step) {
            g_last.valid = false;
            return;
        }
        memcpy(g_last.step, r->step, sizeof *g_last.step * (size_t)r->steps);
        g_last.steps = g_last.cap = r->steps;
    }
}
