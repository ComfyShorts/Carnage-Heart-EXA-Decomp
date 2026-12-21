# Controls (PC port)

The keyboard and any plugged-in gamepad stand in for the PSP's buttons and analog
stick. Both work at once. Gamepads can be plugged in and out while the game runs.
`chexa-pc --controls` prints the table below, with any changes from your config file.
A short list is also logged at start-up. `chexa-pc --list-gamepads` prints the
controllers SDL sees, whether each has a gamepad mapping (without one the port ignores
it), its backend, and what its face buttons press. On Windows, SDL reads pads through
XInput, HIDAPI and DirectInput; see "Controllers" in `docs/windows.md`.

The code is `src/platform/controls.c` (the bindings, the config file, the help hint)
and `src/platform/input.c` (the live state, hotplug, `sceCtrlPeekBufferPositive`).
`chexa-controls-test` checks the mapping.

The port's additions (features the PSP game doesn't have) each have a how-to page in
`docs/mod-features/`; start at its `README.md`.

## The defaults

| PSP | Keyboard | Gamepad (SDL names) |
|---|---|---|
| D-pad up / down / left / right | Up / Down / Left / Right | `dpup` / `dpdown` / `dpleft` / `dpright`, and the left stick |
| ○ Circle | Z, Return | `b` (east) |
| × Cross | X, Backspace | `a` (south) |
| △ Triangle | S | `y` (north) |
| □ Square | A | `x` (west) |
| L | Q | `leftshoulder`, `lefttrigger` |
| R | W | `rightshoulder`, `righttrigger` |
| START | Space | `start` |
| SELECT | Right Shift | `back` |
| Analog stick up / down / left / right | I / K / J / L | left stick (`lefty-` / `lefty+` / `leftx-` / `leftx+`) |
| (quit) | Escape | |

