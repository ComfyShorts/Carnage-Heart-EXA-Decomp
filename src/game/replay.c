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
