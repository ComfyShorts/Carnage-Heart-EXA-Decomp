#include "replay.h"

#include <string.h>

#include <SDL3/SDL.h>

/* g_rec is the battle being recorded, g_last the last one that was (Start Replay's).
 * A battle replaying records nothing. */
static Replay g_rec, g_last;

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
}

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
#define FILE_VERSION 1u
#define HEADER_SIZE (16u + 4u + 48u + 4u * 8u + (uint32_t)sizeof(BattleSetup))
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

size_t replay_file_size(const Replay *r)
{
    return HEADER_SIZE + OKE_SIZE * (size_t)r->count + 12u * (size_t)r->steps;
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
    if (size < HEADER_SIZE || memcmp(data, FILE_MAGIC, 16))
        return false;
    const uint8_t *p = data + 16;
    if (get32(&p) != FILE_VERSION)
        return false;
    memcpy(r->build, p, 48);
    r->build[47] = 0;
    p += 48;
    if (get32(&p) != sizeof(BattleSetup))
        return false;
    uint32_t count = get32(&p);
    r->seed = get32(&p);
    r->gravity = bits_float(get32(&p));
    r->result = (int)get32(&p);
    r->end_time = bits_float(get32(&p));
    r->end_hash = get32(&p);
    uint32_t steps = get32(&p);
    if (count < 2 || count > MAX_OKES || steps > (1u << 24) ||
        size != HEADER_SIZE + OKE_SIZE * count + 12u * (size_t)steps)
        return false;
    memcpy(&r->setup, p, sizeof r->setup);
    p += sizeof r->setup;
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
