# Chip Grid Library

**Not in the original game.** The PC port adds a library where you can keep whole chip
programs ("chip grids") and load them into any OKE later. Each saved grid has a name,
a number and a note of any length.

The game has its own ways to reuse chips: **Paste Macro** (a block of chips) and **Copy
from Card** (the program of another OKE card in the same save). The library is
different: it keeps the whole program (main program, both sub-programs, start
locations and counter names) outside the save, so it works across saves, Story and
Battle Mode, and survives deleting the OKE.

## Where it is

**OKE Configuration > Software > Chip Grid Library** (the last item of the Software
Setup menu).

## The screen

- **Top left, the size tabs:** **All**, **16c**, **36c**, **100c**, **323c**. Grids are
  grouped by their **Memory Capacity**, the cells of the CPU they were saved from:

  | Tab | CPU program | Colour |
  |---|---|---|
  | 16c | 4 x 4 main program | silver |
  | 36c | 6 x 6 main program | cyan |
  | 100c | 10 x 10 main program | purple |
  | 323c | 15 x 15 main program + two 7 x 7 sub-programs | orange |

  The library opens on the tab of the OKE you are editing (or on **All** when that tab
  is empty).
- **Left, the list:** one box per grid with its **number** (the order grids were saved
  in), its **name** and a **badge** with its size (`36c`) in the tab's colour.
- **Right, the note** of the grid under the cursor. Long notes scroll.
- **Bottom, the details** of the grid under the cursor:
  - **Memory Capacity** (`16c` / `36c` / `100c` / `323c`), and **fits** or **too big**
    for the OKE you are editing;
  - **Saved**: the date and time it was saved (your PC's clock);
  - **From**: the name of the OKE it was saved from;
  - the number of chips of each kind, in the chips' own colours: **Process** (gold),
    **Dir-Order** (green, Direction Order), **Act-Order** (blue, Action Order),
    **Cond-Branch** (red, Conditional Branch). Which chip is which kind comes from the
    game's own table, the same one that sorts the chip picker's pages;
  - **Total** chips, and for 323c grids whether the sub-programs have chips.

## Buttons and keys

The keyboard keys are the port's defaults; if you changed them in `controls.ini`, use
yours.

### In the list

| PSP button | Keyboard | Gamepad (8BitDo / Xbox layout) | What it does |
|---|---|---|---|
| Up / Down | Arrow keys | D-pad (or left stick) | Choose a grid: its note and details show at once |
| L / R | Q / W | LB / RB | Change the size tab |
| SQUARE | A | X (west button) | **Save** this OKE's chip grid as a new entry |
| CIRCLE | Z or Enter | B (east button) | **Load** the grid into this OKE (asks Yes / No first) |
| TRIANGLE | S | Y (north button) | **Menu**: Rename, Edit Note, Overwrite, Delete |
| CROSS | X or Backspace | A (south button) | Back to the Software Setup menu |
| SELECT held + Up / Down | Right Shift + arrow keys | Select (Back / View) + D-pad | Scroll a long note |

The key guide line at the bottom of the list shows the PSP buttons, and the window's
title bar shows their PC keys.

### Mouse

| Mouse | What it does |
|---|---|
| Point at a grid | Selects it: its note and details show (as with the pad) |
| Left click a grid | Load it (the Yes / No question comes first) |
| Left click a tab | Change the size tab |
| Wheel over the list | Up / down |
| Wheel over the note | Scroll the note |
| Right click | Back (CROSS) |
| Menu and questions | Point and click, as in every other menu |

### Saving a grid

1. Press **SQUARE** (A on the keyboard).
2. Type a name (up to 40 characters) on the PC keyboard or with the on-screen keyboard,
   then **Enter** (or START). Leave it empty to use the OKE's name. **Escape** (or
   CROSS) cancels: nothing is saved.
3. The **note** opens on the right **every time**. Type as much as you like, or close
   it at once to leave it empty. The grid is already saved; closing the note saves the
   note too.

### Writing the note

The note has **no length limit** and can have many lines. While it is open the box
turns pale yellow and a blinking cursor shows where text goes.

| PC keyboard | What it does |
|---|---|
| Letters, digits, space, punctuation | Typed at the cursor |
| **Enter** | New line |
| **Backspace** / **Delete** | Delete before / after the cursor |
| Arrow keys | Move the cursor |
| **Home** / **End** | Start / end of the line |
| **Page Up** / **Page Down** | A page up / down |
| **Tab** | Four spaces |
| **Ctrl+V** | Paste (several lines are kept) |
| **Ctrl+Enter** or **Escape** | **Done**: the note is saved |

| Gamepad (PSP button) | What it does |
|---|---|
| D-pad | Move the cursor |
| L / R | A page up / down |
| CIRCLE | Open the on-screen keyboard; its text goes in at the cursor |
| TRIANGLE | New line |
| SQUARE | Delete the character before the cursor |
| START or CROSS | **Done**: the note is saved |

While the note is open the keyboard types: keys such as Z, X, A or S type their letter
instead of pressing a PSP button. Only the characters the game's font has can be
typed (plain English letters, digits and the usual punctuation).

### Loading a grid

Choose a grid and press **CIRCLE** (or click it), then **Yes**. The OKE's whole
program is replaced and you are back in the Software Setup menu; the help line says
what was loaded. **Undo** in the Software Setup menu takes it back (until the next
change).

If the grid's size is different from the OKE's CPU, the port uses the game's own
**Copy from Card** rule:

- **A smaller grid into a bigger CPU** (for example 36c into 100c): the chips go into
  the top-left corner of the program, the rest stays empty. No warning.
- **A bigger grid into a smaller CPU** (for example 100c into 36c): the question
  warns that chips outside the CPU's area will be lost. With **Yes** they are cut, and
  the sub-programs are left out when the CPU has none.

The saved grid itself never changes when you load it.

### The menu (TRIANGLE)

- **Rename**: type a new name (the old one is there to edit).
- **Edit Note**: opens the note.
- **Overwrite**: after a Yes / No question, replaces the saved grid with this OKE's
  program. The name, number and note stay; the date, source and size are updated, and
  the note opens as after any save.
- **Delete**: after a Yes / No question, deletes the grid's file. This can't be
  undone.

## Where the grids are saved

In the port's data folder, beside `CarnageHeartEXA-PC.exe`:

```
data\chip-library\grid-0001.txt
data\chip-library\grid-0002.txt
...
```

One file per grid, numbered like the list. They are plain text: the name, date, source
and note can be read in any text editor, and the program is a block of hexadecimal
numbers. Copy the folder to another PC (or share a single file) to take the grids with
you. The files are yours: they are never written into the save, the repository or the
game's folder. With `CHEXA_DATA` set, they go in that data folder instead (see
[portable-install.md](portable-install.md)).

A new grid gets the number after the highest one in the folder, so deleting the newest
grid frees its number again.

## Limits

- Up to 999 grids.
- The list shows 5 grids at a time; the number tells their saving order.
- Clicking in the note does not move its cursor (use the arrow keys).
- A note with more than 16384 lines shows only its first 16384 (the file keeps it all).
- The layout, colours and texts are the port's (the game has no such screen); the boxes
  use the game's Match Card header picture, and the scroll bars, questions and menus
  are the game's.
