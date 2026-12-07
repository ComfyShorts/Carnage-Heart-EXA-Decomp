# Installed Data removed from the System Menu

**A change from the game, not native.** On the PSP, the System Menu can show an
**Installed Data** item. It copies the game's data from the UMD to the memory stick so
the game loads faster. The PC port already reads the game's files from your PC's disk,
so there is nothing to install, and the item would do nothing in the port.

The owner chose to hide it, like [Backlight](no-backlight-item.md) (2026-12-07).

## What the port does

- The System Menu never shows **Installed Data**, even when the save has it switched on.
  The other items keep the game's order.
- The save is not changed: the item's menu-limit word stays as the game wrote it, so
  the same save still shows Installed Data on a PSP or in PPSSPP.

## How to use it

Nothing to press: the item is simply gone. Open the System Menu (Battle Mode top menu →
System, or the Story Mode hub's System Menu) and the list goes from Sound Levels (or
the last item before it) straight to Title Screen.

## Code

`src/game/battle_menu.c`, `build_system_menu` (`SYS_INSTALLED_DATA`, item id 7).
