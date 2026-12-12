/* The game's network layer (src/game/net/netplay_net.h) between real processes.
 *
 *   chexa-netplay-net-test
 *
 * In this process: room notes and pad packets survive encoding.
 * Member room (ports 47200 / 47201): a host and 3 clients in their own processes. The
 * clients find the room in the lobby, join, send a reliable message to the next client
 * (passed on by the host) and pad packets to everyone; then player 4 leaves and the
 * others must see it. A High Speed client must not see the room in its lobby and is
 * refused when it joins by address.
 * Team room (ports 47210 / 47211): one client joins by address (with either speed,
 * as the lobby does); a second is refused because a Team Recruitment room takes 2
 * players. Also the lobby's room plate heights, and a team registered in a Team
 * Recruitment room going into the port's Network Play team slots.
 * Exits 77 when this build has no network support. */
#include "netplay_net.h"
#include "netplay_lobby.h"
#include "savedata.h"
#include "team_trade.h"
#include "netplay_battle.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLIENTS 3
#define LIMIT_MS 20000
enum { T_START = 1, T_HELLO = 2, T_PAD = 3, T_DONE = 4, T_GO_AWAY = 5 };

static uint16_t g_port = 47200, g_lan = 47201;
static int g_fails;

#define CHECK(c, ...)                                                                                        \
    do {                                                                                                     \
        bool ok_ = (c);                                                                                      \
        printf("%s  ", ok_ ? "ok   " : "FAIL ");                                                             \
        printf(__VA_ARGS__);                                                                                 \
        printf("\n");                                                                                        \
        g_fails += !ok_;                                                                                     \
    } while (0)

static NetUser user(const char *name, int n)
{
    NetUser u = {0};
    for (int i = 0; i < NET_ID_SIZE; i++)
        u.id[i] = (uint8_t)(0x10 * n + i);
    snprintf(u.name, sizeof u.name, "%s", name);
    return u;
}

static void send_pad(int frame)
{
    NetPadPacket p = {0};
    p.frame = (uint32_t)frame;
    p.port = (uint8_t)netplay_my_slot();
    p.count = 3;
    p.alive = 0x0F;
    for (int i = 0; i < 3; i++)
        p.entries[i].buttons = (uint16_t)(netplay_my_slot() * 100 + i);
    uint8_t b[NET_PAD_PACKET_SIZE];
    size_t n = netplay_pad_pack(&p, b, sizeof b);
    netplay_send(NET_TO_ALL, T_PAD, b, n, false);
}

/* ---- member room ---- */

static int member_host(void)
{
    NetUser me = user("Host", 0);
    if (!netplay_host(&me, NET_ROOM_MEMBER, NET_SPEED_NORMAL, g_port, g_lan))
        return 2;
    int joined = 0, done = 0, left = 0, frame = 0;
    bool started = false, told = false;
    uint64_t t0 = SDL_GetTicks();
    while (SDL_GetTicks() - t0 < LIMIT_MS) {
        NetEvent ev;
        while (netplay_poll(&ev)) {
            if (ev.type == NET_EVENT_JOINED)
                joined++;
            else if (ev.type == NET_EVENT_LEFT)
                left++;
            else if (ev.type == NET_EVENT_MESSAGE && ev.msg_type == T_DONE)
                done++;
        }
        if (!started && joined == CLIENTS) {
            netplay_set_room_state(NET_STATE_CLOSED); /* recruitment over */
            started = netplay_send(NET_TO_ALL, T_START, NULL, 0, true);
        }
        if (started && frame < 60)
            send_pad(frame++);
        if (done == CLIENTS && !told) /* everyone checked their messages: player 4 goes */
            told = netplay_send(3, T_GO_AWAY, NULL, 0, true);
        if (left == CLIENTS && SDL_GetTicks() - t0 > 6000) /* stay for the High Speed player */
            break;
        SDL_Delay(10);
    }
    printf("host: %d joined, %d finished, %d left\n", joined, done, left);
    netplay_leave();
    return left == CLIENTS ? 0 : 1;
}

