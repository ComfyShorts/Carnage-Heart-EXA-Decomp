/* Network Play's Team Recruitment room: the screen a host and one client share once
 * the client is in (CNetPlayRecruitTeamParentMngr for the host, ...ChildMngr for the
 * client, net_play_recruit_team_*_mngr.cpp), on the port's network layer.
 *
 *   host  init FUN_089caf2c, begin FUN_089c6e3c, update FUN_089c6fec (menu
 *         FUN_089c8684, team list FUN_089c87e8, waiting FUN_089c8a08, transfer
 *         FUN_089c8b4c / FUN_089c8c78, entering FUN_089c8e8c), items FUN_089c96dc,
 *         help FUN_089c99a4, key guide FUN_089cbc6c.
 *   client the same screens (team list FUN_089c24a8, items FUN_089c30xx, help
 *         FUN_089c33xx).
 *
 * What it does: the menu Register Team / Enter Registration, the team list (the
 * player's 16 teams, the team rule check), the two team cards (the host's at
 * (0xBE, 0x10), the client's at (0xBE, 0x79)), Enter Registration and its waiting,
 * the cancels, and the start once both have entered. The PSP then moves to the
 * host's battle menu: that is the next step of the port (PR 6), so for now the room
 * says so and goes back to its menu. See docs/network-play.md section 3.2. */
#ifndef GAME_NETPLAY_TEAM_ROOM_H
#define GAME_NETPLAY_TEAM_ROOM_H

#include <stdbool.h>

#include "netplay_net.h"
#include "savedata.h"

/* The room was made or entered (netplay_room() is a Team Recruitment room). */
void team_room_start(SaveKind kind);
/* A session event while in the room (the lobby polls and passes them on). */
void team_room_event(const NetEvent *ev);
/* One frame. 0 once the player has left the room (the caller ends the session), 2
 * once everybody has entered and the game starts (the Battle screen, netplay_battle.c). */
int team_room_update(float dt);

/* Drawing, inside the lobby's render node: the menu, the cards or the team list, the
 * questions; then the texts the lobby draws around them. */
void team_room_draw(void);
const char *team_room_title(void);   /* the third title, NULL none */
const char *team_room_help(int *kind); /* kind: UI_HELP_NORMAL / UI_HELP_ERROR */
const char *team_room_guide(void);   /* the key guide's text, NULL none */

/* Message types of the room (the port's own: the PSP's are its NET:: notes). */
enum {
    TEAM_MSG_TEAM = 0x0501,  /* the sender's registered team: a CExportTeamData file */
    TEAM_MSG_ENTRY = 0x0502, /* 1 byte: 1 entered registration, 0 cancelled */
    TEAM_MSG_START = 0x0503, /* host: both have entered, the game starts */
    TEAM_MSG_READY = 0x0504, /* client: got the start */
};

#endif
