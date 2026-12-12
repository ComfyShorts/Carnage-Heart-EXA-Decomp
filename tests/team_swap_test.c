/* Team Formation's Wireless Connection between PCs (src/game/net/team_swap.h), with
 * two (then three) players in this one process:
 *
 *   chexa-team-swap-test [--port N] [--lan-port N]
 *
 * They must find each other in the matching room; a request answered no must come
 * back "declined"; a request answered yes must reach the exchange, where a team-sized
 * packet goes over and the receiver's "finished" comes back; the sender leaving must
 * reach the receiver as packet 2. A third player asking a receiver that is busy must
 * be refused "Communicating with other players...".
 * Exits 77 when this build has no network support. */
#include "team_swap.h"
#include "pcnet.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIMIT_MS 15000
#define DATA_SIZE 0x5FC0 /* a team file (TEAM_FILE_SIZE) */

static int g_fails;

#define CHECK(c, ...)                                                                                        \
    do {                                                                                                     \
        bool ok_ = (c);                                                                                      \
        printf("%s  ", ok_ ? "ok   " : "FAIL ");                                                             \
        printf(__VA_ARGS__);                                                                                 \
        printf("\n");                                                                                        \
        g_fails += !ok_;                                                                                     \
    } while (0)

static TeamSwap *g_s[3];
static int g_n;

static void step(void)
{
    for (int i = 0; i < g_n; i++)
        swap_update(g_s[i], 0.016f);
    SDL_Delay(5);
}

/* Steps until cond holds or the time runs out. */
#define WAIT_FOR(cond)                                                                                       \
    do {                                                                                                     \
        Uint64 t0_ = SDL_GetTicks();                                                                         \
        while (!(cond) && SDL_GetTicks() - t0_ < LIMIT_MS)                                                   \
            step();                                                                                          \
    } while (0)

static int find_peer(TeamSwap *s, const char *name)
{
    for (int i = 0; i < swap_peer_count(s); i++)
        if (!strcmp(swap_peer_name(s, i), name))
            return i;
    return -1;
}