static int member_client(int n)
{
    NetUser me = user("Client", n);
    snprintf(me.name, sizeof me.name, "Client %d", n);
    netplay_lobby_open(g_lan);
    NetRoom rooms[8];
    int count = 0;
    uint64_t t0 = SDL_GetTicks();
    while ((count = netplay_lobby_rooms(rooms, 8, NET_SPEED_NORMAL)) == 0 && SDL_GetTicks() - t0 < 8000)
        SDL_Delay(20);
    netplay_lobby_close();
    if (!count || !rooms[0].same_build || rooms[0].kind != NET_ROOM_MEMBER) {
        printf("client %d: no member room in the lobby\n", n);
        return 3;
    }
    if (!netplay_join(&me, rooms[0].address, rooms[0].port, rooms[0].number, NET_SPEED_NORMAL))
        return 2;
    int pads_from = 0, hello_from = -1, saw_left = -1, users = 0;
    bool joined = false, started = false, sent = false, done = false;
    t0 = SDL_GetTicks();
    int frame = 0;
    while (SDL_GetTicks() - t0 < LIMIT_MS) {
        NetEvent ev;
        while (netplay_poll(&ev)) {
            switch (ev.type) {
            case NET_EVENT_JOINED: joined = true; break;
            case NET_EVENT_ROOM:
                if (netplay_room()->user_count > users)
                    users = netplay_room()->user_count;
                break;
            case NET_EVENT_LEFT:
                if (ev.slot == 0)
                    goto out; /* the host closed the session */
                saw_left = ev.slot;
                break;
            case NET_EVENT_MESSAGE:
                if (ev.msg_type == T_START)
                    started = true;
                else if (ev.msg_type == T_HELLO && ev.size == 4)
                    hello_from = ev.slot;
                else if (ev.msg_type == T_PAD) {
                    NetPadPacket p;
                    if (netplay_pad_unpack(ev.data, ev.size, &p) && p.port == ev.slot &&
                        p.entries[2].buttons == ev.slot * 100 + 2)
                        pads_from |= 1 << ev.slot;
                } else if (ev.msg_type == T_GO_AWAY) {
                    goto out;
                }
                break;
            case NET_EVENT_FAILED:
            case NET_EVENT_REFUSED:
                printf("client %d: couldn't join (%s)\n", n, netplay_refuse_text(ev.reason));
                return 4;
            default: break;
            }
        }
        int me_slot = netplay_my_slot();
        if (started && !sent) { /* to the next client: 1 -> 2 -> 3 -> 1 */
            int to = me_slot % CLIENTS + 1;
            sent = netplay_send(to, T_HELLO, "hey", 4, true);
        }
        if (started && frame < 60)
            send_pad(frame++);
        int want = (1 << 0) | (((1 << (CLIENTS + 1)) - 2) & ~(1 << me_slot));
        if (!done && hello_from >= 0 && (pads_from & want) == want)
            done = netplay_send(0, T_DONE, NULL, 0, true);
        if (done && me_slot != 3 && saw_left == 3)
            break;
        SDL_Delay(10);
    }
out:;
    int me_slot = netplay_my_slot();
    int want = (1 << 0) | (((1 << (CLIENTS + 1)) - 2) & ~(1 << me_slot));
    int expect_from = (me_slot + CLIENTS - 2) % CLIENTS + 1;
    bool ok = joined && users == CLIENTS + 1 && hello_from == expect_from && (pads_from & want) == want &&
              (me_slot == 3 || saw_left == 3);
    printf("client %d (player %d): joined %d, room of %d, message from player %d, pads from mask %x, saw player %d "
           "leave: %s\n",
           n, me_slot + 1, joined, users, hello_from + 1, (unsigned)pads_from, saw_left + 1, ok ? "ok" : "FAIL");
    netplay_leave();
    return ok ? 0 : 1;
}

static int fast_client(void)
{
    NetUser me = user("Fast", 9);
    netplay_lobby_open(g_lan);
    NetRoom rooms[8];
    int seen = 0;
    uint64_t t0 = SDL_GetTicks();
    while (SDL_GetTicks() - t0 < 2500) {
        seen += netplay_lobby_rooms(rooms, 8, NET_SPEED_HIGH);
        SDL_Delay(20);
    }
    netplay_lobby_close();
    if (!netplay_join(&me, "127.0.0.1", g_port, 0, NET_SPEED_HIGH))
        return 2;
    int reason = -1;
    t0 = SDL_GetTicks();
    while (reason < 0 && SDL_GetTicks() - t0 < 8000) {
        NetEvent ev;
        while (netplay_poll(&ev))
            if (ev.type == NET_EVENT_REFUSED || ev.type == NET_EVENT_JOINED || ev.type == NET_EVENT_FAILED)
                reason = ev.type == NET_EVENT_REFUSED ? ev.reason : 99;
        SDL_Delay(10);
    }
    printf("fast client: %d High Speed rooms listed, join answer %d (%s)\n", seen, reason,
           reason == NET_REFUSE_SPEED ? "refused: other speed" : "wrong");
    netplay_leave();
    return seen == 0 && reason == NET_REFUSE_SPEED ? 0 : 1;
}

