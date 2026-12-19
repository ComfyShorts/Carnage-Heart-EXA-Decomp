/* CIndicatorWarning (warning.cpp in the game): the battle HUD's warning messages
 * about the watched OKE, ported from:
 *   ctor FUN_089115c4, init FUN_08911734, SetTargetOke FUN_089117f4,
 *   update FUN_08911930 -> FUN_08911988 (short list) + FUN_08912c44 (eternal list),
 *   draw FUN_08911b4c -> FUN_08911e60 (short) + FUN_08912058 (eternal).
 *
 * Two lists per OKE (6 slots):
 *   - Short warnings, from the OKE's event record (Oke.ev_*): rows of bs_mtxt0
 *     (64 x 12: "WPN n NoAMO" 0-4, "WPN n DMG" 5-9, "SHLD DMG" 10). Each blinks in
 *     (0.25 s shown, 0.15 s hidden), stays 1.5 s and fades out in 0.25 s; at most 5,
 *     the oldest goes first. The game registers a broken weapon with the same kind as
 *     an empty one (FUN_08911988 passes 0 for both), so it shows "WPN n NoAMO" too:
 *     the port keeps that.
 *   - Eternal warnings, while a condition holds: rows of bs_jtxt0 (160 x 10:
 *     OUT OF FIELD 0, OVER HEAT 1, ENERGY EMPTY 2, DAMAGE LIMIT 3), pulsing on a 1.5 s
 *     loop.
 * Sounds: a short warning's sound (SE 20 + kind) when it starts, at most every 0.2 s;
 * the eternal sound of the watched OKE's last true condition (SE 23 heat, 24 energy,
 * 25 HP, 26 out of field) at most every 1.5 s. Only for the watched OKE.
 * Nothing shows or sounds while the battle menu's Abnormal Status Warning (display
 * word 6) is 1 (off). */
#ifndef GAME_BATTLE_WARNING_H
#define GAME_BATTLE_WARNING_H

#include <stdbool.h>

#include "battle_sim.h"

#define WARN_OKES 6
#define WARN_SHORT_MAX 5
#define WARN_ETERNAL_KINDS 4

enum { WARN_OUT_OF_FIELD = 0, WARN_OVER_HEAT = 1, WARN_ENERGY_EMPTY = 2, WARN_DAMAGE_LIMIT = 3 };

typedef struct {
    int state; /* 1 new, 2 shown, 3 hidden, 4 shown, 5 fading, 6 done */
    int kind;  /* 0 empty (and broken), 1 broken (unused by the game), 2 part */
    int value; /* the weapon slot */
    float t, alpha;
} WarnShort;

typedef struct {
    int type;
    float t, alpha;
} WarnEternal;

typedef struct {
    WarnShort shorts[WARN_OKES][WARN_SHORT_MAX];
    int n_short[WARN_OKES];
    WarnEternal eternal[WARN_OKES][WARN_ETERNAL_KINDS];
    int n_eternal[WARN_OKES];
    float short_sound_t, eternal_sound_t; /* +0x20 / +0x24 */
    /* the OKEs' report counts already taken (Oke.ev_*) */
    int seen_empty[WARN_OKES][5], seen_broken[WARN_OKES][5], seen_shield[WARN_OKES];
} BattleWarning;

void battle_warning_reset(BattleWarning *w);

/* One update (FUN_08911930) of dt seconds: events taken from every OKE of b, the
 * watched OKE `watch` gets the sounds. b isn't changed. `off` is display word 6 == 1. Calls play(se)
 * for each sound (may be NULL). */
void battle_warning_update(BattleWarning *w, const Battle *b, int watch, bool off, float dt, void (*play)(int se));

/* The bs_mtxt0 row of a short warning (FUN_089127e0). */
int battle_warning_short_row(const WarnShort *s);

#endif
