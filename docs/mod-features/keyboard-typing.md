# Typing names on the PC keyboard

**Not in the original game.** On a PSP every name is typed on the PSP's own system
keyboard, letter by letter with the d-pad. The port's stand-in for that keyboard (see
[on-screen-keyboard.md](on-screen-keyboard.md)) now also takes text typed straight on the
PC keyboard. The d-pad / gamepad way still works, and you can mix both.

## Where it works

Everywhere the game asks for text, because they all open the same keyboard:

- a new Battle Mode game (the player's name);
- System Menu → Change Player Name;
- OKE Configuration → Name OKE;
- OKE Configuration → Notes: the comment texts and the template file names;
- Software Setup: macro names and counter names;
- Software Setup > Chip Grid Library: the grid's name (its **note** is a bigger, multi-line
  box with keys of its own: see [chip-grid-library.md](chip-grid-library.md));
- a new save's name;
- Team Formation: team names;
- Matchmaking: the match card's name.

The Notes' **button tags** (the row of PSP button marks) are not text: they use the
game's own button keyboard, which is unchanged.

## How to use it

When the keyboard window is open, just type.

| Key | What it does |
|---|---|
| Letters, digits, space, punctuation | Typed into the name (up to the game's limit, shown at the top right, e.g. `6/12`) |
| **Backspace** | Deletes the last character (hold to repeat) |
| **Enter** (or keypad Enter) | OK: keeps the name |
| **Escape** | Cancel: closes the keyboard without changing the name (it does **not** quit the game while the keyboard is open) |
| **Ctrl+V** | Pastes the clipboard's text (its first line only) |
| Arrow keys | Still move the cursor on the letter grid |

The keyboard window's bottom line shows these keys: `Keyboard: type   Backspace delete
Enter OK   Esc cancel`. The line above it shows the pad's buttons, as before.

While the keyboard is open, the other keys you bound to PSP buttons in `controls.ini` (by
default Z, X, A, S, Space and so on) type their letter instead of pressing their button.
The gamepad's buttons work as before (circle types the letter under the cursor, START is
OK, cross cancels). When the keyboard closes, the keys are PSP buttons again.

**F1** still opens the settings menu while the keyboard is open; what you type in the
settings menu doesn't go into the name.

## Limits

- Only the characters the game's font has: plain English letters, digits, space and the
  usual punctuation (ASCII). Accented letters and other scripts play the error sound and
  are skipped.
- The game's font draws a backslash `\` as a yen sign `¥` (it is a Japanese font).
- Counter names: the game allows only A-Z and 0-9 there, but the port's keyboard doesn't
  stop other characters (as with the d-pad). What the game does with them is **not
  tested**.
- Typing stops at the length limit (the error sound plays).
- There is no text cursor inside the name: you type at the end and Backspace deletes
  from the end, as with the pad.
- Windows' input method (IME) window may appear for languages that use one; it is not
  placed next to the keyboard window.

## Where it lives

- `src/platform/sdl_platform.c` (`typing_update`, `typing_key`): turns SDL's text input
  on while the keyboard is open and the settings menu is closed, and routes the keys.
- `src/platform/input.c` (`psp_text_input`, `psp_text_push`, `psp_text_take`): the
  queue between the window's thread and the game.
- `src/game/osk.c`: reads the queue each frame.
- Test: `ctest -R keyboard_typing` (`tests/typing_input_test.c`). For scripted runs,
  `chexa-pc --type N TEXT` types TEXT on displayed frame N (`\b`, `\r`, `\e` stand for
  Backspace, Enter and Escape).
