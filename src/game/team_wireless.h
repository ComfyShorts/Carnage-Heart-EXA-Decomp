/* Team Formation > Transfer Team Data > Wireless Connection (CTeamFormationMngr mode
 * 0xD, beginModeTeamDataWireless FUN_08ac204c): CNetModeMngr (ctor FUN_089d7540,
 * update FUN_089d7f8c), between PCs. Its two modes:
 *   0  the matching room (draw FUN_089d9d90): the player's card on the left, the
 *      others on this screen on the right; circle on one asks to send them a team;
 *   1  the exchange (FUN_089da3a0, sender FUN_089dab9c, receiver FUN_089dc21c): the
 *      sender picks a Team Card, the receiver installs it.
 * The network part is net/team_swap.c; docs/network-play.md section 5 has the trace. */
#ifndef GAME_TEAM_WIRELESS_H
#define GAME_TEAM_WIRELESS_H

#include <stdbool.h>

/* Joins the matching room. */
void team_wireless_open(void);
/* One step: true while the screen runs, false once the player has left. */
bool team_wireless_update(float dt);
/* The screen over Team Formation's background and title bands. */
void team_wireless_draw(void);
/* The help window's text (Team Formation draws the window). */
const char *team_wireless_help(void);

#endif
