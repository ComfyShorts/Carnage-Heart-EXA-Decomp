# How the project works

A plain-language map of the project for someone new to decompilation. It links to the
detailed docs instead of repeating them. Anything marked **(not verified)** is a
summary that wasn't checked against the code when this page was written.

## What a "non-matching decomp" is

The game ships as one PSP executable, `EBOOT.BIN`: MIPS machine code. A decompilation
turns that machine code back into readable source code.

- A **matching** decomp writes C that compiles back to the exact same bytes. That
  needs the original compiler and a lot of trial and error.
- A **non-matching** decomp, like this one, writes C that **behaves** like the game,
  without trying to produce the same bytes. That is enough for a PC port, and it lets
  the code be written plainly.

The repository has two separate parts:

1. **The split**: `make split` cuts your own decrypted EBOOT into assembly
   (`asm/`, `assets/`, `eboot.ld`, all gitignored), and `make check` reassembles them
   byte-for-byte. It is a reference for reading the code, not part of the port. See
   the README ("How the split works") and [imports.md](imports.md).
2. **The PC port**: hand-written C that does what the game's code does, running on a
   PC instead of a PSP. That's everything under `src/`.

To learn what a game function does, we read a Ghidra export (`orig/ghidra_export.c`,
gitignored and never copied) and describe the behaviour in our own C. Addresses in
comments and docs are "splat" addresses; Ghidra's are 0x08804000 higher.

## The repository

