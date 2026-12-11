# The mouse in the chip grid

**Not in the original game.** The PSP has no mouse. In Software Setup (OKE
Configuration → Software) the port lets you build programs with the mouse as well as
with the keyboard and gamepad, which work as before. This is PR 3 of the
keyboard-and-mouse plan in `docs/DESIGN.md`; the menus' mouse is in
[mouse-menus.md](mouse-menus.md).

## The grid

| Mouse | What it does |
|---|---|
| **Left click** on a cell | Moves the cursor there (with the cursor sound) |
| **Left click** on the cell the cursor is already on | Circle: on a blank cell the chip picker opens, on a chip its settings (or its exits) |
| **Drag** a chip (press on it, move, let go over another cell) | Moves the chip there, in the same area or another one. While you drag, the chip follows the pointer, its old cell is drawn pale and the cell it would go to is framed. A blank cell or a **RETURN** takes it (the RETURN is replaced, as the menu's Move replaces it). Onto a cell that holds any other chip: the error sound, nothing moves. The move can be undone with the menu's Undo, like any edit |
| **Right click** | Cross (back) |
| **Wheel** | Up / down, one cell per notch |
| **Shift + wheel**, or tilting the wheel / swiping sideways on a touchpad | Left / right, one cell per notch (Shift with the wheel turned down goes right) |
| **Middle button** held on a cell | Square held: the game's **Pull** (blank cell) or **Drag** (a chip). The cursor goes to that cell first and the arrows appear. See "Pull and Drag" below |

While the left button is down on a cell the grid holds still, so the cells can't slide
under the pointer; a press that doesn't move the pointer (more than 3 pixels) is a
click, never a drag. (In the first Windows test a click on a cell near the edge
scrolled the grid under the still pointer and the release dropped the chip elsewhere.)

So a chip goes in with two clicks on a blank cell (the first moves the cursor, the
second opens the picker), then a click on the chip you want.

The same clicks work in the grid's other steps:

- **Exits** (after placing a chip or confirming its settings): click any cell next to
  the chip, or further away in that direction, to point the arrow that way (the
  branch arrow while you set the branch). Click the chip itself to finish (circle).
- **Select Area:** pick it in the menu, then press on the cell where the area starts,
  drag to its other corner and let go: the Move / Copy / Delete / Save Macro menu
  opens. A click without dragging takes that one cell. The area keeps to the area it
  started in (main or sub program). No chip is dragged in this step.
- **Select Individually** (triangle): click a cell to move the cursor there, click the
  cursor's cell for the Move / Copy / Delete / Save Macro menu. Picking or unpicking a
  chip is still triangle.
- **Moving or copying a block, pasting a macro:** click where it should go, then
  click there again to put it down.
- **Move Start Location:** click a cell of a column to move START there; click the
  START cell to finish.

The title band, the button guide and help line and the mini-map at the top right keep
their clicks: a click on them never reaches the cells under them. The mini-map's own
drag (move the white frame to scroll the grid) is on its page,
[minimap-drag.md](minimap-drag.md).

## Pull and Drag with the mouse

Pull and Drag are the game's (square held in Edit Chips, see `docs/program-format.md`,
"Pull and Drag"); only the mouse way of doing them is the port's.

1. Hold the **middle button** (the mouse wheel pressed in) on a cell. On a blank cell
   arrows show which chips next to it can be pulled in; on a chip they show where it
   can be dragged. (Holding square, the A key by default, works the same way: the
   pointer then picks the direction too.)
2. Still holding, move the pointer:
   - **Pull:** onto the chip you want to pull in. It moves into the cell at once.
   - **Drag:** onto the cell next to the chip where it should go. It moves there at
     once.
   - Back onto the cell you started on: takes it back (the game's opposite
     direction).
   Only a cell next to the one you started on counts; elsewhere nothing changes.
3. Let go of the button to keep it. The menu's Undo takes it back afterwards, as in
   the game.

Without a middle button (most touchpads): hold the square key (A) and point with the
pointer, or use the arrow keys as on the pad (two arrow keys together make a diagonal).

## The windows over the grid

- **Chip picker:** point at a chip to move the cursor to it, click it to pick it
  (circle). Click a tab (Process, Conditional Branch...) to change the page. Only the
  two rows in full view; the wheel scrolls.
- **Chip settings menu** (Weapon Number, Confirm...): point to move, click to open
  the item or Confirm.
- **Value lists:** point to move, click to choose. In Assign Button's checklist a
  click ticks or unticks the button (triangle's job); finish with circle (Enter) or
  right click to cancel.
- **Copy from Card's card list, Change Counter Name's counters, the macro lists:**
  point to move, click to pick. Counter names: the keyboard opens empty when the
  counter has a default name (CNT-A...), because those names hold a "-" that the
  game's own check (A-Z and 0-9 only) refuses; lower-case letters typed on the PC
  keyboard count as capitals.
- The Software Setup menu, the Move / Copy / Delete / Save Macro menu, Example
  Solution's list and the Yes / No questions already took the mouse (mouse-menus.md).

## Limits

- The number dials (for example a distance) take only the wheel (up / down changes
  the digit) and the keys; their arrows can't be clicked.
- Specify Range, Move Reticle's direction and elevation dials and the 3D views take
  only the wheel (up / down) and the keys; dragging them comes later, if wanted.
- The grid can't be dragged to scroll it; the wheel and Shift + wheel move the
  cursor, and the grid follows the cursor as with the pad.
- Ctrl + wheel does not zoom; the zoom is still SELECT ([chip-grid-zoom.md](chip-grid-zoom.md)).
  The clicks work at every zoom level.
- A drag moves one chip. To move several, use Select Area or Select Individually and
  Move, as in the game.
- Moving a chip doesn't reconnect the arrows that pointed at it, as the game's Move
  doesn't: the help line says when chips are left unconnected.
- The mini-map is dragged, not clicked for the cursor: see [minimap-drag.md](minimap-drag.md).

## Where it lives

- `src/game/mouse.c`: `mouse_take` (a click without the circle press),
  `mouse_confirm`, `mouse_dragging` / `mouse_release` (drags).
- `src/game/oke_soft.c`: the cells as targets (`draw_area`), `grid_mouse` and
  `drop_chip`, each mode's handling, the chip picker, card / counter / macro lists.
- `src/game/oke_param.c`: the settings menu and the value lists.
- `src/game/oke_soft.c`: `middle_pressed`, `deform_mouse` (Pull / Drag); the rules in
  `src/game/pgchip_deform.c`; `mouse_middle_held` in `src/game/mouse.c`.
- Test: `ctest -R mouse_input` (takes, releases, drags), `ctest -R chip_deform`. For
  scripted runs: `chexa-pc --drag N X Y M X2 Y2` (press at X, Y on frame N, let go at
  X2, Y2 on frame M; `--mdrag` the middle button), `--hold N F square` (square held F
  frames), besides `--click` / `--mouse` / `--wheel`.
