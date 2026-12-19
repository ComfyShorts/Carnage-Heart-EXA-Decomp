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
  the gamepad.
- **The game is paused while the menu is open** (the default): its clock, its music
  and its sounds stop, and carry on where they were when you close the menu. Turn
  this off on the **General** page ("Pause the game while this menu is open") to let
  the game keep running behind the menu, as the first version did.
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
| Pause the game while this menu is open | On: the game, its music and its clock stop until the menu closes. Off: the game runs on behind the menu (it still sees no buttons) | at once |
| Background opacity | How dark the menu's background is (30-100 %) | at once |
| Menu size | Makes the menu's text and buttons bigger or smaller (75-200 %). The menu also grows with the window | at once |
| Open the settings folder | Opens the port's `data` folder (next to `CarnageHeartEXA-PC.exe`), which holds `settings.ini`, `controls.ini` and the saves | - |

It also shows the versions of SDL and Dear ImGui, the renderer and where the settings
were loaded from.

### Settings > Graphics

| Setting | Choices | Default | When |
|---|---|---|---|
| Toggle fullscreen | Window or fullscreen (borderless, the desktop's resolution). F11 does the same | window | at once |
| Picture filter | **Sharp pixels** (as on the PSP), **Smooth** (blurred), **Pixel art** (sharp but with soft edges between pixels, so uneven scaling looks even) | Sharp | at once |
| Fit to window | **Keep the PSP's shape** (black bars), **Whole-number scale only** (2x, 3x... the sharpest; bigger black bars), **Stretch to fill** (changes the picture's shape) | Keep shape | at once |
| Vsync | Wait for the monitor before showing a frame (no tearing) | on | at once |
| Show the frame rate | A small FPS counter in a corner of the window: how many frames a second the game shows (the PSP's is 60) | off | at once |
| Frame rate corner | Shown under Show the frame rate when it is on: **Top left**, **Top right**, **Bottom left**, **Bottom right** (`fps_corner` in `settings.ini`) | Top left | at once |
| Drawing | **GPU (the graphics card, default)** or **Software (the CPU, exact)**. The GPU renderer draws the game with the resolution, anti-aliasing and anisotropic settings, and the CPU skips what it draws; see [gpu-renderer.md](gpu-renderer.md) | GPU | next start |
| Present with | The SDL renderer that puts the picture on screen: Automatic, `direct3d11`, `direct3d12`, `direct3d`, `opengl`, `vulkan`, `gpu`, `software` (the list shows what your SDL has). If the one you pick fails, the port falls back to Automatic | Automatic | next start |
| Drawing threads | CPU threads that draw the game's picture (0 = Automatic, all cores up to 8; 1 = the old one-thread drawing). See [raster-threads.md](raster-threads.md) | Automatic | next start |
| Window size at start | 1x (480 x 272) to 8x | 2x (960 x 544) | next start |
| Aspect ratio | **The PSP's** (480 x 272, about 16:9), **16:9**, **16:10**, **4:3** (squeezed). The PSP's screen is already almost exactly 16:9, so there is no extra picture to show: the other shapes stretch or squeeze the same picture. "Stretch to fill" (Fit to window) ignores this | The PSP's | at once |

**Textures** (these change how the game's picture itself is drawn):

| Setting | Choices | Default | When |
|---|---|---|---|
| Texture filtering | **The game's choice** (as on the PSP: the game picks sharp or smooth for each texture), **Always sharp** (nearest), **Always smooth** (bilinear). Forcing smooth can blur text and pixel art | The game's choice | at once |
| Trilinear filtering | Wherever a texture has smaller copies (mipmaps, e.g. the battle ground), blend smoothly between them and inside them, so distant ground doesn't shimmer or show a seam between detail levels | off (the game's own choice) | at once |
| Anisotropic filtering | **Off** (as on the PSP), **2x**, **4x**, **8x**, **16x**: keeps textures sharp on surfaces seen at a low angle (the battle ground stretching away) by taking several samples along the slant. Costs drawing time on that ground: try 4x and watch the frame rate | Off | at once |
| PSP dithering | The game draws into a 16-bit picture. Where it turns dithering on, the PSP adds a fine 4 x 4 pattern that hides colour banding; the port now does the same. Off = flat bands of colour | on (as the PSP) | at once |

**Resolution** (right-hand column): **Internal resolution** (1x the PSP's up to 8x =
3840 x 2176 with the GPU renderer; 4x at most with Software) and **Anti-aliasing**
(Off, 2x, 3x, 4x supersampling; lowered to fit: GPU resolution x anti-aliasing at most
16, Software at most 8). Under them: the size it is drawn at, and with the GPU about
how much graphics memory that takes (orange above 1 GB; red if the card couldn't make
it). Both off by default, both at once. See
[internal-resolution.md](internal-resolution.md).

**Big see-through effects** (GPU only, under Anti-aliasing): **Full size (as the
rest)**, **Internal resolution** (default), **Half**, **Quarter**. Glows, smoke and blasts
that cover the screen many times over (the barrier when an OKE pushes into it) are drawn
at this size and laid over the picture, so 8x with anti-aliasing stays fast. It only
changes anything while anti-aliasing is on. At once; `effects_resolution` in
`settings.ini`. See [effects-resolution.md](effects-resolution.md).

**Defaults** (bottom of the right-hand column): **Reset all graphics settings** puts
every setting on this page (and the Picture effects page) back to the port's default:
the PSP's look, GPU drawing, a 2x window. It asks first. Fullscreen stays as it is.
Drawing, Present with, Drawing threads and Window size at start take effect at the
next start.

### Settings > Picture effects

The port's own effects on the finished picture, all **off by default** (the picture is
then exactly as the game draws it), all at once. All but Scanlines need the GPU
renderer (greyed out with Software).

