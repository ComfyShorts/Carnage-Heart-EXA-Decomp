# The mouse in the emblem editor

**Not in the original game.** The PSP has no mouse. In the emblem editor (OKE
Configuration → Emblems, and a team's emblem) the port lets you draw with the mouse as
well as with the keyboard and gamepad, which work as before. This is PR 4 of the
keyboard-and-mouse plan in `docs/DESIGN.md`; the menus' mouse is in
[mouse-menus.md](mouse-menus.md), the chip grid's in [mouse-chip-grid.md](mouse-chip-grid.md).

## Tools and colours

| Mouse | What it does |
|---|---|
| **Point** at a tool in the left column | Moves the column's cursor to it |
| **Left click** a tool | Picks it (as circle). While you draw with another tool, a click on the column switches straight to the clicked tool |
| **Left click** a colour of the palette under the canvas | Makes it the drawing colour (as L / R) |
| **Right click** off the canvas | Cross (back) |
| **Wheel** | Up / down (the tool column, or the cursor on the canvas) |

## Drawing on the canvas

While a drawing tool is open, the pointer over the canvas is the cursor.

| Tool | Mouse |
|---|---|
| **Pencil** | Hold the **left** button and move to draw in the current colour (no need to press circle first). One stroke is one Undo step |
| **Line, Rectangle, Oval** | Press at the first point, drag to the second and let go. Or click the first point, then click the second. A **right click** before the second point drops the first one |
| **Paint** | Click to fill |
| **Pencil, Paint, and Line / Rectangle / Oval before their first point** | Hold the **right** button and move to erase (as square held) |

## Select Area (Move / Copy / Delete)

Start a range with **triangle** as before (the mouse has no button for it). Then:

1. Press on the canvas where the range starts, drag to its other corner and let go.
   The Move / Copy / Delete column opens.
2. Point at Move / Copy / Delete and click one.
3. For Move and Copy: drag the lifted range by any of its pixels to where it should
   go, then click on it (without moving it) to put it down. Triangle still flips it,
   L / R still turn it, and a right click takes it back (cross).

## Other windows

- **Samples (Sample)** and the user's pictures (triangle there): point at a picture to
  move the cursor, click it to take it; click the arrows at the ends to scroll the
  strip (or use Shift + wheel). In either strip, click **Save Emblem** in the guide line
  to save the picture to the Emblem Library ([emblem-library.md](emblem-library.md)).
- **Placement:** point at place 1, 2 or 3 to move to it (the OKE view turns to it),
  click to switch it on or off.
- **Palette (RGB):** point at a row (R, G, B, A) to move to it; click or hold the left
  button on a bar to set the value where the pointer is. A click on another colour of
  the palette under the canvas switches to that colour. Circle (Enter) closes it.
  The same colour window in Customization (the OKE's paint) takes the mouse the same
  way.
- **Delete Image?** Yes / No: click one.
- **The OKE view on the right:** press the **left** button on it and drag to turn it,
  as the stick (or I / J / K / L) does: about 40 pixels of the game's 480-wide screen
  is the stick pushed all the way, and like the stick it turns only a little (as in the
  PSP game) and springs back to the place's view when you let go. Works wherever the
  stick turns it (the tools, drawing, Placement, Sample).

## Limits

- Select Area still starts with triangle (or its key).
- The flip (triangle) and turn (L / R) of a lifted range have no mouse buttons.
- Not tested on Windows; tested in the port's cloud runs.

## Where it lives

- `src/game/oke_emblem.c`: the canvas as one target that also takes the right
  button (`mouse_target_ex`), the pointer's pixel (`pointer_pixel`), strokes drawn as
  lines between frames (`mouse_stroke`), each mode's handling, the tool column, palette,
  strip and placement targets.
- `src/game/oke_custom.c`: the colour window's rows and bars (`color_edit_update`).
- `src/game/mouse.c`: `mouse_target_ex` (a right press there isn't cross),
  `mouse_held` (a button held after going down on an item).
- Scripted runs: `chexa-pc --drag N X Y M X2 Y2` and `--rdrag` (the right button).
