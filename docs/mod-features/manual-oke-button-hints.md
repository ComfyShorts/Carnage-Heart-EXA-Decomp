# Button hints for a manual OKE in battle (`--battle-hints`)

**Not in the original game.** The game shows no hint about which buttons drive your
OKE. The port can show one, but only when you ask for it.

## What it does

In a battle where your OKE is driven by the pad (its program has Button Input and
Button Assignment chips, as in the OKE Controls lesson), a dark strip appears over the
bottom left of the screen, just above the status window. It lists each button the
program checks and what the program does next, for example:

```
Up Forward  Down Back  Left Turn left  Right Turn right  L Slide left  R Slide right  O Attack
```

The port works this out from the program itself: it reads every Button Assignment chip
in the main program and follows its branch to the action chip it leads to. So the hint
follows *your* program, not a fixed list. If the program uses several buttons together
the hint joins them with `+` (for example `L+R`).

## How to use it

It is **off by default**. Turn it on in either of two ways:

- **Settings menu:** press **F1** > **Port features** and tick **Button hints for a
  manual OKE in battle**. It is saved in `settings.ini` (`battle_hints = yes`) and takes
  effect at the **next start** of the game.
- **One run only:** start the game with the `--battle-hints` option.

- **Windows:** open `run.bat` in Notepad and add ` --battle-hints` to the end of the
  `CarnageHeartEXA-PC.exe` line, or run it from PowerShell or Command Prompt in the game folder:

  ```
  run.bat --battle-hints
  ```

  (`run.bat` passes anything after it on to the game.)
- **Linux / WSL:**

  ```sh
  build/pc-m32/chexa-pc --disc /path/to/disc --startup --battle-hints
  ```

Then start a battle with a manual OKE, for example the OKE Controls lesson.

## Limits

- Only the main program is read, not the sub-programs.
- Only Button Assignment chips (type 0x1B) are read. Assess Analog (the stick) and
  Input Counter chips are not shown.
- The action names are the port's short English words (Forward, Turn left, Attack,
  Fire and so on), not the game's text.
- If an action is more than four NOP chips away from its Button Assignment chip, it is
  not shown.

## Where it lives

- Code: `src/game/battle.c` (`build_hints`, `draw_hints`, `g_battle_hints`);
  `src/pc/main.c` (the option).
- Notes: `docs/controls.md`, "Driving a manual OKE".
