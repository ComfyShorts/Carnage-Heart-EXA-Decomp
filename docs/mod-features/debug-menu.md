# The game's debug menu (`--debug-menu`)

## What it is

The PSP game still has the developers' debug menu in its code (`CDebugMenu`). The
retail game never shows it: the root screen (`FUN_088f1d98`) would open it only after
the game flow ends, which never happens in normal play. The port can open it on
purpose, as a starting point. **This is not something the PSP game lets you do**, so it
counts as a port feature.

The menu is the game's own: white 8 x 8 letters (the game's debug font, read from your
`EBOOT.elf`) on black, a `*` at the left of the chosen item, and the item names read
from the EBOOT. Nothing is copied into the repo.

## How to open it

Start the port with the `--debug-menu` option. On Windows, in the folder with the game:

```
CarnageHeartEXA-PC.exe --debug-menu
```

(You can make a shortcut to `CarnageHeartEXA-PC.exe` and add ` --debug-menu` at the end
of its "Target" box.) The game skips the title and opens the menu. Without the option the
game starts as usual.

## Buttons

The defaults (yours if you changed `controls.ini`):

| PSP button | Keyboard | What it does |
|---|---|---|
| Up / Down | arrow keys | Move the `*` (it wraps from the last item to the first) |
| Circle | the key you use for circle | Open the item, or its sub-menu |
| Cross | the key you use for cross | Back to the menu above; on the top menu, leave the menu and start the game (the title) |

There are no sounds, as in the game.

## What works

