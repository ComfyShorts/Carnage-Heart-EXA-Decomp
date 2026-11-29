# Coverage: chips and robot parts

A checklist of every chip type and every robot part category the game defines, and how
far the PC port has got with each one. Written 2026-11-29 as a read-only audit of
`main` at `a5c3aad`. No code was changed for it.

## How to read this

- **Handled**: the port does what the game's code does, read from the Ghidra export,
  and a test or the owner's PPSSPP comparison covers it.
- **Partial**: some of the game's behaviour is in, some is a stand-in or ignored.
- **Stand-in**: the chip or part does *something*, but the port's own guess, not the
  game's code.
- **Not done**: the chip is accepted and does nothing (it always answers "no" or
  "done"), or the part has no effect in battle.
- **Untested**: written from the game's code, but no test and no comparison with
  PPSSPP yet.

Names are the repo's working names from `docs/program-format.md`. They can differ
from the words the game shows on screen. The **type number** (0x01 to 0x35) is the
reliable key. Part names are not listed: they are game strings, and hard rule 2 keeps
them out of the repo. The port reads them from your EBOOT at run time.

## The short answer

- **The chip interpreter is complete.** All 53 chip types run through one hand-written
  copy of the game's interpreter (`src/game/pgchip.c`). The chip editor can place and
  set every chip, and every value in the 205 shipped programs reads and writes back
  unchanged (`chip_edit_roundtrip`, `pgchip_all_records`).
- **What each chip makes the robot do is the weak spot.** The interpreter hands each
  chip to the robot (`CPgChipTarget`), and the robot side is in
  `src/game/battle_sim.c`. There, 16 of the 53 chips follow the game's code,
  13 are partial, 6 are the port's own stand-ins, and **18 do nothing**,
  including every counter chip (shared variables between team-mates, used by many
  advanced programs).
- **Parts:** choosing, buying and fitting every part works on the menus. In battle,
  the CPU, armour and most weapons have their real effect. Flying and hovering bodies,
  the 11 option parts, fuel, engine output and the hardware's effect on speed are not
  done.
- Our testing so far covered the first lesson days, which only use the manual chips
  (Move, Rotate, buttons) and the attacks. Those are the best-covered chips. Almost
  everything a player meets after that has a gap.

## How the port gets chip behaviour

There are two layers, and they are not equally finished.

1. **The interpreter (generic, from the game's code).** `src/game/pgchip.c` reads each
   chip's 8 bytes, works out which way to go next, handles waits, sub-programs and the
   step budget per CPU. It does not know what any chip *means*: it calls one function
   per chip type through a table (`PgChipTarget` in `src/game/pgchip.h`). This layer
   is the game's, checked against all 205 shipped programs (`docs/program-format.md`,
   "Details settled while writing the C version").
2. **The robot (hand-written, one function per chip).** `src/game/battle_sim.c`, the
   table at the end of the `CPgChipTarget` section (lines 1336-1388), fills that table
   with one function per chip. Some functions follow the game's `CBattleOke` code with
   the Ghidra addresses in their comments; some are stand-ins; and several point at
   `t_zero1` .. `t_zero5` (lines 1144-1151), which do nothing and return 0.

Chip behaviour is **not** read from game data at run time. Only the numbers the
behaviour uses are (per-CPU chip speed, range distances, weapon, bullet and body
tables, motion scripts). So every chip needs its own hand-written function before it
works.

## Chips

### Where players meet them

The order below is by **when a player first gets the chip in Story Mode**. Only part
of that order is known for certain:

- **Confirmed:** a new story offers no chips. The lesson scripts unlock them (op 0x10
  entries 151-202). The first lesson day unlocks the first three, and all 52 placeable
  chips are open by the last lesson day (`tutorial_m`). Battle Mode offers all of them
  from the start (`tests/story_test.c`, lines 213-246).
- **Confirmed:** the first lesson days teach manual control (Button Input, Assign
  Button, Assess Analog, Move, Rotate, Halt Action) and the attacks. The day 4 chip
  editor lesson points at the chips with keys `fight`, `button_detect` and `turn`
  (`docs/story.md`).
