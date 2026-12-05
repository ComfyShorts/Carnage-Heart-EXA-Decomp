
# <p align="center"><img width="1529" height="726" alt="ch exa 2" src="https://github.com/user-attachments/assets/b9eced16-cdf9-4985-ae99-42e6ce8f138d" /></p>


This is a work-in-progress non-matching decompilation of Carnage Heart EXA (Sony PSP [NPUH10188]) into a native application for Windows, built from your own copy of the game. You need your own dump; nothing from
`iso/` or `orig/` is committed.

## Setup

Requirements: Python 3 with venv, GNU binutils for `mipsel-linux-gnu` (Debian/Ubuntu:
`python3-venv binutils-mipsel-linux-gnu`).

1. Put the decrypted EBOOT at `orig/EBOOT.elf` (SHA1 `8c0eeaf5ce4fe43bbfd8ee7ef1a6bf47ac5fda38`).
2. Run:

```sh
make setup   # .venv + splat64
make split   # splat -> asm/, assets/, eboot.ld (multiple passes, see below)
make check   # assemble + link + objcopy, compare SHA1 against orig/EBOOT.elf
```

## How the split works

- `config/eboot.yaml` covers the whole ELF file (header, both LOAD segments, padding,
  relocation tables and section headers), so `make check` is a byte-for-byte comparison
  of the full file.
- The EBOOT is a relocatable PRX linked at base 0, so spimdisasm reads lots of small
  integers as pointers. `tools/gen_reloc_overrides.py` checks every symbol reference
  against the PRX relocation table. Unrelocated references are written as constants
  (`config/reloc_addrs_auto.txt`) and their addresses are banned as symbols
  (`config/reloc_addrs_auto_ignore.txt`). `make split` repeats this until no new
  overrides appear. These two files contain values taken from the game, so they are
  generated locally and never committed. Put hand-written overrides in `config/reloc_addrs.txt`.
- `tools/asm_fixups.py` runs on each `.s` before `as`. It handles what GNU as can't take
  as-is: VFPU instructions (emitted as `.word`), little-endian NaN doubles, and
  Shift-JIS strings (emitted as raw bytes).
- `config/symbol_addrs.txt` names the 299 import stubs. See `docs/imports.md`.

## PC port (work in progress)