| Item | In the port |
|---|---|
| SYSTEM | Opens its sub-menu (MODEL, PRIM, SPRITE, UTILITY, PAD, FONT, CHIP, EFFECT, OKE VIEW, GIM IMAGE VIEWER, ADHOC); **MODEL**, **PRIM**, **SPRITE**, **PAD**, **FONT**, **CHIP**, **EFFECT**, **OKE VIEW**, **GIM IMAGE VIEWER**, **ADHOC** and **UTILITY** (OSK, MSGDIALOG) work (see below), the others aren't ported yet |
| LAND | Opens its sub-menu: **STAGE OBJECT EDIT** and **STAGE GENERATE** both work (see below) |
| ENTRANCE | Starts the game from the title, as normal. It doesn't come back to the menu |
| DESIGN | Opens OKE Configuration with a Battle Mode game's set-up; cross out of it comes back to the menu. Start Test Program isn't run from here |
| BATTLE MODE | Opens the Battle Mode top menu with a Battle Mode game's set-up; leaving it (back to the title) comes back to the debug menu (by the code; not tried yet) |
| SOUND TEST | Opens its sub-menu: BGM TEST, SE TEST and VOICE TEST work (see below) |
| DIALOG TEST | Works (see below) |
| BRIEFING | Sets the save up for Story Mode at step 85 (one past the last step), with every menu item, every part, the first 14 maps and 32 OKE cards, then opens the Story Mode hub (see below) |
| NET PLAY TEST | Opens Network Play's lobby with a Battle Mode game's set-up (see below) |
| OKE EDIT | The developers' OKE editor. Its frame (the GLOBAL menu, LOAD, the view with its camera, END), COLOR, EQUIPMENT, EXT, WRITE, ASSEMBLY, MOTION and MOTION_TEST work (see below). ACTION isn't ported yet |
| BATTLE SCENE | **Not ported yet** |
| ADV TEST | Compiled out of the retail game (it does nothing there either) |
| ADV DEBUG FLAG | Works: three debug switches (see below). An earlier version of this page said it calls an empty function: that was a misread (the call target is relative and is the tool's own set-up) |

An item that isn't ported shows "(not ported yet)" at the top right and stays on the
menu. The tools come one at a time in later pull requests.

## SYSTEM > MODEL

A model viewer for the developers. It reads a list of model files from `model.txt`,
which isn't on the game disc, so in the game (and the port) it shows only an **empty dark
blue screen**. **Cross** (a fresh press) goes back to the SYSTEM list. The d-pad would turn
a loaded model; with nothing loaded it does nothing. The list and the viewer that a
`model.txt` would open aren't ported (no disc has the file to test them with).

MODEL also sets the screen's clear colour to that dark blue, and nothing in the game sets
it back, so after MODEL (or SPRITE, FONT or CHIP) the debug menu itself and the other tools are drawn
on dark blue until you restart. That is the game's behaviour, kept on purpose.

## SYSTEM > PRIM

A primitive test for the developers: four plain white shapes in a row (a cube, a
pyramid, a sphere and a wire box, the game's `common/simple.gmo`) on a 16 x 16 white
line grid, seen by a camera 16 units back. At first the camera looks straight along the
grid, so the grid is a single line and the wire box is half off the right edge.

| What | Pad | Keyboard (default mapping) |
|---|---|---|
| Tilt the view (turn about the x axis) | Left stick up / down | **I / K** |
| Turn the view (about the y axis) | Left stick left / right | **J / L** |
| Back to the SYSTEM list | **Cross** (a fresh press) | **X** or **Backspace** |

(Keys as bound by default; rebinding in the F1 Controls page changes them.)

The stick must be pushed more than halfway (the game's dead zone); the view turns at one
radian a second for as long as you hold it. The game turns lighting off for the shapes
and the grid, so they show as flat silhouettes in their material colour (white). The
sphere is made of curved (Bezier) patches, which the port's renderer draws from this
version on. Not compared with PPSSPP: the retail game has no way into its debug menu.

## SYSTEM > SPRITE

A 2D sprite test for the developers, on a dark blue screen: the ARTDINK logo
(`title/logo_a.gim`) drawn twice. A small copy at half size sits near the top left, at
(16, 16). Over it, a half-transparent copy of the middle of the logo is stretched to the
logo's full size from the top-left corner. Nothing moves. **Cross** (a fresh press) goes
back to the SYSTEM list. Not compared with PPSSPP: the retail game has no way into its
debug menu.

## SYSTEM > FONT

A text test for the developers, on a dark blue screen: the game's font draws a block of
Japanese text (the screen's own instructions, written into the game for its developers),
then a row of half-width katakana, two rows of digits and a few kanji. Each button
changes one thing; every press takes effect at once.

| What | Pad | Keyboard (default mapping) |
|---|---|---|
| Turn the text a quarter counterclockwise (4 directions) | **Circle** | **Z** or **Return** |
| Wrap the text inside the screen, on / off | **Triangle** | **S** |
| More space between characters and lines (0-16, then back to 0) | **Square** | **A** |
| Bigger characters (+2, from 8 to 72, then back to 9) | **R** | **W** |
| Next colour (white, red, green, blue, near black) | **L** | **Q** |
| Everything back to the start | **SELECT** | **Right Shift** |
| Freeze the text as it is now / unfreeze | **START** | **Space** |
| Back to the SYSTEM list | **Cross** (a fresh press) | **X** or **Backspace** |

(Keys as bound by default; rebinding in the F1 Controls page changes them.)

- **The four directions:** left to right from the top left (the start); bottom to top
  from the bottom left, characters turned; upside down, right to left from the bottom
  right; top to bottom from the top right, characters turned the other way.
- **Wrap** keeps the text inside the screen: a character that would pass the edge starts
  the next line, and the text stops where a next line wouldn't fit. Without it, long
  lines run off the screen. A Japanese comma or full stop may hang past the edge, as the
  game allows.
- **Freeze** (START) records the text's drawing once and then repeats that recording, so
  later changes don't show until START is pressed again.
- The instructions also say left / right change the font, but the game's own code only
  ever moves the font number toward 0, so left / right do nothing; the port does the
  same.
- Two of the half-width katakana (ｶ and ｸ) draw as other symbols (they look like € and
  §); that is what the font sheet on the disc holds at those places, as far as the port
  reads it (the lookup is the game's, `FUN_08b14ef8` and `FUN_08b15ba0`).
  Not compared with PPSSPP: the retail game has no way into its debug menu.

## SYSTEM > CHIP

A test of one program chip, on a dark blue screen. The game draws the chip with five
pictures from a `parts/test/` folder that **isn't on the retail disc**. When a picture is
missing, the game binds a built-in 1 x 1 white texture instead. So, in the game and in
the port, the chip shows as **plain white blocks**: a 64 x 64 square at (208, 104), with
white bars where its arrows go. The real chip pictures (the ones Edit Chips uses) are
elsewhere on the disc, and this tool doesn't look there.

| What | Pad | Keyboard (default mapping) |
|---|---|---|
| Previous / next chip type (1 to 0x35, round) | **Left / Right** | **Left / Right arrows** |
| Turn the exit arrow (8 directions) | **L** | **Q** |
| Turn the branch arrow (8 directions) | **R** | **W** |
| Switch the chip's "connected" flag (bit 6) | **Triangle** | **S** |
| Cursor on / off | **Circle** | **Z** or **Return** |
| Back to the SYSTEM list | **Cross** (a fresh press) | **X** or **Backspace** |

(Keys as bound by default; rebinding in the F1 Controls page changes them.)

- A chip type with no branch shows no branch bar; the Return type (0x35) shows no bars.
- Turning the flag off makes the game draw its "?" mark, which is also a white 64 x 64
  block in the same place, so nothing visible changes.
- The cursor is drawn at its picture's size, which is 0 with no picture, so it never
  shows.
- Owner's choice (2026-12-25): show what the disc really gives, not the Edit Chips
  pictures. Read from the game's code; not compared with PPSSPP (the retail game has no
  way into its debug menu).

## SYSTEM > EFFECT

A player for the battle's 49 model effects (muzzle flashes, hits, explosions, smoke,
dust and so on, the game's `effect/ef_*.gmo` files), on the same 16 x 16 line grid and
camera as PRIM. A small axis marker shows where the next effect plays: a red line along
x, a blue one up (y) and a green one along z, each 1 unit long. The top left reads
`EFFECT n NUM m`: the effect picked (0 to 48) and how many are playing.

| What | Pad | Keyboard (default mapping) |
|---|---|---|
| Previous / next effect (0 to 48, round) | **L / R** | **Q / W** |
| Play the effect at the marker (repeats while held) | **Circle** | **Z** or **Return** |
| Stop every effect | **Triangle** | **S** |
| Move the marker up / down (y) | **Up / Down** held | **Up / Down arrows** |
| Move the marker right / left (x) | **Right / Left** held | **Right / Left arrows** |
| Tilt / turn the view | Left stick | **I / K**, **J / L** |
| Back to the SYSTEM list | **Cross** (a fresh press) | **X** or **Backspace** |

(Keys as bound by default; rebinding in the F1 Controls page changes them.)

- The marker moves 1 unit a second. The game also moves it along z while Up or Down is
  held together with Cross, but Cross also ends the tool, so in practice that never
  happens; the port keeps that as it is.
- An effect whose animation doesn't repeat disappears when it ends; one that repeats
  plays until Triangle. Up to 512 play at once (the game's limit); more presses do
  nothing.
- The view starts edge-on to the grid, as in PRIM; tilt it with the stick to see the
  grid.
- The billboard effects (the battle's fire, number 49 and up) can't be picked: the game
  stops at 48 here.
- Differences from the game, kept on purpose or not known:
  - The game runs this tool at 30 frames a second; the port keeps its 60 (as in its
    battles). Effects play at the same speed either way, only smoother.
  - The effects are drawn exactly as the port's battle draws them (lit with all lights
    off and a white ambient). The game's scene here has a dim grey ambient (0x404040)
    and one light; whether the game's effect drawing uses them wasn't read, so the
    effects may be brighter here than in the game.
  - Not compared with PPSSPP: the retail game has no way into its debug menu.

## SYSTEM > OKE VIEW

OKE card 1's OKE standing in the middle of the same 16 x 16 line grid, with the same
camera as PRIM. With the debug menu's own save that's the test card AYA-00 (body 4, its
default parts). The OKE is set up as a battle sets it up (its paint, colours, weapons,
emblem and polish), lit by a dim grey ambient and one white light from above, left and
in front.

| What | Pad | Keyboard (default mapping) |
|---|---|---|
| Tilt / turn the view | Left stick | **I / K**, **J / L** |
| Back to the SYSTEM list | **Cross** (a fresh press) | **X** or **Backspace** |

- The OKE doesn't move and doesn't run its program: the game turns both off when it
  builds this OKE. It stands in its default pose (pose 0), as a battle OKE does before
  its first move.
- The camera starts 16 units in front at ground height, so you see the OKE's legs and
  the grid edge-on; tilt with the stick to see more.
- No card 1 (an empty card): only the grid.
- Differences from the game, kept on purpose or not known:
  - The scene's culling and depth settings weren't read; the port uses PRIM's.
  - Not compared with PPSSPP: the retail game has no way into its debug menu.

## BRIEFING

Opens the Story Mode hub (Lesson, OKE Configuration, Team Formation, Battle, Shop,
System Menu) with a made-up save, as the game's code sets it:

- Story step 85, one past the last step, so there is no lesson or mission to play:
  Battle > Mission is greyed and the Lesson list is empty.
- Every menu item is switched on with the "NEW" mark, except a few the game leaves off.
- Everything in the Shop is owned except three "Other" items, which are for sale; the
  first 14 maps; 32 OKE cards.

It is the normal hub, with the normal buttons. In Story Mode the hub only ends when a
story step is done, and at step 85 there is none, so it doesn't come back to the debug
menu: close the port to leave. The save changes are only in memory unless you save
from the System Menu (don't, if you care about that save slot).

- Differences from the game, kept on purpose or not known:
  - The game also sets three words the port doesn't keep (the same ones DESIGN sets),
    clears the hub's title stack and makes a memory area for the briefing. None of them
    changes what you see in the port.
  - Not compared with PPSSPP: the retail game has no way into its debug menu.

## SYSTEM > GIM IMAGE VIEWER

A viewer for the game's 754 interface pictures (the window frames, buttons, icons and
backgrounds of `parts/`), one at a time in the top left corner, on a white screen. The
top left reads `ID : n`, the picture's number (0 to 753). It opens on picture 134.

| What | Pad | Keyboard (default mapping) |
|---|---|---|
| Previous / next picture (stops at 0; after 753 back to 0) | **L / R** | **Q / W** |
| Bigger / smaller (x0.1 a press, from x0.3 to x3) | **Circle / Triangle** | **Z** or **Return** / **S** |
| Next background colour (white, grey, black, red, green, blue) | **Square** | **A** |
| Move the picture (1 pixel a frame) | **D-pad** held | **Arrow keys** |
| Back to the start (place, size, white) | **SELECT** | **Right Shift** |
| Back to the SYSTEM list | **Cross** (a fresh press) | **X** or **Backspace** |

(Keys as bound by default; rebinding in the F1 Controls page changes them.)

- The `ID` line is in white, so on the white start colour you can't read it: press
  Square for grey or black. It shows the number from the frame before (the game prints
  it before reading the buttons).
- L / R show the new picture at its own size, but the size factor is kept: the next
  Circle or Triangle goes on from where it was.
- The background colour stays after you leave, so the debug menu's white letters can
  be on white too. Square in the viewer or another tool that sets a colour (MODEL,
  SPRITE, FONT) changes it. The game does the same.
- A number with no picture on the disc shows nothing.
- Differences from the game, kept on purpose or not known:
  - The blend the picture is drawn with wasn't read; the port uses SPRITE's (normal
    see-through).
  - The port runs the menu at 60 frames a second; the game's speed here wasn't read,
    so moving with the d-pad may be faster or slower than in the game.
  - Not compared with PPSSPP: the retail game has no way into its debug menu.

## SYSTEM > ADHOC

The developers' test of the PSP's ad hoc wireless library (the one Network Play uses).
On the PSP it talks to other PSPs nearby; in the port it talks to other copies of the
port on your home network (or on the same PC). The game shows nothing on this screen,
so the screen stays plain and the port writes what happens to the log (lines starting
`[adhoc]`, in the console or `data/log.txt`).

| What | Pad | Keyboard (default mapping) |
|---|---|---|
| Join the group "TEST00" (when not in it) | **Circle** | **Z** or **Return** |
| Leave the group (when in it) / back to the SYSTEM list (when not) | **Cross** | **X** or **Backspace** |
| Send "0123456789" to everyone in the group | **Triangle** | **S** |
| Read one waiting message (its first 5 letters) | **Square** | **A** |
| Start / stop sending the hello "Hellow World" every second (host) | **R** | **W** |
| Start / stop listening for hellos (client) | **L** | **Q** |

To try it, start two copies of the port with `--debug-menu` (on one PC or on two PCs on
the same network), open SYSTEM > ADHOC in both, press Circle in both, then Triangle in
one and Square in the other: the second copy's log shows
`[adhoc] PDP read 5 bytes from ... "01234"`. R in one and L in the other shows the
hellos arriving (the first, then one in 30).

- Joining shows a box "CONNECTING TO TEST00 ..." for a second. This box is **the port's
  own**: the PSP shows its system network dialog here, which isn't part of the game.
  Cross in the box cancels. If the port can't open its network socket, the box says why;
  Circle or Cross closes it.
- After you leave the group the game deletes its message socket but keeps the old
  number, so it never makes a new one: Triangle and Square fail until you leave ADHOC and
  open it again. The port does the same (the log says "failed (no socket)").
- Nothing picks a partner: the hellos are only heard, no connection is made.
- Windows may ask whether to let the port use the network the first time; allow it for
  private networks. The port uses UDP port 47102. Two copies on one PC work even if the
  prompt isn't answered; between two PCs the copies probably need to be allowed.
- Tested on Windows with two copies on one PC (2026-12-25). Two PCs: **not tested**.
- Differences from the game, kept on purpose or not known:
  - The PSP's network dialog and how long it stays weren't read (firmware): the port's
    box and its 1 second are made up.
  - The members are copies of the port, found by UDP broadcast, not PSPs. Each copy makes
    up its own 6-byte address each time it joins.
  - The game starts two client contexts on the same matching port with L; the port has
    one listener. Whether the second start succeeds on a PSP wasn't checked.
  - When the port leaves the group, its matching stops too; what the PSP's matching does
    after leaving wasn't read.
  - Not compared with PPSSPP: the retail game has no way into its debug menu.

## SYSTEM > PAD

A button tester. Five rows, each with a label on the left; a button's short name
(SE, ST, UP, RI, DO, LE, L, R, TR, CI, CR, SQ, IN, HO) shows on a row while that row's
state is true:

| Row | Shows a button when |
|---|---|
| Push | it is held down |
| Up | it was let go this frame |
| One | it was pressed this frame |
| Repeat | the auto-repeat fires (the first press, then again while held) |
| Delay | the game's fourth kind of press; the port shows a fresh press here (what the game means by it wasn't read) |

**Cross** (a fresh press) goes back to the SYSTEM list. Use it to check your keyboard or
pad mapping: the names are the PSP buttons the port sees.

## SYSTEM > UTILITY

A sub-menu of the PSP's system dialogs:

- **OSK** opens the text keyboard on "CarnageHeart" (12 characters at most). Type with
  the pad or the PC keyboard; **Start** (or Enter) accepts, **cross** (or Escape)
  cancels, and either goes back to the list. What you accept is kept: the next OSK starts
  from it (until the game closes). The game's keyboard has a Japanese title; the port's
  keyboard draws English letters only, so it shows none.
- **MSGDIALOG** shows an error message, then a yes / no question, over and over:
  1. "ERROR 80110301" (the PSP's code for "no Memory Stick" when loading). **Circle**
     or **cross** closes it.
  2. The game's system message "Failed to load the Installed Data. Loading from
     UMD(R)." with **YES** and **NO**. **Left / right** move between them (it starts
     on YES), **circle** picks, **cross** is back.
  3. YES starts again at step 1. NO or back goes back to the list.

  | What | Pad | Keyboard (default mapping) |
  |---|---|---|
  | Close the error / pick YES or NO | **Circle** | **Z** or **Return** |
  | Close the error / back (same as NO) | **Cross** | **X** or **Backspace** |
  | Move between YES and NO | **Left / Right** | **Left / Right arrow** |

  Both boxes are **the port's own**: on a PSP these are the system's message dialogs,
  drawn by the firmware, not by the game. So the look is made up, the error box shows
  only the code (the firmware's wording for it isn't in the game), and the game's
  registered sign shows as "(R)" in the debug font. Circle as "pick" follows the port's
  other stand-ins (the PSP uses the system's enter-button setting). Not compared with
  PPSSPP: the retail game has no way into its debug menu.

## ADV DEBUG FLAG

Three lines in the small debug font on a black screen, with a `*` in front of the
chosen one:

    TUTORIAL COMPLETE      [NORMAL]
    TUTORIAL MUST VICTORY  [OFF]
    SCENARIO MUST VICTORY  [OFF]

- **Up / down** (they repeat when held) move the `*`, wrapping round.
- **Circle** (repeats too):
  - on the first line steps NORMAL, COMPLETE, INITIALIZE and back to NORMAL. COMPLETE
    also sets two words of the save's system data to 11 and 1, and INITIALIZE sets them
    to -1 and 0 (the game's own code, read from the machine code). What the game uses
    those two words for is **unknown**: the only code found that reads them copies them
    from one save to another or raises the first one when system data is saved. Nothing
    you see changes.
  - on the other two lines switches ON / OFF.
- **Cross** (a fresh press) goes back to the menu.

The three switches keep their values until the port closes, as in the game (they start
at NORMAL / OFF / OFF). Nothing else in the game's code reads them (a search of the
machine code for their addresses finds only this tool), so in the retail game, and in the
port, they do nothing beyond showing their value. The system data words change in memory
only, unless the game's save is written later.

- Not compared with PPSSPP: the retail game has no way into its debug menu.

## OKE EDIT

The developers' OKE editor. It edits the same body files the game plays from (one per
OKE type on the disc), so it works with the retail data. Its frame, the COLOR,
EQUIPMENT, EXT and WRITE tools and the first part of ASSEMBLY are ported; the rest come
in later pull requests (the plan is in `docs/DESIGN.md`).

It opens in **LOAD**: the 37 OKE types by their short file names (OT2, NEG, JE ...) in
two columns, with `PATTERN n` (the paint pattern) at the top.
- **Up / down** move the `*`, **left / right** change column (where the other column
  has that row), and each move sets the pattern back to 0.
- **L / R** step the paint pattern.
- **Circle** asks "Load OKE. Progress that is not saved will be lost. OK?". Yes loads
  the OKE with the paint colours, polish and weapons its file gives, and goes to the
  GLOBAL menu. No goes back to the list.
- **Cross** or **select** leave LOAD without loading.

The **GLOBAL** menu lists the editor's tools. Up / down move the `*`; circle opens the
tool. All but ACTION work; ACTION shows `(NOT PORTED YET)` at the top right.

Each of COLOR, EQUIPMENT and EXT lists its values with a `*` on the chosen row. **Up /
down** move the `*` (wrapping) and **left / right** change the value; holding them
repeats. They do nothing in the camera mode.

- **COLOR**: the main and accent colours (R, G, B each 0-100) and SPECULAR (the polish,
  0-4) of the loaded OKE, which is repainted as you change them. **Circle** keeps the
  new paint; **cross** or **select** put the old paint back. Both go back to GLOBAL.
- **EQUIPMENT**: the five weapon slots as `WEAPON n` (the weapon's number, 0-59; an
  empty slot has no text, only the `*`). The OKE drawn shows the weapons as you change
  them; a step down or up from an empty slot gives weapon 59. **Cross** or **select**
  keep the weapons. **Circle** also goes back, but the editor's copy of the OKE keeps
  its old weapons (the drawn OKE still shows the new ones until the next load). This
  odd circle is the game's own code, not a port bug.
- **EXT**: WEIGHT (50-200, steps of 10), A, B and C (0-99, steps of 10), GRAVITY (A,
  B or C), ALTITUDE (0-100) and FORM (2LEG, 4LEG, HOVER, TANK, FLY). Nothing changes on
  screen here: MOTION's S PLAY and MOTION_TEST move the OKE by them (ACTION
  will too, but isn't ported yet). They stay as set until you leave OKE EDIT, also across loads. **Cross**
  or **select** go back; circle does nothing here.

**ASSEMBLY** edits the loaded OKE's skeleton: its bones (each bone draws one part of
the OKE's model, hangs from a parent bone at an offset) and the bone lists the battle
uses. The top line shows `BONE` (the chosen bone, which the axis markers sit on),
`BONE N` (how many bones), `PRIM N` (always 0: the game's own counter returns 0),
`TURRET` and `BODY` (the bones the OKE turns to aim and is aimed at). The chosen bone
is drawn in red. In the camera mode ASSEMBLY shows nothing and reads no buttons.

- **R + up / down** pick the bone (wrapping). **R + left / right** switch the chosen
  bone between its whole and its broken look (the look isn't saved).
- Its menu lists 16 tools. **Up / down** (without R) move the `*`; **circle** runs the
  tool. **Cross** or **select** leave ASSEMBLY and keep everything you changed, ready
  for WRITE. There is no way to leave without keeping the changes (the game has none).
- **ADD**: a new bone at the end (no parent, part 0, offset 0) with a hit box of size 2,
  chosen at once, and opens PART for it.
- **PART** (`PART n`): **left / right** step the part the bone draws (it is drawn whole
  again). **Circle** goes back to the menu.
- **LINK** (`PARENT n`): **left / right** step the bone's parent (-1 is none). Three
  coloured lines (red x, blue y, green z) mark the parent bone. **Circle** goes back.
- **POS**: the bone's offset from its parent in cm. **Left / right** move x, **up /
  down** move y, **cross + up / down** move z, by 1 cm (10 cm with **L** held); holding
  repeats. **Circle** goes back.
- **BIND**: the bone's turn limits in degrees, as six rows (X MIN, X MAX, Y MIN, Y MAX,
  Z MIN, Z MAX), with three coloured fans on the bone showing them (red x, green y,
  blue z). **Up / down** pick the row, **left / right** change it by a degree (holding
  repeats; a MIN can't go above its MAX, nor a MAX below its MIN), **triangle** sets
  it to 0 and **square** to -180 (MIN) or 180 (MAX). **Cross** asks, in Japanese, "Set
  every part's limits to 45 degrees. The current limits will be lost. OK?" (it starts
  on No): Yes sets -45 .. 45 on every bone. **Circle** goes back to the menu. A change
  made in the same frame as circle or cross is dropped, as in the game. The bone stands
  turned to the chosen row's angle on screen (not at 180 degrees).
- **TURRET** / **BODY**: the chosen bone becomes the turret bone / the body bone.
- **BROKEN**: each bone gets the whole or the broken look at random.
- **DEL**: asks, in Japanese, "Delete the part added last. The part's data will be lost.
  OK?"
  (it starts on No). Yes removes the last bone and its hit boxes; bones hung from it
  move to its parent. It needs at least two bones.
- **BBOX** (`BBOX INDEX n`): the hit boxes. While the list is up, every hit box of the
  OKE is drawn as a wire box, coloured by its HARD number (0 blue, 1 green, 2 yellow).
  **Left / right** pick one of the chosen bone's boxes (no wrap), **circle** edits it,
  **triangle** adds a box of size 2 m on the bone, **square** deletes the box at once,
  without asking (a bone's only box can't be deleted), **cross** goes back to the menu.
  An OKE holds at most 32 boxes.
  - Editing shows the box and three coloured lines at its centre. **Left / right** move
    it on x, **up / down** on y, **cross + up / down** on z, by 5 cm; with **L** held
    the same buttons change its size (never below 0). Holding repeats. Here cross + up
    lowers z, the other way round from POS, as in the game. **Square** steps HARD
    0, 1, 2. **Circle** goes back to ASSEMBLY's menu (not to the BBOX list, as in the
    game). What HARD does in battle wasn't read for this tool.
- **WEAPON**, **ATTACK** and **TIPTOE**: three short lists of places on bones, which the
  battle reads from the OKE's file: 6 weapon mounts (its WEAPON2 lines), 4 attack lines
  (ATTACK) and 4 foot points (EARTH). The second line of the screen shows the bones of
  all of them (-1 is none; WEAPON has two bones each). **Left / right** pick one (no
  wrap), **circle** edits it, **square** clears its bone at once, without asking,
  **cross** goes back to the menu. In WEAPON, **triangle** makes the chosen bone the
  second bone ("move bone").
  - Markers show where they are: the picked one white, the others grey. TIPTOE and
    WEAPON show a small three-line cross (WEAPON a wire box instead when it has a size;
    the sixth weapon has no marker, as in the game), ATTACK a line from start to end.
  - **Opening an editor puts the entry on the chosen bone at once** (both bones in
    WEAPON), as in the game, so pick the bone first with R + up / down.
  - Editing moves the place by 5 cm with the same buttons as BBOX. With **L** held they
    change WEAPON's size (never below 0) or ATTACK's end point. **Circle** goes back to
    ASSEMBLY's menu.
- **CENTER**: 24 bones, listed at the top (-1 is none). **Left / right** pick one of the
  24 places (holding repeats), **circle** puts the chosen bone in it and goes back to the
  menu, **square** clears it, **cross** goes back.
- **SYMMETRY**: 8 pairs of bones, left and right. **Left / right** pick a pair, **circle**
  puts the chosen bone in as the left one; then pick the other bone with **R + up /
  down** and press **circle** again for the right one, which goes back to the menu.
  **Square** clears the pair, **cross** goes one step back.
- **SCALE**: **left / right** change the factor by 0.01 (holding repeats), **circle**
  multiplies the bones' offsets, the hit boxes, the WEAPON, ATTACK and TIPTOE places
  (each kept to a whole cm) and the poses' places by it, and puts the factor back to 1.
  The parts themselves keep their size, so they move apart or together. There is no
  undo: load the OKE again. **Cross** goes back.
- What the battle does with CENTER and SYMMETRY wasn't read for this tool.
- Port limits: the port draws at most 24 bones, so ADD stops there (the game's limit
  wasn't read). A bone that is its own parent, or hangs in a loop, isn't drawn.

ASSEMBLY shows the OKE without any turn of its bones and with its root bone on the grid,
so its legs are under the grid. It stays that way until MOTION or the next LOAD.

**MOTION** edits the OKE's 512 poses and 256 scripts (a script is a list of commands: a
pose to go to, a push, a shot and so on). The top line shows the chosen pose, script and
bone, and the command list being worked on runs to the right of the menu. You edit a
*work pose* and that *list*; ENTER and S ENTER put them into the OKE, and WRITE saves
the OKE.

- **Up / down** pick a menu item, **circle** does it, **cross** or **select** leave.
- **L + d-pad** picks a pose, **L + R + d-pad** a script (left / right one, up / down
  eight). A green number has something in it.
- **R + up / down** pick the bone (drawn red), **R + left / right** switch its broken
  look.
- **Left / right** pick a place in the list. With **triangle** or **square** held they
  change that command's first or second number (0 to 998).
- **L + circle** puts the chosen pose into the list.

| Item | What it does |
|------|--------------|
| EDIT | Turns the bone and moves the pose: up / down X, left / right Y, **cross** + left / right Z (1 degree); **square** + left / right X, **triangle** + up / down Y, **square** + up / down Z (1 cm). With **L** 10 degrees or 10 cm. It also shows how high each TIPTOE place is. **Circle** goes back (cross alone doesn't) |
| ENTER | Keeps the work pose as the chosen pose |
| PLAY | Takes the chosen pose as the work pose |
| REVERSE | Mirrors the work pose, by ASSEMBLY's CENTER and SYMMETRY lists |
| MIX | Left / right mix the chosen pose into the work pose, 0 to 100 %. Circle goes back and keeps the mix |
| B FLAG | The d-pad picks a bone, circle flags it (grey): a flagged bone is left out of the pose. Cross goes back |
| P DEL | Clears the chosen pose, after a question in Japanese (on No). The question is a longer one when a script uses the pose |
| LOOP to S TYPE | Put that command into the list, before the chosen place |
| ATTR | Left / right change the chosen command's attribute: WEIGHT, ATTR A, B, C or NO (its colour in the list). Cross goes back |
| DELETE | Takes the chosen command out of the list |
| S PLAY | Plays the command list on the OKE (see **S PLAY** below) |
| S ENTER / S LOAD | Keep the list as the chosen script / take the chosen script as the list. An empty list isn't kept |
| S DEL | Empties the chosen script and clears the poses only it uses, after a question in Japanese (on No) |
| MARK | Stands a see-through model at the middle of the grid and sets its size (0.1 to 10): left / right X, up / down Y, **cross** + up / down Z (its text says left / right, as in the game). Circle goes back and takes it away |

**S PLAY** runs the command list on the OKE at 30 frames a second, with the battle's
movement: the OKE walks, jumps and attacks over the grid. Its speeds and place are on
the right (cm, cm a frame, degrees). White points trail each TIPTOE place (red while a
command marks that foot as planted), and an ATTACK command shows the area its line
sweeps. EXT's values change the movement.

| Buttons | What it does |
|---------|--------------|
| **Circle** | Plays the list from the top |
| **Square** | Stops and puts the OKE back in the middle |
| **Cross** | Puts it back and returns to MOTION's menu |
| **Left / right** (held) | Turn the OKE |
| **L** + left / right | SPEED: 1 is normal, 2, 4, 8, 16 and 32 are that many times slower, 0 stands still |
| **L** + circle | One step, with SPEED 0 |
| **L** + up / down | LOOP, 0 to 16: how many times a LOOP command without a count of its own goes back (0 = it doesn't) |
| **L** + triangle | MODE: with the physics, or the poses alone in place |

- The camera doesn't follow the OKE. Press **start** and move it (see the camera mode).
- Not ported: the sounds of footsteps, attacks and SE commands, EFFECT's light, and the
  WEAPON and EVENT commands (they do nothing here).
- Not certain: when an OKE of FORM FLY counts as landed. Not compared with PPSSPP.

**MOTION_TEST** plays the OKE's scripts together, as a battle does: a walk with a shot
over it, an attack that ends the walk, and so on. It has five script numbers, BASE and
1st to 4th. A script MOTION's S ENTER has changed plays as changed.

| Buttons | What it does |
|---------|--------------|
| **Up / down** (before playing) | Pick a row |
| **Left / right** (before playing) | Change its script number, 1 to 256 (1 is the idle script) |
| **Circle** | Plays BASE. A LOOP command without a count of its own goes back 10 times |
| **Up, right, down, left** (while playing) | Start the 1st, 2nd, 3rd or 4th script |
| **L** (while playing) | OVERRIDE off: takes the weapon script's pose off the body |
| **Square** (while playing) | Stops and puts the OKE back in the middle, so the numbers can be changed again |
| **Cross** or **select** | Back to GLOBAL |

- The camera follows the OKE. OVERRIDE 1 means a weapon script (43 to 52) is laid over
  the body's script. To see it with OT2: BASE 2 (a walk), 1st 43 (a shot), 2nd 36 (an
  attack).
- A number without a script does nothing. The game stops with an error there.
- Not ported: the sounds, as in S PLAY. No bullet flies: the editor's OKE has no
  weapons to fire. Not compared with PPSSPP.

**WRITE** asks, in Japanese, "Save the current state. This overwrites the saved data.
OK?" (it starts on Yes). Yes writes the OKE's whole text file: the paint COLOR kept,
the weapons EQUIPMENT kept, ASSEMBLY's bones and lists, and MOTION's poses and
scripts. After ASSEMBLY a bone that holds a weapon is written with the weapon's part,
as the game does.

- **Where it goes (a port choice):** the game writes to `host0:`, the developers' PC,
  which a retail PSP doesn't have. The port writes the file into its own data folder
  instead, at `data/okeedit/<name>.txt` next to the port (for example
  `data/okeedit/ot2.txt` for OT2). It never writes to the disc or the ISO, and it
  overwrites an earlier file of the same name without asking again.
- **Nothing reads it back.** LOAD and battles keep reading the disc's files, as the
  game does, so a written file changes nothing in the game. It is a copy you can look
  at or keep.
- Written before any load, it is the editor's empty start-up OKE (type 10, PD, written as `pd.txt`,
  with no parts, poses or scripts), as in the game.
- The file has the game's own layout. Most of the disc's files come back byte for
  byte; some list a sixth WEAPON line, which the game doesn't write.
- The question uses the game's font (the debug font has no Japanese) in the port's
  plain box, with `[YES] NO` in English.
**END** asks "Finish Editor. Progress that is not saved will be lost. OK?" (it starts
on No); Yes goes back to the debug menu. The next time you open OKE EDIT it starts
afresh, with nothing loaded.

The view: the loaded OKE standing in its first pose on a green grid, with three
see-through axis markers on its root bone. Before the first load only the grid shows.
The camera starts level with the ground, 16 metres in front of the OKE, so the top of
a tall OKE is cut off until you move it.

- **The stick** turns the camera at any time.
- **Start** switches the camera mode on and off. In the camera mode the tools stop,
  the camera's values show at the top, and:
  - the **d-pad** turns the camera (up / down tilt, left / right go round);
  - **square + d-pad** moves the point it looks at left / right and up / down;
  - **cross + up / down** moves that point forward / back;
  - **circle + up / down** moves the camera nearer / further;
  - with **L** held (and not R) each press moves in steps instead: 5 metres, or an
    eighth of a turn.

The dialogs are the PSP's own in the game; the port draws them as plain boxes in the
debug font (left / right choose, circle picks, cross is No). Not ported here: the
battle sound set the game loads when the editor opens (nothing in the frame plays a
sound). Not compared with PPSSPP: the retail game has no way into its debug menu.

## NET PLAY TEST

Sets the save up as DESIGN and BATTLE MODE do (a Battle Mode game with the debug menu's
test teams), then opens **Network Play's lobby**, the same screen as Network Play on the
title (Enter Room, Recruit Team, Recruit Member; select = Connect by Address). It is the
port's normal Network Play between PCs (see `docs/network-play.md`), so it listens on
the home network like that screen does.

Leaving Network Play (cross, then Yes on "End wireless play?", or the end of a session)
comes back to the debug menu on NET PLAY TEST, because in the game the flow just ends
(its mode 0xB) and the debug menu takes over again.

- Not tested: a room or a battle between two PCs started from here. It is the same code
  as Network Play from the title, with the Battle save the set-up makes.
- Not compared with PPSSPP: the retail game has no way into its debug menu.

## DIALOG TEST

A dark blue screen with the line "No.-1:0:0" at the top left (the game prints three
numbers there that nothing in the code read changes, so they stay at -1, 0, 0).
**Circle** opens the game's dialog box with no text and one button (Close); circle
again closes it and opens it again, as the game does. **Cross** goes back to the menu.

## LAND > STAGE OBJECT EDIT

The developers' editor for the hit boxes of the scenery (rocks, buildings and pieces of
rubble). It shows one object with its boxes on a 36 m grid. Its texts are in Japanese,
read from your copy of the game.

To see something: **cross** (system menu), second row (file), first row (load), pick a
stage, pick a model, then Yes.

**The editing view**

| PSP button | What it does |
|---|---|
| Left / Right, Up / Down (hold to repeat) | Move the selected box 5 cm across / away and nearer |
| Triangle (held) with Up / Down | Move it 5 cm up / down |
| Triangle (held) with Left / Right | Turn it 2 degrees |
| L (held) with Left / Right, Up / Down | Change its width / depth by 5 cm |
| L and Triangle (held) with Up / Down | Change its height by 5 cm |
| R | Select the next box |
| Cross | The system menu |
| Square | The edit menu (with an object loaded) |
| Stick | Turn the view (works all the time) |

The keyboard keys are the ones you use for these PSP buttons in the game (F1, Controls).

**The system menu** (circle opens a row, cross goes back)

| Row | What it does |
|---|---|
| 1. Camera | Up / Down raise and lower the view, Right / Left go farther / nearer |
| 2. File | Load (stage, then model) and Save |
| 3. Show | The grid, the axes, the object and the boxes. Circle hides a marked row and shows an unmarked one; triangle changes the mark. So to show a part again: triangle, then circle |
| 4. Finish | Ask, then back to LAND's list |

**The edit menu**

| Row | What it does |
|---|---|
| 1. State | Whole, broken or gone. Each has its own boxes. Opens only for objects that have a broken form |
| 2. Destroy type | Whether the object explodes or falls down when it is destroyed |
| 3. Add | A box of 4 m, or one as big as the object. It goes before the selected box |
| 4. Delete | Take the selected box away |

The panel on the right shows the stage, the object, its destroy type and state, then the
selected box (counted from 0) and the number of boxes, its centre and size in cm, its
turn in degrees, and the box's volume with the object's hit points (all volumes added,
between 50 and 1200).

Save writes `land/mapNN/..._n.bbx` (whole) and `..._d.bbx` (broken) into the port's data
folder. The game itself writes to the disc, which a retail PSP can't do. Load takes the
data folder's file first, then the disc's. **Battles only read the disc's files, so
nothing you save here changes a battle.** To undo a save, delete the files.

The game's own oddities, kept as they are:

- Load rounds to steps of 5 cm in a way that moves a centre below 0 up by 5 cm, every
  time. Loading also sets a box's turn to 0.
- Circle on No in the Save question does nothing; cross closes it.
- Up / Down at an end: only a fresh press goes round to the other end.

Limits:

- A 17th box can't be added. The game checks this only for an object's first box and would
  write over its own memory.
- Not compared with PPSSPP: the retail game has no way into its debug menu.

## LAND > STAGE GENERATE

The developers' editor for the battle maps' land. It makes a land from a set of numbers
(size of the hills, smoothing, colours, objects, lights, fog) and shows it with the
map's sky. The numbers are the same ones that the disc's `land/param` files hold.

The screen starts black: open Generate Execute and press circle to make the first land.

**The list and the pages**

| PSP button | What it does |
|---|---|
| Up / Down (hold to repeat) | Move the `>` |
| Circle | Open the page; on a page, do the row's action |
| Left / Right | Change the row's value (most rows repeat while held) |
| Square (held) with Left / Right | Bigger steps on most rows (10; 100 for the random seed; 0.1 for Roughness) |
| Cross | Close the page |
| Triangle | A new random seed, and make the land again |
| L / R | Go back / forward through the last sets of numbers (up to 32). The land on screen stays until you generate again |
| Select | The camera |
| Start | With no page open: ask whether to finish |

The keyboard keys are the ones you use for these PSP buttons in the game (F1, Controls).

**The camera** (select goes back to the list)

| PSP button | What it does |
|---|---|
| Up / Down / Left / Right | Turn the view |
| Triangle / Circle | Forward / back |
| L / R | Left / right |
| Square / Cross | Up / down |
| Start | Ask whether to finish |

**The pages**

| Page | What it changes |
|---|---|
| Generate Execute | Make the land; choose the stage (left / right); put back the stage's default numbers |
| Set Base | Random seed (circle: a random one), height, wall, nature or built form |
| Set Midpoint Displacement | Roughness, the four corners (random or fixed), how strongly it counts |
| Set Voronoi Diagram | Number of points, how strongly it counts |
| Set Global Smoothing, Hydraulic Erosion, Thermal Erosion, Aliasing | The passes that smooth and wear down the hills |
| Set Color Code | Whether the ground picture follows the height or the slope, and its limits |
| Set Cast Shadow | The land's shadow numbers. They are kept and saved, but **you won't see a change**: the port doesn't draw this shading yet (see Limits below) |
| Set Object Set | How many stage objects, and how far apart |
| Set Ambient, Light, Fog | The colours, the two lights and the fog. These change the land at once |
| Set Debug Object | Six walkers that wander over the land (a test model from the disc); lock the camera onto the first; show the stage objects broken |
| Save Load | Type A to D, Save, Load |

Save writes `land/param/mapNN_x.mpp` into the port's data folder (NN is the stage, x the
type a to d). The game itself writes to the disc, which a retail PSP can't do. Load takes
the data folder's file first, then the disc's. **Battles only read the disc's files, so
nothing you save here changes a battle.** To undo a save, delete the file.

Limits:

- Set Cast Shadow has no visible effect yet, in the tool or in battles.
- The walkers have holes: the port leaves out most of their pictures (their see-through
  value is stored on the PS2's scale, where 128 is solid). Fixing it changes some battle
  scenery too, so it comes in its own pull request.
- It wasn't read whether the game lights the walkers; the port does.
- Not compared with PPSSPP.

## SOUND TEST

The three tools list the game's music tracks (BGM, 54), sound effects (SE, 242) or
scene voice files (VOICE, 29), 20 rows at a time, with the master volume at the top.
The columns are the game's own: BGM shows each track's number, title, volume and file
number; SE shows each effect's bank, program and settings; VOICE shows each file and its
speaker's volume.

| PSP button | Keyboard (defaults) | What it does |
|---|---|---|
| Up / Down (hold to repeat) | arrow keys | Move the `*`; the list scrolls at the ends. A fresh press at the first or last row jumps to the other end |
| L / R (hold to repeat) | your L / R keys | 20 rows up / down |
| Left / Right (hold to repeat) | arrow keys | Master volume -1 / +1 %. A fresh press at 0 or 100 wraps around |
| Circle | your circle key | Play the chosen track, effect or voice |
| Square | your square key | Stop (music and voices fade out in 0.2 s; SE stops every effect) |
| Cross | your cross key | Volume back as it was, stop, back to the SOUND TEST list |

Not ported: triangle in SE TEST (in the game it changes a setting of the playing
effect; which one wasn't read), and select (the game reloads its tables; the port's are
already loaded, so it only logs a line).

The port's "master volume" is its music / effects / voice volume (the one System Menu >
Sound Levels sets). Cross puts back the value from when the tool opened.

## Limits

- The save the menu works with: a new game, then the game's own test set-up
  (`FUN_08a60ac8`), as the game does before it opens the menu:
  - OKE cards 1-6 are new designs of six bodies (the default parts of each) named
    AYA-00, OT2-00, PD-00, TRI-00, RAS-00 and TRN-00 (and a Japanese name each); cards
    4-6 use paint pattern 2 and count as installed from others; card 6 is private.
  - Teams 1-16 are named "Team 01" to "Team 16", owned by "Owner 01" to "Owner 16".
    Teams 1-3 each hold cards 1, 2 and 3; teams 4-16 hold card 1.
  - The player's name is "Player Name".
  - Not ported: what the set-up writes for the battle items (a 180 m map, both teams'
    places, the land generator, the battle's random seed), two save words whose meaning
    wasn't read, and the briefing pictures and timer it starts.
  - The cards' Japanese names show as question marks in OKE Configuration (the port's
    menu text draws single-byte letters only). Not compared with the game.
- Not compared with PPSSPP (the retail game can't open this menu there without a cheat).
