# Status

## Where things stand (2026-12-12, main after PR 140)

All work is merged into `main`; there are no open pull requests or unmerged branches.
What works, what doesn't and what is tested on Windows is in the tables in
[README.md](README.md), "Current state". Every change, with what was tested, is in
[MODLOG.md](MODLOG.md). The notes below this section are older working notes, kept as a
record; their headings now say where each piece was merged.

Big pieces since the older notes: the GPU renderer (default), the battle audit of every
weapon family, breakable scenery, the Windows release v0.1.0 with first-start ISO setup,
the public-repo audit, Network Play between PCs (PRs 118-135), Matchmaking's Start Match,
and the JUMP chip with the Edit Chips weapon list (PR 138).

## Dead ends (so nobody repeats them)

Each was tried, didn't work, and is written up where linked.

| What was tried | Why it failed | Written up in |
|---|---|---|
| Fixing Moonlight's sunken launcher in the game's bone and pose code | The bug was the port's 8-matrix model stack overflowing | "Moonlight's Weapon 3 launcher" below |
| An epsilon on the pose waits so attacks last their exact frames | It changed the turn script and broke `battle_turn`; reverted | "Known problem" under "Far attack lunge" below |
| Letting any body wear another body's paint by swapping the paint file | Each body's model picks its pictures by number, so the swap scrambles them; the port bakes the pattern instead | [docs/mod-features/all-paint-patterns.md](docs/mod-features/all-paint-patterns.md) |
| Taking the EBOOT from the ISO in the first-start setup | The disc's `EBOOT.BIN` is encrypted and the port must not decrypt it (AGENTS.md rule 5); the setup asks for PPSSPP's dump instead | [docs/mod-features/rom-setup.md](docs/mod-features/rom-setup.md) |
| Network Play between a Windows PC and a Linux PC | The two C maths libraries give slightly different results, so the lockstep battles drift apart (the test hashes differ). Windows with Windows passes | [docs/mod-features/network-play-pc.md](docs/mod-features/network-play-pc.md) |
| Reading the High Altitude camera pitch from its table | The table is zero in the file; start-up code fills it, and Ghidra hides those stores. The port now runs them | [docs/battle.md](docs/battle.md), [MODLOG.md](MODLOG.md) 2026-12-06 |
| Judging the 8x + anti-aliasing barrier fix from the first "still slow" report | That run used an old build; the new build showed no slowdown. Lesson: check the build date in the log before judging a fix | Here only; the fix and the owner's Windows result are in [docs/mod-features/effects-resolution.md](docs/mod-features/effects-resolution.md) |


## Moonlight's Weapon 3 launcher sat inside the dome (solved, 2026-12-05)

Kept as a record of the dead end. The launcher box (`part-wb05` on bone 17) was drawn
0.64 too low. First pass (wrong lead): read the game's bone tree and pose code, found
nothing that lifts a weapon bone, and guessed a render state. The real cause was in the
port: `okemodel.c` pushed one libgum matrix per bone level and Moonlight's deepest chain
ran past the 8-matrix model stack, so the pop after the failed push dropped the turret's
place for every bone drawn after it. Found by printing the matrix each bone was drawn
with. Fix and test: MODLOG 2026-12-05 "Deep bone chains on OKE models".

## Parts screen numbers, units and body close-up: merged (PR #9)

