/* Matchmaking (Battle > Matchmaking): CMatchMakeFlow / CMatchMakeMngr, the offline
 * tournament and league organiser. Match Cards, their rules, the teams entered, the
 * match chart and the card's name. See docs/matchmaking.md for every screen, where it
 * comes from in the EBOOT, and what isn't ported yet (the memory stick transfer and
 * Start Match's progress screens and battles).
 *
 * The cards live in the Battle Mode save block (savedata.h), so they are saved with
 * the Battle Data. */
#ifndef GAME_MATCHMAKE_H
#define GAME_MATCHMAKE_H

/* CMatchMakeMngr::Initialize (FUN_089516cc): the top menu, mode 2. */
void matchmake_open(void);

/* One step: 1 while the screens run, 0 once the player backs out of the top menu. */
int matchmake_update(float dt);

/* The whole screen: background, title bands, windows, help line. */
void matchmake_draw(void);

#endif
