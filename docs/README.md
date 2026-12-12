# Documentation

Where to find things. For what the project is and how to build it, see the
[main README](../README.md).

The pages marked **large** are long reference files. Search them for the screen or
function you need instead of reading them top to bottom.

## Start here

| Page | What it covers |
|---|---|
| [DESIGN.md](DESIGN.md) (**large**) | A plain-language map of the project for someone new to decompilation: what a non-matching decomp is, how the shim works, how the disc and EBOOT are read at run time |
| [windows.md](windows.md) | Building the native Windows `CarnageHeartEXA-PC.exe`, copying it to Windows, controllers on Windows |
| [controls.md](controls.md) | The keyboard and gamepad defaults, and how to print or change them |
| [mod-features/](mod-features/README.md) | One page for each feature the port adds that the PSP game doesn't have (settings menu, internal resolution, portable install, command-line options and more) |

## How the game works

| Page | What it covers |
|---|---|
| [startup.md](startup.md) | The path from the ELF entry point to the main loop, and how far the port runs it |
| [graphics.md](graphics.md) | libgu, the GE display lists, the software renderer and the display |
| [program-format.md](program-format.md) (**large**) | How an OKE's chip program is stored, and how the interpreter runs it each tick |
| [imports.md](imports.md) | The 299 PSP imports the game uses, grouped by subsystem |

## Screens and modes

| Page | What it covers |
|---|---|
| [screens.md](screens.md) (**large**) | The title, the menus, OKE Configuration, Software Setup, the Shop, save data, sound and music |
| [battle.md](battle.md) (**large**) | Battle Mode: setting up a battle, the battle simulation, the HUD, cameras, replays |
| [matchmaking.md](matchmaking.md) | The offline tournament and league organiser, and what the port shows for each screen |
| [team-rules.md](team-rules.md) | The team rule check (weight, manual OKEs, overload, a Match Card's rules): what the game checks, where, and its messages |
| [story.md](story.md) | Story Mode's 85 steps, and which parts are real and which are stand-ins |
| [network-play.md](network-play.md) (**large**) | Network Play and Transfer Data: how the game's ad hoc play, rooms, input lockstep and the Wireless team swap work, and how the port carries them between PCs. How to use it: [mod-features/network-play-pc.md](mod-features/network-play-pc.md) |

## Progress

| Page | What it covers |
|---|---|
| [coverage.md](coverage.md) | A checklist of every chip type and robot part, and how far each one has got |
| [battle-coverage.md](battle-coverage.md) | Every battle weapon, projectile, mine and effect family: game functions, port status, the weapon sweep test |
| [../STATUS.md](../STATUS.md) | Running status notes: problems solved, work on branches, what is known and what is a guess |
| [../MODLOG.md](../MODLOG.md) | A log of every change, newest first, with what was tested |

## Rules these docs follow

- Nothing from the game's data is copied into the repository. Pages describe layouts and
  behaviour in prose, with names and numbers only.
- Claims are marked as real (checked against the game's code or a test), guess, or
  not tested. "Not tested on Windows" means it was checked in a Linux build only.
