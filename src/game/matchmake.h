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
 * mode 6, battle-stopped notice). */
void matchmake_battle_over(bool completed);

/* Network Play (the host runs Matchmaking, the other PCs follow; only the room's two
 * teams can be entered). begin / end keep the save's cards aside and put them back. */
#include <stddef.h>
void matchmake_net_begin(bool host);
void matchmake_net_end(void);
bool matchmake_net_on(void);
/* Host: the screen (small, changes with the cursors) and the card block (big, changes
 * when a card does) into out (at most max bytes); the size, 0 if too small. Client:
 * applies them (the cards first), and steps the screen's fades. */
size_t matchmake_net_fill(void *out, size_t max);
size_t matchmake_net_fill_cards(void *out, size_t max);
void matchmake_net_apply(const void *data, size_t size);
void matchmake_net_apply_cards(const void *data, size_t size);
void matchmake_net_tick(float dt);

/* The whole screen: background, title bands, windows, help line. */
void matchmake_draw(void);

#endif
