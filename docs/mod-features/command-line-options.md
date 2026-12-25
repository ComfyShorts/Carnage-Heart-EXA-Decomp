# Command-line options (testing and debugging)

**Not in the original game.** The PSP game has no start-up options. The port has many,
mostly for testing and for finding bugs. They are grouped on one page because each is
small and most are for development, not for play. The options a player is most likely
to want have their own pages:

- `--battle-hints`: [manual-oke-button-hints.md](manual-oke-button-hints.md)
- `--fixed-step`: [fixed-battle-step.md](fixed-battle-step.md)
- `--fast`: [fast-forward.md](fast-forward.md)
- `--window-pos X Y`: [window-position.md](window-position.md)
- `--unlock-all`: [unlock-all.md](unlock-all.md)
- `--unlock-shop`: [shop-unlocked.md](shop-unlocked.md) (`--shop-locked` is still
  accepted and does nothing: the Shop is locked by default now)
- `--all-paint-patterns`: [all-paint-patterns.md](all-paint-patterns.md)
- `--button-prompts keyboard_mouse|keyboard|psp`: [keyboard-mouse-prompts.md](keyboard-mouse-prompts.md)
- `--scale N`: [window-and-scaling.md](window-and-scaling.md)
- `--controls`, `--list-gamepads`, `--write-controls`:
  [controls-and-rebinding.md](controls-and-rebinding.md)

Most of the player's options can also be set once in the **F1 settings menu**, which
saves them in `settings.ini` ([settings-overlay.md](settings-overlay.md)). An option on
the command line wins over `settings.ini` for that run.

## How to pass an option

- **Windows:** `run.bat` already runs `CarnageHeartEXA-PC.exe --startup` and
  passes on anything you add after it. Either add the option to the end of the
  `CarnageHeartEXA-PC.exe` line in `run.bat` (open it in Notepad), or run it from PowerShell or
  Command Prompt in the game folder:

  ```
  run.bat --skip-movie --mute
  ```
- **Linux / WSL:**

  ```sh
  build/pc-m32/chexa-pc --disc /path/to/disc --startup --skip-movie --mute
  ```

Type an unknown option and the game prints the full list and exits.

## Playing and setup

