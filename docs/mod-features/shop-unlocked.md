# Unlock all Shop items (option, off by default)

**Not in the original game.** In the PSP game's Battle Mode you buy some things in the
Shop with Victory Points. This option gives you all of them for free instead. **It is
off by default:** the Shop works as in the game unless you turn it on.

(Before 2026-12-05 this was on by default, with `--shop-locked` to turn it off. The
owner reversed that: the game's own Shop is the default now.)

## What it does

When it's on, every time Battle Mode starts (a new game, a save loaded at the title,
or a save loaded with the System Menu's Load Game), everything the Shop has for sale is
bought for you, for 0 Victory Points. In a Battle Mode game that is:

- **Both OKE bodies the Shop sells** (body 14 and body 33, Hades and Nidhogg). They show
  in OKE Configuration's Body list.
- **The nine extra Battle Field maps**: North River Research, North River HQ, Mother
  Goose, Canyon Road, Private Resort, High Plateau, Warehouse, High-Speed Railway Area and
  Power Plant Area. They show in Battle's Select Map.
- **Customize Music** (switched on in the System Menu).
- **Snapshot** (switched on in OKE Configuration).

Your Victory Points are not touched. Old saves get the same: the items are unlocked as
the save is loaded.

The Shop stays in the Battle Mode menu. With everything bought it has nothing left to
sell, so choosing it closes it at once (the game does the same when nothing is for
sale). Anything put on sale later, for example by a mod, still shows in the Shop, and
is unlocked for free the next time Battle Mode starts while the option is on.

## How to use it

**Turn it on in the settings menu:**

1. Press **F1** (keyboard) or **START + SELECT together** (gamepad) to open the
   settings menu.
2. Choose the **Port features** tab at the top, page **Features**.
3. Tick **Unlock all Shop items**.
4. Close the menu (F1, Escape, START + SELECT, or **Close**), then **restart the game**.
   It is saved in `data\settings.ini` as `unlock_shop = yes`.

**Or for one run on the command line:** `--unlock-shop`

- **Windows:** run `run.bat --unlock-shop` from PowerShell or Command Prompt in the
  port's folder.
- **Linux / WSL:**

  ```sh
  build/pc-m32/chexa-pc --disc /path/to/disc --startup --unlock-shop
  ```

To turn it off, untick it and restart.

**Important:** the unlock is written into the game's data in memory, so once you save
your Battle Mode game, the save keeps the items. Turning the option off later doesn't
take them away from a save that already has them. To play with the game's Shop, use a
new game or a save made while the option was off.

`--shop-locked` (the old option) is still accepted but does nothing now: locked is the
default. An old `settings.ini` line `shop_locked = ...` is read and ignored.

## Limits

- **Battle Mode only.** Story Mode's Shop is part of the story (items go on sale as the
  lessons go on), so it is left as the game has it.
- Program chips aren't touched: the game's Shop never sells them. For every chip and
  part in every mode without changing the save, see [unlock-all.md](unlock-all.md)
  (the separate "Unlock every chip and part" option).

## Where it lives

- Code: `src/game/shop_unlock.c` (`shop_unlock_all`, `shop_unlock_enabled`), called
  from `start_mode` in `src/game/startup.c`; the option in `src/pc/main.c` and the
  settings menu (`src/overlay/overlay.cpp`, `unlock_shop` in
  `src/platform/settings.c`). It uses the Shop's own purchase effect
  (`shop_apply_other` in `src/game/shop_menu.c`), so it does exactly what buying the
  item does.
- Tests: `oke_parts` (`check_shop_unlock`: 13 items unlocked on a new game, the bodies
  owned, the nine maps available, Customize Music and Snapshot on, nothing left for
  sale, no Victory Points spent, and an item put on sale afterwards unlocked too);
  `settings_file` (`unlock_shop` off by default, read and written, the old
  `shop_locked` ignored).

## Later: adding your own things to the Shop (to do)

The plan is to keep the Shop for modding: a later piece of work will find out how to
add custom bodies, models, music, maps and so on to the Shop and write a how-to here.
Not started yet.