- **Confirmed (owner's run, 2026-11-29):** `chexa-story-test -v` reports "the story
  unlocks chip 9 first, at step 2; 52 of 52 by the end". So Button Input (0x09) is
  the first chip a player gets.
- **Confirmed (same run):** the last lesson day (step 44, `adv/tutorial_m.chs`)
  unlocks chips 0x06 Control Counter, 0x07 Send Counter, 0x08 Receive Counter,
  0x1A Assess Counter, 0x28 Counter-Type Reticle and 0x31 Counter and Lock-On. The
  counter chips really are the last ones taught, as Group 6 guessed. (These six are
  the lines visible in the owner's screenshot; step 44 may unlock more above them.)
- **Not extracted yet:** the step for every chip between those two ends. The test's
  log lines go to stderr, which a plain `| grep` doesn't filter. This keeps only the
  unlock lines and saves them in the gitignored `orig/` folder:

```sh
build/pc-m32/chexa-story-test -v 2>/dev/null | grep "unlocks chip" > orig/chip-unlocks.txt
cat orig/chip-unlocks.txt
```

Groups 3 to 5 below are ordered by **guess** (simple flow and sensing first, then
weapons, then movement extras) until that list replaces the guess.

### Group 1: first lesson days, manual control (order confirmed)

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x09 | Button Input | **Handled** | `t_button_input`, from `FUN_08848044`; `battle_manual` test; owner's Windows test |
| 0x1B | Assign Button (judge) | **Handled** | `t_judge_button_assign`, `FUN_08847e50`, all five modes; `battle_manual` |
| 0x1C | Assess Analog | **Handled** | `t_judge_analog`, `FUN_0884810c`; `controls_mapping` |
| 0x1E | Move | **Handled** (walking bodies) | motion scripts and feet, `FUN_08844450`; `battle_circle`, `battle_move_turn`. Speed changes from legs and weight not done (see Parts) |
| 0x1F | Rotate | **Handled** (walking bodies) | `FUN_088445b0`, the turn queued while walking; `battle_turn`, `battle_move_turn`. The chip's face in the editor is wrong (handoff list) |
| 0x1D | Halt Action | **Handled** | `do_halt_action`, `FUN_08844278`, all four kinds |
| 0x23 | Attack | **Handled** (Low, High, Far, Auto) | `do_attack`, `FUN_08844a88`; `battle_attacks`, `battle_chip_attacks`, `battle_lunge`; owner compared with PPSSPP. Known: each attack runs 2-4 frames long (`STATUS.md`) |

### Group 2: program flow (used from the first programs on)

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x01 | NOP | **Handled** | interpreter only |
| 0x35 | Return | **Handled** | interpreter only; editor places it itself |
| 0x02 | Halt (wait n/30 s) | **Handled** | `t_halt_start` / `t_halt_finished` |
| 0x04 | Call Sub-Program | **Handled** | interpreter; only CPUs of class 3 have sub-programs; `pgchip_all_records` |
| 0x03 | Wait (for an action) | **Partial** | `t_action_finished` ignores which action category the chip names, so it waits for *any* action to finish |
| 0x11 | Random Branching | **Handled** (untested) | percentage; uses the port's own random numbers, so exact rolls differ from the game |

### Group 3: sensing (guess at order)

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x0C | Scan for OKE | **Partial** | range shape and distances are the game's; b6/b7 (which OKEs count: enemy, ally, type) ignored, always looks for the nearest enemy |
| 0x0E | Scan for Projectiles | **Partial** | enemy shots in range; b6/b7 ignored; shots have no height |
| 0x0D | Scan for Obstacles | **Stand-in** | only the field's edge counts: the battle has no obstacles yet, and rectangles are treated as sectors |
| 0x0B | Assess Battle Area | **Stand-in** | same as Scan for Obstacles (field edge only) |
| 0x0F | Status Assessment | **Partial** | HP and heat percentages are the game's (`FUN_088462a4`); fuel always reads 100% |
| 0x10 | Action Assessment | **Partial** | moving / turning / still read from the motion script; other action numbers (0-16 in the data) mostly answer "no" |
| 0x12 | Assess Time | **Stand-in** | b4 / b5 meanings guessed |
| 0x0A | Determine Remaining | **Not done** | `t_zero3`: always "no". Probably ammo or weapons left (guess) |
| 0x19 | Assess Line of Fire | **Not done** | `t_zero1` |

### Group 4: aiming and weapons (guess at order)

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x2E | Lock-On | **Partial** | `FUN_088464b0`: lock kept until cancelled; b6/b7 (target choice) ignored |
| 0x32 | Cancel Lock-On | **Handled** | `FUN_088465dc` |
| 0x26 | Select and Fire | **Partial** | `FUN_08845038`: weapon slot, shot count, lead; b6 split values partly read |
| 0x27 | Firing Direction | **Partial** | `FUN_088452c8`; the angle conversion is a stand-in; pitch ignored |
| 0x29 | Start Reticle | **Handled** | `FUN_0883be40`, all seven values |
| 0x2A | Move Reticle | **Partial** | yaw from `FUN_0883c0d4`; pitch ignored (shots have no height) |
| 0x2B | Shoot Reticle | **Partial** | `FUN_08848288`; spread values not applied as scatter |
| 0x13 | Assess Target Location | **Partial** | real range test, needs a lock; one enemy at a time |
| 0x14 | Assess Location From Target | **Partial** | same; b6 ignored |
| 0x2F | Auto-Rotate to Target | **Stand-in** | turns at a fixed 180°/s instead of playing the turn script |
| 0x15 | Assess Target Movement | **Not done** | `t_zero1` |
| 0x16 | Assess Target Code | **Not done** | `t_zero1` |
| 0x17 | Assess Target Lock-On Alert | **Not done** | `t_zero1` |
| 0x18 | Assess Target Weapon | **Not done** | `t_zero2` |
| 0x30 | Change Sight Location | **Not done** | `t_zero1` |

### Group 5: movement extras (guess at order)

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x21 | Quick Movement | **Handled** (bodies with the scripts) | `FUN_08844940`, script table `0x08bd2568`; stand-in for bodies without them. Not tested on its own |
| 0x22 | Quick Rotation | **Handled** (bodies with the scripts) | `FUN_08844a00`; same. The chip's face in the editor is wrong (handoff list) |
| 0x20 | Jump | **Stand-in** | a fixed 0.6 s slide; no height, no jump script (`do_jump`) |
| 0x24 | Defense | **Partial** | the damage factor while defending is the game's (×0.7, doubled stagger); the guard pose and the b2 kind are not |
| 0x25 | Special Move | **Stand-in** | does a quick side step (`do_special_move`); the real per-body special moves are not read |
| 0x2C | Set Flying Altitude | **Not done** | `t_zero2`. Needs flying bodies (see Parts) |
| 0x2D | Activate Option | **Not done** | `t_zero1`. Needs option parts (see Parts) |

### Group 6: counters, team play and extras (counters confirmed last, step 44)

None of these do anything yet. The robot has an 8-counter array (`Oke.counters`) but
nothing reads or writes it (`docs/battle.md`: "Counters aren't modelled",
`FUN_08854c1c`).

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x05 | Input Counter | **Not done** | `t_zero2` |
| 0x06 | Control Counter (set / add) | **Not done** | `t_zero5` |
| 0x1A | Assess Counter | **Not done** | `t_zero5`: always "no", so programs that branch on counters take one path only |
| 0x07 | Send Counter (to team-mates) | **Not done** | `t_zero2` |
| 0x08 | Receive Counter | **Not done** | `t_zero2` |
| 0x28 | Counter-Type Reticle | **Not done** | `t_zero3` |
| 0x31 | Counter and Lock-On | **Not done** | `t_zero1` |
| 0x33 | Change Camera View | **Not done** | `t_zero2` |
| 0x34 | Alert | **Not done** | `t_zero3` (no sound, no on-screen alert) |

### In the chip editor (all chips)

| Item | Status | Evidence |
|---|---|---|
| Placing, wiring and setting every chip | **Handled** | `src/game/pgchip_edit.c`; `chip_edit_roundtrip` |
| Story Mode offers only unlocked chips | **Handled** | `story_steps`; `--unlock-all` opens them all |
| Chip faces (pictures) | **Partial** | `chip_faces` test; Rotate and Quick Rotation faces wrong, small extras on red chips missing (handoff list) |
| Greyed chips that don't fit the hardware | **Not done** | handoff list |
| Range editor's 3D view, number pad, drag / pull, macros, sample programs | **Not done** | `docs/battle.md` "Missing", `docs/screens.md` |

## Robot parts

Counts come from the table sizes in `src/game/oke_parts.h`. Every part's name, weight,
slots and price are read from your EBOOT, so the menus list all of them.

In Story Mode, the parts you own come from the lesson presets and the scene scripts
(op 0x10, parts stock table `0x08c7cab0`). In Battle Mode, a new game owns all but
two bodies (`FUN_08918d5c`). The exact Story order for parts is not extracted yet.
It needs a small addition to `chexa-story-test`, like the chip one.

### On the menus (OKE Configuration and the Shop)

| Item | Status | Evidence |
|---|---|---|
| Choosing every part, the game's lists and order, owned parts only | **Handled** | `oke_parts.c`; `oke_parts` test against the presets |
| Weight, payload, slot capacity, the tuning sliders | **Handled** | `oke_parts.c` (`FUN_089ed624`, `FUN_089edebc`, `FUN_089eda88`) |
| CPU change resizes the program | **Handled** | `sw_resize`, `FUN_08a831a8` |
| Colours, polish, emblem | **Handled** on the menus, **not drawn** on the battle model | `docs/battle.md` |
| Shop | **Partial** | buy only; Victory Points are not won from battles yet |

### In battle

| Category | How many | Status | Evidence and gaps |
|---|---|---|---|
| **Bodies** (OKE types) | 37 (0x25) | **Partial** | Models, paint, hit boxes, part armour, max HP and heat limit are the game's. Walking bodies move by their motion scripts. **Flying and hovering bodies are not done** (hover height, altitude, vertical speed limits; `STATUS.md`). The body's ground speed is not changed by its weight or engine output (stand-in at 100%). Ground height and slopes are flat. Which of the 37 are flying or hovering types is not mapped yet |
| **CPU** | 8 | **Handled** | chip speed per CPU (`0x08bd5f88`) and program size per CPU class; `pgchip_all_records` |
| **Armour thickness** | 12 | **Handled** (untested in PPSSPP) | armour value in the damage formula and part armour (`FUN_0884d284`) |
| **Additional armour** | 8 | **Partial** | the ×0.7 damage cut against the matching shot type and ×0.7 heat for type 4 are in; the other types' effects not checked |
| **Weapons** | 60 (0x3C), 22 weapon types, 20 categories | **Partial** | see below |
| **Options** | 11 | **Not done** | Activate Option does nothing. Shields (option type 9) and the other options have no effect. The crash option's blast is not ported |
| **On-board energy (fuel)** | slider | **Not done** | fuel always reads 100%; the energy gauge shows full |
| **Engine output** | slider | **Not done** in battle | only its weight and heat numbers on the menu |
| **Heat** | from the body | **Partial** | heat builds from firing and hits; it cools at a stand-in 8% a second and has no effect when high |

### Weapons in more detail

| Kind | Status | Evidence and gaps |
|---|---|---|
| Guns (straight bullets) | **Partial** | speed, damage, heat and fall-off from the bullet table; shots leave from the body's centre, not the muzzle; no aiming cone or turret limits |
| Shotguns | **Partial** | pellet count is the game's; the spread is a stand-in |
| Ballistic shots (grenades, napalm, some guns) | **Partial** | slow-down is the game's; **no gravity and no height**, so grenades fly flat |
| Missiles (dispenser launchers) | **Not sure** | launch speed comes from the dispenser table, but no homing or guidance code was found in `battle_sim.c`. Needs a check against the export |
| Mines (land and aerial) | **Partial** | rolling and contact hit, aerial volleys; pop-up blast, height search and lifetime simplified |
| Melee (attack segments) | **Handled** | swing segments against hit boxes; bodies without motion scripts use a stand-in |
| Weapon parts shown on the body | **Stand-in** | the default parts; the fitted weapon's part model is not chosen |

## What this means for later in the game

- **Programs that use counters** (Group 6) will run differently from the game,
  because Assess Counter always answers "no". This affects team play between
  team-mates and many arena and late mission opponents.
- **Flying and hovering OKEs**, as yours or as enemies, will stay on the ground and
  ignore Set Flying Altitude.
- **Options** (shields and the like) do nothing.
- **Who wins** a battle against a later opponent says little about the real game
  until the items above are done. `docs/battle.md` already says this.

## Suggested order to close the gaps

1. Run the chip unlock command above, and add the same for parts, so this list can be
   re-ordered by fact instead of guess.
2. Counters (Group 6, from `FUN_08854c1c` and the slots +0x160 .. +0x198).
3. The target judges (0x15 to 0x18) and Determine Remaining (0x0A).
4. Map which bodies fly or hover, then flying bodies and Set Flying Altitude.
5. Options and Activate Option.
6. Fuel, engine output and the hardware's effect on speed.
7. Missile guidance (check first whether the game has any).

Each of these is its own branch, plan first in `docs/DESIGN.md`, as `AGENTS.md` asks.

## What was checked for this audit

- Read: `AGENTS.md`, `STATUS.md`, `docs/program-format.md`, `docs/battle.md`,
  `docs/story.md`, the handoff note, `src/game/battle_sim.c` (the `CPgChipTarget`
  functions and their table), `src/game/oke_parts.h`, `tests/story_test.c`.
- **Not done** for this audit: no build, no tests run, no game files opened (the
  cloud copy has no disc or EBOOT). The Ghidra export was not opened either; the
  status of each chip comes from the repo's code and docs, which cite it. The chip
  counts in "The short answer" are my tally of the tables above, not a tool's output.
