# The settings menu (F1 overlay)

**Not in the original game.** A PC-style settings menu that the port draws over the
game's picture, like the menus of other PC ports (Ship of Harkinian and others). It is
separate from the game's own PSP menus: it never changes how the game's screens look
or behave, and every default keeps the game as it is on the PSP.

It is drawn with [Dear ImGui](https://github.com/ocornut/imgui) (MIT licence). The
settings are kept in `settings.ini`.

## Opening and closing it

| What | Keyboard | Gamepad |
|---|---|---|
| Open or close the menu | **F1** | **START + SELECT** pressed together (8BitDo Pro 3: Start + Select; Xbox: Menu + View; PlayStation: Options + Share / Create) |
| Close the menu | **F1** or **Escape**, or click **Close (F1 / START+SELECT)** | **START + SELECT** |
| Fullscreen on or off (menu open or not) | **F11** | (none) |

The gamepad's START and SELECT here are whichever pad buttons are bound to the PSP's
START and SELECT (`controls.ini`; by default the pad's Start and Back / Select). The
Guide / Home button no longer opens the menu.

- While the menu is open, **the game sees no buttons at all**, from the keyboard or
  the gamepad. The game keeps running behind it (it is not paused). A battle carries
  on while you change settings.
- With the menu closed, **Escape still quits the game at once, without saving**, as
  before. With the menu open, Escape only closes the menu.
- **The game never acts on the START + SELECT press.** To make that work, a START or
  SELECT pressed alone on the gamepad reaches the game **0.1 s late** (the port waits
  that long to see whether the other button follows). Press both within 0.1 s of each
  other; the order doesn't matter. Holding START alone for longer than that is the
  game's START, as before (pressing SELECT afterwards still opens the menu, but by then
  the game has already seen START). A quick tap of START or SELECT alone still reaches
  the game. The keyboard's START (Space) and SELECT (Right Shift) are not delayed.

## Moving around in the menu

- **Mouse:** click tabs, pages, buttons; drag the sliders; click **-** / **+** to step.
- **Keyboard:** the arrow keys move, **Enter** or **Space** presses, **Escape** closes.
- **Gamepad:** the **D-pad** or left stick moves, the **south button** (Xbox **A**,
  PlayStation **×**) presses, the **east button** (Xbox **B**, PlayStation **○**)
  backs out of a list. Note this is the PC way round, not the game's (in the game
  ○ confirms).
- Hover over a grey **(?)** for an explanation.

## The pages

Along the top: **Settings** and **Port features**, with **Quit game** (asks first, does
not save the game) and **Close (F1)** on the right. Each tab has pages down the left.

### Settings > General

| Setting | What it does | When |
|---|---|---|
| Background opacity | How dark the menu's background is (30-100 %) | at once |
| Menu size | Makes the menu's text and buttons bigger or smaller (75-200 %). The menu also grows with the window | at once |
| Open the settings folder | Opens the port's `data` folder (next to `chexa-pc.exe`), which holds `settings.ini`, `controls.ini` and the saves | - |

It also shows the versions of SDL and Dear ImGui, the renderer and where the settings
were loaded from.

### Settings > Graphics

