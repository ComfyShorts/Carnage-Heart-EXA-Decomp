/* The game's random numbers: one Mersenne Twister (MT19937) as the game runs it. The
 * system's own generator has its state at DAT_08ca4f4c (startup.c seeds it from the
 * clock); Matchmaking's Fixed Random Number Mode seeds a second one (DAT_08ca3f18)
 * from the Match Card's seed before each draw (match_progress.c). */
#ifndef GAME_GAME_RNG_H
#define GAME_GAME_RNG_H

#include <stdint.h>

typedef struct GameRng {
    uint32_t index;
    uint32_t mt[624];
} GameRng;

/* FUN_08b52254: the standard MT19937 seeding, then 624 draws to warm up. */
void game_rng_seed(GameRng *r, uint32_t seed);
/* FUN_08b469c0: the next number. */
uint32_t game_rng_next(GameRng *r);
/* The system's own generator (DAT_08ca4f4c); FUN_08b0474c draws from it. */
GameRng *game_rng_system(void);

#endif
