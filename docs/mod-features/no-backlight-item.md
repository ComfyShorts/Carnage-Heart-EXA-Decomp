# Backlight removed from the System Menu

**A change from the game, not native.** On the PSP, the System Menu has a
**Backlight** item ("Change the time it takes for the backlight to turn off."). It sets
how long the PSP waits before dimming its own screen. A PC monitor has no PSP
backlight to control, so the item would do nothing in the port.

## What the port does

- The System Menu never shows **Backlight**, even when the save has it switched on.
  The other items keep the game's order.
- The save is not changed: the item's menu-limit word stays as the game wrote it, so
  the same save still shows Backlight on a PSP or in PPSSPP.

## How to use it

Nothing to press: the item is simply gone. Open the System Menu (Battle Mode top menu →
System, or the Story Mode hub's System) and the list goes straight from Replay to
Change Player Name.

## Code

`src/game/battle_menu.c`, `build_system_menu` (`SYS_BACKLIGHT`).
