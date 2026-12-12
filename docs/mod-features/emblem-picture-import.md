# Import a picture from your PC as an emblem

**Not in the original game.** The emblem editor gets an **Import** button that opens
your computer's file picker. Choose any PNG or BMP picture: the port fits it into an
emblem (32 x 32 pixels, 16 colours), puts it on the canvas and saves it to the
[Emblem Library](emblem-library.md), so it also appears under **Custom**.

## How to use it

1. Open an emblem editor: **OKE Configuration > Emblems** (or a team's emblem).
2. Click the blue **Import** button (under the purple **Custom** button, left of the
   small emblem picture), or press **A** / Square while the cursor is on the tool
   column.
3. The Windows file picker opens. Pick a `.png` or `.bmp` file and press **Open**.
   (Cancel closes it and nothing changes.)
4. The picture appears on the canvas, and the row under the OKE view shows your saved
   emblems with the new one framed. The help says the file name it was saved as
   (`emblem-NNNN.bmp`).
5. Touch it up with the drawing tools if you like, then leave the editor with the back
   key as usual to keep it on the OKE card. **Undo** takes the import back.

| Action | Keyboard | Gamepad | Mouse |
|---|---|---|---|
| Import a picture | **A** on the tool column | Square (west button: Xbox X) on the tool column | Click **Import** |

The guide line under the canvas shows `S Custom  A Import` (your own keys if you
rebound them).

## What happens to the picture

An emblem is always **32 x 32 pixels with 16 colours**. The port converts:

- **Size:** the longer side is scaled to 32 pixels and the shape is kept; the picture is
  centred and the space left over is clear. Each emblem pixel is the average of the part
  of the picture it covers, so big pictures shrink smoothly. A 32 x 32 picture is used
  pixel for pixel.
- **Colours:** a picture with 16 colours or fewer keeps its exact colours. Otherwise the
  port picks the 16 colours that best fit it (median cut) and uses the nearest one for
  each pixel. Photos and gradients lose detail: simple, bold pictures work best.
- **Transparency:** pixels that are more than half see-through become the first
  palette colour (the leftmost box under the canvas), made clear (A = 0); then the
  picture has 15 colours for the rest. The canvas shows clear pixels as black. How a
  clear colour looks on the OKE model is the game's own handling of the A value
  (**not checked** for imported pictures).
- **Colour range:** like the game's samples, the colours are kept within the range the
  editor's RGB bars can show (very dark or very bright colours move slightly towards
  the middle).

**Best results:** draw your picture at 32 x 32 with 16 colours or fewer and save it as
PNG. It then comes in exactly.

## Limits

- PNG and BMP only (SDL reads those). JPG, GIF and WebP are not supported: save them as
  PNG first.
- The file picker is Windows' own window. In full screen the game may lose focus while
  it is open (**not tested**).
- While the picker is open the game keeps running; the Import button pulses until you
  pick or cancel.
- If the Emblem Library already has 50 pictures, the picture still goes onto the
  canvas but is not saved to the library (the help says so).
- Tested in the port's cloud runs (a 200 x 120 PNG with a clear corner, through the
  `CHEXA_EMBLEM_PICK` test setting that skips the picker) and by the
  `emblem_library` test. **Not tested on Windows**, and the Windows file picker
  itself is **not tested**.

For testing without a desktop: setting the environment variable
`CHEXA_EMBLEM_PICK=C:\path\picture.png` makes Import use that file instead of opening
the picker.