/* ---- team room ---- */

static int team_host(void)
{
    NetUser me = user("Team Host", 0);
    if (!netplay_host(&me, NET_ROOM_TEAM, NET_SPEED_NORMAL, g_port, g_lan))
        return 2;
    int joined = 0, left = 0;
    uint64_t t0 = SDL_GetTicks();
    while (SDL_GetTicks() - t0 < LIMIT_MS && !(joined && left)) {
        NetEvent ev;
        while (netplay_poll(&ev)) {
            joined += ev.type == NET_EVENT_JOINED;
            left += ev.type == NET_EVENT_LEFT;
        }
        SDL_Delay(10);
    }
    netplay_leave();
    return joined == 1 && left == 1 ? 0 : 1;
}

static int team_client(bool second)
{
    NetUser me = user(second ? "Second" : "First", second ? 2 : 1);
    /* The first joins as a PC does from the lobby: either speed (NET_SPEED_ANY). */
    if (!netplay_join(&me, "127.0.0.1", g_port, 0, second ? NET_SPEED_NORMAL : NET_SPEED_ANY))
        return 2;
    int answer = -1;
    uint64_t t0 = SDL_GetTicks(), joined_at = 0;
    while (SDL_GetTicks() - t0 < LIMIT_MS) {
        NetEvent ev;
        while (netplay_poll(&ev)) {
            if (ev.type == NET_EVENT_JOINED) {
                answer = 0;
                joined_at = SDL_GetTicks();
            } else if (ev.type == NET_EVENT_REFUSED)
                answer = ev.reason;
            else if (ev.type == NET_EVENT_FAILED)
                answer = 98;
        }
        if (second && answer >= 0)
            break;
        if (!second && answer == 0 && SDL_GetTicks() - joined_at > 4000)
            break; /* stay long enough for the second one to be refused */
        SDL_Delay(10);
    }
    netplay_leave();
    if (second)
        printf("team: second player's answer: %s\n", netplay_refuse_text(answer));
    return second ? (answer == NET_REFUSE_FULL ? 0 : 1) : (answer == 0 ? 0 : 1);
}

/* ---- the Battle screen after a room (netplay_battle.c) ---- */

/* The host sends two screen states, waits for the client's "got both", then ends
 * Network Play; the client checks it sees the newest state and then the end. */
static int battle_host(void)
{
    NetUser me = user("Battle Host", 0);
    if (!netplay_host(&me, NET_ROOM_TEAM, NET_SPEED_NORMAL, g_port, g_lan))
        return 2;
    uint64_t t0 = SDL_GetTicks();
    bool joined = false;
    while (SDL_GetTicks() - t0 < LIMIT_MS && !joined) {
        NetEvent ev;
        while (netplay_poll(&ev))
            joined |= ev.type == NET_EVENT_JOINED;
        SDL_Delay(10);
    }
    if (!joined)
        return 3;
    netplay_battle_begin();
    uint8_t a[4] = {1, 2, 3, 4}, b[4] = {1, 2, 3, 5};
    netplay_battle_send_ui(a, sizeof a);
    netplay_battle_send_ui(a, sizeof a); /* the same again: not sent */
    netplay_battle_send_ui(b, sizeof b);
    SDL_Delay(1500); /* the client takes them */
    for (int i = 0; i < 50; i++) {
        netplay_battle_update();
        SDL_Delay(10);
    }
    netplay_battle_end_play();
    netplay_battle_close();
    return 0;
}

static int battle_client(void)
{
    NetUser me = user("Battle Client", 1);
    if (!netplay_join(&me, "127.0.0.1", g_port, 0, NET_SPEED_ANY))
        return 2;
    uint64_t t0 = SDL_GetTicks();
    bool joined = false;
    while (SDL_GetTicks() - t0 < LIMIT_MS && !joined) {
        NetEvent ev;
        while (netplay_poll(&ev))
            joined |= ev.type == NET_EVENT_JOINED;
        SDL_Delay(10);
    }
    if (!joined)
        return 3;
    netplay_battle_begin();
    uint8_t got[4] = {0}, last[4] = {0};
    int takes = 0;
    bool ended = false, ends = false;
    while (SDL_GetTicks() - t0 < LIMIT_MS && !ended) {
        netplay_battle_update();
        if (netplay_battle_take_ui(got, sizeof got)) {
            takes++;
            memcpy(last, got, sizeof last);
        }
        if (netplay_battle_take_notice(&ends))
            ended = true;
        SDL_Delay(10);
    }
    netplay_battle_close();
    printf("battle client: %d state(s) taken, last %d, end notice %d (ends %d)\n", takes, last[3], ended, ends);
    return last[3] == 5 && ended && ends ? 0 : 1;
}

