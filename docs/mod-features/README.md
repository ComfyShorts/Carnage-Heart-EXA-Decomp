# Non-native features (the port's additions)

This folder has one page for each thing the PC port adds that the PSP game doesn't
have. Each page says what the feature does, which buttons or keys use it, and its
limits. **Project rule:** a new non-native feature gets its page here in the same pull
request that adds it, and the page is updated whenever the feature changes.

The default keys below are the port's defaults; if you changed them in `controls.ini`,
use yours.

## The features

| Feature | How to use it | Page |
|---|---|---|
| Chip grid zoom (100 / 75 / 50 / 33 % / Fit) | **SELECT** in Software Setup's grid: Right Shift, or the pad's Back / View (8BitDo: Select) | [chip-grid-zoom.md](chip-grid-zoom.md) |
| Chip Grid Library: save whole chip programs with a name and a note, sorted by size (16c / 36c / 100c / 323c), and load them into any OKE | Software Setup > **Chip Grid Library**: SQUARE save, CIRCLE load, TRIANGLE rename / note / overwrite / delete, L / R size tabs; mouse and PC keyboard too | [chip-grid-library.md](chip-grid-library.md) |
| Button hints for a manual OKE in battle | **Off by default.** F1 > Port features > **Button hints for a manual OKE in battle** (next start), or `--battle-hints` | [manual-oke-button-hints.md](manual-oke-button-hints.md) |
| Network Play between PCs: the game's own ad hoc play (lobby, rooms, Test Program, Battle Arena, battles, Matchmaking) and Team Formation's Wireless Connection, carried over UDP; the F1 Network page (player name, ports), a connection check, and Connect by Address in the lobby | F1 > Settings > **Network**: Host / Find games on the local network / Connect by IP address; Title > Network Play lobby: **triangle** = Connect by Address | [network-play-pc.md](network-play-pc.md) |
| Fixed 1/30 s battle step (for Network Play; testing only) | Start the game with `--fixed-step` | [fixed-battle-step.md](fixed-battle-step.md) |
| Fast-forward for scripted test runs (no waiting for the 60 Hz tick) | Start the game with `--fast` (testing only; add `--mute`) | [fast-forward.md](fast-forward.md) |
| Window position, for example on another monitor | Start the game with `--window-pos X Y` | [window-position.md](window-position.md) |
| Keyboard and gamepad, rebinding, stick moves the d-pad, deadzone, Escape quits | `controls.ini`; `--controls`, `--write-controls`, `--list-gamepads` | [controls-and-rebinding.md](controls-and-rebinding.md) |
| Keyboard and mouse button prompts: the screens show your PC keys (key caps) and mouse pictures instead of PSP buttons, in guide lines, help text, lessons, Notes and the Assign Button list | **On by default.** F1 > Port features > **Button prompts** (Keyboard and mouse / Keyboard only / PSP buttons); `settings.ini` `button_prompts`; `--button-prompts` | [keyboard-mouse-prompts.md](keyboard-mouse-prompts.md) |
| PC key names in the window's title bar | Shows by itself when the help line names buttons | [title-bar-button-hints.md](title-bar-button-hints.md) |
| The text keyboard (a stand-in for the PSP's system keyboard) | Opens wherever the game asks for a name | [on-screen-keyboard.md](on-screen-keyboard.md) |
| The mouse in menus: point to move the cursor, left click picks, right click is back, the wheel is up / down | Just use the mouse; the pointer hides when you use the keyboard or pad | [mouse-menus.md](mouse-menus.md) |
| The mouse in the chip grid: click a cell to move there, click it again to place or edit a chip, drag a chip to move it, click in the chip picker, settings menus and value lists | Left click, drag, right click (back), wheel (up / down) in Software Setup | [mouse-chip-grid.md](mouse-chip-grid.md) |
| Turn the OKE in OKE Configuration with the mouse (top menu, Hardware, parts lists, OKE Customization) | **Left button**: press on the OKE in the background, hold and drag | [mouse-oke-view.md](mouse-oke-view.md) |
| Mini-map drag: move the white frame on the chip grid's mini-map (top right) to scroll the grid; a click elsewhere on the map centres the frame there | **Left button**: press inside the frame and drag, or click / press anywhere on the mini-map, in Software Setup's grid | [minimap-drag.md](minimap-drag.md) |
| Emblem Library: save the emblem you are drawing, then pick it again from the Import Emblem row under the OKE view (any card or team) | Click the purple **Custom** button (or **TRIANGLE** / S on the tool column) to open your saved emblems; in that row or in **Sample**, **SQUARE** (A key, or click "Save Emblem") saves; **L** (Q key, or click "Delete") deletes the chosen one after Yes / No | [emblem-library.md](emblem-library.md) |
| Import a picture from the PC (PNG / BMP, any size) as an emblem: fitted to 32 x 32 and 16 colours, put on the canvas and saved to the Emblem Library | Emblems: click the blue **Import** button, or **SQUARE** (A key) on the tool column | [emblem-picture-import.md](emblem-picture-import.md) |
| The mouse in the emblem editor: hold the left button to draw, the right to erase, drag lines / rectangles / ovals, click tools, colours, samples and placement, colour bars | Left / right button on the canvas, click the rest | [mouse-emblem-editor.md](mouse-emblem-editor.md) |
| Typing names on the PC keyboard (in that text keyboard) | Just type; **Backspace** delete, **Enter** OK, **Escape** cancel, **Ctrl+V** paste | [keyboard-typing.md](keyboard-typing.md) |
| GPU renderer (the default: the graphics card draws the game, with internal resolution, anti-aliasing and anisotropic filtering) | Settings menu (**F1**) > Graphics > Drawing; `settings.ini` `backend = gpu`; `--software` for one CPU run | [gpu-renderer.md](gpu-renderer.md) |
| Internal resolution (2x-8x; Software 2x-4x) and anti-aliasing (supersampling 2x-4x), off by default | Settings menu (**F1**) > Graphics > Resolution; `settings.ini` `resolution`, `antialiasing` | [internal-resolution.md](internal-resolution.md) |
| Big see-through effects (the barrier's glow, smoke, blasts) drawn smaller on the GPU, so 8x with anti-aliasing stays fast; on by default (only does something with anti-aliasing) | Settings menu (**F1**) > Graphics > Resolution > **Big see-through effects**; `settings.ini` `effects_resolution` | [effects-resolution.md](effects-resolution.md) |
| Colour adjustments: brightness, contrast, gamma, saturation (GPU), off by default | Settings menu (**F1**) > Picture effects > Colour; `settings.ini` `brightness`, `contrast`, `gamma`, `saturation` | [colour-adjustments.md](colour-adjustments.md) |
| Sharpening (GPU), off by default | Settings menu (**F1**) > Picture effects > Sharpening; `settings.ini` `sharpen` | [sharpening.md](sharpening.md) |
| FXAA edge smoothing (GPU), off by default | Settings menu (**F1**) > Picture effects > FXAA; `settings.ini` `fxaa` | [fxaa.md](fxaa.md) |
| Scanlines (both renderers), off by default | Settings menu (**F1**) > Picture effects > Scanlines; `settings.ini` `scanlines` | [scanlines.md](scanlines.md) |
| Settings menu over the game (graphics and textures, picture effects, frame rate counter corner, reset graphics to defaults, audio, rebinding the controls, folders, the port's features; pauses the game), `settings.ini` | **F1**, or **START + SELECT** together on the gamepad; **F11** fullscreen | [settings-overlay.md](settings-overlay.md) |
| PSP button pictures in the settings menu's Controls page (left column), instead of the buttons' names | **F1** > Settings > **Controls**; rest the mouse on a picture for its name | [controls-button-icons.md](controls-button-icons.md) |
| Game files setup from your own ISO on the first start: a window asks for the ISO (file picker or drag and drop), checks it is NPUH-10188, copies the files into `data\game`, then asks for the decrypted EBOOT that PPSSPP dumps | Start the game with no game files set up; **Choose ISO...** / **Enter** / drop the file; `--iso FILE`, `--eboot FILE`, `--reset-iso`; F1 > Settings > Folders > **Set up the game files again from an ISO** | [rom-setup.md](rom-setup.md) |
| Portable install: settings, controls and saves in `data\` next to `CarnageHeartEXA-PC.exe` (USB drive), optional `disc\` folder | Nothing to press; copy the whole folder | [portable-install.md](portable-install.md) |
| Resizable window, `--scale` | Drag the window's edges; `--scale N` | [window-and-scaling.md](window-and-scaling.md) |
| Unlock every chip and part | **Off by default.** F1 > Port features > **Unlock every chip and part** (next start), or `--unlock-all` | [unlock-all.md](unlock-all.md) |
| Unlock all Shop items in Battle Mode (bodies 14 and 33, nine maps, Customize Music, Snapshot) | **Off by default.** F1 > Port features > **Unlock all Shop items**, or `--unlock-shop` | [shop-unlocked.md](shop-unlocked.md) |
| Every OKE can wear every other body's unique Paint Pattern 4, as patterns 5, 6, 7... on extra pages of OKE Customization's Paint Pattern box (copied onto the body by shape) | **Off by default.** F1 > Port features > **All OKEs can use every unique paint pattern**; `settings.ini` `all_paint_patterns`; `--all-paint-patterns`. In the box: left / right, **L / R** (Q / W) or click the **◄ ►** arrows for the pages | [all-paint-patterns.md](all-paint-patterns.md) |
| Start Test Program (Software Setup) always puts the OKE you are editing on the Friend team; the enemy, map and the rest still come from Battle > Test Program | **On by default.** F1 > Port features > **Start Test Program uses the OKE in progress** (untick for the game's own); `settings.ini` `test_oke_in_progress` | [test-program-oke-in-progress.md](test-program-oke-in-progress.md) |
| Blank OKE card pictures filled in (cards made before the port took pictures) | Shows by itself when OKE Configuration or Team Formation opens | [card-picture-repair.md](card-picture-repair.md) |
| Backlight left out of the System Menu (a PC has no PSP backlight) | Nothing to press: the item doesn't show | [no-backlight-item.md](no-backlight-item.md) |
| Installed Data left out of the System Menu (nothing to install on a PC) | Nothing to press: the item doesn't show | [no-installed-data-item.md](no-installed-data-item.md) |
| Replay movies (.avi) go to a `VIDEO` folder in the data folder when no memory stick folder is mounted | Nothing to press; `--ms DIR` uses `DIR\VIDEO` as the PSP does | [movie-folder.md](movie-folder.md) |
| Drawing on several CPU threads (faster battles, same picture) | On by default; `--raster-threads N` sets the count, `--raster-threads 1` turns it off | [raster-threads.md](raster-threads.md) |
| The game's own debug menu (developer tools left in the code), opened on purpose | Start the game with `--debug-menu`; up / down, circle opens, cross goes back | [debug-menu.md](debug-menu.md) |
| Testing and debugging options, including scripted key and mouse input for tests | `--mission`, `--story-step`, `--perf`, `--skip-movie`, `--mute`, `--press`, `--click` and more | [command-line-options.md](command-line-options.md) |

## Checked and found to be the game's own (no page here)

These were checked while writing this folder. They are **native**: the port copies
them from the game's code, so they don't count as additions. Where they are documented
is in brackets.

- **Battle camera modes** (Active, Tracking, Manual) from the battle menu's Camera
  Mode, and their buttons (`docs/battle.md`, "Battle camera modes").
- **The battle menu on SELECT, pause on START and Battle Speed** (`docs/battle.md`,
  "Battle menu, pause and speed").
- **L / R to change the watched OKE in battle**, and the left stick doing it in the
  Manual camera (`docs/controls.md`).
- **The System Menu, Change Player Name and the name asked for on a new Battle Mode
  game** (`docs/screens.md`, "System Menu"). Only the keyboard they open is the port's:
  see [on-screen-keyboard.md](on-screen-keyboard.md).
- **The spinning part window** on OKE Configuration's parts lists (`docs/screens.md`).
- **Turning the OKE on OKE Configuration with the analog stick** (I / J / K / L on the
  keyboard) (`docs/screens.md`).
- **The chip grid's mini-map** and full-size grid (`docs/screens.md`).
- **The battle HUD**: radar, chip window and so on (`docs/battle.md`, "Battle HUD").

## Asked about but not found

- **Zooming out the OKE Configuration view** (the 3D OKE beside the menus): the port
  adds no such zoom. The only zoom the port adds is the chip grid zoom in Software
  Setup (OKE Configuration > Software), which may be the one meant.
- The **game itself** has a zoom for the OKE: the top menu's **Snapshot** (CDesignMngr
  mode 8), where **L / R** zoom, the stick turns the OKE and the d-pad moves
  it. It is **ported** (2026-12-05, PR 50) and is the game's own feature, so it has no
  page here (`docs/screens.md`, "Snapshot"). In Battle Mode it shows in the menu once
  bought from the Shop, as in the game.

## Small differences from the game (not features)

These are places where the port behaves a little differently from the game, by
choice or because something isn't copied yet. They have no button and no page, but
are listed so they aren't mistaken for the game's behaviour:

- In a local battle the game lets only one OKE be driven by the pad. If more than one
  OKE's program has pad chips, the port gives the pad to all of them and logs it
  (`docs/controls.md`).
- Deleting an OKE card in Select OKE Card also takes it off the teams it was on
  (`docs/screens.md`).
- Battle Speed **Fast** runs 30 battle steps per drawn frame. On the PSP its speed
  depended on the PSP's processor (`docs/battle.md`).
- In the chip grid the game glides the cursor while the grid jumps; the port moves the
  cursor at once and eases the grid (`docs/screens.md`).
- Network Play: a PC is never a slow PSP-1000, so the lobby always offers High Speed
  rooms. After a room, the Test Program, Battle Arena and Matchmaking list only the
  room's own teams and OKEs (the game also lists the host's own cards). See
  [network-play-pc.md](network-play-pc.md).
- A body that has no jump script still slides for 0.6 s on a JUMP chip (the port's
  stand-in; every body with the script jumps as in the game, `docs/coverage.md`).

Stand-ins for things not yet copied from the game (screens drawn in the port's own
layout, chips that do nothing yet) are tracked in `docs/coverage.md`, `STATUS.md` and
`README.md`, not here.
