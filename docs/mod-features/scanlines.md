# Scanlines

**Not in the original game** (the PSP has an LCD screen). Darkens a thin line between
each of the PSP's 272 rows, for the look of an old TV or CRT monitor.

**Off by default** (0 %). Works with **both renderers** (GPU and Software).

## How to use it

1. **F1** (or **START + SELECT** on the gamepad) opens the settings menu.
2. **Settings > Picture effects**, section **Retro**: **Scanlines**, 0 to 100 %
   (how dark the lines are). Drag the slider or click **-** / **+**. It shows at once
   (close the menu to see the whole picture).
3. Saved in `settings.ini` when the menu closes:

```ini
[graphics]
scanlines = 0 # percent, 0 to 100
```

Tips:

- The lines follow the window: one dark line under each PSP row, whatever the
  internal resolution. They need a window at least 2x (960 x 544); in a 1x window
  they would cover whole rows.
- They are most even with **Fit to window: Whole-number scale only** (Graphics page).
  With other fits the window's scale is a fraction, and some lines come out thicker
  than others.
- 25-40 % looks like a TV; 100 % is black lines.

## Limits

- They are drawn over the picture in the window only: `--shot` screenshots and the
  game's own pictures don't have them. `--window-shot` does.
- The settings menu itself is drawn over them, without lines.

## Where it lives

`src/platform/sdl_platform.c`, `draw_scanlines`. Not covered by an automatic test;
checked by eye in a cloud window shot (not tested on Windows).
