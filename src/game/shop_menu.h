/* The Shop (CShopFlow FUN_08a71dc8 / CShopMngr), opened from the Battle Mode top
 * menu: the categories with something for sale, each category's list with prices,
 * and buying with Victory Points. Hand-written from the functions named in
 * shop_menu.c; what is a stand-in is listed in docs/screens.md.
 *
 * Purchases go straight into the save (savedata.h): the money goes down, the part's
 * stock becomes 2 (owned) so OKE Configuration's lists offer it, and the "Other"
 * items take effect. */
#ifndef GAME_SHOP_MENU_H
#define GAME_SHOP_MENU_H

#include <stdbool.h>

/* CShopMngr::Initialize (FUN_08a73798) with its top menu (FUN_08a73d78). */
void shop_menu_open(void);

/* One step: 1 while the screen runs, 0 once the player leaves (or when nothing is
 * for sale: the game's shop closes at once then). */
int shop_menu_update(float dt);

/* The whole screen, background and help window included. */
void shop_menu_draw(void);

/* The OKE Weight the Shop's specs window shows for `body`: the body's weight plus its
 * full energy's, read from a blank card with only the body (FUN_088dceec), for tests. */
int shop_menu_body_weight(int body);

/* FUN_08a721a8: what buying Other item `id` (the table at 0x08c8a570) does: a map
 * made available, or a menu item switched on. */
void shop_apply_other(int id);

/* ---- the port's Shop unlock (not in the game; docs/mod-features/shop-unlocked.md) ----
 * When it's on, Battle Mode starts with everything the Shop sells already bought, for
 * free: every stock word at 1 (for sale) becomes 2 (owned), with the Other items'
 * effects. The Shop's own code is unchanged, so an item put on sale later (stock 1)
 * is sold as usual. Off by default (the game's own Shop); --unlock-shop or the
 * settings menu's "Unlock all Shop items" (main.c) turns it on. Returns the number of
 * items unlocked. In shop_unlock.c. */
extern bool shop_unlock_enabled;
int shop_unlock_all(void);

#endif