/* ---- the parent ---- */

static SDL_Process *spawn(const char *self, const char *role, int n)
{
    char idx[16], port[16], lan[16];
    snprintf(idx, sizeof idx, "%d", n);
    snprintf(port, sizeof port, "%u", (unsigned)g_port);
    snprintf(lan, sizeof lan, "%u", (unsigned)g_lan);
    const char *args[] = {self, "--role", role, "--index", idx, "--port", port, "--lan-port", lan, NULL};
    SDL_Process *p = SDL_CreateProcess(args, false);
    if (!p)
        printf("FAIL  couldn't start %s: %s\n", role, SDL_GetError());
    return p;
}

static int wait_for(SDL_Process *p)
{
    int code = -1;
    if (!p)
        return -1;
    uint64_t t0 = SDL_GetTicks();
    while (!SDL_WaitProcess(p, false, &code)) {
        if (SDL_GetTicks() - t0 > LIMIT_MS + 10000) {
            SDL_KillProcess(p, true);
            SDL_WaitProcess(p, true, &code);
            code = -2;
            break;
        }
        SDL_Delay(20);
    }
    SDL_DestroyProcess(p);
    return code;
}

int main(int argc, char **argv)
{
    const char *role = NULL;
    int n = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--role") && i + 1 < argc)
            role = argv[++i];
        else if (!strcmp(argv[i], "--index") && i + 1 < argc)
            n = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--port") && i + 1 < argc)
            g_port = (uint16_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--lan-port") && i + 1 < argc)
            g_lan = (uint16_t)atoi(argv[++i]);
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!pcnet_available()) {
        printf("skip  this build has no network support (ENet)\n");
        return 77;
    }
    if (role) {
        if (!strcmp(role, "member-host")) return member_host();
        if (!strcmp(role, "member-client")) return member_client(n);
        if (!strcmp(role, "fast-client")) return fast_client();
        if (!strcmp(role, "team-host")) return team_host();
        if (!strcmp(role, "team-client")) return team_client(n == 2);
        if (!strcmp(role, "battle-host")) return battle_host();
        if (!strcmp(role, "battle-client")) return battle_client();
        return 2;
    }

    /* In this process: the encodings. */
    {
        NetRoom r = {0}, d;
        r.kind = NET_ROOM_MEMBER;
        r.speed = NET_SPEED_HIGH;
        r.state = NET_STATE_OPEN;
        r.number = 0xA1B2C3D4u;
        r.user_count = NET_MAX_USERS;
        for (int i = 0; i < NET_MAX_USERS; i++) {
            r.users[i] = user("A name that is exactly 32 bytes!", i);
            r.users[i].battle_save = (uint8_t)(i & 1);
            r.slot[i] = (uint8_t)i;
        }
        uint8_t b[PCNET_LAN_PAYLOAD];
        size_t len = netplay_room_encode(&r, b, sizeof b);
        bool ok = len > 0 && netplay_room_decode(b, len, &d) && d.kind == r.kind && d.speed == r.speed &&
                  d.state == r.state && d.number == r.number && d.user_count == NET_MAX_USERS && d.same_build &&
                  !memcmp(d.users, r.users, sizeof r.users) && !memcmp(d.slot, r.slot, sizeof r.slot);
        CHECK(ok, "a full room note (6 players, 32-byte names: %u bytes) survives encoding", (unsigned)len);
        CHECK(!netplay_room_decode(b, len - 1, &d), "a cut room note is refused");
        NetPadPacket p = {0}, q;
        p.frame = 123456;
        p.port = 5;
        p.count = NET_PAD_HISTORY;
        p.alive = 0x3F;
        for (int i = 0; i < NET_PAD_HISTORY; i++)
            p.entries[i] = (NetPadEntry){(uint16_t)(0x3FF - i), (int8_t)(-100 + i), (int8_t)(100 - i), (uint8_t)(i & 3)};
        uint8_t pb[NET_PAD_PACKET_SIZE];
        len = netplay_pad_pack(&p, pb, sizeof pb);
        CHECK(len == NET_PAD_PACKET_SIZE && netplay_pad_unpack(pb, len, &q) && !memcmp(&p, &q, sizeof p),
              "a pad packet with 11 history entries survives packing (%u bytes)", (unsigned)len);
        CHECK(netplay_build_id()[0] != 0, "build id: %s", netplay_build_id());
        /* The lobby's room plates (FUN_0898dff0): 0x2C + the name rows (FUN_0898e4f8). */
        CHECK(netplay_plate_height(NET_ROOM_TEAM) == 0x46 && netplay_plate_height(NET_ROOM_MEMBER) == 0x7A,
              "room plate heights: Team 0x%X, Member 0x%X", netplay_plate_height(NET_ROOM_TEAM),
              netplay_plate_height(NET_ROOM_MEMBER));

        /* A registered team travels as a CExportTeamData file (team_trade_pack) and goes to
         * NET_TEAM(slot) with its cards at NET_CARD(slot, ..) (team_trade_net_install). */
        savedata_new_game();
        OkeDataBase *c = savedata_card_edit(4);
        memset(c, 0, sizeof *c);
        c->header[0] = 1;
        memcpy(c->header + 4, "Net OKE", 8);
        savedata_team_create(2, "Net Team", "Owner");
        savedata_team_set_member(2, 0, 4, 4);
        savedata_team_set_member(2, 1, 4, 1);
        static uint8_t f[TEAM_FILE_SIZE];
        bool packed = team_trade_pack(2, f), installed = packed && team_trade_net_install(1, f);
        char name[40] = "", card[40] = "";
        savedata_team_name(NET_TEAM(1), name, sizeof name);
        savedata_card_name(NET_CARD(1, 0), card, sizeof card);
        CHECK(installed && !strcmp(name, "Net Team") && savedata_team_member(NET_TEAM(1), 0) == NET_CARD(1, 0) &&
                  savedata_team_member(NET_TEAM(1), 1) == NET_CARD(1, 0) && savedata_team_member(NET_TEAM(1), 2) < 0 &&
                  savedata_team_count(NET_TEAM(1)) == 2 && !strcmp(card, "Net OKE"),
              "a registered team goes to Network Play's team slot 1 (\"%s\", member card \"%s\")", name, card);
        f[0x40] ^= 0x55;
        CHECK(!team_trade_net_install(2, f) && savedata_team_status(NET_TEAM(2)) == 0,
              "a team file with a wrong sum is refused");
        savedata_net_team_clear(1);
        CHECK(savedata_team_status(NET_TEAM(1)) == 0 && savedata_team_count(NET_TEAM(1)) == 0 &&
                  !savedata_card(NET_CARD(1, 0))->header[0],
              "a cleared slot is empty");
        CHECK(!team_trade_pack(5, f), "an unused team can't be registered");
    }

    /* Member room. */
    SDL_Process *host = spawn(argv[0], "member-host", 0);
    SDL_Delay(300);
    SDL_Process *clients[CLIENTS];
    for (int i = 0; i < CLIENTS; i++) {
        clients[i] = spawn(argv[0], "member-client", i + 1);
        SDL_Delay(150); /* join in order: players 2, 3, 4 */
    }
    SDL_Process *fast = spawn(argv[0], "fast-client", 0);
    int rc = wait_for(fast);
    CHECK(rc == 0, "a High Speed player doesn't see the Normal room and is refused (exit %d)", rc);
    for (int i = 0; i < CLIENTS; i++) {
        rc = wait_for(clients[i]);
        CHECK(rc == 0, "member client %d: joined, messages, pads, a player leaving (exit %d)", i + 1, rc);
    }
    rc = wait_for(host);
    CHECK(rc == 0, "member room host (exit %d)", rc);

    /* Team room. */
    g_port = 47210;
    g_lan = 47211;
    host = spawn(argv[0], "team-host", 0);
    SDL_Delay(300);
    SDL_Process *first = spawn(argv[0], "team-client", 1);
    SDL_Delay(1500);
    SDL_Process *second = spawn(argv[0], "team-client", 2);
    rc = wait_for(second);
    CHECK(rc == 0, "a second player is refused from a Team Recruitment room (exit %d)", rc);
    rc = wait_for(first);
    CHECK(rc == 0, "the first player joined the Team Recruitment room (exit %d)", rc);
    rc = wait_for(host);
    CHECK(rc == 0, "team room host (exit %d)", rc);

    /* The Battle screen after a room: the host's screen state reaches the client, the
     * host ends Network Play and the client is told. */
    g_port = 47220;
    g_lan = 47221;
    host = spawn(argv[0], "battle-host", 0);
    SDL_Delay(300);
    SDL_Process *bc = spawn(argv[0], "battle-client", 1);
    rc = wait_for(bc);
    CHECK(rc == 0, "Battle screen: the client gets the host's newest state and the end (exit %d)", rc);
    rc = wait_for(host);
    CHECK(rc == 0, "Battle screen host (exit %d)", rc);

    printf("%s\n", g_fails ? "FAILED" : "all passed");
    return g_fails ? 1 : 0;
}
