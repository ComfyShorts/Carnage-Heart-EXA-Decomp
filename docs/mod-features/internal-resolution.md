# Internal resolution and anti-aliasing

**Not in the original game.** The PSP draws the game at 480 x 272. With this option the
port also draws it 2 to 8 times larger for the window (up to 8x with the GPU renderer,
the default; up to 4x with Software), so 3D edges, the OKE models,
the maps and the menus' text are sharper on a big screen. Anti-aliasing (supersampling)
draws it larger still and averages it down, so edges are smooth instead of stepped.

Both are **off by default**: the picture is then exactly the PSP's.

## How to use it

1. Open the settings menu: **F1**, or **START + SELECT** together on the gamepad.
2. Go to **Settings > Graphics**, the **Resolution** section on the right.
3. **Internal resolution:** 1x (480 x 272, the PSP's), 2x (960 x 544), 3x (1440 x 816),
   4x (1920 x 1088), 5x (2400 x 1360), 6x (2880 x 1632), 7x (3360 x 1904) or 8x
   (3840 x 2176, a 4K screen). 5x and above are for the GPU renderer: with Software they
   draw at 4x (the menu says "GPU only: 4x here").
4. **Anti-aliasing:** Off, 2x, 3x or 4x (supersampling). The limits, with anti-aliasing
   lowered first to fit:
   - GPU: internal resolution x anti-aliasing at most 16. 8x with 2x draws 7680 x 4352;
     8x with 3x becomes 8x with 2x; 4x with 4x is allowed.
   - Software: internal resolution at most 4, anti-aliasing at most 3, the two
     multiplied at most 8 (4x with 3x becomes 4x with 2x), as before.
   Under the two lists the menu shows what is really used ("In use: ..."), the size
   it's drawn at, and for the GPU about how much graphics memory it takes (orange above
   1 GB). If the graphics card can't make a picture that big, a red note says so and the
   game is shown at 1x until you lower it.
5. Both work at once (from the next frame) and are saved in `settings.ini` when the
   menu closes:

```ini
[graphics]
resolution = 6 # internal resolution: 1 = the PSP's 480 x 272, up to 8 (software: 4)
antialiasing = 1 # supersampling: 1 = off, 2, 3 or 4 (lowered to fit the limits)
```

Tips:

- Pick the internal resolution nearest your window: 2x-4x for a 1080p window (4x is
  exactly 1920 wide), 6x for 1440p, 8x for 4K. Above the window's size the picture is
  scaled down, which smooths it a little like anti-aliasing; anti-aliasing does that
  better for the same cost.
- For a 1080p screen on an RTX 3060-class card, 4x with 2x anti-aliasing (drawn at
  3840 x 2176) ran at a steady 60 in the owner's 1v1 test before this change. 6x and 8x
  with anti-aliasing are **not tested on a real GPU yet**.
- Turn on **Show the frame rate** (same page) and play a big battle. If it drops under
  60, lower the internal resolution or anti-aliasing.
- **Picture filter** (same page) still applies when the picture is scaled to the
  window: Smooth or Pixel art look best when the window isn't an exact multiple.

## What it costs

**GPU renderer (the default):** the graphics card draws the picture, so the cost is
graphics memory and the card's drawing speed, not the CPU. About: 4x 40 MB, 6x 90 MB,
8x 170 MB, 8x with 2x anti-aliasing 630 MB (the menu shows the figure for your
choice; a rough guess at the textures the port makes, not counting the game's own
textures or the driver's). Any graphics card with 2 GB or more should fit them; an
RTX 3060 has 12 GB. Not measured on a real card yet.

**Software:**

The game is drawn by the CPU (the port's own copy of the PSP's graphics chip), so every
extra pixel is CPU work. 2x is about 4 times the drawing work, 3x about 9 times, 2x with
2x anti-aliasing 16 times. Measured in the cloud on 4 threads (a test drawing, not the
game): 1x 4.3 ms a frame, 2x 17 ms, 3x 33 ms. A real battle at 2x on your PC is **not
tested yet**: try it and watch the frame rate. More CPU threads help (Drawing threads,
same page).

## What changes and what doesn't

- **Sharper:** everything the game draws straight onto the screen: 3D models, maps,
  effects, menus, text.
- **Not sharper (yet):** pictures the game draws first and then uses as a texture, such
  as emblems and card pictures. They look as on the PSP inside the sharper picture.
- **Movies** and anything else the game writes to the screen itself are shown as on
  the PSP, enlarged.
- **The game itself is unchanged.** The PSP-size picture is still drawn alongside,
  exactly as before, and that is what the game reads back, copies and saves. Screenshots
  with `--shot` are still 480 x 272; `--window-shot` saves the window as shown.
- Lines and single points keep their PSP size (they are drawn thicker at higher
  resolutions).

## Where it lives

- `src/platform/ge.c`, "internal resolution": the large copies ("shadows") of the
  buffers the game displays, drawn alongside VRAM.
- `src/platform/display.c`, `psp_display_snapshot_hi`: the picture for the window, and
  the supersampling average.
- `src/platform/sdl_platform.c`: the window's texture at the larger size.
- `src/platform/gpu.c`: the GPU renderer's large pictures (`psp_gpu_set_scale`, at most
  8x and 16x drawn); `psp_gpu_failed_scale` when the card can't make one.
- `src/platform/settings.c`, `settings_scale`: the limits for each renderer.
- GPU tests: `ctest --test-dir build/pc-m32 -R gpu_ge_draw` (`_6x`, `_8x` compare with the
  software GE at that size; `_16x` is 8x with 2x anti-aliasing).
- Test: `ctest --test-dir build/pc-m32 -R gu_render` (`gu_render_scaled` draws every
  renderer check with the 2x copy on and checks VRAM is unchanged; `gu_render` checks the
  larger picture, a row the game wrote itself, and supersampling).
- Design notes: `docs/DESIGN.md`, "The high-resolution renderer".
