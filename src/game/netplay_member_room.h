/* Network Play's Member Recruitment room: the screen 2-6 players share to make two
 * teams together (CNetPlayRecruitMemberParentMngr for the host, ...ChildMngr for the
 * others, net_play_recruit_member_*_mngr.cpp), on the port's network layer.
 *
 *   host  init FUN_089b5430, begin FUN_089b0c18, update FUN_089b0e04 (menu
 *         FUN_089b269c, Register Member FUN_089b27b4, formation FUN_089b2964, OKE
 *         card list FUN_089b6230, waiting FUN_089b29b4, entering FUN_089b2e54),
 *         items FUN_089b37c8, help FUN_089b6a1c.., key guide FUN_089b6694.
 *   CNetPlayRecruitMemberEditParent (FUN_089a0364, 0xF2 x 0x7A at (0xC6, 0x1E)): the
 *         two teams' slots (CNetPlayRecruitMemberOkeParentWnd, 0x30 square, FUN_089acf50;
 *         the register check FUN_089ae70c, the remove check FUN_089aeb9c), their
 *         formation grids (...OkeChildWnd) and every player's cursor (...OkeCursor).
 *   the players' window (FUN_089b7f04, y 0xA3): a plate per player, 0x9D x 0x17,
 *         three a row (FUN_089b81bc), bf_tra_cap* in the player's colour
 *         (FUN_089b9ce0), the name, the team lamps (FUN_089b9868).
 *
 * Team A (string 0x70, the code's team 1) is the upper row, Team B (0x71, team 0)
 * the lower; each has three slots. Any player puts one of their OKE cards in a free
 * slot (the game's team rules apply), may take it out, and moves it on the team's
 * formation grid. Once everybody has entered registration the game moves to the
 * host's battle menu: that is the next step of the port (PR 6), so for now the room
 * says so and goes back to its menu. See docs/network-play.md section 3.3. */
#ifndef GAME_NETPLAY_MEMBER_ROOM_H
#define GAME_NETPLAY_MEMBER_ROOM_H

#include <stdbool.h>

#include "netplay_net.h"
#include "savedata.h"

void member_room_start(SaveKind kind);
void member_room_event(const NetEvent *ev);
/* One frame. 0 once the player has left the room (the caller ends the session), 2
 * once everybody has entered and the game starts (the Battle screen, netplay_battle.c). */
int member_room_update(float dt);

void member_room_draw(void);
const char *member_room_title(void);
const char *member_room_help(int *kind);
const char *member_room_guide(void);

/* The register check (FUN_089ae70c) of `card` into slot `m` of team `team` (0 Team B,
 * 1 Team A) for player `player`, against the room as it stands: -1 it may, else the
 * game's code (0 another player's slot, 4 a blank card, 5 the team would be too
 * heavy, 6 a second manual OKE of the player's in the team, 7 the OKE is overloaded,
 * 9 the player has entered registration). Exposed for the test. */
int member_room_check(int player, int team, int m, const OkeDataBase *card);

/* For the test, without a room: empty every slot, then register as the host would
 * (member_room_check, then the OKE goes to NET_CARD(team, m) and NET_TEAM(team)).
 * Returns -1 or the refusal code. */
void member_room_reset(void);
int member_room_register(int player, int team, int m, const OkeDataBase *card);

enum {
    MEMBER_MSG_SET = 0x0601,    /* -> host: team, slot, an OkeDataBase */
    MEMBER_MSG_CLEAR = 0x0602,  /* -> host: team, slot */
    MEMBER_MSG_SPOT = 0x0603,   /* -> host: team, slot, formation spot */
    MEMBER_MSG_RESULT = 0x0604, /* host ->: the check's code for the last request */
    MEMBER_MSG_STATE = 0x0605,  /* host -> all: the six slots */
    MEMBER_MSG_CURSOR = 0x0606, /* -> all: the sender's cursor (team, slot, on) */
    MEMBER_MSG_ENTRY = 0x0607,  /* -> all: 1 entered registration, 0 cancelled */
    MEMBER_MSG_START = 0x0608,  /* host -> all: everybody has entered */
    MEMBER_MSG_READY = 0x0609,  /* -> host: got the start */
};

#endif