int main(int argc, char **argv)
{
    uint16_t port = 47220, lan = 47229;
    for (int i = 1; i + 1 < argc; i++) {
        if (!strcmp(argv[i], "--port"))
            port = (uint16_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--lan-port"))
            lan = (uint16_t)atoi(argv[++i]);
    }
    if (!pcnet_available()) {
        printf("no network support in this build: skipped\n");
        return 77;
    }
    TeamSwap *a = swap_open("Alice", port, lan);
    TeamSwap *b = swap_open("Bob", port, lan);
    CHECK(a && b, "two players open the matching room (%s)", swap_error());
    if (!a || !b)
        return 1;
    g_s[0] = a, g_s[1] = b, g_n = 2;
    CHECK(swap_port(a) != swap_port(b), "the second copy takes the next port (%u, %u)", swap_port(a), swap_port(b));
    WAIT_FOR(find_peer(a, "Bob") >= 0 && find_peer(b, "Alice") >= 0);
    CHECK(find_peer(a, "Bob") >= 0 && find_peer(b, "Alice") >= 0, "they see each other in the room");
    CHECK(swap_peer_count(a) == 1, "a player doesn't list itself (%d listed)", swap_peer_count(a));

    /* A request answered no. */
    CHECK(swap_request(a, find_peer(a, "Bob")), "Alice asks Bob");
    WAIT_FOR(swap_state(b) == SWAP_ASKED);
    CHECK(swap_state(b) == SWAP_ASKED && !strcmp(swap_partner(b), "Alice"), "Bob is asked about Alice's data");
    CHECK(swap_state(a) == SWAP_CHECKING && swap_is_sender(a), "Alice waits for the answer");
    swap_answer(b, false);
    WAIT_FOR(swap_state(a) == SWAP_REFUSED);
    CHECK(swap_state(a) == SWAP_REFUSED && swap_refusal(a) == SWAP_REFUSE_DECLINED, "Alice hears 'declined'");
    CHECK(swap_state(b) == SWAP_ROOM, "Bob is back in the room");
    swap_back(a);

    /* A request answered yes, and a team across. */
    WAIT_FOR(find_peer(a, "Bob") >= 0);
    CHECK(swap_request(a, find_peer(a, "Bob")), "Alice asks again");
    WAIT_FOR(swap_state(b) == SWAP_ASKED);
    swap_answer(b, true);
    WAIT_FOR(swap_state(a) == SWAP_EXCHANGE);
    CHECK(swap_state(a) == SWAP_EXCHANGE && swap_state(b) == SWAP_EXCHANGE, "both are in the exchange");
    CHECK(!swap_is_sender(b), "Bob is the receiver");

    /* A third player asking the busy receiver. */
    TeamSwap *c = swap_open("Carol", port, lan);
    CHECK(c != NULL, "a third player opens the room");
    if (c) {
        g_s[2] = c, g_n = 3;
        WAIT_FOR(find_peer(c, "Bob") >= 0);
        CHECK(swap_request(c, find_peer(c, "Bob")), "Carol asks Bob while he is busy");
        WAIT_FOR(swap_state(c) == SWAP_REFUSED);
        CHECK(swap_state(c) == SWAP_REFUSED && swap_refusal(c) == SWAP_REFUSE_BUSY,
              "Carol hears 'communicating with other players' (state %d, refusal %d)", swap_state(c),
              swap_refusal(c));
        CHECK(swap_state(b) == SWAP_EXCHANGE, "Bob's exchange goes on");
    }

    uint8_t *team = malloc(DATA_SIZE);
    for (int i = 0; i < DATA_SIZE; i++)
        team[i] = (uint8_t)(i * 7 + 3);
    uint32_t one = 1;
    CHECK(swap_send(a, SWAP_PACKET_START, &one, 4) && swap_send(a, SWAP_PACKET_DATA, team, DATA_SIZE),
          "Alice sends the start and a team");
    int type = 0, got_start = 0, got_data = 0;
    const uint8_t *data;
    size_t size;
    Uint64 t0 = SDL_GetTicks();
    while (!got_data && SDL_GetTicks() - t0 < LIMIT_MS) {
        step();
        while (swap_receive(b, &type, &data, &size)) {
            if (type == SWAP_PACKET_START)
                got_start = 1;
            if (type == SWAP_PACKET_DATA && size == DATA_SIZE && !memcmp(data, team, DATA_SIZE))
                got_data = 1;
        }
    }
    CHECK(got_start && got_data, "Bob receives the start and the same team bytes");
    uint32_t four = 4;
    CHECK(swap_send(b, SWAP_PACKET_FINISH, &four, 4), "Bob sends 'finished'");
    int finished = 0;
    t0 = SDL_GetTicks();
    while (!finished && SDL_GetTicks() - t0 < LIMIT_MS) {
        step();
        while (swap_receive(a, &type, &data, &size))
            finished |= type == SWAP_PACKET_FINISH;
    }
    CHECK(finished, "Alice hears 'finished'");

    uint32_t two = 2;
    swap_send(a, SWAP_PACKET_LEAVE, &two, 4);
    swap_back(a);
    int left = 0;
    t0 = SDL_GetTicks();
    while (!left && SDL_GetTicks() - t0 < LIMIT_MS) {
        step();
        while (swap_receive(b, &type, &data, &size))
            left |= type == SWAP_PACKET_LEAVE;
    }
    CHECK(left, "Bob hears that the sender left");
    for (int i = 0; i < 50; i++)
        step();
    CHECK(swap_state(b) == SWAP_EXCHANGE, "the sender's goodbye isn't a communication error (state %d)",
          swap_state(b));
    swap_back(b);
    CHECK(swap_state(a) == SWAP_ROOM && swap_state(b) == SWAP_ROOM, "both are back in the room");

    swap_leave(b);
    CHECK(swap_state(b) == SWAP_OFF, "leaving ends Bob's Wireless Connection");
    free(team);
    swap_close(c);
    swap_close(b);
    swap_close(a);
    printf("%s\n", g_fails ? "FAILED" : "all passed");
    return g_fails ? 1 : 0;
}
