# Window position (`--window-pos X Y`)

**Not in the original game.** Added 2026-12-12 so test runs can open the game window on
a chosen monitor, out of the way of the one you are using.

## What it does

Normally the window opens in the middle of your main monitor (the one Windows calls
"main display"). With `--window-pos X Y` its top-left corner goes to X, Y on the
desktop instead. The numbers are desktop pixels, with 0, 0 the top-left corner of the
main monitor. A monitor to the left of the main one has negative X, and one above it
has negative Y.

Example: two 1920 x 1080 monitors, the main one on the right. The left monitor runs from
X = -1920 to -1. For a 960 x 544 window (`window_scale = 2`) in the middle of the left
monitor:

```
CarnageHeartEXA-PC.exe --window-pos -1440 268
```

(-1920 + (1920 - 960) / 2 = -1440, and (1080 - 544) / 2 = 268.)

To find your monitors' positions on Windows, run this in PowerShell (X and Y of each
`Bounds` is that monitor's top-left corner):

```powershell
Add-Type -AssemblyName System.Windows.Forms; [System.Windows.Forms.Screen]::AllScreens | Select DeviceName,Primary,Bounds
```

## How to use it

Add `--window-pos X Y` to the command line (or to `run.bat`'s line). There is no menu
option or `settings.ini` key yet. The window can still be moved by hand after it opens.
It is placed right after it is made, so it may show for an instant on the main monitor
first.

Code: `psp_platform_set_window_pos` in `src/platform/sdl_platform.c`; the option in
`src/pc/main.c`.
