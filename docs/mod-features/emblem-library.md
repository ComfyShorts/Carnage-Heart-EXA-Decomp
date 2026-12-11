# Emblem Library (save your own emblems)

**Partly in the original game.** The PSP game's emblem editor can already *import*
your own pictures: in **Sample**, the **Import Emblem** button shows a second row of
pictures read from the memory stick folder `PICTURE/CHE/`. But the game can't *save*
an emblem there; on a PSP you had to make the files on a PC. The port adds:

- **Save Emblem** (port feature): writes the emblem you are drawing into the library
  folder, so it shows up in the Import Emblem row at once, for any OKE card or team.
- **A Custom button** (port feature): a small purple **Custom** button between the
  canvas and the small emblem picture opens your saved emblems straight away, without
  going through Sample. To make room, the small emblem picture next to it sits 6 pixels
  further right than in the PSP game.
- **Import** (port feature, its own page: [emblem-picture-import.md](emblem-picture-import.md)):
  a blue button under Custom opens your PC's file picker to bring in any PNG or BMP.
- **A library folder without a memory stick** (port feature): the port normally runs
  without a memory stick folder, so Import Emblem used to show nothing. Now it reads
  `data/emblem-library/` (beside `CarnageHeartEXA-PC.exe`) when no `--ms` folder is set.

## How to use it

1. Open an emblem editor: **OKE Configuration > Emblems** (or a team's emblem).
2. Draw your emblem.
3. Pick the **Sample** tool (the last button of the tool column). The row under the
   OKE view shows the game's preset emblems.
4. Press **Save Emblem**. The picture is saved as `emblem-0001.bmp` (then 0002, 0003
   ...), the row switches to your saved emblems with the new one selected, and the help
   window says the file name.
5. To use a saved emblem later (on any card): click the **Custom** button (or press
   **S** / triangle while on the tool column), pick it with left / right and confirm.
   The long way works too: **Sample**, then **Import Emblem**. As with the presets, the picture you are
   working on is replaced (Undo brings it back).
6. **Import Emblem** in the saved row goes back to the presets ("Preset Emblems").

| Action | Keyboard | Gamepad | Mouse |
|---|---|---|---|
| Open your saved emblems (Custom button) | **S** while on the tool column | Triangle (north button: Xbox Y) on the tool column | Click **Custom** (also while drawing) |
| Delete the chosen saved emblem (in the Custom row; asks Yes / No first) | **Q** | L | Click **Delete** in the guide line, then Yes |
| Save Emblem (in either row) | **A** | Square (west button: Xbox X) | Click **Save Emblem** in the guide line under the canvas |
| Switch presets / your saved emblems (Import Emblem) | **S** | Triangle (north button: Xbox Y) | (no mouse button) |
| Move along the row | Left / Right arrows | D-pad left / right | Point at a picture; click the arrows at the ends; Shift + wheel |
| Use the chosen emblem | Confirm key | Circle | Click the picture |
| Back to the tools | Back key | Cross | Right click |

The keys are the port's defaults; if you rebound square or triangle in `controls.ini`
or F1 > Controls, the guide line shows your keys.

## The folder

- Normal (portable) install: `data/emblem-library/` beside `CarnageHeartEXA-PC.exe`. Made the
  first time you save.
- With `--ms DIR` (a folder playing the PSP's memory stick): `DIR/PICTURE/CHE/`,
  the same folder the PSP game uses.

The row shows the `.bmp` files of the folder in name order, up to **50** (the game's
limit). Save Emblem refuses when 50 are there; move some out of the folder first.
To delete a saved emblem, pick it in the Custom row and press **Delete** (Q / L, or
click it in the guide line); a Yes / No question comes first, and the file is removed
from the folder for good (it doesn't go to the Recycle Bin). To rename them, use
Explorer: they are ordinary files.

## The files

Each emblem is a plain 32 x 32, 16-colour `.bmp` (630 bytes). You can open it in any
picture viewer, and you can copy it to a real PSP's (or PPSSPP's) `PICTURE/CHE/` folder
to import it there. You can also make your own in a paint program: save as a
**16-colour bitmap, 32 x 32 pixels**, into the folder.

Transparency: the emblem palette has an alpha (the **A** bar in the RGB window). A BMP
can't normally hold it, so the port writes each colour's alpha into the palette's
spare byte and marks its own files (`CH` in the header's reserved bytes). The port
reads the alpha back from its own files. Pictures from a paint program (no mark) load
with every colour solid, as the PSP game does; the PSP game also loads the port's files
solid.

## Limits

- If the folder is empty, the Custom button opens an empty row and the help says
  "No saved emblems yet"; press Save Emblem there to save the one you are drawing.
- Saved emblems have no names; the file name is the only label.
- No rename inside the game (use Explorer).
- The help text for Save Emblem is the port's own English text.
- Tested in the port's cloud runs (save with the key and with a mouse click, load a
  saved emblem back, a numbered second save). **Not tested on Windows**, and the
  `--ms` folder path is **not tested**.
