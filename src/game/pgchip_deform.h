/* Pull and Drag in Edit Chips (square on a cell): the game's CPgChipDeformArea and
 * CPgChipDeformElementSet, without any drawing. Hand-written from:
 *   CPgChipDeformArea: Create FUN_08a02c80, the scan of the 8 directions FUN_08a02f34,
 *     IsEnable FUN_08a02df8, the arrow's look FUN_08a02e4c, Deform FUN_08a02ec0.
 *   CPgChipDeformElementSet (the cells as elements): FUN_08a01304 / FUN_08a028b4 (built
 *     from the area), the index of a cell and its ring FUN_08a01dfc / FUN_08a02118 /
 *     FUN_08a0234c.
 *   CPgChipDeformElement (one way to deform, per direction): setup FUN_089fe3a8, the
 *     tries FUN_089fe1cc (kinds 4, 2, 3, 1 then 0), kind 0 (everything connected moves
 *     a cell) FUN_089ff964 / FUN_089ffbac / FUN_089ffda8, kinds 1-4 (the chip moves,
 *     its neighbours follow as needed) FUN_089fe7a0 / FUN_089fe8e0 / FUN_089feab0 /
 *     FUN_08a00720 / FUN_089feeac / FUN_089ff18c / FUN_089ff384 / FUN_089ff534, the
 *     start column FUN_08a0006c.
 * See docs/program-format.md ("Pull and Drag") for the rules in prose.
 *
 * Pull (an empty cursor cell): direction k takes the chip in the neighbouring cell k
 * into the cursor's cell. Drag (a chip under the cursor): direction k moves that chip
 * into the neighbouring cell k. Either way the chips' arrows keep pointing at the same
 * chips: other chips move along (at most one cell each) when an arrow would need to
 * stretch. Cells round the area (one cell out) count too: Returns may go there. */
#ifndef PGCHIP_DEFORM_H
#define PGCHIP_DEFORM_H

#include <stdbool.h>
#include <stdint.h>

#include "pgchip_edit.h"

#define PGCHIP_DEFORM_ELEMS 0x122 /* 15 x 15 + the ring (2 * 30 + 4) + one spare */
#define PGCHIP_DEFORM_MAP 0x121
#define PGCHIP_DEFORM_QUEUE 0x400 /* the node pool (FUN_08a02c80) */

/* A cell as the deform sees it (0x18 bytes in the game). */
typedef struct PgDeformElem {
    int8_t type;     /* the chip type; Return 0x35 (also a ring cell an arrow points into) */
    int16_t exit[2]; /* the cells the default and branch exits point into, -1 none */
    int16_t in[8];   /* the cells pointing into this one */
    int16_t dist;    /* the search's mark (0x7FFF: none) */
} PgDeformElem;

typedef struct PgDeformSet {
    int state;       /* 1: this direction works, 0: it doesn't, -1: not tried */
    int kind;        /* the kind that worked (0-4) */
    int flag;        /* 1: a chip lands where a Return was (the arrow's other palette) */
    int16_t from, to;
    int16_t map[2][PGCHIP_DEFORM_MAP]; /* the cell -> the element that ends up there */
    int16_t dummy;
} PgDeformSet;

typedef struct PgDeformNode {
    int16_t pos;
    int8_t dir;
    int16_t orig, t, depth;
} PgDeformNode;

typedef struct PgDeform {
    int w, h, start;
    PgDeformElem e[PGCHIP_DEFORM_ELEMS];
    PgDeformSet set[PGCHIP_DIRS];
    int mode, x, y; /* the last scan: 0 Pull, 1 Drag, and the cursor cell */
    PgDeformNode queue[PGCHIP_DEFORM_QUEUE];
    int qhead, qcount;
} PgDeform;

/* FUN_08a02f34: try the 8 directions round (x, y) of the area, Pull (mode 0) or Drag
 * (mode 1). Returns how many work, -1 if the scan can't be made. */
int pgchip_deform_scan(PgDeform *d, const PgChipArea *a, int mode, int x, int y);
/* FUN_08a02df8: direction k works. */
bool pgchip_deform_ok(const PgDeform *d, int k);
/* FUN_08a02e4c: direction k's arrow in its other palette (a chip lands on a Return). */
bool pgchip_deform_flag(const PgDeform *d, int k);
/* FUN_08a02ec0: deform the area (the same one that was scanned) in direction k. False
 * (the area unchanged) when it can't. */
bool pgchip_deform_apply(PgDeform *d, PgChipArea *a, int k);

#endif
