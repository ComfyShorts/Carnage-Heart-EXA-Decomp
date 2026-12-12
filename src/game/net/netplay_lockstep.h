/* Network battles: input lockstep, as the game's CNetworkControllerCenter
 * (controller4net.cpp, FUN_088af9c0 .. FUN_088b1db8; docs/network-play.md section 4).
 *
 * Every PC runs the whole battle; only the pads travel. Each player port's pad for a
 * battle frame is stamped `delay` frames ahead and sent with the last 2 x delay + 1
 * frames (NetPadPacket, unreliable: a lost one is covered by the next). The battle
 * steps frame f only when every live port's pad for f is there (CanProgress
 * FUN_088afc70). A port that leaves is dropped: its pad reads as released from then
 * on.
 *
 * The module keeps the buffers and builds / reads the packets; sending goes through a
 * callback so the test can run it without a network. The port adds a desync check
 * (not in the game): each PC's battle hash every NETLOCK_HASH_EVERY frames is
 * compared with the others'. */
#ifndef GAME_NETPLAY_LOCKSTEP_H
#define GAME_NETPLAY_LOCKSTEP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NETLOCK_PORTS 6
#define NETLOCK_HASH_EVERY 30

/* The two flags each frame's entry carries (the game's entry bytes +4 / +5,
 * FUN_088b16ac; read by FUN_088b1404): START's pause (CNetworkControllerCenter +0x20,
 * FUN_088b00b8, from FUN_08863fc4) and SELECT's battle menu (+0x24, FUN_088b00c0, from
 * FUN_088620b8). A battle frame where any port has one set doesn't step
 * (FUN_08864c64: FUN_088afe58(.., 3)). */
#define NETLOCK_FLAG_PAUSE 0x01
#define NETLOCK_FLAG_MENU 0x02
#define NETLOCK_FLAGS (NETLOCK_FLAG_PAUSE | NETLOCK_FLAG_MENU)

/* FUN_088af9c0: 3 frames with one or two ports (or a High Speed room), 4 with three
 * or four, 5 with five or six. */
int netlock_delay(int ports, bool high_speed);

/* `send(data, size)` sends a packed NetPadPacket to every other PC. */
typedef void (*NetlockSend)(const void *data, size_t size, void *user);

/* Starts a battle: this PC is port `me`; `ports` the mask of ports in it. Frames
 * 0 .. delay-1 read as released for every port. */
void netlock_begin(int me, uint32_t ports, int delay, NetlockSend send, void *user);
void netlock_end(void);
bool netlock_active(void);

/* This PC's pad and flags, called once per battle frame f before stepping it: stored
 * as frame f + delay and sent. Calling it again for the same f only sends again. */
void netlock_local(uint32_t frame, uint32_t buttons, uint8_t lx, uint8_t ly, uint8_t flags);
/* Every live port has frame f. */
bool netlock_ready(uint32_t frame);
/* Port p's pad for frame f (released when the port is gone or f isn't there). */
void netlock_pad(int port, uint32_t frame, uint32_t *buttons, uint8_t *lx, uint8_t *ly);
/* Port p's flags for frame f (0 when gone or not there); the other ports' together
 * (FUN_088aff44 leaves this PC's own port out). */
uint8_t netlock_flags(int port, uint32_t frame);
uint8_t netlock_flags_others(uint32_t frame);
/* A packet from another PC. False when it doesn't read or disagrees with what that
 * port sent before (the game flags such a port, FUN_088b1808). */
bool netlock_receive(const void *data, size_t size);
/* The port is gone (it left the room). */
void netlock_drop(int port);
uint32_t netlock_live(void);

/* The desync check: this PC's hash at frame f (a multiple of NETLOCK_HASH_EVERY) and
 * another port's. True once two hashes for the same frame differ; *frame tells which. */
void netlock_hash_local(uint32_t frame, uint64_t hash);
void netlock_hash_other(int port, uint32_t frame, uint64_t hash);
bool netlock_desync(uint32_t *frame);

#endif
