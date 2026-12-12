/* Register Member: a team's three members, their cards and formation spots, as
 * CTeamMemberCardListWnd (FUN_08ac86f0 / FUN_08ac7f5c) and the modes around it run
 * it. Team Formation (team_menu.c) uses it on a team card; the Test Program's Select
 * OKE to Test (battle_menu.c, CBattleTestMngr::beginModeMember FUN_08829970) on a
 * battle team, which also takes the simulation OKEs. Each screen gives its own
 * strings. */
#ifndef GAME_TEAM_MEMBERS_H
#define GAME_TEAM_MEMBERS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct TeamMembersText {
    const char *(*str)(int id);
    int guide_empty, guide_filled; /* the key guide on an empty / a filled slot */
    int help_members, help_cards, help_formation;
    int ask_unregister;            /* the question square asks */
    int blank_card;                /* the error for a blank card */
    /* Register Member's other errors (team_rules_register's codes): 6 the weight
     * message (%s the body's name, the spots it takes, the spots left; the numbers
     * from `numbers`, a table of "0".."3"), 7 a second manual OKE, the Test Program's
     * manual OKE on the enemy team (-1 none), 8 overloaded, 10 not allowed, else
     * failed. */
    int too_heavy, manual, enemy_manual, overloaded, not_allowed, failed;
    uint32_t numbers;
} TeamMembersText;

enum { TM_MEMBERS, TM_CARDS, TM_FORMATION, TM_UNREGISTER };

/* Opens on slot 0 of `team` (a team card, or BATTLE_TEAM(side) with `battle`). */
void team_members_open(int team, bool battle, const TeamMembersText *text);
/* Changes the team (the Test Program's up / down), keeping the slot. */
void team_members_set_team(int team);
/* One step: 0 once cross backs out of the slots, 2 when up / down is pressed on the
 * slots of a battle team (the Test Program's "Change Team"), else 1. */
int team_members_update(float dt);
int team_members_mode(void);

/* Network Play's Test Program: the card grid lists `cards` (the room's OKEs and the
 * simulation OKEs, the same on every PC) and the manual OKE checks go by `owner`, the
 * room player who brought a card. NULL goes back to the save's cards. */
void team_members_set_net(const int *cards, int count, int (*owner)(int card));
/* What a client needs to show the host's Register Member (netplay_battle.c). */
typedef struct TeamMembersSync {
    int8_t mode, slot, spot, ask_cursor;
    uint8_t notice;
    uint8_t pad_;
    int16_t grid_count, grid_cursor, grid_top;
} TeamMembersSync;
void team_members_get_sync(TeamMembersSync *out);
const char *team_members_notice_text(void); /* the open error's text, else NULL */
void team_members_set_sync(const TeamMembersSync *in, const char *notice_text);
void team_members_tick(float dt);            /* a client's dialog fades */
/* The error of the last press, else the mode's help. */
const char *team_members_help(void);
/* The slots, the formation window at (0x1B6, 0x12) and the key guide; in TM_CARDS
 * the card grid. `card` draws the team's card at (0xCD, 0xC) under them. */
void team_members_draw(void (*card)(int team));

#endif
