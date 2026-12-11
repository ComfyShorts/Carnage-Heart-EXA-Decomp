# Portable install (everything in one folder)

**Not in the original game.** The PC port keeps everything it writes in a folder named
`data` next to `CarnageHeartEXA-PC.exe`, so the whole port is one folder you can copy anywhere,
for example onto a USB drive, and play on another computer with your saves and
settings.

## What goes where

```
CarnageHeartEXA\           (the release folder; tools/deploy_windows.sh fills C:\chexa-pc-windows; any name works)
  CarnageHeartEXA-PC.exe, the DLLs, run.bat, README.txt, licenses\
  EBOOT.elf                (your decrypted EBOOT: the menus' text)
  data\
    settings.ini           (the F1 settings menu's settings)
    controls.ini           (only if you made one: chexa-pc --write-controls)
    saves\                 (the game's saves, one folder per save)
    log.txt                (only when CarnageHeartEXA-PC.exe was double-clicked)
    game\                  (only if you used the ISO setup: PSP_GAME\ and EBOOT.elf)
  disc\                    (optional: your game files, the folder holding PSP_GAME)
```

- `data\` is made by the port on its first start. Nothing outside the port's folder is
  written.
- The game files can stay where they are (`C:\psp\chexa`), or go in a folder named
  **`disc`** next to `CarnageHeartEXA-PC.exe` to travel with the port. The port looks for them in
  this order: the folder set in the settings menu (F1 > Settings > Folders > Game
  files), then `disc\` next to the exe if it holds `PSP_GAME`, then `data\game\` (made
  by the first-start setup from your ISO, [rom-setup.md](rom-setup.md)). To use an
  extracted folder such as `C:\psp\chexa`, pick it in F1 > Settings > Folders > Game files.

## How to use it

Nothing to press. To move the port to a USB drive:

1. Close the game.
2. Copy the whole port folder (for example `C:\chexa-pc-windows`) to the USB drive.
3. To take the game files too, copy your game folder (the one holding `PSP_GAME`) into
   it and name the copy `disc`. Or keep them elsewhere on the USB drive and pick that
   folder in F1 > Settings > Folders > Game files.
4. On the other computer, double-click `run.bat` on the USB drive.

## Drive letters

A USB drive can get a different letter on each computer (E: here, F: there). So that
your folders still work:

- A folder you pick in the settings menu that is **inside the port's folder** is saved
  as a relative path, for example `disc`.
- A folder **elsewhere on the same drive** as `CarnageHeartEXA-PC.exe` is saved without its drive
  letter, for example `\games\chexa`: it means "on the drive the port runs from".
- A folder on **another drive** keeps its full path (`C:\psp\chexa`).

You can type the same forms into `settings.ini` yourself. A relative path is always
read from `CarnageHeartEXA-PC.exe`'s folder, never from wherever the game was started.

## Your data from before (one-time copy)

Before this change the port kept its data in `%APPDATA%\chexa-pc` (settings.ini,
controls.ini, saves). The **first time** the new port starts and makes its `data`
folder, it **copies** those files into `data\`. It never overwrites a file that is
already there, and it **leaves `%APPDATA%\chexa-pc` as it was**, so nothing is lost.
The start-up log says `[data] first start of this install: copied N file(s)`. Once you
have checked your saves work, you may delete `%APPDATA%\chexa-pc` yourself.

The copy happens only when `data\` didn't exist yet. If you want to copy again (for
example into a second install), copy the files by hand into its `data\` folder.

## Options

- `CHEXA_DATA=folder` (environment variable): use another data folder.
- `CHEXA_SETTINGS=file` and `CHEXA_CONTROLS=file`: one file each, as before.
- `--saves DIR`, `--disc DIR`, `--elf FILE` on the command line win for that run. Paths
  given on the command line are read from the current folder, as usual for commands.

## Limits

- The port's folder must be writable. If `data\` can't be made there (for example the
  port is under `C:\Program Files`), the port falls back to `%APPDATA%\chexa-pc` for
  that run and the log says `[data] ... the install is not portable this run`.
- On Linux the data folder is also next to the executable (`build/pc-m32/data/` for a
  developer build).
- Not tested on a real USB drive or on Windows yet (see `MODLOG.md`).

## Where it lives

- Code: `src/platform/portable.c` / `.h` (the data folder, relative paths, the one-time
  copy), used by `src/platform/settings.c`, `src/platform/controls.c` and
  `src/pc/main.c`; the folder picker in `src/overlay/overlay.cpp` stores paths the
  short way.
- Test: `ctest --test-dir build/pc-m32 -R portable_install` (paths resolved and
  shortened, Windows and Linux rules, the drive letter changing, the copy never
  overwriting and leaving the old folder alone).