| Setting | What it does | Default | Page |
|---|---|---|---|
| Brightness, Contrast, Gamma, Colour saturation | Colour sliders: -50..50, 50-150 %, 50-200 %, 0-200 % | 0, 100 %, 100 %, 100 % | [colour-adjustments.md](colour-adjustments.md) |
| Sharpening | Contrast-adaptive sharpening, 0-100 % | 0 % | [sharpening.md](sharpening.md) |
| FXAA | Cheap edge smoothing on the finished picture | off | [fxaa.md](fxaa.md) |
| Scanlines | Dark lines between the PSP's rows, 0-100 % (both renderers) | 0 % | [scanlines.md](scanlines.md) |
| Reset the picture effects | Everything on this page back to its default | - | - |

**Not offered, on purpose:**

- **An FPS cap (30).** The game's own clock counts PSP frames: a battle steps its
  simulation once a frame. Showing fewer frames would change how battles play out,
  not only how smooth they look. The game already runs at the PSP's 60.
- **HUD scaling.** The game draws its own HUD into the same 480 x 272 picture as
  everything else, so it can't be made bigger on its own.
- **A wider view (widescreen hack).** The PSP's screen is already 16:9; a wider view
  would mean changing the game's camera.
- **Turning fog off.** The maps use fog to hide where the world ends.
- **Adaptive vsync.** SDL's GPU renderer only offers vsync on or off.
- Not yet (maybe later): MSAA (supersampling covers it), bloom, texture upscaling
  filters, CRT screen curvature.

### Settings > Audio

| Setting | What it does | Default | When |
|---|---|---|---|
| Master volume | All of the port's sound, 0-100 % | 100 % | at once |
| Music | The background music and the opening movie's sound | 100 % | at once |
| Sound effects | Menu sounds, gunfire, explosions and the other effects | 100 % | at once |
| Mute | No sound at all | off | at once |
| Mute while the game window is in the background | Silent while another window has the focus | off | at once |
| Audio driver | SDL's way of reaching the sound card: Automatic, or one from the list (Windows: `wasapi`, `directsound`). `--audio-driver` on the command line wins | Automatic | next start |

These act on top of the game's own **Sound Levels** (System Menu), which stay as they
are in your save.

### Settings > Controls

A table of every PSP button with its keyboard keys and gamepad inputs (from
`controls.ini`, or the defaults). The left column shows each PSP button as a picture
(rest the mouse on it for its name; [controls-button-icons.md](controls-button-icons.md)). **Rebind them here:**

1. Click (or press) a binding, for example **Z** next to *circle*, to change it, or the
   **+** after them to add another one (up to 4 keys and 4 gamepad inputs a button).
2. A window asks you to press a key (keyboard column) or a gamepad button, or to push
   a stick or trigger most of the way (gamepad column).
   - **Escape** or **Cancel** leaves it as it was.
   - **Remove this binding** deletes the one you clicked.
   - F1, F11 and Escape are the port's own keys and can't be bound.
