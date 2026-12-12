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
#include <stdint.h>

enum {
    NETBATTLE_MSG_UI = 0x0701,  /* host -> all: the Battle screen's state block */
    NETBATTLE_MSG_END = 0x0702, /* host -> all: the host ended Network Play */
    NETBATTLE_MSG_ASK = 0x0703, /* client -> host: send the state again */
    NETBATTLE_MSG_START = 0x0704, /* host -> all: a battle starts (its BattleSetup) */
    NETBATTLE_MSG_PAD = 0x0705,   /* all -> all, unreliable: a NetPadPacket (lockstep) */
    NETBATTLE_MSG_HASH = 0x0706,  /* all -> all: battle frame u32 + state hash u64 */
    NETBATTLE_MSG_MATCH = 0x0707, /* host -> all: Matchmaking's screen (matchmake.c) */
    NETBATTLE_MSG_MATCH_CARDS = 0x0708, /* host -> all: Matchmaking's card block */
};

#define NETBATTLE_START_MAX 4096

#define NETBATTLE_UI_MAX 512
#define NETBATTLE_MATCH_MAX 16384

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
/* The same for Matchmaking's blocks (part 0 the screen, 1 the card block; up to
 * NETBATTLE_MATCH_MAX bytes), each sent only when it changed; take returns the size,
 * 0 when none is new. */
void netplay_battle_send_match(int part, const void *state, size_t size);
size_t netplay_battle_take_match(int part, void *state, size_t max);

/* A notice the game shows now, or NULL: a player left (0xB1, Network Play goes on),
 * the host left (0x0B), everybody else left (0x0D) or the host ended it (0x06). With
 * *ends set, Network Play is over once the notice is closed. Taking it clears it. */
const char *netplay_battle_take_notice(bool *ends);
/* Whether a notice waits (not taken), and whether it ends Network Play. */
bool netplay_battle_notice_pending(bool *ends);

/* Host: "End network play and return to Title Screen?" was answered yes: the others
 * are told. */
void netplay_battle_end_play(void);
/* Network battles (PR 7a). Host: the battle to start, sent to everybody. Client: the
 * host's newest start not taken yet (false when none). */
void netplay_battle_send_start(const void *setup, size_t size);
bool netplay_battle_take_start(void *setup, size_t size);
/* The lockstep's packets (netplay_lockstep.h's send callback) and the desync check's
 * hashes go to everybody; what arrives is handed to the lockstep. */
void netplay_battle_send_pad(const void *data, size_t size, void *user);
void netplay_battle_send_hash(uint32_t frame, uint64_t hash);
/* This PC's room slot (its lockstep port). */
int netplay_battle_slot(void);
/* The mask of room slots in use. */
unsigned netplay_battle_slots(void);

/* Leaves the session. */
void netplay_battle_close(void);

#endif
