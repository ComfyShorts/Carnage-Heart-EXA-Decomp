# Keyboard and mouse button prompts

**Not in the original game.** The PSP game shows PSP buttons on its screens. For example,
the guide line at the bottom of a screen has pictures of ○ × △ □ L R, and the help text
says "Press the ○ button". The port shows the **PC keys** you play with instead. It also
adds a small **mouse** picture wherever a mouse click or the wheel does the same thing.

You can switch back to the game's own PSP buttons at any time.

## What it does

The prompts always follow **your own bindings**: the first key listed for each PSP
button in Settings (**F1**) > Controls or `controls.ini`. If you rebind a button, the
prompts change on the next frame. With the default keys:

The English game's menus treat ○ and × the other way round from its code: its text and
guides call the confirm button **×** and the back button **○**. The port's confirm key is
the one bound to *circle* (`Z`), so in menus the prompts show it that way round:

| PSP button | Shown as | Mouse picture |
|---|---|---|
| × in a menu (confirm, "Paste", "press the × button") | `Z` (your circle key) | left button (a left click on an item picks it) |
| ○ in a menu (back, "press the ○ button to cancel") | `X` (your cross key) | right button (a right click is "back") |
| ○ / × in battle or held down ("press ○ to fire", "keep × held down to draw") | `Z` / `X` (not swapped) | none |
| △ (triangle) | `S` | none |
| □ (square) | `A` | none |
| L / R | `Q` / `W` | none |
| START / SELECT | `Space` / `RShift` | none |
| Up / Down | `↑` / `↓` | wheel (once for an up-and-down pair) |
| Left / Right | `←` / `→` | none |
| D-pad (all four) | `↑↓←→` | wheel |
| Analog stick | `IJKL` | none |

Where it applies:

- **Guide lines** at the bottom of most screens, for example OKE Configuration, the
  card lists, Hardware, Software Setup, the emblem editor, Notes, Team Formation, Test
  Program, Matchmaking, the replay screens and Customize Music. Each PSP button picture
  becomes a small dark **key cap** with the key's name on it.
- **The Stop Lesson button** on the Lesson screen (□).
- **The chip grid zoom hint** ("SELECT Zoom 75%" becomes a `RShift` key cap and
  "Zoom 75%").
- **The help text** in the grey box at the bottom of the screen, and the **lesson and
  story dialogue**. Whole phrases are changed:
  - "press the × button" becomes "press the Z key" (a menu's confirm, see above)
  - "directional buttons" becomes "arrow keys"
  - "L and R buttons" becomes "Q and W keys"
  - "Press △ to switch" becomes "Press S to switch"
  - "analog stick" becomes "analog stick (IJKL)"
- **The lesson dialogue's own guide line** ("↑: Backlog  A: Remove Window  Q/W: Skip").
- **The Assign Button list** of the Button Input chip in the chip editor ("○ button"
  becomes "Z key"). The chip still checks the same PSP button. The list just names the
  key that presses it.
- **Notes** (OKE Configuration > Notes): the button tags in front of each note, the tag
  being typed, and the keys of the tag keyboard show your keys.
- **The manual OKE battle hints** (`--battle-hints`) name your keys.

## How to use it

Nothing to press: the keyboard and mouse prompts are on by default.

To change them, open the settings menu with **F1** (or **START + SELECT** on a
gamepad), then go to **Port features** > **Button prompts**. There are three choices:

- **Keyboard and mouse** (default): key caps, plus mouse pictures.
- **Keyboard only**: key caps without the mouse pictures.
- **PSP buttons (the game's own)**: the game exactly as it was. This is handy when you
  play with a gamepad.

The change shows at once, without a restart, and is saved in `settings.ini` as
`button_prompts = keyboard_mouse` (or `keyboard`, or `psp`) in the `[port]` section.

For one run only, start the game with `--button-prompts keyboard_mouse`,
`--button-prompts keyboard` or `--button-prompts psp`. This doesn't change
`settings.ini`.

## Limits

- Whether a ○ or × in text is a menu press (swapped) or a battle or held button (not
  swapped) is decided from the sentence: words such as "fire", "attack", "jump",
  "execute", "hold", "held" or "keep" mean the battle's or a held button. The Assign
  Button list, the Notes tags and the battle hints are always the battle's buttons.
- The window title's button hint (title-bar-button-hints.md) still names ○ and × as
  the code does, not swapped.

- **Only the first key of each button is shown.** For example, ○ is bound to `Z` and
  `Enter` by default, and only `Z` is shown.
- **A button with no key bound keeps its PSP picture.**
- **Mouse pictures are dropped from a guide line that would run off the right edge of
  the screen** with them. The keys are still shown.
- **Pictures with buttons drawn into them stay as they are.** Some lesson pictures
  (for example the "Manual" OKE picture in Lesson 1, with its D-pad △ ○ × □) are
  pictures from the disc, so they still show PSP buttons.
- **The game's on-screen keyboard for Notes keeps its D-pad (✥) key picture**, because
  the four arrows don't fit on that key.
- **Text is matched by phrase, so wording the port doesn't know is left alone.** A lone
  × is never changed, because the game also uses × as the multiply sign in chip
  formulas.
- **Japanese text left in the game's files is not changed.**
- **Not checked on Windows yet.** These were checked in cloud screenshots: the guide
  lines, Notes, the emblem help, the lesson dialogue and Stop Lesson. The Assign Button
  list and the battle hints were not checked in a screenshot.

## Where it lives

- `src/game/key_prompt.c` / `key_prompt.h`: the key labels, key caps, mouse picture
  and the text phrases. `g_key_prompts` holds the setting.
- `src/game/key_guide.c`: the guide lines.
- The other users are `ui.c` (help text), `scene.c` (dialogue), `lesson.c`,
  `oke_soft.c`, `oke_param.c`, `oke_notes.c`, `battle.c`, and the overlay's Port
  features page (`src/overlay/overlay.cpp`).
- Test: `tests/key_guide_test.c` (ctest `key_guide`).
