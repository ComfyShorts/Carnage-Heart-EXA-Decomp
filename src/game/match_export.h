/* Matchmaking's Transfer Match Data, without the screens (matchmake.c drives them):
 *   - Export: CExportMatchData (FUN_088edd0c), a Match Card with its teams and their
 *     OKE cards, saved as MATCH folder files (CSaveMngr type 7);
 *   - Import: FUN_088ee128 / FUN_088edd74 / FUN_088ee494, a file installed on the
 *     first free Match Card, its teams and OKEs on free team and OKE cards (status 3,
 *     "installed": they can't be edited);
 *   - Export Results: CExportRatingData (FUN_088eef54), the rating of an installed
 *     card's teams, saved encrypted in the RATE folder (CSaveMngr type 8).
 *
 * The file layouts are in docs/matchmaking.md ("Transfer Match Data"). */
#ifndef GAME_MATCH_EXPORT_H
#define GAME_MATCH_EXPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "savedata.h" /* MATCH_FILE_SIZE, RATE_FILE_SIZE */

#define MATCH_CARDS 16
#define MATCH_CARD_SIZE 0x394
#define MATCH_CARD_BASE 0x8F0   /* Battle Mode block + 0x8F0 */

/* Match Card i (the Battle Mode block's 16 CMatchMakeDataBase). */
uint8_t *match_card(int i);
/* CMatchMakeDataBase's ctor (FUN_08945aac): a slot's card before it is made. */
void match_card_defaults(uint8_t *c);
/* FUN_0889d888: the Match Cards in use. */
int match_cards_used(void);

/* FUN_088edd0c: card i as a plain (type 0) file. False when the card can't be
 * exported (the game's IsValid checks: 2-16 teams, each with a member, the OKE type
 * weights of each team 1-3, ...). */
bool match_export_build(int card, uint8_t out[MATCH_FILE_SIZE]);

/* FUN_088ecf68: a file's header is the game's (CEMD, version, counts in range). Its
 * team and OKE counts (+0x34 / +0x38) go to *teams / *okes when given. */
bool match_export_header_ok(const uint8_t *file, size_t size, int *teams, int *okes);

/* FUN_0895bbd8: whether the file fits: -1 when it does, else the CSaveMngr help
 * string id of what is full (0x22 Match Cards, 0x23 teams, 0x24 OKE cards). */
int match_export_room(const uint8_t *file);

/* FUN_088ee128: installs the file on the first free Match Card. Returns the card, or
 * -1 (bad file, no key for an encrypted one, or no room), nothing changed then. */
int match_export_import(const uint8_t *file, size_t size);

/* FUN_088eef54 type 1: the results of card i (an installed card whose entries all
 * came with ids), encrypted with the pack's key/rating.dat. False when the game's
 * checks refuse it. */
bool match_export_rating(int card, uint8_t out[RATE_FILE_SIZE]);

/* deleteMatch (FUN_08950954 -> CCardOperation's delete walk FUN_0889aac0): the card,
 * and for an installed card (status 3) also its installed teams and their installed
 * OKE cards (the game's warning, string 0x5D, says so; the walk itself isn't traced:
 * which cards it frees is the port's reading). */
void match_export_delete(int card);

#endif
