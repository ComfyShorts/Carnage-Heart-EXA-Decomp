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

## Quick start

You need your own Carnage Heart EXA UMD (North America, NPUH-10188), dumped as an ISO, and
the decrypted EBOOT that PPSSPP's "Dump decrypted EBOOT.BIN on game boot" writes. On the
first start the port asks for both and sets up its game files in `data/game`
([docs/mod-features/rom-setup.md](docs/mod-features/rom-setup.md); not tested on Windows
yet). You can also use an extracted disc folder (the one that contains `PSP_GAME/`) with
`--disc DIR` and put the decrypted EBOOT at `orig/EBOOT.elf`, or pass `--elf FILE`.

**Linux or WSL2 (Ubuntu):**

```sh
tools/setup_pc_deps.sh                              # 32-bit SDL3 and libraries into .deps/, no root
cmake --preset m32 && cmake --build --preset m32    # optimized build
build/pc-m32/chexa-pc --disc /path/to/disc --startup
```

**Windows:** build the package from WSL with `tools/build_windows.sh`, copy it with
`tools/deploy_windows.sh`, then double-click `run.bat`. See [docs/windows.md](docs/windows.md).

Controls are on the keyboard and any gamepad; **F1** opens the port's settings menu. See
[docs/controls.md](docs/controls.md).

## Current state

The port runs the game from the start-up code to Battle Mode. **How to read the table:**
most items were checked in cloud (Linux) builds and against PPSSPP screenshots. Windows
testing is still limited, so treat "Works" as "works in those checks".

