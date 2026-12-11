# Mini-map drag (scroll the chip grid from the mini-map)

**Not in the original game.** In Software Setup's grid (OKE Configuration → Software
→ Edit Chips) the game shows a mini-map at the top right: the chips as small coloured
squares, the cursor's cell framed in orange, and a **white frame** for the part of the
grid that is on screen. In the game the frame only follows the cursor. The port lets
you move it with the mouse, so you can look anywhere in a big grid at once.

## How to use it

| Mouse | What it does |
|---|---|
| **Left button down inside the white frame, then drag** | The frame follows the pointer and the grid scrolls with it, as long as the button is held |
| **Left click (or press and drag) on the mini-map outside the frame** | The frame jumps so its middle is under the pointer, then follows the pointer while the button is held |

It works wherever the grid has its cursor: Edit Chips, the exits step, Select Area,
Select Individually, moving / copying a block, pasting a macro, Move Start Location,
Pull and Drag.

## What happens afterwards

- The view **stays where you left it**. The cursor does not move.
- As soon as the cursor moves (arrow keys / d-pad, a click on a cell, a chip dragged,
  and so on) the grid scrolls back to keep the cursor on screen, as the game always
  does. So to work where you scrolled, **click a cell there**: the cursor goes to it
  and the view stays.
- Changing the zoom (**SELECT**: Right Shift by default) also brings the view back to
  the cursor.

## Limits

- The frame goes as far as the cursor alone could scroll the grid (the first column
  or row at one edge, the last at the other), no further.
- With the port's zoom out ([chip-grid-zoom.md](chip-grid-zoom.md)), a side of the
  grid that fits on screen is centred and doesn't move; only the other side drags.
- The keyboard and pad can't move the frame (only the mouse).
- Tested in the cloud on a 6 x 6 grid at 100 % and 75 %. **Not tested** on the
  15 x 15 grid with its two sub areas, and not tested on Windows.
