# Internal resolution and anti-aliasing

**Not in the original game.** The PSP draws the game at 480 x 272. With this option the
port also draws it 2, 3 or 4 times larger for the window, so 3D edges, the OKE models,
the maps and the menus' text are sharper on a big screen. Anti-aliasing (supersampling)
draws it larger still and averages it down, so edges are smooth instead of stepped.

Both are **off by default**: the picture is then exactly the PSP's.

## How to use it

1. Open the settings menu: **F1**, or **START + SELECT** together on the gamepad.
2. Go to **Settings > Graphics**, the **Resolution** section on the right.
3. **Internal resolution:** 1x (480 x 272, the PSP's), 2x (960 x 544), 3x (1440 x 816) or
   4x (1920 x 1088).
4. **Anti-aliasing:** Off, 2x or 3x (supersampling). Internal resolution x anti-aliasing
   is at most 8 (4x with 3x anti-aliasing becomes 4x with 2x).
5. Both work at once (from the next frame) and are saved in `settings.ini` when the
   menu closes:

```ini
[graphics]
resolution = 2 # internal resolution: 1 = the PSP's 480 x 272, up to 4
antialiasing = 1 # supersampling: 1 = off, 2 or 3
```

Tips:

- Pick the internal resolution nearest your window: 2x for a 1080p window, 3x or 4x for
  1440p and 4K. More than the window shows is wasted (use anti-aliasing instead).
- Turn on **Show the frame rate** (same page) and play a big battle. If it drops under
  60, lower the internal resolution or anti-aliasing.
- **Picture filter** (same page) still applies when the picture is scaled to the
  window: Smooth or Pixel art look best when the window isn't an exact multiple.

## What it costs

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
- Test: `ctest --test-dir build/pc-m32 -R gu_render` (`gu_render_scaled` draws every
  renderer check with the 2x copy on and checks VRAM is unchanged; `gu_render` checks the
  larger picture, a row the game wrote itself, and supersampling).
- Design notes: `docs/DESIGN.md`, "The high-resolution renderer".
