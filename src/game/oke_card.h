/* COkeCard: one card as the game draws it in its lists, a strip of three bands (the
 * weight line, the name, the hardware with the OKE's picture, its emblem and the
 * equipment icons). See oke_card.c. */
#ifndef GAME_OKE_CARD_H
#define GAME_OKE_CARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OKE_CARD_W 0x9E

/* FUN_089eebc0: the card's name, or its body's when it has none; "" when unused. */
void oke_card_label(int number, char *out, size_t n);

/* Draws card `number` at (x, y), highlighted when `selected`; returns its height. */
int oke_card_draw(int number, int x, int y, bool selected);
/* The same from a record that may not be a saved card (a battle's OKE, as the result
 * screen's FUN_088c04f4 draws them), named `label`; slot 0-5 keeps its pictures apart. */
struct OkeDataBase;
int oke_card_draw_record(const struct OkeDataBase *rec, int slot, const char *label, int x, int y, bool selected);

/* The weight band's program mark (drawWeightLine): 0xFE "Manual" when a program
 * reads the pad, 0xFD "Auto" when the programs hold any other chip, 0 when they're
 * empty; also 0 for an unused card. */
int oke_card_program_mark(int number);

/* COkeCardNumber (FUN_089e6a28): the card, then its number + 1 in two white number
 * pictures at (+3, +3) (CDrawNumeric, 2 digits with leading zeros). */
int oke_card_draw_numbered(int number, int x, int y, bool selected);
/* Network Play's numbering (the simulation OKEs after the six network cards). */
void oke_card_set_net(bool net);

/* The card's OKE picture (48 x 48) drawn into w x h, as the team card draws its
 * members (FUN_08acbf3c); nothing for an unused card. */
void oke_card_draw_picture(int number, int x, int y, int w, int h, uint32_t color);

/* COkeCardSelectMngr's grid of cards (FUN_089e9618 / FUN_089eaa08 / FUN_089e9048):
 * two columns 0xA0 apart from x 0x91, rows 0x58 apart from y 0x30, two rows in view
 * (the third shows below under the help window); the cursor (part 0xB6) 0x9E x 0x57
 * on the card; the scroll bar (part 0x42) at the screen's right from y 2, 0xE0 high,
 * in rows. */
typedef struct OkeCardGrid {
    int count;   /* cards in the grid */
    int cursor;  /* the card under the cursor */
    int top;     /* the first row in view */
} OkeCardGrid;

/* Up / down move a row, left / right a column; holding repeats, and a fresh press past
 * either end wraps (FUN_089eaa08). True when the cursor moved. */
bool oke_card_grid_move(OkeCardGrid *g);
/* Puts the cursor on `card` and its row in view. */
void oke_card_grid_set(OkeCardGrid *g, int card);
/* Draws the cards in view, the cursor and the scroll bar. `number_of(i)` gives the
 * card shown in cell i (NULL: card i). */
void oke_card_grid_draw(const OkeCardGrid *g, int (*number_of)(int cell), bool keys);

#endif
