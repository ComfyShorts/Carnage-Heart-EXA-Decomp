/* A fingerprint of a battle's state, for the Network Play lockstep (docs/network-play.md):
 * two PCs that run the same battle with the same pads must get the same value after
 * every step. Port-only (the PSP game has no such check). */
#ifndef GAME_BATTLE_HASH_H
#define GAME_BATTLE_HASH_H

#include <stdint.h>

#include "battle_sim.h"

/* FNV-1a over everything battle_sim_step changes, skipping pointers (addresses differ
 * between processes) and the OKE records (they don't change in a battle). */
uint64_t battle_state_hash(const Battle *b);

#endif
