# Status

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

- Tests on WSL (`ctest --test-dir build/pc-m32`): 31 of 31 pass on main after the
  merge. The new test `counter_chips` passes 75 of 75 checks (no disc needed).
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
  owner's test; the deployed `chexa-pc.exe` was built after `bc85b51`).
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
