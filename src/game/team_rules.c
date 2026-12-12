/* See team_rules.h. The functions named are the game's (Ghidra export). */
#include "team_rules.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "gamedata.h"
#include "oke_parts.h"
#include "pgchip_edit.h"
#include "savedata.h"
#include "team_trade.h"

#define BODY_SPOTS 0x004181D0u /* 0x08c1c1d0: a signed byte per body, 0x25 (FUN_089f3e90) */
#define BODIES 0x25
#define WEAPONS 0x3C
#define CPUS 8
#define CHIPS 0x36
#define OPTION_FIRST 1
#define OPTION_LAST 10
#define DEFAULT_OKES 3 /* CRegulationDataBase's ctor (FUN_08a40d10) */

static int32_t rd(const uint8_t *p)
{
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

bool team_rules_allows(const uint8_t *reg, int offset, int id)
{
    if (!reg)
        return true; /* the default rule set allows everything */
    int count = offset == REG_BODY ? BODIES : offset == REG_WEAPON ? WEAPONS : offset == REG_CPU ? CPUS
              : offset == REG_CHIP ? CHIPS : offset == REG_KIND ? 2 : OPTION_LAST + 1;
    /* the game asserts on an id out of range; the port lets it through */
    if (id < 0 || id >= count)
        return true;
    return reg[offset + id] != 0;
}

int team_rules_okes(const uint8_t *reg)
{
    return reg ? rd(reg + REG_OKES) : DEFAULT_OKES;
}

int team_rules_body_weight(int body)
{
    if (body < 0 || body >= BODIES)
        return 0;
    uint32_t a = BODY_SPOTS + (uint32_t)body;
    uint32_t w = gamedata_word(a & ~3u, 0x01010101u); /* 1 without the EBOOT */
    return (int)(int8_t)(w >> (8 * (a & 3)));
}

int team_rules_card_status(int card)
{
    const OkeDataBase *c = savedata_card(card);
    return c ? rd(c->header) : 0;
}

/* FUN_089eea28: a status of 1-3. */
static bool card_used(int card)
{
    int s = team_rules_card_status(card);
    return s >= 1 && s <= 3;
}

bool team_rules_manual(int card)
{
    const OkeDataBase *c = savedata_card(card);
    return c && team_trade_manual(c);
}

int team_rules_weight(const int cards[3])
{
    int w = 0;
    for (int m = 0; m < 3; m++)
        if (cards[m] >= 0 && card_used(cards[m]))
            w += team_rules_body_weight(hw_get(savedata_card(cards[m]), HW_BODY));
    return w;
}

/* FUN_089f4028: the members on cards in use. */
static int members_used(const int cards[3])
{
    int n = 0;
    for (int m = 0; m < 3; m++)
        n += cards[m] >= 0 && card_used(cards[m]);
    return n;
}

/* FUN_0889ce9c: at least one member, and each on a card that isn't blank. */
static bool members_ok(const int cards[3])
{
    int n = 0;
    for (int m = 0; m < 3; m++) {
        if (cards[m] < 0)
            continue;
        if (team_rules_card_status(cards[m]) == 0)
            return false;
        n++;
    }
    return n > 0;
}

static int (*g_owner)(int card);

void team_rules_set_owner(int (*owner)(int card))
{
    g_owner = owner;
}

/* The controller port a manual OKE's card is played with: offline the one pad (0); in
 * Network Play the port of the player who brought it, the host's (0) for a card no
 * player brought (FUN_089815fc, FUN_08981494, FUN_08980cb0). */
int team_rules_card_port(int card)
{
    if (!g_owner)
        return 0;
    int who = g_owner(card);
    return who >= 0 ? who : 0;
}

bool team_rules_net(void)
{
    return g_owner != NULL;
}

/* FUN_088916e0: two or more manual OKEs on cards in use. In Network Play the other
 * path (FUN_088917c4): a manual OKE's card twice, or two manual OKEs of the same
 * player (FUN_089815fc's user; a card no user brought is the host's, -1 none). */
static bool two_manual(const int cards[3])
{
    if (g_owner) {
        for (int m = 0; m < 3; m++) {
            if (cards[m] < 0 || team_rules_card_status(cards[m]) == 0 || !team_rules_manual(cards[m]))
                continue;
            int who = g_owner(cards[m]);
            for (int k = 0; k < m; k++) {
                if (cards[k] < 0 || team_rules_card_status(cards[k]) == 0 || !team_rules_manual(cards[k]))
                    continue;
                if (cards[k] == cards[m] || (who >= 0 && g_owner(cards[k]) == who))
                    return true;
            }
        }
        return false;
    }
    int n = 0;
    for (int m = 0; m < 3; m++)
        if (cards[m] >= 0 && team_rules_card_status(cards[m]) != 0 && team_rules_manual(cards[m]) && ++n > 1)
            return true;
    return false;
}

/* FUN_08891cb8: the first chip of a program (width x width) the rule doesn't allow. */
static int program_chip(const PgChipArea *a, const uint8_t *reg)
{
    for (int i = 0; i < a->width * a->width; i++) {
        int type = pgchip_type(&a->chips[i]);
        if (!team_rules_allows(reg, REG_CHIP, type))
            return type;
    }
    return -1;
}

/* The member checks, each -1 when the card keeps the rule. */
static void check_member(int out[OKE_BREACHES], int card, const uint8_t *reg)
{
    for (int k = 0; k < OKE_BREACHES; k++)
        out[k] = -1;
    const OkeDataBase *c = savedata_card(card);
    if (!c || team_rules_card_status(card) == 0)
        return; /* each check returns -1 on a blank card (FUN_089eea18 == 0) */
    int body = hw_get(c, HW_BODY);
    if (!team_rules_allows(reg, REG_BODY, body))
        out[BREACH_BODY] = body;
    for (int s = 0; s < 5; s++) { /* FUN_08891ac8: a weapon with ammo > 0 */
        int w = hw_get(c, HW_WEAPON + 4 * s);
        if (w != 0 && hw_get(c, HW_AMMO + 4 * s) > 0 && !team_rules_allows(reg, REG_WEAPON, w)) {
            out[BREACH_WEAPON] = w;
            break;
        }
    }
    for (int s = 0; s < 4; s++) { /* FUN_08891b90 */
        int o = hw_get(c, HW_OPTION + 4 * s);
        if (o != 0 && !team_rules_allows(reg, REG_OPTION, o)) {
            out[BREACH_OPTION] = o;
            break;
        }
    }
    int cpu = hw_get(c, HW_CPU);
    if (!team_rules_allows(reg, REG_CPU, cpu))
        out[BREACH_CPU] = cpu;
    SoftwareDataBase *sw = (SoftwareDataBase *)&c->software;
    for (int p = 0; p < PGCHIP_PROGRAM_MAX && out[BREACH_CHIP] < 0; p++) { /* FUN_08891db0 */
        PgChipArea a = pgchip_area(sw, p);
        if (a.width > 0)
            out[BREACH_CHIP] = program_chip(&a, reg);
    }
    int load = oke_weight_state(c); /* FUN_08891ecc: no rule, only the load */
    if (load > 2)
        out[BREACH_LOAD] = load;
    int kind = team_trade_manual(c) ? 1 : 0; /* FUN_08891f28 */
    if (!team_rules_allows(reg, REG_KIND, kind))
        out[BREACH_KIND] = kind;
}

bool team_rules_check(TeamBreach *r, int status, const int cards[3], const uint8_t *reg)
{
    memset(r, 0, sizeof *r);
    for (int m = 0; m < 3; m++)
        for (int k = 0; k < OKE_BREACHES; k++)
            r->oke[m][k] = -1;
    r->okes = DEFAULT_OKES;
    if (status == 0 || !members_ok(cards)) {
        r->team[BREACH_UNUSED] = true;
        r->any = true;
        return false;
    }
    int okes = team_rules_okes(reg);
    r->team[BREACH_COUNT] = okes < 3 && okes < members_used(cards);
    r->team[BREACH_WEIGHT] = okes < team_rules_weight(cards);
    r->team[BREACH_MANUAL] = two_manual(cards);
    for (int k = 1; k < TEAM_BREACHES; k++)
        r->any |= r->team[k];
    for (int m = 0; m < 3; m++) {
        if (cards[m] < 0)
            continue;
        check_member(r->oke[m], cards[m], reg);
        for (int k = 0; k < OKE_BREACHES; k++)
            r->any |= r->oke[m][k] >= 0;
    }
    r->okes = okes;
    return !r->any;
}

static void team_cards(int team, int cards[3])
{
    for (int m = 0; m < 3; m++)
        cards[m] = savedata_team_member(team, m);
}

bool team_rules_check_team(TeamBreach *r, int team, const uint8_t *reg)
{
    int cards[3];
    team_cards(team, cards);
    return team_rules_check(r, savedata_team_status(team), cards, reg);
}

int team_rules_member_breach(const TeamBreach *r, int m)
{
    if (!r->any || m < 0 || m > 2)
        return -1; /* FUN_088911ac: nothing broke */
    for (int k = 0; k < OKE_BREACHES; k++)
        if (r->oke[m][k] >= 0)
            return k;
    return -1;
}

/* FUN_08ad31fc(slot, -1): the member's card goes, its spot word stays. */
static void drop(int team, int m, const char *why)
{
    SDL_Log("[team] rules: team %d member %d (card %d) dropped: %s", team + 1, m + 1,
            savedata_team_member(team, m) + 1, why);
    savedata_team_set_card(team, m, -1);
}

bool team_rules_repair(int team, const uint8_t *reg)
{
    TeamBreach r;
    if (team_rules_check_team(&r, team, reg))
        return true;
    for (int m = 0; m < 3; m++)
        if (team_rules_member_breach(&r, m) != -1)
            drop(team, m, "the OKE breaks a rule");
    if (team_rules_check_team(&r, team, reg) || r.team[BREACH_UNUSED])
        return false;
    if (r.team[BREACH_MANUAL]) { /* keep the first manual OKE */
        int n = 0;
        for (int m = 0; m < 3; m++) {
            int c = savedata_team_member(team, m);
            if (g_owner) { /* Network Play: drop the later members until it passes */
                int cards[3];
                team_cards(team, cards);
                for (int k = m + 1; k < 3; k++)
                    cards[k] = -1;
                if (two_manual(cards))
                    drop(team, m, "a second manual OKE of the player's");
            } else if (c >= 0 && team_rules_card_status(c) != 0 && team_rules_manual(c) && ++n > 1)
                drop(team, m, "a second manual OKE");
        }
    }
    if (team_rules_check_team(&r, team, reg) || r.team[BREACH_UNUSED])
        return false;
    if (r.team[BREACH_WEIGHT]) {
        int cards[3];
        team_cards(team, cards);
        int w = team_rules_weight(cards);
        for (int m = 2; m >= 0 && team_rules_okes(reg) < w; m--) {
            if (savedata_team_member(team, m) < 0)
                continue;
            drop(team, m, "the team is too heavy");
            team_cards(team, cards);
            w = team_rules_weight(cards);
        }
    }
    if (!team_rules_check_team(&r, team, reg) && !r.team[BREACH_UNUSED])
        for (int m = 0; m < 3; m++)
            if (savedata_team_member(team, m) >= 0)
                drop(team, m, "the team still breaks a rule");
    return false;
}

int team_rules_register(int team, int m, int card, const uint8_t *reg)
{
    if (m < 0 || m > 2 || card < 0)
        return 2;
    TeamBreach r;
    /* first the card alone in a new team (FUN_089f38a0) */
    int alone[3] = {-1, -1, -1};
    alone[m] = card;
    if (!team_rules_check(&r, 1, alone, reg)) {
        if (r.team[BREACH_UNUSED])
            return 9;
        return r.oke[m][BREACH_LOAD] < 0 ? 10 : 8;
    }
    /* then the team with the card in the slot */
    int cards[3];
    team_cards(team, cards);
    cards[m] = card;
    if (team_rules_check(&r, savedata_team_status(team), cards, reg))
        return 0;
    if (r.team[BREACH_WEIGHT])
        return 6;
    return r.team[BREACH_MANUAL] ? 7 : 10;
}

int team_rules_spots_left(int team, int m)
{
    int cards[3];
    team_cards(team, cards);
    int left = 3 - team_rules_weight(cards);
    int c = m >= 0 && m < 3 ? cards[m] : -1;
    if (c >= 0 && card_used(c))
        left += team_rules_body_weight(hw_get(savedata_card(c), HW_BODY));
    return left;
}
