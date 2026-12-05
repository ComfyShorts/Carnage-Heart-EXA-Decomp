/* The port's Shop unlock: not in the game. See shop_menu.h and
 * docs/mod-features/shop-unlocked.md.
 *
 * Everything the Shop has for sale (stock 1) is bought for nothing: the stock word
 * becomes 2 (owned), as the Shop's own purchase (FUN_08a733ac) makes it, and an Other
 * item's effect is applied as buying it would (FUN_08a721a8: shop_apply_other). No
 * Victory Points are spent. The Shop itself is left as the game has it, so an item
 * put on sale later (stock 1, e.g. by a mod) still shows and sells there. */
#include "shop_menu.h"

#include <SDL3/SDL.h>

#include "oke_parts.h"
#include "savedata.h"

bool shop_unlocked_by_default = true;

int shop_unlock_all(void)
{
    /* The Shop's categories 0-7 are the stock groups; 6, Program Chip, it never
     * offers (FUN_08a73d78), so chips are left alone. */
    static const struct { int group, count; } k_groups[] = {
        {STOCK_BODY, OKE_BODIES},          {STOCK_CPU, OKE_CPUS},       {STOCK_ARMOR, OKE_ARMORS},
        {STOCK_ADD_ARMOR, OKE_ADD_ARMORS}, {STOCK_WEAPON, OKE_WEAPONS}, {STOCK_OPTION, OKE_OPTIONS},
        {STOCK_OTHER, 0x1F},
    };
    int n = 0;
    for (unsigned g = 0; g < sizeof k_groups / sizeof k_groups[0]; g++)
        for (int id = 0; id < k_groups[g].count; id++) {
            if (savedata_stock(k_groups[g].group, id) != 1)
                continue;
            savedata_set_stock(k_groups[g].group, id, 2);
            if (k_groups[g].group == STOCK_OTHER)
                shop_apply_other(id);
            n++;
        }
    SDL_Log("[shop] unlocked by default: %d item(s) that were for sale are now owned (--shop-locked turns this off)", n);
    return n;
}