3. The change works at once (close the menu and try it). It is saved to
   `controls.ini` when you close the menu.

Also on this page:

| Setting | What it does | Default |
|---|---|---|
| The left stick also moves the D-pad | So the stick works in the menus (the PSP's menus read only the D-pad) | on |
| Stick deadzone | How far a stick or trigger must go to count (1-99 %) | 50 % |
| Restore the default controls | Puts every binding back to the port's defaults (saved when you close the menu) | - |

Below the table are the port's own keys (F1, F11, Escape). You can still edit
`controls.ini` by hand ([controls-and-rebinding.md](controls-and-rebinding.md)).

### Settings > Folders

| Setting | What it is | Default |
|---|---|---|
| Game files | The extracted disc: the folder holding `PSP_GAME` | a folder named `disc` next to `CarnageHeartEXA-PC.exe` if it holds `PSP_GAME`, else `data\game` (the ISO setup's, [rom-setup.md](rom-setup.md)); none, then the setup window opens |
| Saves | Where the game's saves go | `data\saves` next to `CarnageHeartEXA-PC.exe` |
| Decrypted EBOOT.elf | The file the menus' text is read from | `EBOOT.elf` beside `CarnageHeartEXA-PC.exe`, else in the game files folder, else `data\game\EBOOT.elf` |

Type a path or click **Browse...**; **Default** empties it (the port's default).
"In use now" shows what this run uses. All three take effect at the **next start**.
Changing Saves doesn't move your old saves: copy them to the new folder yourself.

The port is portable ([portable-install.md](portable-install.md)): a folder you pick
inside the port's folder is saved as a relative path (`disc`), one elsewhere on the
same drive without its drive letter (`\psp\chexa`), so the paths still work when a USB
drive gets another letter. Relative paths are read from `CarnageHeartEXA-PC.exe`'s folder.

Which wins, from strongest to weakest: a command-line option (`--disc`, `--saves`,
`--elf`, or the `CHEXA_DISC` environment variable for the disc), then this page,
then `disc\` next to the exe, then `data\game` (the ISO setup's), then `--default-disc DIR`
if one was given.

### Settings > Network

Your player name, the two UDP ports (game 47100, finding games 47101) and a
**connection check** that shows whether two PCs reach each other (Host, Find games on
the local network, Connect by IP address). Everything is on its own page:
[network-play-pc.md](network-play-pc.md).

### Port features > Features

At the top, **Button prompts** picks what the game's screens show for its buttons:
**Keyboard and mouse** (default), **Keyboard only** or **PSP buttons (the game's own)**.
It takes effect **at once** (`--button-prompts` for one run;
[keyboard-mouse-prompts.md](keyboard-mouse-prompts.md)).

The port's optional features below it are the same as their command-line options. They
take effect at the **next start**; the command-line option still turns one on for a
single run.

| Setting | Same as | Page |
|---|---|---|
| Unlock every chip and part | `--unlock-all` | [unlock-all.md](unlock-all.md) |
| Unlock all Shop items (off by default: the game's own Shop) | `--unlock-shop` | [shop-unlocked.md](shop-unlocked.md) |
| All OKEs can use every unique paint pattern (off by default; takes effect **at once**) | `--all-paint-patterns` | [all-paint-patterns.md](all-paint-patterns.md) |
| Button hints for a manual OKE in battle | `--battle-hints` | [manual-oke-button-hints.md](manual-oke-button-hints.md) |
| Start Test Program uses the OKE in progress (**on** by default; untick for the game's own) | none (`settings.ini` only) | [test-program-oke-in-progress.md](test-program-oke-in-progress.md) |

## settings.ini

The menu saves `settings.ini` when you close it (and F11 saves at once). You can also
edit it in a text editor while the game is closed:

- `data\settings.ini` next to `CarnageHeartEXA-PC.exe` (Linux: `data/settings.ini` next to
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
backend = gpu # gpu (the graphics card, the default) or software (the CPU, exact) (next start)
raster_threads = 0 # 0 = all CPU threads, at most 8 (next start)
window_scale = 2 # window size at start: 1 = 480 x 272
show_fps = no
aspect = psp # psp, 16:9, 16:10 or 4:3
texture_filter = game # game, nearest or linear
trilinear = no
anisotropy = 1 # anisotropic filtering: 1 (off), 2, 4, 8 or 16 samples
resolution = 1 # internal resolution: 1 = the PSP's 480 x 272, up to 8 (software: 4)
antialiasing = 1 # supersampling: 1 = off, 2, 3 or 4 (lowered to fit the limits)
effects_resolution = auto # big see-through effects: full, auto (internal resolution), half or quarter
dither = yes # the PSP's dithering, where the game turns it on
fps_corner = top_left # top_left, top_right, bottom_left or bottom_right
brightness = 0 # -50 to 50
contrast = 100 # percent, 50 to 150
gamma = 100 # percent, 50 to 200
saturation = 100 # percent, 0 (grey) to 200
sharpen = 0 # percent, 0 to 100
fxaa = no # edge smoothing filter
scanlines = 0 # percent, 0 to 100 (dark lines between the PSP's rows)

[audio]
volume = 100 # percent, 0 to 100
music = 100
effects = 100
mute = no
mute_in_background = no
driver = auto # auto, or an SDL audio driver (next start)

[folders]
# A relative path is from chexa-pc's folder; on Windows \path is on chexa-pc's own drive.
disc =
saves =
elf =

[port]
unlock_all = no
unlock_shop = no # every Shop item owned in Battle Mode
all_paint_patterns = no # every OKE can wear every OKE's unique Paint Pattern 4 (5, 6, 7...)
battle_hints = no
test_oke_in_progress = yes # Software Setup's Start Test Program uses the OKE being edited
button_prompts = keyboard_mouse # keyboard_mouse, keyboard or psp: the buttons the game's screens show

[menu]
opacity = 85 # percent, 30 to 100
size = 100 # percent, 75 to 200
pause = yes # the game stops while the menu is open

[network]
name = Player
port = 47100 # UDP port for game traffic
lan_port = 47101 # UDP port for finding games on the local network
last_address = # the last address typed for Connect by IP address
id = # this install's player id, made the first time (don't copy it to another PC)
```

Lines that can't be read are skipped and the start-up log (`[settings]`) says which.
A command-line option wins over the file for that run and is never written back to it.
Delete the file to go back to every default.

## Options for testing

- `--settings-menu PAGE` opens the menu at start on a page: `general`, `graphics`,
  `effects`, `audio`, `controls`, `folders`, `network` or `features`.
  In that run the menu doesn't pause the game, even with "Pause the game while this
  menu is open" on, so `--frames` and `--window-shot` (which count the game's frames
  with `--startup`) are still reached. `settings.ini` isn't changed.
- `--window-shot N FILE` saves the whole window (menu included) as PNG at displayed
  frame N. `--shot` saves only the game's own picture, without the menu.

## Not done yet

- **Sharp render-to-texture pictures** at the higher internal resolution (emblems,
  card pictures stay PSP-size inside the sharper picture). See
  [internal-resolution.md](internal-resolution.md).
- **Widescreen with more picture, frame interpolation:** these would need the game's
  own screen layout or clock to change, so they are not planned.
- A search box and presets, as in some other ports' menus.

## Limits

- The menu is the port's: the game's own screens are unchanged and know nothing of it.
- Text boxes in the menu (the Network page's name and address) take typed letters
  again since 2026-12-12 (PR 131; before, only Backspace worked). Fixed in the cloud;
  the owner's Windows result isn't recorded.
- Built without Dear ImGui (offline when first configured, or no C++ compiler), the
  port runs normally and F1 does nothing; `settings.ini` still works. The start-up log
  says `[overlay] built without Dear ImGui`.
- START + SELECT on a real gamepad (the 8BitDo Pro 3) and the folder pickers are not
  tested on Windows yet (see `MODLOG.md`); the combo is tested with SDL's virtual
  gamepad.
- Not tested with the game yet (no disc in the cloud where it was written): whether
  the game turns dithering on at all (the log says `[ge] the game draws with dithering
  on` the first time it does), how trilinear and the texture filter look on real
  screens, the audio levels and the pause with real sound. The renderer options are
  tested on test drawings (`gu_render`).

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
  game while it's open, the pause, rebinding a key and a gamepad button, controls.ini
  written on close); `controls_mapping` (the START + SELECT timing rules); `gu_render`
  (the texture filter override, trilinear, anisotropic filtering, dithering, the
  internal resolution and supersampling); `gu_render_scaled` (every renderer check with
  the 2x copy drawn alongside).
