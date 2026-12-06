# Button names in the window's title bar

**Not in the original game.** The game's help text at the bottom of each screen names
PSP buttons ("○ button", "L and R buttons", "SELECT button" and so on). The port adds
the matching PC keys, and the gamepad's buttons if one is connected, to the window's
**title bar**, so you don't have to remember the mapping.

## What it does

When the help line on screen names any buttons, the title bar changes to something like:

```
Carnage Heart EXA (PC port)  -  D-pad Up/Down/Left/Right | pad D-pad or stick
```

The game's own screen is left exactly as it is. Only the window title changes. The same
text goes to the log as `[input] this screen's help names: ...`.

It follows your own bindings from `controls.ini`
(see [controls-and-rebinding.md](controls-and-rebinding.md)).

## How to use it

Nothing to press. Look at the title bar of the game window.

## Limits

- It only knows the button words the game's help text uses: the four face buttons,
  L / R, START, SELECT, "directional buttons", "up and down buttons" and "left and right
  buttons". A screen whose help names no buttons shows the plain title.
- It does not mention the port's own extras, such as SELECT for the chip grid zoom.

## Where it lives

- Code: `src/platform/controls.c` (the help hint), `src/platform/sdl_platform.c`
  (setting the title); every help window goes through `ui_help_draw`.
- Notes: `docs/controls.md`, "Which buttons a screen uses".
