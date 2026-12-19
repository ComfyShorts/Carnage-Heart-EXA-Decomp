# Fast-forward for scripted runs (`--fast`)

**Not in the original game.** Added 2026-12-12 to make scripted test runs (`--press`,
`--shot`, `--frames`) quicker, for example on the Windows build.

## What it does

The PSP shows 60 pictures a second (59.94 Hz to be exact). The game counts those
"vertical blanks" and waits for the next one before each frame, and the port normally
waits for the same real 1/60 s. So a scripted run of 1540 frames takes about 26
seconds, however fast the PC is.

With `--fast`, the port stops waiting. Its PSP clock no longer follows real time. It
counts one vertical blank every time the game waits for one, and moves on right away.
The game sees exactly the same timing as before, so menus, movies and battles go the
same way and the same frame numbers show the same pictures. Frames come as fast as the
PC can draw them.

Measured on Windows with the GPU renderer, 2026-12-12: the 3-on-3 arena battle route
from [../battle.md](../battle.md) (1540 frames) took 27.3 s without `--fast` and 8.0 s
with it. Its screenshots at frames 365, 450 and 1400 were identical to the last pixel
with and without `--fast`.

It works with both renderers. It turns **vsync on** for that run (see below), but it
doesn't change `settings.ini` or the window.

## How to use it

Add `--fast` to the command line of a scripted run, for example:

```
CarnageHeartEXA-PC.exe --fast --startup --skip-movie --mute --press 70 circle --shot 100 menu.png --frames 110
```

There's no key, button or menu option for it, because it's meant for test runs and not
for play.

## Limits

- **Not for playing.** The game runs as fast as the PC can draw, often several times
  normal speed, so it can't really be played.
- **Use `--mute`.** Sound still plays at real speed while the pictures race ahead, so
  without `--mute` it falls behind the game.
- **Times that use the PC's real clock don't speed up.** The game's short waits while it
  loads files (`sceKernelDelayThread`) still take real time, and so do the system clock
  calls (`sceKernelGetSystemTime`) and the date. The game's frame timing only uses the
  vertical blank count, which `--fast` does speed up.
- **Not for Network Play.** Two PCs need the real clock to keep in step.
- **Vsync is always on with `--fast`** (since 2026-12-19; the start-up log says
  `vsync on (--fast)`). With vsync off, `--fast` runs on the owner's PC (NVIDIA, driver
  621.47, GPU renderer) sometimes never ended: the window thread waited forever inside
  the driver for the next picture to draw into (`vkAcquireNextImageKHR`, called by
  `SDL_RenderPresent`). That happened in 8 of 160 runs with vsync off and 0 of 140 with
  it on. Even the runs that finished saw frame N up to about 500 frames late, because
  the window fell behind; with vsync on they stop within 2 frames. A run costs about half
  a second more. Why the driver never answers is not known.

Code: `psp_display_set_fast` and `sceDisplayWaitVblankStartCB` in
`src/platform/display.c`; the option in `src/pc/main.c`.
