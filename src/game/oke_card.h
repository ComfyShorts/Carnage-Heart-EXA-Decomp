/* COkeCard: one card as the game draws it in its lists, a strip of three bands (the
 * weight line, the name, the hardware with the OKE's picture, its emblem and the
 * equipment icons). See oke_card.c. */
#ifndef GAME_OKE_CARD_H
#define GAME_OKE_CARD_H

#include <stdbool.h>

#define OKE_CARD_W 0x9E

/* Draws card `number` at (x, y), highlighted when `selected`; returns its height. */
int oke_card_draw(int number, int x, int y, bool selected);

/* The weight band's program mark (drawWeightLine): 0xFE "Manual" when a program
 * reads the pad, 0xFD "Auto" when the programs hold any other chip, 0 when they're
 * empty; also 0 for an unused card. */
int oke_card_program_mark(int number);

#endif
