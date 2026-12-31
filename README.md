# <p align="center">Carnage Heart EXA: Decompilation and Native PC Port</p>

# <p align="center"><img width="1529" height="726" alt="ch exa 2" src="https://github.com/user-attachments/assets/b9eced16-cdf9-4985-ae99-42e6ce8f138d" /></p>

A work-in-progress, non-matching decompilation of **Carnage Heart EXA** (Sony PSP, `NPUH10188`)
and a native Windows/Linux port built from it. The repository has two parts:

- **The port** (`src/`, `tests/`): hand-written C that runs the game's logic on top of a PSP
  shim built on SDL3. This is where most of the work happens.
- **The decompilation setup** (`config/`, `tools/`, `Makefile`): splits the game's `EBOOT.elf`
  into assembly with [splat](https://github.com/ethteck/splat) and checks that it rebuilds
  byte for byte.

> **No game files are included.** You need your own legal copy of the game. Nothing from
> `iso/`, `orig/`, `asm/` or `assets/` is ever committed, and the game's text is read from your
> EBOOT at run time. This project is not affiliated with or endorsed by the game's developer,
> its publisher or Sony. All trademarks belong to their owners.

## What you need

- Your own Carnage Heart EXA UMD (North America, `NPUH-10188`), dumped as an ISO.
- The decrypted EBOOT that PPSSPP writes with Settings > Tools > Developer tools >
  "Dump decrypted EBOOT.BIN on game boot". The disc's own `EBOOT.BIN` is encrypted and the
  port has no decryption code, so it needs that dump.

On the first start the port asks for both and sets up its game files in `data/game`
([docs/mod-features/rom-setup.md](docs/mod-features/rom-setup.md); tested by the owner on
Windows). You can also use an extracted disc folder (the one that contains `PSP_GAME/`) with
`--disc DIR` and the decrypted EBOOT at `orig/EBOOT.elf`, or pass `--elf FILE`.

## Build and run

**Linux or WSL2 (Ubuntu):**

```sh
tools/setup_pc_deps.sh                              # once: 32-bit SDL3 and libraries into .deps/, no root
cmake --preset m32 && cmake --build --preset m32    # optimized build (m32-debug for -O0)
build/pc-m32/chexa-pc --disc /path/to/disc --startup
```

**Windows** (built from WSL, then copied to Windows):

```sh
tools/build_windows.sh && tools/deploy_windows.sh
```

Then double-click `CarnageHeartEXA-PC.exe` (or `run.bat`, which keeps a console window). See
[docs/windows.md](docs/windows.md).

Useful options: `--controls` prints the keyboard and gamepad controls, `--perf` logs where
frame time goes, `--ms DIR` mounts a folder as the memory stick, `--saves DIR` sets where saves
go (default `data/saves` next to the program). `--disc` takes the disc root or its
`PSP_GAME/USRDIR` folder. Every option is in
[docs/mod-features/command-line-options.md](docs/mod-features/command-line-options.md).

Controls are on the keyboard, the mouse and any gamepad; **F1** opens the port's settings
menu. See [docs/controls.md](docs/controls.md).

## Current state

The port runs the whole game from the start-up code through Battle Mode, Story Mode,
Matchmaking and Network Play. The decompilation is non-matching (C that behaves like the
game, not byte-identical), and most of the game's code is still only assembly.

**How to read the tables.** Most features were checked in cloud (Linux) builds and against
the owner's PPSSPP screenshots. The Windows column says:

- **Owner tested**: the owner ran it on real Windows and reported it working.
- **Used by the owner on Windows**: everyday parts the owner runs every time they test,
  without a separate written result.
- **Not reported**: merged, but no Windows result was written down.
- **Not tested**: known not to have been tried on Windows.

"Not compared with PPSSPP" means it follows the game's code but nobody has checked it
against the real game frame by frame.

### Menus and screens

| Feature | State | Windows | Details |
|---|---|---|---|
| Start-up, opening movie, title, Battle Mode menus | Works | Used by the owner on Windows | [startup.md](docs/startup.md), [screens.md](docs/screens.md) |
| First-start setup from your ISO + PPSSPP's EBOOT dump | Works | Owner tested | [rom-setup.md](docs/mod-features/rom-setup.md) |
| Team Formation, Shop (locked by default, as in the game), System Menu (Sound Levels, Load Game, Replay, Customize Music) | Works | Not reported | [screens.md](docs/screens.md) |
| Team rule check (weight, one manual OKE, overload, trimming broken teams) | Works in the cloud | Not reported (the missing check was found on Windows) | [team-rules.md](docs/team-rules.md) |
| Test Program, Damage Settings, Conditions, Battle Arena | Works | Not reported | [screens.md](docs/screens.md) |

### OKE Configuration

| Feature | State | Windows | Details |
|---|---|---|---|
| Hardware, parts lists with the spinning part window, Customization (paint, emblems), Notes, Snapshot | Works | Not reported | [screens.md](docs/screens.md) |
| Weapon shapes on the OKE follow the fitted weapons; polish shine | Works | Not reported | [screens.md](docs/screens.md) |
| Every OKE wearing every body's Paint Pattern 4 (port option, off by default) | Works in the cloud | Not reported; not tried in battle | [all-paint-patterns.md](docs/mod-features/all-paint-patterns.md) |

### Chip editor (Software Setup)

| Feature | State | Windows | Details |
|---|---|---|---|
| Edit Chips: placing and setting every chip, value windows, Pull / Drag, Move Reticle, Start Test Program, Example Solution | Works | Not reported | [screens.md](docs/screens.md) |
| The weapon list panel when you pick a weapon (e.g. Start Reticle) | Works in the cloud, matches a PPSSPP shot | Not reported | [screens.md](docs/screens.md) |
| Chip grid zoom, Chip Grid Library, mini-map drag (port additions) | Works | Not reported | [mod-features/](docs/mod-features/README.md) |
| Number pad, flipping / turning pasted blocks | Not done | | |

### Battle

| Feature | State | Windows | Details |
|---|---|---|---|
| The chip interpreter (all 53 chip types) | Works | Not reported | [program-format.md](docs/program-format.md), [coverage.md](docs/coverage.md) |
| What the chips make the robot do | Works in the cloud: the chips follow the game's code; 12 more compared with PPSSPP on 2026-12-27, some still aren't | Scripted battles (1v1, 3v3) and 64 battle tests pass, not played by hand | [coverage.md](docs/coverage.md) |
| Walking, turning, jumping, guard, special moves, attack lunge, move speed | Works in the cloud; nine test runs match PPSSPP on every frame (guard damage not compared) | Lunge: owner tested vs PPSSPP | [battle.md](docs/battle.md) |
| JUMP chip (the body's jump script; no new orders while in the air) | Works | Owner tested: "about the same" as PPSSPP | [coverage.md](docs/coverage.md) |
| Weapons: shots from the muzzle, launchers' lob and gravity, missiles and homing, Odin / missile-pod split, Napalm Rain fire, mines, Jamming Fog, railgun ground shock | Works in the cloud | Not reported; not compared with PPSSPP | [battle-coverage.md](docs/battle-coverage.md) |
| Flying and hovering bodies hold their height, Set Flying Altitude changes a flyer's height; option parts (energy tank, acceleration, rapid fire, self-repair, cooling, Interference) | Works in the cloud | Set Flying Altitude: owner tested on Windows, H:60M the same as PPSSPP (PR 144). The rest: not reported | [battle-coverage.md](docs/battle-coverage.md) |
| Energy (fuel) spent and recharged; an OKE at 0 stands still | Works | Owner tested: drain rates checked against PPSSPP | [battle.md](docs/battle.md) |
| OKE shadows (the game's soft spot on the ground under each OKE) | Works | Owner saw them on Windows (PR 145); the PPSSPP shot (grass map) was too dark to compare size and strength | [battle.md](docs/battle.md) |
| Maps: hills, rocks and buildings laid out as the game does (new random layout each free battle); barricade walls; without them a robot that leaves the map for over 1 second is out of the battle (ESCAPE, equal to PPSSPP in eight battles) | Works | Not reported | [battle.md](docs/battle.md) |
| Breakable scenery (Obst. Dam.), OKEs bumping into it, flying debris | Works in the cloud | Not reported | [battle.md](docs/battle.md) |
| HUD, lock-on reticle, camera modes, battle menu, pause, Battle Speed, the OKE leaning into its aim | Works | Not reported | [battle.md](docs/battle.md) |

### Story Mode

| Feature | State | Windows | Details |
|---|---|---|---|
| Story Mode's 85 steps, lessons, Mission screen | Works in the cloud: every step starts, every mission is won and moves the story on, the ending plays (scripted run, 2026-12-13); later lessons not played to the end | Not reported | [story.md](docs/story.md) |

### Matchmaking

| Feature | State | Windows | Details |
|---|---|---|---|
| Match cards, rules, entries (checked against the card's rules) | Works | Not reported | [matchmaking.md](docs/matchmaking.md) |
| Start Match: tournament and league battles, progress screens, ratings, Ranking | Works in the cloud; Ranking matches a PPSSPP shot | Not reported | [matchmaking.md](docs/matchmaking.md) |
| Transfer Match Data (Import / Export / Export Results as `.CHE` files) | Works | Owner tested | [matchmaking.md](docs/matchmaking.md) |

### Replays

| Feature | State | Windows | Details |
|---|---|---|---|
| Play, save and load replays, the Replay Camera editor, Convert to `.avi` | Works | Not reported | [battle.md](docs/battle.md), [movie-folder.md](docs/mod-features/movie-folder.md) |

### Network Play between PCs

The game's own ad hoc play, carried over UDP between PCs (the owner approved this; no
servers, no accounts). How to use it: [network-play-pc.md](docs/mod-features/network-play-pc.md).
How the game does it: [network-play.md](docs/network-play.md).

| Feature | State | Windows | Details |
|---|---|---|---|
| Connection layer and F1 > Settings > Network (name, ports, connection check) | Works | Owner tested (two copies connected) | |
| The game's network layer (rooms, joining, messages) | Works | Owner tested | |
| Network Play lobby, Team Recruitment and Member Recruitment rooms | Works in the cloud | Not reported | |
| After the room: Battle screen, Test Program, Battle Arena, network battles (input lockstep) with pause and battle menu | Works in the cloud | Not reported | |
| Matchmaking over the network (the room's two teams) | Works in the cloud | Owner tested; a freeze found there was fixed, the retest wasn't reported | |
| Team Formation > Wireless Connection (send a team to another PC) | Works in the cloud | Not reported | |
| Fixed-step battles give the same result on every PC | Works | Owner tested: Windows with Windows passes | [fixed-battle-step.md](docs/mod-features/fixed-battle-step.md) |
| A Windows PC playing a Linux PC (same commit) | Should work: the battle maths is now the port's own, the same bits on both (checked across compilers in the cloud, not on Windows) | **Not tested**: the Windows lockstep hash must equal Linux's | [network-play-pc.md](docs/mod-features/network-play-pc.md) |

### Graphics, sound, settings (F1) and input

| Feature | State | Windows | Details |
|---|---|---|---|
| GPU renderer (Vulkan, the default); software renderer as an option | Works | Used by the owner on Windows (GPU) | [gpu-renderer.md](docs/mod-features/gpu-renderer.md) |
| Internal resolution up to 8x, anti-aliasing, anisotropic filtering | Works | Owner tested at 8x + 2x AA (no slowdown at the barrier since PR 136) | [internal-resolution.md](docs/mod-features/internal-resolution.md), [effects-resolution.md](docs/mod-features/effects-resolution.md) |
| Picture effects (colour, sharpening, FXAA, scanlines; all off by default) | Works in the cloud | Not reported | [mod-features/](docs/mod-features/README.md) |
| Sound effects and music | Works (music and the movie need libavcodec); the game's own music fades and second / third sound players aren't ported | Used by the owner on Windows | [screens.md](docs/screens.md) |
| F1 settings menu (graphics, audio, controls, folders, network, port features); text boxes take typing again (PR 131) | Works | Not reported for the typing fix | [settings-overlay.md](docs/mod-features/settings-overlay.md) |
| Keyboard, gamepad (8BitDo Pro 3), rebinding | Works | Used by the owner on Windows | [controls.md](docs/controls.md) |
| Mouse in menus, the chip grid, the emblem editor, the OKE view; typing names on the PC keyboard; key prompts on screen | Works | Not reported | [mod-features/](docs/mod-features/README.md) |

### Known gaps

- Battle movement, aiming, firing, hits, knock-downs and the ragdoll were compared with
  PPSSPP frame by frame on the owner's PC (December 2026, see [battle.md](docs/battle.md)),
  and all 59 weapons' damage, effects and sounds on 2026-12-27 (one PPSSPP run each; a few
  small differences are left, see "Weapons compared with PPSSPP" there). Footsteps,
  bumps, jump and attack starts, options and engines sound since 2026-12-27; nobody has listened
  to them against PPSSPP yet.
- The game's debug menu opens with `--debug-menu`, but two of its tools (BATTLE SCENE
  and OKE EDIT's ACTION) aren't ported yet (LAND > STAGE OBJECT EDIT and STAGE GENERATE, BRIEFING, SOUND TEST, DIALOG TEST, SYSTEM > MODEL, SYSTEM > PRIM, SYSTEM > SPRITE, SYSTEM > FONT, SYSTEM > CHIP, SYSTEM > EFFECT, SYSTEM > OKE VIEW, SYSTEM > GIM IMAGE VIEWER, SYSTEM > ADHOC (between copies of the port on the home network), SYSTEM > PAD, UTILITY > OSK, UTILITY > MSGDIALOG, ADV DEBUG FLAG, NET PLAY TEST and OKE EDIT's frame (GLOBAL menu, LOAD, camera, END) with its COLOR, EQUIPMENT, EXT and WRITE tools, ASSEMBLY, MOTION and MOTION_TEST are)
  ([debug-menu.md](docs/mod-features/debug-menu.md)). OKE Configuration's top-menu key guide
  ("Rotate Camera") and some small screen animations aren't ported. Per-screen gaps are listed at the end of each
  table in [screens.md](docs/screens.md) and [battle.md](docs/battle.md).
- A Windows PC with a Linux PC in Network Play is new and not tested on Windows yet
  (see above).
- Story Mode was played through with scripts: every lesson day and mission goes on to the
  next chapter. Nobody has played the later lessons by hand yet, and the new win rules
  and Victory Points aren't compared with PPSSPP (see [story.md](docs/story.md), part 7).

The running notes are in [STATUS.md](STATUS.md) (including the dead ends) and every change
is in [MODLOG.md](MODLOG.md).

## Features the port adds

Things the PSP game doesn't have, each with its own how-to page listing the exact keys,
buttons and clicks: the F1 settings menu, rebinding, keyboard and mouse prompts, typing on
the PC keyboard, the mouse everywhere, chip grid zoom, the Chip Grid Library, the Emblem
Library and picture import, all-OKE paint patterns, internal resolution up to 8x, picture
effects, a portable install, first-start setup from your ISO, Network Play between PCs, and
testing options such as `--unlock-all`. They are all listed in
[docs/mod-features/README.md](docs/mod-features/README.md).

## Requirements

| For | You need |
|---|---|
| The port on Linux or WSL2 | `cmake`, `ninja-build`, `build-essential`. `tools/setup_pc_deps.sh` fetches the 32-bit libraries into `.deps/`, so `gcc-multilib` isn't required |
| The settings menu (F1) | `g++` and a network connection on the first configure (Dear ImGui is downloaded). Without them the port builds without the menu |
| Music and the opening movie | `tools/setup_pc_deps.sh --libavcodec`. Without it the port builds with sound effects only and skips the movie |
| Sound on WSL2 | PulseAudio, which WSLg provides |
| The Windows build | `mingw-w64` (and optionally `nasm`), installed in WSL. See [docs/windows.md](docs/windows.md) |
| The decompilation split | Python 3 with `venv` and `binutils-mipsel-linux-gnu` (Debian/Ubuntu: `python3-venv binutils-mipsel-linux-gnu`) |
| Your game | The extracted disc folder, and the decrypted `EBOOT.elf` with SHA1 `8c0eeaf5ce4fe43bbfd8ee7ef1a6bf47ac5fda38` |

The port is built 32-bit (`-m32`) so pointers and `long` are 4 bytes, as on the PSP.

## The decompilation split

```sh
make setup   # .venv + splat64
make split   # splat -> asm/, assets/, eboot.ld (repeats until no new relocation overrides appear)
make check   # assemble, link, objcopy, then compare the SHA1 with orig/EBOOT.elf
```

How the split works (the relocation overrides, `tools/asm_fixups.py`, the import stubs) is
in [docs/DESIGN.md](docs/DESIGN.md) and [docs/imports.md](docs/imports.md).

## If something doesn't work

| What you see | Likely cause and fix |
|---|---|
| No opening movie and no music | libavcodec isn't installed. Run `tools/setup_pc_deps.sh --libavcodec` and rebuild |
| The F1 menu is missing | The build had no `g++` or no network for Dear ImGui. Install `g++` and reconfigure |
| A gamepad does nothing | SDL has no mapping for it, and the port ignores it. Run `chexa-pc --list-gamepads` |
| Tests print "skipped" (exit 77) | The tests can't find your game files. Set `CHEXA_DISC` to the disc folder |
| `make split` says the reloc overrides did not converge | Three split passes weren't enough to settle them. Open an issue with the output |

## Repository layout

| Path | Contents |
|---|---|
| `src/game/` | Hand-written game C: start-up, the render loop, the title screens, Battle Mode, the chip interpreter and editor, file and pack reading |
| `src/platform/` | The PSP shim: one file per subsystem, a stub for each of the 299 imports, libgu, and the software GE renderer |
| `src/overlay/` | The F1 settings menu (C++ with Dear ImGui; not game code) |
| `src/pc/` | The program's entry point |
| `tests/` | Test programs, run with `ctest` |
| `tools/` | Python and shell scripts: the split fix-ups, dependency setup, the Windows build |
| `config/` | The splat configuration and symbol lists |
| `cmake/`, `include/` | Toolchain files and assembler macros |
| `docs/` | How it works, per-screen notes and feature pages. Start at [docs/README.md](docs/README.md) |

`orig/`, `iso/`, `asm/`, `assets/`, `build/`, `dist/`, `saves/`, `.venv/` and `.deps/` are
created locally and ignored by git.

## Tests

| Command | Needs your game files |
|---|---|
| `ctest --test-dir build/pc-m32` | Most tests do. They skip themselves (exit 77) when the files aren't found |
| `CHEXA_DISC=/path/to/disc ctest --test-dir build/pc-m32` | Same, with the disc folder given explicitly |

A few tests, such as the counter chips, need no game files.

## Contributing

Read [docs/DESIGN.md](docs/DESIGN.md) first. The rules that matter most:

- Never commit game data: the ISO, the EBOOT, extracted assets, saves, or screenshots with game art.
- Write game code by hand in `src/game/`. Don't paste decompiler output or copy the game's tables and strings.
- Add a `MODLOG.md` entry for each change, and say what was tested and what wasn't.
- A new non-native feature gets its own page in `docs/mod-features/` in the same pull request.

## Credits

- [SDL3](https://libsdl.org) (zlib license): window, input, audio.
- [FFmpeg](https://ffmpeg.org) libavcodec (LGPL-2.1-or-later, linked dynamically): the music and the opening movie.
- [Dear ImGui](https://github.com/ocornut/imgui) (MIT): the F1 settings menu.
- [ENet](https://github.com/lsalzman/enet) (MIT): the UDP connection under Network Play between PCs.
- PSP button icons in the F1 menu's Controls page: [StrategyWiki](https://strategywiki.org/wiki/Category:PlayStation_Portable_controller_buttons) contributors (CC BY-SA 3.0; see `res/psp-buttons/README.md`). Their PNG versions in `src/overlay/gen/psp_button_icons.h` are under the same licence.
- [splat](https://github.com/ethteck/splat) and spimdisasm: splitting the EBOOT into assembly.
- [PPSSPP](https://www.ppsspp.org): used only as a reference for how the game should behave.

## License and disclaimer

The project's own code, tools and documentation are under the [MIT License](LICENSE)
(chosen 2026-12-11). That does not cover the game, the third-party libraries, the PSP button
pictures and their PNG versions (CC BY-SA 3.0) or the logo pictures in `res/icons/`; see the
end of `LICENSE`.
The game itself, its art, its music and its name belong to their owners and are not part of
this repository.
