# Chip grid status box (Software Setup)

**Not in the original game (a stand-in).** This is a small box the port draws under
the mini-map at the top right of the chip grid. The code calls it "the port's stand-in
box": the game shows the area and the chip in its own way, which the port hasn't
copied yet. Exactly how the game shows them is **not confirmed** (the code comment
suggests a line over the help text).

## What it does

While you edit chips, the box shows:

- where the cursor is: the sub-area's name (the main area has none) and the cell as
  (column, row), counted from 1;
- the name of the chip under the cursor;
- an error line, in red, when the chip there has a problem (the error text itself is
  the game's own, read from your EBOOT);
- the chip grid's zoom level, for example `Zoom 100 %  (SELECT)` (see
  [chip-grid-zoom.md](chip-grid-zoom.md)).

## How to use it

There is nothing to press. It appears by itself in **OKE Configuration → Software →
Edit Chips** and the other grid modes.

## Limits

- It can't be turned off.
- Its place, size and colours are the port's choice, not the game's.

## Where it lives

- Code: `src/game/oke_soft.c` (the status box drawing, near `Zoom %s  (SELECT)`).
- Notes: `docs/screens.md`, Software Setup, "The chip areas" row.
