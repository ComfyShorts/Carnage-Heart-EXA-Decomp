/* The help line's sentence for a program chip (MakePgChipHelp, FUN_08a96f9c): "Fire
 * 10 shot(s) of Weapon 1 in Normal Mode." and the like. See chip_help.c. */
#ifndef GAME_CHIP_HELP_H
#define GAME_CHIP_HELP_H

#include <stdbool.h>
#include <stddef.h>

#include "okedb.h"
#include "pgchip.h"

/* Writes the sentence for `c` into `out`. `edit` is Edit Chips (the game's mode 3),
 * where Move and Rotate leave out their third line; `sw` names the counters (NULL:
 * the default names). False (and "") for a type without one. */
bool chip_help_text(const PgChipCommand *c, bool edit, const SoftwareDataBase *sw, char *out, size_t n);

#endif