**Mouse (the port's):** point at a menu item to move the cursor, left click to pick it,
right click for cross (back), the wheel for up / down. See
[mod-features/mouse-menus.md](mod-features/mouse-menus.md). In the chip grid, click a
cell to move there, click it again to place or edit a chip, drag a chip to move it:
[mod-features/mouse-chip-grid.md](mod-features/mouse-chip-grid.md). In the emblem editor,
hold the left button to draw and the right to erase:
[mod-features/mouse-emblem-editor.md](mod-features/mouse-emblem-editor.md). In Snapshot, left drag
turns the OKE, right drag moves it and the wheel zooms.

While the text keyboard (names, notes) is open, the PC keyboard types instead: letters
type, Backspace deletes, Enter is OK, Escape cancels (it doesn't quit then), Ctrl+V
pastes; the arrow keys still move its cursor. See
[mod-features/keyboard-typing.md](mod-features/keyboard-typing.md).

- **Keys** are bound by position (SDL scancodes), named for a US layout. On an AZERTY
  keyboard, Circle is still the key left of X, wherever its label says.
- **Gamepad buttons** are bound by position, as on a PlayStation pad: east is Circle and
  south is Cross. On an Xbox-style pad that is B for Circle and A for Cross.
- **This game uses Circle to confirm and Cross to go back.** Rebind them if you want A
  to confirm.

## The config file

Your own bindings go in `controls.ini` in the port's data folder, never in the
repository: `data/controls.ini` next to the executable on every system (the port is a
portable install, `docs/mod-features/portable-install.md`). Before 2026-12-05 it was
`%APPDATA%\chexa-pc\controls.ini` (Windows) or `~/.config/chexa-pc/controls.ini`; on
Windows the old file is copied once into `data\` on the first start.

The environment variable `CHEXA_CONTROLS` can name another file. `chexa-pc
--write-controls` writes the current bindings there, with comments, to edit. It won't
overwrite a file that's already there.

```ini
[keyboard]
circle = Keypad 6, Return     # replaces Z, Return
select = none                 # unbound
[gamepad]
circle = a                    # A confirms
cross = b
l = lefttrigger               # the shoulder button no longer
[options]
stick_moves_dpad = no         # the stick only moves the PSP's stick
deadzone = 30                 # percent of tilt before a stick or trigger counts
```

- **Control names:** `up down left right circle cross triangle square l r start select
  stick_up stick_down stick_left stick_right`.
- **Inputs:** a control lists up to four, separated by commas. A control named in the
  file replaces its default list; controls not named keep their defaults.
- **Key names** are SDL's scancode names: `Z`, `Return`, `Right Shift`, `Keypad 8`,
  `F1` and so on.
- **Gamepad names:**
  - buttons: `a b x y` (or `south east west north`), `back start guide`, `leftstick
    rightstick`, `leftshoulder rightshoulder`, `dpup dpdown dpleft dpright`;
  - axes, with a direction: `leftx- leftx+ lefty- lefty+ rightx- rightx+ righty-
    righty+`;
  - the triggers: `lefttrigger righttrigger`.
- **Comments** start with `#` on their own line, or after a value with a space before
  the `#`.
- **Errors:** a line that can't be used is skipped and changes nothing. Start-up logs how
  many lines were skipped and what was wrong with the first.

## Which buttons a screen uses

Every screen's help window goes through `ui_help_draw`. The game's help text names the
buttons it wants in a fixed set of words:

- "○ button", "× button", "△ button", "□ button" (Shift-JIS symbols);
- "L and R buttons", "L button", "R button";
- "START button", "SELECT button";
- "directional buttons";
- "up and down buttons", "left and right buttons".

When the help shown names any of these, the window title lists their keys (and the
gamepad's, if one is connected), for example `D-pad Up/Down/Left/Right | pad D-pad or
stick` on Select Area. The log says the same (`[input] this screen's help names: ...`).

By default the screen itself also shows the keys: the guide lines get key caps and the
help text's button words become key names, from the same bindings (see
[mod-features/keyboard-mouse-prompts.md](mod-features/keyboard-mouse-prompts.md); F1 >
Port features > Button prompts > PSP buttons keeps the game's own look).

## Driving a manual OKE

A program with manual-control chips drives its OKE from the pad, as on the PSP: the
OKE Controls lesson's Agrios (lesson card 3, the second card on the Lesson screen), the
programs built in the later lessons, and any program you write with Button Input and
Button Assignment chips. The chips read the same PSP buttons as the menus, so every
key and gamepad binding above works in battle too; nothing is battle-specific.

- **Which OKE gets the pad.** As `CBattleScene::ControllerSet` (`FUN_0885f244`) does it:
  the OKEs whose program holds a manual chip (`FUN_089ee26c`: chip types 9, 0x1B, 0x1C,
  or Input Counter 5 reading sources 0x26-0x28). In local play there is one pad, so the
  game allows one such OKE ("iCount <= 1"); the port gives the pad to every flagged OKE
  and logs it when there are more.
- **Button Input** (`FUN_08848044`) takes the buttons without SELECT, START, HOME and
  HOLD (`pad & 0xFFFCFFF6`) and keeps the previous and current state.
- **Button Assignment** (`FUN_08847e50`) tests ten buttons through the table at
  `0x08c1c828`: up, down, right, left, circle, cross, triangle, square, L, R. Mode 0:
  all held, 1: any held, 2: just pressed, 3: just released, 4: changed. Before any
  Button Input it fails with 0x13.
- **Assess Analog** (`FUN_0884810c`) compares the stick's x (b2 = 0) or y with
  b3 + 0x80: mode 2 equal, 0 at least, else at most. It reads the raw stick, before
  the 0x40 dead zone (`FUN_08b0e36c`).
- **What the buttons do** is the program's choice. For the OKE Controls lesson: up /
  down walk forward and back, left / right turn, L / R slide sideways and circle
  attacks. The battle shows this as a hint over the status window, read from the
  program's Button Assignment chips and the action chip each one's branch leads to
  (the port's hint; the game has none).
- **L and R** switch the watched OKE only while no OKE in the battle is manual; with a
  manual OKE they belong to its program. In the Manual camera L and R slide the camera,
  and the left stick switches the OKE instead (right: next, left: previous; back to the
  middle before the next switch).
- **The camera** (no manual OKE): the battle menu's Camera Mode picks how the d-pad and
  face buttons move it. Active: d-pad turns the view, circle cuts. Tracking: d-pad
  orbits, triangle / circle zoom, square / cross raise / lower. Manual: d-pad turns,
  triangle / circle fly forward / back, square / cross up / down. See
  `docs/battle.md`, "Battle camera modes".
- **SELECT** opens the battle menu and **START** pauses (`docs/battle.md`, "Battle menu,
  pause and speed").

**SELECT in Software Setup** (the PC port's addition, not in the game): on the chip
grid (Edit Chips, picking chips, Select Area, placing a moved / copied block, Move
Start Location) SELECT cycles the grid's zoom: 100 % (the game's view), 75 %, 50 %,
33 % and Fit (the whole program, all three areas). Small programs skip the levels they
don't need. The level shows in the box at the top right. Keyboard: Right Shift by
default; controller: Back / View (8BitDo: Select). The game reads no SELECT anywhere in
Software Setup, so nothing of the game's is taken away.

What isn't ported: Input Counter's pad sources (0x26 the buttons × 100, 0x27 / 0x28 the
stick's (v - 128) × 100, `FUN_08854c1c`), since counters aren't modelled; the
Change Camera View chip; network play's second pad.

## What is real and what is the port's

| Part | Real (the game's or the PSP's) | The port's choice |
|---|---|---|
| The buttons | The 12 PSP buttons and their bits (`PSP_CTRL_*`), read once a frame through `sceCtrlPeekBufferPositive` as the game does (`FUN_08b1ed50`) | Which key or gamepad input stands for each |
| The stick | The game sets analog sampling at start-up and keeps the stick's position, counting anything within 0x40 of the centre (0x80) as centred (`FUN_08b1ed50`). The readers found: the program chips' pad state (`FUN_08b0e36c`, `FUN_08974dfc`) and the debug menu's camera (`FUN_08b0eeb4`, SYSTEM > PRIM) | The stick is passed through in analog mode. In battle the manual-control chips read it (Assess Analog), and with `stick_moves_dpad` on it also presses the D-pad that Button Assignment chips read (see "Driving a manual OKE") |
| The stick moving the D-pad | On the PSP it doesn't: the menus read only the D-pad | `stick_moves_dpad = yes` by default, as asked for; turn it off in the config |
| Deadzone | The game's own 0x40 of 0x80, i.e. 50% | The same 50% by default, also used for triggers as L / R |
| Help hints | The words come from the game's help strings | Matching them to keys and showing them in the title bar |
| Chip grid zoom | The game shows the grid only at 100 % (`CPgChipWnd::Create` `FUN_08a25f84`, scale 1.0) | SELECT cycles 75 % / 50 % / 33 % / Fit in Software Setup (docs/DESIGN.md, "zoom levels") |
