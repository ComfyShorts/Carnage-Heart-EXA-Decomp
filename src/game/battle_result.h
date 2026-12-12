/* The result screen after a battle: CBattleSceneMngr's mode 2 (entered from mode 10,
 * FUN_0887a9c0; drawn by FUN_08878160 in modes 2-5, 8, 0xC-0xE, so also under the
 * Replay Menu, the Save Replay Data screen and the camera editor).
 *
 * The menus' background, three bands (rs_obi_red at the top, rs_obi_blue across the
 * middle, rs_obi_gray at the bottom), each team's OKE cards in a centred row (the
 * enemy at the top, yours under the middle band) with their durability bar and BROKEN
 * on the wrecks, each team's emblem and name (or the ENEMY / FRIEND labels in a Test
 * Program), the durability average line and WINNER / LOSER / DRAW. */
#ifndef GAME_BATTLE_RESULT_H
#define GAME_BATTLE_RESULT_H

#include <stdbool.h>

struct Battle;
struct BattleSetup;

/* FUN_0887b06c: keeps each OKE's durability and the outcome as the battle ended. */
void battle_result_capture(const struct Battle *b, const struct BattleSetup *setup);
/* Matchmaking: the two sides' ratings before and after the battle (FUN_0887b758). */
void battle_result_set_ratings(const int before[2], const int after[2]);
/* Square on a Matchmaking battle's result (FUN_0887d654: +0x2b0 ^= 1): the
 * ratings in place of the durability averages, or back. False when there are none. */
bool battle_result_toggle_rating(void);
/* Mode 2's entry: the window slides in from the left (1/12 s). */
void battle_result_open(void);
void battle_result_update(float dt);
/* The panels (battle.c draws the key guide and the Replay Menu over them). */
void battle_result_draw(void);

#endif