A native build that runs decompiled game code against a PSP shim on SDL3. Nothing from the
game is included. It reads the game's files from your own dump at runtime. With
`--startup` it runs the game's own start-up code (entry point, C runtime start-up, `main`,
`CApplication::Init`) and the graphics side of its main loop, drawing through a
software GE renderer, up to the title screen and its Story Mode / Battle Mode menu.
Battle Mode leads to the game's Battle Mode screens (OKE Configuration, Team
Formation, the Shop, the Test Program, the Battle Arena, Matchmaking's menus, cards and settings, see `docs/matchmaking.md`; checked in cloud screenshots, not tested on Windows, its matches don't run yet) and a battle between teams of up to three robots running
their chip programs. In a battle, START pauses and SELECT opens the battle menu (display
options and Battle Speed: Fast / Normal / Slow / Frame; checked in the cloud, not
tested on Windows). After a battle, triangle on the
result screen opens the Replay Menu: Start Replay plays the battle again and Save
Replay Data keeps it as a file, which the System Menu's Replay > Play Replay plays
later, with the game's result panels and folder wheel (checked in the cloud, not
tested on Windows). Replays film themselves with the game's automatic replay camera,
and the Replay Menu's Replay Camera opens the camera editor with its preview (checked in the cloud, not tested on Windows; a replay only plays the same on
the port build that made it). System Menu > Replay > Convert to Low / S. / H. Res. turns a saved replay into a .avi movie with sound (checked in the cloud, not tested on Windows). The menu's Camera Mode works:
Active (TV-style cuts), Tracking (behind the watched OKE, the pad orbits and zooms) and
Manual (a free camera); checked in the cloud, not tested on Windows. A battle where you
drive an OKE keeps the older chase view. The battle HUD now has the game's program log (the last chips run), weapon window (icons and ammunition), status labels, the OKE's name, member tab and team marks, the action text and the speed; the desert's ground uses the game's three blended ground tiles, its rock pillars and boulders stand where the game's generator scatters them (also as yellow dots on the radar), the built maps (Mass Driver, Waste Disposal Site and others) get the game's floor painter's roads, panels and slope tiles and their towers, tanks and crates, and the stage's fog fades the distant hills (all checked in cloud screenshots, not tested on Windows; the rocks don't block movement or shots yet, and the desert's distant mountains are still lower than in PPSSPP). See `docs/startup.md`, `docs/graphics.md`,
`docs/screens.md` and `docs/battle.md`. Software Setup's chip grid has zoom levels the
game doesn't (SELECT: 100 %, 75 %, 50 %, 33 %, Fit), to see a whole program at once
(tested in the cloud build only; not tested on Windows yet). The chips show the game's
small labels ("W1 10", "ON", counter names, ...) and the help line describes the chip
under the cursor from its settings, as the game does (checked against PPSSPP shots in
the cloud; not tested on Windows), now with the scan range pictures ("100M 0M") and the direction / elevation dials. The OKE model shows the weapons that are fitted (the gun changes with the weapon in each slot, as in PPSSPP; checked in cloud screenshots, not tested on Windows). Move Reticle's Specify Direction and Specify Elevation, and every chip's Specify Range (polar and cartesian), are the game's full-screen 3D views (compass, arrow, the card's OKE; checked in cloud screenshots against PPSSPP, not tested on Windows; the stick doesn't rotate the camera yet). OKE Configuration's Snapshot is in: the stick, d-pad and L / R frame the card's icon picture, triangle changes its background grey, square resets, circle keeps it and retakes the picture (checked in cloud screenshots against the owner's PPSSPP shots; not tested on Windows). OKE Configuration's
parts lists show the numbers with the game's digit pictures and units (kg, P, GJ), and
the Body list's close-up uses the game's camera (both checked against a PPSSPP
screenshot in the cloud; not tested on Windows). Each OKE card's picture is taken
as the game takes it, when you leave Hardware Setup, Customization or Emblems (checked
in the cloud against the game's own stored pictures; not tested on Windows). OKE Customization's Polish now shines on the model as in the game (the paint's specular highlight, none at level 1, brightest at level 5), and the Polish window has the game's red marker box sliding between levels and the "Lv" number pictures (checked in cloud screenshots against PPSSPP, not tested on Windows). In battle the OKEs are now lit by each map's own ambient and lights, so the polish shines there too and the ground is shaded the same way (checked in cloud screenshots; not tested on Windows). The lists also show each part's icon,
the game's dark cursor bar, and names coloured by the weight the OKE would have with
that part (green under 70 % of the payload, dark grey to 100 %, orange, red; cloud
screenshots only, not tested on Windows). **F1** (or
START + SELECT together on the gamepad) opens the port's own settings menu over the game, drawn
with Dear ImGui: fullscreen (also F11), picture filter, fit to window, vsync, an FPS
counter, renderer, drawing threads, window size, folders and the port's optional
features, saved in `settings.ini` (see `docs/mod-features/settings-overlay.md`; built
and tested in the cloud on Linux, the Windows exe compiles, not tested on Windows).
The menu also pauses the game while it's open (can be turned off), rebinds the
keyboard and gamepad (saved to `controls.ini`), sets master / music / effects volume
and mute, the picture's aspect ratio, and the texture options: forced texture
filtering, trilinear filtering and the PSP's dithering (tested in the cloud on test
drawings and the menu's own tests; dithering confirmed in the game on Windows).
Off by default: an internal resolution of 2x-4x and supersampling anti-aliasing
(the game's own 480 x 272 picture is still drawn alongside, unchanged; costs a lot of
CPU) and anisotropic filtering (tested in the cloud on test drawings; not tested with
the game or on Windows). A GPU renderer is in development (settings menu > Drawing >
GPU, off by default): the graphics card (Vulkan) shows the picture and draws the game's
untextured primitives alongside the CPU; textures come next, so game screens are still
shown from the CPU's picture (step 2 tested in the cloud with Mesa's lavapipe; not
tested on Windows).
The port is a portable install: settings, controls and saves go in `data/` next to the
executable, so the whole folder can live on a USB drive
(`docs/mod-features/portable-install.md`; not tested on Windows).
Without `--startup`, it opens a window and runs an empty frame loop. The chip interpreter and pack reader
in `src/game/` are exercised by the tests.

| Path | Contents |
|---|---|
| `src/game/` | hand-written game C: start-up path (`startup.c`), CRender frame loop (`render.c`), the title screens (`entrance.c`), Battle Mode (`battle.c`, `battle_menu.c`, `battle_pause.c` (the battle menu, pause and speed), `oke_menu.c` with `oke_parts.c`, `team_menu.c`, `battle_sim.c`), GIM textures and sprites (`picture.c`), bitmap text (`font.c`), pad (`pad.c`), strings read from your EBOOT (`gamedata.c`), the game's file layer and file sets (`fileio.c`), heap allocator stand-in (`heap.c`), chip program interpreter (`pgchip.c`), the counter chips' arithmetic (`pgcounter.c`), robot record layout (`okedb.h`), pack index and ARZ reader (`packfile.c`, `lz.c`) |
| `src/platform/` | PSP shim: one file per subsystem (`files`, `input`, `threads`, `graphics`, `audio`, `video`, `net`, `system`) with a stub for each of the 299 imports in `docs/imports.md`, the implemented kernel imports (`kernel.c`), libgu (`gu.c`), the GE interpreter and software renderer (`ge.c`), the display (`display.c`), plus the SDL3 window layer |
| `src/overlay/` | the port's F1 settings menu (C++ with Dear ImGui, downloaded into `.deps/` by `cmake/imgui.cmake`; not game code) |
| `src/pc/` | entry point |
| `tests/` | `chexa-io-test` (file shim), `chexa-gu-test` (renderer pixels), `chexa-pgchip-test` (loads robot records from the pack and steps them) and `chexa-battle-test` (headless battles between preset designs) and `chexa-oke-parts-test` (OKE Configuration's hardware rules against the preset designs) and `chexa-counter-test` (the counter chips; needs no game files) and `chexa-chip-judge-test` (the target judges and the other late chips; needs no game files) and `chexa-hud-test` (the battle radar's zoom rules; needs no game files) and `chexa-battle-speed-test` (battle speed steps and the battle menu's rows) and `chexa-key-guide-test` (the button guide's layout; needs no game files) and `chexa-snapshot-cam-test` (Snapshot's camera controls; needs no game files) |

The default build is 32-bit (`-m32`) so pointers and `long` are 4 bytes and decompiled
structs keep their PSP layout. It is optimized (`-O2 -g`, SSE2 floating point) and runs at the
PSP's 60 frames a second; see "Performance" in `docs/graphics.md`.

```sh
tools/setup_pc_deps.sh                         # no root: multilib sysroot + 32-bit SDL3 in .deps/
cmake --preset m32 && cmake --build --preset m32   # optimized (RelWithDebInfo); m32-debug for -O0
build/pc-m32/chexa-pc --disc /path/to/disc     # also --ms DIR, --saves DIR, --frames N, --scale N
build/pc-m32/chexa-pc --controls               # keyboard and gamepad controls (docs/controls.md)
build/pc-m32/chexa-pc --disc /path/to/disc --startup --perf   # log frame time and where it goes
build/pc-m32/chexa-pc --disc /path/to/disc --startup --debug-actions   # per battle frame: chip -> action -> motion script; per attack frame: distance, height (docs/battle.md)
build/pc-m32/chexa-pc --disc /path/to/disc --startup   # run the game's start-up path (--trace: log every import call)
build/pc-m32/chexa-pc --disc /path/to/disc --startup --gu-trace 3 --screenshot   # sceGu calls of 3 frames, first frame to orig/
build/pc-m32/chexa-pc --disc /path/to/disc --startup --shot 60 orig/title.png --press 70 circle --shot 100 orig/menu.png
build/pc-m32/chexa-pc --disc /path/to/disc --startup --stick 200 40 255 128   # hold the analog stick right for 40 frames from frame 200
CHEXA_DISC=/path/to/disc ctest --test-dir build/pc-m32
```

A native Windows build (`chexa-pc.exe` with its SDL3 and FFmpeg DLLs, run by double-click
or from PowerShell) is cross-compiled with MinGW-w64 by `tools/build_windows.sh` into
`dist/`; see `docs/windows.md`. `tools/deploy_windows.sh [DEST]` builds it and copies it to
`C:\chexa-pc-windows` (default `/mnt/c/chexa-pc-windows`), keeping what's already there.

`--disc` takes the extracted disc root (the folder holding `PSP_GAME/`) or its
`PSP_GAME/USRDIR` folder, and serves it read-only as `disc0:`, where the game looks for
`disc0:/PSP_GAME/USRDIR/...`. Lookups are case-insensitive like the UMD. `--ms` serves a
writable folder as the memory stick (`ms0:`). Without it the game is told no memory
stick is inserted. Save data (`sceUtilitySavedata*`) goes in the folder given with
`--saves DIR`, default `data/saves` next to the executable (the portable install; `build/` is gitignored), one directory per save as on a memory
stick; `--make-test-save` writes a Battle Data save holding twelve of the shipped preset
OKEs, two teams of them and 5000 Victory Points for the Shop (see "Save data" and
"Shop" in `docs/screens.md`). The file and UMD imports are implemented (sync and async open, read,
write, seek, close, directory listing, stat, mkdir, rename). The tests skip themselves
(exit 77) when the game files aren't found; they default to `$CHEXA_DISC`, then
`/mnt/c/psp/chexa`.

Needs `cmake`, `ninja-build` and `build-essential` (g++ for the F1 settings menu; the
first configure downloads Dear ImGui into `.deps/`, and without g++ or a network the
port builds without the menu). `setup_pc_deps.sh` fetches Ubuntu's
multilib and 32-bit X11 packages with `apt-get download` and unpacks them into `.deps/`, so
`gcc-multilib` isn't required. Installing these system-wide works too:
`gcc-multilib libx11-6:i386 libxext6:i386 libxrandr2:i386 libxcursor1:i386 libxi6:i386`
(after `dpkg --add-architecture i386`). For OpenGL rendering, add `libgl1:i386`;
without it SDL uses its software renderer.

Sound goes through PulseAudio, which WSLg provides (`/mnt/wslg/PulseServer`). The setup
script builds SDL3 with its PulseAudio driver and fetches the 32-bit `libpulse0`, its
libraries and `pkgconf` into `.deps`, without root; on an existing `.deps`, run
`tools/setup_pc_deps.sh --pulseaudio-only` and rebuild. At start-up the port logs the
SDL audio driver and device it opened (`[audio] driver "pulseaudio"`, `playback on "RDP
Sink"`). `--audio-driver NAME` picks one (`pulseaudio`, `dummy`...), and `--tone` plays
a one-second 440 Hz tone and exits, as a check.

Sound plays through SDL3 audio (see above): the menus' cursor, decide, cancel, OK and error sounds,
the battle's gun reports, launches and hits, and the music (the title's, Battle Mode's
menu, Software Setup's and battle play lists from the save, chosen with the System
Menu's Customize Music); `--mute` turns the output off. The music is
ATRAC3plus, decoded by the system libavcodec (FFmpeg, LGPL-2.1-or-later), linked
dynamically: `tools/setup_pc_deps.sh --libavcodec` fetches the 32-bit one into `.deps`
(`--libavcodec-only` for just that step). Without it the port builds with effects only.
See "Sound" and "Music" in `docs/screens.md` and "Battle sounds" in `docs/battle.md`.

Before the title the opening movie (`movie/che_op.pmf`, H.264 video and ATRAC3plus
sound) plays through the `sceMpeg` imports on the same libavcodec; any button stops it,
as on the PSP, and `--skip-movie` leaves it out. Without libavcodec it is skipped. See
"Opening movie" in `docs/screens.md`.

Every import logs its first call, implemented or not, with arguments and result for the
implemented ones (`--trace` or `PSP_SHIM_LOG=all` logs every call). At exit a summary
lists every import called, in first-call order, marking the ones that are still stubs.
Stubs are declared `int32_t name(void)` until each import gets its real signature.
`tools/gen_shim_stubs.py` generated them once; edit the files directly from now on.
