/* Network Play's lobby (CNetPlayFlow + CNetPlayLobbyMngr, net_play_lobby_mngr.cpp),
 * on the port's network layer (src/game/net/netplay_net.h).
 *
 *   CNetPlayString       FUN_089d3574: every text, ids 0..0xB8 (pointer table
 *                        0x08c83578), read from the user's EBOOT.elf.
 *   CNetPlayLobbyMngr    init FUN_08984cd0, begin modes FUN_08982xxx, update
 *                        FUN_08982104 (menu FUN_089839e8, room list FUN_08983b34,
 *                        notices FUN_08983ee4..FUN_089841e4).
 *   CNetPlayRecruitLobbyWnd  the room list: plates FUN_0898e654 (picture
 *                        FUN_0898e554, names FUN_0898e07c / FUN_0898e204), cursor
 *                        FUN_089907cc.
 *
 * What it does: the start-up notices, the lobby menu (Enter Room / Recruit Team /
 * Recruit Member), the Normal / High Speed Room choice, the room list with its join
 * question and refusals, End Wireless Play. A room made or entered shows the room's
 * plate and waits: the two rooms' own screens (Team / Member Recruitment) are the next
 * steps (docs/DESIGN.md, "Plan: the Network Play screens"). See docs/network-play.md
 * section 3.1 and docs/mod-features/network-play-pc.md. */
#ifndef GAME_NETPLAY_LOBBY_H
#define GAME_NETPLAY_LOBBY_H

#include <stdbool.h>

#include "savedata.h"

/* Opens the lobby with the save just loaded (`kind`: the kind of save). */
void netplay_lobby_start(SaveKind kind);

/* One frame. Returns 0 once the player has ended Network Play (back to the title), 2
 * when a room has started the game: the session stays up for netplay_battle.c. */
int netplay_lobby_update(float dt);

/* CNetPlayString::GetString: text `id` (0..0xB8), "" without the EBOOT. */
const char *netplay_string(int id);

/* The room plate's size for a room kind (FUN_0898dfe8 / FUN_0898dff0): 0xAE wide,
 * 0x2C + the name rows' height (FUN_0898e4f8) tall. For the tests. */
int netplay_plate_height(int kind);

#endif
