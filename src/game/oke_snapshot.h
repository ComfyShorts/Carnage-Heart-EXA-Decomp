/* The OKE card's picture (hardware +0x2B0: 48 x 48, 256 colours at +0xBB0), the
 * close-up its card window shows.
 *
 * The game takes it in CDesignMngr modes 0xC / 0xD (FUN_088bce14 -> FUN_08a77758, then
 * FUN_088bc698 / FUN_088bc728 -> FUN_08a775a0): after leaving Hardware Setup,
 * Customization or Emblems on a card in use, it fills the screen's middle 0x60 square
 * with the card's background grey, draws the OKE there at close-up preset 3, halves
 * it to 48 x 48 and turns it into 256 colours for the card.
 *
 * The port draws the same view into the same square of the frame being drawn (the
 * screen's own drawing then covers it) and copies the square out with sceGuCopyImage
 * in the same packet; the copy is read two frames later, once the packet has run. Port-only: cards whose
 * picture is still blank (made in the port before it took pictures) are queued too. */
#ifndef GAME_OKE_SNAPSHOT_H
#define GAME_OKE_SNAPSHOT_H

#include <stdbool.h>

/* Draws and copies card `number`'s picture (call while drawing a frame, before the
 * screen); oke_snapshot_run finishes it. */
bool oke_snapshot_take(int number);
/* A card in use whose picture's palette is all zero. */
bool oke_snapshot_blank(int number);
/* Takes the picture on a coming frame. */
void oke_snapshot_queue(int number);
void oke_snapshot_queue_blank(void);
/* Finishes a picture copied two frames back, or takes one queued picture; call first in
 * a screen's draw. True while a picture is in progress. */
bool oke_snapshot_run(void);

#endif
