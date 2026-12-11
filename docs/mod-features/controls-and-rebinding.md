# Keyboard, gamepad and rebinding the controls

**Not in the original game.** The PSP has fixed buttons. The port maps them to a
keyboard and any plugged-in gamepad, lets you change the mapping in a config file, and
adds a few options the PSP doesn't have (the stick moving the d-pad, a deadzone, Escape
to quit). The full reference is `docs/controls.md`; this page is the short version.

## The default buttons

| PSP | Keyboard | Gamepad (PlayStation layout / Xbox layout) |
|---|---|---|
| D-pad | Arrow keys | D-pad, and the left stick |
| ○ Circle (confirm) | **Z** or **Enter** | East button (PS ○ / Xbox **B**) |
| × Cross (back) | **X** or **Backspace** | South button (PS × / Xbox **A**) |
| △ Triangle | **S** | North button (PS △ / Xbox **Y**) |
| □ Square | **A** | West button (PS □ / Xbox **X**) |
| L | **Q** | Left shoulder or left trigger |
| R | **W** | Right shoulder or right trigger |
| START | **Space** | Start / Menu |
| SELECT | **Right Shift** | Back / View (8BitDo Pro 3: Select) |
| Analog stick | **I / K / J / L** (up / down / left / right) | Left stick |
| Quit the game | **Escape** | (none) |

- **The game confirms with Circle and goes back with Cross**, as Japanese PSP games
  do. On an Xbox-style pad that means **B confirms and A goes back**. You can swap them
  (see below).
- Keys are bound by **position**, named for a US keyboard. On AZERTY, Circle is still
  the key left of X.
- Keyboard and gamepad work at the same time. Gamepads can be plugged in and out while
  the game runs.
- **Escape quits at once, without saving or asking.** This is the port's, not the
  game's. While the F1 settings menu is open, Escape only closes the menu
  ([settings-overlay.md](settings-overlay.md)); while the text keyboard is open, Escape
  cancels it and the letter keys type ([keyboard-typing.md](keyboard-typing.md)).
- **F1**, or **START + SELECT** pressed together on the gamepad, opens the port's
  settings menu (a lone START or SELECT on the gamepad reaches the game 0.1 s late
  because of that), and
  **F11** switches fullscreen. While the menu is open the game sees no buttons.

## Changing the buttons

**The easy way:** open the settings menu (**F1**, or **START + SELECT** on the gamepad),
go to **Controls**, click a binding and press the new key or button. It works at once
and is saved to `controls.ini` when you close the menu. See
[settings-overlay.md](settings-overlay.md#settings--controls).

**By hand:**

1. Write a starting file with the current bindings:
   - Windows (PowerShell or Command Prompt, in the game folder):
     `CarnageHeartEXA-PC.exe --write-controls`
   - Linux / WSL: `build/pc-m32/chexa-pc --write-controls`

   It won't overwrite a file that's already there.
2. Open the file in a text editor:
   - `data\controls.ini` next to `CarnageHeartEXA-PC.exe` (Linux: `data/controls.ini` next to
     `chexa-pc`); see [portable-install.md](portable-install.md)
   - Or the file named by the `CHEXA_CONTROLS` environment variable.
3. Change the lines you want and save. Restart the game.

Example: make A confirm and B go back on the gamepad:

```ini
[gamepad]
circle = a
cross = b
```

A control you list replaces its default inputs (up to four, separated by commas); a
control you don't list keeps its default. `none` unbinds it. Lines that can't be read
are skipped and the start-up log says why.

## Options the PSP doesn't have

In the `[options]` section:

| Option | Default | What it does |
|---|---|---|
| `stick_moves_dpad` | `yes` | The left stick also presses the d-pad, so you can use it in the menus. On the PSP the menus read only the d-pad. Set `no` to make the stick only the PSP's analog stick. |
| `deadzone` | `50` | Percent of tilt before a stick or trigger counts. 50 % is the game's own centre zone. |

## Checking your setup

- `chexa-pc --controls` prints the table above with your changes.
- `chexa-pc --list-gamepads` lists the controllers SDL sees and whether each has a
  mapping (without one the port ignores it).

## Where it lives

- Code: `src/platform/controls.c` (bindings, config file), `src/platform/input.c`
  (live state, hotplug), `src/platform/sdl_platform.c` (Escape).
- Test: `ctest --test-dir build/pc-m32 -R controls_mapping`.
- Full reference: `docs/controls.md`; Windows controllers: `docs/windows.md`.
