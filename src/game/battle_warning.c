/* CIndicatorWarning's lists and sounds: see battle_warning.h. */
#include "battle_warning.h"

#include <string.h>

void battle_warning_reset(BattleWarning *w)
{
    memset(w, 0, sizeof *w);
}

int battle_warning_short_row(const WarnShort *s)
{
    if (s->kind == 0)
        return s->value;
    if (s->kind == 1)
        return s->value + 5;
    return 10;
}

/* FUN_089128dc: one short warning's step. The new one (state 1) plays its sound
 * (FUN_08911b98) and is shown for 0.25 s, hidden 0.15 s, shown 1.5 s, then fades
 * out by 4 a second. */
static void short_step(BattleWarning *w, WarnShort *s, int oke, int watch, bool off, float dt, void (*play)(int))
{
    switch (s->state) {
    case 1:
        /* FUN_08911b98: the watched OKE's, warnings on, 0.2 s since the last */
        if (oke == watch && !off && w->short_sound_t >= 0.2f) {
            if (play)
                play(20 + (s->kind >= 0 && s->kind <= 2 ? s->kind : 2)); /* 0x08bf480c */
            w->short_sound_t = 0.0f;
        }
        s->state = 2;
        /* fall through */
    case 2:
        s->t += dt;
        if (s->t >= 0.25f) {
            s->alpha = 0.0f;
            s->t = 0.0f;
            s->state = 3;
        }
        break;
    case 3:
        s->t += dt;
        if (s->t >= 0.15f) {
            s->alpha = 1.0f;
            s->t = 0.0f;
            s->state = 4;
        }
        break;
    case 4:
        s->t += dt;
        if (s->t >= 1.5f) {
            s->t = 0.0f;
            s->state = 5;
        }
        break;
    case 5:
        s->t += dt;
        if (s->t < 0.25f) {
            float a = 1.0f - s->t * 4.0f;
            s->alpha = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
        } else {
            s->alpha = 0.0f;
            s->state = 6;
        }
        break;
    default:
        break;
    }
}

/* RegistShortWarning (FUN_08912278): with 5 already, the oldest goes; the new one
 * starts shown (alpha 1) at the end. */
static void short_add(BattleWarning *w, int oke, int kind, int value)
{
    WarnShort *l = w->shorts[oke];
    if (w->n_short[oke] > 4) {
        memmove(&l[0], &l[1], sizeof l[0] * (size_t)(w->n_short[oke] - 1));
        w->n_short[oke]--;
    }
    l[w->n_short[oke]++] = (WarnShort){1, kind, value, 0.0f, 1.0f};
}

/* FUN_0883ccd4 / FUN_0883cd0c: the first slot with a new report, taken; -1 none.
 * Reports come as counts (several before one is taken count once, as the game's
 * flag stays 1). */
static int take_report(const int *count, int *seen)
{
    for (int i = 0; i < 5; i++)
        if (count[i] != seen[i]) {
            seen[i] = count[i];
            return i;
        }
    return -1;
}

/* RegisterEternalWarning (FUN_089124e0) / Unregister (FUN_089126a0). */
static void eternal_set(BattleWarning *w, int oke, int type, bool on)
{
    WarnEternal *l = w->eternal[oke];
    int n = w->n_eternal[oke], i = 0;
    while (i < n && l[i].type != type)
        i++;
    if (on && i == n && n < WARN_ETERNAL_KINDS)
        l[w->n_eternal[oke]++] = (WarnEternal){type, 0.0f, 0.0f};
    else if (!on && i < n) {
        memmove(&l[i], &l[i + 1], sizeof l[0] * (size_t)(n - i - 1));
        w->n_eternal[oke]--;
    }
}

/* FUN_08912ba4: the pulse, a 1.5 s loop: in over 0.25 s, out over the last 0.25. */
static void eternal_step(WarnEternal *e, float dt)
{
    e->t += dt;
    if (e->t >= 1.5f)
        e->t -= 1.5f;
    if (e->t < 0.25f)
        e->alpha = e->t * 4.0f;
    else if (e->t > 1.25f)
        e->alpha = 1.0f - (e->t - 1.25f) * 4.0f;
    else
        e->alpha = 1.0f;
}

void battle_warning_update(BattleWarning *w, const Battle *b, int watch, bool off, float dt, void (*play)(int se))
{
    int count = b->count < WARN_OKES ? b->count : WARN_OKES;
    /* FUN_08911988: step every short warning, drop the finished ones (state 0 / 6),
     * then take each OKE's new reports: a part on its own (kind 2), then up to 5
     * empty and up to 5 broken weapons, all registered as kind 0. */
    for (int k = 0; k < WARN_OKES; k++) {
        int n = 0;
        for (int i = 0; i < w->n_short[k]; i++) {
            WarnShort *s = &w->shorts[k][i];
            short_step(w, s, k, watch, off, dt, play);
            if (s->state != 0 && s->state != 6)
                w->shorts[k][n++] = *s;
        }
        w->n_short[k] = n;
    }
    for (int k = 0; k < count; k++) {
        const Oke *o = &b->oke[k];
        bool shield = o->ev_shield != w->seen_shield[k]; /* FUN_0883cd44: read and cleared */
        w->seen_shield[k] = o->ev_shield;
        if (shield)
            short_add(w, k, 2, 0);
        for (int i = 0, slot; i < 5 && (slot = take_report(o->ev_empty, w->seen_empty[k])) >= 0; i++)
            short_add(w, k, 0, slot);
        for (int i = 0, slot; i < 5 && (slot = take_report(o->ev_broken, w->seen_broken[k])) >= 0; i++)
            short_add(w, k, 0, slot);
    }
    /* FUN_08912c44: the sound clocks, the pulses, then each OKE's conditions in the
     * game's order; the watched OKE's last true one picks the sound, while it
     * hasn't blown up (+0xb6a8). */
    w->eternal_sound_t += dt;
    w->short_sound_t += dt;
    for (int k = 0; k < WARN_OKES; k++)
        for (int i = 0; i < w->n_eternal[k]; i++)
            eternal_step(&w->eternal[k][i], dt);
    int se = -1;
    for (int k = 0; k < count; k++) {
        const Oke *o = &b->oke[k];
        bool mine = !o->wrecked && k == watch;
        float energy = o->energy_max > 0.0f ? o->energy / o->energy_max : 1.0f;
        float heat = o->heat_max > 0 ? (float)o->heat / (float)o->heat_max : 0.0f;
        float hp = o->hp_max > 0 ? (float)o->hp / (float)o->hp_max : 1.0f;
        bool cond[4] = {o->out_time > 0.0f, heat > 1.0f, energy < 0.05f, hp < 0.2f};
        static const int order[4] = {WARN_ENERGY_EMPTY, WARN_OVER_HEAT, WARN_DAMAGE_LIMIT, WARN_OUT_OF_FIELD};
        static const int sound[4] = {26, 23, 24, 25}; /* 0x08bf4824, 4818, 481c, 4820 by type */
        for (int i = 0; i < 4; i++) {
            int t = order[i];
            eternal_set(w, k, t, cond[t]);
            if (cond[t] && mine)
                se = sound[t];
        }
    }
    /* FUN_08911d08: warnings on and 1.5 s since the last */
    if (se >= 0 && !off && w->eternal_sound_t >= 1.5f) {
        if (play)
            play(se);
        w->eternal_sound_t = 0.0f;
    }
}
