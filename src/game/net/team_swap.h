/* Team Formation > Transfer Team Data > Wireless Connection between PCs: the port's
 * stand-in for the game's old CNet (net.cpp, the "matching room" of PSPs in ad hoc
 * mode) and CNetPTP (the data link). docs/network-play.md section 5 has the trace.
 *
 * Every PC on this screen is in the "matching room": it listens for others on the
 * game port (or the next free one, so several copies can run on one PC) and says so
 * on the LAN port once a second (pcnet's LAN discovery). The others it hears are the
 * players it may send to, at most 5 as on the PSP. A sender picks one; the two PCs
 * connect; the receiver is asked "Receive %s's data?"; when it says yes both go on to
 * the exchange, where the sender sends one team at a time.
 *
 * The messages are the port's own (the PSP's are ad hoc matching and PTP packets);
 * the exchange keeps the game's packet types (CNetModeMngr): 1 the sender starts,
 * 2 the sender leaves, 3 the data, 4 the receiver is finished. Nothing goes anywhere
 * except to the other PCs on this screen.
 *
 * Several of these can run in one process (the test does). */
#ifndef GAME_TEAM_SWAP_H
#define GAME_TEAM_SWAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SWAP_MAX_PEERS 5 /* the matching room's others (FUN_089d9d90 draws 5 cards) */
#define SWAP_NAME_MAX 33
#define SWAP_ASK_SECONDS 10.0f /* the 10 s of CNetModeMngr +0x38 */
#define SWAP_PORT_TRIES 8

/* CNet's states as CNetModeMngr reads them (FUN_08968d18). */
typedef enum SwapState {
    SWAP_OFF = -1,       /* closed, or left (-1 / 4: Wireless Connection ends) */
    SWAP_CONNECTING = 1, /* "Connecting... Please wait." */
    SWAP_ROOM = 5,       /* in the matching room: pick a player */
    SWAP_CHECKING = 6,   /* sender: "Checking data sent to %s..." */
    SWAP_ASKED = 7,      /* receiver: "Receive %s's data?" */
    SWAP_REFUSED = 8,    /* sender: the request failed (swap_refusal) */
    SWAP_CANCELED = 10,  /* the sender took the request back (or gave up after 10 s) */
    SWAP_EXCHANGE = 15,  /* 0xF: the data link is up */
    SWAP_ERROR = 18,     /* 0x12: "Communication error occurred." */
} SwapState;

/* FUN_08968dfc's refusals, with the game's texts. */
typedef enum SwapRefusal {
    SWAP_REFUSE_DECLINED = 0,       /* "Receive request has been declined." */
    SWAP_REFUSE_BUSY = 1,           /* "Communicating with other players..." */
    SWAP_REFUSE_NOT_WAITING = 2,    /* "Request could not be sent. Players are not waiting..." */
    SWAP_REFUSE_ERROR = 3,          /* "Communication error occurred. Unable to connect..." */
    SWAP_REFUSE_NOT_REGISTERED = 4, /* "Sender is not registered in the receiver's matching room..." */
} SwapRefusal;

/* The exchange's packet types (CNetModeMngr's PACKET_TYPE_*). */
enum { SWAP_PACKET_START = 1, SWAP_PACKET_LEAVE = 2, SWAP_PACKET_DATA = 3, SWAP_PACKET_FINISH = 4 };

typedef struct TeamSwap TeamSwap;

/* Joins the matching room as `name`: listens on game_port (or one of the next
 * SWAP_PORT_TRIES - 1) and on lan_port. NULL when this build has no network or no
 * port is free (swap_error says why). */
TeamSwap *swap_open(const char *name, uint16_t game_port, uint16_t lan_port);
void swap_close(TeamSwap *s);
const char *swap_error(void);

/* Reads the network; call once a frame. dt counts the 10 s questions down. */
void swap_update(TeamSwap *s, float dt);
SwapState swap_state(const TeamSwap *s);
SwapRefusal swap_refusal(const TeamSwap *s);
/* True on the PC that sent the request (FUN_08968d48). */
bool swap_is_sender(const TeamSwap *s);
/* The other player of a request or exchange. */
const char *swap_partner(const TeamSwap *s);
uint16_t swap_port(const TeamSwap *s); /* the game port it took */

/* The matching room's other players (FUN_08968d50 / FUN_08968d58). */
int swap_peer_count(const TeamSwap *s);
const char *swap_peer_name(const TeamSwap *s, int i);

/* Sender, in the room: asks player i (FUN_08968e60). */
bool swap_request(TeamSwap *s, int i);
/* Sender, checking: takes the request back (FUN_08968f14): SWAP_CANCELED. */
void swap_cancel(TeamSwap *s);
/* Receiver, asked: yes (FUN_08968f60) or no (FUN_08968fd4). */
void swap_answer(TeamSwap *s, bool yes);
/* Back to the room after a refusal, a cancel, an error or an exchange (FUN_089690c0). */
void swap_back(TeamSwap *s);
/* Leaves the matching room (FUN_08968e20): the state becomes SWAP_OFF. */
void swap_leave(TeamSwap *s);

/* The exchange: sends one packet of a type with its data; takes the next one that
 * arrived (false when none). A packet's data is valid until the next swap_update. */
bool swap_send(TeamSwap *s, int type, const void *data, size_t size);
bool swap_receive(TeamSwap *s, int *type, const uint8_t **data, size_t *size);

#endif