| Option | What it does |
|---|---|
| `--disc DIR` | Where the extracted disc is (the folder holding `PSP_GAME`). Wins over the settings menu's Folders page |
| `--iso FILE` | Sets up the game files from your ISO into `data/game` (the setup window), then starts the game; implies `--startup`. A bare file path (an ISO dropped onto `CarnageHeartEXA-PC.exe` or `run.bat`) does the same. See [rom-setup.md](rom-setup.md) |
| `--eboot FILE` | The decrypted EBOOT (PPSSPP's dump) for that setup: checked and copied to `data/game/EBOOT.elf` |
| `--reset-iso` | Runs the game files setup again (the old copy is kept until the new one is complete); implies `--startup` |
| `--default-disc DIR` | The disc folder to use only when neither `--disc`, `CHEXA_DISC` nor the settings menu names one. For example `--default-disc C:\psp\chexa` |
| `--startup` | Runs the game itself. Without it the program only opens an empty window (an old test mode). `run.bat` adds it |
| `--saves DIR` | Where saves go. Default `data/saves` next to the executable ([portable-install.md](portable-install.md)) |
| `--ms DIR` | A folder to act as the PSP's memory stick |
| `--elf FILE` | Where your decrypted `EBOOT.elf` is. Without it the port tries `orig/EBOOT.elf`, then `EBOOT.elf` beside the program, then in the `--disc` folder, then `data/game/EBOOT.elf` (the ISO setup's) |
| `--skip-movie` | Leaves out the opening movie |
| `--mute` | No sound |
| `--audio-driver NAME` | Picks SDL's audio driver (for example `pulseaudio`, `dummy`) |
| `--tone` | Plays a one-second test tone and exits (to check sound works) |

## Jumping straight to a place

| Option | What it does |
|---|---|
| `--mission N` | Starts mission record N's battle on a new game, skipping the menus. N is 0 to 48; anything else is refused. Circle on the result screen returns to the title |
| `--story-step N` | Starts a new Story Mode game at step N (0 to 84; 85 is the ending), with the earlier steps' effects applied |
| `--battle-result win`, `lose` or `draw` | Ends every battle about a second in with that result |
| `--auto-scenes` | Skips every story script by itself (pages and notices too) |
| `--story-oke PATH` | Puts an OKE design from the disc in the story's team, for example `preset/lecture/oke_l29_a.bin`. Give it up to three times. With `NN` in the path the running lesson's number goes there, each time the Mission screen opens |
| `--shots-only` | Draws only the frames that `--shot` saves, so long scripted runs finish sooner |
| `--make-test-save [NAME]` | Writes a Battle Data save with twelve of the game's preset OKEs, two teams and 5000 Victory Points (file `TESTDATA.CHE`, or `NAME.CHE`), then carries on starting the game. It reads the OKEs from your disc; nothing is stored in the repo |

## Finding bugs

| Option | What it does |
|---|---|
| `--perf` | Logs the frame rate and where each frame's time goes, every 120 frames (see `docs/graphics.md`, "Performance") |
| `--gpu-both` | With the GPU renderer: the CPU keeps drawing every frame as well (as before step 5), to compare. See [gpu-renderer.md](gpu-renderer.md) |
| `--software` | Draw with the CPU (the software renderer) for this run, even though settings.ini picks the GPU renderer; the setting isn't changed. See [gpu-renderer.md](gpu-renderer.md) |
| `--raster-threads N` | How many CPU threads draw the picture (default: all, at most 8; `1` is the old one-thread drawing). See [raster-threads.md](raster-threads.md) |
| `--debug-menu` | Starts in the game's debug menu instead of the title (see [debug-menu.md](debug-menu.md)) |
| `--debug-actions` | In battle, logs each frame: which chip ran, the action it started, the motion script, position (see `docs/battle.md`) |
| `--trace` | Logs every PSP system call the game makes (very long) |
| `--gu-trace N`, `--ge-trace` | Log the graphics commands |
| `--call-all-stubs` | Calls every PSP system call that is still a stub once, to check the logging |

## Scripted runs and screenshots

These let a test drive the game without anyone at the keyboard.

| Option | What it does |
|---|---|
| `--frames N` | Quits after N frames (for scripted runs) |
| `--window-pos X Y` | Opens the window with its top-left corner at X, Y on the desktop (negative X is a monitor left of the main one). See [window-position.md](window-position.md) |
| `--fast` | Doesn't wait for the 60 Hz tick: frames run as fast as they can be drawn, with the game's timing unchanged (use with `--mute`). See [fast-forward.md](fast-forward.md) |
| `--press N BUTTON` | Holds a PSP button for 4 frames from frame N (`circle`, `cross`, `square`, `triangle`, `up`, `down`, `left`, `right`, `start`, `select`, `l`, `r`) |
| `--stick N F X Y` | Holds the analog stick at X, Y (0-255, 128 is the middle) for F frames from frame N |
| `--hold N F BUTTON` | Holds a PSP button (same names as `--press`) for F frames from frame N |
| `--type N TEXT` | Types TEXT on the PC keyboard at frame N, as if typed into the text keyboard ([keyboard-typing.md](keyboard-typing.md)) |
| `--mouse N X Y` | Moves the mouse pointer to X, Y (in PSP pixels, 480 x 272) at frame N ([mouse-menus.md](mouse-menus.md)) |
| `--click N X Y left\|right\|middle` | Clicks that mouse button at X, Y at frame N |
| `--wheel N D` | Turns the mouse wheel D notches at frame N (up is positive) |
| `--drag N X Y M X2 Y2` | Presses the left mouse button at X, Y on frame N and lets go at X2, Y2 on frame M; `--rdrag` uses the right button, `--mdrag` the middle ([mouse-chip-grid.md](mouse-chip-grid.md)) |
| `--shot N FILE` | Saves a screenshot at frame N (up to 64 of them). Screenshots show game art: keep them in the gitignored `orig/` folder |
| `--screenshot [FILE]` | Saves the first frame (default `orig/first_frame.png`) |
| `--settings-menu PAGE` | Opens the F1 settings menu at start on a page (`general`, `graphics`, `effects`, `audio`, `controls`, `folders`, `network`, `features`). In that run the menu doesn't pause the game, so `--frames` and `--window-shot` still end the run |
| `--window-shot N FILE` | Saves the whole window, the settings menu included, at displayed frame N (`--shot` saves only the game's picture) |

## Model viewer

`--gmo FILE`, `--gmo-tex FILE`, `--oke N`, `--map N`, `--oke-pose N` and
`--gmo-angle A` open a viewer for the game's 3D models and maps instead of the game.
They are for checking the model code. With `--oke N`, `--oke-paint P` shows paint
file P (0-3) and `--oke-wear B` puts body B's Paint Pattern 4 on it
([all-paint-patterns.md](all-paint-patterns.md)); either one also gives the paint
example colours, so the pattern shows. With `--map N`, `--land-seed HEX` builds the map's
land with that seed (hexadecimal) instead of the file's own, to check one battle's
layout ([battle.md](../battle.md), "The battle's seed").

## Where it lives

- Code: `src/pc/main.c` (the option list and the usage line).
- More detail: `README.md`, `docs/story.md`, `docs/battle.md`, `docs/graphics.md`.
