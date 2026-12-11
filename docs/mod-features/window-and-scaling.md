# The game window and its size

**Not in the original game.** The PSP has one fixed 480 x 272 screen. On PC the game
runs in a window that you can size.

## What it does

- The window opens at **2x** the PSP's size (960 x 544) by default (the F1 settings
  menu's "Window size at start" changes it).
- You can **drag the window's edges** or maximise it. The picture keeps the PSP's
  shape (black bars fill the rest; "letterbox") and is scaled with sharp pixels (no
  smoothing).
- The game itself still draws at the PSP's 480 x 272; only the final picture is
  scaled.

## How to use it

- Resize: drag the window edges, or use the window's maximise button.
- Pick the starting size with `--scale N` (1 = 480 x 272, 2 = 960 x 544, 3 = 1440 x 816
  and so on):
  - Or set it once in the F1 settings menu (Graphics > Window size at start).
  - Windows: add ` --scale 3` to the end of the `CarnageHeartEXA-PC.exe` line in `run.bat`, or run
    `run.bat --scale 3`.
  - Linux / WSL: `build/pc-m32/chexa-pc --disc /path/to/disc --startup --scale 3`.
- Quit: **Escape** or the window's close button. Neither saves or asks first.

- **F11** switches fullscreen on and off. The F1 settings menu also has the picture
  filter (sharp, smooth, pixel art), the fit (keep the shape, whole-number scale only,
  stretch) and vsync: see [settings-overlay.md](settings-overlay.md). The defaults are
  the ones described above.

## Limits

- Leaving the window releases every held key, so nothing stays pressed while you
  type in another program.
- The picture isn't redrawn at a higher resolution, so text and 3D look as blocky as on
  a PSP, only bigger.

## Where it lives

- Code: `src/platform/sdl_platform.c` (window, letterbox, nearest-pixel scaling,
  Escape, focus), `src/pc/main.c` (`--scale`).
