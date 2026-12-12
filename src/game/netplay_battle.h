/* Network Play after the room: the session while every PC is on the Battle screen
 * (CNetPlayGameFlow, FUN_0897ccac, and the UI synchronisers of the Battle flow,
 * CNetPlayUiSynchronizerModeParent FUN_089d5174 / ModeChild FUN_089d497c).
 *
 * What the game does (docs/network-play.md section 3.4): CNetPlayGameFlow opens the
 * ordinary Battle screen (CBattleSelectFlow) on every PC. The host drives it; a
 * client's own buttons read as released (the NetPlayChildController, FUN_08974e20)
 * and its screens make the changes the host's make, which the host sends (message
 * 0x44C: where it is, the old and the new mode, a block of values).
 *
 * The port's synchroniser: the host's Battle screen hands its state (a block the
 * screen defines, battle_menu.c) to netplay_battle_send_ui whenever it changes; a
 * client takes the latest with netplay_battle_take_ui and applies it. This module
 * also runs the session (netplay_poll) and turns players leaving into the game's
 * notices. */
#ifndef GAME_NETPLAY_BATTLE_H
#define GAME_NETPLAY_BATTLE_H

#include <stdbool.h>
#include <stddef.h>

enum {
    NETBATTLE_MSG_UI = 0x0701,  /* host -> all: the Battle screen's state block */
    NETBATTLE_MSG_END = 0x0702, /* host -> all: the host ended Network Play */
    NETBATTLE_MSG_ASK = 0x0703, /* client -> host: send the state again */
};

#define NETBATTLE_UI_MAX 512

/* After the lobby handed over (netplay_lobby_update returned 2). */
void netplay_battle_begin(void);
/* Network Play is going on (between begin and close). */
bool netplay_battle_active(void);
bool netplay_battle_host(void);

/* Runs the session; call every frame while active. */
void netplay_battle_update(void);

/* Host: the screen's state now; sent when it differs from the last one sent (or a
 * client asked again). */
void netplay_battle_send_ui(const void *state, size_t size);
/* Client: copies the newest state from the host not taken yet; false when none. */
bool netplay_battle_take_ui(void *state, size_t size);

/* A notice the game shows now, or NULL: a player left (0xB1, Network Play goes on),
 * the host left (0x0B), everybody else left (0x0D) or the host ended it (0x06). With
 * *ends set, Network Play is over once the notice is closed. Taking it clears it. */
const char *netplay_battle_take_notice(bool *ends);

/* Host: "End network play and return to Title Screen?" was answered yes: the others
 * are told. */
void netplay_battle_end_play(void);
/* Leaves the session. */
void netplay_battle_close(void);

#endif
