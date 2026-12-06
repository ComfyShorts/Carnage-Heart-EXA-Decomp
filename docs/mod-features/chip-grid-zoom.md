# Chip grid zoom (Software Setup)

**Not in the original game.** The PSP game always shows the chip grid at full size
(`CPgChipWnd::Create`, `FUN_08a25f84`, scale 1.0, and nothing changes it). The port adds
zoom levels so you can see more of your program, or all of it, at once.

## What it does

While the chip grid is on screen, each press of **SELECT** steps to the next zoom level:

1. **100 %**: the game's own view (the default).
2. **75 %**
3. **50 %**
4. **33 %**
5. **Fit**: the whole program (the main area and both sub-programs) on one screen.

Then it goes back to 100 %. A small program skips the levels it doesn't need (a 6 x 6
program goes 100 / 75 / 50 / Fit).

- While zoomed out, the current level shows in the button-hint strip above the help
  line, at its right end, for example `SELECT Zoom 50%`. At 100 % nothing is shown, so
  the screen looks like the game's (changed in PR 3 of the chip editor screens; it used
  to show `SELECT Zoom 100%` all the time). When the game's own hints for that cell are too
  long to leave room (a branch chip: Select Individually, Drag, Rotate Branch, Rotate
  Destination), it sits one line higher, still at the right. The game's button sheet
  has no SELECT button picture, so SELECT is written as text. (Before this change it
  was in the dark info box at the top right.)
- When zoomed out, moving the cursor still scrolls the grid the way the game does. A
  side that fits on the screen is centred.
- The mini-map's white frame (the part of the grid you can see) grows with the zoom.
- The level is kept when you leave Software Setup and come back, until you close the
  game. It is not saved to a file.

## How to use it

Go to **OKE Configuration → Software → Edit Chips**, then press SELECT.

| Input | Button |
|---|---|
| Keyboard | **Right Shift** (the default SELECT key) |
| Gamepad | **Back / View** (SDL name `back`). On the 8BitDo Pro 3 this is the **Select** button (the `-` button) |
| PSP button | SELECT |

If you rebound SELECT in `controls.ini`, use your own key. See
[controls-and-rebinding.md](controls-and-rebinding.md).

SELECT zooms in these Software Setup modes, which are the ones that show the grid with
its cursor:

- Edit Chips (moving the cursor over the grid);
- picking chips one by one (the triangle selection);
- Select Area;
- placing a moved or copied block;
- Move Start Location.

It does nothing in Software Setup's menu, the chip list or the parameter windows.

## Why SELECT is safe to use here

No Software Setup screen in the game reads SELECT or START (checked in the Ghidra
export: Edit Chips, `FUN_08a7d644`, reads cross, circle, triangle, square, L and R).
So the zoom takes nothing away from the game's own controls.

## Limits

- At **Fit**, a 15 x 15 program's cells are about 10 pixels in the PSP's 480 x 272
  picture (20 on the default 2x window). The shape, colours and arrows of the program
  are readable; the chip faces are hard to make out.
- The level is not saved in the config file.
- Where Fit puts the grid depends on the title band's height as the port draws it
  (24 pixels). That height is the port's guess.

## Where it lives

- Code: `src/game/oke_soft.c` (`soft_zoom_*`, `zoom_mode`, the SELECT check in the
  update, the hint in `draw_key_guide`).
- Test: `ctest --test-dir build/pc-m32 -R soft_zoom` (no game files needed).
- Design notes: `docs/DESIGN.md`, "Plan: zoom levels for the chip grid".
- Added in PR #5 (commit `4058882`).
