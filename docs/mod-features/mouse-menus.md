# The mouse in menus

**Not in the original game.** The PSP has no mouse. The port lets you use one alongside
the keyboard and gamepad, which keep working exactly as before. This page covers the
mouse in menus and screens (PRs 2 and 5 of the keyboard-and-mouse plan in `docs/DESIGN.md`). The chip grid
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
- The lesson and story dialogue: a left click anywhere goes to the next page (as
  circle), also when the window is hidden.
- The Lesson card screen: point at a card to move to it, click it to take that lesson;
  click a row further up or down to scroll to it. Click **Stop Lesson** (top) to stop
  the lesson you are taking (as square).
- The text keyboard: click a letter to type it (see also
  [keyboard-typing.md](keyboard-typing.md)).
- The save lists (Continue's Story Data / Battle Data, Save, Load Game): click a save.
- The OKE card grid (Select OKE Card, the card grid of Register Member and of the Notes'
  Copy from Card): click a card. Only the two rows in full view; use the wheel to scroll.
- Register Member (Test Program → Select OKE to Test, Team Formation): point at the
  First / Second / Third OKE slot to move to it, click it to pick a card for it. While
  you change the formation (triangle), click a square of the small 3 x 3 grid at the
  top right to move the OKE there. The wheel changes the team (up / down) as the pad does.

- Select Map: click a picture to move the cursor to it, click the cursor's own picture
  to choose that map. Shift + wheel (or a tilting wheel) moves left / right.
- Select Opponent (Battle Arena) and Select Team (Battle Arena, Team Formation, Test
  Program): point at an entry to move to it, click it to pick it.
- OKE Configuration → Hardware: point at a part in a parts list (Body, CPU, Weapon 1...)
  to see it, click it to fit it (a weapon then opens Ammo Amount: wheel up / down, then
  click or Enter). Energy / Output: click or hold the left button on the gauge to set
  the value there. Privacy Level: point at Public / Private, click to choose.
- OKE Configuration → Notes: click a cell (a note's symbols or its text) to move there,
  click the cursor's cell again to edit it (circle). The Notes menus and the template
  file list take point and click; so does the symbol keyboard (click a key to press it).
  Marking notes for Move / Copy / Delete is still the triangle key.
- OKE Configuration → OKE Customization: in Paint Pattern point at 1-4 to try it, click
  to choose; in Polish point at a level, click to choose. Main / Accent Color: see
  [mouse-emblem-editor.md](mouse-emblem-editor.md) (the same colour window).
- OKE Configuration (top menu, Hardware, parts lists, OKE Customization): **left drag**
  on the OKE in the background turns it, as the stick does: see
  [mouse-oke-view.md](mouse-oke-view.md).
- OKE Configuration → Snapshot: **left drag** turns the OKE, **right drag** moves it,
  the **wheel** zooms (up in, down out). Here the right button and the wheel belong to
  the picture, so leave with Esc / cross on the keyboard or pad, and keep it with
  Enter / circle.
- System → Sound Levels: point at BGM / SE / VOICE to move there; click or hold the left
  button on a bar to set the level there.
- System → Customize Music: point at a list (Battle Mode, OKE Setup, Battles), click to
  open it. In the track list point at a track to move to it, click it to tick or untick
  it (triangle). Keep the ticks with Enter / circle, play a track with square.
- System → Replay → Play Replay (and saving a replay): point at a file, click to load
  it (or save over it); click Yes / No / Close in its questions.
- Select Replay Folder (the turning row of folders): click a folder to turn it to the
  front (one step at a time), click the front folder to open it (or to make a new
  folder, on New File).
- Matchmaking:
  - Select Match Card: point at a card to move to it, click it to pick it.
  - Select Team: point at a team to move to it, click it to enter or unregister it
    (triangle); keep the choice with Enter / circle.
  - Rules → Match Time (and the off-map time): click the arrows above and below the
    number (the wheel works too).
  - Rules → Damage Settings: point at a row, click On or Off.
  - Map → Select Map: click a picture to move to it, click the cursor's picture to mark
    it for the random choice (triangle); keep with Enter / circle.

**Not yet:** View Match Chart's league table cursor. The chip grid (Software Setup) and its
menus: [mouse-chip-grid.md](mouse-chip-grid.md). The emblem editor:
[mouse-emblem-editor.md](mouse-emblem-editor.md).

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
- The wheel means up / down everywhere except Snapshot (zoom); Shift + wheel gives
  left / right (Select Map's row of pictures).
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
  `src/game/team_members.c` (Register Member slots and formation), `src/game/team_card.c`
  (Select Team), `src/game/battle_menu.c` (Select Map, Select Opponent, Sound Levels),
  `src/game/oke_menu.c` (parts lists, gauge, Privacy Level, Snapshot), `src/game/oke_view.c`
  (`oke_snapcam_mouse`), `src/game/oke_notes.c`, `src/game/oke_custom.c` (Paint Pattern,
  Polish), `src/game/bgm_custom.c` (Customize Music), `src/game/replay_files.c`,
  `src/game/replay_folders.c`, `src/game/matchmake.c`.
- Test: `ctest -R mouse_input` (`tests/mouse_input_test.c`). For scripted runs:
  `chexa-pc --mouse N X Y`, `--click N X Y left|right|middle`, `--wheel N D` (X, Y in
  PSP pixels, N a displayed frame, D notches, up positive).