| Path | What it is |
|---|---|
| `src/game/` | The game, rewritten by hand: start-up, the screens and menus, Battle Mode, the battle itself, Story Mode, saves, sound and movie players. Each file says which game functions it follows. See [src/game/README.md](../src/game/README.md) |
| `src/platform/` | The **PC platform layer**: the PSP's system calls ("imports") rewritten on SDL3, one file per subsystem (`files.c`, `kernel.c`, `threads.c`, `input.c`, `audio.c`, `gu.c`, `ge.c`, `display.c`, `savedata.c`, `video.c`, `atrac.c`, `sas.c`, ...) |
| `src/game/net/` | The game's network layer rewritten on the transport below: rooms, joining, messages (`netplay_net.c`), the battle input lockstep (`netplay_lockstep.c`) and the Wireless team swap (`team_swap.c`). The Network Play screens are `src/game/netplay_*.c` |
| `src/platform/net/` | The port's own network transport, independent of the game: a UDP host / client on ENet with LAN discovery (`pcnet.c`) and the F1 connection check (`net_check.c`). See [network-play.md](network-play.md) |
| `src/platform/gpu.c`, `src/platform/shaders/` | The GPU renderer (Vulkan through SDL3's GPU API) that runs the same GE display lists on the graphics card; the default since 2026-12-06 |
| `src/overlay/` | The F1 settings menu: C++ with Dear ImGui, not game code (`overlay.cpp`; `overlay_none.c` when built without Dear ImGui) |
| `src/pc/main.c` | The program's entry point: command-line options, mounting the disc, opening the window, starting the game |
| `tests/` | Test programs run by CTest (see "Tests" below) |
| `tools/` | Python and shell helpers: the split, the import list, the pack format (`chexa_pack.py`), the dependency setup (`setup_pc_deps.sh`), the Windows build (`build_windows.sh`), screenshot diffs (`png_diff.py`) |
| `docs/` | How each part works and what is still a stand-in |
| `config/`, `include/`, `Makefile` | The split's configuration |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | The port's build. `cmake/imgui.cmake` and `cmake/enet.cmake` download Dear ImGui and ENet when the build is configured; neither is kept in the repository |

Never in the repo (gitignored): `iso/`, `orig/`, `asm/`, `assets/`, `build/`, `dist/`,
`saves/`, `.venv/`, `.deps/`, `eboot.ld`.

## How the PSP system calls are rewritten on SDL3

The game talks to the PSP through 299 system functions (listed in
[imports.md](imports.md)): open a file, start a thread, draw a triangle, play audio,
read the buttons. The port gives each of them a C function with the same name and
arguments, in `src/platform/`, built on SDL3 and the host OS:

- **Files** (`files.c`): the game's paths such as `disc0:/PSP_GAME/USRDIR/...` map to
  the disc folder you pass with `--disc`, read-only and case-insensitive like a UMD.
- **Threads and timing** (`kernel.c`, `threads.c`): each PSP thread is an SDL thread.
  The PSP runs one thread at a time; here they really run in parallel, and the game's
  own locks keep shared data safe (see the comment at the top of `kernel.c`).
- **Graphics** (`gu.c`, `ge.c`, `display.c`): the game drew through Sony's `libgu`
  library and the GE graphics chip. The port has its own `libgu` (`gu.c`) that builds
  the same display lists, a software renderer that executes them (`ge.c`), and a
  display that hands the finished 480x272 frame to SDL (`display.c`,
  `sdl_platform.c`). The renderer queues a list's shapes and draws them when the list
  stops, split into bands of rows over several CPU threads (same picture as one
  thread; `--raster-threads`). See [graphics.md](graphics.md), "Performance".
  **Since 2026-12-06 the default is the GPU renderer** (`gpu.c`): it takes the same
  display lists and draws them on the graphics card with Vulkan (through SDL3's GPU
  API), which allows internal resolution up to 8x, anti-aliasing and the picture
  effects. The software renderer stays as an option and as the exact reference
  (`--software`, F1 > Graphics). See "Plan: a GPU renderer" below and
  [mod-features/gpu-renderer.md](mod-features/gpu-renderer.md).
- **Network** (`src/platform/net/`, `src/game/net/`): the PSP's ad hoc wireless calls
  (`sceNet*`) stay logging stubs that nothing reaches. Instead the game's network
  layer is rewritten by hand on a UDP transport (ENet), so PCs on a network can play
  the game's Network Play and swap teams. Battles stay in step by sending only the
  pad input each frame (input lockstep), which needs every PC to run the battle the
  same way: battles in Network Play use a fixed 1/30 s step. See
  [network-play.md](network-play.md).
- **Input** (`input.c`, `controls.c`): keyboard and gamepads stand in for the PSP's
  buttons. See [controls.md](controls.md).
- **Sound and video** (`audio.c`, `sas.c`, `atrac.c`, `video.c`): the PSP's audio
  channels are SDL audio streams; the effects mixer (`sceSas`) is rewritten; music
  (ATRAC3plus) and the movies (`sceMpeg`) are decoded by libavcodec, loaded
  dynamically. See "Sound" in [screens.md](screens.md).
- **Saves** (`savedata.c`): `sceUtilitySavedata*` writes folders laid out like a
  memory stick's `PSP/SAVEDATA`. See "Save data" in [screens.md](screens.md).

Every import logs its first call, and imports that are still stubs are listed at exit,
so missing pieces show up in the log.

## How the disc and EBOOT.elf are read at run time

The repository contains no game data. Everything the game needs comes from your own
copy at run time:

- **The disc folder** (`--disc DIR`, for example `/mnt/c/psp/chexa` or
  `C:\psp\chexa`): models, textures, sounds, scripts, OKE designs. The game keeps most
  of them in a pack: an index (`chexa.idx`) and archives (`common.dat`, `voice.dat`),
  read by `src/game/packfile.c` with its decompressor in `lz.c`. `src/game/fileio.c`
  is the game's file layer, including "file sets" (bundles loaded in one read).
- **The decrypted EBOOT** (`orig/EBOOT.elf`, or `--elf FILE`): some text and tables
  live in the executable, not the pack (menu strings, help lines, part data). Instead
  of copying them, `src/game/gamedata.c` opens your EBOOT and reads them by address
  (`gamedata_word`, `gamedata_string`). Without it, interface text is missing.

### First-start setup from the player's ISO (2026-12-11)

For a public release the player has no extracted folder, only an ISO.
`src/platform/rom_setup.c` (docs/mod-features/rom-setup.md) covers that:

- A small ISO 9660 reader (2048-byte sectors, plain directory records, names compared
  without case and without `;1`) finds `PSP_GAME/PARAM.SFO`; its `DISC_ID` must be
  `NPUH10188`, and `chexa.idx`, `common.dat`, `voice.dat` must be there.
- `PSP_GAME` without `SYSDIR` is copied to `data/game.new/`, then (once the EBOOT is in
  place too) renamed to `data/game/`. The old `data/game` is renamed away first and only
  deleted after the swap, so a failed setup never leaves the player without files. A
  `.extracted` marker lets a setup quit at step 2 resume there.
- **The EBOOT can't come from the ISO**: the disc's `EBOOT.BIN` is encrypted (`~PSP`) and
  its `BOOT.BIN` is all zeros. Decrypting it would mean shipping PSP decryption code and
  keys (DRM, AGENTS.md rule 5), so the owner chose (2026-12-11) to ask for PPSSPP's dump
  instead. It is accepted only if its size and SHA-256 match the one EBOOT the port's
  addresses were taken from (a hash in the code, not game data).
- The setup window is plain SDL_Renderer with `SDL_RenderDebugText`, opened before the
  game's window, so it needs no game files and no ImGui. It runs only for an interactive
  start (`--startup` without `--frames`) with no disc or no EBOOT found, or when asked
  (`--iso`, `--eboot`, `--reset-iso`, the F1 button's marker file
  `data/setup-game-files-again`). Disc search order: command line, settings.ini,
  `disc/` beside the exe, `data/game/`, run.bat's default.

## Chip programs and the interpreter

An OKE (the game's robot) is programmed with a grid of "chips". How a program is
stored in an OKE design and how the battle runs it is documented in
[program-format.md](program-format.md).

- `src/game/okedb.h`: the layout of one OKE design (hardware and software).
- `src/game/pgchip.c` / `pgchip.h`: the interpreter that steps through the chips each
  battle tick, as the game's `CBattleOkePgChip` does. It asks the battle for answers
  (is an enemy in range? is a button held?) and orders actions (move, turn, fire)
  through a table of callbacks that the battle provides.
- `src/game/pgchip_edit.c`, `oke_soft.c`, `oke_param.c`: the chip editor in OKE
  Configuration (Software Setup). See "Software Setup" in [screens.md](screens.md).

The planned mod (a text CLI instead of the grid) would build on this format. It
doesn't exist yet.

## How a battle is put together

See [battle.md](battle.md) for the details and the list of stand-ins.

- `battle_menu.c`, `team_menu.c`, `oke_menu.c`, `shop_menu.c`: the Battle Mode
  screens that choose the OKEs, teams and map.
- `battle_sim.c`: the simulation. Each OKE runs its chip program through `pgchip.c`;
  the answers and actions are the game's (sensing, weapons, damage, hit boxes).
- `oke_script.c`: each body's motion scripts (walking, turning, attacks) and the
  physics that move the body. Like the game, an OKE plays two scripts at once: the
  main script (stand, walk, turn, attack) and a weapon-layer script (fire and aim)
  whose poses move only the upper body. Both run the same commands, so an OKE can
  walk and shoot at the same time; an attack, dash or hit drops the weapon layer.
  On top of both, an "ext pose" turns single bones by a weight: the battle's gun
  aiming (`update_turret()` in `battle_sim.c`, the game's `UpdateTurret`) uses it to
  point the weapon mount and the turret at the target.
- `battle.c`: the 3D scene (terrain from `terrain.c`, OKE models from `okemodel.c`),
  the HUD and the camera.
- Manual control: the lesson OKE reads the pad through its Button Input chips; see
  "Manual" in [battle.md](battle.md).
- Replays (`replay.c`): every battle is recorded as its setup, the seed and each
  step's length and pad; Start Replay runs `battle_sim.c` again from that record (the
  game also re-runs the battle instead of storing pictures). `replay_files.c` saves
  and loads records as `REPL<n>.CHE` in the Replay Data folders (the port's own file
  contents in the game's folders). See "Replays" in
  [battle.md](battle.md).

**(not verified)** The header comment of `battle_sim.h` still describes firing and
damage as stand-ins; later commits ported them, so that comment may be out of date.

## How Story Mode is put together

See [story.md](story.md). In short:

- Story Mode is one linear list of 85 steps (`storydb.c` reads the game's table from
  your EBOOT). `story.c` walks it the way the game's `CTutorialFlow` does: chapter
  title cards, story scenes, lessons, missions, then the ending.
- `scene.c` is the scene player: it runs the `.chs` scripts in `adv/` (dialogue,
  pictures, music, voices, the lesson highlights).
- The briefing hub (the game's `CBriefingMngr`) is the Battle Mode screens with the
  hub's items, in `battle_menu.c`; `lesson.c` has the lesson cards. Lessons and
  missions fight with the same battle code as Battle Mode.
- Two things in the save drive the lessons. The **menu words** say which menu items show,
  so every menu is built again when it opens and after a script. The **hidden scripts** wait on
  a menu; `battle_menu_field(menu, key)` plays one when that menu shows, so each
  screen calls it on opening and on coming back.
- `tests/story_days.txt` plays all 13 lesson days as tests (`story_day_*`).
- Progress is saved as Story Data (see "Save data" in [screens.md](screens.md)).

## Start-up and the frame loop

`--startup` runs the game's own start-up path (`src/game/startup.c`): the entry point,
the C runtime start-up, `main`, `CApplication::Init`, then a frame loop drawing the
current screen through CRender (`render.c`). The first screen is the entrance
(`entrance.c`: logo, opening movie, title, menus). See [startup.md](startup.md) and
[screens.md](screens.md).

## The portable install (data folder)

Everything the port writes lives in `data/` next to the executable
(`src/platform/portable.c`, `docs/mod-features/portable-install.md`): `settings.ini`,
`controls.ini` and the saves. Paths in `settings.ini` are read relative to the
executable's folder (on Windows `\x` means the executable's drive), and the folder
picker stores them that way, so the folder still works from a USB drive with another
letter. Game files are looked for in `disc/` next to the executable before run.bat's
`C:\psp\chexa`. On Windows, the first start that makes `data\` copies the old
`%APPDATA%\chexa-pc` files into it (never over a file, the old folder left alone).
If `data/` can't be made, that run falls back to the old per-user folder.

## The port's settings menu (F1 overlay)

The port has its own PC settings menu, separate from the game's screens
(`docs/mod-features/settings-overlay.md`). How it fits in:

- **Settings** live in one C struct, `g_settings` (`src/platform/settings.c`), loaded
  from `settings.ini` before the command line is read. The command line wins for that
  run and is never written back. Defaults keep the game as on the PSP.
- **The menu** is `src/overlay/overlay.cpp`, the only C++ in the project, drawn with
  Dear ImGui's SDL3 and SDL_Renderer backends. The rest of the port calls it through a
  small C interface (`overlay.h`). Without Dear ImGui, `overlay_none.c` stands in.
- **Events** go to the menu first (`psp_platform_pump`). F1 toggles it, F11 is
  fullscreen. On a gamepad START + SELECT toggles it: `psp_ctrl_pads_poll` runs the
  merged pad buttons through `controls_menu_combo` (`controls.c`), which holds a lone
  START or SELECT back for 100 ms so the game never sees the combo's press. While it is open it takes every input event and the pads read as
  untouched (`psp_ctrl_set_blocked`), so the game sees no buttons.
- **Pause** (on by default, `[menu] pause`): `psp_display_set_paused` stops the game
  thread at its next `sceDisplayWaitVblankStartCB` and leaves the paused time out of
  the display clock (so the game's frame count doesn't jump), and `psp_audio_set_paused`
  pauses the audio device. The game is never stopped in the middle of a frame.
- **Rebinding** edits a copy of the controls (`Controls`), which `psp_controls_replace`
  makes live at once; `psp_controls_save` writes `controls.ini` when the menu closes.
  While a "press a key" window is open, the next key, pad button or stick push is the
  new binding, and nothing else sees it.
- **Audio levels:** master and mute are the SDL device gain; music (PSP audio channels
  0-7) and effects (the sound mixer's source) are scaled in `channel_output`.
- **Picture options in the renderer:** `psp_ge_set_enhancements` sets atomics the
  rasterizer reads as each primitive starts: a forced texture filter, trilinear (mip
  mode 2 and bilinear wherever a texture has levels) and the PSP's dither (the DTE
  4 x 4 matrix from DITH1-4 added to the colour before a 16-bit write).
- **Drawing:** the menu is drawn last, on the main thread, over the scaled game picture,
  just before `SDL_RenderPresent`. The PSP-sized logical presentation is lifted while it
  draws, so it uses the window's own pixels.
- **What is live and what waits:** fullscreen, filter, fit, vsync, the FPS counter,
  aspect, the texture options, audio levels, pause and the menu's own look apply at once (`psp_platform_apply_display`). The renderer,
  raster threads, window size, folders and the port's features are read at start-up,
  so they apply at the next start.
- **Not offered:** an FPS cap below 60. The game's clock is the PSP frame: the
  display's frame interval sets the game's `dt`, and battles step once a frame with that
  `dt`, so fewer frames would change how a battle plays out. HUD scaling: the HUD is
  drawn into the same 480 x 272 picture as everything else.

## The high-resolution renderer (branch `claude/project-thread-7ouiyv`, steps 1, 2 and 4 done)

The owner asked for internal resolution, anti-aliasing and anisotropic filtering, and
said go on 2026-12-05. All need the software GE (`ge.c`) to sample or draw more than
the PSP does. Everything is off by default.

**Step 1, anisotropic filtering (done):** in `draw_triangle`, when a mipmapped
texture's footprint on a pixel is long one way and short the other (ground seen at a
low angle), up to 16 samples are taken along the long axis, each at the level the
short axis asks for, and averaged (`psp_ge_set_anisotropy`). Sprites are not affected.

**Step 2, internal resolution (done, by drawing twice):** the plan said "draw only into
the shadow and average it down into VRAM when the game reads it". What was built is
simpler and safer: every primitive drawn into a buffer the game *displays* is drawn
twice, once into VRAM exactly as before and once into that buffer's shadow, N times
wider and taller, with its own depth buffer (`shadow_target`, `emit`). So VRAM, which
the game reads back, copies and uses as textures, never changes (a test checks it is
byte-identical at 1x, 2x, 3x, 4x). The cost is 1 + N x N times the drawing, about 25 %
more than drawing the shadow alone at 2x. Details in `ge.c` ("internal resolution"):

- A shadow is made at the first draw into a buffer `sceDisplaySetFrameBuf` showed
  (the two most recent), at most 4, rows 0..271 only.
- **Staying true to VRAM:** each shadow keeps a "mirror" of the 1x rows as the GE left
  them. Before a list draws into it, VRAM rows that differ (the game wrote them: a
  movie frame) are copied up; after the list the mirror takes VRAM's rows. A block
  transfer into it is copied up at once. The display does the same row check.
- Points become N x N squares and lines N lines side by side, to keep their size.
- Raster threads: the shadow is a second queued target (`qslot` 1); its jobs go before
  the 1x ones, so a primitive reading the buffer it draws into reads it first.
- Changing the scale frees every shadow between two lists.

**Step 4, supersampling (done):** the shadow is drawn at resolution x anti-aliasing
(at most 8) and `psp_display_snapshot_hi` averages each aa x aa block for the window.

**Step 3, not done:** render-to-texture buffers (emblems, card pictures, any picture
the game draws and then uses as a texture) are still drawn at 1x only, so they look as
on the PSP inside the sharper picture. Doing them needs the shadow to be sampled as a
texture: a later step if the owner wants it.

**Measured cost** (cloud, 4 threads, a synthetic 3-layer textured full screen, 5551):
1x 4.3 ms, 2x 17 ms, 3x 33 ms. A busy 3v3 battle is 11-15 ms at 1x there, so 2x is
likely 45-75 ms (13-22 fps) on that machine: **not tested in a real battle** (no disc
in the cloud). The owner's PC will differ. A GPU renderer would make the scale nearly
free but is a rewrite of the whole GE back end: not planned unless the owner asks.
(Later the owner asked for it: see the next section. The GPU renderer is the default now.)

## About the "Plan" sections below

Each "Plan" section was written before its work started, as AGENTS.md asks, and kept as
the record of how that part was designed. **As of 2026-12-12 (main after PR 140) every
plan below has been carried out and merged into main, and there are no open pull
requests.** The branch named in a heading is where the work was done. Status lines
inside a plan such as "done on the branch (not committed yet)" describe the moment they
were written. Steps a plan lists as left, later or not done are still not done unless
[README.md](../README.md) says otherwise.

## Plan: a GPU renderer (approved 2026-12-05; steps 1-6 done, GPU is the default)

**Why:** the port draws the game on the CPU (a software copy of the PSP's graphics chip,
`ge.c`). Every pixel is CPU work, so the internal resolution can't keep up: on the
owner's Ryzen 7 7800X3D a big battle ran at about 20 fps at 2x and 8 fps at 2x with 2x
anti-aliasing (2026-12-05). A graphics card draws pixels thousands at a time, so 4x
with anti-aliasing at 60 fps becomes easy. This is how PPSSPP does it.

**Ground rules:**

- **The GPU renderer becomes the default** (owner's decision, 2026-12-05), once step 6
  passes the owner's screen-by-screen comparison. Until then each GPU step is an
  option and software stays the default, so the game never breaks mid-way.
- The software renderer stays, unchanged, as an option: the exact reference the GPU
  renderer is checked against, and the automatic fallback when the GPU can't start (a
  log line says so). The settings menu gets **Renderer: GPU / Software** (next start).
- The game code (`src/game`) doesn't change: both renderers take the same GE display
  lists.
- Each step is its own PR with tests, docs and a MODLOG entry, as usual.

### How it would work

1. **SDL 3.4's GPU API (SDL_GPU)** on the graphics card: Direct3D 12 on Windows (the
   32-bit `d3d12.dll` ships with Windows 10), Vulkan as the fallback. The window's
   SDL_Renderer is created on the same GPU device (`SDL_CreateGPURenderer`), so the F1
   menu, the FPS counter and the picture filters keep working, and the GE's finished
   picture is handed to it without a copy (`SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER`).
   Both are in the SDL the port already builds (checked in its headers).
2. **Vertices stay on the CPU.** `ge.c` already decodes, transforms, lights and clips
   every vertex (about 0.65 ms a battle frame); that code is shared. The GPU gets the
   finished screen-space vertices in batches and only draws the pixels.
3. **One shader for the PSP's pixel stage:** the five texture functions, alpha test,
   fog, the separate specular colour, clear mode, and (an option) the PSP's 16-bit
   colour and dithering. Blending, depth, stencil, culling and colour masks map to GPU
   pipeline state, cached by state. The PSP modes a GPU can't blend directly (rare: two
   different fixed colours) fall back to blending in the shader.
4. **Textures** are decoded on the CPU into RGBA (the PSP formats, CLUTs, swizzling:
   `ge.c`'s decoder, shared) and uploaded once, kept in a cache by address, format and
   a hash of the data and CLUT. Mipmaps, trilinear and anisotropic filtering become the
   GPU's own samplers (free).
5. **Frame buffers:** each VRAM buffer the game draws into gets a GPU render target at
   the internal resolution, with depth and stencil. When the game uses a buffer as a
   texture (emblems, card pictures), the GPU target is used directly, so those are
   sharp too (the step the software renderer couldn't do).
6. **Keeping VRAM right** (the hard part): the game can read VRAM back and write it
   itself. After each list, the buffers it drew are averaged down to 1x on the GPU and
   copied back into VRAM, so the game reads what it expects. Rows the game wrote itself
   (movies) are found with the same "mirror" check as now and uploaded. Block
   transfers and `sceGuCopyImage` go through the same path. A `--perf` counter shows
   how much is copied back each frame, so it can be trimmed to what the game really
   reads once that is known.
7. **Anti-aliasing:** real MSAA (2x/4x/8x) becomes possible, much cheaper than
   supersampling; supersampling stays as an option.

### Change after step 1: Vulkan first

Step 1 uses **Vulkan only** (SPIR-V shaders), on Windows too, instead of Direct3D 12
first: one shader format, no runtime shader compiler, and the same path runs in the
cloud tests (Mesa's lavapipe). NVIDIA (the owner's RTX 3060), AMD and Intel ship 32-bit
Vulkan drivers. Direct3D 12 is added only if Vulkan causes trouble.

### Shaders and the build

Shaders are written once in GLSL. At build time `glslang` makes SPIR-V (Vulkan) and
`spirv-cross` makes HLSL (Direct3D 12), compiled when the game starts with Windows' own
`d3dcompiler_47.dll`. Only those generated files and the GLSL are kept in the repo (no
game data). No new DLL ships with the game.

### Testing

- The cloud has no graphics card, but Mesa's `lavapipe` runs Vulkan on the CPU, so the
  GPU renderer can run in the tests there (slowly).
- `chexa-gu-test` draws every renderer check through both renderers and compares the
  pictures (with a small tolerance: GPUs round differently from the PSP).
- Game screens still need the owner's Windows tests (no disc in the cloud), with
  `--window-shot` pairs: software vs GPU.

### Steps (each its own PR)

1. **Device and window:** the GPU device, the shared SDL_Renderer, the shader build,
   and the menu's Renderer choice. The game still draws in software; this proves the
   GPU path works on the owner's PC (Direct3D 12 and Vulkan).
2. **Untextured drawing:** clears, flat and Gouraud triangles and sprites, depth, into
   GPU render targets, shown in the window. Test scenes compared with software.
3. **Textures:** decoding, the cache, texture functions, alpha test, blending.
4. **The rest of the pixel stage:** fog, specular, stencil, masks, dithering, mipmaps,
   lines and points.
5. **VRAM in step:** buffers as textures, copy-back after each list, movies, block
   transfers. First full game screens on the GPU.
6. **Internal resolution, MSAA, anisotropic on the GPU,** the docs page, and the owner's
   comparison of every screen type: menus, story, battles.

**Size, honestly:** this is the biggest job in the port so far, roughly as big as the
software GE itself. Expect the six PRs to take several working sessions, with the
owner's Windows test after each. Each step only matters once step 5 is in, because
before that the game can't run on the GPU.

**Risks:**

- How often the game reads VRAM back isn't known. If it reads every frame (some games
  read the screen for a blur or a menu background), the copy-back costs time. The step 5
  counter will tell.
- 32-bit: SDL_GPU on 32-bit Windows needs a 32-bit Direct3D 12 or Vulkan driver.
  Windows 10 ships 32-bit Direct3D 12; NVIDIA and AMD ship 32-bit Vulkan. **Not tested
  yet:** step 1 checks it on the owner's PC before anything else is built.
- The picture won't be pixel-identical to the PSP's (GPUs round differently). That's
  why software stays the default.

### How step 2 works (2026-12-05)

- The software GE keeps drawing VRAM at 1x, exactly as before. With the GPU renderer on,
  `ge.c` also sends each primitive aimed at a **displayed** buffer to `gpu.c` as
  screen-space triangles (culling done on the CPU as `draw_triangle` does it; sprites,
  lines and points become quads). The GPU draws them into its own copy of that buffer
  (a colour and a depth texture) at the internal resolution.
- A primitive the GPU can't draw yet (textures, alpha test, fog, separate specular,
  stencil, pixel masks, logic ops, colour test, doubled-alpha or ABS blends) marks the
  copy **incomplete** until the next full-screen clear (libgu clears in strips: the
  strips in a row are added up). The window shows the GPU copy only when it is complete
  and VRAM holds nothing the game wrote itself; otherwise the software picture, at 1x.
- At the end of each list the copy notes VRAM as the GE left it (a "mirror"). A row
  that differs later was written by the game (a movie): the next list copies VRAM up
  again, and so does a block transfer into the buffer.
- In GPU mode the software GE's own internal-resolution copy is off (it would draw the
  same pixels twice on the CPU). Until step 3, game screens nearly all use textures, so
  the window mostly shows the 1x software picture, enlarged.
- Test: `gpu_ge_draw` / `gpu_ge_draw_2x` (tests/gpu_ge_test.c) draw clears, flat and
  Gouraud triangles, sprites, four blends, the depth test, culling, lines and points on
  a game-like thread and compare the GPU copy with VRAM.

### How step 3 works (2026-12-05)

- Textures: `ge.c` decodes level 0 to RGBA with the software GE's own `texel()` (every
  format, swizzling, CLUTs), so the GPU sees exactly the software's texels. They are
  kept on the GPU by a 64-bit key: a hash of the texture's address, format, size, CLUT
  mode, the CLUT's entries and the texture's bytes. The bytes are hashed again only when
  the texture state, the CLUT or the display list changes, or when a primitive or block
  transfer writes over them. Textures that queued software primitives still draw into
  are drawn first. Up to 1024 textures / 256 MB, least recently used out first.
- `ge.frag` does the texture function (modulate, decal, blend, replace, add, alpha from
  the texture, doubling) and the alpha test in the same integer arithmetic as
  `tex_function` / `plot_tx`. Colours are interpolated without perspective (as the
  software GE does), texture coordinates with it (the vertex carries clip w).
- Filtering as the software GE picks it: triangles without mipmaps take the magnifying
  filter; a sprite takes the minifying or magnifying one from its texel step, measured
  at the size the GPU draws it (so it matches the software internal resolution).
- Still incomplete frames: fog, separate specular, stencil, mipmaps, pixel masks, logic
  ops, colour test, textured lines/points, doubled-alpha and ABS blends.
- Test: `gpu_ge_draw`, `_2x`, `_3x`, `_4x` compare with VRAM at 1x and with the software
  GE's own internal-resolution copy above that. With the disc (cloud, lavapipe): menus
  and story scenes are drawn by the GPU and look the same as Software at 2x; battles are
  shown from the software picture (fog).

### How step 4 works (2026-12-06)

- **Fog and the separate specular colour:** each vertex carries its fog value and
  specular colour (both interpolated without perspective, as the software GE does);
  `ge.frag` adds the specular colour and mixes in the fog colour in the same integer
  arithmetic as `add_spec` / `fog_mix`.
- **Stencil:** the GPU copy's depth texture has a real 8-bit stencil (D24S8, or D32S8
  where the driver lacks it). The PSP's stencil test and its six operations map to the
  GPU's (INCR/DECR clamp; the reference set per batch; REPLACE values rounded as a
  5551/4444 buffer keeps them). On the PSP the stencil *is* the colour buffer's alpha,
  so with the test off the GPU keeps the two in step by approximation: a primitive that
  writes alpha REPLACEs the stencil with that alpha (a clear's alpha, the primitive's
  colour alpha, or opaque when the texture gives the alpha). Good enough for what the
  game does (battle shadows: clear to 0, REPLACE 255, then test LESS).
- **Pixel masks:** whole-byte channels become the GPU's colour write mask; a channel
  only partly masked is still "can't draw".
- **Mipmaps:** every level is uploaded (levels must halve, as the game's do). The level
  is worked out in `ge.frag` as `lod_of` does it: the largest texel step across and
  down the pixel, `log2` plus TLEVEL's bias (or the bias alone in constant mode), then
  `textureLod` with the game's nearest/linear level filter. Using the GPU's own level
  choice (a Euclidean length) differed on about 5% of a test floor's pixels.
- **Textured lines and points:** points sample with the minifying filter, lines with the
  magnifying one, as `plot` / `draw_line`.
- **Dithering: left out.** The GPU copy is 8 bits a channel; where the game draws into
  a 16-bit buffer it isn't rounded or dithered, so gradients look a touch smoother than
  on the PSP. The settings menu's "PSP dithering" applies to Software only.
- **Screen-space interpolation (a fix found in the battle test):** the vertex shader
  gives the GPU the position with w = 1 and the texture coordinates as u/w, v/w and 1/w,
  divided per pixel in `ge.frag`. Giving the GPU the clip w (step 3) made it lose whole
  floor triangles that reach far off the screen near the camera: black corners in
  about half the battle frames (seen with Mesa's lavapipe; whether other drivers do it
  is not known). The software GE interpolates in screen space too, so this matches it
  more closely as well.
- Still "can't draw": logic ops, the colour test, doubled-alpha and ABS blends, DXT
  textures, mipmap levels of unusual sizes. In a battle (cloud, lavapipe, 2x) about 1 in
  150 frames came from software; the rest from the GPU.
- Test: `gpu_ge_draw` .. `_4x` add a fog triangle, a lit textured quad with the separate
  specular colour, a textured line, a stencil ZERO/REPLACE/test sequence, a pixel-mask
  sprite, and mipmapped floors (nearest and linear level). The black-corner case did
  not reproduce in a test scene; it was checked on the game's battle (8 frames dumped
  after their display list: all drawn after the fix, 5 of 8 had the black corner before).

### How step 5 works: the CPU stops drawing what the GPU draws (2026-12-06)

Until step 4 the CPU drew every primitive as well, so the GPU picture cost extra and
saved nothing. Step 5 lets the software GE **skip** primitives aimed at a displayed
buffer that the GPU draws, and keeps VRAM right only where something reads it.

What reads a displayed buffer's VRAM (from the code, `src/game` and `src/platform`):

1. The GE itself: a texture or CLUT read from it, or a block transfer out of it (the
   OKE Snapshot copies a square out of the draw buffer with `sceGuCopyImage`).
2. `psp_display_snapshot` (the replay movie conversion) and the window's software
   picture.
3. The software GE drawing into it (a primitive the GPU can't draw), which also needs
   the depth buffer.

The plan:

- A displayed GPU target becomes **GPU-only** at a full colour clear when its last frame
  had nothing the GPU couldn't draw. While GPU-only, `ge.c` sends its primitives to the
  GPU and skips the software raster; the target notes that VRAM is **stale**.
- **Copy-back on demand:** before 1 or 2 touches a stale target's bytes, its picture is
  scaled to 1x on the GPU, downloaded, converted to the buffer's format (alpha as the
  stencil bits) and written into VRAM; the mirror takes the same rows. A `--perf`
  counter and the exit log count copy-backs, so a screen that copies every frame shows.
- **A primitive the GPU can't draw** in a GPU-only frame (rare: about 1 in 150 battle
  frames in step 4's run): it is left out of that frame (logged), and the target goes
  back to both renderers until a frame passes with nothing the GPU can't draw. The
  depth buffer isn't copied back (SDL_GPU can't download depth), so software can't
  carry on in the middle of a GPU-only frame. A one-frame gap is the cost.
- Movies (rows the game writes itself) keep working as now: the mirror check finds them
  and uploads them.
- Not in step 5: buffers drawn off screen and used as textures (emblems, card pictures)
  stay software-drawn at 1x; making those GPU targets is a later step.
- Expected gain: the software raster was nearly all of a battle frame (11-15 ms on 4
  cloud threads at 1x); it drops to the vertex work (under 1 ms) plus any copy-backs.

As built:

- "Enough frames" is 30 in a row (`CLEAN_FRAMES`, gpu.c). A frame ends when the game
  displays the buffer (`sceDisplaySetFrameBuf` -> `psp_gpu_ge_frame_end`); the next draw
  into it decides GPU-only or both (`psp_gpu_ge_target`).
- The checks before reading: `do_prim` (the texture's levels, and the buffer the
  software GE is about to draw into), CLOAD (the CLUT), `do_transfer` (the source),
  `psp_display_snapshot` and the `--shot` screenshots (`psp_ge_sync_vram`, which takes the
  GE lock). A block transfer or a movie frame into a GPU-only buffer copies back first
  and then uploads, so the rows the game wrote and the GPU's picture both survive.
- `--gpu-both` keeps the step 4 behaviour (the CPU draws every frame as well).
- Cloud, lavapipe, 2x, the test battle: game-thread time per frame 35-48 ms in
  Software, 22-32 ms with both renderers, 17-20 ms GPU-only (software raster 0 ms; the
  rest is mostly lavapipe drawing on the same CPU, so a real graphics card should do
  far better: **not measured yet**). 1238 of 1298 battle-run frames were GPU-only; the
  OKE card picture retake copied back once and matched Software.
- Test: `gpu_ge_draw` (all scales) draws 32 frames, then checks the CPU skipped the next,
  a block transfer out of the buffer and a display snapshot get the GPU's picture, and a
  logic op in a GPU-only frame puts the CPU back to work from the next frame.

### How step 6 works: the picture settings on the GPU, GPU the default (2026-12-06)

- **Anti-aliasing:** the GPU draws at internal resolution x anti-aliasing (as the
  software GE's draw scale, `settings_draw_scale`), and the target is averaged down by
  `box.frag` (each n x n block, a plain mean) into a second texture at the internal
  resolution each time the display shows it (`psp_gpu_ge_shown`). The copy-back to VRAM
  uses the same shader with n = the whole scale, instead of step 5's bilinear blit
  (which was only an exact average at 2x).
- **Anisotropic filtering:** `ge.frag` runs ge.c's method (up to N samples along the
  long axis of the pixel's footprint, each at the level of the long axis / N). The
  texel steps are now worked out from u/w, v/w and 1/w as ge.c does (their screen steps
  are exact because they are flat over the triangle) instead of `dFdx` of the divided
  u, v (the difference to the next pixel). That made the mipmap test match the software
  picture exactly, with and without anisotropic filtering.
- **The default:** `settings_defaults` sets `gpu = true`. If the GPU can't start, the
  window is made again as without it ("Present with" applies) and the CPU draws.
  `--software` draws with the CPU for one run without touching the setting. A
  settings.ini written before keeps its `backend = software`.
- The owner's screen-by-screen comparison (menus, story, battles) is the PR's Windows
  test, before merging.

### The owner's answers (2026-12-05)

1. Graphics card: GeForce RTX 3060 (NVIDIA ships 32-bit Direct3D 12 and Vulkan drivers).
2. GPU the default, software kept as an option (see the ground rules above).
3. PR 46 (the CPU internal resolution) stays: it is the exact option, and the GPU
   renderer uses the same Internal resolution / Anti-aliasing settings.

## Plan: higher internal resolution and more graphics options (branch `claude/project-thread-pg9mzx`, 2026-12-06)

The owner asked for at least 6x internal resolution and more graphics settings. Ground
rule as before: every new option is off by default, so the default picture stays the
PSP's.

**What was picked, and why:**

1. **Internal resolution up to 8x on the GPU** (6x = 2880 x 1632, 8x = 3840 x 2176), and
   **anti-aliasing up to 4x**, with internal resolution x anti-aliasing at most 16
   (7680 x 4352, under the 16384 x 16384 that desktop GPUs allow; Vulkan only promises
   4096, so a card that can't make the picture is caught: `psp_gpu_failed_scale`, a red
   note in the menu, the CPU's 1x picture meanwhile). Software keeps its old limits
   (4x, and 8x with anti-aliasing) because each step is CPU work. `settings_scale`
   gives both limits in one place. The menu estimates the graphics memory (two shown
   buffers, colour + depth at the drawing size, the averaged copy, the effects' copy)
   and warns above 1 GB. The estimate is a guess, not a measurement.
2. **Picture effects** on their own page (Settings > Picture effects), GPU only: one
   fragment shader (`post.frag`) on the finished picture at the internal resolution,
   before it is scaled to the window: FXAA, sharpening (contrast-adaptive, the idea of
   AMD's CAS), then brightness, contrast, saturation and gamma. The pass is skipped
   entirely when every effect is at its default. For the GPU's own picture it is an
   extra pass into a texture of the shown size (`post_pass`); for the CPU's picture on
   the GPU it replaces the present shader in the same pass.
3. **Scanlines** (both renderers): 272 half-row dark bars drawn by SDL's renderer in the
   480 x 272 logical screen, so they follow the window's scale.
4. **Frame rate counter corner**, and **Reset all graphics settings** (with a Yes/No).

**Left out, and why:**

- **FPS cap / game speed:** the game's clock is PSP frames (battles step once a frame),
  so showing fewer frames changes the game, as noted before.
- **HUD scaling, widescreen:** the game draws its HUD into the same picture, and the
  PSP screen is already 16:9; a wider view would mean changing the game's camera.
- **MSAA:** supersampling already covers it and works with every PSP blend and stencil
  case; MSAA would need multisampled targets plus resolves in the copy-back path.
- **Bloom, texture upscaling (xBRZ and the like), CRT curvature:** larger work that
  changes the game's look a lot; later if the owner wants them.
- **Fog off / draw distance:** fog is how the maps hide their far edge; turning it off
  would show the edge of the world. **Shadow/lighting quality:** the game's lighting is
  the GE's per-vertex lighting; there is nothing higher to raise it to.
- **Adaptive vsync:** SDL 3.4's GPU renderer only offers on and off.

**Tests:** `gpu_present` checks each effect against its formula (grey at saturation 0,
+51 at brightness 20, contrast 150 %, gamma 200 %), FXAA and sharpening leave a flat
picture alone, FXAA blends a stepped edge, sharpening steepens a soft one.
`gpu_ge_draw_6x` and `_8x` compare the GPU with the software GE at that scale;
`gpu_ge_draw_16x` (8x + 2x anti-aliasing) checks the drawn points against VRAM and the
averaging. `settings_file` checks the limits, the new keys and the reset. All in the
cloud on lavapipe (Vulkan on the CPU): **not tested on a real GPU**.

## Plan: big see-through effects at 8x + anti-aliasing (branch `claude/project-thread-1lxx3n`, 2026-12-12)

**What the owner saw:** an OKE pushing into the map barrier crawls and Windows says
"Not Responding", with the GPU renderer at 8x internal resolution + 2x anti-aliasing
(7680 x 4352). At 4x without anti-aliasing it stays at 60 fps (owner's test). The
game is right to draw what it draws: the battle adds the wall effect 0x2e (`ef_wal00`)
every frame the OKE's box reaches the wall (`FUN_08865a2c`, `wall_frame` in battle_sim.c; since 2026-12-19 the wall pushes it back off, as the game does), each
lasts 0.333 s, so about 10 copies are drawn at once close to the camera, each covering
most of the screen. That is about 10 x 33 million see-through pixels a frame: GPU fill
rate, not game logic.

**Why it hangs instead of just running slower:** the game thread paces itself on the
clock (`sceDisplayWaitVblankStartCB`) and never waits for the GPU. When the GPU needs
more than a frame's time, the game keeps queueing frames, the queue grows without end,
and the window thread's present waits behind all of it, longer and longer, until
Windows calls the window not responding.

**Part A: frame pacing (no change to the picture).** At each frame shown, the GPU
renderer puts a fence in the queue and waits for the fence of two frames before
(`GPU_FRAMES_AHEAD`), as emulators do. A GPU that can't keep up now slows the game down
evenly instead of building a queue. `--perf` gets a new "GPU wait" figure on the game
line: the time the game thread waited for the GPU, the measure of how far the GPU is
behind. That is what the owner reports back.

**Part B: see-through 3D effects without the anti-aliasing's extra size.** A run of
see-through primitives in a row on the same buffer (blend add with source alpha / one,
or the usual alpha blend, depth test on, depth writes off, no stencil: effects, smoke,
shots, glow) is drawn into a smaller side picture, then laid over the big one in one
pass:

- The side picture is the drawing size divided by the anti-aliasing (so 3840 x 2176 at
  8x + 2x AA): exactly the internal resolution the owner picked. Only the extra
  supersampling is skipped for those primitives. A setting can divide further (half,
  quarter) for weaker cards, or turn it off.
- Depth: the scene's depth so far is shrunk to the side picture's size first (the
  middle sample of each block, right whichever way the depth test points), so effects
  still hide behind OKEs and the ground.
- The side picture starts black with "transmittance" 1 in its alpha. An additive
  primitive adds its colour; an alpha-blended one does colour = src x a + dst x (1 - a)
  and multiplies the transmittance by (1 - a). Laid over: big = side.rgb + big x
  side.a. For a run of additive draws this is the same sum (each step clamps at 255
  either way); for alpha blends it is the same over-operator, in the same order. Only
  rounding in the last bit can differ.
- Worth it only when the run covers the same pixels many times: the run takes the side
  path only when its triangles' total area is at least twice its bounding box's, and
  the shrink and lay-over passes are cut to that box. A single small spark is drawn as
  before.
- What can look different: the edges of those effects aren't anti-aliased (at 8x they
  are 1/8 of a PSP pixel), and the alpha channel of the big picture (the PSP's stencil
  bits, kept by the GPU in its stencil buffer) isn't written by them. The battle radar,
  the one stencil user in a battle, clears its own window's stencil first. Nothing in a battle reads that alpha (**not verified**
  for every screen; the path is limited to depth-tested 3D, so 2D menus never take it).

**Setting:** Settings > Graphics "See-through effects": Full size (old way), Internal
resolution (default: only does anything with anti-aliasing on), Half, Quarter.
`settings.ini` key `effects_resolution`. Doc: `docs/mod-features/effects-resolution.md`.

**Tests:** `gpu_ge_fx` draws overlapping additive and alpha-blended quads with a depth
occluder through both paths and compares the pictures (allowed: 1-2 levels of rounding
and the occluder's edge pixels; result: identical). The barrier battle itself was not
run in the cloud (that needs the disc staged). **Not tested on a real
GPU**: the owner tests 8x + 2x AA at the barrier on Windows.

## Plan: the chip editor at full size, with the mini-map (done on `chip-grid-fullsize`)

What the game does (from the Ghidra export; details in `docs/screens.md`, "Software Setup"):

- `CPgChipWnd` sits at screen (0, 0) at zoom 1.0. A cell is 0x40 px and cells are 0x50
  apart. In an area, cell `c` starts at `0x50 c + 0x2D` (`FUN_08a20840`, `FUN_08a1f794`).
  The port put cells at half size and at `0x50 c + 0x30`.
- Scrolling (`FUN_08a2e854`): the cursor's 0x40 x 0x40 rectangle must stay inside a box.
  The box runs from x 0x50 to (0x1E0 - 0x50 - max(0x50, 0x1F0 - mini-map x)) wide, and
  from y 0x50, 0x70 high (built in `CPgChipWnd::Create` for `FUN_08a20494`). When the
  cursor leaves it, the whole window moves by the overshoot. There is no clamp at the
  areas' edges.
- The mini-map, `CPgChipWnd::CInfoWnd` (`FUN_08a2d4ec` create, `FUN_08a1fbd4` draw):
  - Layout ("base type", `FUN_08a1ff4c`): a main area 4, 6 or 10 wide with no sub
    areas, or 15 with two 7s, gives layout 0, 1, 2 or 3. Any other layout has no map.
  - Size: offset x 2 + (cell + step) x columns, and the same for rows, with the cell,
    step and offset per layout read from the EBOOT (`0x08c20650`, `0x08c2074c`,
    `0x08c206ce`).
  - Place: x 0x1E0 - width, y 0 (top right).
  - Drawn in this order:
    1. the layout's background, picture type 39 + layout (`sd_minw2`..`5`);
    2. each chip that isn't a Return and has an exit, as a small cell of `sd_minw0`:
       u = layout's start + size x branch-direction index, v = start + size x
       exit-direction index (`0x08c205d0`, `0x08c204a0`); the palette frame comes
       from the chip's kind (`0x08c20514`);
    3. the cursor, as an additive nine-slice of `sd_minw1` (colour FC 7F 6A, 2-px
       border, `FUN_08a2de88`);
    4. the part of the grid on screen, as an additive nine-slice of `sd_minw1`
       (4-px border, `FUN_08a2dab8`).
  - The game's picture types are the port's `soft_pic` index + 4 (`FUN_08a9d03c` reads
    the name table from 0x08c8aac8).

Steps:

1. Layout: scale 1, the view the whole screen, cells at `+0x2D`, the box scroll rule.
   Check: a unit test of the scroll rule, and a screenshot.
2. The mini-map: layout, background, chips, cursor, visible frame. Check: the test
   compares each layout's computed size with its background picture, and renders the
   map for a shipped design.
3. Docs, MODLOG, README.

Not planned: the other modes' mini-map cursors (Select Area etc., `FUN_08a2e41c`,
`FUN_08a2e13c`), the area windows' frames, and the cursor's glide (the port keeps its
smoothing on the view).

## Plan: the attack lunge and the leap (done on `melee-lunge`, steps 1-4)

What the game does (Ghidra export; details in `docs/battle.md`, "The attack lunge"):

- The attack scripts (Agrios, body 31): Low 0x24 and High 0x23 have no push at all;
  they move only by planted feet (0x20F) and poses. Far 0x22 pushes up (0x20E, value
  11, 1 frame) and forward (0x200, value 28, 1 frame) together, then waits while the
  body is airborne (0x208 value 0, `FUN_08849248`: `+0xb6ac` != 0).
- A push is value x 67.5 for frames / 30 s; the up push is channel 4 (`+0xb610`,
  `FUN_08849084`). The physics step (`FUN_0884df08`) adds the up channel into the
  acceleration, adds gravity (`+0xb6b4`) only while airborne (`+0xb6ac` = 1), and brakes
  (12/s) only on the ground with no push active. After moving, the body is grounded
  when the ground is within 0.3 of it; leaving that makes it airborne, touching down
  lands it.
- Gravity is per stage: the map's CHLG file (`land/param/mapNN_a.mpp`) word +8 picks a
  `CStageSetup` row (`0x08c39138`, 16 bytes), whose first word picks 117.6, 19.6 or 294
  (`0x08c392c8`).
- No range scaling: Attack (`FUN_08844a88`) only picks the script; the scripts'
  modifiers are 0 (scaled by the OKE's `+0x10`, 100 from the constructor
  `FUN_08858aa4`, no other writer found) or 4 (unscaled).
- The port braked as soon as the 1-frame push ended, kept the OKE on the ground and
  skipped 0x208, so the Far lunge was about a quarter of the game's.

Steps:

1. `oke_script.c`: a height and vertical speed, the 0x20E channel, gravity, the
   airborne flag and its 0.3 landing test on the battle's flat ground, the brake only
   on the ground, 0x208 value 0. `battle_sim`: gravity from the map; the model drawn
   at its height; the melee segment raised by it.
2. `--debug-actions`: a line per frame while an attack runs (position, height,
   velocities, airborne).
3. `chexa-battle-test --lunge`: per chip (Low, High, Far, Auto near and far) the
   distance, the highest point and the time, against values worked out from the
   game's rules.
4. Docs, MODLOG.

Not planned: flight and hovering bodies (`+0xb68c`, the vertical speed clamps
`+0xb694` / `+0xb698`), slopes and terrain heights in the simulation (the ground stays
flat), 0x208 value 1 (waits for weapons).

## Plan: the counter chips (done on `claude/project-thread-r2vkex`, steps 1-4)

What the game does (Ghidra export, `CBattleOke`; details in `docs/battle.md`, "Counters"):

- **Storage.** Each OKE has 8 counters, 32-bit integers at `+0xaf18`, holding the
  value x 100 (so 1.5 is 150). Every write is clamped to -9,999,999 .. 9,999,999.
- **Team channels.** The OKE manager (`scene + 0xd28e0`) has 8 channels per team at
  `+0x38 + team * 0x20 + channel * 4`. Send Counter (0x07, `FUN_08847cd0`) copies
  counter b2 into channel b3 of the sender's team; Receive Counter (0x08,
  `FUN_08847d48`) copies channel b3 into counter b2. The other team has its own 8.
- **Control Counter** (0x06, `FUN_088555ac`): the operand is the 32-bit value in
  bytes 2-5, or counter b6-high when that is below 8; the result goes to counter
  b6-low. Byte 7 is the operation: 0 set, 1 add, 2 subtract, 3 multiply, 4 divide,
  5 whole part, 6 power, 7 absolute, 8 larger, 9 smaller, 10 square root, 11 sin,
  12 cos, 13 tan, 14 arctan (degrees), 15 NOT, 16 AND, 17 OR, 18 XOR. Divide by 0,
  square root of a negative and tan of 90 degrees refuse (0xE, 0xF, 0x10) and leave
  the counter alone.
- **Assess Counter** (0x1A, `FUN_08847c58` + `FUN_08a184f0`): counter b6-low against
  the value (or counter b6-high); byte 7: 0 "at least", 2 "equal", else "at most".
- **Input Counter** (0x05, `FUN_08854c1c`): 44 sources (b3) written x 100 into counter
  b2: team counts, time, random, own and target position / heading / distance / speed,
  HP, heat, fuel ratios, ammo, buttons, the stick, the sight. Sources about the target
  refuse (0xC) without one; source 8 (target number) writes 0 instead.
- **Counter and Lock-On** (0x31, `FUN_088475a0`): counter b2 / 100 - 1 is an OKE
  number; not itself and passing a range check (`FUN_088604e0`, size `+0x9f8c` = 500),
  it becomes the target. Otherwise 0xD.
- **Counter-Type Reticle** (0x28, `FUN_08847b3c`): Move Reticle with the direction from
  counter b2 (clamped +-180 degrees) and the elevation from counter b3 (+-90); b4 = 1
  makes it relative. Needs a readied weapon (0x11).

Steps:

1. `src/game/pgcounter.c`: the counter maths (clamp, Control Counter's 19
   operations, the comparison, the team channels), no battle state, so it can be
   tested without the disc.
2. `battle_sim.c`: the counters and channels in `Oke` / `Battle`, the 7 chips, and
   every Input Counter source the port has state for.
3. Tests: `chexa-counter-test` (no disc: every operation, the clamps, refusals, the
   chip bytes through the interpreter), and `chexa-battle-test --counters` (disc:
   Send/Receive between team-mates and not to the enemy, Input Counter sources,
   Counter and Lock-On, Counter-Type Reticle).
4. Docs (`battle.md`, `coverage.md`, `program-format.md`), MODLOG.

Stays unknown or partial: Input Counter sources whose state the port lacks (fuel,
options 0x20-0x23, the action code 0x10 / 0x15, the sight's elevation); the zero
direction of the heading sources (7, 0x0E) and the world origin for positions; what
`FUN_088604e0` checks exactly (its body is missing from the export).

## Plan: the remaining no-op chips (branch `claude/project-thread-7e9amh`)

Before this branch 11 chips did nothing in battle (`docs/coverage.md`). What the game
does, read from the Ghidra export (`CBattleOke`'s `CPgChipTarget` slots):

- **Determine Remaining** (0x0A, `FUN_088456e4`): b4 picks what to count: 0 the readied
  weapon's rounds (0 with none readied or its mount broken off), 1-5 that slot's
  rounds (0 if broken off), 6 and up the uses left of option slot b4 - 6 (`+0xa2a0`).
  Compared with the 16-bit b2 by the usual three-way test (b5).
- **Assess Target Movement** (0x15, `FUN_08846c94`): needs a lock (`+0x9f74`). b2 0-8
  asks the target's action category (`FUN_0884cee8`; 2 becomes 0x1c, "turning, or a
  turn queued"); 9 its shield option (option type 9) is running; 10 its heat is over
  the limit; 11 it has locked on to this OKE.
- **Assess Target Code** (0x16, `FUN_08846de8`): the target's body id equals b2; b2 0x25
  and up compares the body's class (body table -4) with b2 - 0x25. With no lock, a
  negative b2 (0x80-0xFF) is "true".
- **Assess Target Lock-On Alert** (0x17, `FUN_08846ed0`): how many live OKEs (either
  team) have this OKE as their lock (`FUN_0881f400`), "at least" b2.
- **Assess Target Weapon** (0x18, `FUN_08846f34`): the type (weapon table +0) of the
  target's weapon slot b2 equals b3; b3 15 means any of types 15-18, b3 16 "that
  slot's mount is broken off". Slots past the body's slot count read 0.
- **Assess Line of Fire** (0x19, `FUN_08847320`): a segment from the readied weapon's
  mount bone (or a default bone) to the aim point on the target. b2 0 the ground
  (terrain triangles), 1 another OKE of a team from table `0x08bd7804`, 2 the
  stage's obstacle models, 3 any of them.
- **Change Sight Location** (0x30, `FUN_088471f0`): needs a lock; stores b2 - 1 at
  `+0x9f80`, which the aim point (`FUN_08841a30` -> `FUN_0881efcc`) uses while no
  Attack target is set. Its meaning was found 2026-12-13: the target's weapon mount to
  aim at (`FUN_0881efcc` -> `FUN_0883e2c4`; see `docs/battle.md`).
- **Activate Option** (0x2D, `FUN_08844f28`): option slot b2. 10 when no uses are left,
  11 while it still runs; otherwise one use is spent and its timer gains the option
  table's frames / 30 s (`0x08bd600c`). Uses start from `0x08bd5fe0` for each of the
  body's option slots (`FUN_089ed7ac`).
- **Alert** (0x34, `FUN_08848474` -> `FUN_08900e1c`): display type b3 and sound type b2
  (5 = off) for b4 seconds, kept in the OKE's alert object (`+0xb56c`).
- **Change Camera View** (0x33, `FUN_08847dbc`): the battle camera's mode b2 (0-6, 7 =
  the next one) and b3, only for the OKE the camera follows.
- **Set Flying Altitude** (0x2C, slot +0x98): its function is not in the export.

Steps:
1. Judges with full game logic: Determine Remaining, Target Movement, Target Code,
   Lock-On Alert, Target Weapon (one helper for `FUN_0884cee8`'s categories).
2. Activate Option's bookkeeping (uses, timers) so Determine Remaining and Target
   Movement 9 read real numbers. The options' effects stay not done.
3. Line of Fire with what the battle simulation has: OKE hit boxes (flat ground and
   no obstacles, so 0 and 2 never block). Change Sight Location stores its value.
4. Alert and Camera View keep their state for battle.c; nothing is drawn or played
   yet. Set Flying Altitude stays a no-op until flying bodies exist.
5. Tests in a new `chexa-chip-judge-test` (no disc), then docs and MODLOG.

## Plan: the parts list screen in the game's layout (branch `claude/project-thread-oif4f0`)

**Problem.** In the lessons, Chi-Ling's orange box (script op 0x29) points at empty
space on OKE Configuration's parts lists (Hardware → Armor Thickness, CPU, Weapon...).
The box code is right: `scene.c` reads op 0x29's x, y, w, h exactly as the game does
(`CEventScriptWnd` `FUN_088e6e30`), and the numbers come from the disc's lesson scripts.
The screen under it is wrong: `draw_parts` in `oke_menu.c` was a stand-in layout (a
178-wide list with a title and a big info panel on the right).

**What the game does** (`CHardDesignMngr` Initialize, the code at `FUN_088f6748`'s caller;
the windows' own code beside each):

| Window | Class / code | Place on the 480x272 screen |
|---|---|---|
| The list | `CEquipmentSelectWnd` (+0x864), create `FUN_088d91a0`, draw `FUN_088dc490` / `FUN_088db7a4` | (2, 0x18) 0xA4 x 0x8D, frame `bf_swnd2` (part 0x99, border 8); rows 16 px, name at (+0xB, +8 + 16 r), the current part's mark and the cursor 0x98 x 0xC at (+8, +8 + 16 r), 8 rows shown (PPSSPP; a 9th doesn't fit the 0x8D), a scroll bar at x +0xA4 when 9 or more |
| The weight | +0xD0, create `FUN_089f6500` / `FUN_089f664c`, draw `FUN_089f68a8` | (0x1E0 - 0xBC, 2) 0xBC x 0x1E, parts 0xCA-0xCE; message 0x27 at (+6, +9), the weight at (+0x2E, +8) coloured by its state, "/" at (+0x64, +9), the payload at (+0x6C, +8): the card as it would be with the part under the cursor (`FUN_088dad64`) |
| The specs | +0x114C, create `FUN_088dcb90` / `FUN_088dcd0c`, draw `FUN_088dce10` | (-10, 0x18 + 0x8D) 500 x 0x3E, parts 0xCF-0xD3; the part's name at (+0x24, +5); cell (row, column): label at (+0x12 + 0x60 c, +4 + 0x1A r), number at (+0x12 + 0x60 c, +0x12 + 0x1A r); a text cell's value at (+0x1E + 0x60 c, +0x12 + 0x1A r) in colour 0xA08160 |
| The viewer | `CEquipmentViewerWnd` (+0x1350), `FUN_088de520` | (0x1E0 - 0x80, 0x23) 0x80 x 0x80: the part's picture or the OKE |

The cells per kind: body `FUN_088dceec`, CPU `FUN_088dd15c`, armour `FUN_088dd2c8`,
additional armour `FUN_088dd440`, weapon `FUN_088dd7fc`, option `FUN_088dd534`.

**Steps.**
1. `oke_parts.c`: the numbers the cells need that the port doesn't have yet (body type,
   CPU speed and memory, the armour, additional armour and option tables, a weapon's
   power, launch heat and impact heat), read from the EBOOT as the rest.
2. `oke_menu.c`: `draw_parts` rebuilt as the three windows above; the windows' places
   in one exported layout (`oke_parts_layout`) so a test can read them.
3. `scene.c`: `scene_highlights` runs a script headless and returns its op 0x29 boxes.
4. Test (`oke_parts`, needs the disc): every box of the Armor Thickness, CPU and Weapon
   lessons lands on a window of the layout (edges within 4 px) or on a cell's label and
   number. The old layout fails it.

**Left out / guesses** (listed again in `docs/screens.md`): the viewer window (since
ported, see "the spinning part window" below), the equipment icon before the name, the
ammo window (mode +0x294), the game's number pictures (since ported), the scroll bar's
look. The box (312, 22, 68, 38) of the Armor Thickness lesson ("the weight turns
yellow") isn't on the parts screen: the script shows a slide then ("Armor Overview",
seen on the owner's Windows run), and the box sits on the slide's weight number.

## Plan: the spinning part window on the parts lists (branch `claude/project-thread-klb1pg`)

**Problem.** On OKE Configuration's parts lists PPSSPP shows a small window at the top
right where the part under the cursor turns slowly (the owner's screenshot: a CPU).
The port left it out (see "Left out" above).

**What the game does.** The window is `CEquipmentViewerWnd` (CHardDesignMngr `+0x1350`):

| What | Game code | Value |
|---|---|---|
| Window | create `FUN_088de520`, frame `FUN_088de444` | (0x1E0 - 0x80, 0x23), 0x80 x 0x80 (`FUN_088de5ec`); frame of five pictures, parts 0xD4-0xD8 |
| Which model | SetMode `FUN_088de8e0(kind, id, kind2, id2)`, index `FUN_088dea48` | kind 1 body, 2 CPU, 3 armour, 4 additional armour, 5 weapon, 6 option (callers `FUN_088f3af4`, `FUN_088f3c48`, `FUN_088f3de0`, `FUN_088f45c4`, `FUN_088f4a28`). Index into the 0x60 model names at `0x08c7d3c0` (`parts/hard/gmo/...`): armour id, CPU id + 0xC, additional armour id + 0x13, option id + 0x1A, weapon id + 0x24; id 0 of the last three shows nothing |
| Second model | the same | additional armour (kind 4) also draws the card's armour thickness model (hardware `+0x280`, `FUN_089ed414`) |
| The 3D view | `FUN_088fa2c4` / `FUN_088fa634` (the viewer at `+0xD0`) | viewport at the window + 4, 0x78 x 0x78; CCamera's default 30-degree field; camera 24 back (`-0x3e400000` = -24.0 in the camera matrix) |
| The spin | `FUN_088fa634` | the model matrix: turned 0.47 rad round x (`0x3ef0a3d7`), then that matrix turned by the angle round y (`FUN_08b532dc`, then `FUN_08b53338` on its result), so the part leans and the lean swings round as it spins (in gum calls: rotate y, then rotate x; the port had them the other way until 2026-12-04, which kept the part upright on screen); each draw the angle loses the frame's time (`FUN_088deac8` passes it on), wrapping at +-pi. So about 1 rad a second, one turn in 6.3 s |
| Bodies | `FUN_088de5fc`: a design viewer (as `DAT_08c7a860`) in mode 4 | the body under the cursor; pitch -0.4 (`0xbecccccd`), yaw +0.018 each update (`FUN_088fd20c` mode 4), starting from the default framing's (`FUN_088fde78` mode 2); distance = the body's 0x08c7ebb0 word / the third float of `0x08c7e9f0` (3 a body), the look-at height + its second float (`FUN_088fd7f0`); the view at (0x165, 0x28) 0x73 x 0x76 (`FUN_088fb530` modes 4 / 5, x plus the window's slide `+0x1ab64`) |

**Found on the way.** A GMO bone can draw several parts (one 0x804E record each).
`gmo.c` kept only the last, so the part models drew half (hcpu04: only the green ring).

**Steps.**
1. `gmo.c`: a bone draws every part it lists.
2. New `src/game/part_view.c`: the model index, loading (kept while the index stays),
   the spin, drawing in the window's viewport; bodies through `okemodel`.
3. `oke_menu.c`: set the model when the cursor moves, update the spin, draw the frame
   (parts 0xD4-0xD8) and the model on the parts lists.
4. Test `part_view` (needs the disc): the index table against the game's mapping, every
   index loads a model with parts, the spin after a second. Screenshots in the cloud.

**Guesses** (to check against PPSSPP): which way the angle turns the model (the VFPU
rotation sign, as for the OKE view); the order of the two turns; the body's eye (the
export loses the VFPU turn of the offset (0, second float, distance), the port turns it
as `oke_view.c` does) and so how close the body looks (with these numbers it is a
close-up that overflows the window, clipped to it); the body's colours (the card's);
the yaw restarting at 0.45 on each body; no lighting (the game sets a light,
`FUN_08b0f17c`, not ported); which picture of the five fills the window's inside (see below). Wrapping below -pi is as decompiled (`pi - (a + pi)`,
which flips the sign; the turn jumps by under 0.05 rad), probably a decompiler slip.

**Checked against the owner's PPSSPP and Windows screenshots (2026-11-29).**
- Spin: parts and bodies turn clockwise seen from above, in the port as in the game
  (the owner's check). No change.
- Body close-up: the port's sat lower in the window than PPSSPP's. Fixed later, see
  "the parts screen's number pictures and the body close-up" below: the cause was the
  eye's turn, not the look-at height.
- The five-piece windows (weight, specs, the part window): all three sets hold the top
  edge in their first picture's first 9 rows, a light and a dark 2-row stripe in the
  second and third, the pair (4 rows) in the fourth, the bottom edge in the fifth's
  first 11 rows; the rest is see-through. The port drew each picture whole and
  stretched, so the insides were see-through. It now draws the top, repeats the fourth
  picture's stripe pair, then the bottom: striped like PPSSPP. Which picture the game
  repeats is a guess.
- The list shows 8 rows (PPSSPP); the port's 9th row sat under the specs window.
- Heat Resist on the Body list is the body's heat value (+0x10) x (200 - on-board %) /
  100: 1700 for Moonlight at 100 %, as PPSSPP. Away from 100 % the scaling is a guess.
- The units after the numbers (kg, P, GJ) and the number digits: done later, see the
  next section.

## The parts screen's number pictures and the body close-up (branch `claude/project-thread-c2m92k`)

**Problem.** Two gaps left on OKE Configuration's parts lists after PR #8 (the owner's
PPSSPP screenshot of the Body list): the numbers were plain text with no units, and the
Body list's close-up sat lower in the part window than PPSSPP's.

**What the game does: numbers.** The windows draw numbers with `CDrawNumeric`:

| What | Game code | Value |
|---|---|---|
| Pictures | Initialize `FUN_088c3fa4` | digits: interface parts 0xDE (dark) and 0xDF (white, for tinting); units: `parts/bf/sd_tani0.gim`, read twice, the second copy's first 15 palette entries made white |
| Defaults | `FUN_088c3f5c` | 5 digit cells, no decimals, no leading zeros, colour 0xFFFFFFFF; setters `FUN_088c3e4c` (+0x3C picture), `FUN_088c3e54` (+0x44 unit), `FUN_088c3e5c` (+0x58 value), `FUN_088c3e64` (+0x60 colour), `FUN_088c3e6c` (+0x64 cells), `FUN_088c3e74` (+0x68 decimals) |
| Draw | `FUN_088c4814` | cells of 10 x 12 at u = digit x 10; the number right-aligned in the cells; then a point (u 100) and the decimals; a second number (the weapon's shot count) after a mark (u 0x82) in the last cells; then the unit |
| Units | DrawUnit `FUN_088c4610` | unit n's rectangle {u, v, w, h} at `0x08c7af50` + 16 n (2 P, 3 kg, 4 GJ, 6 / 8 the CPU's, 10 rounds, 0xB / 0xC the option's); white x the window's alpha |
| Specs cells | `FUN_088ddd18` | the number 14 px under its label with numeric +0xBC (5 cells), or +0x12C (3 cells, 1 decimal) for unit 0xC; units per cell in `FUN_088dceec` (body), `FUN_088dd15c` (CPU), `FUN_088dd2c8` (armour), `FUN_088dd440` (additional armour), `FUN_088dd7fc` (weapon), `FUN_088dd534` (option) |
| Weight window | `FUN_089f664c` / `FUN_089f67a8` / `FUN_089f68a8` | the weight at (0x2E, 8), the payload at (0x6C, 8), 5 cells each; kg alone at (0xA0, 9); the weight in the white digits tinted 0xFF539C56 / 0xFF0F84DF / 0xFF1717D4 by the weight state, the dark ones in state 1 |

**What the game does: the close-up camera.** `FUN_088fd7f0` mode 4 (the export loses
part of it; read from the machine code at `0x088fd7f0`): the eye starts at (x, the hit
boxes' middle + the body's second float at `0x08c7e9f0`, the distance at `0x08c7ebb0` /
the third float) and the look-at at (x, the middle + the second float, z). The eye's
three floats are the translation row of a 4 x 4 matrix on the stack (sp + 0x80); the
calls that build the pitch (-0.4) and yaw turns (`FUN_08b53394`, `FUN_08b53338`)
multiply that matrix, so the eye swings round the origin. The look-at is not turned.
The port had turned the eye's offset round the look-at, which puts the eye about 1.4
further away for Moonlight (11.7 instead of 10.4 in front of the origin).

**Steps.**
1. New `src/game/numeric.c`: `CDrawNumeric` (Draw and DrawUnit), the unit table read
   from the EBOOT at run time.
2. `oke_menu.c`: the specs cells and the weight window use it, with each cell's unit.
3. `part_view.c`: `part_view_body_camera`, the game's eye; `oke_script.c`:
   `oke_body_box_range` (the hit boxes' lowest and highest corner, as `FUN_0883f7e0`).
4. Test `part_view`: the units' rectangles, the unit's place, the digit pictures load,
   Moonlight's eye and look-at, the eye staying as far from the origin as it starts.

**Checked.** Cloud screenshots of the Body list next to the owner's PPSSPP shot
(Moonlight): the digits, units and colours match; the close-up seen from the front
matches within about 2 px (the port's had the body smaller). **Not tested** on
Windows.

**Guesses / left out.** The weapon's shot count after its power (`FUN_088561ac`): done
later (`weapon_shots`, read from the machine code; the export drops the calls' tables). The main OKE view (`oke_view.c`, mode 1) uses the same
function and so should also turn its eye round the origin; it isn't changed here (with
pitch -0.25 the difference is small: about 4 % closer). The other screens that draw
numbers as text (Shop prices, the card number) aren't changed.

## Plan: zoom levels for the chip grid (done on `claude/project-thread-isv1as`, steps 1-6)

**The ask.** The owner wants to see a whole program while editing it. The game shows
the grid at full size (0x40 cells, about four cells across a 480 x 272 screen) and
scrolls it with the cursor, so a 15 x 15 program with two 7 x 7 sub-programs can
only be seen through the small mini-map.

**What the game does (checked in the Ghidra export).** `CPgChipWnd::Create`
(`FUN_08a25f84`) builds the window at scale 1.0 (the `0x3f800000` passed to the
window base `FUN_08ae27a8` and to each area). Nothing in Software Setup changes it
afterwards: the only "scale level" in the program code is `PGCHIP::CRange`'s
(`FUN_089fc14c` and its two neighbours, 5 levels), which is the range chips' radar
scale, not the view. Edit Chips (`FUN_08a7d644`) reads cross, circle, triangle,
square, L and R; no Software Setup mode reads SELECT or START (searched every pad
query in `CSoftDesignMngr`'s code). So **the game has no zoom**; this is a PC port
addition. It stays off by default: the grid opens at the game's 100 %.

**Design.**
1. A zoom level in `oke_soft.c`: 100 % (the game's), 75 %, 50 %, 33 % and **Fit**
   (the whole grid, all three areas, on screen). Fixed levels at or below the Fit
   scale are skipped (a 4 x 4 program fits at about 50 %, so it only offers 100 %, 75 %
   and Fit). The level is kept while the game runs, not saved.
2. **SELECT** cycles the levels (keyboard: Right Shift; controller: Back / View),
   in the grid modes: Edit Chips, chips picked one by one, Select Area, placing a
   moved / copied block, Move Start Location. SELECT is free there in the game.
3. Drawing already goes through `sx` / `sy` / `sl` (area pixels to screen); the fixed
   `SCALE 1.0f` becomes the current zoom. The cursor-follow scroll works in screen
   pixels (`soft_scroll_box` on the scaled positions). Under Fit the view is fixed:
   the grid is centred in the space left of x 304 and the mini-map (where the port's
   old status box began), between the title band and the help line.
4. The mini-map's "visible part" frame is scaled by the zoom too.
5. The current level is shown at the right end of the button-guide strip
   ("SELECT Zoom 50%"; it was in the port's status box, now removed).
6. The scale and the Fit rectangle are pure functions (`soft_zoom_scale`,
   `soft_zoom_fit`) so a test can check them without the disc.

**Known limits.** The port draws into the PSP's 480 x 272 frame, so at Fit a 15 x 15
program's cells are about 10 pixels (20 on the default 2x window): the layout and the
chip colours read, the faces and arrows are blurred. A sharper Fit would need the grid
drawn at the window's resolution, which is a bigger change.
## Plan: the battle menu (SELECT), pause (START) and battle speed (branch `claude/project-thread-qmst2f`)

**Problem.** In a battle, START and SELECT did nothing. In the game, START pauses and
SELECT opens the battle menu. That menu sets the display options and the battle speed
(Fast / Normal / Slow / Frame), which the owner needs to see where a program gets stuck.

**What the game does.**
- `CBattleDisplayMngr` (`FUN_0882d364`) runs a stack of modes (`FUN_0882c448` opens,
  `FUN_0882c53c` updates): 0 the HUD, 1 the menu, 2 "Restart battle?", 3 "End battle?" /
  "Quit battle?", 4 "Cancel battle?", 5 OKE notes, 6 replay camera.
- SELECT (`FUN_088620b8`) opens mode 1 (`FUN_0882dd18`). SELECT or cross closes it. While
  it is open, pause flag 1 (`CBattleScene +0xd4bc4`, `FUN_0885f9e8`) is set.
- START (`FUN_08863fc4`) flips pause flag 0 (+0xd4bc0). `CBattlePauseWnd` (`FUN_0885d954`,
  draw `FUN_0885de20`) shows `bd_pause` at (0xA5, 0x54) while the flag is set. It fades
  in over 0.1 s (`0x08bd72e0`) and goes at once.
- The menu (`CBattleMenuWnd`, tree `FUN_08835708`, draw `FUN_08835b40`):
  - Rows are 14 px apart from (4, 4). Each row has a 160 x 15 title (`bs_menb0`) and its
    options in 320 / n wide cells (`bs_menb1`) from x 160.
  - The cursor's row is drawn with `bs_menl0`, and the chosen option with `bs_menl1`. Both
    fade in over 1/6 s. The text is 0xFF8C8C8C, or white on a highlight.
  - Disabled rows get a 50% black cover, and items marked new get `bf_new00` at +0x90.
- **The rows:** 18 menu types. Type t is shown when bit t is set in both:
  - the mode mask at `0x08bce418` (by the battle's kind, `FUN_0887e440`: Test Program 1,
    Arena 2, Mission 6 or 7);
  - the save's battle menu limits (`CMenuLimitDataBase +0x1c0`, word 0x70 + t).

  State 2 means new, and changing an option clears it (`FUN_0893c0b4`). The text comes
  from `CBattleDisplayString` (0x5F pointers at `0x08c6aeb8`): the title is t + 2, the
  options start at the base in `0x08bcff7c`, the counts are in `0x08bcff30`, and the help
  is 0x3A + t.
- **Settings:** the 12 words at save +0x40C08 (`FUN_0889ce6c`), where word t belongs to
  menu type t. Word 11 is the battle speed, which defaults to 1 (Normal). The radar
  level has its own rules (`FUN_0882d010` / `FUN_0882edcc` / `FUN_0882cf78`):
  - with the Map radar, only Auto and Lv4 can be chosen;
  - with the radar hidden, the row is disabled.
- **Battle speed** (`CBattleScene` update, `0x08865100`):
  - Normal steps the battle once per update.
  - Slow steps when the accumulator (+0xd4bc8) is past 0.1 s.
  - Frame steps when the accumulator is past 0.5 s.
  - Fast steps 1/30 s per update and sets the frame manager's no-draw flag
    (`FUN_08b205a4`, which skips the vsync wait in `FUN_08b200ec`) for 29 updates out of
    30. So Fast runs as fast as the machine can, and shows one frame in 30.
  - The camera isn't slowed (help string 0x45).

**Steps.**
1. `savedata`: a setter for the display words.
2. `battle_pause.c` (new): the menu, the pause window and the speed rule. The speed rule
   is `battle_speed_steps` (how many steps this update, and how long each is), a pure
   function a test can call.
3. `battle.c`: START / SELECT, no steps while paused, the steps from the speed rule, the
   menu and the pause drawn over the HUD, Restart and End Battle / Quit.
4. Test `battle_speed` (no disc needed): the step counts for each speed, and the menu's
   rows for each battle kind and limit set.

**Left out / guesses** (also in `docs/battle.md`):
- The camera modes and the replay camera aren't ported. The choice is stored, but the
  camera stays as it was.
- The OKE notes window (type 12) isn't ported.
- Fast on the PC runs 30 steps per drawn frame, capped by a time budget so the window
  keeps responding. The PSP's real rate depended on its CPU, so Fast will be faster here
  than on a PSP or PPSSPP.
- The menu's font size is matched by eye to a PPSSPP screenshot.
- End Battle / Quit leave the battle without a result. What the game does after
  `+0xd4b58` hasn't been traced.

## Plan: the battle camera modes (branch `claude/project-thread-qmst2f`)

**Problem.** The battle menu's Camera Mode row (Active / Tracking / Manual) was saved but
did nothing: the port always showed one chase view behind the watched OKE.

**What the game does.** `CBattleSceneCamera` lives at `CBattleScene +0xd4800`. Its
update (`FUN_0886d5f4`) reads display word 0 each update and runs one of three views:

- **Active (0, `FUN_0886db78`)**: TV-style cuts. A cut lasts 3 s (+0 to 2 s more when the
  OKE in it is firing or being hit). A new cut (`FUN_0886b5c8`) picks an OKE (one of the
  other team that is in action, else the next one alive) and a shot type at random,
  never the same type twice in a row:
  - 0 `SetActiveType01` (`FUN_08871044`): orbit the OKE at a random height, angle,
    distance and turning speed; with an enemy within 100, from behind the enemy.
  - 1 `SetActiveType02` (`FUN_08871880`): from behind the OKE, looking at its target.
  - 2 `SetActiveType03` (`FUN_08872840`): a fly-by. The eye starts 60 away, drifts at 16/s
    and turns to follow the OKE.
  - 3 `SetActiveType04` (`FUN_08872f50`): a side view of the OKE and its target that keeps
    both on screen (only when they are within 120).
  - 4 `SetActiveType05` (`FUN_088739f0`): from beyond the OKE, looking at its target.
  - 5 (`FUN_08874228`): while the start countdown runs, a slow orbit over the middle of
    all the OKEs.
  - The d-pad turns the view up to 60 degrees off the shot, and circle cuts at once.
- **Tracking (1, `FUN_0886e088` / `FUN_0886eeec`)**: behind the watched OKE at its
  table distance (`0x08c79118` +8), looking at +0 over bone 0. The d-pad orbits,
  triangle / circle zoom (10 to 150), square / cross raise and lower the look point (-100
  to 100). The settings carry over to the next OKE and the next battle.
- **Manual (2, `FUN_0886f628` / `FUN_0886ad98`)**: a free camera. The d-pad turns it,
  triangle / circle fly forward / back, L / R slide sideways, square / cross go up / down.
  It stays inside +-270 across and 0 to 200 high. The left stick (not L / R) picks the
  watched OKE in this mode (`0x08865290`).
- Every view is a position plus three angles (`Rz * Ry * Rx`, the view looks down -z),
  eased at 12 per second, and is pushed up out of the ground (`FUN_0886a7c8` /
  `FUN_0886a9d8`: the four corners of the near plane).
- Button steps speed up while held (to 3.6 / update and 3.2 degrees / update, easing 4%
  a frame). The pad is off while an OKE is driven by the player (the RC view, `+0x68`,
  then runs), and the camera doesn't move while the battle menu is open. START's pause
  stops Active's cuts, but Tracking and Manual can still be moved.

**Steps.**
1. `battle_camera.c` (new): the three views as pure code. It gets the OKEs' positions,
   facings, teams, targets and table rows, a ground function and the pad, and gives an
   eye and three angles. No game data inside.
2. `battle.c`: fill that in from the battle, update the camera in the battle update (not
   in drawing), use its eye and angles for the 3D view and the sound listener, the left
   stick picks the OKE in Manual mode. A battle with a manual OKE keeps the old chase
   view (the RC view isn't ported).
3. Test `battle_camera` (no disc needed): each mode on a made-up field: Tracking sits
   behind at the table distance and zooms within its limits, Manual stays in its box,
   Active cuts every 3 s without repeating a shot type, nothing goes under the ground.
4. Cloud screenshots of each mode, docs, README, MODLOG.

**Left out / guesses:**
- The RC view (`FUN_0886fbf4` / `FUN_0886ffe8`, used when you drive an OKE) and the
  Change Camera View chip's views stay as the old chase view.
- The replay camera (the Replay Camera editor isn't ported).
- "In action" (`FUN_0883ef60` / `FUN_0883efac`: motion scripts 0x22-0x24, upper body
  0x2a-0x2e, reactions 0x57-0x60) is read from the port's state: firing, attacking or
  flinching.
- The fly-by's line-of-sight lift (`FUN_08860f50` / `FUN_0886d118`) samples the ground
  along the line instead of the game's routine.
- The field of view and near plane are the port's (55 degrees, 1).
- The game scales its button steps by dt x 30 in place every update, which only works at
  its fixed 30 updates a second. The port keeps the unscaled step and scales a copy.

## Plan: the built maps' floor and pieces (branch `claude/project-thread-ny9ctp`)

Thirteen maps (02, 04, 05, 08-15, 21, 24: Mass Driver, Waste Disposal Site, the Special
Research Area and others) have mpp block 0 byte 0x1F set to 1. `CStageGenerator`
(`FUN_08aa49b4`) takes another road for them after the height map (`FUN_08aa610c`,
already ported):

1. **Clusters** (`FUN_08aa5240` -> `FUN_08921cd0` / `FUN_08921f8c`): label the
   height map's flat areas (cells of one height joined across their four sides,
   `FUN_0892422c` spiralling out from the middle, `FUN_0892189c` merging touching
   labels and dropping cells whose 2 x 2 block isn't one label), sort the labels by
   size with the game's qsort (`FUN_08b41288`, comparator `0x08921a80`), and keep up to
   256: each gets its centre cell (`FUN_08921ab4`), its size and its height, and the
   cluster map (+0x54) gets the label per cell. No random numbers.
2. **Floor painter** (`FUN_08aa6ee0`): each cell's corner code from its four corner
   heights (`FUN_08922284`, 55 codes), roads from the centres of the three biggest
   clusters out in four directions while the ground is flat (`FUN_0891f8e0`,
   `FUN_089226fc`, a 4-bit mask per cell), the field's edge rows and columns fixed
   up, then the tile per cell: a road's tile from the table at `0x08ca4b9f` (16), a
   slope's from `0x08ca4b68` (55), a flat cell `b` (cluster label odd) or `c`, variant
   `rnd() % 3`. A tile byte is set << 4 | variant over the files `mapNN_{a,b,c,d}NN.gim`
   (a and d 12 each, b and c 5). The game fills both tables once with calls that take
   immediate values (`FUN_08925538(set, variant)`); the port reads the tables from the
   EBOOT's code at run time rather than copying them (done: the `jal` / `ori` immediates).
3. **The land mesh** for these maps: the non-blended build (`FUN_08926f54`), one tile
   per cell.
4. **Pieces** (`FUN_08aa77f8` and its helpers `FUN_08aa7d00`, `5ea4`, `8304`, `5b88`,
   `5a78`, `5974`, `5858`, `FUN_0891f9b8`): buildings, towers, tanks and crates on the
   clusters, with random numbers; then their placement (`FUN_08aadaec`): the map's
   `buildNN.gmo` models, turned, with radar boxes from `buildNN_n.bbx`.
5. **Check** in the cloud on Mass Driver (05), Waste Disposal (04) and Beginning
   Training (02) against the owner's PPSSPP shots, and add a test per step
   (`chexa-scene-files-test` style: cluster counts, tile histogram, piece count).

Steps 1-3 give the painted floor (**done**, see docs/battle.md "Built maps' floor";
test `built_tiles`); step 4 the pillars, tanks and crates (**done**, "Built maps'
pieces", test `built_pieces`). Each step is
committed on its own once the owner says so.

## Plan: OKE Configuration's Snapshot (branch `claude/project-thread-chftjz`)

**What the game's Snapshot is** (read from the export, not yet compared with PPSSPP):
it is not a photo saved to a file. It is how the player frames the OKE card's own
picture, the 48 x 48 icon its card window shows (help string 0x28: "Create an icon of
your OKE. Select how you want your OKE to appear in the icon."). It is CDesignMngr
mode 8: enter `FUN_088be640`, each frame `FUN_088bf2f8`, draw `FUN_088bcdac`.

- On entry the top menu and the card window are hidden, the title band gets
  "Snapshot", the key guide (1, 0xCE) shows CDesignString 0x8A ("Rotate / Move / Zoom
  In / Zoom Out / Change Background / Reset") and the viewer switches to the snapshot
  camera (`FUN_088fde78` mode 3: a body bone plus an offset, half the table's distance).
  The camera starts from the card's own settings, COkeDataBase +0x1EA0: turn up/down,
  turn round, zoom, move x, y, z (floats) and the background grey (0-7, default 1).
- Each frame: the stick turns the view at half the menu's speed (0.0003 rad a frame);
  the d-pad (held) moves the camera 0.1 a frame along the view's right / up axes
  (`FUN_088bd2a4`); L / R (held) zoom 0.2 a frame in / out; zoom stays in -5 .. 50 and
  each move axis in -5 .. 5. Triangle steps the background grey (0-7, wraps); Square
  resets everything (background back to 1). Both play sound 0x11.
- The screen draws the background grey as a 0x60 square at (0xC0, 0x58), the part of
  the screen that becomes the icon, and the OKE over the whole screen.
- Circle (sound 8) writes the settings into the card and goes to mode 0xC, which takes
  the card picture again (the port's `oke_snapshot_queue`). Cross (sound 0xB) leaves
  without saving. Either way the menu's own view comes back as it was.
- Battle Mode only shows the item once the Shop's "Snapshot" (menu limit 0x10005) is
  bought; that part is already ported.

**Steps**
1. `oke_view`: the snapshot camera with the card's zoom and move applied, used both for
   the picture (fixes cards whose zoom / move aren't 0) and for a live full-screen view.
2. `oke_menu`: mode `MODE_SNAPSHOT` with the controls above, the grey square, the key
   guide and the title band; save on Circle and retake the picture.
3. A test for the camera maths (move along the view's axes, clamps, reset), docs
   (`docs/screens.md`), MODLOG, README.

**Checked against PPSSPP (2026-12-05):** d-pad right moves the OKE left, the help line
keeps the item's help, and the screen has the Snapshot window (`FUN_08a77008`: the rest
of the screen darkened, an outline and a cross on the square). Still open: the top
menu's own "Rotate Camera" key guide (+0x58 is shown there by the code, the port draws none).

## Plan: saved replays (branch `claude/project-thread-bmklc9`, Replay step 2)

Status: steps 1-5 done in the cloud (not tested on Windows); see "Saved replays" in
battle.md. Left for later: the folder window (Select Folder), the Replay Camera editor
(step 3 of the Replay work), the movie conversion (step 4).

Step 1 (PR 45) records every battle and replays the last one. Step 2 saves replays and
plays them from the System Menu, as the game does (see "Replays" in battle.md):

1. The Replay Menu at the top left under its title (owner's PPSSPP shot), not centred.
2. A replay file: the game keeps replays as `REPL<n>.CHE` in save folders
   `ULJM05698REPLAY<n>` (kind 3, 0x46690 bytes; folder name `REPLAY%d`, file `REPL%d`).
   The port uses the same folders and names, but its own contents (the step-1 record:
   setup, OKE records, seed, steps), because its battle isn't the game's. `savedata.c`
   gets the replay kind with a variable size.
3. `replay_files.c`: `CReplayFileWnd`'s screen for Save Replay Data and Load Replay
   Data: the list (rows 0x33 apart, `[REPL1.CHE]` and the date, New Data), both teams
   on the right (formation grid and names), the key guide (square Delete, triangle
   Select Folder), and the messages (create the folder?, overwrite?, saved).
4. The Replay Menu's Save Replay Data opens it; the System Menu's Replay item opens the
   popup Play Replay / Convert to Low / S. / H. Res. (the converts log "isn't ported"),
   and Play Replay loads a file and plays it, then returns to the System Menu.
5. Tests (a file written and read back plays the same), cloud screenshots, docs.

## Plan: Customize Music (done on `claude/project-thread-u8n47s`, steps 1-4)

The System Menu's Customize Music (item 3, mode 6, `CBgmCustomWnd`, ctor `FUN_08887bf4`,
Create `FUN_08887e2c`, input `FUN_08888af8`, draws `FUN_0888a328` / `FUN_0888ad48` /
`FUN_0888b6f8`, key guide `FUN_0888c358`). Battle Mode only (help string 0xCA); the Shop
sells it (menu limit 0x6A).

What the game does:
- Two panes. The left (a copy of Sound Levels' frame, part 0x9D, 0x109 x 0x3D at
  (0x90, 0x53)) lists the three play lists: Battle Mode (the menus), OKE Configuration
  (the software designer) and battles (labels parts 0x4B-0x50), each with "No Music",
  the one track's title, or "Repeat / Shuffle / Random Play (%d Songs)" (design strings
  0x101-0x104). The right (part 0x9D, 0xBB x 0xCC at (0x10D, 0x18)) lists the BGM
  table's tracks (rows 1-0x36 that have a file), 12 at a time, with the ticked ones
  marked and a scroll bar.
- Left pane: up / down, circle opens the list's tracks (a working copy of its ticks),
  triangle changes the play format (only with 2 or more tracks: Repeat -> Shuffle ->
  Random), cross closes.
- Right pane: up / down (scrolling), triangle ticks / unticks, square plays the track,
  circle keeps the ticks (with 0 or 1 ticked, only the cursor's track is kept and the
  format goes back to Repeat), cross throws the changes away. Leaving the pane plays the
  menu list again.
- The ticks are the save's BGM Player settings, already read by `music.c`; the lists are
  rebuilt at once, and changing the menu list fades the music out over 0.2 s and starts it.

Steps:
1. `savedata`: setters for the ticks and the play format. `music.c`: the track list
   (`FUN_08b351c0` / `FUN_08b35234`), rebuilding one list, its count and rows, the play
   format change, and the OKE Configuration list (`FUN_0888d9d4`).
2. `bgm_custom.c`: the window (input, both panes, key guide, help line), opened from
   the System Menu.
3. Software Setup plays the OKE Configuration list (CSoftDesignFlow `FUN_08a789fc`),
   and the menu list again when it closes.
4. A test (`bgm_custom` logic without the disc), docs/screens.md, MODLOG, README.

## Plan: full keyboard and mouse (branch `claude/project-thread-jblqoc`, 2026-12-06)

The owner asked for typing on the PC keyboard wherever the game asks for text, and the
mouse for menu navigation, emblem making and above all the chip grid. All of it is the
port's own (the PSP has neither), so each part gets a page in `docs/mod-features/`, and
the pad and keyboard keep working exactly as before. One PR per step:

1. **Typing on the keyboard (done in this branch).** Every text entry goes through one
   place, the port's stand-in keyboard `src/game/osk.c`, so one change covers them all.
   While it is open the event pump turns SDL's text input on and sends typed text, and
   Backspace / Enter / Escape, to a queue (`input.c`) that `osk_update` empties each
   frame; the keys bound to PSP buttons don't press them then (the arrows still do).
   The F1 menu takes the keyboard while it is open (Dear ImGui runs its own text input),
   and the pump turns text input back on when it closes. Test: `keyboard_typing`.
2. **The mouse in menus.**
   - Platform: the pointer in PSP pixels (480 x 272; `SDL_RenderCoordinatesFromWindow`
     gives the logical screen, which the aspect setting may stretch, so x is scaled back),
     left / right clicks and the wheel, passed to the game thread like the keys. Nothing
     while the F1 menu is open (Dear ImGui already gets the mouse then). The system
     pointer shows when the mouse moves and hides after a few seconds still, or when a
     key or the pad is used, so pad play looks as before.
   - Game: `src/game/mouse.c` with the pointer, "moved this frame", clicks and wheel.
     The shared widgets hit-test their own rectangles: hovering an item moves the cursor
     to it (with the cursor sound), a left click on it does what circle does. A click is
     turned into a one-frame circle press (`pad.c`), so the screens' own code confirms it
     and none of their logic changes. **Right click = cross (back)** everywhere; the
     **wheel = up / down** (one step a notch).
   - Widgets first: CTopMenuWnd (`UiMenu`, the root menus too), `UiPopup`, the Yes/No
     question, the title menu. Then the screens' own lists and grids (card grids, parts
     lists, Select Team / Opponent / Map, save and replay lists, the Shop, Matchmaking,
     the battle menu), in a second PR if it grows large.
3. **The chip grid (Software Setup) with the mouse.** Click a cell to move the cursor
   there, click the cursor's cell to do what circle does (the chip picker / settings);
   drag a chip to move it (the game's Move); the wheel scrolls the grid (Shift: sideways)
   and Ctrl + wheel steps the port's zoom; the chip picker, parameter popups, number
   lists, Move Reticle and the direction / elevation dials clickable or draggable; the
   mini-map clickable. Needs a careful read of `oke_soft.c` / `oke_param.c` first.
   (Built: see "Step 3" below; the dials, Ctrl + wheel and the mini-map left for later.)
4. **The emblem editor with the mouse.** Point to draw: the pointer is the editor's
   cursor on the 32 x 32 picture, left button held draws with the current tool (Pencil,
   Line, Rectangle, Oval, Paint), right button held erases (square's job); click the tool
   column and the palette; the wheel steps the palette entry (L / R).

Order proposed to the owner: 1, 2 (shared widgets), 3, 4, then the rest of 2.

**Step 1 merged (PR 75). Step 2, how it was built (2026-12-06):** the draw code
registers what can be clicked each frame (`mouse_target(owner, index, rect)`, and
`mouse_block(rect)` for windows that cover what is under them); the input code of the
next frame asks `mouse_hover` / `mouse_click` with the same owner, so the hit areas are
exactly what was on screen, slides and all. The topmost registered rectangle wins.
`mouse_frame` runs inside `pad_update` and adds the mouse's presses to the pad's for one
frame: cross for a right click, up / down for each wheel notch (one a frame), and circle
on the frame *after* a widget took a click (by then the widget has moved its cursor, so
whatever order the screen checks circle and moves the cursor in, circle confirms the
clicked item). With nothing registered (a screen not yet mouse-aware with nothing to
point at), a left click is circle at once. Done in this step: `UiMenu` (and the root
menus), `UiPopup`, `UiAsk`, the title menus, the text keyboard, the battle menu's rows
and choices.
Open questions: none yet. Things to watch: a click must never land on the screen that
opens after it (the circle press lasts one frame), and clicks outside every item do
nothing.

**Step 2 merged (PR 76). Step 3, how it was built (2026-12-06):** every grid cell is a
target (owner the cursor, index gy * 256 + gx in the combined grid, the cell and half
the gaps round it, at the zoom's scale). A click there must not always confirm, so
`mouse.c` gained `mouse_take` (the click without the circle) and `mouse_confirm`, and
drags: the item the left button went down on and the item it came up over
(`mouse_release`; a click quicker than a frame counts as a release in place). The grid
(`grid_mouse` in `oke_soft.c`): a press on another cell moves the cursor; a press and
release in place on the cursor's cell is circle, sent on the release so a press can
start a drag; a release over another cell is a drop, which in Edit Chips moves the
chip (Select Area + Move's clip, one cell; refused onto a chip). The exit step turns
the arrow toward the clicked cell, Move Start Location steps START to the clicked
column. The windows over the grid (title band, key guide and help line, mini-map)
block their rectangles. The chip picker's chips and tabs, the parameter menu
(`p.menu`, drawn as a UiMenu but driven by `oke_param.c`'s own input) and value lists
(their popup made static so its address is stable), and Software Setup's own lists
take point and click. Left for later: the number dials' arrows, dragging Specify Range
and the direction / elevation dials, Ctrl + wheel zoom, the mini-map.

**Step 3 merged (PR 77, with the owner's fixes: drag-out Select Area, Shift + wheel
left / right, the dragged chip shown, the grid held still while pressed). Step 4, how
it was built (2026-12-06):** the canvas is one target (1024 pixel targets would crowd
the list) and the pixel comes from the pointer's place. `mouse_target_ex` marks a
target that takes the right button, so a right press there erases instead of being
cross; `mouse_held` says a button is still down after going down on the owner's item.
Pencil strokes are drawn as lines from the last pixel, so fast moves leave no gaps. The
shape tools take press-drag-release or two clicks; Select Area (still begun with
triangle) is dragged out, and the lifted range dragged by any pixel, a click on it
putting it down. The colour window (shared with Customization) takes pointing at rows
and clicking / holding on its bars. Left: starting Select Area, flip / turn by mouse.

**Step 4 merged (PR 78). Step 5, the remaining screens (2026-12-06):** each screen
registers its own rows (`mouse_target`) in its draw and reads them in its input, the
same pattern as step 2: point = move the cursor, click = cursor + circle. Where moving
the cursor would scroll the row under a still pointer (Select Map's pictures, the Notes
cells) a click only moves, and a click on the cursor's own item is circle
(`mouse_take` + `mouse_confirm`). Gauges (Hardware's Energy / Output, Sound Levels)
take the pointer's x while the left button is held. Snapshot's picture is a target
made with `mouse_target_all`, which takes the right button and the wheel too:
`mouse_wheel(owner)` hands it the notches instead of up / down presses, and
`oke_snapcam_mouse` turns (left drag), moves (right drag) and zooms (wheel) within the
keys' limits. Left: the replay folders' turning row, Matchmaking's own lists.

## The Chip Grid Library (a port feature, branch `claude/project-thread-ose29e`, 2026-12-06)

Not in the game. The owner asked for a library of whole chip programs that can be
loaded into any OKE; the plan (layout #2 with size tabs) was agreed in the project
thread before building. Player's guide: `docs/mod-features/chip-grid-library.md`.

- **Storage** (`src/game/chiplib.c`): one text file per grid,
  `<data>/chip-library/grid-NNNN.txt` (`portable_data_dir`), holding the name, date,
  source OKE, capacity, the card's whole `SoftwareDataBase` (0xA60 bytes) in hex and the
  note to the end of the file. Plain text so a note of any length fits and the files
  can be read, copied and shared; nothing goes into the save. Numbers go up from the
  highest in the folder. Unknown keys are skipped so the format can grow.
- **Capacity** is the main program's width (4 / 6 / 10 / 15, from the CPU class:
  `FUN_089eeb44`), 323 = 15 x 15 + two 7 x 7 sub-programs. Chip counts use the game's
  kind table (`pgchip_kind`, `0x08C1CBE4`).
- **Screen** (`src/game/chiplib_screen.c`): its own mode in Software Setup
  (`M_LIBRARY` in `oke_soft.c`, the menu's last item, id 100 so it never reads the
  game's menu tables). It draws over the background instead of the grid; the details
  go into the help window after it is drawn (`soft_draw_over_help`, called by
  `oke_menu.c`). Pieces reused from the game: part 0x32 (the Match Card header) for the
  boxes, the list scroll bar, `UiAsk`, `UiPopup`, the key guide, the text keyboard for
  names.
- **Loading** goes through `pgchip_copy_software`, the game's Copy from Card rule (cut
  to the CPU, a warning when chips are lost), after `backup()` so Undo works.
- **The note** is a multi-line editor of the port's: the platform's typing queue got a
  multi-line mode (`psp_text_multiline`: Ctrl+Enter 0x04, Delete 0x7F, Home 0x01,
  End 0x05, Page Up / Down 0x0B / 0x0C, paste keeps line breaks; queue 8 KB). The
  pad adds text through the text keyboard (CIRCLE), so the one-line keyboard is reused.

## Pull and Drag in Edit Chips (branch `claude/project-thread-1f6k83`, 2026-12-07)

Native game feature, ported from the code. Plan, as built:

1. `src/game/pgchip_deform.c`: the solver (CPgChipDeformArea). `pgchip_deform_scan`
   builds one element per cell (area + a one-cell ring + a spare), then for each of the
   8 directions tries the move kinds 4, 2, 3, 1, 0 until one passes `settle` and
   `check`. `pgchip_deform_apply` writes the chips (and START) only for a direction that
   passed. No screen code in it, so `tests/chip_deform_test.c` drives it directly.
2. `src/game/pad.c`: the d-pad "chord" (keys pressed within 5 frames count as one
   diagonal), as the game reads directions in this mode.
3. `src/game/oke_soft.c`: mode `M_DEFORM` (game mode 0xD). Square starts it, a direction
   applies at once with an undo step, the opposite direction takes it back, release ends
   it. Draws the arrows and dims the cursor; help lines come from CSoftString.
4. Mouse (port addition): middle button held = square, pointer direction from the cursor
   cell = the direction. See `docs/mod-features/mouse-chip-grid.md`.

Details of the solver are in `docs/program-format.md` ("Pull and Drag").

## Plan: launcher volleys, the gun-raised check and battle energy (branch `claude/project-thread-kemcsv`, 2026-12-07)

Two gaps left after PR 84, both read from the export (`CBattleOke::UpdateGameAfter`,
`FUN_08851d30`, and the functions it calls). Details and addresses: `docs/battle.md`,
"Launcher volleys and the fire check" and "Energy".

1. **Launcher volleys.** Weapons of ability 9 (Napalm Rain, Cluster Hammer, Lightning
   Stunner: `0x08bd5578`) don't fire from their own slot. Each trigger (`0x20b`,
   `FUN_08848a68`) moves up to 4 rounds into the extra slot (4, or 5 on body 35), which
   shoots them all in one go (`FUN_0883a448` with `+0x50` = the count), one bullet
   each, the same frame. Other weapons shoot one round a shot (`+0x50` = 1 from the
   slot constructor at `0x0883a370`). A `0x20b` with frames > 0 sets the round count.
2. **The fire check** (`FUN_0884114c`): a weapon only shoots once the gun is fully
   raised (`+0xb10c` = 1), and in Firing Direction once the gun has settled (or 0.2 s
   after it rose). Exempt: launchers, fire setting 1 (its `+0x14` value is 0), and
   body scripts 0x27-0x29.
3. **Energy** (`CBattleOke +8`): starts at the card's energy; every 30 Hz frame the
   body script, a queued turn and the weapon script each cost their entry in
   `0x08bd1870`; every push / turn command costs value x 0.6 x seconds; a railgun
   round costs 10; running options 1 and 6-10 cost 0.5 a frame. All costs go through
   `FUN_088414b8` (x engine output, x the weight percent). Extra Energy Tank gives 2 a
   frame, Regeneration Armor 8 a second. At 0 the OKE drops back to its idle script
   every frame and its draining options stop; when every OKE still standing has 0, the
   battle ends and is judged. The ENER bar, Judge Status "fuel" and counter 0x18 read
   the real value; the load weight uses the energy left.

Steps: (a) this plan; (b) volleys + fire check + test `battle_launcher`; (c) energy +
HUD + battle end + test `battle_energy`; (d) docs, MODLOG, README; (e) cloud screenshots.

## Keyboard and mouse button prompts (a port feature, branch `claude/project-thread-k1tp3f`, 2026-12-07)

Not in the game. The owner asked for every PSP button prompt to show the PC keyboard
and mouse instead; the plan below was agreed in the project thread before building.
Player's guide: `docs/mod-features/keyboard-mouse-prompts.md`.

- **One place for labels** (`src/game/key_prompt.c`): a PSP button's label is the
  first key bound to it in the live bindings (`psp_controls()`), so rebinding in F1
  shows at once. Arrow keys use the font's Shift-JIS arrows; the D-pad and the stick
  are one label of four ("IJKL", or the arrows). The mouse part comes from what
  `mouse.c` does everywhere: left click = circle on items, right click = cross,
  wheel = up / down.
- **Guide lines** all go through `key_guide_draw` / `key_guide_width`
  (CKeyGuideWnd), so the layout there swaps the `cm_btn_p` pictures for key caps (a
  dark box, 14 px, in the guide's text colour) that sit centred in the old 21 px slot,
  so lines keep their height and their text stays where the game puts it. Group keys
  ("#2kg") stand side by side instead of overlapping. One mouse picture per run of keys.
  If the line would pass the screen's right edge with mouse pictures, they are dropped.
- **Text** (`key_prompt_text`) swaps whole phrases at draw time: the help window
  (`ui_help_draw_kind`), the dialogue (`scene.c`) and the Assign Button entries
  (`oke_param.c`). The phrases were collected from the EBOOT's strings and the
  `adv/*.chs` scripts. Bare × is left alone (it is also the multiply sign). The
  title bar hint still reads the game's original words.
- **Pictures** with buttons drawn into them: of the disc's 2,165 GIM pictures only
  `cm_btn_*` hold button art and they are drawn by code, so they are swapped. The
  lesson pictures (`lc_*`) that show PSP screens stay as they are.
- **○ / × swap**: the English game swaps circle and cross for menu presses
  (`FUN_08b0e160`), so its text and guides say × for confirm. The port's code checks
  circle to confirm, as the game's does, so menu prompts map × to the circle key and ○
  to the cross key (`key_prompt_menu`); held buttons and the battle's (chips, Notes
  tags) are not swapped, decided per sentence for text.
- **Setting**: `g_key_prompts` (0 keys + mouse, 1 keys, 2 PSP), from `settings.ini`
  `[port] button_prompts`, F1 > Port features (live) or `--button-prompts`.

## The Emblem Library (a port feature, branch `claude/project-thread-vcg49v`, 2026-12-11)

Owner's ask: save custom emblems and show them in the picker row under the OKE view.
What the game already has: Sample (mode 0xB) shows the presets in that row, and
triangle there is **Import Emblem** (mode 0xC, `FUN_088ce900`): the same row filled
with 32 x 32 16-colour BMPs read from `ms0:/PICTURE/CHE/`. So the row and the
"option" exist; the game just can't write the files, and the port had no memory stick
folder by default, so the import row was empty.

Plan (one PR):

1. `src/game/emblemlib.c` (new): the folder (`ms0:/PICTURE/CHE/` through the `--ms`
   mount, else `data/emblem-library/`), list `.bmp` files sorted by name, read (the
   game's BMP parser moved here), write the next `emblem-NNNN.bmp`. Alpha: the
   palette's spare byte, used only when the file carries the port's `CH` mark, so PSP
   and paint-program files load as the game loads them.
2. `oke_emblem.c`: the import row reads through emblemlib (still one file a frame);
   square in both rows = Save Emblem, then the import row opens on the new file; the
   guide line gets "#sSave Emblem" after the game's guide, a mouse target too; the help
   window shows the result.
3. Test `chexa-emblemlib-test` (ctest `emblem_library`), doc
   `docs/mod-features/emblem-library.md`, MODLOG.

Not done: names for saved emblems, delete inside the game.

## Every OKE wearing every OKE's paint pattern (a port feature, branch `claude/project-thread-deaq45`, 2026-12-11)

The owner asked for a mod option that lets any body wear another body's Paint
Pattern 4 (patterns 5, 6, 7... on extra pages of the Design window). Step 1 was
research; the feature was then built (below).

**How the game picks the paint.** COkeFile's table (0x08c1a66c, 16 bytes per body:
txt path, part.gmo path, paint list, paint count) gives every one of the 37 bodies
(ids 0-0x24) its own four files, `battle/<body>/paint0.gmo` .. `paint3.gmo`
(GetOkePatternFileName FUN_089f2c7c / count FUN_089f2d24; the file set to open is
GetOkeFileSetName3's `<body>_<n>`, FUN_089f2dec / FUN_089f3064). So **all four
patterns are per body**, not only pattern 4: patterns 1-3 only *look* shared
because the artists drew them in the same style on every body.

A paint file holds n textures (image + palette) and then n palette-only pictures
(the original palette and the main / accent mask that UpdatePaintColor
FUN_08a6c3f0 uses). `part.gmo` has no pictures of its own: its materials name
pictures **by index** into the paint file (port: `gmo_use_textures_from`). Within
one body all four paint files have the same pictures in the same order and sizes
(checked for all 37 bodies: same count, same sizes in every slot), so the body's
UVs fit all four. Between bodies the lists are different (count, names, sizes):
e.g. body 1 has 40 textures starting `master.bmp 64x32`, body 0 has 95 starting
`arm_00b.bmp 96x64`.

**Can one body wear another's pattern?** Not by swapping the file. Tested in the
cloud with a temporary override (body 1 with body 8's pattern 4, body 8 with body
1's, body 16 with body 8's): the textures land on the wrong faces, wrong sizes,
with black and grey patches and missing parts. Picture:
`/mnt/project-files/paint-patterns/direct-swap-test-cloud.png` (project files, not
the repo, since it shows game art). Each design (camo, shark face, lightning) is
painted into one body's own texture layout, so it has no meaning on another
body's UVs.

What could work instead (not tested, all of them are new art made by the port,
not the game's):
- *Shape-matched bake*: scale both bodies to the same size, and for each texel of
  the wearer's textures find the nearest point on the source body's surface and
  copy the source pattern's texel there (palette index plus its main / accent
  mask). Close shapes (biped to biped) might look plausible; very different
  shapes (crab, hover, tank) will smear. Done once when the model loads.
- *Projected motif*: treat the source pattern as a repeating motif and project
  it on the wearer by object-space position (triplanar). Camo / stripes would
  read fine; placed designs (shark face, lightning, numbers) would tile into
  noise.

**The save.** The pattern is the hardware block's word +0x244 (port `HW_PAINT`),
32 bits, written as-is into the card. The game only asserts (debug build) that
it is below the body's paint count; the retail code then reads the paint list
with it, so a 4 or more on a real PSP / PPSSPP would read past the four
pointers (likely a crash). The port already falls back to pattern 0 when the
number is out of range (`okemodel_load`). Since the port writes PSP-format saves,
the mod must **never put 4+ into +0x244**: +0x244 keeps a valid 0-3 and the
borrowed pattern is kept somewhere the game never reads (a port side file in
`data/`, or a verified-unused spare field; to be checked). With the option off,
or the side file gone, the OKE shows its own +0x244 pattern.

**Prototype (owner chose the shape-matched bake, 2026-12-11).** Written as
`okemodel_bake_pattern` (okemodel.c) with a capture hook in gmo.c
(`gmo_set_capture`: the triangles in model space, pose 0, instead of drawing) and
indexed texel get / set in picture.c. Both bodies are squeezed into a unit box per
axis; the source's painted textures are turned into points (one per texel, with the
face normal); each painted texel of the wearer takes the nearest source point
(a 40^3 grid, a small penalty for facing the other way) and its drawn colour, paint
source colour and mask; the wearer's unpainted texels stay; each texture gets a new
palette of the colours it uses, the rarest merged into their nearest (same mask
first) until they fit 16 / 256. The game's own UpdatePaintColor then colours it.
Cloud results (shots in `/mnt/project-files/paint-patterns/bake-prototype-*.png`):
- never scrambled: the pattern always lands on the wearer's own painted areas;
- stripes onto a similar body (body 12's onto body 9) read well;
- camo (body 3's onto body 5) reads as camo but blotchier and with less accent;
- a placed design on a very different body (body 14's big lightning onto body 4)
  is mostly lost: a few blue streaks;
- 1.3-6.5 s per bake in the cloud (several running at once), so the real feature
  would bake once and keep the result (or bake in the background).

**Built (owner said go, 2026-12-11).** `src/game/paint_patterns.c`:
- *Save:* +0x244 always holds the wearer's own 0-3. The borrowed pattern is bits
  16-23 of +0x254 (source body + 1). +0x254 is the emblem places word: the game
  only tests bits 0-2 (FUN_089ed5b0, set by FUN_089ed580) and otherwise copies it
  whole (FUN_089ed570 / FUN_089ed578, kept by the body change FUN_088d9f50), so a PSP
  never sees the bits. Option off, a source equal to the wearer, or no such body:
  the +0x244 pattern.
- *List:* own 0-3, then every other body with four paint files in the Body list's
  order (table 0x08be8a80): 4 + 36 for every body.
- *Bake:* as the prototype, plus a k-d tree (the grid searched empty space) and
  thinning to one point per 1/128 cube: 0.4-0.9 s in the cloud. Only painted texels
  of the source are used; the wearer's own unpainted palette entries are merged last,
  so metal and lights stay exactly. Runs on its own thread from copies (the
  triangles are captured on the main thread without pushing the 8-deep model
  matrix stack); results are cached per (body, paint file, source) for the session;
  battles bake at once (wait). The model keeps its paint as loaded to go back to.
- *Window:* `oke_custom.c` `update_design` / `draw_design_paged`, used only while
  the list is longer than 4: box 0x26 wider, two-digit pages 0x18 apart, arrows
  sd_saro0 / sd_saro1 (hard parts 0x75 / 0x76) where there's a page that way,
  L / R a page, arrow clicks turn the page without deciding. The info window names
  "Paint Pattern n", the help line the source body (EBOOT name).
- *Test:* `chexa-paint-patterns-test` (ctest paint_patterns).

**Status:** built on the branch, cloud tested; battle and Windows not tested.

## Plan: Network Play between PCs (research done 2026-12-11, branch `claude/project-thread-7dbe8s`)

The owner approved restoring the game's own Network Play between PCs (no server of
ours, no accounts, data only to the other players). Full findings and the PR list:
[network-play.md](network-play.md). Status: PR 1 (Transfer Match Data) done on the
branch, not merged (2026-12-11). In short:

- The game has three network parts: Network Play (`NET::` library + `CNetPlay*`
  screens, group `NETPLAY`), an older 2-player wireless team swap (`CNet`, group
  `LOBBY`) and file transfer (`.CHE` files).
- Battles are **input lockstep**: each PSP runs the whole battle and only pads travel
  (PDP port 1444, 3-5 frames of input delay, each packet repeats the last frames).
  The port must therefore run battles with a fixed step and be deterministic; that is
  checked offline first (PR 2) before any network code.
- Because the port's screens are hand-written C, the PSP's `sceNetAdhoc*` imports are
  not filled in. Instead: a game-independent transport (`src/platform/net/`, ENet),
  the game's NET library rewritten on top of it (`src/game/net/`), then the screens
  and the battle sync (`src/game/netplay_*.c`).
- Playing against PPSSPP is not planned (the port's battle isn't the PSP's code, so
  it would desync).

## Plan: the team rule check (CBreachRegulation, branch `claude/project-thread-7dbe8s`, 2026-12-11)

The owner chose to port the game's team rule check before Network Play PR 2, after
PR 118 showed a team the game would never build (weight 6). The game has one checker,
`CBreachRegulation::Check` (`FUN_08891fc8`), run on a team against a rule set
(`CRegulationDataBase`, 0xE8 bytes, the same block a Match Card keeps). It answers
four team breaches (unused team or blank member, too many OKEs, too heavy, more than
one manual OKE) and seven per member (body, weapon, option, CPU, chip, overloaded,
program/manual kind). Team Formation and the Test Program use a default rule set that
allows every part, so there only the weight, the manual count, blank cards and
overload can fail.

Steps:

1. `src/game/team_rules.c`: the check, the "repair" the game runs on a team when a
   screen opens (`FUN_08890f04`: drop members that break a rule, extra manual OKEs,
   then members from the third slot back until the weight fits), and Register
   Member's answer codes (`FUN_08ac8144`: 0 OK, 6 too heavy, 7 a second manual, 8
   overloaded, 9 blank card, 10 other). A ctest builds teams in memory and checks
   each answer.
2. `team_members.c` asks it before a card goes in and shows the game's message (Team
   Formation strings 0x20 / 0x22-0x26, the Test Program's 0x26 / 0x28 / 0x29 /
   0x2B-0x2E). Team Formation repairs all 16 teams when its team list opens
   (`FUN_08ac0b3c`), the Test Program its two battle teams when it starts
   (`FUN_08824084`), Register Member its team when it opens (`FUN_08ac7f7c`).
3. Matchmaking: the entry check (`FUN_08b88c20`) against the card's own rules, its
   messages (0x63-0x6E) on Select Team and the greyed match items.
4. `match_export.c` uses the same weight helper.

Status 2026-12-11: steps 1-4 done on the branch (not committed yet); details and what
is left out in [team-rules.md](team-rules.md).

## Plan: fixed-step, deterministic battles (Network Play PR 2, 2026-12-12)

Lockstep (docs/network-play.md section 4) needs every PC to run a battle identically.
Steps:

1. Trace the PSP's step rate. Done: one step per frame of the frame's own length
   (usually 1/30 s); in a network battle no step while a pad is missing.
2. `battle_state_hash` (`src/game/battle_hash.c`): FNV-1a over everything
   `battle_sim_step` changes, without pointers (they differ between processes).
3. `--fixed-step` (`battle_pause.c`): Normal speed in 1/30 s steps, at most 4 per
   drawn frame. Off by default; network battles will turn it on.
4. `chexa-battle-lockstep-test`: a 3-on-3 battle with a scripted manual OKE, twice in
   one process and once in a second process, hash compared every step; a different
   pad must change the hash.

Not covered yet (PR 7): what `battle.c` adds around the simulation (the map's ground
height, scenery and debris it steps), which the network battle must run the same way.

Status 2026-12-12: merged (PR 120). The owner ran the lockstep test on Windows: all
passed, but the last hash differs from Linux's (Windows and Linux maths libraries
round sine / cosine differently), so Windows-to-Linux play would drift. Windows-to-
Windows is fine. Own maths functions would fix it (later, own PR).

## Plan: the network transport and the F1 Network page (Network Play PR 3, 2026-12-12)

The layer under the game's Network Play, independent of the game
(docs/network-play.md section 7, step 1):

1. `cmake/enet.cmake`: ENet 1.3.18 (MIT) downloaded per file from
   raw.githubusercontent.com and checked by SHA-256, like Dear ImGui. Without it the
   port builds without network support. Its licence goes into the Windows package.
2. `src/platform/net/pcnet.c`: a host (UDP 47100, up to 5 others) or a client
   (connect by address), a reliable and an unreliable channel, events by polling. A
   connection code makes a host refuse other programs.
3. LAN discovery in the same file: a host broadcasts a short announcement on UDP 47101
   once a second (and to 127.0.0.1); listeners share the port and keep a list.
4. `settings.ini` `[network]`: name, port, lan_port, last_address.
5. F1 Settings > **Network** page, with a connection check (`net_check.c`): host / find
   / connect, names and ping shown.
6. `chexa-pcnet-test`: six processes on one PC (one host, five clients) find each other
   and pass messages; the connection check between two processes.

Status 2026-12-12: merged (PR 121). The owner connected two copies on Windows with
the connection check.

## Plan: the game's network layer (Network Play PR 4, 2026-12-12)

What the PSP's `NET::` library and the `CNetPlayRecruit*` room objects do, rewritten
on the transport (`src/game/net/netplay_net.c`). Traced (docs/network-play.md 2.5):

- A room (`CNetPlayRecruitRoom`) has a kind (+0x18: 0 Team Recruitment = 1 other
  player, 1 Member Recruitment = up to 5), a speed (+0x1C: 1 = High Speed; a PSP-1000
  may only see 0), a state (+0x34: 0 being made, 1 recruiting, 2 closed), the host's
  user record (+0x20), the members' user records (list at +0x24), the host's address
  (+0x38) and a room number (+0x48). The hello note the host sends every 5 s holds
  exactly these (`FUN_089b3f38` member room, `FUN_089ca1f0` team room).
- Joining is the matching "select target"; the host answers yes, or "cancel" with a
  reason. Reliable data goes over one PTP link per client (host in the middle); pads
  go over PDP.

The port's version:

1. A **user** = a 6-byte id made once per install (stands in for the PSP's MAC, kept
   in `settings.ini` `[network] id`) + the player name. Slot 0 is the host, 1-5 the
   others in joining order.
2. The **room note** goes in the LAN announcement (once a second; the PSP: every 5 s)
   with the build id, so the room list can grey out rooms from another port build.
3. **Join**: a client connects (from the list or by IP) and sends its user and build
   id; the host accepts (gives a slot, sends the room to everyone) or refuses with a
   reason: room full, closed, other speed, other build.
4. **Messages**: typed, reliable or unreliable, to one slot or to all. The host passes
   on what one client sends another (a star, like the PSP's PTP links; only the host
   needs an open port for internet play).
5. The **pad packet** of `controller4net.cpp` (frame, up to 11 history entries,
   sender's port, entry count, alive mask) as a struct with pack / unpack; the
   lockstep that uses it is PR 7. The PSP's 16-bit checksum isn't copied: the
   transport checks every packet already.
6. `chexa-netplay-net-test`: a host and clients in separate processes: list, join,
   refusals, relayed messages, pads to everyone, a player leaving.

The build id is the git commit, made when CMake configures. (It carried the platform
too until the port had its own maths functions, see "the same battle maths" below.)

Status 2026-12-12: merged (PR 122). The owner ran `chexa-netplay-net-test` on Windows:
all passed.

## Plan: the Network Play screens (Network Play PR 5, 2026-12-12)

Traced so far (details in docs/network-play.md section 3):

- Every text of these screens is in one table, `CNetPlayString` (`FUN_089d3574`,
  ids 0-0xB8, pointer table 0x08c83578): titles, the lobby menu, the room list's help
  and notes, the two rooms' texts and every error. The port reads it from EBOOT.elf.
- `CNetPlayFlow` runs the whole thing: it makes `CNetPlayLobbyMngr` (the lobby), then
  the room the player made or entered, then `CNetPlayGameFlow` /
  `CNetPlayGameMatchingMngr` (connect for the battle).
- Lobby modes (`CNetPlayLobbyMngr`, begin `FUN_08982xxx`, update `FUN_08982104`):
  0/1 entrance (connect to the ad hoc network, start matching), 6 lobby menu (three
  items: Enter Room, Recruit Team, Recruit Member, with help lines), 7 room list
  (`CNetPlayRecruitLobbyWnd`: room panels 0xAE x 0x43 at x 0x84 + 0xAE*column,
  y 0x1A + 0x43*row; team rooms and member rooms are two lists), 8/9 Normal Room /
  High Speed Room choice for a new room, 10-14 confirms and notices, 2/3 leave the
  lobby (cancel / go to the room).
- The menu greys Recruit Team without a valid team (note 0x36), and both Recruit
  items with a Story save (0x37 / 0x38). High Speed is greyed only on a PSP-1000: a
  PC is never one, so the port always offers it.

Split in three PRs, each ends in a working state:

1. **PR 5a, the lobby**: Title > Network Play loads a save like the game, opens the
   network (pcnet host or LAN listener, PR 4's layer), shows the lobby menu, the
   Normal / High Speed choice, the room list from LAN announcements (plus "connect by
   address" from the F1 Network page's last_address), the join confirms and every
   refusal notice, and End Wireless Play. Making or entering a room shows a simple
   "room" screen with the players (the real room screens are 5b / 5c). Test: two
   copies in the cloud, one makes a room, the other sees it and enters; screenshots.
2. **PR 5b, Team Recruitment room** (strings 0x41-0x6D): Register Team / Enter
   Registration, choose a team, wait, both registered -> "Transferring data" (teams
   sent to each other) -> hand over to the battle (PR 6/7).
3. **PR 5c, Member Recruitment room** (0x6E-0xAE): Register Member (OKEs from your
   cards, one manual OKE at most, the team rule check of PR 119), formation, Team A /
   Team B, wait, transfer.

Layouts are traced from the code; where the code doesn't say (colours, which panel
part), the port guesses and says so until the owner's PPSSPP screenshots arrive.

Status 2026-12-12: PR 5a merged (PR 123): `src/game/netplay_lobby.c`, Title > Network
Play loads a save and opens the lobby (`entrance_network`, startup mode 5).

PR 5b done on the branch (not committed yet): `src/game/netplay_team_room.c`, the
Team Recruitment room (docs/network-play.md section 3.2), run by the lobby while it is
in a team room. The players' registered teams travel as the Team Trade file
(`team_trade_pack`, CExportTeamData) in a `TEAM_MSG_TEAM` message and are kept in the
port's own Network Play team slots, `NET_TEAM(slot)` with cards `NET_CARD(slot, k)`
(savedata.h, after the battle teams and common cards, never saved), so the ordinary
team card drawer shows them and the battle (PR 6 / 7) can field them. Entering
registration is `TEAM_MSG_ENTRY`; when both have entered the host sends
`TEAM_MSG_START` and the client answers `TEAM_MSG_READY`. Since the host's battle menu
is PR 6, the room then says so and goes back to its menu. Two copies in the cloud
registered teams, entered, cancelled, left and reached the start. Merged as PR 124.

PR 5c done on the branch (not committed yet): `src/game/netplay_member_room.c`, the
Member Recruitment room (docs/network-play.md section 3.3). The host keeps the six
slots: clients send `MEMBER_MSG_SET` (the OKE card) / `CLEAR` / `SPOT`, the host runs
the game's register check (`member_room_check`, FUN_089ae70c), answers `RESULT` and
sends everyone `MEMBER_MSG_STATE` (owners, spots, who has entered, the slots' cards).
Every PC rebuilds the two teams in the Network Play slots NET_TEAM(1) (Team A) and
NET_TEAM(0) (Team B), so the battle (PR 6 / 7) can field them. Entering registration
and the start work as in the team room. Merged as PR 125.

## Plan: the Battle screen in Network Play (Network Play PR 6, 2026-12-12)

What the game does (docs/network-play.md section 3.4): once everybody in a room has
entered, `CNetPlayGameFlow` opens the **ordinary Battle screen** (`CBattleSelectFlow`:
Test Program, Battle Arena, Matchmaking; Mission instead of Matchmaking on a Story
save) on every PC. The host drives it. A client's own buttons read as released, and
every screen of the Battle flow has a UI synchroniser: when the host's screen changes
mode, the change (where it is, the old and the new mode, a block of values) goes to
the clients, whose screens make the same change. The Battle Arena's result dialog has
a network text of its own, so network battles start from the Battle screen.

The owner chose (2026-12-12) to follow the game here: the clients copy the host's
screen changes, rather than receiving the host's buttons. That way two PCs whose
saves differ (other maps owned, other cards) can't drift apart.

How the port does it:

- New `src/game/netplay_sync.c/.h`, the port's UI synchroniser. The host sends a
  `SYNC` message whenever its Battle screen changes: the screen stack, the menu
  cursor(s), the open question and the values the screen holds (map, size, time,
  chosen teams), as the game sends its mode plus block. A client applies it to its
  own `battle_menu.c` state. Messages carry a counter, so an old one is ignored. A
  client that joins the flow late (or misses one) asks for the whole state again.
- `battle_menu.c` gets a "network" mode: the host's screen calls `netplay_sync_send`
  after its input; on a client, input to the Battle screens is ignored (as the
  game's NetPlayChildController does) except the System Menu-like things the game
  leaves to each player. The busy icon shows while a client waits for the host.
- The room screens hand over to the Battle screen when everybody has entered (in
  place of today's "isn't in the PC port yet" notice). Leaving the Battle screen goes
  back to the room, as `CNetPlayGameFlow`'s end does (to be checked while tracing).

Split, each its own PR, tested with copies in the cloud before asking the owner:

1. **PR 6a**: the synchroniser, the hand-over from both rooms, the Battle screen's
   own menu followed by the clients, leaving back to the room, the player
   disconnected notice. Items whose screens aren't networked yet show a port notice.
2. **PR 6b** (re-scoped 2026-12-12 after the trace, section 3.5 of
   docs/network-play.md): the **Test Program** in Network Play. It is the screen
   with the network rules (a manual OKE per player, cards owned by players, the
   room's OKEs with the network mark in Select OKE to Test), while Battle Arena keeps
   its CPU opponents. The host picks the room's OKEs for Enemy and Friend, the map,
   time, damage and condition; the clients follow; "Start battle?" then shows a port
   notice until PR 7. The save's battle teams and settings are kept aside while
   Network Play runs and put back after.
3. **PR 6c**: the Battle Arena followed the same way (owner chose Arena only; 2026-12-12):
   the host's arena screens go in the same state block (opponent, list cursor, team,
   team cursor); Select Team lists the two room teams (`net_arena_teams`; the game
   also lists the host's 16, left out as in 6b); Start Battle Arena yes sends the
   arena battle as PR 7a's start. Matchmaking waits for its matches to be ported
   offline. Status: done on the branch, not committed yet; two copies in the cloud ran
   an arena battle (Team 02 vs Olshguy) with the same result. Windows: not tested.

Status 2026-12-12: PR 6a done on the branch (not committed yet). Two copies in the
cloud went from a Team and a Member Recruitment room to the Battle screen; the
client's menu followed the host's cursor, the port notice and the end question; the
host ended Network Play and the client was told ("Wireless play has ended."); a client
that quit gave the host "Disconnected from all players.". Windows: not tested.
PR 6a merged (PR 126).

Status of PR 6b (done on the branch, not committed yet): the port's state block (still
`NetUi` in `battle_menu.c`, version 2) now carries the screen stack, every Test Program
cursor, the settings, both battle teams, Register Member's state and the host's help
line. On the host the Test Program runs as offline (`update_stack`); a client applies
the block and draws. Select OKE to Test lists the room's OKEs and the simulation OKEs
(`team_members_set_net`); the manual OKE rule counts per player
(`team_rules_set_owner`); Start Test is refused with 0x57 for a player's second manual
OKE. Two copies in the cloud followed each other through teams, map, map size, time,
damage, condition, "Start battle?" and the notice. Windows: not tested.

## Plan: network battles (Network Play PR 7, 2026-12-12)

What the game does (docs/network-play.md section 4): every PSP runs the whole battle
itself and only the pads travel (input lockstep, `controller4net.cpp`). Each player's
manual OKE takes the network controller of that player's port
(`CBattleScene::ControllerSetup4NetworkPlay`, `FUN_088656cc`): the user's manual card
(`FUN_08980cd0`) finds its OKE; a manual OKE no user brought is the host's. A battle
step runs only when every live port's pad for that frame is there (`FUN_088afc70`).

How the port does it, split in two PRs:

1. **PR 7a, the battle itself.**
   - Start: the host's "Start battle?" yes builds the battle as offline and sends the
     whole `BattleSetup` (the same build on every PC, checked when joining) in a new
     message; every PC starts that battle. The room's OKEs are already on every PC.
     Random parts (Select Randomly, the land seed) are chosen once, by the host.
   - New `src/game/netplay_lockstep.c/.h`: the game's scheme with the PR 4 pad packet:
     each PC stamps its pad for frame `f + delay` (delay 3, 4 or 5 by the number of
     players, as `FUN_088af9c0`), sends the last `2 x delay + 1` entries unreliably
     every step, and the battle steps only when every live port has the frame.
   - `battle_sim`: a pad per port; a manual OKE reads its owner's port.
   - `battle.c`: in a network battle, fixed 1/30 s steps (PR 2), Battle Speed and the
     START pause / battle menu are off for now; each PC's camera follows its own manual
     OKE if it has one.
   - A desync check (the port's own, section 4): every 30 steps each PC sends
     `battle_hash`; a mismatch ends the battle with a message.
   - End: the result screen, then back to the Test Program on every PC; a player who
     leaves stops getting input (their port is dropped); the host leaving ends Network
     Play as on the Battle screen.
2. **PR 7b**: the network battle's pause and battle menu, as the game does it
   (docs/network-play.md 4.1): START / SELECT set a flag in this PC's pad entries
   (`netlock_local`'s flags), the pause / menu follow this PC's own flag on the frame
   it is stamped for, a frame where any port has a flag passes without a battle step
   (so every PC stops on the same frame), the other players see "Paused" / "Viewing
   the menu." (`CNetBattlePauseInfoWnd`, drawn in `battle_pause.c`), and the menu keeps
   only the display rows (mask 0x107F). The traced time-out window belongs to the
   return after the battle, not the battle, so it isn't part of 7b.

Status of PR 7b (merged, PR 129): two copies in the cloud: the
host's START paused both (the client showed "Paused"), START again went on; the
client's SELECT opened its menu (7 rows) and the host showed "Viewing the menu.",
cross closed it; no desync. ctest netplay_lockstep checks the flags. Windows: not
tested.

Status of PR 7a (merged, PR 128): `netplay_lockstep.c`, the
battle's network branch in `battle.c` (`net_battle_setup`, the step loop waits on
`netlock_ready`), `battle_sim` pads per port, START / SELECT off in a network battle.
Two copies in the cloud fought the same 30 s Test Program battle with the same result
and no desync; both went back to the Test Program; the last other player leaving
mid-battle stopped it with "Disconnected from all players.". Manual OKEs over the
network: not tested in the game (the test save has none). Windows: not tested.

## Plan: Team Formation's Wireless Connection between PCs (Network Play PR 8, 2026-12-12)

The game's old 2-player team swap (CNetModeMngr on `CNet` / `CNetPTP`, trace in
[network-play.md](network-play.md) section 5.1), between PCs on one network.

- `src/game/net/team_swap.c`: the matching room and the link, without screens. Each
  PC on the screen hosts on the game port (or the next free one, so copies on one PC
  can meet) and announces "CHXW" + a random session id + the name on the LAN port; the
  others heard are the room (5 at most). The sender connects to the receiver and sends
  a request; the receiver answers yes / no or refuses (busy, not in its room). Then
  the exchange's packets keep the game's types (1 start, 2 leave, 3 data, 4 finished)
  over the reliable channel. States are numbered as CNet's (1, 5, 6, 7, 8, 10, 0xF,
  0x12) so the screen follows FUN_089d7f8c. Several can run in one process (the ctest).
- `src/game/team_wireless.c`: the screens (matching room FUN_089d9d90, exchange
  FUN_089da3a0 / FUN_089dab9c / FUN_089dc21c) and the dialogs, with the game's texts
  read from the EBOOT; Team Formation's mode 0xD runs it and goes back to the Transfer
  menu when it ends.
- The data is the Team Trade Folder's team file (`team_trade_export`, checked by
  `team_trade_file_check` as checkData FUN_089d6f0c, installed by
  `team_trade_import`), so a team arrives exactly as an imported team file does.
- `ui_ask` gains the no-button dialog (CDialogWnd type 2) for "Please wait" texts.
- Test: `ctest -R team_swap` (three players in one process: room, decline, busy
  refusal, a team-sized packet, finish, leave); two game copies in the cloud with
  screenshots.

## Plan: Matchmaking's Start Match (offline), then in Network Play (2026-12-12)

Start Match is unported: "Start battle?" yes shows message 0x61. The game's pieces
(trace notes: project file `network-play/matchmaking-start-match-notes.md`, to go
into docs/matchmaking.md):

- CMatchMakeFlow (FUN_08947a4c) runs CMatchMakeMngr (the menus, ported), then
  CMatchMakeProgressMngr (FUN_089597cc), then each battle, then the progress screen
  again, until the match is over.
- CMatchMakeProgressMngr: the tournament tree (mode 0) or league table (mode 1) with
  the next pairing ("%s vs. %s Starting the match..." 0xA4-0xA9) and a countdown
  ("Battle will automatically start in %s seconds." 0xB0: 20 s, 5 s by an option);
  circle starts now, cross asks "Stop the match?" (0x5A); when every battle is played,
  "Completed ... Match." (0xAA-0xAC), the ranking window (mode 2) and "Finish?" (0x5B).
- The schedule and the results: CBattleModeScene's matchmake part (DAT_08c8f138,
  FUN_088399d4) with CLeagueGame (FUN_08929500) and CTournamentGame (FUN_08adaa74);
  after each battle (battle kind 3, FUN_0887b758) MATCHMAKE::UpdateResult
  (FUN_0895d4fc) records the result and sets up the next pairing; the teams' battle
  counts and ratings change during the match on kept copies (FUN_08838f64 /
  FUN_08839084, FUN_08839acc: rating +-(20 + sign x floor(|gap| x 0.05)) when the gap is 400 or less).

Steps (each its own PR, tested in the cloud, Windows by the owner):

1. **S1, the schedule**: CTournamentGame / CLeagueGame as plain C (pairings, results,
   finished, ranking) with a ctest that plays whole tournaments and leagues of 2-16
   teams with set results and checks the order against the traced code.
2. **S2, Start Match offline**: the progress screens (tree / table with the next
   pairing, countdown, Stop the match?, Completed, ranking, Finish?), each battle run
   with the card's rules and maps as a CPU-vs-CPU battle (the Test Program's battle
   path), UpdateResult, the card's progress words, and Export Results then working on
   cards finished in the port.
3. **S3, Matchmaking in Network Play**: the host runs it, the others follow (NetUi as
   for the arena), the room's teams as entries (ExtTeamStart + 2), battles through
   PR 7's lockstep.

Status: S1 and S2 done together in one PR (S1 alone changes nothing on screen):
`match_schedule.c`, `match_progress.c`, the screens in `matchmake.c`; the trace is in
docs/matchmaking.md "Start Match". Export Results still needs a rated card made outside
the game (the card's ids); finishing a match in the port doesn't make one.

S3 done (2026-12-12): the owner chose "the room's 2 teams, like the Arena". See
docs/network-play.md section 3.6 for how the host's cards and screen reach the others.

## Plan: the same battle maths on Windows and Linux (README known gap, 2026-12-13)

**The problem.** A network battle only stays in step when every PC computes the same
numbers bit for bit. The owner's lockstep run gave hash `14577d4a90c1e2a2` on Windows and
`46b55ecdae6bc392` on Linux for the same 120 s battle. Both builds use SSE2 (no x87
extra precision), so plain `+ - * /` and `sqrt` already agree: IEEE 754 makes those
exact-rounded everywhere. The difference is the C maths library. `sinf`, `cosf`,
`atan2f`, `expf`, `logf`, `powf` and friends come from glibc on Linux and from the
MinGW/Microsoft runtime on Windows, and the two round the last bit differently now and
then. One different bit in one angle is enough for the battles to drift apart. That is
why the build id carries the platform today: a Windows PC refuses a Linux PC's room.

**The fix.**
1. `src/game/dmath.c`: the port's own versions of the maths functions the game code
   calls (`sinf cosf tanf asinf acosf atanf atan2f expf logf log10f log2f powf hypotf`
   and the double ones it uses). Each is worked out in `double` with only `+ - * /`,
   `sqrt` and exact power-of-two scaling, then rounded to `float`. The same source code
   compiled by the same compiler family (GCC on Linux, MinGW-GCC for Windows) gives the
   same bits. Range reduction by pi/2 in three pieces, short series (sin, cos, atan,
   exp, log) on the reduced range. In `double` the error is far below one `float` step,
   so the results are the correctly rounded ones nearly always, which is what glibc
   gives today: Linux behaviour should not change in practice (the map and battle
   tests check this).
2. `src/game/dmath_force.h`, force-included (`-include`) into every C file of the game
   and the PSP layer, maps the names (`sinf(x)` to `dm_sinf(x)` and so on). No game
   file changes, and code added later is covered too.
3. `-ffp-contract=off`: no fused multiply-add, even if a compiler or CPU flag would
   allow it.
4. The game's text files (OKE scripts, model `.txt`) are read with `sscanf("%f")`.
   The runtimes may round a decimal differently, so those reads use the port's own
   `dm_sscanf` (only `%d`, `%f`, spaces), which turns a decimal into a `float` the
   same way everywhere.
5. Test `dmath_accuracy`: compares every function with the C library over many inputs
   and fails if any result is more than one float step away; prints how many differ.
   Plus all battle/map ctests, and the lockstep hash printed by
   `chexa-battle-lockstep-test`.
6. Only when the owner's Windows hash equals the Linux hash: drop the platform from
   the build id, so Windows and Linux PCs can share a room.

Not in scope: SDL's own `SDL_sinf` etc. (only used by menus and sound), the GPU shaders
(drawing only).

Status 2026-12-13: done on branch `claude/project-thread-s2fc7q-netmath`. Every function
is within one float step of the C library; where they differ, dmath matches the
double-precision reference and the 32-bit glibc `sinf`/`logf` don't. The test
fingerprint is the same across 32/64-bit and optimisation levels. The Linux lockstep hash
moved from `12bf318a6a47efa3` to `fe9aaf70a8d690ff` (same steps and shots). Windows
hash: not tested yet; merge only when it equals Linux's.

## Plan: the lessons' guide marks (README known gap 4, 2026-12-13)

The old notes called the story data's `+0x2B28` an "input lock". Reading its users shows
it locks nothing: it is a guide.

1. `lesson_guide.c` reads the entry (op 0x2D / 0x2E), its (group, item) pair from the
   EBOOT's table, and answers the game's two questions: does this menu item carry the
   arrow (`FUN_0893c16c`), and does this screen show the "go back" mark
   (`FUN_0895ea0c`)?
2. `UiMenuItem.guide` holds the item's menu limit word (+1). `ui_menu_draw` draws the
   arrow where the game's buttons do (CBtnWnd at (+0x83, -0x12), the root buttons at
   (+0xA0, -0xF)), bobbing 15 px to 0 every 0.4 s.
3. Each screen calls `menu_title_guide(screen, arg)` before its title bands; the bands
   then draw the circle button and the U-turn arrow beside the newest band.
4. The battle menu (group 8) needs nothing: the game stores its guide flags but never reads
   them (`FUN_0893a850` has no caller in the battle code; checked 2026-12-13).

## Plan: the game's debug menu (README known gap 4, 2026-12-13)

The root screen (`FUN_088f1d98`) runs the game flow (`FUN_088d2d30`); when that ends it
runs the root test (`FUN_08a60ac8`), which seeds the save and returns a `CDebugMenu`.
The retail game never gets there, so the port opens it with `--debug-menu`.

1. `debug_menu.c` holds the tree: the top menu's 13 items and the SYSTEM, LAND and SOUND
   TEST sub-menus, each name an EBOOT address read at run time. It draws as
   `FUN_088b861c`: black, the game's 8 x 8 debug font (`FUN_08b78250`), names at
   (0x30, 0x10 + 0x14 i), `*` at x 0x10. Up / down wrap, circle opens, cross goes back.
2. `startup.c`'s main loop gets a debug-menu state: ENTRANCE hands over to the normal
   entrance, BATTLE MODE to `battle_mode_start` and back, DESIGN runs OKE Configuration
   inside the menu.
3. Later pull requests, one per tool: the sound tests, BRIEFING, BATTLE SCENE, OKE EDIT,
   DIALOG TEST, NET PLAY TEST, the SYSTEM and LAND tools, and the root test's save seed.

## Plan: the debug menu's ADHOC test over the home network (2026-12-25)

SYSTEM > ADHOC (`FUN_08bbef30`, update `FUN_08bbe9f8`) tests the PSP's ad hoc wireless
library. The owner lifted the offline-only rule for this tool and chose the version
where the buttons really send between copies of the port on the home network.

1. `platform/net/adhoc_lan.c` is a small stand-in for PSP ad hoc: the copies of the port
   that joined the same group name. One UDP port (47102) is shared by every copy on a
   PC (address reuse); each datagram goes to the LAN broadcast address and to
   127.0.0.1, with a 36-byte header ("CHXA", kind, group, sender id and port, receiver
   id and port, a number to drop repeats). Each member has 6 random bytes as its "MAC".
   Presence every second, a member is gone after 3 s. PDP: datagrams to a port, to one
   member or to everyone (FF x 6). Matching hellos: a host repeats its hello every
   interval to listening clients. Built only with ENet (the network build); without it
   joining fails with a reason.
2. `debug_menu.c` runs the tool's state machine as read: the CAdhocctl states (1 out,
   9 / 7 connecting through the PSP's network dialog, 3 / 2 in the group, 8 / 6 leaving),
   the PDP socket on port 0x10 (made once in the group, deleted on leaving with its id
   kept, so later sends fail as on the PSP), triangle send, square read, R host and L
   client matching. The PSP's network dialog is firmware, so the port draws its own box
   for 1 s (cross cancels). Every send, read and hello goes to the log.
3. Tests: `adhoc_lan` (three members in one process) and `debug_menu` (the buttons).
   Windows: two copies on one PC, and if possible two PCs.

## Plan: the debug menu's MSGDIALOG test (2026-12-25)

UTILITY > MSGDIALOG (`FUN_08bc06dc`, update `FUN_08bc0428`) drives the game's utility
dialog manager: an error dialog (0x80110301), then a Yes / No message dialog with
system message 0x79 (table 0x08c8b784, read from the EBOOT); Yes repeats, anything else
ends. The PSP's message dialog is firmware, so `debug_menu.c` draws a plain box of its
own for each (documented as non-native), following the same states. Test: `debug_menu`.

## Plan: the debug menu's BRIEFING (2026-12-25)

BRIEFING (0x08bb47e0, not in the Ghidra export: read from the machine code) sets the save
up like DESIGN with Story Mode values (menu words FUN_0895df38, stock FUN_08918de0, maps
FUN_0882f680, story step 0x55, 32 cards) and runs a CBriefingMngr. The port adds
`savedata_debug_briefing_new` and a `DEBUG_MENU_BRIEFING` result; `startup.c` runs the
port's briefing hub (`battle_mode_start_story`) in the debug menu's Battle Mode state.

## Plan: the debug menu's ADV DEBUG FLAG (2026-12-25)

ADV DEBUG FLAG (0x08bb4dc0 creates a 0x1C object, ctor FUN_0880437c, update FUN_08804c4c;
neither is in the Ghidra export) shows three switch words (globals 0x08c518c0/c4/c8) and
writes system data +0x10 / +0x18 from the first one. The port keeps the words as statics
in `debug_menu.c` (no other reader exists in the EBOOT) and writes the system data with
the new `savedata_set_system_word`. Test: `debug_menu`.

## Plan: the debug menu's NET PLAY TEST (2026-12-25)

NET PLAY TEST (0x08bb4e4c, read from the machine code) makes the same set-up calls as
DESIGN (0x08bb460c), then creates a CNetPlayFlow (FUN_0897b778), the object the title's
Network Play item creates (FUN_088d2d30 mode 5). The flow's update (FUN_0897b8ac) ends
itself at mode 0xB, so the debug menu gets control back. The port returns
`DEBUG_MENU_NET_PLAY`; `startup.c` runs the existing lobby (`netplay_lobby_start` with
the Battle save) and, with `net_from_debug` set, goes back to the debug menu instead of
the title when the lobby or the net battle ends. Test: `debug_menu`.

## Plan: the debug menu's OKE EDIT (2026-12-25)

OKE EDIT (0x08bb44c0) is the developers' OKE editor (okeedit.cpp). It edits the very
body files the game plays from (`okeedit/<body>.txt`, the COkeFile table at 0x08c1a66c
that `oke_script.c` and `okemodel.c` already read), so it works on the retail disc.

How it is built in the game:
- A 0xD0 object (FUN_089eedac, update FUN_089ef198) owns the screen. Its mode (+0x14):
  0 start (opens LOAD), 1 the GLOBAL menu (FUN_089f114c), 2 end, 3 the END question,
  7 ACTION's battle, 0xC the WRITE question, and 4..0xD one child tool each (+0x88 +
  4 mode). The menu cursor (+0x80) starts on LOAD (3).
- A singleton COkeEdit (FUN_089ef0f8, 0xD67A0 bytes, ctor FUN_089f1c84) holds the OKE
  data (+0x74B50, a CBattleOkeSetupBody), the OKE drawn (+0x66600, a CBattleOke), the
  scene, the axis models (common/axis_r/g/b.gmo) and the camera (+0xD6130 target,
  +0xD6140 rotation, +0xD6150 / +0xD6158 distance, start: rotation Y = pi, distance -16).
- START toggles the camera mode (+0xD6124): the tools stop, the camera text shows
  (CAMERA, LR/UD TARGET, ROT, DST); the d-pad turns it, and with square, cross or
  circle held it moves the target or the distance (the texts name the buttons).
- GLOBAL menu items and their tools: ASSEMBLY (FUN_08ba55c8, 0x1850), MOTION (update
  FUN_08bb0c30), ACTION (a CBattleSceneMngr test battle with card 1 as "AYA_00"), LOAD
  (update FUN_08ba3dd0), WRITE (a question, then FUN_0885baa4 writes the text file),
  COLOR (FUN_08ba434c), EQUIPMENT (FUN_08ba48cc), EXT (FUN_08ba4d54), MOTION_TEST
  (FUN_08bb3384), END ("Finish Editor?" question).

Pull requests, one per step, each tested on Windows:
1. The frame: GLOBAL menu, LOAD (37 bodies in two columns, PATTERN, the "Load OKE?"
   question), the OKE drawn in its rest pose with the default colours, the axis on the
   chosen bone, the camera mode and its text, END. The other items say "(not ported
   yet)".
2. COLOR, EQUIPMENT, EXT (small value editors on the loaded OKE). Done in the second
   pull request: EXT's values are kept for steps 5 and 6 (nothing reads them yet).
3. WRITE: the game writes the body text file; the port writes it to a port folder
   (never to the disc), which is a port choice and gets a docs/mod-features page.
   Done in the third pull request: `src/game/oke_data.c` holds the body file whole
   (the game's OKE data, read by FUN_0885bd14 and written by FUN_0885baa4), the file
   goes to `data/okeedit/<name>.txt`, and the debug-menu page documents it. Steps 4
   and 5 edit the same OKE data.
4. ASSEMBLY (bones and parts), in more than one PR if it is large.
5. MOTION and MOTION_TEST (poses and scripts), in three pull requests:
   - 5a. MOTION's editing: poses, the command list, scripts, MARK (FUN_08bb0c30, modes
     0-2 and 4-9), and the pose the OKE is drawn in (see "The pose drawn" below). Done.
   - 5b. MOTION's S PLAY (mode 3, FUN_08badc20): runs the list on the OKE with the
     battle's own script and movement code, with speed, loop and step. With it the
     debug marks the editor turns on: 20 past places of each TIPTOE point
     (FUN_08849924) and the ATTACK trails (FUN_08849dc0). Done, without its sounds.
     It reuses the battle's player (`oke_script.c`) behind a `solo` switch, so battles
     run the code they ran before.
   - 5c. MOTION_TEST (FUN_08bb3384): five scripts, played over one another as a battle
     does it (CBattleOkeAction, FUN_0883ed94 and FUN_08859390). Done, without its sounds.
6. ACTION, after BATTLE SCENE's settings source is found (BATTLE SCENE is parked).

### Step 4 in detail: ASSEMBLY (2026-12-25)

ASSEMBLY (a 0x1850 object, ctor FUN_08ba55c8, update FUN_08bad150 then FUN_08baa3f8)
edits the OKE drawn itself: its bones (COkeObject) and the CBattleOke's lists. Every
frame it shows `BONE`, `BONE N`, `PRIM N`, `TURRET`, `BODY` at the top; with R held,
up / down pick the bone (the axis markers follow it) and left / right switch that
bone's broken look. Its menu (FUN_08ba9c40, 16 names at 0x08c83e24) is ADD, PART,
LINK, POS, BIND, BBOX, TURRET, BODY, WEAPON, ATTACK, TIPTOE, CENTER, SYMMETRY, BROKEN,
SCALE, DEL. Select or cross leave ASSEMBLY and copy the edited bones and lists back
into the OKE data (FUN_0885b670), so WRITE then saves them. There is no cancel.

The port keeps the edits in the OKE data (`oke_data.c`) at once, and after each change
the OKE drawn takes the data's bones (`okemodel_set_bones`) and its skeleton is made
again from the data's text (`oke_scripts_from_text`), instead of editing the drawn
model in place. This gives the same result because the game's model holds the data's
bones from LOAD on, ASSEMBLY can't be left without the copy-back, and nothing reads the
data while it runs. The one place they differ, a weapon's mount bone (the model draws
the weapon's part there and the copy-back saves that part), is copied from the model
into the data when ASSEMBLY starts. What shows on screen and what WRITE saves are the
same as the game's; only the inside differs.

Pull requests:
- 4a. The frame: the top line, bone picking, the broken switch, the menu, leaving
  (back into the OKE data), and the bone tools ADD, PART, LINK, POS, TURRET, BODY,
  BROKEN, DEL (with its question). Done in the fourth pull request (step 4a); the
  other items say "(NOT PORTED YET)" under the menu.
- 4b. BIND (FUN_08ba784c: the turn limits, the three arcs, and its "all 45 degrees"
  question, mode 0x13), and the chosen bone drawn red, which 4a missed (FUN_089ef198
  colours every bone white, then in ASSEMBLY the axis's bone red). BIND's turn of the
  bone on screen came with step 5a.
- 4c. BBOX: the list (mode 6, which also shows every hit box, FUN_0883d348 /
  FUN_0884a000) and the box editor (mode 0xD, FUN_08ba8464). Boxes are common/
  simple.gmo's model 3, a wire cube, in the bone's world matrix moved to the box's
  place and scaled by its size.
- 4d. The other lists with their 3D markers (done; split from 4c to keep it small): TIPTOE
  (list mode 7, editor 0xE FUN_08ba6450), WEAPON (8, 0xF FUN_08ba6a38), ATTACK (9,
  0x10 FUN_08ba5b40).
- 4e. CENTER (mode 10), SYMMETRY (modes 11 / 12), SCALE (mode 0x12). Done: ASSEMBLY is
  complete.

The pose drawn (traced in step 5a): COkeMotion's update (FUN_08a6cd6c) ends with
FUN_08a6b8ac, which lays the "ext pose" (+0x230) over the script's pose by a weight a
bone (+0x13E8), leaving out flagged bones. LOAD starts the motion with pose 0 and the
weights at 0 (FUN_0885b794 -> FUN_08a6bddc). ASSEMBLY's ctor (FUN_08ba55c8) sets a pose
without any turn at the origin and the weights to 1; BIND puts its one turned bone
there; MOTION puts its work pose there every frame. Nothing sets the weights back
before the next LOAD (or S PLAY), so the OKE keeps the last such pose after the tool
ends. Until step 5a the port drew pose 0 in ASSEMBLY, which was wrong.

## Plan: the debug menu's LAND (2026-12-25)

Two tools, one pull request each. Both were read in full in the export before the port
of the first one started; the second gets its own plan section when its turn comes.

1. STAGE GENERATE (`src/game/debug_stagegen.c`): the editor for the numbers that the
   battle's land generator (`terrain.c`) takes. **Done.**
   - The numbers are the 0x140 bytes of a `land/param` file, so the generator got a way
     in with bytes from memory (`terrain_load_params`) and a way to take only the
     lights and the fog again (`terrain_relight`). The pages change those bytes; the
     game does the same.
   - The scene (sky, distant models, land, stage objects) uses the battle's own drawing
     and the battle's tables, so the tool and a battle show the same land for the same
     file. The test compares the two.
   - The Yes / No box that OKE EDIT had is now shared (`debug_ask.c`).
   - Each of the 16 pages is one function that reads the pad and writes its lines, as in
     the game.
2. STAGE OBJECT EDIT (`src/game/debug_stageobj.c`, FUN_08af154c): the editor for the
   stage objects' hit boxes (`.bbx` files). **Done.**
   - Three parts, as in the game: the frame (start, run, end, camera), the windows
     (a stack: one function opens window n on top, one closes the top one) and the scene
     (the object, a grid, three axes, up to 16 boxes for each of three states).
   - The windows use the port's own menu, list and Yes / No drawing, but read the debug
     menu's pad, because the shared windows read the global one and the test drives the
     tool through the debug menu's.
   - Files are read and written here, not through battle.c's `load_bbx`: the tool keeps
     what a battle doesn't need (all four extra words, the broken state's own list).
     Saves go to the port's data folder; battles go on reading the disc only.
   - The test loads every model of every stage and compares saved files with the disc's.

Reading the tool showed two gaps in the battle's own land, left alone here because they
change battles (each gets its own pull request): see
[battle.md](battle.md), "Known land gaps".

## Plan: tanks tilt with the ground, flyers can't stand on it (2026-12-30)

Found while comparing PR 294 with PPSSPP (`docs/battle.md`, "Two gaps these recordings showed").

- `FUN_0884df08` keeps a body's turn as a quaternion. Each frame it turns the body by the shortest way so that
  its up axis meets `FUN_08840130`'s direction: straight up, or for a tank on the ground the plane through three of
  its four foot points. The foot points are this frame's pose on the last frame's place.
- Port: the battle keeps `heading` (the front's direction across the ground, as the game's own readers take
  it) and `OkeMotion.tilt` (the level part of the up axis). The two give the whole turn. With tilt 0 every
  sum stays as it was, so walkers, hovers and flyers don't change.
- One function gives the body's three axes. Everything that turned a point by the heading alone uses it: hit
  boxes, muzzle, sight, gun aiming, sectors, pushes and turns of the scripts, the brake, the ragdoll's start, the model.
- A flyer touches the ground with the bottom of its outline box and loses 80 hit points in each frame on the ground.
- Tests: `battle_tank_tilt`, `battle_flyer_ground`. Then the PPSSPP recordings of PR 294 again, and new ones of moving tanks.

### World heights and falls on slopes (2026-12-30)

- An effect's height is over the ground under the effect, an OKE's points are over the ground under the OKE. `add_fx_on`
  changes one into the other. Swings are kept in world heights.
- The bump sound plays at the start of the frame after the touch, as in the game.
- Falls on slopes: put PPSSPP's random start (speed and spin) into the port's ragdoll, then compare the whole fall. The body shows the ragdoll
  only from its first step.
- Tests: `battle_world_heights`, `battle_ragdoll`.

### Mines that turn (2026-12-30)

- A mine keeps its three axes (`Shot.mine_ax`). It starts unturned; landing, lying and rolling change it. The box for hits, the
  bounds for the first check and the drawing all read these axes.
- A mine's place is its model's zero point, so on the ground it stands as high as its model reaches below that.
- Test: `battle_mine_turn`. Then PPSSPP recordings of each mine's matrix on slopes, for a roller, a pop-up and a firing mine.
- The recordings showed two aiming faults of leaning tanks, so two more rules went in. A mount's pitch is worked out about the world's up
  axis. The ground outside the field comes from the map's `_distant.dlg` heights (`struct Terrain`'s `far` grid): the battle asks
  `terrain_ground`, the drawing keeps `terrain_height`, and bullets ask `Battle.land`, the field alone. Tests: `battle_lean_aim`, `battle_land_round`.

### Robots that leave the map (2026-12-31)

Without a barricade a robot can walk off the battlefield. The game gives it a time limit (1 second unless set) and then takes it out of the battle:
it is neither destroyed nor in play. The port had no such state and stopped robots at the edge. Now each robot has an `escaped` mark beside
`wrecked`, and every rule that asks "is it still fighting" uses one function, `oke_alive`. The limit travels with the battle's setup, so replays and Network
Play use the same one. Details in [battle.md](battle.md), "Leaving the map".

### The number windows (2026-12-31)

The game has one class for "pick a number", `CNumListWnd`. The port had three copies of its drawing and a stand-in for its keys. `num_wnd.c` is one small module with
the keys, the layout and the drawing; the Test Program and Matchmaking open it with a range, a step, a place and a label, and keep or drop the number themselves.
In Network Play only the host has keys: the clients open the same window and get the number with the rest of the screen's state. The ammo prompt (`oke_menu.c`) and the
chip values (`oke_param.c`) still draw their own copy; moving them over is a tidy-up, not a fault.

## Plan: the weapons measured against PPSSPP (branch `claude/project-thread-s2fc7q-weapon-compare`, 2026-12-27)

The weapons' looks were compared by eye (gap 2), their numbers mostly weren't. So each of
the 59 weapons gets one short battle, the same in PPSSPP and in the port:

1. A test OKE fires 1, 3 and 2 rounds by its own program at an OKE 80 units away. Knock Down
   and the part damages are off, so the target stays where it is. Ground mines get an enemy
   that walks up to them, aerial mines a flyer, bombs are dropped by a flyer.
2. Both sides log each 30 Hz frame: ammunition, heat, energy, the target's HP and heat, the
   oldest bullet's place and speed; and every sound and effect the battle starts, by number.
3. Each difference is looked up in the game's code before anything is changed. What depends
   on random numbers (pellets, bomblets, jitter) is compared by its range, not by one run.

Not covered: how a sound is heard (loudness, side), other bodies, knock-downs.

Part 1 (20 weapons) is done: [battle.md](battle.md), "Weapons compared with PPSSPP". Two things
it settled for the design. Every push (hit, contact, wall) goes into `OkeMotion.knock`, one
acceleration for the next physics step, never straight into the speed. And the effects that only
show a body's state (`body_effects`) draw their own random numbers (`Battle.fx_rng`), so they
can't change who wins.

Part 2 (the other 39) is done too. It added one thing to a bullet: which way it points
(`Shot.nose`) is kept apart from which way it flies, as in the game.

## How the battle's sounds play (2026-12-27)

The battle rules never play anything. They report "sound N at this place, made by this OKE"
(`Battle.sound`), and answer "does this engine run, and how high?" (`oke_engine_sound`).
`battle.c` hands that to `sound.c`, which keeps every battle sound's volume and side up to
date for the camera each frame, as the game does. So the rules stay the same on both PCs of a
network battle, and tests can count sounds without a sound card. Details:
[battle.md](battle.md), "Battle sounds".

The story scenes use the same `sound.c`. Its rule there: only `sound_se_loop` lets an effect
repeat (the scenes' background sounds), because something must be known to stop it; `sound_se`
always plays once.

## Effects that follow a body (2026-12-27)

Thrusters aren't effects in the library's list. The battle rules only keep how bright each flame
is (`Oke.thrust`), from the pushes that ran, and `battle.c` draws the flames at the body's bones
each frame. The dust clouds do go through the list (`Battle.fx`), like every other effect. Both
take nothing from the battle's random numbers. Details: [battle.md](battle.md), "Thrusters and
dust".

## How a battle frame decides (2026-12-26)

Each 30 Hz frame runs in the game's order: every OKE's sight, then the two watches (has the
Move covered its distance, has the Rotate covered its angle) and the chips, then the motion
scripts, the physics and the shots. An action chip only starts a motion script; everything
that asks "what is this OKE doing?" (waiting chips, Action Assessment, the HUD) reads it
from the script that plays, so there is no second record that could disagree. Details:
[battle.md](battle.md), "Orders and the body's scripts".

## How the chips see the battle (2026-12-27)

A chip never looks at the screen: it asks its OKE a question or gives it an order. Three
rules keep the answers the game's:

1. All range chips use one place test (`in_frame_range` in `battle_sim.c`), and a "frame"
   (a place, a front and a right-hand side) says whose eyes it looks through: the OKE's, the
   target's or a turret's. So a fix to the range counts for every chip.
2. All "at least / at most / equal" chips share one comparison (`compare`, the game's
   `FUN_08a184f0`), and count or measure first.
3. All fire chips share one list of reasons to refuse (`fire_refusal`).

The Alert chip is the only one that shows something. The battle rules keep what runs and for
how long (`Oke.alert_*`); `battle_alert.c` turns it into beeps and `battle.c` draws it, so the
rules stay the same on both sides of a network battle whoever is watching. Details:
[battle.md](battle.md), "Ranges, scans and aiming chips".

A menu's `active` flag (`UiMenu`) means "this menu has the keys". Screens set it every frame;
the chosen button breathes only while it is set. A window drawn over a menu must clear it.

All other cursors breathe on the same curve. One helper keeps them, told apart by an address,
so a screen only says "draw my cursor here, and I do or don't have the keys":
`ui_cursor_frame` for a picture frame (tinted grey), `ui_cursor_bar` for a bar (its alpha). It
starts a cursor again when it wasn't drawn the frame before, as the game starts it when it
makes the window. `ui_clock_step` in the main loop gives it the frame's time. Questions and the
script window's page mark run from their own time with `ui_breath_at`.

## Tests

The tests are small programs in `tests/`, registered with CTest in `CMakeLists.txt`.
They need the game files; without them they print SKIP and exit with 77, which CTest
counts as skipped, not failed.

```sh
cmake --preset m32 && cmake --build --preset m32
ctest --test-dir build/pc-m32                # all of them
ctest --test-dir build/pc-m32 -R battle      # just the battle tests
```

Some examples: `io_disc` (the file layer), `gu_render` (renderer pixels),
`pgchip_all_records` (every shipped OKE program steps without errors),
`battle_presets` and the other `battle_*` tests (headless battles), `savedata_roundtrip`,
`story_steps`, `startup_path`. Each fix should come with a test; see `AGENTS.md`.

## The 32-bit build and Windows

- The build is 32-bit (`-m32`) on purpose: pointers and `long` are 4 bytes, as on
  the PSP, so the game's data structures keep their layout. `tools/setup_pc_deps.sh`
  puts the 32-bit libraries in `.deps/` without root.
- The Windows build is cross-compiled from Linux/WSL with MinGW-w64 by
  `tools/build_windows.sh`, into `dist/CarnageHeartEXA/` (the exe, the SDL3 and
  FFmpeg DLLs, `run.bat`). See [windows.md](windows.md).
- Wine runs the Windows build on Linux for quick checks, but it is not proof: Windows
  behaviour is confirmed only by the owner on real Windows.

## Other docs

[startup.md](startup.md), [graphics.md](graphics.md), [screens.md](screens.md),
[battle.md](battle.md), [story.md](story.md), [program-format.md](program-format.md),
[controls.md](controls.md), [windows.md](windows.md), [imports.md](imports.md),
[network-play.md](network-play.md).
