# Unlock every chip and part (`--unlock-all`)

**Not in the original game.** A cheat-style option for testing. In Story Mode the game
gives you chips and parts step by step as the lessons go on. With `--unlock-all` the
port offers all of them from the start.

## What it does

While the option is on:

- Software Setup's chip list offers every chip type, in Story Mode too (Battle Mode
  already offers them all, as in the game).
- OKE Configuration's parts lists (Body, CPU, armour, weapons, options) offer every
  part, including two bodies (14 and 33) that the game's Battle Mode lists don't show.

Your save file is **not** changed. Start the game without the option and the lists
are back to what your save has unlocked. A part or chip you *fitted* while unlocked
should stay on the OKE card you saved (that follows from the code; **not tested**).

## How to use it

Start the game with `--unlock-all`:

- **Windows:** add ` --unlock-all` to the end of the `CarnageHeartEXA-PC.exe` line in `run.bat`,
  or run `run.bat --unlock-all` from PowerShell or Command Prompt in the game folder.
- **Linux / WSL:**

  ```sh
  build/pc-m32/chexa-pc --disc /path/to/disc --startup --unlock-all
  ```

There's no button for it in the game.

## Limits

- It doesn't unlock menus, missions or Shop items, only the chip list and the parts
  lists. (The Shop's Battle Mode items are given for free by default anyway: see
  [shop-unlocked.md](shop-unlocked.md).)
- A Story Mode lesson can expect you to have only some chips; with everything open the
  lists look different from the lesson's pictures.

## Where it lives

- Code: `src/game/savedata.c` (`savedata_unlock_all`, `savedata_chip_unlocked`),
  `src/game/oke_parts.c`, `src/pc/main.c`.
- Tests: `story_steps` (chips), `oke_parts` (parts).
- Notes: `docs/coverage.md`.