| Setting | Choices | Default | When |
|---|---|---|---|
| Toggle fullscreen | Window or fullscreen (borderless, the desktop's resolution). F11 does the same | window | at once |
| Picture filter | **Sharp pixels** (as on the PSP), **Smooth** (blurred), **Pixel art** (sharp but with soft edges between pixels, so uneven scaling looks even) | Sharp | at once |
| Fit to window | **Keep the PSP's shape** (black bars), **Whole-number scale only** (2x, 3x... the sharpest; bigger black bars), **Stretch to fill** (changes the picture's shape) | Keep shape | at once |
| Vsync | Wait for the monitor before showing a frame (no tearing) | on | at once |
| Show the frame rate | A small FPS counter in the top-left corner: how many frames a second the game shows (the PSP's is 60) | off | at once |
| Present with | The SDL renderer that puts the picture on screen: Automatic, `direct3d11`, `direct3d12`, `direct3d`, `opengl`, `vulkan`, `gpu`, `software` (the list shows what your SDL has). If the one you pick fails, the port falls back to Automatic | Automatic | next start |
| Drawing threads | CPU threads that draw the game's picture (0 = Automatic, all cores up to 8; 1 = the old one-thread drawing). See [raster-threads.md](raster-threads.md) | Automatic | next start |
| Window size at start | 1x (480 x 272) to 8x | 2x (960 x 544) | next start |

**What these don't do:** the game is still drawn at the PSP's 480 x 272 by the port's
own software copy of the PSP's graphics chip; these settings only change how that
finished picture is put in the window. There is no higher internal resolution,
widescreen, anti-aliasing (MSAA) or texture filtering yet: they would need the
renderer itself to change (see "Not done yet" below).

### Settings > Controls

A table of every PSP button with its keyboard keys and gamepad inputs (from
`controls.ini`, or the defaults), and the port's own keys (F1, F11, Escape). To change
a binding, edit `controls.ini` ([controls-and-rebinding.md](controls-and-rebinding.md))
and restart; rebinding inside this menu is planned for a later version.

### Settings > Folders

| Setting | What it is | Default |
|---|---|---|
| Game files | The extracted disc: the folder holding `PSP_GAME` | a folder named `disc` next to `chexa-pc.exe` if it holds `PSP_GAME`, else `C:\psp\chexa` (from `run.bat`) |
| Saves | Where the game's saves go | `data\saves` next to `chexa-pc.exe` |
| Decrypted EBOOT.elf | The file the menus' text is read from | `EBOOT.elf` beside `chexa-pc.exe`, else in the game files folder |

Type a path or click **Browse...**; **Default** empties it (the port's default).
"In use now" shows what this run uses. All three take effect at the **next start**.
Changing Saves doesn't move your old saves: copy them to the new folder yourself.

The port is portable ([portable-install.md](portable-install.md)): a folder you pick
inside the port's folder is saved as a relative path (`disc`), one elsewhere on the
same drive without its drive letter (`\psp\chexa`), so the paths still work when a USB
drive gets another letter. Relative paths are read from `chexa-pc.exe`'s folder.

Which wins, from strongest to weakest: a command-line option (`--disc`, `--saves`,
`--elf`, or the `CHEXA_DISC` environment variable for the disc), then this page,
then `disc\` next to the exe, then the default. `run.bat` passes
`--default-disc C:\psp\chexa`, which is only used when neither of those is there.

### Port features > Features

The port's optional features, the same as their command-line options. All take effect
at the **next start**; the command-line option still turns one on for a single run.

| Setting | Same as | Page |
|---|---|---|
| Unlock every chip and part | `--unlock-all` | [unlock-all.md](unlock-all.md) |
| Unlock all Shop items (off by default: the game's own Shop) | `--unlock-shop` | [shop-unlocked.md](shop-unlocked.md) |
| Button hints for a manual OKE in battle | `--battle-hints` | [manual-oke-button-hints.md](manual-oke-button-hints.md) |

## settings.ini

The menu saves `settings.ini` when you close it (and F11 saves at once). You can also
edit it in a text editor while the game is closed:

- `data\settings.ini` next to `chexa-pc.exe` (Linux: `data/settings.ini` next to
  `chexa-pc`). See [portable-install.md](portable-install.md); the old
  `%APPDATA%\chexa-pc` files are copied there once, on the first start.
- Or the file named by the `CHEXA_SETTINGS` environment variable.

```ini
[graphics]
fullscreen = no
filter = sharp # sharp, smooth or pixelart
fit = keep_shape # keep_shape, integer or stretch
vsync = yes
renderer = auto # auto, or an SDL render driver (next start)
raster_threads = 0 # 0 = all CPU threads, at most 8 (next start)
window_scale = 2 # window size at start: 1 = 480 x 272
show_fps = no

[folders]
# A relative path is from chexa-pc's folder; on Windows \path is on chexa-pc's own drive.
disc =
saves =
elf =

[port]
unlock_all = no
unlock_shop = no # every Shop item owned in Battle Mode
battle_hints = no

[menu]
opacity = 85 # percent, 30 to 100
size = 100 # percent, 75 to 200
```

Lines that can't be read are skipped and the start-up log (`[settings]`) says which.
A command-line option wins over the file for that run and is never written back to it.
Delete the file to go back to every default.

## Options for testing

- `--settings-menu PAGE` opens the menu at start on a page: `general`, `graphics`,
  `controls`, `folders` or `features`.
- `--window-shot N FILE` saves the whole window (menu included) as PNG at displayed
  frame N. `--shot` saves only the game's own picture, without the menu.

## Not done yet

- **Rebinding the controls inside the menu** (today: `controls.ini`).
- **Audio** settings (the game has its own Sound Levels in the System Menu).
- **Pausing the game while the menu is open.**
- **Higher internal resolution, widescreen, MSAA, texture filtering, frame
  interpolation.** The game is drawn by a software copy of the PSP's graphics chip at
  480 x 272, in PSP screen coordinates, at the PSP's 60 frames a second. These need
  that renderer (and in places the game's screen layout) to change, and each would be
  off by default. They are bigger, separate jobs.
- A search box and presets, as in some other ports' menus.

## Limits

- The menu is the port's: the game's own screens are unchanged and know nothing of it.
- Built without Dear ImGui (offline when first configured, or no C++ compiler), the
  port runs normally and F1 does nothing; `settings.ini` still works. The start-up log
  says `[overlay] built without Dear ImGui`.
- START + SELECT on a real gamepad (the 8BitDo Pro 3) and the folder pickers are not
  tested on Windows yet (see `MODLOG.md`); the combo is tested with SDL's virtual
  gamepad.

## Where it lives

- Code: `src/overlay/overlay.cpp` (the menu, C++ with Dear ImGui),
  `src/overlay/overlay.h` (its C interface), `src/overlay/overlay_none.c` (the stand-in
  without Dear ImGui), `src/platform/settings.c` / `.h` (`settings.ini`),
  `src/platform/sdl_platform.c` (events first to the menu, the menu drawn last, the
  display settings applied), `src/platform/input.c` (`psp_ctrl_set_blocked`, the
  START + SELECT combo through `controls_menu_combo` in `src/platform/controls.c`),
  `src/pc/main.c` (settings loaded before the command line).
- Dear ImGui download: `cmake/imgui.cmake` (pinned version and SHA-256 sums, into
  `.deps/`; nothing of it is kept in the repository).
- Tests: `ctest --test-dir build/pc-m32 -R settings` (`settings_file`: reading and
  writing the file; `settings_overlay`: the menu draws; `settings_overlay_input`: F1,
  START + SELECT (and the game never seeing it), Escape, F11, and no input reaching the
  game while it's open); `controls_mapping` (the START + SELECT timing rules).
