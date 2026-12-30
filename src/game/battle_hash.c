/* See battle_hash.h. */
#include "battle_hash.h"

#include <stddef.h>
#include <string.h>

#define FNV_OFFSET 0xCBF29CE484222325ull
#define FNV_PRIME 0x100000001B3ull

static uint64_t mix(uint64_t h, const void *p, size_t n)
{
    const uint8_t *c = p;
    for (size_t i = 0; i < n; i++)
        h = (h ^ c[i]) * FNV_PRIME;
    return h;
}

/* bytes [from, to) of a struct */
#define RANGE(h, s, T, from, to) \
    mix(h, (const uint8_t *)(s) + offsetof(T, from), offsetof(T, to) - offsetof(T, from))

/* a program's counters, without its pointer into the OKE's software block */
static uint64_t program(uint64_t h, const PgChipProgram *p)
{
    return mix(h, (const uint8_t *)p + offsetof(PgChipProgram, width),
               sizeof(PgChipProgram) - offsetof(PgChipProgram, width));
}

static uint64_t oke(uint64_t h, const Oke *o)
{
    h = RANGE(h, o, Oke, side, rec);
    h = mix(h, &o->vm.speed, sizeof o->vm.speed);
    h = mix(h, &o->vm.accum, sizeof o->vm.accum);
    h = mix(h, &o->vm.current, sizeof o->vm.current);
    h = mix(h, &o->vm.depth, sizeof o->vm.depth);
    for (int p = 0; p < PGCHIP_PROGRAM_MAX; p++)
        h = program(h, &o->vm.prog[p]);
    for (int p = 0; p < PGCHIP_STACK_MAX; p++)
        h = program(h, &o->vm.stack[p]);
    h = RANGE(h, o, Oke, x, motion);
    OkeMotion m = o->motion;
    m.s = NULL;
    m.ground_fn = NULL;
    m.normal_fn = NULL;
    m.ground_ctx = NULL;
    /* not what follows from walk on: OKE EDIT's, a battle never reads them */
    h = mix(h, &m, offsetof(OkeMotion, walk));
    h = mix(h, (const uint8_t *)o + offsetof(Oke, motion) + sizeof(OkeMotion),
            sizeof(Oke) - offsetof(Oke, motion) - sizeof(OkeMotion));
    return h;
}

uint64_t battle_state_hash(const Battle *b)
{
    uint64_t h = FNV_OFFSET;
    for (int i = 0; i < MAX_OKES; i++)
        h = oke(h, &b->oke[i]);
    h = RANGE(h, b, Battle, count, history);
    h = mix(h, (const uint8_t *)b + offsetof(Battle, pad_buttons), sizeof(Battle) - offsetof(Battle, pad_buttons));
    return h;
}
