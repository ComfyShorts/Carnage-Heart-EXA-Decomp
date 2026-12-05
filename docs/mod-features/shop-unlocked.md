# Everything in the Shop unlocked (on by default)

**Not in the original game.** In the PSP game's Battle Mode you buy some things in the
Shop with Victory Points. The port gives you all of them for free from the start, and
keeps the Shop itself so that mods can sell things there later.

## What it does

Every time Battle Mode starts (a new game, a save loaded at the title, or a save loaded
with the System Menu's Load Game), everything the Shop has for sale is bought for you,
for 0 Victory Points. In a Battle Mode game that is:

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
sale). Anything put on sale later, for example by a mod, still shows in the Shop. It is
then unlocked for free the next time Battle Mode starts, unless the option below is used.

## How to use it

Nothing to do: it is on by default.

### How to turn it off

Start the game with `--shop-locked`. The Shop then sells the items as in the game:

- **Windows:** add ` --shop-locked` to the end of the `chexa-pc.exe` line in `run.bat`,
  or run `run.bat --shop-locked` from PowerShell or Command Prompt in the game folder.
- **Linux / WSL:**

  ```sh
  build/pc-m32/chexa-pc --disc /path/to/disc --startup --shop-locked
  ```

There's no button or menu for it in the game.

**Important:** the unlock is written into the game's data in memory, so once you save
your Battle Mode game, the save keeps the items. Starting with `--shop-locked` later
doesn't take them away from a save that already has them. To try the Shop as the game
has it, use a new game, or a save made while `--shop-locked` was on (for example
`--make-test-save` together with `--shop-locked`).

## Limits

- **Battle Mode only.** Story Mode's Shop is part of the story (items go on sale as the
  lessons go on), so it is left as the game has it.
- Program chips aren't touched: the game's Shop never sells them. For every chip and
  part in every mode without changing the save, see [unlock-all.md](unlock-all.md).

## Where it lives

- Code: `src/game/shop_unlock.c` (`shop_unlock_all`), called from `start_mode` in
  `src/game/startup.c`; the option in `src/pc/main.c`. It uses the Shop's own purchase
  effect (`shop_apply_other` in `src/game/shop_menu.c`), so it does exactly what buying
  the item does.
- Test: `oke_parts` (`check_shop_unlock`: 13 items unlocked on a new game, the bodies
  owned, the nine maps available, Customize Music and Snapshot on, nothing left for
  sale, no Victory Points spent, and an item put on sale afterwards unlocked too).

## Later: adding your own things to the Shop (to do)

The plan is to keep the Shop for modding: a later piece of work will find out how to
add custom bodies, models, music, maps and so on to the Shop and write a how-to here.
Not started yet.
