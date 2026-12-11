# Turn the OKE in OKE Configuration with the mouse

**Not in the PSP game.** The port's addition (2026-12-11).

## What it does

In OKE Configuration, the big OKE model in the background can be turned with the
mouse: press the **left mouse button** on the OKE, hold it, and drag. It turns the same
way as the analog stick / **IJKL** keys already turn it, and it stays where you leave
it (as the stick's turn does).

## How to use it

| Action | What happens |
|---|---|
| **Left button** held on the OKE, drag **right / left** | The camera goes round the OKE (as stick right / left, **L / J**) |
| **Left button** held on the OKE, drag **down / up** | The camera tilts (as stick down / up, **K / I**) |
| Let go | The OKE stays turned |

- The drag area is the open space right of the menu column, under the title band and
  above the key guide line. Menus, the OKE card window, the weight and part windows and
  the other windows drawn over the model keep working as before: a press on them doesn't
  turn the OKE.
- While you drag, the pointer can pass over the menus without moving the menu cursor.
- Speed: 0.01 radian (about half a degree) per screen pixel of the PSP-size screen (480 x
  272), as Snapshot's left drag. The tilt stops at the same limits as the stick.

## Where it works

The screens of OKE Configuration where the stick turns the OKE:

- the top menu (Select OKE Card, Hardware, Software, ...),
- Hardware and its parts lists (Body, CPU, Armor, Weapons, ...),
- Energy Rate / Engine Output sliders,
- Privacy Level,
- OKE Customization (Paint, Main / Accent Color, Polish).

Not here: Software Setup, Notes, Name OKE (keyboard open), Select OKE Card's card grid,
Emblems (has its own drag, see [mouse-emblem-editor.md](mouse-emblem-editor.md)) and
Snapshot (its own left / right drag and wheel, see [mouse-menus.md](mouse-menus.md)).

## Code

- `src/game/oke_view.c`: `oke_view_mouse_area` / `oke_view_mouse_cover` /
  `oke_view_mouse_turn`; the drag is read in `oke_view_input`.
- `src/game/oke_menu.c`: `view_takes_mouse`, the area after the OKE is drawn, covers
  on the windows; `src/game/oke_custom.c`: covers on its windows.
- `src/game/mouse.c`: `mouse_target_drag` (a drag that started there doesn't move other
  items' cursors by hover).
- Test: `ctest -R oke_view` (the "mouse turn" lines).
