# The mouse in menus

**Not in the original game.** The PSP has no mouse. The port lets you use one alongside
the keyboard and gamepad, which keep working exactly as before. This page covers the
mouse in menus (PR 2 of the keyboard-and-mouse plan in `docs/DESIGN.md`). The chip grid
has its own page, [mouse-chip-grid.md](mouse-chip-grid.md), and so does the emblem
editor, [mouse-emblem-editor.md](mouse-emblem-editor.md).

## What it does

| Mouse | What it does |
|---|---|
| **Point** at a menu item | Moves the menu's cursor to it (with the cursor sound), as up / down would |
| **Left click** on a menu item | Picks it: moves the cursor there, then presses circle on the next frame, so the screen does exactly what circle does |
| **Left click** anywhere else | Nothing (also on screens that don't take the mouse yet) |
| **Right click** | Cross (back / cancel), on any screen |
| **Wheel** | Up / down, one press per notch, on any screen (moves through lists and menus) |
| **Shift + wheel**, a tilting wheel, a sideways touchpad swipe | Left / right, one press per notch, on any screen |

## Where you can point and click

- The title screen's menus.
- Every menu column built the game's usual way (the game's `CTopMenuWnd`): the Battle
  Mode and Story Mode top menus, Battle, Test Program, Battle Arena, Matchmaking, OKE
  Configuration, Team Formation, the Shop, the System Menu, the Software Setup menus,
  and the other columns of grey buttons.
- The battle menu (SELECT in a battle): point at a row's name to move to it, click it
  to pick it (Restart, End Battle...), and click one of a row's choices (Active Camera,
  Time Remaining / Elapsed Time, Battle Speed...) to choose it.
- The small popup lists (for example Test Program → Select OKE to Test → Enemy /
  Friend, Map Size, Barricade).
- Every Yes / No question and OK notice: click **Yes**, **No** or **OK**.
- The text keyboard: click a letter to type it (see also
  [keyboard-typing.md](keyboard-typing.md)).
- The save lists (Continue's Story Data / Battle Data, Save, Load Game): click a save.
- The OKE card grid (Select OKE Card, the card grid of Register Member and of the Notes'
  Copy from Card): click a card. Only the two rows in full view; use the wheel to scroll.
- Register Member (Test Program → Select OKE to Test, Team Formation): point at the
  First / Second / Third OKE slot to move to it, click it to pick a card for it. While
  you change the formation (triangle), click a square of the small 3 x 3 grid at the
  top right to move the OKE there. The wheel changes the team (up / down) as the pad does.

**Not yet:** the parts lists, Select Map / Team / Opponent, replay lists, the team card
lists and other screen-specific lists only take the wheel (up / down) and right click;
pointing and clicking on their entries comes later. The chip grid (Software Setup) and
its menus: [mouse-chip-grid.md](mouse-chip-grid.md). The emblem editor:
[mouse-emblem-editor.md](mouse-emblem-editor.md) (also the colour window of
Customization).

## The pointer

The system's mouse pointer shows while you use the mouse and hides after 3 seconds
without moving, or as soon as you press a key or a gamepad button, so the screen looks
like the game's when you play with the pad. (In the first test the frame rate counter
kept showing it: fixed, the settings menu only shows the pointer while it is open.)

## The settings menu (F1)

While the settings menu is open it has the mouse (as before) and the game gets none:
clicks there never reach the game.

## Limits

- Only the left and right buttons and the wheel do anything; the middle button does
  nothing yet.
- A click picks the item on the next frame (1/60 s later), which you won't notice.
- The wheel always means up / down, even on screens where left / right would be more
  natural (Select Map's row of pictures).
- Clicking on a window that isn't active (a menu behind an open popup) does nothing.

## Where it lives

- `src/platform/sdl_platform.c` (`mouse_event`, the pointer's show / hide): the window's
  mouse to PSP pixels.
- `src/platform/input.c` (`psp_mouse_*`): passes it to the game thread.
- `src/game/mouse.c`: the clickable items each screen draws, hover and click, and the
  presses (right click, wheel, the click's circle) added in `src/game/pad.c`.
- The widgets: `src/game/ui.c` (menus, popups, questions), `src/game/entrance.c` (title
  menus), `src/game/osk.c` (keyboard), `src/game/battle_pause.c` (battle menu),
  `src/game/save_files.c` (save lists), `src/game/oke_card.c` (card grid),
  `src/game/team_members.c` (Register Member slots and formation).
- Test: `ctest -R mouse_input` (`tests/mouse_input_test.c`). For scripted runs:
  `chexa-pc --mouse N X Y`, `--click N X Y left|right|middle`, `--wheel N D` (X, Y in
  PSP pixels, N a displayed frame, D notches, up positive).
