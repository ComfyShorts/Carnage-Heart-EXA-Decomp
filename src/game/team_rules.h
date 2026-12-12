/* The team rule check: the game's CBreachRegulation (FUN_08891fc8 and its helpers).
 *
 * A rule set is a CRegulationDataBase (0xE8 bytes, the block a Match Card keeps at
 * its rules): a flag per body (+0x34), weapon (+0x59), option (+0x95 + id), CPU
 * (+0xA0), chip (+0xA8) and program / manual kind (+0xDE), and the OKEs a team may
 * field (+0xE0). NULL means the default rule set (CRegulationDataBase's ctor
 * FUN_08a40d10: everything allowed, 3 OKEs), the one Team Formation and the Test
 * Program use.
 *
 * Hand-written from the Ghidra export; see docs/team-rules.md. */
#ifndef GAME_TEAM_RULES_H
#define GAME_TEAM_RULES_H

#include <stdbool.h>
#include <stdint.h>

#include "okedb.h"

#define REG_SIZE 0xE8
#define REG_BODY 0x34    /* 0x25 bodies (FUN_08a40e80) */
#define REG_WEAPON 0x59  /* 0x3C weapons (FUN_08a40ff0) */
#define REG_OPTION 0x95  /* options 1-10 at +id (FUN_08a41160) */
#define REG_CPU 0xA0     /* 8 CPUs (FUN_08a412d0) */
#define REG_CHIP 0xA8    /* 0x36 chips (FUN_08a41440) */
#define REG_KIND 0xDE    /* 0 program, 1 manual (FUN_08a415b0) */
#define REG_OKES 0xE0    /* the OKEs a team may field (FUN_08a416d0) */

/* The team breaches (FUN_08891328). */
enum {
    BREACH_UNUSED,  /* unused team, a member on a blank card, or no member (FUN_0889ce9c) */
    BREACH_COUNT,   /* more members than the rule's OKEs, when that's under 3 (FUN_08891638) */
    BREACH_WEIGHT,  /* the team's weight is over the rule's OKEs (FUN_088916a8) */
    BREACH_MANUAL,  /* more than one manual OKE (FUN_08891998, offline FUN_088916e0) */
    TEAM_BREACHES
};

/* The breaches per member (FUN_088913e0); each holds what broke the rule, -1 none. */
enum {
    BREACH_BODY,     /* the body id (FUN_08891a4c) */
    BREACH_WEAPON,   /* the first weapon not allowed (FUN_08891ac8) */
    BREACH_OPTION,   /* the first option not allowed (FUN_08891b90) */
    BREACH_CPU,      /* the CPU id (FUN_08891c3c) */
    BREACH_CHIP,     /* the first chip not allowed (FUN_08891db0) */
    BREACH_LOAD,     /* 3: the OKE carries 130% or more (FUN_08891ecc) */
    BREACH_KIND,     /* 0 program / 1 manual not allowed (FUN_08891f28) */
    OKE_BREACHES
};

typedef struct TeamBreach {
    bool any;                   /* +4 */
    bool team[TEAM_BREACHES];   /* +8 */
    int oke[3][OKE_BREACHES];   /* +0x18 */
    int okes;                   /* +0x6C, the rule's OKEs */
} TeamBreach;

/* The rule's flags and OKEs; NULL is the default rule set. */
bool team_rules_allows(const uint8_t *reg, int offset, int id);
int team_rules_okes(const uint8_t *reg);

/* FUN_089f3e90: the spots an OKE body takes (the byte table at 0x08c1c1d0: Hades 3,
 * Nidhogg 2, the others 1), 0 out of range. */
int team_rules_body_weight(int body);
/* FUN_089f3edc / FUN_089f3f30 over member cards (-1 or a card not in use adds 0). */
int team_rules_weight(const int cards[3]);
/* A card's status word (FUN_089eea18); simulation OKEs count too. */
int team_rules_card_status(int card);
/* FUN_089ee26c on the card: a program holds a chip that reads the pad. */
bool team_rules_manual(int card);
/* The controller port a manual OKE on this card is played with (0 offline). */
int team_rules_card_port(int card);
/* Network Play's rule paths are on (team_rules_set_owner set). */
bool team_rules_net(void);

/* FUN_08891fc8 on a team made of `cards` (card indices, -1 none) whose status is
 * `status` (0 unused). True when nothing breaks the rules. */
bool team_rules_check(TeamBreach *r, int status, const int cards[3], const uint8_t *reg);
/* The same on a saved team (or BATTLE_TEAM(side)). */
bool team_rules_check_team(TeamBreach *r, int team, const uint8_t *reg);
/* FUN_08891258: the first breach of member m, -1 none. */
int team_rules_member_breach(const TeamBreach *r, int m);

/* FUN_08890f04: true when the team passes; else drops members that break a rule,
 * extra manual OKEs, then members from the third back until the weight fits, and
 * clears every member if it still fails (not for an unused team). */
bool team_rules_repair(int team, const uint8_t *reg);

/* CTeamMemberCardListWnd::regist's check (FUN_08ac8144) of `card` going to slot `m`
 * of `team`: 0 it may, 6 too heavy, 7 a second manual OKE, 8 the OKE is overloaded,
 * 9 a blank card, 10 anything else. Changes nothing. */
int team_rules_register(int team, int m, int card, const uint8_t *reg);
/* Network Play: `owner(card)` gives the room player who brought a card, and the
 * manual OKE rule counts per player (FUN_088917c4); NULL is the offline rule. */
void team_rules_set_owner(int (*owner)(int card));
/* The spots left for slot m (the weight message, FUN_08ac64f4): 3 minus the team's
 * weight, plus the weight of the card slot m holds now. */
int team_rules_spots_left(int team, int m);

#endif