| Area | State | Details |
|---|---|---|
| First start: game files setup from your ISO + PPSSPP's EBOOT dump | Works in the cloud (2026-12-11) | Not tested on Windows. [docs/mod-features/rom-setup.md](docs/mod-features/rom-setup.md) |
| Start-up, opening movie, title screen and menus | Works | [docs/startup.md](docs/startup.md), [docs/screens.md](docs/screens.md) |
| OKE Configuration, Team Formation, Shop, Test Program, Battle Arena | Works | [docs/screens.md](docs/screens.md). Test Program's Damage Settings and Conditions work (2026-12-07, cloud tested, not tested on Windows); Obst. Dam. decides whether shots can damage and break the battle scenery (rocks, buildings; 2026-12-11, cloud tested, not tested on Windows). Team rule check (weight, one manual OKE, overload, trimming broken teams) ported 2026-12-11 ([docs/team-rules.md](docs/team-rules.md); cloud tested, not tested on Windows) |
| Every OKE wearing every body's Paint Pattern 4 (port option, off by default) | Works in the cloud (2026-12-11) | Paint Pattern box pages, the bake, the save fallback: cloud tested; in battle and on Windows not tested. Patterns are copied by shape, so some look rough. [docs/mod-features/all-paint-patterns.md](docs/mod-features/all-paint-patterns.md) |
| Software Setup (the chip grid editor) | Works, including Start Test Program and Example Solution (2026-12-06); Start Test Program puts the OKE you are editing in the test (port option, on by default) | Adds zoom levels and a Chip Grid Library (save / load whole programs, 2026-12-06, cloud tested, not tested on Windows) the game doesn't have; Pull / Drag (square) ported 2026-12-07 (cloud tested, not compared with PPSSPP, not tested on Windows); no number pad or flipping / turning pasted blocks |
| Battles (up to three robots a side running chip programs) | Partial | The interpreter runs all 53 chip types; what some chips make the robot do is still a stand-in. See [docs/coverage.md](docs/coverage.md). Map layouts (hills, rocks, buildings) are generated as the game does, with a new random layout each free battle (checked against PPSSPP save states 2026-12-11; not tested on Windows) |
| Replays (play, save, camera editor, convert to .avi) | Works | [docs/battle.md](docs/battle.md) |
| Sound and music | Works | Music needs libavcodec, see Requirements |
| Matchmaking | Menus, Start Match, Transfer Match Data (Import / Export / Export Results as `.CHE` files; not tested on Windows) | Start Match runs the card's tournament or league battles with the progress screens, ratings and ranking (2026-12-12, tested in the cloud only, not tested on Windows). Entered teams are checked against the card's rules (2026-12-11, not tested on Windows). [docs/matchmaking.md](docs/matchmaking.md) |
| Story Mode | In progress | 85 steps; the first lessons are the most tested. [docs/story.md](docs/story.md) |
| GPU renderer (Vulkan) | Default (steps 1-6 done) | Draws menus, story and battles with internal resolution (up to 8x; 6x and 8x not tested on Windows yet), anti-aliasing, anisotropic filtering and the optional picture effects (not tested on Windows yet); the CPU skips drawing what the GPU draws; Software stays as an option and fallback (cloud tested; steps 5-6 not tested on Windows). The game waits for the card at most two frames behind (no more "Not Responding" when it falls behind), and big see-through effects such as the barrier's glow are drawn at the internal resolution without the anti-aliasing's extra size (owner tested on Windows: no slowdown at 8x + 2x AA with three OKEs at the barrier). [docs/mod-features/gpu-renderer.md](docs/mod-features/gpu-renderer.md), [effects-resolution.md](docs/mod-features/effects-resolution.md) |
| Network play | In progress | The connection layer, the F1 Network page's connection check and the Network Play lobby (make, list, enter and leave rooms) the Team Recruitment room (register teams, enter registration) the Member Recruitment room (OKEs in Team A / B slots, formation, enter registration) the Battle screen after the room (the host drives, the others follow; ending Network Play) the Test Program there (the room's OKEs, map and rules), the Battle Arena there (the room's teams against the CPU opponents) and network battles (input lockstep, with the game's pause and battle menu) are in, Matchmaking there (the room's two teams, matches over the network) and Team Formation's Wireless Connection sends a team to another PC (docs/mod-features/network-play-pc.md). Tested in the cloud only |

Flying and hovering robot bodies and most option parts don't have their battle effect yet.
Energy (fuel) is now spent in battle (engine output and weight raise the cost; an OKE at
0 stands still), and launchers fire their volleys, whose shells now lob onto the target
and fall under gravity. Splitting weapons now split: Odin and the missile pods release
their homing sub-missiles near the target, and Napalm Rain's shells burst on the ground
into bomblets that start fires (cloud tested; not tested on Windows, not compared with
PPSSPP frame by frame). None of this is compared with PPSSPP yet, and Windows is not
tested. A readied weapon (Start Reticle) now makes the OKE lean into
its aim, as the game's weapon animation layer does (not tested on Windows). The decompilation is non-matching, and most of the game's code is still
only assembly. The project's running notes are in [STATUS.md](STATUS.md) and
[MODLOG.md](MODLOG.md).

## Features the port adds

Things the PSP game doesn't have, each with its own how-to page: a settings menu (F1),
keyboard and gamepad rebinding, keyboard and mouse button prompts on screen, typing names on the PC keyboard, the mouse in menus, the chip grid and the emblem editor, turning the OKE in OKE Configuration with a mouse drag (not tested on Windows), an Emblem Library (save emblems and pick them again from Import Emblem; not tested on Windows), internal resolution up to 8x (GPU), picture effects
(colour, sharpening, FXAA, scanlines; all off by default), a resizable window, a portable
install, a first-start setup from your own ISO (not tested on Windows), `--unlock-all` for testing, and more. All of them are listed in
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

## Building and running

```sh
tools/setup_pc_deps.sh                              # once
cmake --preset m32 && cmake --build --preset m32    # m32-debug for an -O0 build
build/pc-m32/chexa-pc --disc /path/to/disc --startup
build/pc-m32/chexa-pc --controls                    # print the keyboard and gamepad controls
build/pc-m32/chexa-pc --disc /path/to/disc --startup --perf   # log where frame time goes
```

`--disc` takes the disc root or its `PSP_GAME/USRDIR` folder. `--ms DIR` mounts a writable
folder as the memory stick, and `--saves DIR` sets where saves go (default `data/saves` next
to the executable). The full list of options, including the testing and screenshot flags,
is in [docs/mod-features/command-line-options.md](docs/mod-features/command-line-options.md).

### The decompilation split

```sh
make setup   # .venv + splat64
make split   # splat -> asm/, assets/, eboot.ld (repeats until no new relocation overrides appear)
make check   # assemble, link, objcopy, then compare the SHA1 with orig/EBOOT.elf
```

How the split works (the relocation overrides, `tools/asm_fixups.py`, the import stubs) is
in [docs/DESIGN.md](docs/DESIGN.md) and [docs/imports.md](docs/imports.md).

### If something doesn't work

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