Branch `claude/project-thread-c2m92k` (from main after PR #8). The parts lists draw
their numbers with the game's digit pictures and units (kg, P, GJ, ...), and the Body
list's close-up uses the game's camera (the eye turns round the origin; read from the
machine code). Details in `MODLOG.md` and `docs/DESIGN.md`, "the parts screen's number
pictures and the body close-up".

- Tested in the cloud: `part_view` passes with the new checks; the full `ctest` passes
  or skips except `io_disc`, `story_steps` and `music_decode`, which need disc folders
  the cloud copy doesn't have (same as before). Screenshots next to the owner's PPSSPP
  shot of the Body list.
- **Not tested**: Windows.
- Merged as PR #9. The weapon's shot count followed on `claude/weapon-shot-count`.
- Left: the main OKE view's eye (same camera function, small difference).

## Parts screen fixes from the owner's PPSSPP screenshots: merged (PR #8)

Branch `claude/part-view-fixes` (from main after PR #6). The five-piece windows (weight,
specs, the part window) are striped and dark inside like PPSSPP instead of see-through;
the parts list shows 8 rows (the 9th was hidden under the specs window); the Body list's
Heat Resist shows the body's value (1700 for Moonlight, as PPSSPP). Details in
`docs/DESIGN.md`, "Checked against the owner's PPSSPP and Windows screenshots".

- Tested in the cloud: `oke_parts`, `oke_view`, `part_view` pass; screenshots of the
  CPU and Body lists.
- **Not tested**: Windows.
- Since fixed on `claude/project-thread-c2m92k`: the Body close-up and the units and
  number pictures.

## Spinning part window on the parts lists: done on main (PR #6)

Branch `claude/project-thread-klb1pg`. OKE Configuration's parts lists show the game's
turning part window at the top right (`src/game/part_view.c`), and `gmo.c` now draws
every part a bone lists (18 part models drew half). Details in `MODLOG.md` and
`docs/DESIGN.md`, "the spinning part window".

- Tested in the cloud with the disc: new `part_view` test passes (15 of 15; with the
  `gmo.c` fix taken out it fails); `ctest`: everything else passes or skips except
  `io_disc`, `story_steps` and `music_decode`, which fail the same way on main there
  (the cloud copy has no `voice.dat`, sound or movie folders). Screenshots of the CPU,
  weapon, additional armour and body lists. No sky or distant battle model has a bone
  with two parts, so battles draw the same.
- **Not tested**: Windows; side by side with PPSSPP (turn direction, the Body list).
- Owner's check: turns clockwise as in PPSSPP. The window's inside is fixed on `claude/part-view-fixes`.

## System Menu and player name: merged (PR #7)

Branch `claude/project-thread-kobtfp`, `513ab73`. The System Menu is now the game's menu (Save
Game, Change Player Name, Title Screen work; the other items aren't ported), and a new
Battle Mode game asks for the player's name. Details in `MODLOG.md` and
`docs/screens.md` ("System Menu").

- Tested in the cloud with the disc: both keyboards, the name reaching the save, Save
  Game, Title Screen; `savedata_roundtrip` passes.
- **Not tested**: real Windows; PPSSPP comparison of which items show in Story Mode.
- In the owner's Story Data (day 1) Change Player Name is hidden: its menu-limit word
  is 0 in the save. I believe that is the game's behaviour, but I haven't checked it in PPSSPP.

## Lesson highlight boxes on the parts lists: merged (PR #3)

Branch `claude/project-thread-oif4f0`, `2137de2` (merged as PR #3). The orange box in the lessons was right; the
parts list screen under it was the port's own layout. It now uses the game's windows
(details in `MODLOG.md` and `docs/DESIGN.md`, "the parts list screen").

- Tested on WSL with the disc (the owner's run): `oke_parts` passes, one MISS for
  (312, 22, 68, 38), which is on the lesson's "Armor Overview" slide, not this screen.
- Tested on Windows (the owner's screenshots): the boxes land on the list, the weight
  window, the specs strip and the CPU's Memory Capacity / Computing Speed cells.
- **Not tested**: PPSSPP comparison of the screen and the stat numbers.
- Looks off: the five-piece windows are streaky (the port's guess at the pieces).

## The late chips that did nothing: done on main

Merged into main on 2026-11-29 as `52892b9` (PR #1; branch `claude/project-thread-7e9amh`,
`1ffdaf9`, kept). 10 of the 11 chips that did nothing in battle now act, from the
game's `CBattleOke` code: Determine Remaining, the four target judges (0x15-0x18),
Assess Line of Fire, Activate Option, Change Sight Location, Change Camera View and
Alert. Details and what is real or guessed: `docs/battle.md`, "The target judges and
the other late chips"; the chip list: `docs/coverage.md`.

- Tested on WSL (the owner's run, with the disc): `ctest --test-dir build/pc-m32`,
  33 of 33 pass on main, including the new `late_chips` (47 of 47 checks).
- **Not tested**: Windows, and a comparison with PPSSPP.
- Still not done: Set Flying Altitude (its function isn't in the Ghidra export; it
  needs the splat disassembly in `asm/`), the options' effects, what Change Sight
  Location aims at, drawing the alert and the camera modes.

## Two testing-flag fixes: done on main

Both merged into main on 2026-11-28, as `59f4133` and `2ee8c14` (branches kept, also on
GitHub). Tests on WSL: `ctest --test-dir build/pc-m32`, 32 of 32 pass on main.

### `--mission N` only takes 0 to 48

- Branch `mission-range-check`, `f867ec5`, merged as `59f4133`.
- Before: nothing checked the upper limit. `--mission 49` and up built a battle from
  the bytes after the game's 49 mission records (the wrong name, stage 0 or 1,
  "[battle] can't read" with garbage), and `abc` quietly became mission 0.
- Now: anything but a whole number 0 to 48 prints "--mission: 'X' is not a mission
  number (0 to 48)" and exits with code 2 before loading anything. `MISSION_COUNT`
  moved to `battle_menu.h` so the check and the game code share it.
- Tested on WSL: 49, 200, -1, `abc`, `3x` and empty are refused; 0 and 48 still start
  Battle Mission 1 and 49; new ctest `mission_range` (no disc needed).
- **Not tested** on Windows (deployed to `C:\chexa-pc-windows`, waiting for the
  owner's run).

### `--unlock-all` also offers every part

- Branch `unlock-all-parts`, `527f5ec`, merged as `2ee8c14`.
- Before: the flag opened every chip in Story Mode, but the parts lists still showed
  only owned parts.
- Now: OKE Configuration lists every body, CPU, armour, additional armour, weapon and
  option, in Story Mode and Battle Mode (one line in `owned()`,
  `src/game/oke_parts.c`). The save isn't changed; without the flag nothing differs.
  In Battle Mode this adds only bodies 14 (Hades) and 33 (Nidhogg).
- Tested on WSL: a new check in `oke_parts`: a new Story save with the flag lists 153
  parts, the Battle Mode list (151) plus those two bodies; without it, 1. With the fix
  removed the check fails.
- **Not tested**: the OKE Configuration screen in the running game, and Windows.
- Known gap: Hades and Nidhogg still show for sale in the Shop with the flag (the Shop
  reads the save). The Shop's "Other" items aren't touched. The flag is the port's,
  not the game's.

On Windows, pass the flags through `run.bat` from a Command Prompt in
`C:\chexa-pc-windows`: `run.bat --unlock-all`, `run.bat --mission 48`.

## Counter chips: done on main

The 7 counter chips work in battle: Input Counter (0x05), Control Counter, Send
Counter, Receive Counter, Assess Counter, Counter-Type Reticle (0x28) and Counter
and Lock-On (0x31). They come from the game's `CBattleOke` code (`FUN_08854c1c`,
`FUN_08847b3c`, `FUN_088475a0` and others). The arithmetic is in the new
`src/game/pgcounter.c`; team channels (Send / Receive) are in `battle_sim.c`.
Merged into main as `729d941` (branch `claude/project-thread-r2vkex`, `d38a898`,
kept). Details in `docs/battle.md`; the full chip and robot parts audit is in
**`docs/coverage.md`**.

## What I know for certain

- Tests on WSL (`ctest --test-dir build/pc-m32`): 31 of 31 passed on main after the
  merge (32 of 32 now, with `mission_range`). The new test `counter_chips` passes 75 of 75 checks (no disc needed).
- **Not tested** on real Windows or against PPSSPP yet.

## What I only guess

- **Power base**: the export loses the base's argument for the power operation
  (operation 6); the port uses the counter as the base.
- **Map origin and heading**: Input Counter's own x / z are measured from the
  field's centre, and the heading's zero direction and sign (wrapped to +-180) are
  guesses. Direction to the target uses the sight's clockwise sign (also a guess).
- **Counter and Lock-On range**: the range check `FUN_088604e0` has no body in the
  export; the port uses a square 2 x 500 wide around the OKE.
- **Robot number order**: OKE numbers are the port's `Oke.index`; that the game
  numbers them in the same order is a guess.

## Not done

- **Fuel**: Input Counter reads fuel as full (fuel isn't simulated).
- **Option parts**: Input Counter sources 0x20-0x23 (options) aren't read; options
  do nothing yet.
- **Action code**: sources 0x10 / 0x15 aren't read.
- **Sight elevation**: not simulated (Counter-Type Reticle sets only the direction,
  like Move Reticle).

So Input Counter handles 36 of its 44 sources. See `docs/coverage.md` for the
whole list of chips and parts and what each is missing.

---

## Earlier: Far attack lunge (done on main, `887fa0c`)


The Far attack (script 0x22, and Auto when the target is out of reach) now leaps:
an up push (0x20E) and a forward push (0x200) together, gravity while airborne, the
brake only on the ground, landing within 0.3 of the ground, and the script held while
airborne (0x208). Gravity comes from each map (117.6, 19.6 or 294). Merged into main
as `887fa0c` (branch `melee-lunge`, `bc85b51`, kept). Details in `docs/battle.md`,
"The attack lunge".

### What I know for certain

- The owner compared it with PPSSPP v1.20.4 on real Windows, and it matches (the
  owner's test; the deployed `CarnageHeartEXA-PC.exe` was built after `bc85b51`).
- The rules come from the Ghidra export: Low and High have no push; Far's pushes;
  gravity only while airborne; the brake only on the ground; the 0.3 ground contact;
  0x208 value 0; the stage gravity table; no range scaling.
- Tests (`ctest --test-dir build/pc-m32`, 30 of 30 pass on main): `battle_lunge` (Far:
  top 2.68, airborne 0.40 s, 30.5 forward; Low and High stay on the ground; Auto picks
  0x22 far off and 0x24 near; Far at gravity 19.6 goes 12.6 high), and a check in
  `story_steps` that map 07 is 19.6 and maps 10 and 13 are 294.

### What I only guess

- Landing stops the downward speed (the port sets a negative vertical speed to 0 on
  touchdown). The export's landing branch doesn't show what happens to it.
- The test's expected numbers (top about 2.6, about 0.4 s airborne, about 30 units
  forward) are worked out by hand from the game's rules, not measured in PPSSPP frame
  by frame.

### Known problem

- Attacks run a few frames longer than their poses say: Low runs 35 frames for its
  32 pose frames, High 46 for 42 (Far 33). Each pose's wait leaves float dust over
  n/30 s, so it lasts about one 1/60 s step longer. Fixing the wait (an epsilon)
  changed the turn script enough to fail `battle_turn` (the body's path while turning
  went from 7 to 17 units, limit 12), so it was reverted. Not compared with the game.

### Not done

- Flying and hovering bodies (hover height, the vertical speed clamps), 0x208 value 1
  (wait for the weapons), terrain heights in the battle simulation (the ground is
  flat there), the camera following a leap.
