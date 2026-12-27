# Coverage: chips and robot parts

A checklist of every chip type and every robot part category the game defines, and how
far the PC port has got with each one. Written 2026-11-29 as a read-only audit of
`main` at `a5c3aad`. No code was changed for it. Updated the same day for the counter
chips (branch `claude/project-thread-r2vkex`) and for the late chips that did nothing
(branch `claude/project-thread-7e9amh`). The summary and the "In battle" parts rows were
brought up to date on 2026-12-12 (docs-only pass after PR 140); the weapon families are
tracked in more detail in [battle-coverage.md](battle-coverage.md).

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
- **What each chip makes the robot do follows the game's code** since 2026-12-27, when the
  last partial chips and stand-ins were finished (`docs/battle.md`, "Ranges, scans and aiming
  chips"). The interpreter hands each chip to the robot (`CPgChipTarget`), and the robot side
  is in `src/game/battle_sim.c`. Small gaps left: Activate Option's own sound, and the slide
  a body without a jump script still makes. What has been compared with PPSSPP is said chip
  by chip in the tables.
- **Parts:** choosing, buying and fitting every part works on the menus. In battle,
  the CPU, armour and most weapons have their real effect. Since 2026-12-07 / 12-11
  (PRs 84, 87, 109): energy (fuel) is spent and recharged, engine output and weight
  change the cost, the load (weight against payload) changes speed, flying and
  hovering bodies hold their height, and most option parts work (see
  [battle-coverage.md](battle-coverage.md), family 10). Set Flying Altitude works
  since 2026-12-13. None of it is compared with PPSSPP frame by frame.
- Our testing so far covered the first lesson days (steps 2 to 10: buttons, Attack,
  flow, Rotate, Move). Every chip from those steps is handled. From step 26 on, the lessons unlocked chips that did nothing; since 2026-12-13
  every chip does something (Set Flying Altitude, step 33, was the last), and since
  2026-12-27 none is partial (see the tables).

## How the port gets chip behaviour

There are two layers, and they are not equally finished.

1. **The interpreter (generic, from the game's code).** `src/game/pgchip.c` reads each
   chip's 8 bytes, works out which way to go next, handles waits, sub-programs and the
   step budget per CPU. It does not know what any chip *means*: it calls one function
   per chip type through a table (`PgChipTarget` in `src/game/pgchip.h`). This layer
   is the game's, checked against all 205 shipped programs (`docs/program-format.md`,
   "Details settled while writing the C version").
2. **The robot (hand-written, one function per chip).** `src/game/battle_sim.c`, the
   table at the end of the `CPgChipTarget` section fills that table
   with one function per chip. Some functions follow the game's `CBattleOke` code with
   the Ghidra addresses in their comments.

Chip behaviour is **not** read from game data at run time. Only the numbers the
behaviour uses are (per-CPU chip speed, range distances, weapon, bullet and body
tables, motion scripts). So every chip needs its own hand-written function before it
works.

## Chips

### Where players meet them

The order below is **confirmed**: it is the owner's run of `chexa-story-test -v` on
2026-11-29, which applies every Story Mode step's scripts and prints the step that
unlocks each chip. A new story offers no chips; the lesson scripts unlock them
(op 0x10 entries 151-202), and all 52 placeable chips are open after the last lesson
file. Battle Mode offers all of them from the start. Return (0x35) is never in the
list: the editor places it by itself.

To print the list again (log lines hidden, saved in the gitignored `orig/` folder):

```sh
build/pc-m32/chexa-story-test -v 2>/dev/null | grep "unlocks chip" > orig/chip-unlocks.txt
cat orig/chip-unlocks.txt
```

The test prints chip numbers in decimal; the tables use hex (decimal 30 = 0x1E).
"Lesson file" is the script file of that story step (`adv/tutorial_X.chs`); no step
unlocks chips from `tutorial_f`. Within one step the order is the chip number, not
the order the lesson shows them.

| Story step | Lesson file | Chips unlocked | Do nothing yet |
|---|---|---|---|
| 2 | `tutorial_a` | 3 | 0 |
| 6 | `tutorial_b` | 5 | 0 |
| 10 | `tutorial_c` | 1 | 0 |
| 13 | `tutorial_d` | 6 | 0 |
| 16 | `tutorial_e` | 5 | 0 |
| 22 | `tutorial_g` | 2 | 0 |
| 26 | `tutorial_h` | 4 | 0 |
| 29 | `tutorial_i` | 2 | 0 |
| 33 | `tutorial_j` | 6 | 1 |
| 36 | `tutorial_k` | 6 | 0 |
| 40 | `tutorial_l` | 5 | 0 |
| 44 | `tutorial_m` | 7 | 0 |

### Step 2: `tutorial_a`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x09 | Button Input | **Handled** | `t_button_input`, from `FUN_08848044`; `battle_manual` test; owner's Windows test |
| 0x1B | Assign Button (judge) | **Handled** | `t_judge_button_assign`, `FUN_08847e50`, all five modes; `battle_manual` |
| 0x23 | Attack | **Handled** (Low, High, Far, Auto) | `do_attack`, `FUN_08844a88`; `battle_attacks`, `battle_chip_attacks`, `battle_lunge`; owner compared with PPSSPP. Known: each attack runs 2-4 frames long (`STATUS.md`) |

### Step 6: `tutorial_b`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x01 | NOP | **Handled** | interpreter only |
| 0x02 | Halt (wait n/30 s) | **Handled** | `t_halt_start` / `t_halt_finished` |
| 0x03 | Wait (for an action) | **Handled** | `t_action_finished`, `FUN_08844010`: 0 anything, 1 Move, 2 Rotate, 3 firing, 4 Jump; `battle_orders` |
| 0x1D | Halt Action | **Handled** | `do_halt_action`, `FUN_08844278`, all four kinds |
| 0x1F | Rotate | **Handled** (walking bodies) | `FUN_088445b0`, the turn queued while walking, with its own watch on the angle; `battle_turn`, `battle_move_turn`, `battle_orders`. The chip's face in the editor is wrong (handoff list) |

### Step 10: `tutorial_c`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x1E | Move | **Handled** (walking bodies) | motion scripts and feet, `FUN_08844450`; `battle_circle`, `battle_move_turn`. Speed changes from legs and weight not done (see Parts) |

### Step 13: `tutorial_d`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x1C | Assess Analog | **Handled** | `t_judge_analog`, `FUN_0884810c`; `controls_mapping` |
| 0x21 | Quick Movement | **Handled** (bodies with the scripts) | `FUN_08844940`, script table `0x08bd2568`; a body without the script refuses (3), as in the game; `battle_orders` |
| 0x22 | Quick Rotation | **Handled** (bodies with the scripts) | `FUN_08844a00`; same. The chip's face in the editor is wrong (handoff list) |
| 0x24 | Defense | **Handled** (length and movement match PPSSPP, damage not compared) | `FUN_08844d1c`: b2 0 plays the body's guard script 0x25, else 0x26; b3 = how many 30ths the guard is held on; damage ×0.7 / ×0.4 for a swing (0x25), ×0.8 (0x26), stagger threshold doubled; `battle_orders` |
| 0x25 | Special Move | **Handled** (body 1's three match PPSSPP in length and movement, damage not compared) | `FUN_08844db4`: plays the body's own script 0x27 + b2; its attack segments hit as an Attack's do; `battle_orders` |
| 0x33 | Change Camera View | **Handled** | `FUN_08847dbc` / `FUN_0886a4b8`: views 0-6 and "next" turn and zoom the view that follows the OKE you drive (battle.md, "Change Camera View"); a CPU battle's camera isn't the chip's; `late_chips` |

### Step 16: `tutorial_e`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x29 | Start Reticle | **Handled** | `FUN_0883be40`, all seven values |
| 0x2A | Move Reticle | **Handled** | `FUN_0883c0d4`: direction and elevation (up to 90 either way), absolute or added to where the sight points; `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x2B | Shoot Reticle | **Handled** | `FUN_08848288`: weapon, count and setting; the setting counts only when the fire script starts; refusals as `FUN_08843ba8`; `battle_gun_mount`, `late_chips` |
| 0x2E | Lock-On | **Handled** | `FUN_088464b0`: team, kind and how to pick; the old lock stays when nothing is found; `battle_targets` |
| 0x32 | Cancel Lock-On | **Handled** | `FUN_088465dc` |

### Step 22: `tutorial_g`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x20 | Jump | **Real** (mostly) | `FUN_08844808`: the direction picks the body's jump script (`0x08bd24c0`: 0-7, 8 on the spot -> scripts 0x13, 0x12, 0x10, 0x11, 0x15, 0x14, 0x17, 0x16, 0xF); its 0x20E lifts the body and gravity brings it down; the chip waits for the script (category 0x19). No new orders while off the ground unless the body hovers or flies (`FUN_088437d4`). A body without the script still gets the old 0.6 s slide (port's). Test `battle_jump`; on the spot it matches PPSSPP frame by frame (2026-12-26) |
| 0x2F | Auto-Rotate to Target | **Handled** (mostly) | `FUN_08847064`: the running turn with its cone, played by the body's turn scripts (battle.md, "Auto Rotate") |

### Step 26: `tutorial_h`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x0A | Determine Remaining | **Handled** (untested in PPSSPP) | `FUN_088456e4`: rounds left in the readied weapon or slot 1-5, or option slot uses; `late_chips` |
| 0x0C | Scan for OKE | **Handled** | `FUN_08854694`: counts the OKEs in the range by team (other, own, both, hidden) and kind, and compares the count; `late_chips`. Matches PPSSPP (88 of 89 answers, one exactly on the edge) (`docs/battle.md`) |
| 0x0F | Status Assessment | **Handled** | `FUN_088462a4`: HP, energy and heat percentages; `late_chips`, `battle_energy`. Not compared with PPSSPP yet |
| 0x2D | Activate Option | **Handled** | `FUN_08844f28`: uses, run time, refusals 10 / 11; what each option does is ported (PR 109, `battle_options`); its sound `FUN_089f26c0` plays since 2026-12-27 (`battle_body_sounds`). Not compared with PPSSPP yet |

### Step 29: `tutorial_i`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x0B | Assess Battle Area | **Handled** | `FUN_08845840`: is any of the area off the map? The game's own arc rule for sectors, the corners for rectangles; `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x0D | Scan for Obstacles | **Handled** | the stage's objects by their middle, or within 50 units by the corners of their model, and by the height of their boxes; `late_chips`. Not compared with PPSSPP yet |

### Step 33: `tutorial_j`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x0E | Scan for Projectiles | **Handled** | bullets of either team that fly towards the OKE, and mines, by kind (table `0x08bcb1b4`), counted and compared; `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x11 | Random Branching | **Handled** (untested) | percentage; uses the port's own random numbers, so exact rolls differ from the game |
| 0x26 | Select and Fire | **Handled** | `FUN_08845038`: nearest enemy in the range, weapon, count, setting, refusals; `late_chips`. Not compared with PPSSPP yet |
| 0x27 | Firing Direction | **Handled** | `FUN_088452c8`: b2 the turn, b3 the elevation, both x 2 degrees; the direction stays fixed in the world; `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x2C | Set Flying Altitude | **Done** | `t_set_altitude`, read from the EBOOT's machine code (`0x08844e54`, not in the Ghidra export): a flying body's altitude +10, -10 or set, kept to 20-100; other bodies get 6. Test `battle_altitude`. Not compared with PPSSPP |
| 0x34 | Alert | **Handled** | `FUN_08848474` / `FUN_08900e1c`: the red frame and arrow (`FUN_0890099c`) and a beep a second (`FUN_08900c68`), for the watched OKE; `late_chips`, `hud_radar`. The picture matches PPSSPP, and so do 4 of the 5 sounds in recordings; the editor's preview is not tested (`docs/battle.md`) |

### Step 36: `tutorial_k`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x10 | Action Assessment | **Handled** (not compared with PPSSPP) | `t_judge_action`, `FUN_08846040`: 0-8 the kind of action, 9 no lock, 10-13 options, 14 weapon readied, 15 Auto Rotate, 16-20 which weapon; `battle_orders` |
| 0x12 | Assess Time | **Handled** | `FUN_088463a8`: the time gone or left, in tenths; `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x13 | Assess Target Location | **Handled** | the lock in the range, seen from the OKE; `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x14 | Assess Location From Target | **Handled** | the OKE in the range, seen from the target's body or (b6 1) its turret; `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x15 | Assess Target Movement | **Handled** (untested in PPSSPP) | `FUN_08846c94` with `FUN_0884cee8`'s categories; the port's stand-in Jump / Defense count by their action kind; `late_chips` |
| 0x19 | Assess Line of Fire | **Handled** | `FUN_08847320`: the ground, OKEs of its own team, the stage's objects; `late_chips`. Matches PPSSPP on flat ground; hills and objects not compared (`docs/battle.md`) |

### Step 40: `tutorial_l`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x04 | Call Sub-Program | **Handled** | interpreter; only CPUs of class 3 have sub-programs; `pgchip_all_records` |
| 0x16 | Assess Target Code | **Handled** (untested in PPSSPP) | `FUN_08846de8`: body id, or body class for 0x25 and up; `late_chips` |
| 0x17 | Assess Target Lock-On Alert | **Handled** (untested in PPSSPP) | `FUN_08846ed0` / `FUN_0881f400`: how many OKEs lock on to it; `late_chips` |
| 0x18 | Assess Target Weapon | **Handled** (untested in PPSSPP) | `FUN_08846f34`: the weapon's EQUIPMENT_ABILITY from the EBOOT; the cloud test can only check the fallback 0; `late_chips` |
| 0x30 | Change Sight Location | **Real** | `FUN_088471f0`: the value (0xC without a lock) is the target's weapon mount to aim at (`FUN_0883e2c4`): the sight, the gun's aim height, launcher shells and the bullets' homing take that part's boxes while a weapon is fitted and the part has HP, else the BODYBONE's; `late_chips`, `battle_aim_part` |

### Step 44: `tutorial_m`

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x05 | Input Counter | **Handled** | `FUN_08854c1c`, all 44 sources; the random one uses the port's own numbers; `counter_chips`, `late_chips`. Part of the sources compared with PPSSPP: they match but for small differences in height and speed (`docs/battle.md`) |
| 0x06 | Control Counter (all 19 operations) | **Handled** (untested in PPSSPP) | `FUN_088555ac`; `counter_chips` checks every operation, the clamps and the refusals. Power's base is a guess |
| 0x07 | Send Counter (to team-mates) | **Handled** (untested in PPSSPP) | `FUN_08847cd0` / `FUN_0881f9b8`; `counter_chips` |
| 0x08 | Receive Counter | **Handled** (untested in PPSSPP) | `FUN_08847d48` / `FUN_0881f9d0`; `counter_chips`: the team-mate reads it, the enemy doesn't |
| 0x1A | Assess Counter | **Handled** (untested in PPSSPP) | `FUN_08847c58` / `FUN_08a184f0`; `counter_chips` |
| 0x28 | Counter-Type Reticle | **Handled** | `FUN_08847b3c`: direction and elevation from two counters; `counter_chips`, `late_chips`. Matches PPSSPP (`docs/battle.md`) |
| 0x31 | Counter and Lock-On | **Handled** | `FUN_088475a0`: the OKE number in the counter, within a circle of the search range, in play; `counter_chips`, `late_chips`. Not compared with PPSSPP yet |

### Return (placed by the editor)

| Type | Chip | Status | Evidence |
|---|---|---|---|
| 0x35 | Return | **Handled** | interpreter only; editor places it itself |

### Counters (all in the last lesson file)

Done on `claude/project-thread-r2vkex`. Each OKE has 8 counters holding value x 100,
and each team shares 8 channels (`docs/battle.md`, "Counters"). The pure arithmetic is
`src/game/pgcounter.c`; the chips are in `battle_sim.c`. `chexa-counter-test` (ctest
`counter_chips`, no disc needed) checks every Control Counter operation and runs each
chip in a small battle. Compared with PPSSPP: part of Input Counter's sources and
Counter-Type Reticle (2026-12-27); the others not yet.

### In the chip editor (all chips)

| Item | Status | Evidence |
|---|---|---|
| Placing, wiring and setting every chip | **Handled** | `src/game/pgchip_edit.c`; `chip_edit_roundtrip` |
| Story Mode offers only unlocked chips | **Handled** | `story_steps`; `--unlock-all` opens them all |
| `--unlock-all` offers every part (port's flag, not the game's) | **Handled** | `oke_parts`: a Story save's lists match Battle Mode's plus bodies 14 and 33; the save isn't changed |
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
| Colours, polish, emblem | **Handled** on the menus and in battle (the polish shine on the design viewer's model and, with the stage's lights, on the battle models since 2026-12-05) | `docs/battle.md`, `docs/graphics.md` |
| Shop | **Partial** | buy only; Victory Points are not won from battles yet |

### In battle

| Category | How many | Status | Evidence and gaps |
|---|---|---|---|
| **Bodies** (OKE types) | 37 (0x25) | **Partial** | Models, paint, hit boxes, part armour, max HP and heat limit are the game's. Walking bodies move by their motion scripts. Flying (move type 4) and hovering (type 2) bodies hold their height (start altitude, hover 1.5 and bob, climb / fall limits; PR 109, not compared with PPSSPP); Set Flying Altitude changes a flyer's height (2026-12-13). Speed follows the load percent (weight against payload, options, low HP; PR 84). Ground height follows the map's triangles (PR 94) |
| **CPU** | 8 | **Handled** | chip speed per CPU (`0x08bd5f88`) and program size per CPU class; `pgchip_all_records` |
| **Armour thickness** | 12 | **Handled** (untested in PPSSPP) | armour value in the damage formula and part armour (`FUN_0884d284`) |
| **Additional armour** | 8 | **Partial** | the ×0.7 damage cut against the matching shot type and ×0.7 heat for type 4 are in; the other types' effects not checked |
| **Weapons** | 60 (0x3C), 22 weapon types, 20 categories | **Partial** | see below |
| **Options** | 11 | **Partial** | Activate Option counts uses and run time. Since PR 109: energy tank, acceleration, rapid fire, self-repair, self-cooling and Interference (missile jamming) have their effect, and running options cost energy and add heat. Shields (type 9, damage x 0.7 each) and the Self-Destruct (crash) option's wreck blast (radius 50 x f, 20-800 x f damage, f from the number fitted) work too (PR 109; checked by `battle_options`). Details: [battle-coverage.md](battle-coverage.md), family 10. Not compared with PPSSPP |
| **On-board energy (fuel)** | slider | **Handled** (PR 87) | spent per frame by the running scripts, turns, shots and options, recharged by the energy tank and armour type 7; an OKE at 0 stands still. The owner's Windows check of the drain rates matched PPSSPP. The fuel readings of Status Assessment and Input Counter (rows above) were not re-checked in this docs pass: `battle_sim.c` now reads the real energy in places, so those rows may be out of date |
| **Engine output** | slider | **Partial** | changes the energy cost (`FUN_089ed528`, PR 87); its other effects in battle not checked |
| **Heat** | from the body | **Partial** | heat builds from firing, hits and running options, capped at 120%; cooling each frame is the cooling part's value plus armour / option / stage terms, and over the limit the OKE loses 1 HP a frame (PR 109, [battle-coverage.md](battle-coverage.md) family 10). Not compared with PPSSPP |

### Weapons in more detail

| Kind | Status | Evidence and gaps |
|---|---|---|
| Guns (straight bullets) | **Partial** | speed, damage, heat and fall-off from the bullet table; shots leave from the body's centre, not the muzzle; no aiming cone or turret limits |
| Shotguns | **Partial** | pellet count is the game's; the spread is a stand-in |
| Ballistic shots (grenades, napalm, some guns) | **Partial** | slow-down, gravity (`+0x30` x the stage's bullet gravity scale) and the launcher shells' lob onto the target are the game's (`FUN_08811940`, `FUN_088125e0`); hits on OKEs still use a vertical column, so a lob can hit an OKE it passes over; not compared with PPSSPP |
| Missiles (dispenser launchers) | **Not sure** | launch speed comes from the dispenser table, but no homing or guidance code was found in `battle_sim.c`. Needs a check against the export |
| Mines (land and aerial) | **Partial** | rolling and contact hit, aerial volleys; pop-up blast, height search and lifetime simplified |
| Melee (attack segments) | **Handled** | swing segments against hit boxes; bodies without motion scripts use a stand-in |
| Weapon parts shown on the body | **Stand-in** | the default parts; the fitted weapon's part model is not chosen |

## What this means for later in the game

- **Programs that use counters** (step 44) now run their counters, but a program
  that reads fuel, options, the action code or the sight's elevation through Input
  Counter still gets the wrong number, and positions / headings may be offset (see
  "Counters").
- **Flying and hovering OKEs** hold their height now (PR 109) and follow Set Flying
  Altitude (PR 144).
- **Options**: work since PR 109, shields and the crash option's blast included; the
  70-100 % heat tint is missing and none is compared with PPSSPP.
- **Who wins** a battle against a later opponent says little about the real game
  until the items above are done. `docs/battle.md` already says this.

## Suggested order to close the gaps

1. Add a parts unlock list to `chexa-story-test`, like the chip one, so the parts
   can be ordered by fact too.
2. ~~Counters~~ (done, see "Counters"; still to compare with PPSSPP).
3. ~~The target judges (0x15 to 0x18) and Determine Remaining (0x0A).~~ (done; still to
   compare with PPSSPP)
4. ~~Map which bodies fly or hover, then flying bodies~~ (done, PR 109); Set Flying
   Altitude done in PR 144.
5. ~~The options' effects~~ (done, PR 109, shields and the crash blast included; the heat tint is left).
6. ~~Fuel, engine output and the hardware's effect on speed~~ (done, PRs 84 and 87;
   still to compare with PPSSPP).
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
