# PSP button pictures on the Controls page

**Not in the original game.** The PSP has no settings menu, so this is part of the
port's own F1 menu ([settings-overlay.md](settings-overlay.md)).

## What it does

In the settings menu's **Controls** page, the left column (headed **PSP**) shows a
picture of each PSP button instead of its name: the four d-pad directions, ○ Circle,
× Cross, △ Triangle, □ Square, L, R, START, SELECT and the analog stick's four
directions. The Keyboard and Gamepad columns are unchanged.

## How to use it

1. Press **F1** (or **START + SELECT** together on the gamepad) to open the menu.
2. Pick **Settings > Controls**.
3. Each row starts with the button's picture. Rest the mouse on a picture to see the
   button's name (for example "D-pad up", "circle", "stick up").

Nothing to switch on or off. If a picture can't be loaded, that row shows the
button's name in words as before, and the console log says
`[overlay] N of 16 PSP button icons loaded`.

## Where the pictures come from

- The SVG files are in `res/psp-buttons/` (credit and license in
  `res/psp-buttons/README.md`). They are generic PSP button icons, not the game's art.
- Dear ImGui can't draw SVG, so `tools/build_button_icons.sh` turns them into PNG
  pictures (64 pixels tall) inside `src/overlay/gen/psp_button_icons.h`. That header
  is committed, so a normal build doesn't need the script. Run it again only after
  changing an icon (it needs `rsvg-convert`: `sudo apt install librsvg2-bin`).
- At start-up the menu reads the PNGs with SDL 3.4's PNG loader, so SDL 3.4 or newer is
  now required.

## Limits

- The pictures are drawn as tall as a binding button and scaled smoothly; very small
  windows make the START and SELECT labels inside the pictures hard to read.
