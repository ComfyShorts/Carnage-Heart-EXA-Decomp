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
| SYSTEM | Opens its sub-menu (MODEL, PRIM, SPRITE, UTILITY, PAD, FONT, CHIP, EFFECT, OKE VIEW, GIM IMAGE VIEWER, ADHOC); **the tools aren't ported yet** |
| LAND | Opens its sub-menu (STAGE OBJECT EDIT, STAGE GENERATE); **not ported yet** |
| ENTRANCE | Starts the game from the title, as normal. It doesn't come back to the menu |
| DESIGN | Opens OKE Configuration with a Battle Mode game's set-up; cross out of it comes back to the menu. Start Test Program isn't run from here |
| BATTLE MODE | Opens the Battle Mode top menu with a Battle Mode game's set-up; leaving it (back to the title) comes back to the debug menu (by the code; not tried yet) |
| SOUND TEST | Opens its sub-menu (BGM TEST, SE TEST, VOICE TEST); **not ported yet** |
| BRIEFING, BATTLE SCENE, OKE EDIT, DIALOG TEST, NET PLAY TEST | **Not ported yet** |
| ADV TEST | Compiled out of the retail game (it does nothing there either) |
| ADV DEBUG FLAG | Calls an empty function in the retail game, as far as read |

An item that isn't ported shows "(not ported yet)" at the top right and stays on the
menu. The tools come one at a time in later pull requests.

## Limits

- The game seeds the save before the menu (six test OKE cards, test teams, a player
  name; `FUN_08a60ac8`). The port doesn't do that yet: a new empty game stands in.
- Not compared with PPSSPP (the retail game can't open this menu there without a cheat).
