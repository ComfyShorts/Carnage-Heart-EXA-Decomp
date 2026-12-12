/* Matchmaking (Battle > Matchmaking): CMatchMakeFlow / CMatchMakeMngr, the offline
 * tournament and league organiser. Match Cards, their rules, the teams entered, the
 * match chart, the card's name, and Start Match (its progress screens; the battles
 * are built by battle_menu.c from match_progress.c). See docs/matchmaking.md for every
 * screen, where it comes from in the EBOOT, and what isn't ported yet.
 *
 * The cards live in the Battle Mode save block (savedata.h), so they are saved with
 * the Battle Data. */
#ifndef GAME_MATCHMAKE_H
#define GAME_MATCHMAKE_H

/* CMatchMakeMngr::Initialize (FUN_089516cc): the top menu, mode 2. */
void matchmake_open(void);

#include <stdbool.h>

/* One step: 1 while the screens run, 0 once the player backs out of the top menu,
 * 2 when Start Match's next battle should start (match_progress_battle). */
int matchmake_update(float dt);

/* The match's battle is over (CMatchMakeFlow modes 5 -> 7): completed, back to the
 * chart or table with the next battle; else stopped from the battle menu (progress
 * mode 6, "Battle stopped."). */
void matchmake_battle_over(bool completed);

/* The whole screen: background, title bands, windows, help line. */
void matchmake_draw(void);

#endif
