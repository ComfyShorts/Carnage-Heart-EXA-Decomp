# Battle Mode

Choosing **Battle Mode** on the title's mode menu now runs the game's own Battle Mode
screens (see `docs/screens.md`): the top menu, Battle, then either the **Test
Program** (Enemy and Friend teams of up to three OKE cards, the map, test time,
"Start battle?") or the **Battle Arena** (one of the game's 100 opponents, one of your
Team Formation teams, "Start Battle Arena?"). The battle then starts from those
choices:

- each side's OKEs, up to three: the chosen cards, your team card's members, or all of
  the arena opponent's OKEs (the record's OKE files), each on its formation spot;
- the map: the chosen stage, or the opponent's, through `CPresetStage`'s table
  (`0x08c21854`, field 0 = `land/mapNN`); "Select Randomly" picks one of 00-24;
- the time limit: the Test Time, or the opponent's (`+0x114` of its record).

"BATTLE START" (the game's countdown and signal), then every robot runs its own chip program until one team has no OKE
left or time runs out. WINNER, LOSER or DRAW follows, and circle goes back to the screen
the battle was started from. The cards you can field are the save's 32 (blank for a
new game, or the ones of the Battle Data loaded with Continue, see "Save data" in
`docs/screens.md`) and the two simulation OKEs. A saved card's record goes to the
battle as it is in the save, copied when the battle starts, so changes made in OKE
Configuration (body, CPU, armour, weapons and ammo, options; see `docs/screens.md`) are
in the next battle. `--make-test-save` writes a save with twelve preset OKEs, two
teams and 5000 Victory Points to try it. The Shop (`docs/screens.md`) sells the parts
the save doesn't own yet (on a new Battle Mode game bodies 14 Hades and 33 Nidhogg)
and maps; what is bought is in OKE Configuration's lists, and so in the next battle,
and bought maps in the Test Program's map list.

Code: `src/game/battle.c` (screens and drawing), `src/game/battle_sim.c` (the
simulation), `src/game/gmo.c`, `okemodel.c`, `terrain.c` (models and field),
`tests/battle_test.c` (headless battles). Screenshots:

```sh
build/pc-m32/chexa-pc --disc DIR --startup --press 70 circle --press 90 down \
    --press 110 circle --press 130 circle --shot 170 orig/bm_top.png  # Battle Mode
build/pc-m32/chexa-battle-test --mine preset/arena/oke_b15_1.bin \
    --theirs preset/arena/oke_b04_1.bin --trace 40   # one battle, first 40 chips
build/pc-m32/chexa-battle-test --arena -v            # all 2450 arena pairings
build/pc-m32/chexa-battle-test --teams -v            # 3-on-3: arena teams 51-75 vs 76-100
# a 3-on-3 arena battle with the test save's Team 01 (R switches the watched OKE);
# write the test save first:
build/pc-m32/chexa-pc --disc DIR --saves orig/teamtest --make-test-save TESTDATA --frames 1
C="--press 70 down --press 90 circle --press 100 down --press 110 circle --press 130 circle"   # Continue, Battle Data -> top menu
build/pc-m32/chexa-pc --disc DIR --saves orig/teamtest --startup $C --press 190 circle \
    --press 210 down --press 230 circle --press 250 down --press 270 circle --press 300 circle \
    --press 320 down --press 340 circle --press 370 circle --shot 1400 orig/tm_battle1.png \
    --press 1500 r --shot 1530 orig/tm_battle_watch.png --frames 1540
build/pc-m32/chexa-pc --disc DIR --startup --oke 8 --shot 20 orig/oke.png   # one body
build/pc-m32/chexa-pc --disc DIR --startup --map 15 --shot 20 orig/map.png        # the terrain alone
build/pc-m32/chexa-pc --disc DIR --startup --map 15 --oke 3 --shot 20 orig/map.png # with a body on it
build/pc-m32/chexa-pc --disc DIR --startup --gmo land/map01/map01_sky.gmo --shot 20 orig/m.png
```

## Manual control and the lesson battles

Story Mode's lesson battles and some missions are fought by hand: the player's OKE
runs a program of manual-control chips that reads the pad. The first is the **OKE
Controls** lesson (card 3, the second card on the Lesson screen; mission record 0,
stage 26 = map 02, 180 s): Kyle's Agrios (`preset/lecture/oke_l00_1.bin`, body 31)
against two drones (`oke_l03_1.bin`, whose program is a single Return). Its program is
Button Input, seven Button Assignment chips in mode 1 (up, down, L, left, circle, R,
right), Move ×4, Rotate ×2, Attack and Halt Action ×2; see `docs/controls.md`
("Driving a manual OKE") for the chips and the buttons.

In the game the lesson runs like this:
1. On the Lesson screen the card's first script, `tutorial03a`, gives Agrios and the
   Battle item, and hides `tutorial03b` on Battle.
2. `tutorial03b` points at Mission, sets battle mission 3 (record 0), and hides
   `tutorial03c` there.
3. `tutorial03c` is Chi-Ling's briefing with the battle illustration `lc_03_c01`, ending
   on "Start Mission". Then come the team list and the battle.
4. After the battle, `tutorial03_succeed` or `tutorial03_fail` plays.

No script runs during the battle itself: no `.chs` file hides a script on a battle
screen (the only battle-side screen used is 0x50, the replay camera, in lesson 9), and
the indicator manager has no script window. All of this already runs in the port's
Story Mode; a scripted run from a new game:

```sh
B="--press 200 circle --press 500 circle --press 600 cross --press 700 down"     # Lesson, OKE Overview, System Menu
B="$B --press 740 circle --press 900 cross --press 980 up --press 1020 circle"  # tutorial02b, back to Lesson
B="$B --press 1100 circle --press 1300 cross --press 1400 down --press 1440 circle" # OKE Controls, Battle
B="$B --press 1560 down --press 1600 circle --press 1820 circle --press 1860 circle" # Mission, team, start
build/pc-m32/chexa-pc --disc DIR --startup --story-step 2 --auto-scenes $B --frames 2400
build/pc-m32/chexa-pc --disc DIR --startup --mission 0     # straight into that battle
build/pc-m32/chexa-battle-test --manual -v                 # the Agrios driven by held buttons
```

`--mission N` starts mission record N's battle on a new game with the story's preset
OKEs, skipping the menus; circle on the result screen returns to the title. N is 0 to
48 (the game's 49 records); anything else is refused with exit code 2 (ctest
`mission_range`). Before that check, 49 and up read the bytes after the table as a
battle (the wrong name, stage 0 or 1, "can't read" with garbage).

### Mission 1 (the OKE Controls lesson battle): what was wrong and what changed

Compared with PPSSPP on the same path (Story Mode day 1: New Game, the lesson, then
Battle), the port had three problems, plus a difference in the setup. The
screenshots are in the gitignored `orig/`:
- `mission1_start.png`: the start;
- `mission1_contact.png`: walking up to a drone;
- `mission1_swing.png`, `mission1_hit.png`: the swing and the hit;
- `mission1_burst.png`, `mission1_blast.png`: a part burst and the final blast;
- `mission1_attack_sheet.png`, `mission1_wreck_sheet.png`: the attack and the wreck,
  frame by frame;
- `mission1_turn_sheet.png`: a held turn.

**The setup.** The OKEs were already the game's:
- yours is card 0 of Kyle's Team, Agrios (body 31, `preset/lecture/oke_l00_1.bin`),
  as `CTutorialFlow::loadPreset` (`FUN_08ae1090`) installs it;
- the two Target Drones (body 30, `oke_l03_1.bin`) come from mission record 0, on
  spots 2 and 0;
- the map is stage 26 ("Prologue Stage 1", map 02).

The field size was wrong. `CPresetStage::CreateLand` (`FUN_08a35844`) replaces the
battle's map size with the stage's `+4` unless that is -1. Stages 26 on (the prologue
and lesson stages) force 0, 180 m. The port used 540 m for every mission and arena
battle, so the formation spots, scaled by map size / 540, put the drones three times
too far away. Now the stage's size is used for the Test Program, the Battle Arena and
missions alike: the drones stand about 45 units off, as in the game.

**1. Circle did nothing.** The pad, the lesson program (Circle → Button Assignment →
Attack, kind 3) and the chip were all reached. The problem was the port's Attack: it
played no script and took 10% of HP off whatever stood within 36 units. The game's
`CBattleOke::Attack` (`FUN_08844a88`) works like this:
- It plays a swing script. Kind 0 plays 0x24, 1 plays 0x23 and 2 plays 0x22.
- Kind 3 looks for the nearest enemy within 50 units and 90° either side. If that
  enemy is inside the body's reach (body table `+0x60`: Agrios 25) and less than 90°
  off, it plays 0x24, or 0x23 when the enemy's bone 0 stands higher. Otherwise it
  plays 0x22, a lunge with a 0x200 push.
- The scripts' command 0x20A n arms ATTACK segment n for the frames (`FUN_08848a00`:
  `+0xa604` + n × 0x50) and plays the body's swing sound (body sound table
  `0x08c83f28` `+0xC`, by body id: Agrios 0x44).
- Each 30 Hz frame, `CBattleScene::Collision` (`FUN_08865a2c`) tests the quad each
  armed segment swept since the last frame (`FUN_0883a5ac`) against the other OKEs'
  hit boxes (`FUN_08b0afa0`).
- The first box it meets gets a hit record through the victim's hit handler: attack
  from body table `+0x1c` + 4n (`GetAttack` `FUN_0883f1ec`: Agrios 200 / 220), no
  heat, the melee flag set (a defending victim takes × 0.4 instead of × 0.7). Sound
  0x56 plays at the point.

A 180 HP drone dies from one hit. Then the wreck sequence of `FUN_08851d30` runs:
- the overkill (damage past 0 HP, `+0xa090`) sets 0.5 + (1 - overkill / 100) × 0.833 s
  of part bursts;
- each burst (`FUN_08842fa4`) breaks a random armoured part off, with effect 0x12 and
  sound 0x2E: one at once, then one frame in five;
- the timer ends with the final blast (`FUN_0884c24c`): effect 0x2d and the body's
  wreck sound (table `+0x10`: 0x49);
- 100 or more overkill blows the drone up at once.

**2. The OKE shook while turning.** There were two causes, both fixed:
- The port drew each pose as soon as its command came. The game blends
  (`FUN_088486e0` → `COkeMotion`, `FUN_08a6c240` / `FUN_08a6cddc`): from the pose the
  body is in, linearly over the command's frames. It lerps the root and interpolates
  each bone's quaternion (`FUN_08a6b784`). Pose values 1 and 3 add sin(s π) × ±0.2
  (`FUN_08a6c2b8`). In Agrios's turn script, snapping moved a bone up to 1.17 units
  in a frame; blended, it's 0.13.
- The foot walk measured the planted foot's move in the body's own frame. The turn
  poses swing the planted foot back against the spin, so that came out as a sideways
  slide that reversed at every pose: the body jigged ±0.5 units several times a
  second. The game (`FUN_0884f434`) keeps the planted foot still on the ground, with
  the heading included. Now the body moves only by the change in the foot's offset
  from the centre (its pose and the heading), so pushes and knock-backs aren't undone.

The camera's table was read one field off. The rows start at `0x08c79118`: `+0` the
look-at height over bone 0 (Agrios 2.0), `+8` the distance (12), `+0xc` the distance
at which the body starts fading (8, `FUN_08863888`). The port had taken the fade
distance for a height and the next body's look height. The pursue view
(`InitViewPursue`, `FUN_0886ffe8`) eases the look-at point and the view's angles at
12 per second. The port now does too, so a turn's uneven spin is smoothed, as in the
game.

**3. The OKE pushed drones from far away.** Every pair of OKEs was kept 24 units apart
(two 12-unit circles), while Agrios is 8.7 tall and its feet are 4 apart. In the game
(`CBattleScene::Collision`) two bodies touch only when a hit box of one overlaps a
hit box of the other (`FUN_08b0bec4`, separating axes, with a slip: see "Two slips of the box
test"). Then each one (`FUN_088628f0`):
- gets a push of 500 away from the other in the ground plane, turned a random 0-5°,
  into its one-step acceleration (`+0xb040`);
- adds the direction to its contact normal (`+0xb060`). The physics step
  (`FUN_0884df08`) takes the velocity moving into the other body away: 80% from
  30 units/s, proportionally less below.
- has the part of a foot-walk step that goes into the other body dropped
  (`FUN_0884f434`), so a walk stops against it.

Off centre, what's left of the walk carries the body along the other's side. Bodies
without hit boxes keep the old circles.

| Part | Real or guess |
|---|---|
| Field size from the stage | **Real** (`FUN_08a35844`) |
| Attack's script choice, reach, 50-unit / 90° search | **Real** (`FUN_08844a88`). The search takes the nearest enemy in the sector (the CRange search's details aren't read) |
| Segments armed by 0x20A, their ends on the bone, the sweep | **Real** data and rules; the quad is sampled every half unit instead of `FUN_08b0afa0`'s exact test |
| Hit every frame a segment overlaps, first box only | **Real** (the loop in `FUN_08865a2c`) |
| Melee damage, defence 0.4, knock-back along the attacker's facing | **Real** for the numbers. The knock-back direction is the attacker's facing, read from the record's `+0x50` vector of the attacker: assumed to be its forward axis |
| Melee hits team-mates too | **Real** (2026-12-19): the Collision (`FUN_08865a2c`) pairs the attack segments' bounds (scene `+0x84`) with every body's bounds (scene `+0x58`) in its AABB tree (`FUN_08b0cc18` -> `FUN_08b0cd68`, which tests bounds only) and skips a pair only when both belong to the same OKE (`+0x18` index); no team test, as with bullets. Test `battle_melee_mate`. Not compared with PPSSPP |
| Melee damage per swing vs PPSSPP | **Known difference** (2026-12-19, gap 2): a port swing can do about twice PPSSPP's damage (Windows test: 804 P against 402 P). Both count a hit on every 30 Hz collision frame the segment overlaps a box (`FUN_08865a2c`; the hit handler `FUN_0884d284` keeps no per-swing record), and the port's collision already runs on that 30 Hz clock. The difference is the knock-down: in the game the first big hit starts the ragdoll (`FUN_08843ce8` -> `CRagdoll`), which throws the body clear of the rest of the swing; the port's stand-in tilts it where it stands, so the swing keeps meeting it (a scratch run: 5 hits in one swing against PPSSPP's 2). Fixed only by porting `CRagdoll`. Since 2026-12-20 the ragdoll throws every knocked-down body (see "Knock-down ragdoll"); the swing damage was not measured again |
| Armour type 6 stunning the attacker (`FUN_0883dfa0` / `FUN_0883ddc0` → `FUN_0883de48`) | **Real** (2026-12-13): a segment that hits a part still on of an OKE with type 6 additional armour stuns the attacker at rate 100, on the segment's part (see "Stun" below) |
| Command 0x20E's leap (Attack Far's lunge, the jumps) | **Real**: push channel 4 along the body's up row (`FUN_08849084`), with gravity while airborne; see "The attack lunge" below. Tests `battle_lunge`, `battle_jump`. This row said "Not ported" until 2026-12-18, left over from before the lunge was ported |
| Wreck timing, bursts and blast; their sounds | **Real**. The 0.5 base is the value the decompiled code holds there. With Self-Destruct (crash) parts fitted the wreck's blast hurts every other OKE in reach (`FUN_0884c24c` -> `FUN_0881f11c`: radius 50 x f, 20 to 800 x f damage, f = 1, 1.5, 2, 2.5 for 1-4 parts at `0x08bd28ec`; ported in PR 109, test `battle_options`; not compared with PPSSPP) |
| Swing, hit, burst and wreck sounds | **Real** numbers (0x44, 0x56, 0x2E, 0x49 for these bodies) |
| The effects themselves | **Real** models: the melee hit (0x07 `ef_dm00`), each burst (0x12 `ef_exp00`) and the blast (0x2d `ef_exp03`) play the game's own effect models (see "Effects, explosions") |
| The wreck's look | Stand-in: knocked over, broken parts hidden (no `_b` debris) |
| Pose blend | **Real** rule; the quaternion interpolation is taken as a normalized lerp (`FUN_08b5392c` is VFPU code Ghidra didn't decompile) |
| Foot walk | **Real** rule (`FUN_0884f434`): a foot counts while its 0x20F time runs, its height before the step's pose change (`+0xb0b0`) is under the ground + 0.3 and it moved at least 1e-5; the counted feet move the body up and down too, and a touching body stands as high as its deepest counted foot is under its place (`+0xb104`, the ground test in `FUN_0884df08`), so walkers bob; downhill the step follows the ground ("Walking on slopes", 2026-12-30); the 55.6 units/s cap is since 2026-12-25 ("Movement rules"). Before 2026-12-20 the port tested the foot against the lowest foot now, which dropped Attack High's planted foot (see below) |
| Contact: boxes, push 500, random 0-5°, velocity rule, walk rule | **Real**. It runs on the battle's flat plane (no heights). The test stops at the first touching pair (the first OKE's box outer); boxes without a bone are left out (since 2026-12-20; the port tested them at the body's origin before). The fallback direction when the two points are on top of each other is the relative velocity (first − second, as the game passes it; before 2026-12-20 the port took the opposite sign). A knocked-down body (`FUN_088628f0` when `+0xb6ac` = 2, ported 2026-12-20, ragdoll part 4) gets no plain push, no contact normal and draws no random number: see "Knock-down ragdoll", OKE contacts |
| Barricade walls: box x 0.8, push 600 + 900 x outward move, effect 0x2e / 0x2f at bone 0, 50 HP on a damaging one | **Real** (`FUN_08865a2c`, `FUN_0883f688`, fixed 2026-12-19): the OKE is pushed back in, never pinned. Not ported: `+0xaf10` = 1 (`FUN_0883e290`, its reader isn't found), the ground step `+0xb5c0` (0 in the port). A knocked-down body is handled by its ragdoll (see "Knock-down ragdoll", barricade walls). Not compared with PPSSPP after the fix |
| Camera fields, 12/s easing | **Real**. The menu's camera modes and the RC view are ported (see "Battle camera modes"); a 10° tilt is left in the RC view as a stand-in |

`chexa-battle-test --melee`, `--turn` and `--contact` test the three (CTest
`battle_melee`, `battle_turn`, `battle_contact`):
- the drone 6, 10 and 14 units ahead is hit by script 0x24, destroyed and blown up,
  with all four sounds; 40 units off, Circle lunges;
- a two-second turn moves no bone more than a quarter of what snapping would, and the
  body's path reverses at most 8 times;
- 15 units apart nothing moves (the old circles pushed the pair to 24). Walking at the
  drone, contact starts 5-6 units from its centre and Agrios gets no closer than 4.4.

### The four attacks

The Attack chip's b2 picks the attack (CSoftString 0x74 + b2): 0 Attack Low, 1 Attack
High, 2 Attack Far, 3 Auto Attack. `CBattleOke::Attack` (`FUN_08844a88`) plays the
body's script 0x24 for Low, 0x23 for High, 0x22 for Far, whatever the range; Auto picks
0x24, or 0x23 when the nearest enemy's bone 0 stands higher, when it's within the
body's reach and less than 90° off, else 0x22 (see "Mission 1"). For the Agrios:
- 0x24 (Low) arms segment 2 (bone 20, the arm's blade) low: the blade sweeps from 1.0
  to 6.3 units high;
- 0x23 (High) arms the same segment high: 4.2 to 10.3;
- 0x22 (Far) plants a foot, leaps (0x20E, 11 up, and 0x200, 28 forward, together for
  one frame), arms segment 1 (bone 19) for 20 frames and holds while airborne (0x208):
  a leap about 2.7 high and 0.4 s long, about 30 units forward in all (see "The attack
  lunge" below).

All four go through the same segments, hits, damage, sounds and wreck as "Mission 1"
describes. The user saw only a side shuffle: the Far lunge's 0x200 push went sideways
(the axis mix-up above), and Auto picks Far whenever the drone is past reach, as it is
at the start of the lesson battle. The lesson text says drones are hard to hit with
Attack High; in the port the high swing's lower end (4.2) still meets the drone's top
box when it stands 10 units ahead, which isn't checked against the game.

What Circle runs in the lesson battle: the manual OKE's program (`oke_l00_1.bin`)
starts with Button Input (type 9) and goes through Button Assignment (0x1B) judges,
one of them Circle (bit 4, the button table at `0x08c1c828`), to the Attack chip
(0x23, b2 = 3, Auto). So Circle does run the Attack chip; there is no other action on
it. At the start the drones stand 44.7 units away, past the Agrios' reach (25), so
Auto plays the Far lunge (0x22): the "strange lunge" is the game's Far attack. The
port lunged straight ahead, though, while the drones stand 26.6 degrees off: the turn
towards the target was missing. `FUN_08840be4`, run from CBattleOke's 30 Hz update
(`FUN_0884fa9c`) while the body is in an attack (action category 5) and not reeling,
turns the body towards the enemy Attack picked (`+0x9f78`) by the angle to it, at
most the body table's `+0x58` degrees a frame (10 for the Agrios) for the first 0.1 s
(`+0xb110`) and `+0x5c` (3) after; the port now does that (`home_tick`). Walked up to
a drone, Circle gives the low swing (0x24).

`chexa-battle-test --circle` (CTest `battle_circle`) lays the lesson battle out as
mission record 0 does (Agrios on spot 1, the drones on spots 2 and 0, 180 m) and
presses Circle: at the start it plays 0x22, arms segment 1 and turns from 26.6 degrees
off to straight at the nearest drone; with a drone 10 ahead and 15 degrees right it
plays 0x24, arms segment 2, turns to it, hits and destroys it.

`chexa-battle-test --attacks` (CTest `battle_attacks`) sets the lesson program's
Attack chip to each kind: each plays its script, arms its segment, hits and destroys
the drone; Far moves the body forward (over 3 units, sideways under a third of that).

### The attack lunge

The play-test report: the lunge was too short and the OKE never left the ground. What
the game does (Ghidra export), and what the port did before this change:

| | the game | the port before |
|---|---|---|
| Low 0x24, High 0x23 | no push at all: they move only by planted feet (0x20F) and the poses | the same |
| Far 0x22, the leap | 0x20E: push channel 4 along the body's up row (`FUN_08849084`, `+0xb610`), 11 x 67.5 for 1/30 s, with 0x200 28 x 67.5 forward | 0x20E skipped |
| gravity | `+0xb6b4`, in the acceleration only while airborne (`+0xb6ac` = 1); per stage (below) | none |
| the brake (12/s) | only on the ground with no push active (`FUN_0884df08`) | whenever no push was active, so the forward speed died a frame after the push |
| ground contact | after the move: ground within 0.3 below keeps it grounded (moved onto it); otherwise airborne; touching down lands it | none |
| 0x208 value 0 | holds the script while airborne (`FUN_08849248`) | skipped |
| range | not used: Attack (`FUN_08844a88`) only picks the script; the modifiers are 0 (scaled by the OKE's `+0x10`, 100 from the constructor `FUN_08858aa4`, no other writer found) or 4 (none) | the same |

Gravity: `CBattleScene` (`FUN_0885ecd4`) reads the map's CHLG file
(`land/param/mapNN_a.mpp`); its word +8 picks a `CStageSetup` row (`0x08c39138`, 16
bytes), whose first word picks 117.6, 19.6 or 294 (`0x08c392c8`, `FUN_08ab1508`), set on
each OKE (`FUN_0883eef8`). On the owner's disc map 07 has 19.6, maps 10 and 13 have
294, and the others 117.6 (`terrain_gravity`, read from the files at run time).

The port now does all of the rows above (`oke_motion_step`, `run_script`). The model,
its marker and its blades are drawn and tested at the ground's height plus the
leap's.

**World height over uneven ground** (2026-12-21). `FUN_0884df08` keeps the body's
height in the world (`+0x74`) and, after the step's move and the feet's step, tests
it against the ground under the place where the step ended (`FUN_08840018`). The port
keeps the height over the ground (`OkeMotion.h`), so each physics step now takes the
ground's change under the body off it (`OkeMotion.ground_fn`): a leap that takes off
higher than the ground it comes down on falls further. PPSSPP (Windows recording
`attack_far_ppsspp.csv`, Ferdiad Attack Far): the first press took off 0.117 above the
ground it landed on (0.267) and landed one game frame later (+16 not +15) and 1.955
further; later presses on level ground matched the port frame for frame. The port
before kept the leap the same on any ground. Test `battle_lunge` "ledge leap": off a
0.133 step under the leap the port now lands one game frame later and 1.85 further; a
step passed on the ground before take-off changes nothing. Pushes from contacts and
walls, done outside the step, still keep the height over the ground (not traced).

`chexa-battle-test --lunge` (CTest `battle_lunge`), the lesson Agrios with nothing in
the way, at gravity 117.6:

| chip | script | at 30 Hz | airborne | top | moved along |
|---|---|---|---|---|---|
| Attack Low | 0x24 | 27 frames | 0 | 0 | 10.1 |
| Attack High | 0x23 | 37 frames | 0 | 0 | 17.6 |
| Attack Far | 0x22 | 26 frames | 0.40 s | 2.68 | 31.7 |
| Auto, target 200 off | 0x22 | as Far | | | |
| Auto, target 10 off | 0x24 | 27 frames | 0 | 0 | 2.9 (it stops at the drone) |
| Far at gravity 19.6 | 0x22 | 82 frames | 2.25 s | 12.6 | 111 |

By hand from the game's rules: the leap starts at 24.75 units/s up and 63 forward, so
the top is v²/2g = 2.6 (a little less with the 0.3/s drag), about 0.4 s in the air
with no brake, about 25 units then and 4.5 more braking on the ground. Before the
change Far moved 7.3 units and never left the ground (checked by taking the up push
out: the test fails).

Known differences:
- Since 2026-12-19 (see "Turn speed" below) a pose lasts its frames, as in the game,
  and a script's last pose 0 isn't played (see "Script end" below): the table above
  was measured after both changes (before them Low ran 35 frames and High 46).
- The distances Low and High move come from planted feet (0x20F) and the poses. Before
  2026-12-20 the port counted a planted foot only within 0.3 of the lowest foot now;
  the game (`FUN_0884f434`) tests the foot's own height before the step against the
  ground + 0.3. Attack High's swinging foot dips under the planted one, so the port
  dropped it and came up short. PPSSPP (Windows, 2026-12-20, Ferdiad): High 21.02,
  Low 10.57, Far 34.89; port before 19.11, 10.39, 33.27. Cloud test (`battle_lunge`)
  after the fix: High 18.57 -> 20.86, Low 10.03 -> 10.19, Far 30.51 -> 30.25. Windows
  (2026-12-20): Low 10.57 and High 21.01 = PPSSPP (path within 0.01); Far 32.94 =
  PPSSPP's 2nd and 3rd presses (its 1st went 1.95 further, not traced). The foot rule
  alone made bodies 14 and 32 walk slower than PPSSPP: the game also moves the body
  up and down with the feet and stands it on its deepest planted foot. With that too
  (cloud): body 1 30.56 (PPSSPP 30.59), 14 57.85 (57.89, steps 2.12 / 1.81 / 2.14 /
  1.65 = PPSSPP, height swing 0.33 / 0.32), 32 45.07 (44.99), Ferdiad 22.68
  (22.69); test `battle_walk_speed`.
- Flying and hovering bodies are ported (2026-12-11): the body's move type (body table
  -4, `FUN_089ee008`) 2 hovers 1.5 over the ground, 4 flies at its start height (20-100,
  rounded up to 10; `FUN_0883f7d0`), while the stage's gravity kind isn't 2
  (`FUN_0885fcd4`) and it has energy. Each frame `FUN_0884df08` pushes the height
  towards the target (+ a small sine bob; a flyer keeps at least 15 over the ground)
  by gravity x a ratio clamped to 1.2, and clamps the climb and fall to the body
  table's caps (`oke_motion_step`, `flight_setup_oke`). k and the caps are the body
  table's `0x08c14dc8` / `dcc` / `dd0` (`FUN_089ed8f8` / `_920` / `_948`), `+0x44` /
  `+0x48` / `+0x4c` of the port's row (which starts at `0x08c14d84`); before
  2026-12-20 the port read one word late (body 25: k 20, caps 20 / 30 instead of 16,
  20 / 20). A flyer starts 10 over the land's highest point (`FUN_08869a28`), still and
  not in the air (`+0xb6ac` = 0: `FUN_0884b7ec` sets it before the altitude is set),
  and climbs to its altitude, overshooting; a hovering body starts on the ground.
  Before 2026-12-20 the port started both at their height and in the air. PPSSPP
  (Windows, 2026-12-20, stage 2, empty program): body 25 from 10.53 to 25.39 at 1.33 s,
  then about 18.4, settling near 20; body 27 to 23.8 at 1.6 s. The port matches
  within 0.01 at frames 10, 40, 60, 90, 150 and 300 (test `battle_altitude`) since the
  physics steps once a 30 Hz frame (see "Script end"); in 1/60 s steps it was up to 1.3
  off. Hovering bodies not compared with PPSSPP. 0x208 value 1 (wait for the weapons) is ported. The camera stays on the ground point during a leap.
- The landing doesn't clear the downward speed: the ground's brake takes 0.4 of it a
  frame. Until it is under 1 unit/s the body counts as landing (`+0xb6a0`, only after
  more than 0.1 s in the air): new orders are refused (7) and no action chip counts as
  finished, about 8 frames for an Agrios' jump, as in PPSSPP (2026-12-26). Before, the
  port zeroed the speed (a guess).


### Script end (2026-12-19)

Every body script on body 31 (and the others checked) ends on pose 0, the stance, for
6 frames. The game doesn't play it: after each frame's script step, `FUN_08859390` asks
`FUN_08858bb4` whether the body script is done, which is true past the last command
**or at the last command when that is pose 0**, and then starts the idle script 0 over
(`FUN_088595f4` -> `FUN_08858b2c`: counter 0). So that pose 0 starts its blend and the
script hands over in the same frame; the idle script (pose 0 alone) is "done" every
frame and so restarts its blend every frame. The port played the 6 frames out, so every
swing, step and turn script ran 0.2 s long; the battle HUD's action name (the script's)
showed Attack Low for 0.87 s on Windows where PPSSPP showed 0.69 s. Now 0.73 s on body
31 in the cloud (22 frames). Ported in `oke_motion_step` (`script_done`). Not yet
compared with PPSSPP after the change. Walking isn't changed by it (the walk loop
never reaches its end while the Move runs); see "Walking speed" below for its gap.

**The idle script from the start** (2026-12-19). `CBattleOkeAction`'s constructor
(`FUN_08859200`) sets the body script to 0 and the weapon script to -1, so the idle
script plays from the battle's first frame. The port used to start with no body script
(-1) until something played one, so an OKE that only stood and fired never ran it. That
matters for bones the weapon poses leave out (FLAG), such as Ferdiad's launcher (bone
15): they show the body layer, and the idle script's pose 0 blends them every frame
from the skeleton as it stands (6 frames, started over each frame). After the aim
(which turns the launcher level) a launcher volley now eases it back up over about
0.4 s, as PPSSPP does (0.4-0.5 s), instead of snapping up at once (test
`battle_fire_turn`).

### Walking speed (2026-12-19)

Body 31 walked at 21.5 units/s in the port and 22.5-22.9 in PPSSPP (Windows, HUD
distance). The walk cycle was the same, 16 frames in both, but the port's HUD speed
fell to 42 km/h (35 backward) once every 8 frames, where PPSSPP stayed between 80 and
88. Cause: `FUN_0884f434` counts a planted foot's time (`+0xb5a8`) as spent under 1e-5
(stored as 0); the port only clamped it at 0, so after n steps of 1/60 s a little float
dust was left and the foot that had just been lifted stayed planted one step more. The
mean of the two feet, one moving against the other, nearly stopped the body for that
step. Now the port uses the 1e-5 rule. `chexa-battle-test --walk-speed` (CTest
`battle_walk_speed`, fails without the fix: 21.4 units/s, slowest frame 37 km/h): 22.65
forward and 22.71 back, slowest 1/30 s frame 72 km/h. Not yet compared with PPSSPP
after the change; the port's frame-to-frame speed still swings more (72 to 90 km/h
per frame) than PPSSPP's HUD showed (80 to 88), not traced.

The game's foot move (`FUN_088405fc`: foot points before the skeleton step, `+0xb0b0`,
minus after, `+0xb070`) is the pose change at the body's last placement; the port's
`walk_step` also counts the step's heading change (the body swings round a planted foot
while it turns). Not changed; it doesn't matter for a straight walk.

### Turn speed (2026-12-19)

The standing turn (script 5 / 6, Rotate) ran about a third faster than PPSSPP: Rotate
135 on body 31 went from 20 to 100 degrees at about 170 degrees/s (PPSSPP about 125)
and ended at 175 (PPSSPP 139.5). Four game rules, now ported:

- The scripts run once a game frame (`CBattleOkeAction::Update`, `FUN_08859390`,
  called from `FUN_0884c818` with the frame's step), 1/30 s at the game's 30 fps. The
  port's battle steps at the display's 1/60 s, so `oke_motion_step` now runs the
  scripts on their own 30 Hz clock (`script_clock`). Since 2026-12-20 the physics
  (`FUN_088407a0` -> `FUN_0884df08`) steps there too, once a frame with 1/30 s, right
  after the scripts, as in `FUN_0884c818`: the bodies move 30 times a second, as on
  the PSP (it was 1/60 s steps on every display frame; found with the flyer climb,
  see "Flying and hovering").
- A pose's time left (`+0x13e0`) goes down by the step and counts as spent under
  1e-5 (`FUN_08a6cd6c`, read by `FUN_0884922c`), so a pose of n frames lasts n frames.
- The turning push is scaled by (cap - |spin|) / cap, 0 at or over the cap, while the
  body doesn't already spin against either push (`FUN_0884df08`); the cap `+0xb678` is
  the push's value x 0.26666668 (`0x08cce2cc`, set at start-up by `FUN_08855f0c`), set
  by `FUN_088484f8` / `FUN_088485cc`.
- A turn's observer that is done (`FUN_0883ac64` bit 2) also ends both turning pushes
  (`+0xb670` / `+0xb674` = 0, `FUN_08840494`).

`chexa-battle-test --turn-speed` (CTest `battle_turn_speed`, fails without the fix):
Rotate 135 now 130 degrees/s and ends at 143.1, Rotate 45 ends at 54.4. PPSSPP
(Windows, 2026-12-19): about 125 degrees/s, 139.5 and 51.5. The 3-4 degrees more coast
are not traced; the port's physics stepped at 1/60 s where the game steps at
1/30 s. Since the physics steps at 1/30 (2026-12-20): 126 degrees/s, Rotate 135 ends
at 142.6 and Rotate 45 at 51.8 (cloud test; not yet compared with PPSSPP).
Not yet compared with PPSSPP after the change. `battle_turn` now allows one small
back-step per pose change (12 in 2 s; it measured 9, before 6 with the faster turn),
and `battle_auto_rotate`'s walking case allows half a degree past the cone's edge,
which a walk rides (the bearing drifts out, the turn brings it back in).
### Movement rules (2026-12-25)

Found while porting the debug menu's OKE EDIT, whose preview had them first. All read
from the export (the brake also in the machine code), port `oke_script.c`, test
`battle_move_rules`. **PPSSPP (Windows, 2026-12-25):** the Target Drone's Move
30 covers 36.25 units there; the port now 35.5-36.3, before 30.31. The other rules match
too, frame by frame (2026-12-26, see "Compared with PPSSPP" below).

- **Tanks roll** (`FUN_0884df08`, body type 3: bodies 20-24, 30 and 36). Their ground
  brake, on the speed and on the turn, is 0.4 x (0.07 + 0.93 x min(1, 2 x (1 - c))), c
  the share of the speed along the facing. So rolling straight ahead or back leaves 7%
  of the brake, 60 degrees or more off the facing all of it. A standing tank has all of
  it too. Cloud numbers for body 20 (Bad Dream, load 71%), before and after:

  | | before | after |
  |---|---|---|
  | rolls on after a stop at 121 km/h | 1.6 units | 18.3 units, about 3 s |
  | Move 150 forward ends at | 151 | 168 |
  | Rotate 90 from standing ends at | 95 | 107 (its turn script also pushes it forward) |

  The top speed is the same. A Target Drone (body 30) hit from the front by one gun shot
  rolls back 49 units, before 11.
- **The turn cut** (`FUN_0884321c`): each new body script cuts the spin the body has to
  0.4 when `FUN_0884cee8`'s category 3 holds: the new script is 0xF-0x17 (the jumps), or
  a fire script (0x2A-0x2E) plays on the weapon layer. The return to the idle script at
  a script's end doesn't come this way.
- **The walk cap** (`FUN_0884f434`, `+0xb684`): for a new script's first two poses the
  planted feet move the body at most 55.6 units/s (200 km/h). With every walk of every
  body at load 50% it acts on 19 frames of 189 walks.
- **Poses of 0 frames** (`FUN_08a6cd6c`, `FUN_0884922c`) don't blend and don't wait. On
  the disc only the fire scripts have them, for the aiming pose at fire setting 1, so
  those shots now come one frame (1/30 s) sooner.
- A speed or a turn under 1e-5 is braked fully.

Saved replays play the battle again from the buttons, so one recorded before this change
can go differently.

### Orders and the body's scripts (2026-12-26)

Read from the export; port `battle_sim.c` and `oke_script.c`, test `battle_orders`.
Compared with PPSSPP, see the end of this part.

- **An order the body has no script for is refused** (`FUN_08843b74` -> `FUN_08843798`,
  answer 3): Move, Jump, Quick Movement, Quick Rotation, Attack, Defense and Special Move.
  The chip doesn't wait, so the program goes on at once. Tanks (bodies 20-24, 30, 36) can't
  move sideways or diagonally, jump or dash to the side; most hovering and flying bodies
  can't jump or attack. Before, the port let a body slide along the ground for a missing
  jump, and gave a missing attack 10% damage at 36 units.
- **Defense** (`FUN_08844d1c`) plays script 0x25 or 0x26 and puts b3 in the loop counter, so
  the guard pose is held that many frames more. The damage cut counts while the script
  plays: 0x25 ×0.7, ×0.4 for a swing; 0x26 ×0.8, half of that for a hit with flag 0x20.
- **Special Move** (`FUN_08844db4`) plays the body's own script 0x27-0x29. The port did a
  quick side step before. Leaving one cancels the shots it asked for (`FUN_08849334`).
- **A turn kept through a jump** adds no turning push off the ground
  (`FUN_08848844`, `+0xb6ac`), unless the body hovers or flies. Before, an Agrios that
  jumped while turning spun up to 800 degrees a second in the air.
- **The turn during a walk or a jump** pushes with the body table's `+0x3C` / `+0x40` as it
  stands, in rad/s² (`FUN_08848844` hands it straight to `FUN_088485cc` / `FUN_088484f8`).
  Only the script commands' values are multiplied by 2.618 (`0x08cce2d0`). The port
  multiplied both, so an OKE turned 2.6 times too hard while walking or jumping. The
  Agrios walking and turning for 2 s now turns 86 degrees (231 when it only turns).
  PPSSPP confirms the jump's value (push 30.0, cap 8.0 rad/s on body 1).
- **Two watches** (`CBattleOkeObserver`, `+0xb430`, `FUN_0883ac64`): a Move's distance and a
  Rotate's angle run side by side, just before the chips of each frame. A Rotate during a
  walk therefore ends at its amount while the walk goes on, and a turn goes on through a
  jump and still ends at its amount. The port had one watch: a Rotate during a walk never
  ended by itself. A finished Move is Halt Action 1, a finished turn Halt Action 2 plus the
  end of both turning pushes.
- **When a waiting chip goes on** (`FUN_08844010`) depends on its kind: Move and Rotate by
  the script and the watch, Jump by the jump script, the fire chips when the fire script
  has played out (`FUN_0884421c`), not at the shot. Being hit (Action Assessment 8,
  `FUN_08846040`) also ends the wait. The port waited for "nothing going on".
- **Action Assessment** (chip 0x10, `FUN_08846040`): 0-8 the kind of action (still, moving,
  turning or a turn queued, jumping or firing, firing, attacking, defending, special move,
  hit), 9 no lock, 10-13 the option in slot 1-4 runs, 14 a weapon is readied, 15 Auto Rotate
  is on, 16-20 weapon 1-5 is the readied one. The port read the numbers as directions (a
  wrong guess).
- **Halt** of n waits n frames; float dust made it n + 1.

**Compared with PPSSPP** (Windows, 2026-12-26, map 2, read from the emulator's memory every
game frame; test OKEs that run by their own program). Nine runs, 8-28 s each, against the
port's cloud build: Bad Dream's Rotate 90 and Move 150; a tank and an Agrios (body 1) that
jump during a Rotate 180; Move 150 and a gun shot; three shots at fire settings 1, 2 and 0;
body 14's walk; a Rotate, and a jump, during a walk; Defense 0 and 1 and Special Move 0-2; orders a tank has no script for.
**Every frame agrees**: the chip, the body's script, the place within 0.09 units, the heading
within 0.003 degrees. The fire script and its shot come on the same frames.

- The PPSSPP log is written after the frame's sight step and before its chips, the port's at
  the end of the frame, so the port's line n is PPSSPP's n + 1. For the same reason the aim
  script 0x2f that follows a fire script shows for one frame in the port's log only.
- **A knocked-down body tumbles by random numbers** (`ragdoll_start`: the throw's strength
  and the spin's direction), and the two don't start from the same random numbers. The hit
  drone slid to 359.32, 213.50 in PPSSPP and 359.25, 213.55 in the port, but got up facing
  166 degrees there and -96 here. That can't be compared without the game's random state.
- **Not compared:** the damage cuts of Defense, a hit that ends a wait, Action Assessment.

### The Software Setup card: which OKE fights, who drives it, walking while turning

The play-test after the Software Setup lesson reported three problems: every attack
chip gave a small forward lunge, the pad still moved an OKE whose card said Auto, and
Up or Down with Left or Right did only one of the two.

**Which OKE fought (the cause of the first two).** Scene op 0x2C ("the battle team's
member", `FUN_088e6e30` case 0x2c) sets the game-common block's selected team to 0
(`+0x40c04`) and rewrites team 0: member 0 becomes card v (`FUN_08ad31fc`, the spot
is kept), members 1 and 2 are emptied. The port read the op's argument and did
nothing with it. In the scripts, `tutorial03a` sets card 1 (op 0x2B, the current
card) and team card 1, and `tutorial03_succeed` sets card 2 for both. Card 2 is the
story's second preset (`oke_l00_2.bin`), an Agrios whose program holds only Returns,
and Software Setup has the player program it. So in the port the lessons after OKE
Controls still fought with card 1, the lesson-3 manual Agrios:
- Its program has Button Input and Button Assignment chips, so the battle gave it the
  pad.
- Its one Attack chip is Auto behind Circle. With the drone past reach, Auto plays
  0x22, the Far lunge.

The chips the user placed on card 2 never ran. The port now carries out op 0x2C.

**Who drives an OKE.** `CBattleScene::ControllerSet` (`FUN_0885f244`) gives a controller
to every OKE, on either team, whose program has a pad chip (`FUN_089ee26c`: Button
Input 9, Button Assignment 0x1B, Analog 0x1C, or a type 5 chip with b3 0x26-0x28). It
asserts at most one. The card's Manual mark (`drawWeightLine`, `FUN_089e4cf0`) uses
the same test. No mission or battle setting is involved: `buildBattle`
(`FUN_08819478`) sets no control flag, and `+0x6c8` of the battle settings only picks
which controller object is made. The other kind wasn't followed, since it may be
the network one. The port already used this rule (`team_trade_manual`, the same test
as `oke_card.c`). With op 0x2C the OKE that fights is now the card the player
programmed.

**Walking while turning.** The lesson OKE's program runs Rotate (Right / Left) and then
Move (Up / Down) on every pass, both with b3 = 1 (no wait). The port had one motion
script per OKE, so each chip's script replaced the other's: Up + Right turned at 671°
in 2 s and moved 2.4 units (Up alone: 32.5). The game keeps a second slot, `+0xb59c`:
- Rotate (`FUN_088445b0`) while a walk plays (`FUN_0884cee8` category 0x15: scripts
  1-4, 7-10) doesn't call SetScript; it puts the turn script (5 right, 6 left) in
  `+0xb59c`.
- Move (`FUN_08844450`) while a turn plays (category 0x18: script 5 or 6) first puts
  that turn in `+0xb59c`, then starts the walk.
- Each pose command (`FUN_088486e0`) first calls `FUN_08848844`:
  - On the idle script (category 0), the queued turn becomes the script.
  - On something that isn't a walk (category 0x17: 1-4, 7-10, 0xf-0x17), the queue
    is dropped.
  - On a walk, the turn command's own handler runs: CBattleOke's vtable `+0x1fc`
    (`FUN_088485cc`, as 0x205) for 5, `+0x1f4` (`FUN_088484f8`, as 0x204) for 6. Its
    value is the body table's `+0x3C` (`+0x40` for scripts 0xf-0x17), over the pose's
    time.
- Halt Action 2 drops the queue, 0 too; Halt Action 1 stops the walk, so a queued turn
  starts at the idle script's first pose (`FUN_08844278`).
- `FUN_0883f0b4` lists the scripts that play: the main one, `+0xb59c`, the weapon
  slot.

The port does the same (`turn_queue` in `OkeMotion`, `queued_turn` in `oke_script.c`).
For the Agrios the body's `+0x3C` is 4 and turn script 5 is "0x205 value 4, 5 frames"
before each 5-frame pose. The script's 4 counts 2.618 times, the table's once, so an OKE
turns slower while it walks: holding both for 2 s walks 35 units along the facing and
turns 86° (231° standing), round a circle. (Until 2026-12-26 the port turned just as fast
in both.)

| Part | Real or guess |
|---|---|
| Op 0x2C rewrites team 0 to card v alone, spots kept | **Real** (`FUN_088e6e30`); the selected-team word `+0x40c04` has no port equivalent (the story's mission screen uses team 0) |
| Pad control only for a program with a pad chip, same test as the Manual mark | **Real** (`FUN_0885f244`, `FUN_089ee26c`); the second controller kind (`+0x6c8`) not followed |
| The attack chips on a program OKE | **Real**, unchanged: they already played 0x24 / 0x23 / 0x22 / Auto's pick (see "The four attacks") |
| The turn queue: Rotate during a walk, Move during a turn, Halt 0 / 1 / 2 | **Real** (`FUN_088445b0`, `FUN_08844450`, `FUN_08844278`) |
| Jump | **Real** (mostly) (`FUN_08844808`, 2026-12-12) | The direction (0-7, 8 = on the spot) picks a script from `0x08bd24c0` (0x13, 0x12, 0x10, 0x11, 0x15, 0x14, 0x17, 0x16, 0xF). The script does the leap: 0x20E pushes the body up (`oke_script.c` lift), gravity pulls it down, its 0x208 0 holds the last pose until it lands. A turn that plays is kept at `+0xb59c` and goes on in the air (walking turn body `+0x40`). The chip waits on category 0x19 (`FUN_08844010` case 4). Until 2026-12-12 the port slid the OKE along the ground at 1.5 x its walk speed for 0.6 s (270 km/h on the HUD, owner's report). Test `battle_jump`: every body with the script leaves the ground, lands, then the chip finishes. PPSSPP (Windows, 2026-12-26): a jump on the spot during a turn (body 1) matches frame by frame, height included |
| Orders while in the air | **Real** (`FUN_08843b74` -> `FUN_088437d4`, 2026-12-12) | Move, Rotate, Jump, Quick Movement / Rotate, Attack, Defense and Halt 0 are refused (4) while the body is off the ground (`+0xb6ac`), unless its body type (`+0xb6b0`, `FUN_089ee008`) is 2 Hover or 4 Flying; also while a hit reaction plays (5, scripts 0x57-0x60; the script alone counts, since 2026-12-27). Without this a Jump chip run again in the air stacked leaps (an arena OKE reached 43 units up) |
| The queued turn at each walk pose, value body `+0x3C` / `+0x40` | **Real** rule; the turn's time being the pose's time is read from the call (Ghidra hides the float registers): a **guess** that agrees with the data |
| The `+0xb6b0` / `+0xb6ac` state check in `FUN_08848844` | Not ported |
| SetScript's script types (`FUN_08859720`: type 2 stops and clears `+0xb59c`) | Not ported; the port's `set_script` acts like types 1 and 3 |
| Attack's `FUN_08843b74` check before starting (the script's slot and the player's `+0x180`, the reaction scripts 0x57-0x60, state `+0xb6a0`) | Partly: the port refuses during a reaction only. Not needed for these reports, not tested |

Tests (CTest `battle_move_turn`, `battle_chip_attacks`, `story_steps`):

```sh
build/pc-m32/chexa-battle-test --move-turn -v     # Up/Down + Left/Right: walks and turns
build/pc-m32/chexa-battle-test --chip-attacks -v  # one Attack chip on card 2, no pad
build/pc-m32/chexa-story-test -v | grep -E "lesson 3|fights|attack chips"
```

- `--move-turn`: each pair walks at least half as far along the facing as the walk
  alone, turns more than 10° the right way, and has the turn queued.
- `--chip-attacks`: card 2 with one Attack chip (exits into a Return). For Low, High,
  Far, Auto near and Auto far it checks:
  - the script (0x24, 0x23, 0x22, 0x24, 0x22);
  - that the segments armed and the push channels used equal those the script's
    commands name (0x20A, 0x200-0x203);
  - that the script plays its whole pose time;
  - that the OKE isn't manual, and holding Up + Right + Circle gives exactly the same
    run.

  The lesson OKE, with its pad chips, is manual and Up walks it.
- The story test: after `tutorial03_succeed` the team is card 2 alone on spot 1.
  Card 2 with only Attack chips is Auto on the card and not manual in the battle.

**`--debug-actions`** (the game and `chexa-battle-test`) logs, at the battle's start,
one line per OKE: "manual, the pad drives it" or "program", and the chip that makes it
manual. Then one line per OKE for each frame where it ran an action chip, or its
script, pose command, queued turn or armed segments changed:

```
[actions] oke0 side 0 "": program (no pad chip: the program alone)
[actions] t=22 oke0 manual pad=0030 | chip p0 (1,4) 0x1E b2=2 b3=1 -> move(2,0)=0 | script 0x01 pc 1/11 turn-queue 5 | push fwd 0 left 0 spin 600 | segs 0x0 | at 359.9,399.7 heading 0.5
```

The fields are:
- the battle tick and the OKE;
- the pad bits it reads (manual only);
- each action chip run that frame: program, row and column, chip type, b2, b3, the
  action with its arguments and its result (0 accepted, 0x10 refused while reacting);
- the motion script (the animation id) and its command index;
- the queued turn;
- the active pushes along and across the facing, and the spin;
- the armed attack segments (bit n = segment n);
- the position and heading.

During an attack (scripts 0x22-0x24) it also logs one `[attack]` line every frame,
then one when the script ends:

```
[attack] t=20 oke0 script 0x22 0.317 s pc 7 | moved 13.87 along, -0.05 across | height 2.56 (top 2.56) airborne | speed along 59.8 up 6.3
[attack] t=67 oke0 script 0x22 ended after 1.100 s
```

These are the time since the attack started, the script command, the distance from
where it started (along its heading then, and across), the height above the ground
with the highest so far, grounded or airborne, and the forward and upward speeds.

### Counters

The counter chips, from the Ghidra export (`CBattleOke`). Code: `src/game/pgcounter.c`
(arithmetic) and the "counter chips" part of `src/game/battle_sim.c`. Test:
`chexa-counter-test` (ctest `counter_chips`), which needs no game files.

**Storage (real).** Each OKE has 8 counters at `+0xaf18`: 32-bit integers holding the
value x 100, so 1.5 is 150. Every write is clamped to -9,999,999 .. 9,999,999. The
port starts them at 0 each battle (the constructor's clearing wasn't traced: a guess
that matches every chip reading 0 before any write).

**Team channels (real).** The OKE manager (`scene + 0xd28e0`, `FUN_0886023c`) keeps 8
channels per team at `+0x38 + team * 0x20 + channel * 4`. Send Counter (0x07,
`FUN_08847cd0` -> `FUN_0881f9b8`) writes counter b2 into channel b3 of its own team
(`+0x9f84`); Receive Counter (0x08, `FUN_08847d48` -> `FUN_0881f9d0`) reads channel b3
into counter b2. The other team's 8 are separate, so the enemy can't read yours. There
is no delay: a Receive later in the same frame sees the Send. In the port they are
`Battle.channel[side][8]`, cleared by `battle_sim_start`.

**Control Counter (0x06, `FUN_088555ac`, real).** The operand is the chip's 32-bit
value (b4's signed 16 bits above b2's 16 bits), or counter b6-high when that is below
8; the result goes to counter b6-low. Byte 7:

| b7 | Operation | Notes |
|---|---|---|
| 0 | set | also any value above 18 |
| 1 / 2 | add / subtract | |
| 3 | multiply | in float, to thousandths, +1 when the last digit is above 4, then / 10 (so it nearly always truncates) |
| 4 | divide | by 0: refused, 0xE |
| 5 | whole part of the operand | toward zero |
| 6 | power | exponent 0: refused, 0xE. The export loses the base's argument; the port takes the counter (a guess) |
| 7 | absolute value of the operand | |
| 8 / 9 | larger / smaller | |
| 10 | square root of the operand | negative: refused, 0xF |
| 11 / 12 / 13 | sin / cos / tan of the operand in degrees | tan at 90 + 180n: refused, 0x10. The functions are the fdlibm `sinf` / `cosf` / `tanf` (`FUN_08b47828` / `FUN_08b475ec` / `FUN_08b4793c`) |
| 14 | arctan, in degrees | |
| 15 | NOT | on whole numbers |
| 16 / 17 / 18 | AND / OR / XOR | on whole numbers |

Multiply, divide, power and square root limit the float to +-99999.99 first. A
refusal is only the chip's result; the counter keeps its value.

**Assess Counter (0x1A, `FUN_08847c58`, real).** Counter b6-low against the operand
(same rule as Control Counter), with `FUN_08a184f0`: b7 0 "at least", 2 "equal",
anything else "at most". 1 takes the branch.

**Input Counter (0x05, `FUN_08854c1c`).** Writes source b3, x 100, into counter b2.
Sources 9-0x12 and 0x1A need a target (`+0x9f74`, set by the search and lock chips)
and are refused (0xC) without one; source 8 writes 0 instead.

| b3 | Source | Port |
|---|---|---|
| 0 | live team-mates, not counting itself | real |
| 1 | live enemies | real |
| 2 | seconds elapsed, in tenths (limit - left) | real |
| 3 | random 0-99999 | real (the port's own generator) |
| 4 / 5 / 6 | own x, z, height | real: from the map's middle; the height counts the ground's |
| 7 | own heading, degrees | real: 0 looks along +z, so the port's heading + 180, wrapped to +-180 |
| 8 | target number + 1 | real |
| 9 / 10 | direction / elevation to the target from the body | real: to the point aimed at |
| 0x0B-0x0D | target x, z, height | as 4-6 |
| 0x0E | target heading | as 7 |
| 0x0F | target body type + 1 | real (`FUN_089ed210`) |
| 0x10 / 0x15 | target's / own action code (`FUN_0883f15c`) | real |
| 0x11 / 0x12 | distance to the target, with / without height | real |
| 0x13 | seconds left | real |
| 0x14 | own number + 1 | real |
| 0x16 / 0x17 / 0x18 | heat, HP, energy ratio x 10000 | real (energy: `FUN_0883da1c`, the energy left over the start value; see "Energy") |
| 0x19 / 0x1A | own / target speed in km/h, rounded | real (units per second x 3.6) |
| 0x1B-0x1F | ammo of weapon 1-5, 0 once broken off | real |
| 0x20-0x23 | `+0xa2a0[n]`: option slot n's uses left | real (Activate Option, see "The target judges and the other late chips") |
| 0x24 | `+0x9f8c` (500, shorter in a fog, doubled while an option of type 7 runs) | real |
| 0x25 | 3.14 | real |
| 0x26 | latched buttons as the chip's 10 bits | real |
| 0x27 / 0x28 | stick x / y - 128, manual OKE only | real |
| 0x29 / 0x2A | the sight's direction / elevation | real |
| 0x2B | readied weapon + 1 | real |

**Counter and Lock-On (0x31, `FUN_088475a0`).** Counter b2, rounded, / 100, minus 1 is
an OKE number. If it isn't the OKE itself and passes `FUN_088604e0` (with the size
`+0x9f8c` = 500 and twice that), it becomes the target; otherwise 0xD. It can lock a
team-mate. The OKE must be in play and within a circle of the search range. OKE numbers are the port's `Oke.index`;
that the game numbers them in the same order is a guess.

**Counter-Type Reticle (0x28, `FUN_08847b3c`).** Like Move Reticle (`FUN_0883c0d4`) with
the direction from counter b2 (clamped to +-180 degrees) and the elevation from counter
b3 (+-90); b4 = 1 is relative to where the sight points. Needs a readied
weapon (0x11).

What has been compared with PPSSPP: see "Ranges, scans and aiming chips" below.

### Ranges, scans and aiming chips (2026-12-27)

Read again from the export when the last partial chips were finished. Before that the
port answered most of these with "is an enemy in the range?".

**A range** is a sector or a rectangle in the frame of an OKE (or a turret), and its distances
go through the game's step table (`0-50` two units a step, then coarser).

- Sector (`FUN_0887e86c`): near <= distance < far, and less than b3 degrees off the direction
  b5 x 2. The edge itself is outside, so even a sector of 180 to both sides leaves out a
  target exactly behind. Every range also ends at the search range (`+0x9f8c`: 500, shorter
  in a fog, doubled by an option).
- Rectangle (`FUN_0887eab8`): the angles between its corners as seen from the target add up
  to a full turn (6.2203536 radians or more).

| Chip | What the game asks | Function |
|---|---|---|
| 0x0C Scan for OKE | how many OKEs in the range against b7-low, by b7-high (0 at least, 2 equal, else at most). Team b6-low: 0 the other, 1 its own, 2 both and seen up to 50 away in any fog, 3 the ones hidden from it: within 50 but past the search range. Kind b6-high: the movement kind, 5 any, 6 all that don't fly (Lock-On swaps those two, this chip doesn't) | `FUN_08854694` |
| 0x0E Scan for Projectiles | bullets of **either** team that fly towards the OKE (less than 90 degrees off), and mines whichever way they roll; kind b6 (column `+0x10` of the bullet row, `0x08bcb1a4`; 8 ground mines, 9 aerial mines, 11 all), count as above | see `t_scan_projectiles` |
| 0x0D Scan for Obstacles | a stage object standing whose middle is in the range, or, within 50 units, any corner of its model's box; and the top of its boxes at least / at most b6 | see `t_scan_obstacles` |
| 0x0B Assess Battle Area | "yes" when the area isn't wholly on the map. For a sector the game compares the direction of each map side with half the sector's width plus asin(part outside / reach); that arc is narrower than the true one, and the port keeps it. The near distance counts only when the OKE itself is off the map | `FUN_08845840`, `FUN_08862384` |
| 0x12 Assess Time | b4 1 the time **left** (`+0xd4b78` counts down), else the time gone, in tenths of a second | `FUN_088463a8` |
| 0x14 Assess Location From Target | b6 1 measures from the target's turret instead of its body | |
| 0x27 Firing Direction | b2 x 2 degrees round from the front, b3 x 2 up. The direction is fixed in the world when the chip runs. The port had taken b3 for the turn, so a chip set to fire upwards fired sideways | `FUN_088452c8`, `FUN_08841ab8` |
| 0x2A / 0x28 reticle chips | direction and elevation, the elevation kept to 90 either way | `FUN_0883c0d4` |
| 0x26, 0x27, 0x2B fire chips | refused in this order: 0x11 no weapon readied, 5 hit or down, 7 just after a hard landing, 8 mount broken off, 9 no rounds; Select and Fire asks for its target after that (0xd). A dash, attack, guard or special move is halted first (refused with 0x12 only when it can't be). The fire setting is taken only when the fire script really starts | `FUN_08843ba8`, `FUN_0884299c` |

**When a Firing Direction shot leaves** (`FUN_0884114c`, `FUN_088509bc`). The gun must be
fully raised, and then either the mounts have been settled for 2 frames (every aimed mount
within 10 degrees of its goal, the turret turning less than 1 degree a frame; `+0xaf78`,
`+0xaf74`), or they have been turning for 0.2 s with the gun up (`+0xaf7c`), as with a
direction the mount can't reach. The port always waited the 0.2 s, so the chip took 17
frames instead of 12. Test `battle_gun_mount`.

Tests: `late_chips` (34 of its checks fail on the code before this change).

**Compared with PPSSPP** (Windows, 2026-12-27). Test OKEs with one answer after another, an
Agrios on flat ground against an OKE that stands still, one battle for each program:

| Chip | Result |
|---|---|
| Scan for OKE (0x0C) | 88 of 89 answers the same. The other is a target exactly on the edge of a 20 degree half-width sector, where the last digit of the sine decides |
| Assess Battle Area (0x0B) | all 56 the same |
| Scan for Projectiles (0x0E) | all 267 the same |
| Assess Target Location (0x13), Location From Target (0x14), Line of Fire (0x19) | all 57 the same; no hill or stage object was in the way |
| Assess Time (0x12) | 20 of 22; the other two asked for 250 s left, and the PPSSPP battle was 120 s long, the port's 600 s |
| Move Reticle (0x2A), Counter-Type Reticle (0x28) | all the same, after one fix: the sight itself goes to 90 up, the port stopped at 89.5 |
| Input Counter (0x05) | sources 4, 5, 9, 11, 12, 14-18, 21 and 36 the same. The heights (6, 13) are 0.26-0.4 higher in PPSSPP and sink a little in a walk, so the elevation (10) is up to 0.04 degrees off; the walking speed (25) read 87 against 90 km/h in the frame looked at; a half turn is -179.99 against -180. The other sources weren't looked at |
| Firing Direction (0x27) | all five shots take 12 frames, after the fix above. PPSSPP's straight shot hit and the other four missed. In the port the straight one hits in 114 of 200 battles with different random numbers (the bullet's own spread; it passes the edge of the drone's box) and the other four never |
| Alert (0x34) | the five pictures and "off" the same. The port beeps once a second for its 3 s; in recordings, sounds 0, 1, 2 and 4 match PPSSPP's, 3 is unconfirmed and 5 is silent. Nobody has listened to them, and the preview in the chip editor (triangle) isn't tested |

Not compared: Scan for Obstacles (0x0D), Counter and Lock-On (0x31), Select and Fire's new
refusals (0x26), hills and stage objects.

### The target judges and the other late chips

Ten chips that did nothing before (branch `claude/project-thread-7e9amh`). Each is
written from its `CPgChipTarget` slot in the Ghidra export; the parts the export
doesn't show are marked **guess**. Test: `chexa-chip-judge-test` (ctest `late_chips`,
no disc needed). Only Assess Line of Fire and Alert have been compared with PPSSPP (see
the table above).

"The lock" below is `CBattleOke +0x9f74`: the OKE Lock-On or Counter and Lock-On
picked. Without one, `FUN_08843708` returns 0xC and the judges answer "no". In the
port it is `Oke.locked` with `Oke.target`.

**Determine Remaining (0x0A, `FUN_088456e4`), real.** b4 picks what to count: 0 the
readied weapon's rounds (0 with nothing readied or its mount broken off), 1-5 that
slot's rounds (`+0xa304`, 0 if broken off), 6 and up the uses left of option slot
b4 - 6 (`+0xa2a0`). Compared with the 16-bit b2 by `FUN_08a184f0` (b5: 0 at least,
2 equal, else at most). The game reads past option slot 3 unchecked; the port answers
0 there.

**Assess Target Movement (0x15, `FUN_08846c94`), real.** b2 0-8 is the target's action
category (`FUN_0884cee8`, 2 is changed to 0x1c), 9 its shield option (part type 9) is
running (`FUN_0883e0bc`), 10 its heat is over its limit (`FUN_0883d8e0` > 1), 11 its
own lock is this OKE. The categories by the script in the body's main layer
(`FUN_0883eff4`; 0x5b while knocked down):

| b2 | Category | Scripts |
|---|---|---|
| 0 | still | 0 |
| 1 | moving | 1-4, 7-10, 0x18-0x1f |
| 2 (0x1c) | turning | a turn queued (`+0xb59c`), or 5, 6, 0x20, 0x21 |
| 3 | jumping | 0xf-0x17; the export's case falls into 4 otherwise, so firing also counts |
| 4 | firing | layer 2 (the weapon layer) 0x2a-0x2e |
| 5 | attacking | 0x22-0x24 |
| 6 | defending | 0x25, 0x26 |
| 7 | special move | 0x27-0x29 |
| 8 | hit | 0x57-0x60 |

The other categories (0x15-0x1b) are in `action_category()` too. Firing (4) and
0x1a read the weapon layer's script (`FUN_0883eff4` with 2: the weapon layer, or the
main script when it has none). The port's firing is partly a stand-in,
so the action kinds (`ACT_JUMP`, `ACT_DEFEND`, a firing weapon) count as well (port's).
Jump plays the body's jump script since 2026-12-12 (see "Jump" below).

**Assess Target Code (0x16, `FUN_08846de8`), real.** True when the target's body id
(hardware `+0x240`) equals b2 (signed), or, for b2 0x25 and up, when its body class
(the word 4 bytes before its body table row, `FUN_089ee008`) equals b2 - 0x25. With no
lock, a negative b2 (0x80-0xFF) is true and any other false. What the classes mean
isn't mapped.

**Assess Target Lock-On Alert (0x17, `FUN_08846ed0` -> `FUN_0881f400`), real.** Counts
the live OKEs, of both teams, whose lock is this OKE; "at least" b2.

**Assess Target Weapon (0x18, `FUN_08846f34`), real.** The target's weapon slot b2
(signed): its EQUIPMENT_ABILITY (weapon table `0x08bd5578`, the word after the one
`weapon_speed` calls the type) equals b3. b3 15 matches 15-18; b3 16 is also true when
the slot has a weapon whose mount bone is broken off. Slots past the body's weapon
count (body table `+0x18`) read 0. What each ability number means isn't mapped.

**Assess Line of Fire (0x19, `FUN_08847320`), real (2026-12-27).** "No" without a lock. A
segment from the readied weapon's bone (WEAPON2's second number, `+0x9794 + slot x 0x30`),
or the BODYBONE (`+0x9700`) with none readied, to the point aimed at on the target
(`FUN_08841a30`):

- b2 0: the ground in the way (`FUN_08860f50`). The game tests the ground's triangles, the
  port steps along the segment over its own ground heights.
- b2 1: an OKE in the way (`FUN_088612b0`): in play, not itself, and of its **own** team
  (table `0x08bd7804` reads 0, 1, 1, 0): the chip warns of team-mates, not of enemies.
  Tested against the upright box round each OKE's hit boxes (`+0xb164`).
- b2 2: one of the stage's objects (`FUN_08861094`), by its boxes.
- b2 3: any of the three.

**Change Sight Location (0x30, `FUN_088471f0`) and the aim point (2026-12-13).** With
a lock, stores b2 - 1 at `+0x9f80` (-1 at the start); without one it's refused with 0xC.
The value is a weapon mount of the **target** (the reticle's `W1`-`W3`; -1 `BODY`).
Where an OKE is aimed at is `FUN_0881efcc` -> `FUN_0883e2c4(lead, OKE, out, part, ...)`:
the centre of the boxes of its BODYBONE bone (the body file's `BODYBONE` line,
CBattleOkeSetupBody `+8` -> CBattleOke `+0x9700`, `FUN_08849564`); with a part 0-4 the
boxes of that mount's bone (`+0x9790 + part x 0x30`) instead, when a weapon is fitted
there (`+0xa300 + part x 0x80` not 0) and the part still has HP (`FUN_0883dd78`). A
bone's box centre (`FUN_0883d5e8`, `+0xa0a0 + bone x 0x10`) is the mean of the centres
of the BBOX2 boxes on that bone, refreshed each frame. The part comes from `+0x9f80`
for the sight (`FUN_0883baa4`, via `FUN_0883d588`), the weapon loop's shots
(`FUN_08851d30`: the 7th argument of `FUN_08811940`, read as `+0x9f80`) and so the
launcher lob, and every bullet keeps it (`+0x1ac`, handed on to split children,
`FUN_08811580`) for its homing (`FUN_088125e0`) and split time (`FUN_0881f07c`);
`FUN_08841a30` (Assess Line of Fire and others) passes it only while no Select and
Fire target is set (`FUN_0883d598`). Port: `aim_target_point` in `battle_sim.c`
(public `battle_aim_point`), `Shot.target_part`, `OkeScripts.body_bone`; the gun's
aim height and the sight's pitch take the point's height. Since 2026-12-20 the sight
and Select and Fire take its x and y too (`aim_point`, as `FUN_0883e2c4` gives all
three): the port had used the target's place for those, and a Windows recording
(body 27) put its sight point 0.255 off PPSSPP's, which turned the gun mount 0.089
degrees away (`FUN_088509bc` aims at the sight's `+0x40`) and moved every later hit.
A trial with the fix matched PPSSPP's shot 3 aim (43.43 degrees), hit places and
pushes. With a lead (`FUN_0883e2c4` with a speed) the flight time is the 3D distance
from the slot's muzzle (`+0x30`) to that point / speed, and the led point stays above
the ground (`FUN_08840018`). The velocity (`+0xaf80`, `FUN_0883f648`) is set at the end of `FUN_08851d30`: the place (`+0x70`) goes into a ring of 10 (`+0xaf90`, index `+0xb0f0`, zeros at the start) and the 9 steps between them are summed / 9 x 30 x the factor of the main script (`0x08bd1a28` by `FUN_0883eff4`, 0x5b while knocked down: 1 walking, 0.3-0.5 in the hit reactions, 0.1 or 0 in others). Port: `lead_velocity_frame`, `Oke.lead_v` (since 2026-12-20; before, the last frame's move x 30, which led a target sliding after a hit too far: shot 5 of the body 27 recording left 0.43 degrees off PPSSPP's).
Before this the port aimed
at bone 0's point for every OKE. Not changed: blasts (`FUN_0881f11c` measures to bone 0,
`FUN_0883d5c0`), mines' child bullets and the Projectile Deflector keep bone 0. Test: `battle_aim_part`. Not compared with PPSSPP.

**Activate Option (0x2D, `FUN_08844f28`), real but for its sound.** Option slot b2: 10 with no uses
left, 11 while it still runs; otherwise a use is spent and its timer (`+0xa2b0`) gains
the part's frames (table `0x08bd600c`) / 30 seconds. At the start each of the body's
option slots (body table `+0x14`, `FUN_089ed7ac`) gets its part's uses from
`0x08bd5fe0` (hardware `+0x28c` holds the part numbers, `FUN_0883dc50` in the set-up).
Input Counter 0x20-0x23 read the uses left. Not done: the sound it plays
(`FUN_089f26c0`). The timer runs down by the frame time in the OKE's update
(`FUN_08851d30`). What the options do is ported (see "option parts" in
`docs/battle-coverage.md`, test `battle_options`).

**Stun (CBattleOke `+0xb144`, `FUN_0883de64`; 2026-12-13).** A hit record with flag 4
(bullets 6, 7 and 22, of weapons 7, 8 and 23; rate = the record's `+0xc`, bullet row word 3:
40, 60, 100) stuns the OKE it hits after the heat (`FUN_0884d284`); type 6 additional
armour stuns a melee attacker at rate 100 (above). Nothing happens if the OKE is stunned
already, or if it has type 5 additional armour and the hit part is still on. The time is
(random % (rate x share / 100) + 5) / 30 s x factor, with share = the CPU's chips per
second x 200 / CPU 7's (`FUN_0885671c`, `0x08bd5f88`) and factor 0 / 0.4 / 0.7 / 1 by
the CPU's class (`FUN_0885676c`, `0x08bd5fd0` by `0x08bd5f68`): a faster CPU stays
stunned longer, a class 0 CPU (TP-16) never. It runs out by the frame time
(`FUN_08851d30`). While it runs: the chip program and the move observer stop
(`FUN_08840494` skips `CBattleOkePgChip::Update` `FUN_088573dc`), the fire control and
the sight stop (`FUN_0884a8d4`), and the attack's homing turn (`FUN_08840be4`) and
`FUN_088503e4` are skipped. Port: `stun`, `battle_stun_time` in `battle_sim.c`; test
`battle_stun`. The Lightning Stunner's shells (bullet 0x16) have no blast flag (0x20),
so they stun only on a direct hit; a shell that lands beside the body does nothing
(`FUN_08813fa4` kind 3). `battle_stun` fires 20 shells each at 50, 100 and 150 ahead: 13
hit, 12 stun. **Not ported:** a per-part timer in `FUN_08851d30` that the stun zeroes
(its use wasn't read); nothing is drawn for a stunned OKE (whether the game shows
anything wasn't found). Not compared with PPSSPP.

**Burning (CBattleOke `+0xb13c` / `+0xb140`; 2026-12-19, gap 2).** A hit record with flag 8
(Napalm Rain's shell, bullet 0x14, word 3 120; its bomblets 0x34 and Black Panther's
children 0x38, word 3 80; the other flag-8 rows are 8, 9, 0x17, 0x36, 0x39, 0x3b, 0x3c,
0x3e, 0x3f and 0x4b) sets the
target's burn time to word 3 x 0.033333335 s, after the heat and the stun
(`FUN_0884d284`); a new hit restarts it. Each 30 Hz frame, after the cooling, while it is
above 0 (`FUN_08851d30`, 0x08852344-0x08852420): 12 heat (6 with armour type 4, the
card's `+0x284`) through `FUN_0883d960` (capped at 120 %), the time drops by 1/30, and
when the flame timer `+0xb140` has run out a flame `ef_fir01` (0x21, no velocity, flag 0)
plays at a random bone (`FUN_08a6ae3c(model, rand % bones)`) and the timer is set to 0.1 s.
Port: `burn_frame` in `battle_sim.c`, called first in `collision_frame`; test
`battle_burning` (the heat and flames of 1 s, Black Panther's hits, Napalm's bullet rows).
**Not verified:** the port counts bones from the motion file, the game from the model
(`FUN_08a6a8f8`); it burns on after the OKE is wrecked, as the code appears to; the
flame's acceleration argument is ignored as for the other effects. A real Napalm Rain hit
isn't in the test (the shell lands short in its set-up). Not compared with PPSSPP.

**Alert (0x34, `FUN_08848474` -> `FUN_08900e1c`), real (2026-12-27).** The OKE's alert object
(`+0xb56c`) gets display type b3 and sound type b2, each for b4 seconds; 5 turns that
one off. Only the watched OKE's alert is shown and heard.

- Picture (`CIndicatorAlert`, `FUN_0890099c`, after the markers and before the warnings):
  for types 0-3 an arrow out of `alert_arrow` (right, left, up, down), and for every type
  `alert_frm`, the frame with the word ALERT; places and cut-outs in the table
  `0x08bf1628`, colour `0xc01f1fff` (red, three quarters solid).
- Sound (`FUN_08900c68`, in the OKE's update): effect `0x08c1d09c`[type] at once, then again
  every `0x08bf170c`[type] seconds (1 for all five). A type other than the last one cuts the
  last beep off (`FUN_08b2797c`) and starts at once; the same type again keeps its rhythm.
  Switching the view to an OKE whose alert runs beeps at once.
- The editor's list of alert sounds plays the chosen one with triangle (`FUN_08a7e600`).

Port: `battle_alert.c`, `draw_alert` in `battle.c`. Tests: `hud_radar`, `late_chips`. The
picture was looked at in the cloud. Not compared with PPSSPP yet, and the
sounds haven't been heard yet.

**Change Camera View (0x33, `FUN_08847dbc`), real for the view that follows your OKE.** The camera manager
(`scene + 0xd4800`) gets mode b2 (0-6) with b3 (0-2; 2 takes a distance by the body,
table `0x08c79120`), or for b2 7 the next mode ((current + 1) mod 7, `FUN_0886a42c`).
The game ignores it unless the camera follows this OKE. The port keeps the last request
in `Battle.camera_*`, and battle.c hands it to the RC view (used when you drive an OKE)
when the driven OKE made it: views 0-4 turn the orbit (0x08c7937c: 180, 0, 90, 270
degrees, 4 from above) and the zoom sets the distance (0x08c79370: 100, 50, or the
body's). View 1 with zoom 2 is the plain chase again. Ported 2026-12-18:
- **View 5** (`FUN_0886ffe8` with `FUN_0883fb3c`): while the OKE is still updated
  (`+0xb6a8`, `FUN_0883e1ac`: until its wreck's final blast) and its gun sight is on (a
  weapon readied, sight `+0x10` != -1, `FUN_0883c530`), the view looks from the eye at
  the sight's aim point (`FUN_0883b3e8`: the OKE's matrix turned by the sight's yaw and
  pitch, its `+0x50` row × the sight's distance `+0x1c`, plus the OKE's place `+0x60`). The point eases there at 12 a second; the eye stands the distance from
  bone 0 + the look height on the far side from the point (yaw of bone 0 - point across
  the ground + 5°, the body's pitch). Without a sight it is the chase with the look-at
  point snapped to bone 0.
- **View 6** (`FUN_0886bf94` on the chip, `FUN_0886c178` each frame): the OKE's place
  (`+0x60`, which `FUN_0883d4bc` copies from its position `+0x70`) and the place of the
  OKE it has locked on (`+0x9f74`; without a lock a point 100 ahead along its facing)
  both in the picture. The
  view looks at their middle raised by the look height, from across the line between
  them (its yaw + 3π/2, the body's pitch), at |b − a| × the zoom's factor (`0x08bd7f0c`:
  2, 1.6, 1.2) / 2 / (tan 15° × 480/272), at least 40. The distance eases at 12 a
  second; the point and the angles take the game's own form, new = goal + (old − goal)
  × 12 dt.
- Both views build a look-at matrix with up +y (`FUN_0886d5f4`, `+0x64` = 0 or view 6).
  Their lift off the ground (`FUN_0886a7c8` / `FUN_0886a9d8`) turns the near plane by
  the view angles `+0x70`, which these views don't write, so it uses the chase's last
  angles, as in the game.
- The sight's point leans with a tank on a slope (since 2026-12-30). Test: `battle_camera`. Not compared with PPSSPP,
  no cloud shot (the RC view needs a driven OKE).

**Set Flying Altitude (0x2C), ported 2026-12-13.** Its slot (+0x98) points at a
function Ghidra didn't define, so it was read from the EBOOT's machine code at
`0x08844e54` (the slot's entry in the chip target's vtable at `0x08C8F4FC`; capstone,
see `docs/program-format.md`). It is called with (b3, b2) and does this:

- If the OKE's movement type (`+0xb6b0`) isn't 4 (a flying body), nothing changes and
  it returns 6. Hovering bodies (type 2) are refused too.
- Mode 2 sets the flying altitude (`+0xb68c`) to b2. Mode 0 adds 10, any other mode
  takes 10 away, and the result is kept to 20..100.
- It returns 0 at once, so the chip never waits.

The flight step (`FUN_0884df08`) reads the altitude every frame, so a flying body then
climbs or sinks to it at its own limits (see "Flying and hovering" in
`docs/battle-coverage.md`, family 1). A program that runs the chip again every frame
keeps adding (or taking) 10 each time, as in the game. Port: `t_set_altitude` in
`battle_sim.c`. Test: `battle_altitude` (every body, each mode: flyers reach the new
height, the others keep theirs). Not compared with PPSSPP; not tested on Windows.

### The audit: what the battle has and what is a stand-in

The comparison was against the game's code and the reference screenshot of
the lesson battle's start (`orig/battle-start-reference.png`, not committed). It
shows "BATTLE START", the countdown pie and ring, "180.0S", the drones' red badges and a
low camera behind Agrios in a stadium.

| Part | Status | Detail |
|---|---|---|
| Manual control: which OKE gets the pad | **Real** | `CBattleScene::ControllerSet` (`FUN_0885f244`, `FUN_089ee26c`); `battle_sim_start` |
| Button Input, Button Assignment, Assess Analog | **Real** | `FUN_08848044`, `FUN_08847e50` (table `0x08c1c828`), `FUN_0884810c`; the battle passes the pad's buttons and stick to the simulation each frame |
| Move / Rotate held down | **Real** | `CBattleOke::SetScript` (`FUN_0883ed94` → `FUN_088433cc`) leaves a running script alone when asked for it again, so a held button keeps walking instead of restarting the step |
| Halt Action | **Real** | `FUN_08844278`: 0 stops everything (weapons too), 1 only a movement (scripts 1-4, 7-10, 0x18-0x1F), 2 only a turn (5, 6, 0x20, 0x21; `FUN_0884cee8`), 3 firing. It used to stop everything, so letting go of left / right stopped the walk up had started |
| Move directions | **Real** | 0 left, 1 right, 2 forward, 3 back, then the diagonals (`PGCHIP::DIR_LEFT` .. `DIR_RIGHT_BACK`, script table `0x08bd2414`). The no-script fallback had them as forward / back / right / left |
| Turn direction | **Real** | 0x204 spins about +y (counter-clockwise from above: a left turn) and 0x205 about -y (`FUN_088484f8` / `FUN_088485cc`). Rotate 0 plays script 6 (left) and 1 script 5 (right), `FUN_088445b0`. The port had both turns the wrong way round |
| Walking on the feet | **Real** (mostly) | Bodies like Agrios walk without pushes: command 0x20F n plants foot n-1 (the `EARTH` points, `+0xb5a8` timers via `FUN_088591d0`) and the body moves so the planted feet stay put (`FUN_0884f434`). Each frame the port reads the feet from the blended skeleton and moves the body by the change in their offset from the centre, the heading included (see "Mission 1") |
| Turn: a turn asked for while walking | Missing | `FUN_088445b0` queues it at `+0xb59c` instead of starting it; the port starts it |
| Input Counter's pad sources | **Real** | Sources 0x26 (latched buttons as the chip's 10 bits), 0x27 / 0x28 (stick - 128, manual OKE only); see "Counters" |
| Change Camera View | **Real** (views 0-6) | `FUN_08847dbc` / `FUN_0886a4b8`: turns and zooms the RC view; view 5 looks at the gun sight's point, view 6 frames the OKE and its lock (see "The target judges and the other late chips") |
| BATTLE START | **Real** | `CIndicatorStartSignal` (`FUN_0890f1d4` / `FUN_0890f2f4` / `FUN_0890f650`): the 1.2 s countdown (`CBattleScene +0xd4b70`, `FUN_0885fc94`) with the shrinking pie at (240.5, 77.5) inside `bs_start_t` at (229, 66), `bs_start` at (176, 32); then sound 10, and over 0.3 s (`0x08bf4344`) the banner grows to 17 times its size (`0x08bf4334`, sine ease) and fades (1 + e^-4 - e^(-4t/T)). The port showed `bs_start` for 1.5 s |
| Timer | **Real** | `CIndicatorTime` (`FUN_08911080`, `FUN_089113e8`): tenths left, `bs_tnum0` cells from `0x08bf47a8`, the dot, the tenths, `bs_sec0`'s "S", centred in window 0. The port printed whole seconds as text |
| Badges over the OKEs | **Real** (mostly) | `CIndicatorMarker` (`FUN_089056a0`): `bs_mark1` in the team's palette (palette 1 for an even team, `FUN_0890552c`) with a black shadow, the member's number from `bs_font0` (`0x08bf2c2c`), the locked target with `bs_mark0`. The height is the body's top (the game's +1.5 is over a point the port doesn't keep); the marker's range limit and the ring at the locked target's feet aren't ported. **Who gets one** (traced 2026-12-19): the marker's OKE is the scene's current OKE (`SetBattleOke` `FUN_08915500` ← `GetCurrentOke`, `+0xd4b9c`), the one the camera watches. Two passes, the opponents then the watched OKE's team, each drawing all its badges and then all its numbers. Both leave out the watched OKE's lock target (`+0x24` = `+0x9f74`, drawn with `bs_mark0`) and the scene's **pad OKE** (`FUN_0885fd78`): offline the first OKE `ControllerSet` (`FUN_0885f244`) gave the pad (`+0xd4c68` = 0; the scene starts them at -1, and a replay's controllers get 1, so a replay has none), in Network Play this PC's OKE (`+0xd4bd8`, `FUN_088656cc`), and either only while it isn't wrecked (`+0xb6a8`). So the watched OKE gets a badge of its own unless the player drives it, and over that badge the team pass draws **`bs_mark3`** (bs part 0x1d, `FUN_08904d9c`: 28 × 4 at −14, −13 from the badge's point, black shadow at +1, +1, the team's palette) between its badges and its numbers: the entry whose OKE index is the watched OKE's own (vtable `0x08c8f1ac` +0x14 = `FUN_0883d530`, `+0x9f70`). In a CPU-only battle that's every battle's watched OKE; with a pad OKE, only when you switch the view to another OKE. Ported 2026-12-19; not compared with PPSSPP. Test: `hud_radar` (`battle_marker_pick`) |
| Lock-on reticle | **Real** (mostly) | `CIndicatorMarker` draw (`FUN_089056a0` -> `FUN_089063f0`, `FUN_08904f90`). For the watched OKE's lock target: the target's 3D box (`CBattleOke +0xb164`, `FUN_0883f7e0`, the box round all BBOX2 boxes; port `oke_bounds`) is projected with the scene's own view (`bcam_project`: the 30 degree lens and the camera's up), and four corner brackets go round the screen box round its eight corners. Each corner: two bars (`0x08bf2d3e`: x, y, w, h; colour `0x40e4a2ff`, added to the screen) and two red lines (`0x08bf2d7e`: x, y, dx, dy; `0xff514ee9`); a corner shows only within 1.5 of the screen in NDC. A new lock flies the brackets in from 136 pixels to 0 over 0.2 s (`0x08bf2ab0`, eased by e^-4t, `FUN_08904b20`), no text while it runs. Then from the bottom-right corner a line (8 right 9 down, then 34 right) in the team colour (indicator colour `0x12` even team / `0x11` odd), over it `%dM` (2D distance, `FUN_0881ee54`, font style 1) and under it `BODY` or `W%d` (the sight's part `+0x9f80`, style 2), white. By the gun sight, the shots the firing weapon still has to send (`FUN_089053e4` / `FUN_0883fe6c`, style 1, colour `0x13`). The marker's own font is drawn at the marker's end. Port's sight number uses its burst counter (+0x48 + +0x4c in the game: assumed the same count) |
| Pictures' palettes | **Real** | `FUN_08b579a0` picks a GIM's palette frame apart from its image frame (`picture_set_palette`) |
| Stadium and distant scenery | **Real** (mostly) | `FUN_088c37fc` loads up to three distant models per map from `FUN_088c3c68`'s table (`0x08c7ad58`): map 02's is the stadium. CDistantLandscape (`FUN_088c35b8`) and the sky's CCelestialSphere (`FUN_088a009c`) set their matrix once, a 0.75 scale at the world's origin, and never move it (their updates `FUN_088c3a58` / `FUN_088a0334` only hand it to the models, checked in the machine code): the port draws both so. The distant models get the stage fog (`FUN_088c3bb8`, model property 2); the sky doesn't (`FUN_088a0490` sets it off). The desert-type maps' `nature*` pieces are drawn ("Scenery (rocks)"); `build*` / `piece_*` and the lights aren't. The `.dlg` file is the ground outside the field ("Mines that turn"). The stage fog is on ("Fog") |
| Battle camera | **Real** (mostly) | `CBattleSceneCamera`'s Active, Tracking and Manual modes from the battle menu, and the RC view when you drive an OKE (see "Battle camera modes") |
| Button hints | The port's | Off unless `--battle-hints`: over the status window for a manual OKE, from its own program (`docs/controls.md`). The game has no such text |
| Names and the other team's count | Removed | The port's own text (names, team, percent) isn't in the game's HUD and is gone |
| Radar | **Real** (mostly) | See "Battle HUD" below: the round OKE radar (setting 0) and the map radar (setting 1) |
| CPU / chip window | **Real** (mostly) | See "Battle HUD" below |
| Weapon window, program log, status text, action text | **Real** (mostly) | See "Battle HUD" at the end (`+0x84`, `+0x90`, `+0x98`, `+0x9c`) |
| Damage console, counter channel | Missing | The indicator manager's other members (`FUN_08915c20`: `+0x88`, `+0x8c`, `+0xb4`, `+0xb8`) |
| Shots, hits, damage, heat | As before | See the table below |
| Fuel / energy | **Real** (mostly) | The ENER gauge shows the energy left (`CIndicatorStatus +0x24`, per mille of the start, `FUN_08910860`). How it is spent and what happens at 0: "Energy" below |
| Bullets and missiles | **Real** (mostly) | `CBattleBulletManager`'s draw (`FUN_0881026c`): each bullet row (`0x08bca59c`, 0x28 a row) names a head model and a second model (`+0`, `+4`; 0x3d = none) from the 61 bullet models `CBulletModelManager` loads (`FUN_0889a1f4`, names at `0x08c7a498`: `effect/ef_*.gmo`, e.g. rockets `ef_wrs00`, the flame `ef_rf_s`). Both are drawn with lighting off at the bullet, turned to its flight (nose down -z), the second scaled by `+8`, rolling at `+0x24` radians a second. Bullets with no model still show as the old line (the mines' child bullets, rows 72-76, did until 2026-12-11: the renderer stopped at row 71). Missiles and rockets (row `+0x1c` > 0) leave a smoke trail (`CMissileSmokeMgr`, `src/game/missile_smoke.c`): a ring of 10 points, one kept every 3 updates at `+0x20` behind the bullet with half its speed; old points slow (×0.9), age out after 0.5 s (0.2 s below width 0.6) and fade; between each two points the model `0x3c` (`ef_msm00`) is stretched along the gap and widened by (1 + age / life) × width (`FUN_08961528`). The smoke is drawn lit by ambient only (`FUN_08961f18`: lighting on, lights 0-3 off, ambient white with the fade's alpha): its material's diffuse is black, so it showed nothing unlit. Not checked against PPSSPP frame by frame: the trail's length and the drift. Bullets fly straight in the world (`FUN_088125e0` moves the position in 3D): a shot's height is its own, not a height over the ground under it, so it no longer rises and dips with the hills (it did before 2026-12-07). The bullets move once a game frame (30 Hz) with the whole frame's step, after the OKEs have fired (`FUN_088689c8`: OKE manager `FUN_08820a14`, dispensers, then `FUN_088125e0`), so a new shot flies a full 1/30 s in the frame it is fired; each frame a bullet first takes its fall and its slowing (`+0x18` a second, down to its least speed), then moves. Before 2026-12-20 the port moved bullets every 60 Hz step and slowed them after the move: a Windows recording of each bullet (body 27, 2026-12-20) showed the port's shots 4.4-4.6 units behind PPSSPP's, so some hits came a step late; a trial build with the 30 Hz bullets hit on frames 46, 70 and 108, as PPSSPP did, but its 9th shot also hit where PPSSPP's missed (the target stood elsewhere; not traced). Port: `shots_frame`, `Battle.shot_clock`; test `battle_muzzle` (each new shot first seen 1/30 s old). Not compared with PPSSPP after the change; one that goes below the ground ends there with its row's ground effect (`+0x10`) and sound (`+0x18`) (`FUN_0881086c`, the collision's hit kind 3 from the map's triangles in `FUN_08813fa4`; the port tests the terrain's height at half-unit steps, `Battle.ground` from `battle.c`). Which OKE a shot hits is still found in the field plane (see below) |
| Effects, explosions | **Real** (mostly) | `CEffectMgr` (Setup `FUN_08b0f91c`, Play `FUN_08b0fe5c`): the 49 model effects listed at `0x08c7b204` (name, type), `effect/ef_mzl00.gmo` .. `ef_snbwav.gmo`, read from the disc. Each is a GMO whose motion (`gmo.c`: block 0x0B, linear curves 0x0C) animates its bones' translate/rotate/scale and its materials' colours; it plays once and ends with its motion (`FUN_08b11050`). Type 0 is placed by the matrix it was played with (+z along the muzzle or the bullet's flight), 1 upright, 2 facing the camera (`FUN_08b11198`). Who plays what: the muzzle flash by weapon (`FUN_0884cc40`: weapons 1-3 `ef_mzl00`, 4-6 the beam rings `ef_bmr00`-`02`, 17-18 `ef_mzl02`, 19-20 `ef_snc00`, the other guns up to 20 `ef_mzl01`, 21 and up none) at the muzzle; the split's smoke (`FUN_08811580`, played when a bullet splits, not at launch: table `0x08c69408` word 0, e.g. 0x22 `ef_smk00`, sound word 1); a bullet hitting an OKE plays its row's `+0x0c` (`FUN_0881062c`), one hitting the ground its row's `+0x10` (`FUN_0881086c`, e.g. the railgun's bullets 18-19: `ef_skw01`, a shock wave flat on the ground, and sound 50); melee hit 0x07, part burst 0x12, final blast 0x2d. Drawn lit with the lights off and white ambient (a **guess** modelled on the missile smoke, `FUN_08961f18`: the manager's draw sets no lighting itself), cull off. **Fast billboards** (0x31 and up; Setup's second table `0x08c7b38c`, Play `FUN_08b10ca8`, draw `FUN_08b108b8` / `FUN_08b065f8`): 0x31 is the fire of `ef_fire5.gim` that Napalm Rain's shells and bomblets play where they land: four camera-facing squares (unit square at `0x08c8bf7c`) whose offset, size, turn and colour follow keys over 0.5 s (rising, growing, fading to black), added to the picture (`FUN_08b10a08`: src x alpha + dst, no depth writes). The billboards' velocity/acceleration arguments are taken as 0 (**guess**: the bullet code passes `0x08c46e40`/`0x08c46e50`, not read). The `0x20` flag's area blast (`FUN_08813fa4`: 0x30 on an OKE, 0x10 on the ground, with damage within 30 units) and the Sonic Blaster wave (with its trail of `ef_snbwav` rings every 16 units, and the Flying Decoy's `ef_dec00` every 2.5 units for 1.8 s) are ported, see `docs/battle-coverage.md`. **Landing dust** (2026-12-18): when an OKE touches down after more than 0.1 s in the air (`FUN_0884df08` sets `+0xb198`; a jump, Attack Far's leap), `FUN_08851d30` plays the body's landing sound (`FUN_089f2868`: body sound table `0x08c83f40` + body × 0x20) and its dust from `0x08bd1c00` by body (0x26 `ef_dst00`, 0x27 `ef_dst01`, 0x28 `ef_dst02`; upright, 0.5 s) at the OKE's matrix with the height on the ground under it, and moves the dust with the OKE while it plays (`FUN_08b10514`); port `landing()` in `battle_sim.c`, test `battle_jump`. A cloud shot shows a faint pale ring spreading round the feet; not compared with PPSSPP. **Muzzle light** (2026-12-19, gap 2): with its flash `FUN_0884cc40` also plays a light on the shooter's own model (`CEffectLightUser::Play` `FUN_08b1837c` on CBattleOke `+0xf0`, which is the model's `+0x50`: the model sits at `+0xa0`): a directional light (CLight `FUN_08b17cf4`: type 0, diffuse and specular, ambient black) with diffuse and specular white, its direction the muzzle matrix's third row, lasting the flash model's length (`FUN_08b10420`: 0.067 s for `ef_mzl00` and the beam rings, 0.1 s for `ef_mzl01`/`ef_mzl02`, 0.167 s for `ef_snc00`) and fading linearly by the time left (mode 1, `FUN_08b186d0`). The model's update (`FUN_08a6a030` -> `FUN_08b185d0`) fades and drops them; its draw (`FUN_08a6a074`) turns the first two (oldest first, all priority 0; at most 8 held) on in GE lights 2 and 3 for the model only. Port: `fx_light.c`, `oke_light_update`/`oke_light_push` in `battle.c`, `BattleFx.light_oke`; test `battle_muzzle_light`. **Not verified:** the port takes the flash's direction (the shot's velocity, normalised) for the muzzle matrix's row; whether the game's row has unit length wasn't read. Not compared with PPSSPP (the light lasts 2-5 frames). **Red light** (traced 2026-12-21, gap 2 item 13; not ported, unused): `FUN_08848c40` is body script command **0x20C** (`FUN_088597e8` case 0x20c -> `FUN_08859140` -> the script interface's vtable +0x34; the same entry sits in both CBattleOke vtables, file 0x48b498 and 0x48b538). With frames n != 0 it plays a light on the OKE's model (`FUN_08b1837c`, priority 0) for n **seconds** (the frames word converted straight to float, `mtc1`/`cvt.s.w`, no /30), fading by sin(pi x left / life) (mode 2), a CLight left as its constructor makes it (`FUN_08b17cf4`: directional, diffuse and specular, ambient black, direction (-5, 10, 5)) with diffuse and specular red `0xff0000ff`. No body script on the owner's disc uses 0x20C (a scan of every script of bodies 0-36: 0x200-0x20B, 0x20E and 0x20F only; 0x20D, the script sound `FUN_08848cbc`, and 0x210 aren't used either), so the light never shows in the game and the port leaves the command skipped. **Thrusters and dust** (2026-12-27): see "Thrusters and dust" below. Not ported: the model effects' priority/velocity/acceleration arguments. Not compared frame by frame with PPSSPP |
| Battle menu (SELECT) | **Real** (mostly) | `CBattleMenuWnd` (`FUN_08835708` rows, `FUN_08835b40` draw, `FUN_0882e6b8` input) in `battle_pause.c`, see "Battle menu, pause and speed" below |
| Pause (START) | **Real** | `CBattlePauseWnd` (`FUN_0885d954` / `FUN_0885de20`): `bd_pause` at (0xA5, 0x54), fading in over 0.1 s while pause flag 0 is set (`FUN_08863fc4`) |
| Battle speed | **Real** (Fast approximated) | `CBattleScene` update (`0x08865100`), see below |
| Result screens | Stand-in | The WINNER / LOSER / DRAW banner only (`rs_vict0` / `rs_lose0` / `rs_drow0`); the result panels (`rs_obi_*`, `rp_*`) aren't drawn |

Screenshots (in the gitignored `orig/`): `battle_before_start.png` and
`battle_before.png` are the port before this work, `battle_after_start.png`,
`battle_after_zoom.png` and `battle_after.png` after it (frames 40, 76 and 230 of
`--mission 0`, up held from frame 120).

## What is the game's and what isn't

| Part | Status | Source |
|---|---|---|
| Robot behaviour | **Real** | `pgchip.c` (`CBattleOkePgChip`) runs the programs stored in the preset records |
| Edited programs | **Real** | A program changed in Software Setup (`docs/screens.md`), chip parameters and ranges included, is written into the save's card; the battle copies the card when it starts and the same interpreter runs it. `chexa-chip-edit-test` fights a two-chip program made with the editor's functions and checks the chip history holds only those two chips |
| Chip speed | **Real** | per CPU part, table at `0x08bd5f88` (`FUN_08856704`) |
| Scan and aim distances | **Real** | `PGCHIP::CRange` (`FUN_089fc37c`), tables at `0x08c1cab4` / `0x08c1cb7c` / `0x08c1cbd0`. A range is a sector (b2 bit 0 clear) or, with bit 0 set, a rectangle in the OKE's frame (`FUN_08841bd8` → `FUN_08860408` → `FUN_0887eab8`): centred dist(b4) to the right and dist(b5) ahead (signed), dist(b3) wide and dist(b2 bits 1-7) deep. The search's distance cap (`+0x9f8c`) isn't applied; the obstacle and area scans still treat every range as a sector |
| 3D models | **Real** | `gmo.c`: GMO reader (bones, parts, meshes, GE vertex arrays, materials, embedded GIM textures) |
| OKE bodies | **Real** | up to 32 bones (`PARTS_MAX`; until 2026-12-27 the port stopped at 24, so body 33, Nidhogg, lost the last 5 of its 29: the end of the tail with its blade, and their hit boxes; test `battle_body_bones`); `okemodel.c`: body type at hardware `+0x240` (`FUN_089ed210`), `COkeFile` table at `0x0041666c` (`FUN_089f2bc4` / `FUN_089f2c20` / `FUN_089f2c7c`), parts placed by the `PARTS2` bone tree of `okeedit/TYPE.txt`, paint file textures (`CBattleOkeSetupBody`, `FUN_0885a470`). As the battle does (`FUN_089f3064`), the body's file set is opened around the reads: `COkeFile::GetOkeFileSetName3` (`FUN_089f2dec`, five names per body at `0x08c8486c`: `TYPE_0`..`TYPE_3` for one paint, `TYPE` for all four) gives `TYPE_<paint>`. Six bodies (abi, agr, gaz, gs, kei, nh) have their `battle/TYPE/` models only in their sets, not as loose pack entries; before the sets were opened, `battle/agr/part.gmo` and `paint0.gmo` weren't found (map 14's mission). The set is closed once the models are copied out (the game keeps it open, counted, in the scene file-set manager `FUN_089f2ecc`) |
| Terrain | **Real** (mostly) | `terrain.c`: `CStageGenerator` (`FUN_08aa610c`) and its LANDGEN passes from `land/param/mapNN_a.mpp`, see "Terrain" below |
| Sky | **Real** | from the game's table of 25 (`FUN_088a0438`, `0x08c7a598`): maps 02, 04, 05, 08-14 and 24 have none (no such file on the disc either, loose or in the map's set), 17 and 23 use `land/map16/map16_sky.gmo`, the others `land/mapNN/mapNN_sky.gmo`; drawn around the camera. The port used to build `mapNN_sky.gmo` for every map, so map 14 logged it as missing and maps 17 and 23 had no sky. `chexa-scene-files-test` checks the table and every body |
| Paint scheme | Assumed | hardware `+0x244` (0-3 in all presets), set by OKE Customization's Design (`CPaintWnd`); its reader in battle isn't traced yet |
| Colours, polish and emblem | **Real** (mostly) | `CBattleOkeSetupBody::SetupPaint` (`FUN_0885a678` → `FUN_08a6a378`, `FUN_08859da8` → `COkeObject::UpdatePaintColor` `FUN_08a6c3f0`): each OKE's own hardware `+0x248` / `+0x24C` main and accent colours (R \| G<<8 \| B<<16, 0-100, shown as c × 2 + 0x1B) recolour the paint's marked palette entries, and its emblem (`+0` pixels, `+0x200` palette, places `+0x254`) goes on the body, through the same `okemodel.c` code as the design viewer. Before, every OKE showed the paint files' placeholder red. The polish / specular colour (`+0x250`, tables `0x08bd6d10` / `0x08bd6d24`) is set on the model (`okemodel_set_polish`) and, since the battle lights the OKEs with the stage's lights (see "Lights" below), shines in battle too |
| Walking and turning | **Real** (mostly) | `oke_script.c`. Move, Rotate, Quick Movement and Quick Rotate start the body's `!SCRIPT` motions as `CBattleOke` does (`FUN_08844450` / `FUN_088445b0` / `FUN_08844940` / `FUN_08844a00`, script tables at `0x08bd2414` and `0x08bd2568`). `CBattleOkeScript::Update` (`FUN_088597e8`) runs the commands: 0x200-0x203 pushes of value × 67.5 (`0x08bd6930`) for frames / 30 s, 0x200 / 0x201 along the body's forward axis and against it, 0x202 / 0x203 along its left axis and against it (`FUN_08848d8c` .. `FUN_08848fc4`: the matrix rows `+0x50` and `+0x30`; the lesson OKE's Up is Move 2 = script 1 = 0x200, Slide Left Move 0 = script 4 = 0x202; the port had them as right / forward, so bodies that move by pushes went sideways), 0x204/0x205 turns of value × 2.618 rad/s² (`0x08cce2d0`, set to `0x40278d36` by a static initializer; 0x204 left, 0x205 right), 0x209 loops (`FUN_08858fd8`), 0x20F planted feet (see "Manual control"), poses. The physics step follows `FUN_0884df08`: the pushes add up into an acceleration, a 12/s brake works on the ground while no push is active (plus the 0x206 move brake, see below). There are two brakes, one on the velocity and one on the spin: a push of the six stops both; a turning push stops them only while the body doesn't spin against it (spin . push >= 0 for both turning pushes), then the spin's brake, and the velocity's too unless the body is a walker (`+0xb6b0` 0 or 1); turning against the spin keeps both. Before 2026-12-20 the port stopped both for any turning push: past its target Ferdiad's launcher turn coasted on, 0.9 degrees further than PPSSPP, where the spin fell 3.36 -> 1.92 -> 1.04 deg/s a frame (test `battle_fire_turn`, the brakes case; not compared with PPSSPP since the change), velocity is damped by exp(-0.3 t) (`+0xb6f4`) and turning by exp(-1.0 t) (`+0xb714`). Move and Rotate end when the observer's distance or angle is covered (amount - 0.5, `FUN_0883aaec`). A Move's observer (`FUN_0883a768`, run after every OKE's frame by `FUN_0883eb2c` -> `FUN_08840494`, not while stunned) adds up the straight 3D step from the place it saw last (`+0xb440`, height included) into `+0xb464`, so the walk's sway and bob count and a walker stops short of the amount in a straight line; one step over 500 (`FUN_089fd7d0`) also ends it. Before 2026-12-20 the port measured the straight line across the ground from the start: Move 150 forward lasted 6.63 s for Ferdiad, 4.97 s body 1, 2.63 s body 14, 3.40 s body 32, where PPSSPP (Windows) took 6.40 / 4.67 / 2.53 / 3.37 s and ends 141-149 units away. Now 6.43 / 4.67 / 2.57 / 3.37 s, 145 / 141 / 146 / 148.5 units (test `battle_walk_speed`; not yet compared with PPSSPP on Windows). The port adds the steps up once per display frame, the game once per 30 Hz frame: the same while a frame runs one physics step (Normal speed). A Rotate during a walk is queued at `+0xb59c` and turns the body at each walk pose (see "The Software Setup card") |
| Weapons: loadout, firing, bullet speed | **Real** (partly) | each OKE carries the five weapon slots of its hardware block (ids at `+0x258`, ammo at `+0x26c`, `CHardwareDataBase` `FUN_089ed2dc` / `FUN_089ed3a8`, copied as in `FUN_0883d4bc`'s caller). Select and Fire / Firing Direction (`FUN_08845038` / `FUN_088452c8`) pick slot 1-5 (or 0, the current weapon) and start its weapon script `0x2a + slot`; the script's 0x20b command pulls the trigger (`FUN_0885910c` → `FUN_08848a68`) and the chip's count of shots goes out, each spending one round. Each shot starts at its mount's muzzle: the `WEAPON2` bone of `okeedit/TYPE.txt` on the posed skeleton, moved by the line's offset (`CBattleOke::UpdateGameAfter`, `FUN_08851d30`; a multi-barrel mount steps through four barrels by its width and height), and (a gun, not a launcher; since 2026-12-20) leaves along its mount, not straight at the target: the mount bone's matrix by the mount kind (table `0x08bd4fac`, `FUN_0885669c`: its z axis for 4 and 6, x for 0, −x for 1, y for 2, −y for 3, −z for 5), turned towards the sight's point (`+0x40`; Firing Direction's is a level direction) by at most the body's angle for that mount (`0x08cce2d8`, filled at start-up by the constructor `FUN_0885691c`, read `FUN_08856674`: 0 for most mounts; 45° on b7 s2, b9 s2, b10 s1, b11 s1, b13 s2, b14 s4, b15 s1-2, b16 s2, b19 s1, b21 s2, b24 s2; 20° on b17 s1-2 and b18 s1-2; 10° on b25 s2 and b27 s2), then tilted at random by the fire setting's spread (`+0xa318` = `0x08cce2c0`[setting], `FUN_0884299c`; filled by `FUN_08855f0c`: 0.4° for setting 0, 2.4° for 1, none for 2; `FUN_08810cd8`), then by the bullet row's cone (`FUN_08811940`). So a shot hits only where the gun points: the mount's aim (`FUN_088509bc`, below) has to have caught up. Before 2026-12-20 the port aimed every bullet at the target (PPSSPP recording, body 27 firing while turning: 3 hits of 9, the port 9 of 9). The port keeps one fire setting per OKE (the game one per slot) and takes the current skeleton's mount bone. Test `battle_gun_mount`. Not tested on Windows, not compared with PPSSPP after the change. Launchers (the OKE matrix and 45°) and dispensers are unchanged. Shot speed is `CBattleOkeEquipment`'s (`FUN_08856528`): weapon table at `0x08bd5574` → bullet table `0x08c69c74` or dispenser table `0x08bcb8fc`, `+0x0c` |
| Damage and heat from hits | **Real** (mostly) | each shot carries the hit record `CBattleBulletManager::ResolveCollisionRecords` (`FUN_08813fa4`) builds: attack, hit heat and flags from the bullet table at `0x08bcb1a4` (a flying bullet hits with its own row; only the menus and chips show a splitting one's child, as `GetWeaponAttack` `FUN_08856480` does), weakened by 60 attack / 120 heat per second once the shot is older than the bullet's `+0x2c` (floor 20%). Bullets fly until they hit or get 500 units from the centre on any axis (the bullet update around `0x08812c00`); there's no time limit except the fuse of a turning bullet (`+0x1c`, on when its turn rate `+0x20` > 0: guided missiles and the Odin/Muramasa-type children; one past 0x30 bursts with its hit effect, `FUN_0881062c`). The table `0x08c69c74` is **finished at start-up** by a static constructor (`FUN_08814920`) the port runs on its copy of the EBOOT (`gamedata.c`, `run_initializers`): it writes each row's cone (`+0`, `+4`, radians), turn rate (`+0x20`), `+0x24` and the fall `+0x30` = 9.8 for every row but the launcher shells 0x14-0x16 (49). Before 2026-12-11 the port read the file's placeholders (0), so no bullet had a cone or a turn and only the shells fell. A finite `+0x28` makes a bullet ballistic from its first frame (the value itself isn't a lifetime): it slows by `+0x18` a second down to half its base speed `+0x0c` (shotguns, napalm and other guns: 220 → 110 at 20/s), falls by `+0x30` × gravity (9.8, see above) and homes by `+0x24` (only Mjolnir's, not ported). Shotguns fire `GetWeaponNum` pellets (`0x08bd5a24`), each turned off the aim by the row's cone (8-10 degrees, `FUN_08810cd8`: a random turn about the flight, then a tilt of min + rand × (max - min)). Mine dispensers (`CBattleDispenser`, launch `FUN_08815948`, update `FUN_088167a8`) throw a mine at the dispenser row's `+0x2c` units per frame along the third row of the same muzzle matrix a gun's shot gets (`FUN_08851d30` hands it `local_470`: the mount's axis by the body's table `0x08bd4fac`, turned towards the sight by the body's limit, then the fire setting's spread), in 3D, so the mount's pitch sends it up or down (velocities are per frame, damped ×0.95 a frame, so about 50 units out). Each 30 Hz frame it looks for the nearest enemy within `+0x30` across the ground (`FUN_088151f8`). With `+0x20` = 0 (land mines) it rolls at the target, 1.5 a step, and hits on contact with the row's attack and heat (`+0x24` / `+0x28`). Otherwise it fires `+0x10` of its child bullet `+0x0c` at the target every 0.5 s, `+0x14` times, then is spent. **Aerial mines** (`+0x18` = 14: Avalanche, Kraken, Wisp, Forest Fire, Valkyrie, dispensers 5-9) follow their own branch of `FUN_088167a8`: launched along the muzzle in 3D (until 2026-12-20 the port threw every mine level at the target, so all the drones of a volley rested at about the same point and fired together; now each body's mount sends them its own way, some forwards and level, some up, some back and down, test `battle_avalanche` "launch along the muzzle"; not compared with PPSSPP), they climb to the muzzle's height + 30 to 50 (`FUN_08815948`, `+0xd0`), 1/30 unit a frame faster each frame and at most 0.5 a frame, so they bob a few units about it, while the push across the ground dies away (×0.95 a frame, after the frame's move, so a drone glides 20 frames' worth of its launch speed; until 2026-12-20 the port damped before the move and its drones rested 5% short of PPSSPP's, test `battle_avalanche` "glide"). Once there, with `+0x1c` = 0 (Avalanche, Kraken, Wisp) an enemy within 50 at any height sets their height to its bone 0 (`FUN_0883d5c0`), at least 15 over its ground (`FUN_0885ff0c`), and the one they act on must stand (CBattleOke `+0x74`) within `+0x30` across the ground and within 8 of the mine's height; with `+0x1c` = 1 (Forest Fire, Valkyrie) more than 8 below it. `+0x20` = 2 fires `+0x10` of bullet `+0x0c` at it every 0.5 s (Avalanche: 12 of bullet 73, one volley), with effect 0x20 (`ef_fsp01`), and after `+0x14` volleys the mine ends with effect 0x22 (`ef_smk00`). The scene's frame updates every dispenser (`FUN_08815c54`) before the bullet manager (`FUN_088125e0`), so all the bullets of a volley move in the frame they are shot; the port keeps mines and bullets in one table and since 2026-12-20 runs the mines first, then the bullets (before, one loop in slot order made the children that landed in slots below the mine wait a frame, so a volley's bomblets reached a flyer spread over more frames: Windows, Avalanche on body 25, the last hit on a downed flyer came 2 or more frames after the first in 17 of 44 port falls against 1 of 16 in PPSSPP, and each later hit restarts the fall; test `battle_avalanche` "volley from the last slot"; not compared with PPSSPP since); `+0x20` = 0 steers at it (6.5 a frame each second). The first 0.15 s of every mine trails effect 0x22. As the code reads, a mine that holds 15 over the ground never has a walking OKE within 8 of its height, so Avalanche and Wisp shoot only at OKEs up in the air (not checked against PPSSPP). Mines are drawn as their dispenser row's model (`+0`: ground mines `ef_wjd00`-`04`, aerial `ef_wkd00`-`04`, a small rotor drone), turned to the launch direction (the game keeps the muzzle's full turn). **On a stage of gravity kind 2, the heavy-gravity stages** (stage 10: 294 against the usual 117.6; `FUN_0885fcd4` = 1: the stage's CStageSetup row, `FUN_08ab146c`, holds 2) the climb is replaced (ported 2026-12-19): each frame the velocity gains dt × `+0xe0`, which the launch sets to (0, 1, 0) and only the other branch turns, plus the frame's gravity (0, −9.8 dt, 0), with no 0.5 cap; the mine moves by it, and where it meets the ground (`FUN_088156c8`) it blows up (`FUN_08816014`: the dispenser's sound `+8` and effect `+4`, no damage), throws 2 pieces (`FUN_088f04a8`) and ends (`+0xb0` = 2). Launched from the muzzle, it drops and goes off a few metres away within a fraction of a second. Also ported then: a mine that spends its volleys throws 2 pieces as well (`FUN_088f04a8`, across the ground only for a ground mine, `+0x18` = 13). Not ported: the bullet 0x46 aim clamp; the landing test keeps the mine's point on the ground, while the game keeps its model's lowest point (box `+4`). Test: `battle_avalanche`. The receiver follows `CBattleOke`'s hit handler (`FUN_0884d284`): heat × 0.7 for armour type 4; damage × 0.7 when the armour type matches the flag (1/bit 0, 3/bit 1, 2/bit 4) and when defending, then `d - d × armour/100 - armour × 0.5` (armour value from the table at `0x08bd5ed8` for the part at hardware `+0x280`), at least 1, off HP (`FUN_0883d7f4`). Max HP and heat limit come from the body table at `0x08c14d84` (`+0`, `+0x10` × (200 - hardware `+0x29c`) / 100). Firing heats the shooter by `GetWeaponShotCalorie` (`0x08bd5a30`); heat is capped at 120% (`FUN_0883d960`). Status Assessment reads HP / heat as the game's rounded percentages (`FUN_088462a4`, `FUN_0883fc04`, `FUN_08a184f0`) |
| Hit boxes and part armour | **Real** (mostly) | the `BBOX2` lines of `okeedit/TYPE.txt` (bone, class, centre, size: `CBattleOkeSetupBody` copies them into `CBattleOke`'s 32 slots at `+0x98b0`, `FUN_0885a2c8` / `FUN_088496a0`) placed on the posed bone tree. Each shot's step (from where it was to where it is) is tested against each box in 3D, the nearest box it enters winning (`CBattleScene::Collision` `FUN_08865a2c`, slab test `FUN_08b0ad60`; before 2026-12-19 the port tested only the footprint, so a bullet over or under an OKE hit it); only the OKE that fired it is left out, for the bullet's first 0.3 s (`DAT_08bca558`), so team-mates can be hit; the ground and scenery are still found in half-unit samples of the step and an OKE box wins within its sample; the class gives the damage and heat factor (`0x08bd1814`: 1.0 / 0.7 / 0.1). Each bone starts with armour (`+0xa010`): twice the HP times its share of the class-weighted box volume (weights 1.5 / 3 / 5 at `0x08bd1820`), plus 180 per `WEAPON2` mount on it, plus 5 × the armour value. Hits wear it down (`FUN_088412b0`); at 0 the part breaks: it is drawn as its `_b` twin and throws pieces (see `docs/battle-coverage.md`, family 11), hits there skip the armour and class factors, and a weapon mounted there can't fire (`FUN_0883dd78`) |
| Hit reactions | **Real** (partly) | from `FUN_0884d284`: the stagger value from the body table (`+0x30`, doubled while defending); a hit above it knocks down 1 time in 8 (always above 3×, and always on a body off the ground that neither hovers nor flies), otherwise flinches; smaller hits flinch 1 time in 20; **every** hit knocks a flyer (`+0xb6b0` 4) down (since 2026-12-20: before, the port had no flyer or airborne rule, and a Windows recording of the Avalanche on body 25 had PPSSPP's flyer knocked down by all 40 hits against the port's 10 of 59). Unless the hit is above 3×, one more 1-in-8 draw picks the heavier fall (`FUN_08843ce8`'s third argument, which the ragdoll uses). With Knock Down off the body flinches instead, unless it is a flyer or off the ground and not hovering. An already knocked-down body is knocked again in the game (its ragdoll pushed); the port leaves it lying. A flinch plays script 0x57-0x5a by the side the shot came from (`FUN_08843c90`: f = the shot's yaw − the body's yaw, yaw = atan2(x, z); over 135° 0x57, under 45° 0x58, negative 0x5a, positive 0x59; the port's heading is 180° − the game's yaw, so its own angle is −f); a knock-down plays 0x5b. Every flinching hit starts the flinch again, even while one plays (`SetScript` → `FUN_0884321c` restarts 0x57-0x60), so a target hit hard again and again keeps staggering back. No flinch off the ground (`+0xb6ac`) or while a script's lift runs (`+0xb640`, command 0x20e), unless the body hovers (move type 2). Orders are refused meanwhile. Knock-back pushes along the shot, turned 30° towards the line from the hit point to the body's centre when that line is more than 30° off the shot, otherwise along that line (`FUN_08842a94`), d / 3t × 2500 for one 30 Hz physics step (d the damage before it is rounded down: PPSSPP's push sizes give 58.36 where the HP drop is 58), plus a yaw kick: (hit point − bone 0's place) / 3 across the ground, crossed with the shot's direction normalised in 3D × d / 3t, scaled to at most 100 in length (× 100), only its upright part kept (`FUN_0884d284` → `FUN_0883f760`). Before 2026-12-20 the port used the rounded damage, the body's place, the direction across the ground and capped the upright part alone (spin pushes about 1% too big, the cosine of the shot's pitch; Windows, body 27 at Ferdiad). The knock direction formula was checked on PPSSPP's own inputs (3 hits, both branches; Windows 2026-12-20): the gaps left there come from the hit points, which differ by the shots' random spread. Until 2026-12-19 the port skipped a flinch while one played and had the flinch side and the 30° turn mirrored. Test: `battle_hit_reactions`. Not ported: the game knocks down (rather than flinches) a body that is off the ground on any hit above the stagger value unless it hovers or flies, knocks down a flyer (move type 4) on every hit, and pushes a knocked-down body's ragdoll on each hit (`FUN_08843ce8`). **Known difference (parked by the owner, 2026-12-19):** with one Ferdiad well off to the side (about 27°) under Tungsten fire, PPSSPP's target keeps taking full hits once it first staggers, while the port's often goes back to its hip plates (about 1-3 P) or is knocked down. The plate-to-body change with distance matches (118-122 m in both), so it lies in the stagger's pose and the dice rolls; not traced |
| Time between shots | **Real** | each weapon slot keeps its own wait (`+0x54` of the slot at `+0xa2c0`). `FUN_0883a3e8` runs it down every frame while the slot has ammunition, and the slot may fire only if the wait was already 0 when the frame began; `FUN_0883a448` then sends one round and starts the wait again. The wait is `FUN_0884299c`'s `+0xa31c` (`FUN_088426c0`: the weapon's frames at `0x08bd5a34` / 30 × the body's rate, body table `+0x2c` %, × 0.7 with one running option of part 8, 0.4 with two, `FUN_08842760`) × the fire chip's setting (`+0xa32c`, table `0x08bd1800`: 1.0 / 0.8 / 1.6 / 2.0). Machine guns wait 4-6 frames, cannons 12, the big guns 18-19, launchers 7. The wait isn't reset by a new fire chip, so chips can't fire faster than the gun. Before, the port fired every 0.1 s for every weapon and reset the wait with each chip. The wait and the shots step on the game's 30 Hz battle frames (port: `Oke.fire_clock`, since 2026-12-19), so a gap is (frames until the wait reaches 0 + 1) / 30 also while the port's display runs at 60 Hz; stepped at 1/60 s the guns had fired up to 25 % faster (4-frame guns: 0.133 s gaps instead of 0.167), which made heat climb ahead of PPSSPP (gap 2, 2.12). Launchers, the 0x20b count and the gun-raised check: next row |
| Launcher volleys and the fire check | **Real** (mostly) | **Volleys.** Each weapon slot shoots `min(+0x50, ammunition, rounds released)` rounds a shot (`FUN_0883a448`), and `+0x50` is 1 from the slot constructor (`0x0883a370`), so guns shoot one round a shot, each `GetWeaponNum` (`0x08bd5a24`) bullets. The launchers (ability 9 at `0x08bd5578`: 21 Napalm Rain, 22 Cluster Hammer, 23 Lightning Stunner) don't shoot from their own slot: their trigger (`0x20b` slot, `FUN_08848a68`) moves up to 4 of the rounds asked for into the extra slot (4; on body 35, 5 unless slot 4 has rounds waiting) with the weapon's number and fire setting and no wait; the script's `0x20b 0` then shoots them all in the same frame from that slot's mount, and `0x209` with a modifier other than 4 loops the script back while the weapon still has rounds asked for (CBattleOke vtable `+0xb4`, `FUN_088418f8`). Body 1's launcher script: pose, `0x20b 1`, two poses, `0x20b 0`, pose, `0x209` back 6. A `0x20b` with frames > 0 also sets the rounds to that number and the fire setting to 1 (bodies' burst scripts 0x27-0x29 use 12-16). **The fire check** (`FUN_0884114c`, each frame a slot's wait is over): the slot may shoot only with the gun fully raised (`+0xb10c` = 1; `FUN_088509bc` raises it each frame by the frame's step x 2 x body `+0x38` / 100 while the fire control is in state 3 and sets it to 0 otherwise; the fire control leaves state 3 the frame after its fire script ends, `FUN_0884a8d4` with vtable `0x08c8f1ac` `+0x44` = `FUN_0884421c`: state 2 and mode 0, and after Select and Fire / Firing Direction the weapon layer dropped (state 0) or, with no weapon readied, the whole sight reset (`FUN_0883b1d0`). So between bursts the gun drops and comes up again: body 27 takes 21 frames, as in PPSSPP; before 2026-12-19 the port kept it up and fired the next burst about 4 frames early. Test `battle_fire_turn`); in Firing Direction (`+0xb470` state 3, mode 3) also once the turret has settled on the angle for 2 frames (`+0xaf78` / `+0xaf74`) or 0.2 s after the gun came up (`+0xaf7c`, `0x08bd1bcc - 0x08bd1bc4` frames). Exempt: fire setting 1 (its `0x08bd1bc4` entry, copied to `+0x14`, is 0), the launchers, and body scripts 0x27-0x29 (`FUN_0884cee8` category 7). **Shell flight** (bullets 0x14-0x16, see "Bullet gravity"): the shells lob onto the target and fall at `+0x30` = 49 units/s². Port gaps: the port has no separate turret angle, so Firing Direction always waits the 0.2 s; the burst scripts 0x27-0x29 aren't started by anything ported. Tests: `battle_launcher` |
| Bullet gravity and the launcher lob | **Real** (not compared with PPSSPP) | **Which bullets fall.** A bullet is ballistic when its row's `+0x28` (0x08c69c74, 0x34 a row) is finite, or on every bullet when the bullet manager's gravity scale (`+0x91234`) is above 1 (`FUN_08811940`). Each step a ballistic bullet's velocity loses `+0x30` x the scale x the step downwards, then it moves (`FUN_088125e0`). Only bullets 0x14-0x16 (Napalm Rain, Cluster Hammer, Lightning Stunner: 49) and 0x18 (Mjolnir: 196, speed `+0xc` = 0, so it drops from the muzzle) have a `+0x30`. **The scale** is 1 from the manager's constructor; CBattleScene's setup (`FUN_0885f580`) sets it to `0x08bca57c` = 15 when the stage's gravity kind (CStageSetup row word 0, `FUN_08ab146c`) is 2 (the 294 gravity), so there the shells fall 15 times faster. **The lob** (`FUN_08811940`, bullets 0x14-0x16 only): with a target (`FUN_0881efcc` finds it), the launch matrix turns at most 30° (0.5236 rad, `FUN_08810edc`) towards the target point, the shell leaves at the base speed `+0xc` (110, no jitter) along it, and 0.5 x `+0x30` x (distance / speed) (the double at `0x08bcb7f0` = 0.5) is added upwards, so with scale 1 it comes down on the target; with no target the lift is half the speed. The target is the shooter's target OKE (`FUN_0883d560`: `+0x9f78`, set by Select and Fire, else `+0x9f74`, found by the search chips), passed by the weapon loop (around `FUN_0884cc40`'s caller) unless the aim state is Firing Direction (state 3 mode 3) or its `+0x18` is above 0 (not known what sets it); `FUN_0883e2c4` gives its point (the box of bone `+0x9700`, or the target part's if still on). Port (`fire_at`, `battle_sim_step`, `Shot.fall`): "with a target" = Select and Fire's aim (the shot has an aim height) and the point is the target OKE's (`ENEMY`, even when the aim is the reticle's mark; 2026-12-13); the muzzle's own direction is taken as level towards it before the 30° turn (the port has no muzzle matrix), and the point is the enemy's bone-0 height (guess for `+0x9700`; the target part isn't used). Tests: `battle_shell_gravity` (fall 49, lands within 12 units of a target 240 away; scale 15 falls 735 and lands short), `battle_ground_shots` (each step's height change = the new vz x step, vz change = fall x step) |
| Splitting bullets, missile flight and the bomblets | **Real** (mostly; not compared with PPSSPP) | **Flight** (`FUN_088125e0`, table `0x08c69c74` as finished at start-up): every bullet gains `+0x14` a second along its flight up to `+0x8` (missiles 100 → 150-180); one with a turn rate `+0x20` turns towards its target's point (`FUN_0881efcc`) by at most that many radians a second and ends after `+0x1c` s (a bullet past 0x30 starts 0-0.5 s old, `FUN_08811940`). **Splitting** (`FUN_08811580`, rows of `0x08c69408`, 0x1c each: word 0 effect, 1 sound, 2 child bullet, 3 count, 4 reach, 5 time, 6 ground flag): a bullet with a reach splits, once over 1/6 s old, after its split time (row word 5, at most the time to the target at speed `+0xc` + 0.1, and short of the ground along its flight at its top speed: distance / top - 0.267, `FUN_08860f50`; never under 1/6 s), or when an OKE of its target's team is within the reach across the ground and 45 degrees of its heading (`FUN_088206b4` → `FUN_0887e86c`); bullets 10-12 (the explosives) instead turn straight at their target when it's within the reach and in front. It also splits where it hits an OKE (and, but for 10-12, the ground). A bullet with word 6 = 1 (the launcher shells 0x14/0x15, Lucifer/Beelzebub's 0x17/0x19 and the missiles' bomblets 56-63) splits where it meets the ground, turned to the ground's up (`FUN_08860018`). The children leave from its place along its flight, each through `FUN_08811940` (own speed + jitter, own cone), aimed at its target; the bullet's split effect and sound play there; the bullet ends. Odin (weapon 44, bullet 43): 10 of bullet 66 in a 0-90 degree cone, turning 270 degrees a second, 1.2 s fuse. Napalm Rain (bullet 0x14): 4 of bullet 52 thrown 75-85 degrees off the ground's up, falling at 9.8, each landing with the fire billboard 0x31. Port: `split_due`, `split_shot`, `spawn_bullet`, `steer_shot`, `flight_setup` (`battle_sim.c`). **Target:** every shot gets the OKE's target whatever chip fired it (`FUN_08851d30` → `FUN_0883d560`: the fire chip's lock `+0x9f78`, else the searched or locked enemy `+0x9f74`; port `Oke.target`); a launcher shot with Firing Direction or a held sight gets none (`FUN_0883c488` / `FUN_0883c560`). **Guesses:** the time to the target is the straight distance / speed (`FUN_0881f07c` not read); the ground cut uses the port's terrain heights (`FUN_08860f50` may also test objects); the guided bullets' ±15 wobble every 0.2 s against some targets (`FUN_0881ed88`) and `FUN_088113f8` (decoys?) aren't ported; bullet kind 0x11 with no child (`FUN_08816138`) isn't ported. Tests: `battle_split`; `battle_ground_shots` now checks only unsteered bullets |
| Energy | **Real** (mostly) | `CBattleOke +8` (float), set at the start to the body's energy (`0x08c14d90` + body × 0x68) × the card's Energy setting % (`FUN_089ed6b0`). Everything that spends it goes through `FUN_088414b8`: amount × output / 100 × (W + 2 (W − 100)² above 100) / 100, where output is the card's Engine Output (`+0x2a0`) plus (output − 100)² / 10 above 100 (`FUN_089ed528`) and W is the weight percent (`+0xb160`, `FUN_088415a0`). Spent: every 30 Hz frame the entry of `0x08bd1870` (one float per script: idle 0.01, walks 0.1, the 0xf-0x21 moves 0.8, attacks 0.2-1.5) for the body's script, the queued turn (`+0xb59c`) and the weapon layer's script (`FUN_088410ac`): a fire script 0x2a-0x2e while it plays (also during a walk), otherwise the readied weapon's aiming pose 0x2f + slot (0.1) while Start Reticle has a weapon out (`FUN_0883b87c` → `FUN_0883ae20` → `FUN_088433cc`; played in the weapon layer, see Poses); each push or turn command its value × 0.6 × its seconds (`FUN_08848d8c` .. `FUN_08849140`, `FUN_088484f8` / `FUN_088485cc`); a railgun round 10 (`FUN_08856410`); each running option of part 1 or 6-10, 0.5 a frame, and the option stops at 0. Given back, up to the start value: a running Extra Energy Tank (part 5) 2 a frame, Regeneration Armor (added armour 7) 8 each second (`+0xb134`). At 0 (`FUN_0884fa9c`): any script but the idle one is dropped every frame (vtable `+0x4c` with 0), so the OKE can't move, turn, attack or shoot; the gun and attack homing stop (`FUN_088503e4` / `FUN_08840be4` skipped); the engine sound stops (not ported). When every OKE still standing is at 0 the battle ends and is judged as at the time limit (`FUN_0881ed9c` in the judge `FUN_088689c8`). The ENER gauge, Judge Status's energy (`FUN_088462a4` b2 1) and counter 0x18 read it. Port gaps: whether the chip program keeps running at 0 isn't checked (the port keeps it running); the heat that running options add (`FUN_0883d960`: 2 a frame for parts 1 and 6-10, 200 for part 4) is ported since 2026-12-11; the battle ends 2 s after that, as below ("End of the battle"). Compared with PPSSPP (2026-12-07, a Moonlight at 91% weight, 2200 energy): idle ~0.25 a second (port 0.27), weapon readied and standing ~3.3 (port 3.0), readied and walking ~4.7 (port: higher, about 5.5 plus the pushes; read from 1-pixel ENER steps, so ±0.5). Tests: `battle_energy` |
| Movement modifiers (load percent) | **Real** (mostly) | `CBattleOkeScript::Update` (`FUN_088597e8`) scales every command with modifier 0 by the OKE's load percent (`CBattleOke +0x10`, 100 from `FUN_08858aa4`): frames × load / 100 (`FUN_08858c8c`, 1 frame stays 1), pushes and turns v + (v × 100 / load − v) × 0.4 (`FUN_08858d44`), the 0x206 brake the same with × 0.1 (`FUN_08858ddc`). `FUN_0884fa9c` sets the load every frame: `FUN_088415a0` = the weight now (body, energy at 200 per 1000, armour and added armour, each weapon with its ammunition left, options, CPU) × 100 / the payload, the part over or under 100 halved; `FUN_088416dc` = from 100, +10 per running option of part 2 or 3, −20 for one running part 6 (−40 for two), + (20 − HP%) under 20% HP, × that weight percent / 100, held to 50-180. So a heavy OKE moves, turns and plays its scripts (attacks, weapon scripts) slower. The energy weight is the energy left now (`FUN_089edbd4` with `+8`). Modifiers 1-3 add `+0x14`..`+0x1c` to the frames and values instead (`OkeMotion.mod_add`); the weapon scripts' aiming poses use modifier 1, which each fire chip sets from its setting (`FUN_0884299c`, `0x08bd1bc4`: +2, 0, +8 frames for settings 0-2). Port gaps: `+0x18` / `+0x1c` aren't set by anything ported. Commands 0x207, 0x208's value 1 and 0x20c-0x210 except 0x20E / 0x20F are skipped |
| Hits: what's still approximate | Stand-in | bullets meet the boxes in 3D (since 2026-12-19, `battle_bullet_boxes`); the knock-down ragdoll (`CRagdoll`) runs for every body since 2026-12-20, hits on a downed body, landing damage, OKE and scenery contacts included (see "Knock-down ragdoll" below); the spin's sign follows the yaw mapping above but isn't compared with PPSSPP; broken parts show their `_b` models and wrecks fly apart (family 11); shields (option type 9: damage × 0.7 and the model tint 0xffffc0c0 are ported); the Damage Settings that turn knock-downs and part damage off are read (see "Damage Settings" below). Only shotgun pellets spread (stand-in); single shots fly straight with the bullet's speed jitter (`+0x10`, real). Heat cools each frame by the cooling part's value plus the stage's radiation level, and over the limit costs 1 HP a frame (2 at 119% or more); from 70% heat the model turns towards orange, solid (255, 128, 0) at 100% (`FUN_08851d30`, `battle_oke_tint`, ported 2026-12-19). The red "OVER HEAT" text is the HUD's `CIndicatorWarning` (`FUN_08912c44`, warning 1 when heat > 100%), not ported yet: see option parts in `docs/battle-coverage.md`. Gravity is simulated (see "Bullet gravity"); melee by a body without motion scripts takes 10% of max HP (bodies with scripts swing their ATTACK segments, see "Mission 1"). Mines: ground and aerial mines follow the game's `CBattleDispenser::Update` and blow up on contact with an OKE (see `docs/battle-coverage.md`), and last until they hit or are spent |
| Move brake (command 0x206) | **Real** | `FUN_08858f7c` → `FUN_088491fc`: an extra brake of value / 100 (`+0xb67c`) for the frames (`+0xb680`). `FUN_0884df08` adds it to the brake while it runs: brake + (1 − brake) × b (the ground brake is 0.4, 0 while a push runs), × 30 a second. Every move script uses it next to its pushes (Bad Dream's Forward: push 2 × 67.5 and brake 0.14 for 8 frames), so a body settles near push / (brake × 30 + 0.3): Bad Dream about 105 km/h (PPSSPP: 110-114 km/h). Before, the port skipped it and a tank kept speeding up past 370 km/h, which also threw the RC camera far back going forward and into the body going backward |
| Poses | **Real** (mostly) | each pose command blends from the current skeleton to its pose over the command's frames (root lerped, bones' quaternions interpolated, values 1 and 3 overshoot), as `COkeMotion` does; drawn from the blended skeleton. A pose's `FLAG` lines (one a bone after the ROTATEs, read by `FUN_0885aa80` as value == 1 and set by `COkePose::SetInvalidateBone` `FUN_08a6bb3c`) leave bones out: the blend (`FUN_08a6b784`) keeps them where they were. Only the weapon aim poses have them (every body's script 0x2f pose does). **Weapon layer** (`COkeMotion` layer 1, `CBattleOkeAction +4`): scripts of type 1 (table `0x08bd693c`: 0x2a-0x33) play there (`FUN_088595f4`; pose commands get layer 1 through `FUN_088590a8`). `COkeMotion::Animate` (`FUN_08a6cd6c`) blends layer 0 over the whole skeleton, then layer 1 from its own start skeleton and lays the bones its pose doesn't flag over layer 0 (`FUN_08a6bbc4`; the root stays layer 0's; a 0-frame layer-1 pose doesn't blend). **Aim lean:** while Start Reticle has a weapon out, the body isn't hit (`FUN_0884cee8` 8) and its main script is 0-10 or 0xf-0x17 (category 0x1b), the fire control (`FUN_0884a8d4` → `FUN_0883b87c` → `FUN_0883ae20`) plays the aim script 0x2f + slot in that layer (one pose, 3-12 frames by body), so the upper body leans into the aim while the legs stand or walk; not for an empty slot or a broken-off mount (`FUN_08843bf8`). Putting it away (`FUN_0883b1d0`), Halt Action 0 (`FUN_08844278`) and the knock-down (`FUN_08843c90`) drop the layer (`FUN_088434a8`); a finished fire script hands over to its aim script (`FUN_08859390`). **Walk and shoot:** the fire scripts 0x2a-0x2e are type 1 too, so `SetScript` (`FUN_0883ed94`) sends them to the weapon layer (`FUN_088433cc`) and a Move's walk or a turn goes on in the main layer: the OKE walks and fires at once. Both layers run the same command interpreter (`CBattleOkeScript::Update` `FUN_088597e8`, called by `FUN_08859390` for the main script, then the weapon layer's): a fire script's 0x20b pulls the trigger, its 0x209 (modifier 1) loops while the weapon has rounds to go, and its closing 0x208 1 holds the last pose while any slot still has shots to go (`FUN_08849248` → `FUN_0883a4d8`); the loop counter (`+0x20`) is shared. Asking for a fire script that plays and hasn't finished changes nothing (`FUN_088433cc` returns 0). Script types (table `0x08bd693c`): 0 main layer (idle, walks, turns, jumps 0-0x17); 1 weapon layer (0x2a-0x33); 2 main layer and the weapon layer dropped with the queued turn (`FUN_088597d0` + `FUN_08a6c300`, `+0xb59c` = -1): dashes and quick turns 0x18-0x21, attacks 0x22-0x24, defense 0x25/0x26, body actions 0x27-0x29 and every flinch and knock-down 0x57-0x60 (`FUN_08843c90` uses `SetScript` too). Halt Action 3 drops the layer only for a launcher (`FUN_08842950`: ability 9). Energy per frame charges the main script, the queued turn and the weapon layer's script (`FUN_088410ac`), so walking while firing pays for both. Test: `battle_walk_fire`. **Gun aiming** (`CBattleOke::UpdateTurret`, `FUN_088509bc`): the aim and fire poses raise the arm but leave the gun bone out (FLAG), and the game turns the gun itself: while a weapon is readied (the sight holds its aim script, `FUN_0883c468`) or firing, with energy left and not in scripts 0x5f/0x60 (`FUN_08841864`), a weight (`+0xb108`) rises at the gun's raise rate (2 × body `+0x38` / 100 a second) and falls as fast otherwise. While the weapon layer plays a fire script 0x2a-0x2e (category 4) and the sight's weapon (slot 1 when it holds none) is a launcher (ability 9, `FUN_08842950`), no mount is aimed at all, so the fire script's own pose holds the launcher: Ferdiad's points straight up, as in PPSSPP (2026-12-19; before that the port kept aiming it level at the target; test `battle_fire_turn`). Otherwise the readied or firing slot's aim bone (WEAPON2's **second** number, `+0x9794`; the first, `+0x9790`, is the muzzle's bone) turns in its parent bone's frame to point at the sight's target: pitch about x (`-atan2(y, z)` with the yaw taken out, `FUN_0887f078` / `FUN_0887e76c`), then yaw about y measured in the pitched frame (`FUN_0887e66c`), each kept in the bone's PARTS2 limits (min x y z, max x y z; COkeMotion `+0x10c0`, `FUN_08a6c1bc`), stepped at most 4 × body `+0x38` × 0.02° a frame (half the gap above 3°, × 0.45 within 30 of the target; `+0xa324` / `+0xa328` a slot). When the mount hangs from the TURRET bone, the turret yaws to face the target too (a quarter of that rate, `+0xaf70`), its yaw read from the turret's parent bone (`FUN_0887e610`); the mount's muzzle stands in for that bone's place only when the mount has both yaw limits 0 (`local_7c`). Before 2026-12-20 the port always measured from the muzzle, so Ferdiad's torso settled 0.59° round and its launcher 0° (PPSSPP: torso 0, launcher yaw 0.59°). These rotations go into COkeMotion's ext pose (`+0x230`) with that weight per bone (`FUN_08a6c0f0`, `FUN_08a6b6dc`, `FUN_08a6c04c`), which `COkeMotion::Animate` applies after both layers (`FUN_08a6b8ac`: each bone turned that far towards its ext rotation). So the Agrios' raised arm holds its gun level at the target (bone 15, limits x −60°..80°) instead of pointing at the sky. The two numbers differ only on the Agrios' weapon 2 (body 31): its mount bone 16 sits on weapon 1's gun (bone 15) and can't turn (limits 0), and its aim bone is 15; until 2026-12-11 the port turned bone 16, so a weapon in slot 2 (explosives such as Particle Explosive, napalm bombs, shotguns) left the gun pointing up the raised arm, about 70° off. The origin is the slot's muzzle (`+0x30`, set by the last shot step; the port computes the muzzle in the model) and the pitch is measured after turning the direction back about the model's up axis by the yaw (`FUN_08b53338`) to the slot's `+0x74` yaw, the first argument of `FUN_0887f078` (since 2026-12-20: `FUN_08851d30` sets it each frame to the yaw of the muzzle bone's z axis in its parent bone's frame, `FUN_0887e66c`; 0 when that axis is nearly vertical) and the sign of that turn chosen so it cancels the yaw: not proven). A pitch below −100° is flipped (`-1.7453293`); a yaw goal outside a mount's limits (when they aren't both 0) is set to 3.1398473 and so clamps to the upper limit. The sight's snap flag (`+8`, set when the fire control starts an aim script other than the one it holds, `FUN_0883ae20`, read and cleared by `FUN_0883c9a8`) makes the next aimed mount jump straight to its goal instead of easing (the turret never snaps). Since 2026-12-20; before, the port aimed from the bone's pivot without the un-turn and never snapped, and Ferdiad's launcher pitch ran about 11° low while the arm rose. Port's choices: the frames are the current skeleton (the game reads the last drawn model), and the launcher / lock-on cases of the slot test aren't modelled. Test: `battle_gun_aim`. Port gaps: switching straight to another readied weapon switches its pose at once (guess: the game's fire-control state machine isn't ported). A pose of 0 frames, in either layer, changes nothing and takes no frame (since 2026-12-25, see "Movement rules"). Test: `battle_aim` |
| Weapons on the body | **Real** | the card's weapons on the mounts (`FUN_0885b938` then `FUN_0885b794` / `FUN_0885a8bc`); an empty slot keeps the mount's `PARTS2` part, the body file's `!EQUIPMENT` defaults aren't used in battle. Not compared with PPSSPP after the fix (2026-12-19) |
| Map choice | **Real** | the stage picked on the Test Program's map screen (the stages the save opens, map state 1; the Shop sells more), or the arena opponent's stage, through `CPresetStage` (`FUN_08a35844`, table at `0x08c21854`). The stage's `+4` forces the map size (stages 26 on: 180 m), which places the formation spots; the field itself stays 720×720; the barricade's walls stand map size / 2 from the middle and push OKEs back in (`wall_frame`, `FUN_08865a2c`) |
| OKE choice | **Real** | the cards chosen on the Test Program's team windows (up to three a team), the members of the Team Formation team chosen in the arena (the save's `COkeDataBase` records as OKE Configuration left them, or the simulation OKEs from the pack), and all of the arena opponent's OKE files (`+4` count, `+0x14` + 0x40 n) |
| Teams and spawn positions | **Real** | up to three OKEs a side (`TEAM_SIZE`, `CTeamDataBase`'s three `CFormationDataBase`). Placement as `CBattleScene` `FUN_08869a28` does it: each member's formation spot (`+0x24`: 0-8) is a point of the 3 × 3 grid at `0x08bd7d10` (x ±60 / 0, z -60 / -120 / -180), scaled by map size / 540 (the size as `CBattleParam +4` holds it, `FUN_0887e2f0`: the battle doesn't check its range, only the menu's setter `FUN_0887e2b8` keeps to 180-540, so an edited save's 900 puts the teams 400 apart as in PPSSPP; the port clamped it to 540 until 2026-12-19, test `battle_map_size`); the enemy team (the game's team 0) keeps the point and faces the centre, yours takes it mirrored (-x, -z) and turned round. A member without a spot takes the free ones in the order at `0x08c3e228` (4, 3, 5, ...: the middle of the second row, then its sides). Arena opponents' spots come from their record (`+0xD4`). **Keeping apart** (ported 2026-12-21): the game places your team first, then the enemy, each in member order, and a place under 16 from a scenery object (`CStageObjectMngr` `+0x6588`, its matrix's x and z) or an OKE placed before (scenery first, then the OKEs in the order they were made) moves until none is: 16 further back from the middle while it is less than half the map size - 32 from the middle line, else 16 to the game's +x. So on small arenas a mate on spot 1 behind a leader on spot 4 ends up behind the leader: PPSSPP (Windows, 2026-12-21) size 90 mate at game (16, 26), size 126 at (0, 46), the port before at (0, 10) / (0, 14), between the leader and the enemy, which the radar showed as a mate in front. The port now adds the scenery before placing (`scene_load_map`, `scenery_start` in `battle.c`); its scenery is the land's nature list only, so the built map's pieces the game also lists aren't checked. Test `battle_map_size` |
| End of the battle and the winner | **Real** (partly) | the judge (`FUN_088689c8`, every frame) finds the battle over once a team has no OKE left (`FUN_0881f908`: an OKE counts until its wreck's final blast `FUN_0884c24c` clears `+0xb6a8`, so a wreck at 0 HP still counts), every OKE left is out of energy (`FUN_0881ed9c`), at the time limit, or, under Defeat Leader, once a team's leader (member 0, `FUN_0881f860`, same `+0xb6a8` rule) has blown up. From then on it adds the frame time to `+0xd4b8c` while the battle keeps running (the last wreck flies apart, its pieces still fly); after 1 s the stage's lights dim (fade = 1 − (t − 1), light × (fade × 0.8 + 0.2)) and after 2 s the scene ends (`FUN_08864c64`). The port does the same (`Battle.over_t`, `battle_end_fade`; ported 2026-12-11), with a black layer over the 3D view for the dimming. Not ported: `FUN_0881ed54` (OKE manager `+0x80`, team 1 always counted); the time it fell is kept (`+0xd4b94`, -1 while it stands). A team with none left loses. Otherwise the winner follows the Test Program's condition (`CBattleParam +0`, chosen on the Conditions popup, 2026-12-07; `FUN_08874ec0`): 0 Durability Left % (the higher average HP %, OKEs destroyed or off the map counting 0, `FUN_0889dfa0`), 1 Remaining OKEs (`FUN_0889e054`), 2 OKEs & Durability (count, then HP %, `FUN_0889e07c`), 3 Defeat Leader (a standing leader beats a fallen one; both fallen: the one that fell later wins, `FUN_0889e0c4`); equal is a draw. The Battle Arena and missions use their own (record `+0x11C`, see "Conditions of the arena and Story Mode") |
| Damage Settings | **Real** (2026-12-07) | `CBattleParam +0x18 + 4 i` (`FUN_0887e260`), the Test Program only: Knock Down off (i 0) stops every knock-down (the check in `FUN_08851d30`); Weapon Dam. off (1) keeps the HP of the parts on weapon mounts, Armor Dam. off (2) of every other part (`FUN_088412b0`: hits and the wreck's part bursts). The OKE's own HP still drops. **Guess:** the game asks that the mount's weapon is in use (`+0xa300`), the port takes every mount; in a part burst with the part's switch off the port still plays the burst's effect and sound. Obst. Dam. (3, `FUN_08aac39c`) off keeps the scenery's HP (2026-12-11) |
| Targets with several enemies | **Real** (mostly) | `CBattleOke` keeps two targets: the lock (`+0x9f74`), set only by Lock On (`FUN_088464b0`) and Counter Lock On (`FUN_088475a0`) and cleared by Cancel Lock On (`FUN_088465dc`), and the fire / attack target (`+0x9f78`), set by Select and Fire (`FUN_08845038`, the nearest enemy in its range) and Attack (`FUN_08844a88`: the lock while it is within 50 units and 90 degrees, else the nearest there, `FUN_088424c0`). "The target" that shots and the gun sight's lob use is `+0x9f78` when set, else the lock (`FUN_0883d560`); the gun sight and the judges of the target's place read the lock. Scan for OKE and Auto Rotate change neither. Both are dropped when that OKE is wrecked or over 1.5 x the search range away (`FUN_08840db4`, every frame). Before 2026-12-19 every search chip moved the port's one target, so with several enemies it kept switching. Still stand-ins: with no target the port takes the nearest live enemy (the game has none); Scan for OKE counts by team and kind since 2026-12-27. Lock On does use its options (2026-12-19): b6's high nibble the team (other / own / any), b7 the movement kind (5 and 6 swapped: 5 not flying, 6 any), b6's low nibble nearest / farthest / least off the facing (`FUN_0881f9ec` / `FUN_0881fb68` / `FUN_0881fd00`), only OKEs nearer than the search range; Auto Rotate is the game's running turn since 2026-12-19 (see the next row). Bullets hit team-mates as in the game (the Collision has no team test, only the shooter's first 0.3 s; 2026-12-19); mines kick team-mates' feet away instead (`FUN_0881504c`), and melee segments hit team-mates too, leaving out only the attacker (2026-12-19, `battle_melee_mate`). With one OKE a side the target is always the other OKE, but two things changed there too: Auto Rotate without a lock is refused (12) and changes nothing (as in the game), and Attack kinds 0-2 now turn the body towards the enemy they picked, as kind 3 did |
| Auto Rotate (chip 0x2F) | **Real** (mostly, 2026-12-19) | The chip (`FUN_08847064`) is refused (12) without a lock (`+0x9f74`, `FUN_08843708`); otherwise it turns the running mode (`+0xb118`) off, and on again when b6 is 1, with a cone b3 x 2 degrees wide (`+0xb124`) round the direction b5 x 2 degrees (`+0xb128`); the range's distances aren't used. Each 30 Hz frame with energy and not stunned, before the attack homing, `FUN_088503e4` checks the target (`FUN_0883d560`) against the cone (`FUN_088206b4` -> `FUN_0887e86c`: in play, under 4096 across the ground, less than half the width off the facing turned by the direction). Outside, the speed is 20 (`+0xb12c`) x min(1, \|2a\| / pi), a the angle to it: during a move (scripts 1-4, 7-10, 0x18-0x1f) with no turn queued it is a one-frame turning push (vtable `+0x1fc` / `+0x1f4`, `FUN_088485cc` / `FUN_088484f8`); standing, the turn script 5 / 6 starts with the observer on the whole degrees (`FUN_088447a4`), renewed each frame while that turn (`+0xb11c`) plays. Inside, or with the mode off, the turn it started stops (SetScript 0). A body script change (SetScript `FUN_0883ed94` -> `FUN_0884321c` -> vtable `+0x1ec` with 1, `FUN_08849334`; same script = no change) ends every push the old script left running: the six pushes (`+0xb630`), both turning pushes (`+0xb670` / `+0xb674`), the planted feet (`+0xb5a8`), the brake (`+0xb67c` / `+0xb680`) and the armed attack segments (`+0xa604`); the spin itself is kept, so the body coasts on it. Before PR 205 (2026-12-19) the port let them play out: a stop right after the turn script's push (pc 2) turned about 20 degrees past the stop, on Windows 146 against PPSSPP's 126.5 (cone 15 round straight back, target 45 degrees right); now about 7 (`battle_auto_rotate`, stop at 127.2, ends 133.9). Not ported from `FUN_08849334`: `+0x20` / `+0x24` and, for scripts 0x27-0x29, the records at `+0xa308`. Losing the lock (Cancel Lock On, which is also refused (12) without one, or the 1.5 x search range rule) turns the mode off, and a Jump in that mode drops a queued turn. Test `battle_auto_rotate`. **Turning while firing** (2026-12-19, same function): while the weapon the sight holds (`+0x14` - 0x2f, `FUN_0883c448`; slot 1 when it holds none) has rounds to fire (`FUN_088418f8` -> `FUN_0883a4d8`: ammunition `+0x44` and rounds asked `+0x48` or loaded `+0x4c`) and the body may turn for it (`FUN_08841980`), the body turns to the target with or without Auto Rotate: always a one-frame turning push, at body table `+0x38` x 0.2 (`FUN_089ed880`) x min(1, \|2a\| / pi), direction 0. `FUN_08841980` allows it for a body without a TURRET line (`+0x96fc` 0: bodies 25, 27 and 28 among those checked), and for a turret body only while the weapon layer plays a fire script 0x2a-0x2e (category 4), the sight isn't held (`+0x18`) and the sight's weapon is a launcher (ability 9, `FUN_08842950`): most bodies have a turret, so their guns don't turn them, their launchers do. Firing Direction (fire control state 3, mode 3, `FUN_0883c488`) cancels any turn unless `FUN_08841980` allows it, and the angle is then measured to its direction (`+0x40`). That direction is the body's facing turned by the chip's angles once, at the chip (`FUN_08841ab8`), so it stays put in the world (before 2026-12-19 the port turned it with the body). The port keeps one firing slot, so "rounds to fire" means that slot is the sight's one. **Frame order** (2026-12-19): each game frame runs every OKE's sight and this turn (`FUN_0883e8a8` -> `FUN_0884fa9c`), then every OKE's chips (`FUN_0883eb2c` -> `FUN_08840494`), then every OKE's scripts, physics and shots (`FUN_0884c818`), so the turn reads the fire chip's and the scripts' work one frame late; and a launcher's `0x20b` loads its volley inside the script run (`FUN_088597e8` -> `FUN_0885910c` -> `FUN_08848a68`), so the frame after it finds no rounds and the push stops. The port ran its chips before the turn and loaded the volley in the next frame's shots, so Ferdiad's launcher pushed 14 frames where PPSSPP pushes 12 and turned to 51.5 degrees, not 45 (Windows, frame by frame). Now the turn reads the fire state as the last frame left it (PR 209's `fire_turn_latch`; since 2026-12-19, after PR 211, the port runs every OKE's sight phase before the chips, `oke_sight_step`, so it reads it live), and the shots run after the scripts and physics in each frame (`fire_step` after `oke_motion_step`, as `FUN_08851d30` after `FUN_08859390` / `FUN_088407a0`), so the volley loads in the `0x20b`'s frame. After PR 209 the turn still started one frame later than PPSSPP's (Windows, frame by frame): the port ran the chips every 60 Hz step, so a fire chip could act half a frame before the game's frame; now the chips run on the same 30 Hz frames (`Oke.chip_clock`, test `battle_chip_frames`). Not changed: the other sight work (target, Start Reticle, Firing Direction) still reads this frame's chips; since that shot order (2026-12-19, after PR 210) a `0x20b` arms a gun and a launcher's `0x20b 0` fires its volley in the command's own frame, and a fire script's closing `0x208 1` holds through the frame of the last shot (it sees the rounds as the last frame's shots left them): body 27's gun script lasted 35 frames, PPSSPP 36 (test `battle_fire_turn`). Test `battle_fire_turn` (the frame count checked in the cloud; not compared with PPSSPP since the change). **The angle** (since 2026-12-20) is measured from the OKE's place to the target's aim point `+0xaf60`, which `FUN_0884fa9c` refreshes just before (`FUN_08841a30` -> `FUN_0881efcc` -> `FUN_0883e2c4` with no shooter, so no lead): the centre of the target's BODYBONE boxes, or of the sight location's mount while no fire target `+0x9f78` is set (`FUN_0883d598`). Before, the port measured to the target's place; PPSSPP's pushes on body 27 were all 0.0146 rad/s² (0.091° of angle) above the port's, and Ferdiad's launcher turn ended 0.09° past the place in PPSSPP and on it in the port. The cone test still uses the place (`FUN_088206b4` passes the target's `+0x70`). Test `battle_fire_turn` (a body 1 target side on: settles 0.10° off its place, on its aim point). Not tested on Windows, not compared with PPSSPP after the change. **Not ported:** the status check of the mode (`FUN_08846040` case 0xf) isn't ported. Not compared with PPSSPP |
| Watched OKE | **Real** (mostly) | the camera and the HUD follow your leader, or your manual OKE. While no OKE is manual, L and R step through every OKE on the field, and in the Manual camera the left stick does (`0x08865290`). The game's own next / previous (`FUN_08863e68` / `FUN_08863d30`) isn't read, so dead OKEs aren't skipped |
| Time limit | **Real** | Test Time (30-300 s, `CBattleParam +8`) or the arena record's `+0x114` (90-120 s); `Battle.time_limit` |
| Terrain height scale and tiles | Stand-in (tiles real) | height = byte × block-0 height / 255 over the used cells; maps whose block 0 byte 0x1F is 0 (the desert, map 06, and others) get the game's tile painter and blended tiles (see "Ground tiles" under "Terrain"), byte 0x1F = 1 maps the built-map painter and pieces (see "Built maps' floor"); ground lit once per vertex from the stage's ambient and lights (ambient + diffuse × max(N.L, 0)), as the game's land draw turns GE lighting on (`FUN_08927090`); the land's vertex colours and material state at that draw aren't read, so white is assumed |
| Battle camera | **Real** (mostly) | the three camera modes (see "Battle camera modes") |
| OKEs touching | **Real** (mostly) | hit box against hit box, a push of 500 apart, the contact normal on velocity and foot walks (see "Mission 1"); bodies without boxes keep 12-unit circles |
| What the robot does with the other chip orders (`CBattleOke`) | Stand-in | only for a body whose motion file can't be read: it moves at 50 units/s, turns at 180°/s, melee 10% within 36 units. Every body on the disc has its file and plays its own scripts, or refuses (see "Orders and the body's scripts") |
| HUD windows and gauges | **Real** (partly) | the `CIndicatorBase` window table at `0x003ed78c` (`FUN_089011d8` / `FUN_0890126c`), each window cut from the `bs_wind0` atlas; the status window's HP, heat and energy gauges as `FUN_089104fc` / `FUN_089106ac` / `FUN_08910860` draw them (130 px per 1000, positions at `0x003f0514`, heights at `0x003f0508`). Which windows show follows the game's rules (see "Battle HUD" at the end). Energy isn't simulated and shows full; heat shows the simulated heat |
| Team-mate window | **Real** | `CIndicatorFriend` (`FUN_08904200`): in window 4, the watched OKE's two team-mates, the next member first, each with its member mark from `bs_memark0` (16 × 18, cut at `0x08bf290a`), an HP bar from `bs_hpguage` (130 px for 100%, 12 high, `FUN_08904178`) and its name, at the rows of `0x08bf28fe` + `0x08bf28f2`; picture numbers 0x29 / 0x2a of the battle scene's list (`0x08c7a398`). Only drawn when the team has more than one OKE. The name's font is the port's |
| Radar contents | **Real** (mostly) | See "Battle HUD" at the end: the round OKE radar replaces the old `bs_radm2` dots |
| Lock-on and gun sight | **Real** (mostly) | Lock-On (`FUN_088464b0`) locks a target found in range and otherwise keeps the old lock; only Cancel Lock-On clears it (`FUN_088465dc`). `CBattleOkeGunSightController` (`+0xb470`) at 30 Hz: the tracker (`FUN_0883baa4`) gives the locked target's yaw, pitch and 3D distance from the OKE's own point (its place `+0x60`: the port takes the ground under its centre plus its leap or flight height, `place_height`; 200 without a lock, the sight then holds its last angles, straight ahead at first); the sight turns half the remaining angle a frame, the yaw and the pitch alike (pitch kept within ±89.5°), at most 30° (body table `+0x50`), with up to 50% extra while it keeps turning one way, aiming one frame ahead (`FUN_0884a1c8`; the pitch's extra goes by the yaw's step of the same frame, `+0x68`, not the pitch's own `+0x6c`, so with the yaw still the pitch gets none: PPSSPP, Windows 2026-12-21, Avalanche at a flyer straight ahead, the sight pitch went 15.25 → 45.25, the 30° limit, then exactly half the gap each frame; until then the port used the pitch's own step, overshot under the Shoot Reticle lead, and the mount aimed up sooner, which launched the first drone of a volley further up than PPSSPP's; test `battle_uphill`; not compared with PPSSPP since, `FUN_0883b300`, `FUN_0883b214`). The tracker, the turn and the mark run only while the sight holds an aim script (`+0x14`) or a weapon is asked for (`+0x10`) and the OKE isn't stunned (`FUN_0884a8d4`: `FUN_0883ae00` / `FUN_0883c530`, `FUN_0883de18`); the port takes `readied` / `firing` for those. The mark starts at the world's origin (the field's middle, height 0) and goes back there with every sight reset (`FUN_0883bdec` / `FUN_0883b1d0` → `FUN_0883ada0`), so on the frame after a Start Reticle the mounts and the turret aim at the origin before the sight first moves the mark; that frame the mark jumps straight to the aim point instead of easing (`FUN_0884a4d8` with the sight's snap flag `+8`, set by the new aim script). A fire chip that names its weapon (Shoot Reticle, Select and Fire, Firing Direction with weapon 1-5: `FUN_0883bf74` / `_bfd0` / `_c034` → `FUN_0883af30`) sets the snap flag too when the sight doesn't hold that weapon's script yet (`+0x14`, cleared each frame the weapon layer plays no aim or fire script, `FUN_0884a8d4`), so the mark lands on the target on the first sight frame; with weapon 0 the sight takes the readied weapon's script without a snap. PPSSPP (Windows, 2026-12-21, a pad-held Shoot Reticle with Avalanche at a flyer): the mark sits on the flyer from the first frame; until then the port eased it in from where the sight had left it, 20 a frame per axis, about 5 frames (test `battle_uphill` "fire chip snap"; not compared with PPSSPP since). PPSSPP, Ferdiad 45° left of the origin (Windows, 2026-12-20): launcher yaw to its 30° limit and torso 3.6° right on that frame, mark 200 ahead the next; the port matches (since 2026-12-20; before, the port's mark started 200 ahead and moved all the time; test `battle_fire_turn`). Left: with a Move Reticle 45° right next, PPSSPP's mark steps +20 on both axes on frame 2, the port's +20 / +8.4 (launcher yaw up to 3.5° apart at frames 3-8; cause not traced). The HUD mark (`+0x70`, a 3D point along the yaw and pitch at that distance, `FUN_0883b3e8`) eases after the aim point at (0.5 + momentum) of the way, at most 20 a frame per axis (`+0x54`, `FUN_0884a4d8`); **Held pitch** (2026-12-21, gap 2): the mount loop (`FUN_088509bc` → `FUN_0883c9a0`), for a mount aimed at a point (not Firing Direction's direction), sets the sight's flag `+0x4` when the mount's pitch to the point (after the past-100° flip) sits on one of its limits, and clears it again when its pitch to the second mark (`+0x80`, eased the same way after the point at the sight's own angles, not flipped) is off both. While the flag is set the mark's point keeps the pitch the sight had (`+0x20`; otherwise `+0x20` follows `+0x54` each frame), so the mark runs out along that pitch as the distance grows instead of climbing. PPSSPP (Windows, Avalanche at a flyer from bodies 7 and 16, whose slot 2 points backwards): once the Shoot Reticle lead lifted the point, the mark ran away across the ground 20 a frame and rose slowly, while the port's climbed straight up 20 a frame; body 16's drone, turned 45° towards that point, then went back and up in the port but back and down in PPSSPP. Port `pitch_held`, `held_pitch`, `mark2`, `mount_pitch_to`; test `battle_uphill` "held sight pitch". Not compared with PPSSPP after the change. Shoot Reticle's shots fly at it, so they rise to a target up a slope (test `battle_uphill`, Ferdiad; since 2026-12-20 the mounts also count the ground between the OKE and the point, which `update_turret` had left out, so a mount aimed level at a target uphill). **HUD gun sight** (`CIndicatorMarker` draw `FUN_089063f0`, `FUN_0883c5a4`), only while a weapon is asked for (`+0x10`): `gunsite` (bs part 0x24) at the sight's own point (`FUN_0883b3e8`: the OKE's place, the sight's yaw and pitch `+0x50`, its distance `+0x1c`), not at the eased mark, as an 18 x 16 sprite of the picture's top-left 18 x 18 (`FUN_0890521c`), first black one pixel right and down, then white; then, while the sight holds an aim script (`+0x14`) for a weapon that isn't a launcher, `gundot` (0x25) the same size added to the screen (`FUN_089052e4`, blend src alpha + fixed white) at the slot's muzzle (`+0x30`) plus a direction times the muzzle's distance to that point: the muzzle bone's z axis (`+0x20`) for mount kind 6 (table `0x08bd4fac`, `FUN_0885669c`), else the OKE's forward turned by the kind (`FUN_0883b73c`: 0 / 1 by ∓90° about its up axis, 2 / 3 by ∓90° about its side axis, 4 none, 5 by 180°; the port reads 2 as up and 3 as down, inferred: not read from the VFPU code). So the dot climbs and comes down with the gun as the arm rises, and sits in the sight once it aims. Since 2026-12-20; before, the port drew one mark at the eased point at all times, `gunsite` while locked and `gundot` otherwise (test `battle_fire_turn`). The port's stand-in for `+0x14`: the weapon layer plays an aim or fire script (0x2a-0x33); the sight's place is the ground under the OKE's centre plus its leap or flight height (PPSSPP, Windows 2026-12-20: on flyers the sight's point sits at the flyer's height, body 25 at 17.4, body 27 at 21.9; before that day the port measured from the ground, so a flyer's cross was drawn about 45 pixels low and its mark aimed low too; test `battle_fire_turn`, flyer 27). On Ferdiad the cross matches PPSSPP within a pixel; the dot is 8 pixels off on the first frame only (not traced). Mount kinds 2 (up) and 3 (down) confirmed in PPSSPP; kinds 0, 1, 4, 5 and the shots-left number not compared with PPSSPP |
| Reticle chips and lead | **Real** (mostly) | Start Reticle (`FUN_0883be40`) readies weapon 1-5 (8: broken off, 9: empty slot), 5 puts it away and resets the sight, 6 readies the next usable one. "Current weapon" in the fire chips means the readied one; with none they fail with 0x11. Move Reticle (`FUN_0883c0d4`) sets the sight's goal yaw (0.01°, ±180, relative with b2 = 1) and holds the tracker off for 2 s; it is ignored while firing in mode 2 or 3. Shoot Reticle (`FUN_08848288`) fires at the sight's HUD point (mode 1), Select and Fire at the target itself (mode 2), Firing Direction along its angle (mode 3) (`FUN_0883c298`). That point (`+0x40`) is also what the mounts and the turret aim at (`FUN_088509bc`): the target only in fire state 3 with mode 2, otherwise (a weapon only readied, or the fire over: state 2, mode 0) the sight's mark (`+0x70`). `FUN_088509bc` closes the sight part of the frame (`FUN_0884fa9c`), before the chips, once a 30 Hz frame: the aim weight (`+0xb108`) of a Start Reticle starts to rise the frame after the chip's, and the mounts and turret step a whole frame at a time (PPSSPP, Ferdiad readying Lightning Stunner: weight 0, 0.12, 0.24 at the end of frames 0-2; the port, which aimed after the chips each 60 Hz step, was a frame early and settled 2-3 frames early; since 2026-12-20 `update_turret` runs in `oke_sight_step`, test `battle_fire_turn`). The point itself is set (`FUN_0883c298`) before the fire control and the sight move (`FUN_0884a8d4`), from the mark and fire state as the last frame left them, so the mounts follow the mark one frame late (PPSSPP: `+0xb4b0` holds what `+0xb4e0` had a frame earlier; since 2026-12-20 the port keeps it in `Oke.sight_pt`, test `battle_fire_turn`: after a Move Reticle the mounts part from Start Reticle alone at frame 3, as in PPSSPP, not 2). With Select and Fire the game leads the target in that point when the gun is up and the slot's `+0x58` is 0 (a fire setting without spread), by the speed of the sight's weapon; since 2026-12-27 the port does too, so the mounts aim ahead of a moving target. The port's shots still take the point at the shot. Mid-swing (target 45 degrees right) the port's launcher pitch now reads 48.7, 61.0, 66.7, 69.3° at frames 6-9 against PPSSPP's 50.6, 60.6, 65.3, 67.4 (the muzzle origin, the un-turn and the snap flag above; test `battle_fire_turn`). Left: on frame 1 PPSSPP's yaw is 30° (the limit) and its pitch −16.6°, the port's 4.0° and −20.3° (fixed 2026-12-20: the mounts aim at the world's origin on that frame, as the game's mark starts there; PPSSPP's Ferdiad stood 45° left of it); the settled pitch is 71.5° in the port and 69.3° in PPSSPP in that run (71.5 in both with Start Reticle alone); the torso's first steps differ (causes not traced); the aim script `0x2f` starts in the chip's frame in PPSSPP and one frame later in the port, while the arm moves on the same frames in both (not changed). The gun rises while the fire control aims, at 2 × body `+0x38` / 100 per second, and drops at once otherwise (`FUN_088509bc`). Once fully raised, with a fire setting whose spread is 0 (table `0x08cce2c0` as `FUN_08855f0c` fills it at start-up: only setting 2; before 2026-12-20 the port read the file's zeros and took 0, 1 and 4), the shot leads: target + its velocity × distance / bullet speed, one pass (`FUN_0883e2c4`). In mode 1 the lead goes into the sight, in mode 2 into the shot. The fire control stays aiming until the weapon is put away |
| Pitch, muzzle cone, part targeting | Stand-in | the sight's pitch is simulated (see Lock-on and gun sight); Move Reticle's pitch (b3) still isn't. Shots leave from the body's centre, not the muzzle (`+0x30` of the slot), and aren't limited to the weapon's aiming cone (`DAT_08cce2d8`, `FUN_08810edc`) or its turret limits. Selecting a target part (weapon mounts) is ported (see Change Sight Location, 2026-12-13). The spread values themselves (table `0x08cce2c0`) aren't applied as scatter |
| Names | Stand-in | plain text where the game has its top windows: the watched OKE's name, the other team's name, its OKEs left and durability. The timer, start signal and badges are the game's (see "Manual control") |
| Parts the player owns | **Real** | the save's parts stock (`+0x47BBC`, 2 = owned): OKE Configuration offers only owned parts, the Shop sells the rest for Victory Points (`+0x48394`); a new Battle Mode game owns all but two bodies (`FUN_08918d5c`) |
| Victory Points from battles | **Real** (2026-12-25) | lessons (`FUN_0881da8c`): the mission record's `+0x3CC` on the win that finishes the lesson, once. Battle Arena (`FUN_08808f98`): the opponent's `+0x3B8`; a third of it for a bronze medal, two for silver, all for gold (no OKE lost), and only the steps above the medal already won. Not in Network Play. Not compared with PPSSPP |
| Selection screens | **Real** (partly) | the game's Battle Mode, Battle, Test Program and Battle Arena screens; their stand-ins are listed in `docs/screens.md` |

The tables come from your EBOOT at run time (`--elf`), so nothing is copied into the
repository. Without it, rough defaults are used.

### The game's flow after Battle Mode

From the entrance code (`FUN_088d5510`, `FUN_088d497c`, `FUN_088d5a70`,
`FUN_088d61b8`, `FUN_088d317c`):

- Phase 9: a yes/no dialog ("there are no tutorials in Battle Mode"), skipped when a
  flag at `+0x74` of a game-state object is set. Ported (always asked).
- Phase 7: the player's name on the system on-screen keyboard (sceUtilityOsk). Not
  ported: skipped.
- Phase 0xB: fade to black, then the entrance ends; `FUN_088d317c` →
  `FUN_088d3d80` mode 4 makes the scene `FUN_0882fba4`, which runs `CBattleModeFlow`
  (`FUN_088372a0`) and the scene behind it (`FUN_0887459c`, not drawn).
- `CBattleModeFlow`'s sub-flows (`FUN_08837c64`): 0 `CDesignFlow`, 1
  `CTeamFormationFlow`, 2 `CBattleSelectFlow` (ported), 3 `CShopFlow` (ported), 4 system.
  `CBattleSelectFlow`'s (`FUN_08880bc4`): 3 `CBattleTestFlow` (ported), 4
  `CBattleMissionFlow` (Story Mode's missions, ported: docs/story.md), 5
  `CBattleArenaFlow` (ported), 6 `CMatchMakeFlow`.
- Story Mode reaches the same screens from its briefing hub (`CBriefingMngr`) and
  runs the same battle for its missions: `CBattleMissionFlow::buildBattle`
  (`FUN_08819478`) fills the battle from a mission record (stage, enemies, spots,
  time limit), and a win on a mission stage (0x40-0x4A) moves the story on
  (`FUN_08818ff0`). The lessons' battles use the same flow with records 0-37 (set by
  a lesson script, op 0x10 flag 0x80000000); after them the record's script for the
  result plays, `tutorialNN_succeed` for a win (`+0x3BC` file, `+0x3C0` name) and
  `tutorialNN_fail` otherwise (`+0x3C4`, `+0x3C8`; `FUN_08886e9c` .. `FUN_088871a8`
  copy them into the battle's settings). `--battle-result win|lose|draw` ends every
  battle a second in, for scripted runs of either mode.
- The battle itself is `CBattleScene` / `CBattleSceneMngr` (file set "battlescene":
  3D effect models `effect/*.gmo`, HUD art `parts/bs/*`), with `CBattleOke` behind
  each robot.
- The port opens "battlescene" when Battle Mode or a Story Mode briefing starts and
  closes it (`CloseFileSet`, `FUN_08b14e2c`) when that ends, as the scene's
  `FUN_08874dd0` does. Before the close was ported every start took another of the 12
  file set slots and another 808 KiB, so the 11th in one session failed with
  `OpenFileSet("battlescene") failed: no HUD art` (seen before mission 11, step 83, in a
  run that had played ten briefings). `chexa-story-test` opens and closes it once per
  briefing, 24 times. The game opens it in the scene (`FUN_08874bd4`), into the battle's
  own 0x280000-byte block when it fits, else the default heap; the port always uses the
  default heap.

## How the presets behave in the stand-in

`chexa-battle-test --teams` fights the three-OKE arena teams 51-75 against 76-100 on
their own formation spots (25 battles; the ctest `battle_teams`): a few end with a team
destroyed, most go to the time limit and the durability judge, and many are draws for
the reasons below.

`chexa-battle-test --arena` fights every arena design against every other: 2450
battles, about 270 end with a robot destroyed. Ten designs fire in nearly all their
battles (04, 15, 20, 24, 26, 29, 33, 40, 45, 47). Many others never shoot, because
their programs wait on chips the stand-in answers with "no":

- **Counters** (Input / Control / Assess / Send / Receive Counter): done since
  `claude/project-thread-r2vkex`, so these numbers may have changed; not re-run yet.
- **Target code, target movement, target weapon, line of fire, remaining ammunition.**
- **Status Assessment** is a guess (b2 armour, b3 percentage, b4 comparison).

The tutorial answers are lesson drills (for example lesson 4 repeats an Attack, a
melee move), not fighting programs.

## GMO notes

Files start with `OMG.00.1PSP` and 16 bytes of header, then chunks: u16 type, u16
header size, u32 chunk size. Structural chunks (2 file, 3 model, 4 bone, 5 part,
6 mesh, 7 arrays, 8 material, 9 texture, 0x0A image file, 0x0B motion) carry a child
offset, a data offset and a name; data chunks (0x8000 and up) hold values after the
8-byte header. Used here:

- `0x8014` bounding box, `0x8015` vertex offset and scale (applied as a translate and
  scale; positions are normalized 8- or 16-bit GE values).
- `0x8041` bone parent, `0x8047` bone matrix, `0x804e` bone draws part.
- arrays: u32 GE vertex format, count, morph count, flags, then raw vertices.
- `0x8061` mesh material, `0x8066` draw: arrays index (local to the part), primitive,
  vertices per strip, strip count, u16 indices.
- `0x8082` diffuse colour, `0x8091` texture → image file, `0x8013` GIM bytes.
- `0x8094` (in a texture layer) blend function: op, source, destination. The only one
  on the disc is 0 / 6 / 1, read as add, source alpha, one (an additive glow: the
  Frozen Planet sky's planet, OKE glow parts). The factor numbering is a **guess**
  (OpenGL's order); before it was read the planet showed in a black box.
- `0x8081` (in a material) render state: state, value. Seen: 3 / 0 (most OKE parts;
  **guess** culling off, not acted on), 0 / 0 (**guess** lighting off, not acted on) and
  5 / 0, which comes only with the blends above and is read as depth writes off
  (**guess**).

OKE bodies (`battle/TYPE/part.gmo`) have no bones: each part is centred on its own
pivot, and there are two of each (`part-X` and the wrecked `part-X_b`). `PARTS2` in
`okeedit/TYPE.txt` numbers only the intact ones: `parent part pivotX pivotY pivotZ`
followed by six rotation limits. Each `!POSE` is a root translation and one rotation
(x, y, z radians) per bone, applied here in Y, X, Z order. The textures are in
`battle/TYPE/paintN.gmo`.

## Terrain

`land/param/mapNN_a.mpp` starts with `CHLG`. The generator reads seven blocks
(`FUN_08924eb0` .. `FUN_08924f10`), at file offsets 0x40, 0x60, 0x70 ... 0xB0:

| Block | Contents |
|---|---|
| 0 | seed, min x, ?, min z, size x, height, size z, cells x, cells z, border height |
| 1 | roughness (float), random corners flag, four corner heights, Voronoi merge weight |
| 2 | Voronoi feature points, Voronoi weight |
| 3 | smoothing passes |
| 4 | erosion threshold, erosion passes |
| 5 | thermal threshold, thermal passes |
| 6 | terrace step, stretch factor |

The order is `FUN_08aa610c`'s: seed the MT19937 (`FUN_08b52254`: standard
`init_genrand` plus 624 discarded steps; `FUN_08b469c0` tempers and regenerates one
word per call), size the grid to the next power of two plus one, mark the border
strips, midpoint displacement (`FUN_08922e30`), a Voronoi map (`FUN_08920218`, its
points shuffled with the game's BSD qsort `FUN_08b41288` and a random comparator) merged
by weight (`FUN_0891d988`), smoothing (`FUN_0892347c`), hydraulic erosion
(`FUN_0892391c`), thermal erosion (`ThermalErosion` `FUN_0891e790`, here `FUN_08923dc0` with the border
strips; maps 05, 06, 08 and 14 ask for it: on each cell whose steepest drop to one of
four neighbours, the straight ones and the diagonal ones in turn as the hydraulic pass
does, is above the threshold, that lower neighbour is raised by (drop - threshold) x
drop / (2 x the sum of the drops above the threshold) and the cell keeps its height, so
pits and gullies fill; map 14's lowest point goes from 0 to 35), terracing (`FUN_08921180`) and the stretch copy (`FUN_0891dc64`).
**Checked against the game (2026-12-11):** two PPSSPP save states of Test Program
battles (Desert and Mass Driver) were unpacked and the game's memory read. With the
battle's own seed (see "The battle's seed" below) the port's generator ends with
exactly the game's MT19937 state (index and words), its 20 desert rocks and its Mass
Driver pieces stand on the same squares, and the rocks' heights agree to 0.001. Tests
`desert_seed` and `built_seed` pin those two seeds.

### The battle's seed

The seed in the parameter file is not the one battles use. `CPresetStage::CreateLand`
(`FUN_08a35844`, called by every battle flow: Test Program `FUN_08823774`, the arena,
the story's missions, Software Setup's test, Matchmaking) copies the map's parameters
and then, by the stage's row in its table (`0x08c21854`, 0xAF rows of 0x14 bytes: map,
local type, seed mode, seed, a header word), sets block 0's seed:

- mode 1: a new random seed each battle, from the system's random numbers
  (`FUN_08a35a08` -> `FUN_08b0474c`, the MT19937 at `0x08ca4f4c`). Stages 0-25 (every
  selectable map and "Select Randomly") and 75-124 use it: **the real game's rocks
  and buildings are different in every free battle**, so two PPSSPP battles on the
  same map don't match each other either.
- mode 2: the stage's own seed at +0xC (the prologue, lessons and most story
  battles; many are 0).
- anything else keeps the file's seed (no row uses it).

The port draws mode 1's seed with `SDL_rand_bits()` when it builds the battle
(`resolve_stage` in `battle_menu.c`) and keeps it in `BattleSetup` (`land_seed_set`,
`land_seed`), so a restart and a saved replay build the same land; replays saved
before this read as the file's seed, the land the port built then. `--map N
--land-seed HEX` shows a map with a given seed (the debug viewer).

### Ground height

`CLandGridMngr`'s height (`FUN_08926d04`) is the plane of the cell's triangle under the
point: each cell is split along the diagonal from its (u + 1, v) corner to its
(u, v + 1) corner, the far triangle when the two offsets across the cell add up to
its width or more (the same split as the drawn strips). The port blended the four
corners before 2026-12-11, which put things up to about 0.4 units off; the rocks'
heights now match the save state's. OKEs, shots hitting the ground and the scenery
all use it.

### Ground tiles

Each grid point gets a tile byte, layer << 4 | variant (the generator's map at
`+0x34`). For maps whose block 0 byte 0x1F is 0 the painter is `FUN_08aa69d0`
(maps with 1 use `FUN_08aa6ee0`, see "Built maps' floor" below):

- Block 7 (file 0xC0) byte 0 picks the source: 0 the heights, other values the
  slope map of `FUN_0891eb80` (maps 16-19, 22 and 23; in battles since 2026-12-25, test
  `slope_tiles`): each point's biggest height difference to its four neighbours x 8, cut
  to a byte, so a difference of 32 or more starts again from 0, as in the game.
- Over the used grid points the mean (rounded), low and high (`FUN_0891ed68`). The
  middle moves from the mean towards the low when byte 2 is under 0x80 (by
  (0x80 - byte 2) / 0x7F of the way), else towards the high.
- Layer 0 (`a` tiles) up to middle - (middle - low) x (255 - byte 1) / 255, layer 1
  (`b`) up to middle + (high - middle) x (255 - byte 3) / 255, layer 2 (`c`) above
  (`FUN_08921204`).
- Each point then gets the variant random % 5 (`FUN_08924fec`, the same MT19937,
  after the generator's other numbers).

The land (`FUN_0892783c`, the blended build used for byte 0x1F = 0) gives each cell a
tile for up to three passes from its corners: layer 0's tile when a corner has it;
then layers 1 and 2 while fewer than four corners are counted: on all four corners the
layer replaces pass 0, otherwise it goes on its own pass, drawn over pass 0 with
alpha 255 on that layer's corners and 0 elsewhere (and 0 along the field's edge).
Each cell shows one whole 64 x 64 tile. The draw (`FUN_08927090`) groups cells by
tile; the port draws them cell by cell.

Desert (map 06): mean 74, low 30, high 155, bands 52 / 83 (test `desert_tiles`).
**Not checked** against the game: the heights themselves aren't verified, so where
the sand, gravel and rock fall may differ from PPSSPP.

### Built maps' floor

Maps whose block 0 byte 0x1F is 1 (02, 04, 05, 08-15, 21, 24: Mass Driver, Waste
Disposal Site, the Special Research Area and others) are painted by `FUN_08aa6ee0`
after the clusters (`FUN_08aa5240`):

**Shared folders.** Maps 12 and 13 (and the byte-0 maps 17 and 23) have their own
`land/param/mapNN_a.mpp` but no `land/mapNN` folder. The game swaps the number before
it builds a model or floor picture name (`FUN_08aab128` nature, `FUN_08aab1fc` build,
`FUN_08aab330` pieces: 12 -> 02, 13 -> 09, 17 and 23 -> 16), and the floor pictures'
pointer table (`0x08c7fc10`, 0xC0 bytes a map) points at the same folders. The port
does the same (`terrain_files_map`). Map 12 is the training area that most story
missions, the arena's default stage and many Test Program stages use; before the swap
its floor had no pictures and drew black.

- **Clusters** (`FUN_08921cd0`, or `FUN_08921f8c` when block 0 byte 0x1E keeps an
  edge map: edge cells lose their label). `FUN_0892422c` labels the n x n height grid:
  seeds on rings out from the middle ((cx + i qx, cy + (r - i) qy), the quadrant signs
  at `0x08bf7540`); an unlabelled seed takes the label of its one neighbour in the
  matching direction (`0x08bf7520`) when the heights are equal, else a new one; each
  seed floods ring by ring to unlabelled cells of its height touching its label.
  `FUN_0892189c` joins touching labels of equal height, then keeps a label only on
  cells whose right, lower and lower-right neighbours share it. The labels are sorted
  by cell count, largest first, with the game's qsort (comparator `0x08921a80`), and
  up to 256 kept: centre (`FUN_08921ab4`: the mean cell, or the first of the cluster
  on rings around it), count, height, and the cluster map gets the index (0xFF
  elsewhere).
- **Corner codes** (`FUN_0891f7c8` -> `FUN_08922284`): every cell's shape from its
  four corner heights, 0 (flat) to 54.
- **Roads** (`FUN_0891f8e0` -> `FUN_089226fc`): from the centres of the three biggest
  clusters, straight out in the four directions of `0x08bf7480` while the next cell
  stays inside the grid's outer ring and both cells either have a road already or let
  one pass (`FUN_08922678`: flat, or a ramp along that direction, codes 9-12). Each
  cell gets a bit per direction. A vertical road ends on the field's top and bottom
  rows, a horizontal one on its left and right columns.
- **Tiles**, every grid cell in order: a road's tile (by its 4 bits), else a slope's
  (by corner code), else `b` on odd clusters (and outside any) or `c` on even ones,
  variant random % 3. The two tables are filled by `FUN_08925538(set, variant)` calls
  with immediate values; the port reads those from the painter's machine code in the
  EBOOT at run time (each `jal` with the last `ori $a0` before it and the `ori $a1` in
  its delay slot) instead of copying them. Files `mapNN_{a,b,c,d}NN.gim`, a and d with
  12 variants, b and c with 5.
- **Land** (`FUN_08926f54`): field cell (x, z) shows the tile of grid cell (off_x + x,
  off_z + z), whole, not turned, no blending.

Real: all of the above, read in the export and checked in the machine code where the
export was unclear (the labelling's single-neighbour test, the comparator, byte loads).
Mass Driver: 4 clusters (biggest 192 cells), 149 road cells (test `built_tiles`).
**Not checked** against the game: the heights themselves (see above), so the roads
may fall elsewhere than on PPSSPP. The pieces are under "Built maps' pieces".

### Built maps' pieces

After the painter and the shadow map's random numbers (`FUN_08aa5014`, as for the
rocks), `FUN_08aa77f8` fills a grid of (cells x 2) squares (2 per cell a side) with
piece bytes ((model % 7) + 1) << 4 | turn (`FUN_08aacf40`). Block 9 (file 0xE0)
bytes 2 and 3 are how many squares step 1 and step 2 place (Mass Driver 5 and 20).

- The cluster list is sorted three times with the game's qsort: by size, by height
  (largest first), then by distance from grid cell (16, 16) (nearest first);
  clusters with no cells go last (`LAB_08aa5670`, `560c`, `56c8`).
- **Step 1**, once (`0x08c8b6b0` = 1): each cluster in that order gets up to
  round(log2(size)) squares from one placer picked by random % 5, with model random
  & 1 == 0 (build00 or build01):
  - 0-1 `FUN_08aa8304`, 2-3 `FUN_08aa5b88`: rings growing round the cluster's
    centre (quadrants `0x08c386ac` / `0x08c384fc`); a road-free cell of the cluster
    takes a bit per neighbour (`FUN_0891f9b8`, directions `0x08bf714c`) in another
    cluster (8304) or on a road (5b88); the bit mask picks the cell's four squares
    (`0x08c38294`, turn bytes `0x08c3828c`), each with the mask's chance in percent
    (`0x08c38394`, `FUN_08aa5974`).
  - 4 `FUN_08aa5ea4`: two lines from the centre along two of the diagonals 1, 3, 5,
    7 (shuffled with the random comparator; directions `0x08c3851c`), squares from
    `0x08c383dc` by direction and whether it is the line's first cell, chance
    `0x08c384dc` (`FUN_08aa5a78`).
  - `FUN_08aa5858` puts a cell's squares (offsets `0x08c3826c`) where the grid is free.
- **Step 2**, clusters re-sorted by height, rounds 1..8 (`0x08c8b6b4`): each cluster
  gets one of the 21 8 x 8 patterns at `0x08c37d2c` (random % 21, a turn (random & 7)
  x 2), `FUN_08aa7d00`: mirrored by a random quarter, maybe transposed, shifted by
  ((random & 7) + 8 x spread - 8) / 2 squares each way (spread = round(log2(round))
  + 1, random signs); a square of the cluster off the roads and free takes the
  pattern's model when it is 0 or more.
- **Placement** (`FUN_08aadaec`): each square's piece at its middle on the ground,
  model `mapNN_build0M.gmo` ((byte >> 4) - 1) % 7, turned like the rocks; its
  `_n.bbx` boxes show on the radar the same way. A build model the map lacks is
  skipped (`FUN_08aab1fc` refuses 6 on maps 9, 14 and 24, 5 and 6 on map 21).

Real: all of the above (export, machine code for the comparators, tables read from
the EBOOT). Mass Driver: 25 pieces (test `built_pieces`), Waste Disposal 30.
**Checked** against the game: with the battle's seed (see "The battle's seed") the
pieces in a PPSSPP Mass Driver save state stand on the port's squares (test
`built_seed`). **Not ported**: the pieces as obstacles,
their `_d.bbx` boxes, the map number aliases of `FUN_08aab1fc` (12 -> 2, 13 -> 9,
17 and 23 -> 16), and `piece_s/m/l.gmo`, which the generator doesn't place.

### Scenery (rocks)

For maps whose block 0 byte 0x1F is 0, the generator's last step (`FUN_08aa53cc`)
scatters the scenery:

- First `FUN_08aa5014` builds the land's shading (see "Land shading"); its smoothing
  draws random numbers.
- `LANDGEN::RandomWalk` (`FUN_0892137c`) on a (cells x 2) square grid (48 x 48 on the
  desert), from its middle, wrapping at the edges: block 9 (file 0xE0) byte 0 is the
  distance (10), byte 1 the count (20). At most count x (int)(log10(count) + 1.5)
  walks, each of 1..distance steps in one of the eight directions at `0x08bf7320`; a
  step straight back becomes a jump of `distance` cells onward. The cell a walk ends
  on is marked.
- Every marked cell, row by row, gets ((random % 3) + 1) << 4 | (random & 15)
  (`FUN_08aacebc`): the model (`mapNN_nature00`..`02`) and a turn.
- The stage model (`FUN_08aad64c`) stands each piece at its cell's middle, on the
  ground (`FUN_08926d04`), turned 2 pi - turn x pi / 8 about the vertical.

On the radar (list 0, filled from the stage model by `FUN_088630a8`, drawn by
`FUN_0890ce64` / `FUN_0890ea88` inside the disc's stencil) each piece's boxes
(`mapNN_nature0M_n.bbx`: "BBOX", the count at 0x10, 0x30 bytes a box from 0x40,
centre at +0 and size at +0x10) show as their footprint turned with the piece, 0.7071
pixels wider a side, filled with texel (0, 0) of `bs_radm2` (yellow, 0xE4E179). These
are the yellow dots on PPSSPP's radar.

Real: all of the above. **Checked** against a PPSSPP desert save state: with the
battle's seed all 20 rocks are on the game's cells with the game's heights (test
`desert_seed`; `desert_scenery` pins the count). Built maps (byte 0x1F = 1) place their own
pieces instead (see "Built maps' pieces").

**Solid and breakable (2026-12-11)**: each placed piece is a CStageObject (CStageObjectMngr at CBattleScene
`+0x6588`, `FUN_08aad64c` nature / `FUN_08aadaec` built). Its boxes come from `_n.bbx` (intact) and `_d.bbx`
(broken); the box's f32 at `+0x20` is a turn about the vertical (0 in every file); the file's first extra word
says how it breaks. HP = the intact boxes' volume, 50-1200 (`FUN_08aab080`). A model with more than one part
(`FUN_08aac600`) shows part 0 while intact (`FUN_08aac624`) and part 1 once broken (`FUN_08aac784`); the port
drew both parts at once before. A bullet that meets a box (the Collision's hit kind 2) takes the bullet's attack
off the HP when Obst. Dam. is on (`FUN_08aac39c`), plays its hit effect and sound (`FUN_0881074c`) and never
splits; at 0 HP the object throws rubble (`FUN_088f18b4`: one stage fragment per 3.5 x 4 x 3.5 cell of its boxes, drawn as the map's own `piece_s` / `_m` / `_l` model, `FUN_088f0b00` / CFragmentMgr `FUN_088f0f3c`; they smoke and throw two small pieces where they land), blows up (`FUN_0886150c`: area blast r 40, 40-180,
effect 0x2d, sound 0x33) or plays sound 0x34, and turns broken (HP full again) or goes. A mine that touches a box
blows up. Test `battle_scenery`.

OKEs are blocked by the boxes (2026-12-11, `scenery_contact_frame`, the Collision `FUN_08865a2c`): when any hit
box of a body overlaps a standing object's box (`FUN_08b0bec4`), the body gets a push of 500 away from the box's
middle in the ground plane (`FUN_0883f688` with 0, `FUN_0883f660`) and the outward normal of the box's side face
nearest the body (`FUN_08b0b57c`, the +x / -x / +z / -z table at `0x08c46850`) added to its contact normal
(`FUN_0883f788`), which stops its walk into the box, the same way two bodies push apart. Bodies with bone physics
(`FUN_0883f7b0` = 2) take another path (`FUN_08a386bc` / `FUN_08a38a04`) that the port doesn't have. An armed
attack segment that meets a box (`FUN_08b0afa0`, `scenery_melee_frame`) takes the body's attack for the segment
(`FUN_0883f1ec`) off its HP, from any OKE (no team check); at 0 HP it breaks as from a bullet (rubble, blast or
sound 0x34 at the segment), otherwise sound 0x56 plays. No hit effect plays. Test `battle_scenery_block`.
Flying fragments hit them too (2026-12-11, battle.c `debris_collide`): a wreck's bone fragments
(CreateOkeFragments `FUN_088f13dc`: the body's hit boxes on that bone, up to 4, damage 30 + their volume, at most
60) and the rubble's stage fragments (`FUN_088f0b00`: the first box of `mapNN_piece_s` / `_m` / `_l_n.bbx`,
damage 30 / 60 / 90 from `0x08beb110`). The game tests each box's half size about the fragment's origin, turned
with it (`FUN_088ef670`, the box's centre left out), against the standing objects' boxes (`FUN_08b0bec4`); on a
hit the fragment ends as on landing (`FUN_088f0764`: two pieces hop off), effect 7 plays at it, and the object
takes the damage (`FUN_088ef7c0`, `FUN_08aac39c`) and may break, as from a bullet. The small pieces never collide
(flag 2). The fragments run in battle.c, in step with the simulation (also in replays). Test
`battle_scenery_block` (c) covers the box test and damage; the fragments were seen hitting a rock in a cloud
desert battle.

Fragments hit OKEs too (2026-12-11, same Collision, tested before the scenery): an OKE is in the Collision's lists
while it is updated (`+0xb6a8`, cleared by its final blast `FUN_0884c24c`), so a wreck that has blown up (the
fragments' own OKE included) is left out and one at 0 HP that hasn't yet is not; any team. The first of the
body's hit boxes (`FUN_08849684`, bone -1 skipped) that overlaps a fragment box takes a hit record of the
fragment's damage, no heat, no flags, nobody's shot, at the box's bone, with the fragment's velocity, through the
OKE's hit handler (vtable `+0x1c`, the port's `receive_hit`: armour, part damage, flinch, knock-back); effect 7
plays at the bone and the fragment ends as on landing. Port: `battle_oke_touch` / `battle_fragment_hit`, called
from battle.c `debris_collide`. Test `battle_scenery_block` (d); seen in a cloud battle (a wreck 6 units from the
player's OKE: four fragments hit it for 30-51). **Not ported yet**: the Scan for Obstacles chip, the `piece_*`
boxes as scenery. Not tested on Windows or against PPSSPP.

### Shadows

Ported 2026-12-13 (`src/game/shadow.c`). The game doesn't cast the model's shadow:
each OKE has a `CShadowObj` (`CBattleOke +0x9640`, ctor `FUN_08a71104`) that lays a
soft dark picture on the ground under it.

- **Pictures** (`CShadowMgr::LoadTexture`, `FUN_08a70f1c`): `shadow/kage00.gim` (round)
  and `shadow/kage01.gim` (rounded square), 32 x 32, 4-bit, black with alpha up to
  about 0x9F / 0xB1, transparent at the edges.
- **Per body** (`CShadowObj::Setup`, `FUN_08a711a8`, table `0x08c8a120`, 0x1c a body):
  the picture (word 0) and a box's min (+4) and max (+0x10) across and along the body.
  The spot is twice the box, centred on the box's middle: size = 2 (max - min), offset
  = (max - min) / 2 - max + size / 2. Long bodies use the square picture and a box
  reaching further back.
- **Each frame** the spot follows bone 0's world matrix (`FUN_08a71338` with
  `FUN_08a6ae3c(model, 0)`, in the OKE's update). The OKE adds it to the scene's draw
  list with its model (`FUN_0883d220`) and takes it out when it is removed.
- **The draw** (`FUN_08a718e0`): the facing is bone 0's z axis across the ground (its y
  axis when that is upright); `FUN_08a713cc` builds the unit square to world matrix
  (scale by size, move by -offset, turn to the facing, move to bone 0) and its
  inverse. The square's corners give the land cells it covers (truncated, kept to the
  grid); each cell is drawn again (`FUN_08a7164c`: 2 x 2 vertices, or 3 x 3 where the
  land grid divides the cell) with u, v from the inverse, so the picture lies on the
  ground and follows the hills. States (`FUN_08a71828` / `FUN_08a718bc`): no depth
  writes, dither, fog and lighting off, texture modulated with its alpha, clamped,
  white, model matrix identity (world vertices, vertex type 0x983); depth writes and
  dither back on after.

The port draws the shadows after the land and scenery, before the OKEs, on the land's
own cell vertices (`terrain_cell_quad`; the port's land has no 3 x 3 cells), with its
normal alpha blend. **Guesses:** the blend (the game's draw leaves the scene's in
place); fog put back on after (the game leaves it off; the next things drawn set
their own); the draw order within the OKEs' layer. A flying OKE's shadow is the same
size and darkness however high it flies, as the code reads. Not drawn in the other
3D views that use `battle_preview_draw`. Test: `battle_shadow` (every body, two
facings: size, middle, picture corners, cells). Cloud shot before / after: Mission 1.
**Not compared with PPSSPP; not tested on Windows.**

### Land shading

`FUN_08aa5014` makes one grey for each grid point from block 8 (file 0xD0), port
`make_shade`:

- `LANDGEN::CastShadow` (`FUN_0891f014`): byte 0 picks two directions (0: x and z) or four
  (also the diagonals; only the desert, map 06). If the points on both sides of a point are
  higher, their two height differences are added. The biggest sum makes the point darker,
  from 255 down to byte 1, which it reaches at a sum of byte 2. The grid wraps.
- `GlobalSmoothing`, byte 3 passes, then `ThermalErosion`, threshold byte 4, byte 5 passes.

So valleys are darker, and flat ground stays white. `FUN_089262c4` puts the grey on the
vertices. Its loops stop one short, so the last row and column stay white.

On painted maps (block 0 byte 0x1F is 0) the end of `FUN_0892783c` gives the land's
outermost points alpha 0, so its edge fades out over one cell. Built maps have no fade.

Since 2026-12-25, test `land_shading`. Read from the export; not compared with PPSSPP. The
game's mesh has twice the points each way (`FUN_08b84364` fills in the ones between). Their
places and greys are the ones the port's two triangles a cell give anyway, but the
normals, and so the light, are the finer mesh's in the game.

### Known land gaps

Found on 2026-12-25 while reading STAGE GENERATE; read from the export, not compared with
PPSSPP, and not changed yet because each fix changes battles:

- **Slope colouring: done** (2026-12-25, see "Ground tiles"). Maps 16, 17, 18, 19, 22 and
  23 were drawn with one repeated ground picture, and the painter's random numbers were
  skipped, so their scenery stood elsewhere than in the game.
- **Shading (Cast Shadow): done** (2026-12-25, see "Land shading"). The port drew the
  land without it.
- **TIM2 pictures' alpha: done** (2026-12-25, `tim2_picture` in `gmo.c`, test `gmo_tim2`).
  The runtime scales a TIM2 colour table's alpha by 255 / 128, at most 255
  (`FUN_08b5a658`). The port took it as it is, so 128 (solid) was drawn half see-through
  in battles, and failed the 0x96 alpha test in STAGE GENERATE. On the disc:
  `map08_build02`, `map09_piece_s/m/l`, parts of `map19_nature00-02`, six effect models
  (now stronger), some menu models and STAGE GENERATE's walker. The runtime also puts a
  256-colour table back in order (`FUN_08b5a888`); no model on the disc has one, so that
  part is ported but never used.

### Fog

The stage's parameter file has the fog at 0x130: on (u32), colour (ABGR), near and
far (the desert: on, 0xFF9A5AB4 pink, 100 to 2500). CBattleScene's set-up
(`FUN_0886936c`) copies it into the scene, the scene's draw (`FUN_08b214d4`) sets it
each frame and the land's draw (`FUN_08927090`) turns GU_FOG on when the stage has
it; effects that turn fog off put it back on after (`FUN_08a9d854`), so it stays on
for the rest of the 3D scene. The port turns it on for the distant models, the land,
the scenery, the OKEs, shots and the fire billboards, and off for the sky, the model
effects (CEffectMgr's set-up `FUN_08b0f91c` sets each effect model's fog property 2 to
0) and the HUD. The sky's fog is
off in the game too: its loader `FUN_088a0490` sets the model's property 2 (fog) to 0,
while the distant models get the stage's fog flag (`FUN_088c3bb8`). A near below 0
(Frozen Planet, map 03: -1000 to 2500, colour 0xDCDCD2; Wasteland, map 01: -800 to
2500) means part fog even next to the camera, so the OKEs are hazed there too. The overhead camera's fog
(`FUN_08864650`, the colour easing towards blue with the camera's height) isn't
ported.

### Lights

The stage's parameter file also holds its lights: the global ambient colour at 0xF0
(ABGR, `FUN_08924f50`) and two directional lights at 0x100 (`FUN_08924f60`): u32 on
flags at 0x100 / 0x104, diffuse colours (ABGR) at 0x108 / 0x10C and directions (three
floats each) at 0x110 / 0x120. CBattleScene's set-up (`FUN_0886936c`) makes a CLight
for each light that is on (directional, diffuse and specular: `FUN_08b17cf4`; diffuse
from the file `FUN_08b17ccc`; ambient black and specular white by default; the
direction copied as the light's position) and adds it to the scene. The scene's draw
(`FUN_08b214d4`) sets the stage's ambient as the GE's global ambient
(`FUN_08b17bb8`). Each OKE's draw (`COkeObject` `FUN_08a6a074`) turns its lights on
around the model (`CEntryLightUser::PushLight` `FUN_08b180c0` / `PopLight`
`FUN_08b181b0`). The OKE materials are white in ambient and diffuse, so the OKE's
paint is the texture times (stage ambient + light diffuse × N.L), and the polish adds
its specular on top. Examples: map 00 ambient 0x787878, light 0 0xFFE6EB from
(-0.24, 0.94, 0.24); maps 16-19 and 23 ambient 0x404040; maps 01, 14 and 20 have
light 1 on too.

The port (`terrain_lights`, `oke_lights_on` in `battle.c`) does the same for the OKEs.
The land's draw (`FUN_08927090`) also turns GE lighting on, with vertices that carry
normals and colours; the port lights its ground once per vertex with the same formula,
times the vertex colour ("Land shading"): the game sets `sceGuColorMaterial` once, to
ambient and diffuse (3, at start-up). Not ported: the OKE fade's
ambient alpha (`+0x5c8`, `FUN_08a6a074`), the battle-end dimming itself (`FUN_088632cc` /
`FUN_0886356c`, light and ambient scaled by fade × 0.8 + 0.2: the port draws a black layer
of the same strength over the 3D view instead, see "End of the battle"), and whether the scenery,
sky and distant models are lit (drawn unlit). Battle logs each OKE's polish level
(`[battle] OKE n: polish level m`) and the stage's lights (`[terrain] map nn lights`).
Test: `stage_lights` (map 01's values).


## Battle sounds

The battle bank (`sound/se/seset_01bat`, effects `SE_BTL_020`..`099`) is loaded when a
battle starts, as the game does (FUN_08b26998 with slot 1), and freed when the result
screen is left. The simulation reports sound events through `Battle.sound`
(`battle_sim.c`), and `battle.c` places them for the camera, using the game's 3D volume
(`CSound::seCalc3DVolume`, FUN_08b37174): full volume within the row's +0x2C units of
the camera, then less by +0x28 per unit; the pan is the direction across the view.

| Effect | Numbers | From |
|---|---|---|
| gun report | 0x1B..0x26 by weapon (FUN_0884cc40, called with the weapon id from the trigger FUN_08851d30): weapons 1-3 → 0x1B, 4-6 → 0x1C, 7-8 → 0x1D, 9-10 → 0x1E, 11-13 → 0x1F, 14-16 → 0x20, 17-18 → 0x21, 19-20 → 0x22, then the missile and rocket groups 0x23..0x25 and 0x26 for 49-59 | once per trigger pull (not per pellet) |
| launch | word 0 of the sub-bullet rows at `0x08c6940c` (0x1C each) by bullet: 54 or 55, -1 for most | the shot's start (FUN_08811580) |
| impact | +8 of the bullet's row at `0x08bca5a8` (0x28 each): 30, 40-45, 48 | a shot hitting an OKE (FUN_08813fa4 → FUN_0881062c) |
| swing | body sound table `0x08c83f28` +0xC by body id (Agrios 0x44) | each 0x20A in a swing script (FUN_08848a00 → FUN_089f25ec) |
| melee hit | 0x56 | an attack segment's hit (CBattleScene::Collision) |
| part burst | 0x2E | each part breaking off in the wreck sequence (FUN_08842fa4) |
| wreck | body sound table +0x14 (0x49 for the lesson's bodies) | the final blast (FUN_0884c24c → FUN_089f2794) |

### The body's sounds (2026-12-27)

The table at `0x08c83f28` has 8 words a body (0x20 bytes), each a row of the SE table or -1.
All eight play now; the first five of these were missing before.

| Word | Sound | When |
|---|---|---|
| +0x00 | footstep (0x3B-0x3D; -1 on hovers, tanks and flyers) | `FUN_0884f434` → `FUN_089f2518`: a planted foot counts this frame that didn't in the last frame with any. One sound a footfall. Every new body script first marks all four feet as down (`FUN_08849334`, `+0xaf00`; the constructor too), so its first footfall is silent (since 2026-12-30; the port played it) |
| +0x04 | start (0x41-0x43) | `FUN_089f224c`, when a main script starts: attacks and defends (0x22-0x26) on every body; jumps and dashes (0xF-0x21) only on bodies with a footstep sound |
| +0x08 | bump (0x45-0x47) | `FUN_08851d30` → `FUN_089f2444`: something touches the body that nothing touched a frame ago (`+0xaf10`, set by `FUN_0883e290`: a wall, another OKE, scenery, a flying fragment, a downed body's hard landing). When two OKEs touch, only the first of the two sounds |
| +0x10 | option (0x4E) | `FUN_08844f28` → `FUN_089f26c0`: Activate Option is accepted |
| +0x1C | engine (hover 0x3F, tank 0x58, flyer 0x3E; -1 on walkers) | `FUN_0884fa9c`: loops from the first frame with energy; stops when the energy is out or the OKE blows up, and doesn't start again. While a dash script pushes the body it bends up by 0.25 (`FUN_089f2a34`), 3 semitones |
| +0x0C, +0x14, +0x18 | swing, wreck, landing | see above; the landing is described with its dust ("Effects, explosions") |

The game keeps up to 48 playing sounds up to date (`FUN_08b36cac`, `FUN_08b36eb0` once a
frame): volume and pan follow the camera and the sound's place. Port: `sound_3d_*` in
`sound.c`; a body's sounds move with the OKE. **Shots', mines' and effects' sounds stay where
they started** in the port; in the game they follow the thing that made them.

Two explosions of scenery (0x33, 0x34) played 2 and 6 semitones too low: their tones have
another root key than the rest, which the port ignored (`FUN_08b6cf24`).

Tests: `battle_body_sounds` (every body), `sound_3d` (looping, side, bend, stop, key).
**Windows (2026-12-27):** all 65 battle tests, a 1v1 and a 3v3 to the end; the recording goes
silent on the result screen and in the menu. The same OKEs for 30 s in PPSSPP and the port:

| Body | Sound | PPSSPP | Port |
|---|---|---|---|
| 14 (walker) | footstep 0x3D | 105 | 110 (105 in the cloud since 2026-12-30) |
| 14 | jump 0x43, landing 0x4D | 1, 1 | 1, 1 |
| 14 | bump 0x47 | 36 | 3 |
| 15 (hover) | engine 0x3F | 1 | 1 |
| 15 | bump 0x45 | 95 | 58 |
| 20 (tank) | engine 0x58 (nothing else) | 1 | 1 |

PPSSPP's numbers count every request, the port's only what the repeat guard let through. The
walker's bumps were a fault of the arena wall, not of the sounds: the port's walker went on
through the wall, the game's is turned back again and again. Fixed since (34 bumps in the
cloud, see "Weapons compared with PPSSPP"). **Not checked:** how the sounds sound (nobody has listened; PPSSPP's recording had
music over them), the engine's rise and the two explosions' pitch. Not known: whether the
engine goes on while the battle is paused in the game (it does in the port), and whether the
game gives some sounds a higher priority when all 32 voices are busy. A downed body next to
scenery bumps when their bounds meet, which stands for the game's own pair search.

Not played yet: the system effects used in battle (`SE_BTL_080`, `092`..`096`) and the HUD
sounds (the Alert chip's beep plays since 2026-12-27).

The battle music plays: at the start the battle list's next track (CBgmPlayer
FUN_0888dfb0, called from the battle scene FUN_088754d8; Battle Mode's battles don't
name a track of their own), and Battle Mode's menu music again after the result
screen. See "Music" in `docs/screens.md`.

## Weapons compared with PPSSPP (2026-12-27)

One OKE fires one weapon at a standing target (a walking or flying one for the mines), in
PPSSPP on the owner's PC and in the port with 20 random seeds. Every frame's numbers, effects
and sounds are logged; PPSSPP's line n + 1 is the port's line n. All 59 weapons, one PPSSPP
run each.

**The same in both:** the shots' times, paths, damage and heat of the weapons that don't split
(such as 1-10, 12-20, 36-44 and 46-48); the others fall within the port's 20
runs, except as listed.

**Faults it found, fixed:**

- **The push of a hit was 0.6 of the game's.** `FUN_0884df08` takes the knock-back (`+0xb040`,
  spin `+0xb050`) as an acceleration for one step, and the ground's brake in that step works on
  the speed from before it. The port added it to the speed first. Contacts and the arena wall
  push through the same fields, so they are stronger too. Now within about 0.1 of PPSSPP.
- **A splitting bullet that hits before it splits did its child's damage.** `FUN_08813fa4` reads
  the bullet's own row (`0x08bcb1a4`). `bullet_own` is the flying bullet's; `bullet_stat` (the
  child's) stays for the menus and chips. A direct hit of weapon 24 now does 151, a pellet group
  of 27 does 67, as in PPSSPP. Scan for Projectiles reads a bullet's kind from its own row too.
- **Mines lay on top of each other.** `FUN_088182b0` pushes mines of the same kind apart until
  they are the sum of their half widths apart, each mine every 10th frame (`mines_apart`). A mine
  also touches a body with its model's box, not a ball of 1 unit (`battle_mine_bounds`).
- **Walkers walked out through the arena wall.** The wall's push grows with the move into it: the
  smaller of the speed (`+0xb030`) and the planted feet's step (`+0xb5c0`). The port left the
  second out. Body 14 walking at the wall for 30 s: 36 bumps in PPSSPP, 3 before, 34 now.
- **Missing effects of `FUN_08851d30`** (`body_effects`): sparks (0x1F) on every bone of a stunned
  or dying OKE, again when the last ones end (every 4 frames), and 0.5 to 4.5 s apart on a broken
  part; smoke (0x23) every 0.1 s and a flame (0x1E) every 0.5 s at a random bone if that is
  broken (any bone every 1/15 s while dying); smoke (0x1E) every 0.1 s over the heat limit. They,
  the burning flames and the part bursts drift with a fifth of the OKE's speed. Weapon 7's sparks
  appear on the same frames and places as in PPSSPP.
- **Trails and gun sounds started in the wrong place:** a trail one bullet step too far ahead, a
  report at the OKE's middle. Both now start at the muzzle.

- **A bullet's nose doesn't follow its fall** (`Shot.nose`, `FUN_088125e0`). Its matrix keeps the
  way it was launched, turned only by its homing or a deflector, and the slowing (`+0x18`) works
  along it, on the speed across the ground alone, which never goes under half the base speed. So
  the Flying Decoy speeds up as it climbs: 38.9 up in 1.8 s and 25 trail effects a decoy, as in
  PPSSPP (18 before). Once its 3 s are over it only stops turning; the port ended it.
- **Mjolnir's bombs fell straight down.** They fall towards their target, at most 60 degrees off
  straight down (`+0x24`). Weapon 25 now does the same damage as in PPSSPP at the same moments.
- **Bullets hit ground that isn't there.** The map's triangles end at its edge; past it a bullet
  ends silently 500 from the middle. None of 716 PPSSPP impacts is off the map;
  about 1 in 8 of the port's were.
- **A target exactly behind** makes a body that turns to fire turn left (`FUN_088503e4`), not right.
- **Weapon mounts didn't aim ahead of a moving target.** `FUN_0883c298` leads the sight's point
  (`+0x40`) with Select and Fire, a raised gun and a fire setting without spread, and the mounts
  aim at that point. The port led only the shot. A mine leaves along the launcher, so weapon 49's
  second mine, thrown while the target walked, left 5 degrees too far right and 3 too high, and
  the mines lay up to 1.2 off. Now all four fire within 0.01 of PPSSPP's places. Guns lead as
  well: weapon 1 against a walker hits where PPSSPP's does (1.4 off before) and the target stays
  within 0.12 for the whole battle. Test `battle_fire_turn`.
- **A flinch kept a body from orders too long.** Only the script counts (`FUN_088437d4`,
  `FUN_0884cee8` 8: 0x57-0x60 plays). The port added up the frames of all its commands, which
  overlap: 1.5 s where body 14's flinch takes 0.33 s, so a walker hit by weapon 17 missed its next
  Move. Now it walks on PPSSPP's frame (`oke_flinching`, test `battle_hit_reactions`).
- **The fragments' smoke** has its size (0x23 twice, 0x1E three times) and drifts with a tenth of
  the fragment's speed (`FUN_088ef87c`).

A side effect read from the code and not seen in PPSSPP yet: the flak of the anti-air ground mine
(weapon 52) keeps at least 110 across the ground, so it passes beside a flyer that stands steeply
over it (20 ahead of the shooter in the test; at 25 and more it hits).

**Weapon 49's damage is settled: the first 4 PPSSPP runs were chance.** They left 1679 to 1817 hit
points and the port too often less. 12 more runs left 1482 on average (sd 216), the port 1514 in
300 (sd 228). Then PPSSPP's own fragments (672, recorded with place and speed) were put into the
port: hit points, turn and place were the same in every frame looked at (to 0.01) until a flinch,
a draw of 1 in 20 for each hit, came up in one and not in the other. Flinches are as frequent (8 of
12 runs against 66%). The 12 PPSSPP runs turned the target less than the port's own runs do (10
degrees against 22); with the same fragments the port's turn is 12.6 (p 0.2), so that is down to
which fragments flew.

**The arena wall (settled 2026-12-27).** 17-20 and 37-43 push the target into the wall. PPSSPP's
target touched it 3 to 5 times in a push, the port's up to 9 times and on other frames. Two faults:

- **The box round a body** (`FUN_0883f7e0`, `FUN_08b0c9a8`). For a tilted hit box the game adds up
  the half size along the wrong side of the turn matrix (a slip in the original: half size of
  axis r times the three parts of axis r added up). The port built the true box, up to a few
  tenths of a unit off. The game uses this box for the wall, the blocked sight, the lock-on
  marker and the search for pairs that may touch; the port now has it in the first three and for
  a downed body at scenery (`oke_bounds`). It also makes the game miss some touches: see "The pair
  search" below.
- **The move the wall pushes against** (`+0xb030`, `FUN_088407a0`) is the body's whole change of
  place in the frame. The port took the glide alone and left the step on planted feet out of it
  (`oke_frame_move`; contacts between two bodies use the same move).

Now the touches of 17-20, 37-40 and 43 fall on the same frames as in PPSSPP, and against 37-40
and 43 the target stays within 0.1 units for the whole battle. 42 has one touch at another frame
(within 0.01 of the wall). 41's shells land at other moments in PPSSPP's single run, so its wall
touches can't be compared. Weapon 17 against a walker: the same four touches, the same place
until 14.5 s. Tests: `battle_hit_reactions` (the box), `battle_weapon_hits` (the push).

**The pair search (2026-12-28).** The Collision (`FUN_08865a2c`) tests hit boxes only of pairs
whose bounds meet (`FUN_08b0cd68`, `FUN_08b0c8bc`). The bounds of a robot are the box above, which
for a wide body at an angle can be up to 1.4 units narrower than its hit boxes, so a touch there
starts later. The port now asks the same first (`battle_bounds_meet`) for two bodies, swings (the
bounds of all armed segments, `FUN_0883f9a0`), bullets (the step's two ends) and mines (the
model's bounds). For its own team's mine a body needs no more than that to kick it. In the port's
test battles this drops about one touch in five between bodies (mostly body 31, standing at an
angle) and 45 of about 10,000 bullet hits. Two bodies on ground of different height are also
compared at their true heights now; before, both counted from their own ground. Test:
`battle_pair_search`. Bodies and swings against scenery ask the same since 2026-12-30 (next but one
section). **Not ported:** the same first check for flying fragments, and for bullets and mines against
scenery.

Compared with PPSSPP on Windows (2026-12-29), three battles of one body walking into another that
stands turned by 90 degrees, twice each, with both outline boxes logged. The first touch of body
14 against 24 comes at 5.033 s (own y 340.73) in both; without the check the port touched at
4.867 s (y 350.09). 16 against 31 and 32 first touch on the same frame too, with or without the
check. Up to the first touch the port's outline boxes equal the game's within 0.04, and in no
frame of the six recordings did PPSSPP push the bodies while their outline boxes were apart. After the
first touch the runs drifted apart; most of that was a fault of the port (next section).
Bodies at different heights are read from the export and not compared with PPSSPP.

**Swings, bullets and mines, compared with PPSSPP (2026-12-30).** Eight battles in which the check
changes a hit that chance doesn't touch, twice each, picked from about 14,000 port runs. The enemy's
hit points fall at the port's new moments in all of them, never at the old ones: swings of bodies 10
and 4 at body 20 miss, body 23's hits 32 a frame later; bullets of weapons 1, 3 and 10 pass bodies
29, 24 and 31 where the old port hit; two mines of weapon 52 go off a frame later.

**Two slips of the box test, and a mine's push (2026-12-30).** The same recordings showed three
faults of the port:

- `FUN_08b0bec4` (box against box) uses each box's matrix where its transpose belongs, so it tests
  both boxes turned the other way round. The port had the right test. Now `oke_obb_overlap` has the
  slip. It decides touches between bodies, with mines, with scenery and with flying fragments; bullets
  and swings use other tests.
- Where two bodies are tested, the Collision keeps one place per bone of the second body, and that
  place is the middle of the bone's first box. Later boxes on the bone stand there too, with their own
  size. The same goes for a standing body against scenery. Port: `boxes_share_bone_place`.
- A mine that touches a body hands the hit handler the body's own front turned round (`+0x50`), not
  the mine's way: the blast always throws a body backwards, and it flinches as from the front (0x57).
  The port threw it along the mine's leftover movement, in both recorded battles towards the shooter.

After the fix every touch of 14 against 24 and 16 against 31 is on PPSSPP's frame (2 and 7 frames);
16 against 32 agrees with PPSSPP's two runs as long as they agree with each other. Both mine battles
equal PPSSPP's to 0.01 to the end. Body 23's swing at 32 now hits twice, as in PPSSPP. Each push
between bodies has a random turn of 0 to 5 degrees, so longer fights still drift apart, in PPSSPP too.
58 of 59 weapon runs are unchanged (55 differs). Test: `battle_box_slips`. **Not compared with
PPSSPP:** fragments against scenery (bodies: see the next part).

**Rocks and buildings have an outline too (2026-12-30).** `FUN_08862edc` fills the pair search's list
of scenery once before the battle: for each object the box round its whole model (`FUN_08aabfc4`),
turned with the slip of `FUN_08b0c9a8`, so the other way round. The list stays as it is when an object
breaks. A body, standing or down, is only tested against an object whose bounds its own outline meets,
and a swing only when the bounds of the armed segments do. Port: `scenery_bounds`,
`scenery_bounds_meet`, `swing_bounds`; before, every object within 60 units was tested. The slip only
matters for a model that reaches further to one side of its middle. In cloud runs of bodies walking
into scenery on 16 maps the check moved the first touch by one to three frames in 4 of 880, and
changed the number of later touches in 10 more. Test: `battle_scenery_outline`. PPSSPP (Windows,
2026-12-30, nine battles on nine stages, each recorded twice, with the port's land seed): the objects stand at
the same places and the first touch comes on the port's frame in all nine; three of them tell the
code before from the code now. Flying pieces, bullets and mines: see the next part.

**Bullets, mines and flying pieces against scenery (2026-12-30).** Read from the export
(`FUN_08865a2c`, its lists filled in `FUN_088125e0`):

- **Bullets.** A bullet's way in one 30 Hz frame is one straight line. It is cut with the robots' boxes, then
  with the boxes of standing scenery, then with the land's two triangles per cell (`FUN_08b0c69c`). The nearest
  cut wins, and a tie goes to the earlier of the three. A land triangle only stops a bullet from above, so
  one that starts under the ground flies out of it. All bullets are tested before any damage is dealt, so
  several can hit an object in the frame in which the first one breaks it. Port: `shot_scenery_hit`,
  `shot_ground_hit` (samples the line, then halves the interval; the game solves for the triangle).
- **Mines.** A mine is as large as its model (it was a 1-unit ball). It hits every enemy it touches in
  the frame, and each scenery box it overlaps plays the blast once more (`FUN_08816014`). The bounds are
  checked first. Port: `mine_contact`, `mine_scenery`.
- **Flying pieces.** The box round all of a piece's boxes (`FUN_088f0208`), with the slip of `FUN_08b0c9a8`,
  must meet the robot's or object's bounds before the boxes are tested. Port: `Debris.whole`, `slip_bounds`.

Test: `battle_scenery_shots`. In test battles with rocks in the line of fire a bullet can now hit a rock that it
used to pass, about one volley earlier. A mine's turning came later, see "Mines that turn" below.

PPSSPP (Windows, 2026-12-30, e313a80, seven usable battles on six stages, twice each, with the port's land seed):

- Stages 18, 6, 20 (weapon 37) and 18 again (weapon 39): every hit on a rock comes on the port's frame, 0.1 to 0.4
  units from the port's place. The two battles on 6 and 20 tell the code before from the code now.
- Stage 7: one run follows the port to 12.8 s, past the shot that tells old from new; the other splits at the
  second volley, where chance starts.
- Stage 4: a mine blows up at a rock on the same frame, 0.02 units away. The code before did that too, so
  the mine's new size is **not proven** by it.
- Stage 20 with weapon 45: PPSSPP hits rock 6 with every shot, the port hits the enemy. The rock test isn't the
  cause: a port bullet put on PPSSPP's line hits the same rock 0.01 units across from PPSSPP's place (0.2 lower). The
  shot started elsewhere because the port didn't tilt tanks (ported since, next part).

Flying pieces are **not compared**. Windows: 73 battle tests, lockstep, a 1v1 and a 3v3 pass.

**Mines that turn (2026-12-30).** Read from the export (`FUN_088167a8`, `FUN_08815948`, `FUN_088156c8`):

- **Thrown.** A mine leaves the launcher unturned, whichever way it is thrown (the port drew it turned to the throw).
  Aerial mines never turn.
- **Landed.** The lowest point of its unturned model sits on the ground (the port put its model's zero point there, so the roller sat half in the ground). When a thrown
  mine lands, its up axis becomes the ground's. The pop-up and firing kinds do this in every frame on the ground.
- **Rolling.** The rolling kind (weapon 50) turns forwards by its way in the frame / half its model's height. One that its own
  team kicks away turns by 1/60 of its speed, which is twice its way in a frame.
- **Push.** The push towards the enemy follows the ground's slope (it was level).
- **Box.** The box that touches robots and scenery turns with the mine, and so do the bounds that are checked first
  (with the slip of `FUN_08b0c9a8`).

Port: `Shot.mine_ax`, `mine_on_ground`, `mine_roll`, `mine_bounds_at`; `draw_mine3d` draws the same turn. Test:
`battle_mine_turn`. **Simplified:** the launch smoke keeps half size also for a mine that lands and turns within its first 0.15 s.
PPSSPP (2026-12-30, six battles of 18 s, twice each: the roller on stages 7, 10, 18 and 20, the pop-up on 18, a firing
mine on 7; PPSSPP's line n+1 = the port's line n): the first four mines of each battle fly, land and stand as in PPSSPP, place to 0.001,
axes to 0.01 degrees, landing on the same frame. The pop-ups and firing mines stay equal for their whole life. The rollers stay equal until they come
within 12 of the robot and jump, which has a random speed; after that PPSSPP's own two runs part too. Mines 5 and 6 are thrown with a random spread, which differs between PPSSPP's two runs as well.
The jump itself came one frame late in the port, found on 2026-12-31: the game measures the way to the robot after the frame's move, and the port did
before it. Now the first jumps come on PPSSPP's frame in 15 of 16 rollers (the last one had been pushed by the others before), and the rolling until
then is equal to 0.003 (0.011 before). The smoke of a jump is also played when it lands, for the pop-up too. Compared with PPSSPP on 2026-12-31 (the roller on
stages 10 and 18, effects recorded with the places): effect 0x22 comes at all 206 jumps and at all 199 landings after a jump, and at none of the 12 first landings, as in the port.
The pop-up's smoke wasn't recorded.
The jump's speed is a random number from 0 to 2 units a frame: 2118 recorded jumps and the port's 1106 spread over it the same way. A slow first
jump falls short, and the mine hops on, so a mine's end depends on it. Mine 4 on stage 7 hit at once in both PPSSPP runs (1.88 and 1.86) but missed in the
port's battle (0.32); with eight other random seeds, the port's fast jumps (1.35 and up) end on the same frame as PPSSPP's, give or take one.
Windows (`c6d57eb`): 79 of 79 battle tests, lockstep, a 1v1 with the rolling mine and a 3v3 through the results screens.
Windows (`9682885`, without that last fix): 79 of 79 battle tests, lockstep, a 1v1 and a 3v3 through the results screens, and the six mine battles
the same as in the cloud, line for line. Close pictures on stage 18 show a mine lying on the slope and rolling mines, each turned differently; they weren't laid beside PPSSPP's.

The recordings showed two faults in where a leaning tank aims:

- **The mount's pitch.** `FUN_0887f078` turns the direction to the target to the mount's yaw (`FUN_08b53338`) before it reads the
  pitch. The turn is about the world's up axis. The port turned about the tank's own, up to 4 degrees off in the test for a gun turned
  well to the side on a slope. Port: `mount_pitch_to`. Test: `battle_lean_aim`.
- **The ground outside the field.** A tank's line of sight often leaves the field. `FUN_0885ff0c` (height) and `FUN_08860018` (up
  direction) then ask the land round the field (`CDistantLandGridMngr`, file `*_distant.dlg`, table `0x08c7aee8`): a grid of
  heights 30 units apart, up to 2760 units out, on a base height from the land's parameters (`FUN_08aa4dd0`). Past that grid the height
  is 0. The field's own land holds only from its second cell to its last but one (`FUN_08ae6e28`): on the outermost ring of
  cells the grid counts, up to 41 units beside the drawn land (stage 3). The port carried the field's edge on for ever.
  Everything that asks for the ground uses this now, the camera too. Bullets don't: they meet the field's own triangles
  (`FUN_08862ce4`). Port: `terrain_ground`, `terrain_ground_normal`, `Battle.land`. Test: `battle_land_round`.

#### Leaving the map: ESCAPE (2026-12-31)

On a map without a barricade nothing stops a robot at the edge of the battlefield. It walks on over the land round it, and is taken out of
the battle when it has been outside for longer than a limit.

- **The clock** (`FUN_0884fa9c`, called by `FUN_0883e8a8` once a 30 Hz frame, before the sight and the chips): bone 0 past half the map size
  on either axis adds the frame's time to `+0xb130`; inside it goes back to 0. With a barricade it doesn't run.
- **The limit** is `CBattleParam +0xc` (`FUN_0887e370`), 1 s unless set (`FUN_0887e190`), 1 to 10 s (`FUN_0887e338`). The Test Program and Matchmaking ask for it in a
  number window when the barricade is set to Off; arenas and missions have it in their record (`+0x118`, `FUN_088867a8`).
- **Out of play** (`FUN_08851d30`, at the end of the frame): with hit points left and the clock over the limit, the "in play" word `+0xb6a8` goes to 0,
  while `+0xb6a4` stays 1 (not destroyed). Its effects and engine sound stop (`FUN_08842f5c`, `FUN_08b2797c`), and it is no longer updated, hit, or drawn.
- **The winner.** A team loses when none of its robots is in play. `FUN_08874ec0` counts only robots in play for the number left and for the average durability.
- **The screen** when the watched robot is out: "Defeated" with no speed, and OUT OF FIELD stays on. HP, heat and energy keep their last values. The round radar
  shows the middle of the map, not turned, at 1 pixel a unit, with only a white 1 in the middle (`FUN_0890dfa8` doesn't find the robot in the list of those in play).
- **The results** (`FUN_0883e1bc`, `FUN_088c04f4`): the card gets the ESCAPE plate (part 0x73 `rs_escape`) and isn't darkened. In the average it counts as 0.

Port: `out_time_frame`, `escape_frame`, `Oke.escaped`, `Battle.off_map_limit`. Test: `battle_escape`.

Before this the port stopped every robot 12 units inside the edge of the 720 x 720 land. No such stop was found in the game, and PPSSPP has none.

**Compared with PPSSPP** (eight battles, seven kinds of body, stages 3, 5, 18 and 20, map size 540, twice each): the robot goes out of play on the same frame in all eight, and until then its place agrees to
0.03, its height to 0.006 and its heading to 0.011 degrees. The furthest robot was 699.7 on an axis, on the outermost ring of ground (it starts at 690), so the
ground heights there are compared too. The screen after leaving and the results card were laid beside PPSSPP's for one battle (stage 3; the rocks differ, as every
battle has its own).
Windows (`5311112`): 80 of 80 battle tests, lockstep, a battle with one robot that leaves, a team of three that wins after one has left, and a 3v3 through the
results screens. In the first two a red line crossed the screen for a moment after the robot left: the border line of the round radar ran on outside
its window, because the port only cleared the stencil inside it. The port now keeps the radar's border and boxes in the window.
Retest (`2f6e6b0`): 80 of 80, two battles with a robot that leaves (68 pictures, no line) and a 3v3.

**Not compared with PPSSPP:** a team of three where one escapes, limits other than 1 s, arenas, missions and Matchmaking.
**Not ported:** the Test Program's number window. The port uses the value in the save (from a PSP save, for example), or 1 s.
A replay saved before this change uses 1 s. A battle in which a robot reached the edge may play differently now.

The older recordings with shots at rocks (seven battles) still agree: impacts, effects and hit points differ from PPSSPP no more than its two runs
differ from each other. Robots that walk on the outermost ring haven't been compared with PPSSPP.

**Tanks tilt with the ground, flyers can't stand on it (2026-12-30).** The same recordings showed both gaps:

- **Tilt.** `FUN_0884df08` turns every body the shortest way until its up axis meets `FUN_08840130`'s direction.
  That is straight up, or for a tank on the ground (move type 3, not body 0x24) the plane through three of its
  four foot points: the land's height is taken under each, the lowest is left out. The points are this
  frame's pose on the body as the last frame left it. The turn is worked out from the axis before the frame's
  spin and made after it, so a tank that turns while its slope changes ends a little beside the ground's direction. A tank's pushes and turns point along its leaning axes, so they have a height part.
  Port: `tilt_step`, `OkeMotion.tilt`, `oke_body_axes`. Hit boxes, muzzles, gun aiming, sight, chip ranges, the
  brake, the ragdoll's start and the model all use the leaning body. Test: `battle_tank_tilt`.
- **Flyers on the ground.** A flyer comes down on stages of heavy gravity. The bottom of its outline box as the last
  frame left it (`+0xb168`) meets the ground, and every frame on the ground costs 80 hit points (`FUN_0883d7f4`).
  Its landing dust starts at its own height. Test: `battle_flyer_ground`.

PPSSPP (the recordings above, standing tanks on slopes of 0.3 to 6.1 degrees): the muzzle, the bullet's way and the hits are now equal
to 0.01 until the first shot with random spread (six battles, twice each). Weapon 45's shots hit rock 6 as in PPSSPP. The flyer on stage
13 loses the same hit points on the same frames, at the same heights. Weapon 39's effect 46 at 9.6 s was 0.3 too
low in the port: see the next part.

Driving tanks (PPSSPP, 2026-12-30, five battles of 16 s on slopes up to 17 degrees, twice each, bodies 20, 21, 23, 24, 30): place,
height, up axis and speed level with the ground are equal to 0.01 to the end, wall hits included (climbing speed to 0.012). The port's first version took
the feet of the last frame's pose and turned after the spin; that drifted by 0.04 and met a wall one frame late.
A flyer on stage 10 (heavy gravity too) has the same height and hit points as in PPSSPP on every frame until it is destroyed.
Windows: 75 of 75 battle tests. A 3v3 there against three flyers ends after 4 s; that battle wasn't run in PPSSPP.
Knocked-down tanks (PPSSPP, 2026-12-30, bodies 20, 21, 23, 24 and 30 on maps 1, 18, 19 and 22, twice each, one fall a battle): with
the recording's random start speed and spin put into the port, the whole fall is equal: place and speed to 0.001,
turn to 0.0001, up again on the same frame, facing and lean after it to 0.001. One fault showed: in the frame of the hit the port
already showed the ragdoll, whose pose is worked out only at its first step, so the body stood upright and turned to one fixed
direction for a frame. Now it keeps its place, turn and pose until that step. In that frame its velocity is the shot's direction, one
unit long, as in the game. Test: `battle_ragdoll`. **Not compared:** falls against a building or the arena wall on a slope.

**Heights are the world's (2026-12-30).** The port keeps an effect's height over the ground under the effect, and an
OKE's points over the ground under the OKE. Three places mixed the two up:

- **Effects at an OKE.** Effect 46 is the arena wall's: it plays at bone 0's height, moved out onto the wall. On a slope it sat
  0.3 to 0.5 too low. The effects of a part that bursts, the final blast, a flying piece that hits and a swing
  that hits had the same fault. Now `add_fx_on`. PPSSPP: the wall's three effects are equal to 0.01 in height.
- **Swings.** An attack segment was compared with the other OKE's boxes as if both stood on the same height, so it
  could hit a robot far below. The segments are now kept in world heights. Read from the code
  (`FUN_08865a2c` compares world places). Not compared with PPSSPP on a slope.
- **The bump sound** came in the frame of the touch. `FUN_08851d30` plays it before the frame's Collision, so it is heard one frame
  later. PPSSPP: the same frame now.

Test: `battle_world_heights`. The extra footstep after a hit, found with these
recordings, is fixed (see the footstep row of the body sounds).

**Walking on slopes (2026-12-30).** The same recordings showed walkers leaving the port's path on
rough land. Three rules were missing:

- `FUN_0884f434`: the planted feet's step **downhill** is turned about the level axis across it until it
  runs along the ground (`slope_step`). Uphill it isn't turned. On a slope that also falls to one side
  the walker drifts to the other.
- `FUN_0884f434`: a foot's height is measured from the ground under the body's place **after** the
  step's glide; the port took the ground before it.
- `FUN_0884df08`: a **hovering** body (move type 2: 15 to 19, 33, 35) is pushed down the slope by 30 times
  the level part of the ground's up direction. PPSSPP (three more battles, twice each: bodies 16, 17
  and 19): place and height equal to 0.01 until the first touch, every push on the same frame.

With them eight of the nine battles follow PPSSPP within about 0.02 to 0.04 until the two robots touch
each other, where the game's own chance starts, and every touch of scenery is on the same frame. The
ninth (body 21 walking head-on into a building and staying there) is equal to 0.02 until about 9.9 s
and splits at 10.6 s: 118 touch frames against 124. That looks like rounding that adds up; the cause isn't
proven. On level ground nothing changes. Test: `battle_slope_walk`.
Windows (e10ba5b): 72 battle tests, lockstep, a 1v1 and a 3v3 pass; on stage 18 a walker (13) and a
hovering body (17) don't get stuck in or pass through a rock (by eye, in pictures a second apart).

**Left:**

- Repeat runs in PPSSPP (2 to 4 each) settled 11, 45 and 54: their results fall inside the port's
  range, the first runs were chance.
- **21 (mostly chance):** the first 4 PPSSPP runs left 2336 to 2600 hit points, 8 more left 2084
  to 2468 (mean 2257). The port leaves 1916 to 2336 in 20 (mean 2166). The 8 later runs alone
  don't differ clearly from the port (p about 0.07, and 0.2 for how far the shells spread). All 12
  together average 2314, so a small difference isn't ruled out. The launch code (`FUN_08811940`:
  turn to the target, 0-8 degree cone, lift) reads the same as `fire_at`.
- **17-20, sideways (chance, 2026-12-28):** the target ends about 0.5 to 2 units apart after the
  second push into the wall. The first four shots land within 0.01 of PPSSPP's, for every random
  seed. The fifth and sixth have the random spread and leave the same muzzle in another direction.
  60 port runs per weapon: PPSSPP's places of both hits and of the target at the end lie inside
  the port's range, the hit points are the same.
- 42: the target has 1 hit point more at the end (1079 against 1078). 35: slightly fewer impacts
  in PPSSPP (34 against 37 to 55). 22: PPSSPP plays sound 60 once, the port doesn't. Not explained.
- The thrusters and the dust of moving bodies were missing here; they are ported since
  (next section). A flyer's engine sound (0x3E) is played by the port,
  but not by the tool that made these logs.

Tests: `battle_weapon_hits`. Windows (2026-12-27, the first part at 692229c): 66 battle tests, a
1v1 and a 3v3 pass, no slower than before; the walker stays inside the wall as in PPSSPP. The
stun sparks were hard to see there (a small target, shots at different moments); a cloud picture
from near shows them all over the body. The second part (45748f6): 66 battle
tests, a 1v1 and a 3v3 pass. Overheating, the sparks from near and a blown up OKE look like
PPSSPP's. **Not confirmed on Windows:** the decoy's climb (the port's camera stood behind the
shooter, only a patch of the trail was in view; its path is only compared by numbers, in the
cloud), the smoke of a broken part and of wreck pieces, and weapon 52 against a flyer 20 ahead.

## Thrusters and dust (2026-12-27)

Read from the export and compared with PPSSPP on Windows (2026-12-27, 0daa848):

- **Tank dust:** bodies 20 and 22 leave their clouds at the same places (to 0.01) and in the same
  frames as PPSSPP's effect log, 14 clouds each until they run into the enemy. From the side the
  clouds look alike; PPSSPP's are a little whiter, on a darker floor.
- **Flames:** 25, 27, 29 and 16 look alike. 28 shows none from behind or the side in either.
  33's can't be told from its engines' own glow for sure.
- **Quick-move dust:** 16, 18 and 33 show it alike, and PPSSPP too plays it only at the first
  quick move of a battle without shots.
- Not compared: exact brightness and length of the flames.

**Thrusters** (`CBattleOkeThruster`, OKE `+0xb2b0`, 4 of 0x60 bytes). The table `0x08c76c00` has 4
rows of 0x40 for each of the 37 bodies: the bone (-1 none), the effect (0x24 `ef_thr00` or 0x25
`ef_thr01`), the push channels that light it, then its place, turns and size. Six bodies have
them: the hovering 16 and 33 (2 each) and the flyers 25, 28, 29 (2 each) and 27 (4).

- `FUN_0883a060`, in each physics step (`FUN_0884df08`): the brightness rises by 4 a second while
  one of its channels ran, else it falls as fast (0 to 1). Only while the OKE has hit points.
- A knock-down puts them out (`FUN_08843ce8`), a blown up OKE has none.
- `FUN_0883a160` draws the model at the bone (place, then the turns y, x, z, then the size), its
  colour scaled by the brightness; its motion loops.
- Port: `thrusters_step` (`battle_sim.c`), `draw_thrusters3d` (`battle.c`).

**Dust** (`FUN_08851d30`, once a game frame; port `body_dust`):

- A **tank** (move type 3) whose pushes or turns ran leaves effect 0x2A (`ef_dst04`) every 5 units
  of way, midway between its third and fourth EARTH points, along the way it moved. Its size
  across is the distance of those points x 0.357, and half of that up.
- A **hovering body** (move type 2) leaves the same, full size at its own place, only while it is
  less than 1 unit over the ground. It hovers at 1.5, so this is rare (it dips on some starts).
- A hovering body's **quick move** (scripts 0x1C-0x1F) shows effect 0x29 (`ef_dst03`) once, while
  a push runs. It stays with the body and points along the push. The mark that it was shown
  (`+0xb194`) is only cleared when a weapon script starts (`FUN_088494a4`), so a second quick move
  without a shot or an aim in between has no dust. The port does the same.

None of this changes who wins: the effects use no random numbers of the battle. Test:
`battle_move_effects`.

## Conditions of the arena and Story Mode (2026-12-25)

`CBattleParam +0`, judged by `FUN_08874ec0`. The Test Program offers 0-3; the arena and
mission records (`+0x11C`) use three more. Port: `battle_decide` in `battle_sim.c`, test
`battle_rules`. **Not compared with PPSSPP.**

| Value | Name | You win |
|---|---|---|
| 4 | Destroy Enemy OKEs (every arena opponent, every lesson, 9 missions) | only with every enemy destroyed; time running out is a loss |
| 5 | the same | as 4, but a draw when both sides are gone |
| 6 | Ally Survival (missions 4 and 7, story steps 59 and 71, 180 s) | with any OKE still standing when the time is up |

Under Ally Survival a destroyed enemy comes back (record `+0x124`, `FUN_08820a14`,
`FUN_0881eb60`, `FUN_0881f49c`): 30 s later, or at once when no enemy is left, whole again,
in a corner of the field away from the others.

## Missing

- **The battle field**: scenery for the other painter's maps (`build*`, `piece_*`; the
  desert-type maps' `nature*` pieces are drawn, see "Scenery (rocks)"; bullets, mines,
  bodies, melee and fragments meet the scenery since 2026-12-11), the map size's field and barricades, the other maps'
  tiles, and where the game puts the distant models (the desert's PPSSPP shots show
  its mountains much taller and nearer than the port's, which stand at the field's
  centre unscaled: **not read yet**).
- **The robots**: the movement modifiers from the hardware stats,
  jumps, flight and altitude, ground height and slopes in the physics, weapon parts by
  equipment, wreck parts, flying types. The renderer lights the OKEs and the ground
  (see "Lights") but not the scenery, sky or distant models, and lacks skinning.
- **Effects**: the effect library plays the muzzle flashes, hit sparks, part bursts
  and blasts with the game's models (see "Effects, explosions"), bullets' ground hits, the
  dust of moving bodies and the thrusters; the flamethrower billboards aren't ported.
- **HUD**: the other indicator windows (counter channel), the target ring, the radar's beams (list 2) and dispenser items (list 3) and the gun sight's movement. The parts table is at `0x00476398` (64 names, `CBsPicture`,
  `FUN_08895e2c` / `FUN_08895f64`).
- **Sound**: the gun reports, launches, hits, swings, melee hits, wreck bursts and
  blasts, bullets' ground hits, the bodies' own sounds and the music play ("Battle
  sounds"); most HUD sounds don't.
- **Behaviour**: `CBattleOke` (hardware stats: legs, weapons, armour, engine, heat,
  ammunition; flying types; collision) isn't ported, so who wins says little about the
  real game.
- **Flow**: name entry, the parts of OKE Configuration listed as stand-ins in
  `docs/screens.md` (in Software Setup: the range editor's 3D view and number pad, drag / pull, macros, the test program; note templates, Snapshot), the battle-end dimming of the stage's lights (`FUN_088632cc` / `FUN_0886356c`; a black layer stands in), the
  OKE fade's ambient alpha (`COkeObject` `+0x5c8`),
  the Shop's stand-ins (`docs/screens.md`).
- **Battle Arena rules**: an opponent's record can ban parts, as a mission's can. Only
  Battle Mode's opponents 51, 52, 69 and 83 (records from 0) do; the port doesn't check it (`FUN_088911ac`).

## Battle HUD

`CIndicatorWnd` (draw `FUN_08916788`) owns the windows; `src/game/battle.c` follows it.

- **Windows.** The table at `0x08bf1788` has 11 entries of 12 bytes, `{u, v, x, y, w, h}`
  in the `bs_wind0` atlas. A window shows when its display setting (save words at
  `0x40C08`, `savedata_display_setting`) differs from its "off" value at `0x08bf539c`,
  and the setting counts only once its menu-limit word (`0x70 + bit`) is unlocked
  (`FUN_0882c210`; bits 3 time, 1 radar, 4 status, 7 chips, 8-10 consoles). Window 4
  copies window 2's flag (`FUN_089010ec`). The chip window is 5 for CPU class 3 and 6
  for classes 0-2 (`0x08bd5f68`). Order: markers, sight, windows, chip area, status,
  radar, time. **Real.**
- **Blending.** The 3D effects pass left blending off, which made the whole HUD opaque;
  it now puts the frame's alpha blend back. **Real** (checked in a cloud screenshot).
- **Text.** "LV02" / "500M" and the other HUD text use `bs_font0`'s 8 x 8 cells
  (`0x08bf2360`) and the indicator colours (`0x08bf228c`). **Real.**
- **OKE radar** (`CIndicatorRadarOke`, setting 0, the default; `FUN_0890c704`,
  `FUN_0890dfa8`, `FUN_0890c964`): round, centred on the watched OKE and turned so it
  faces up, 36 pixels for the range. Level from `0x08bf4100` (80 / 160 / 320 / 640 m,
  with low..high overlap) by min(radar range, farthest OKE + 10); display setting 2
  fixes it. Range rings at alpha 0.1-0.4, `bs_radr0` as a stencil disc that clips the
  red field edge (thickness `0x08bf4178`), marks from `bs_radm0` / `bs_radm1` turned by
  heading, numbers from `bs_ranum`. **Real**, except: the mark cull radius
  (`DAT_08c7f5c8`, set at start-up) is a **guess** of 36 pixels; the port clears the
  window's stencil before the disc (the game relies on it being 0 there, as PPSSPP
  shows). Shots, beams and mines on the radar aren't ported.
- **Map radar** (`CIndicatorRadarMap`, setting 1; `FUN_08909504`): north-up grid
  around the OKEs' bounding box. Written from the code, **not compared** with PPSSPP.
- **Chip window** (`CIndicatorPgChipArea`, `FUN_08906e24` / `FUN_08907318` /
  `FUN_08907050`): `bs_cpu0(3 - class)` behind, each chip a cell of `bs_chip2` picked by
  its exit and branch arrows (`0x08bf2dd0`) in its group's palette (`0x08c1cbe4`,
  `0x08bf2df0`), sizes and corners per class (`0x08bf2e00` .. `0x08bf2e60`); a white
  square on every chip the OKE ran since the last frame (the game's `COkePgChipHistory`,
  cleared each update) and on the running program's last position, `0xff8080ff` when
  that chip's result was not 0. **Real**; the port attaches its own history to OKEs
  that have none. Whether the pink squares match the game's results is **not checked**
  (PPSSPP's screenshots only show white ones).
- **Status** (`CIndicatorStatus`, draw `FUN_08910468`), in window 2: the
  `bs_warning` marks, one row per live OKE of the watched OKE's team (at most 3,
  `FUN_08915790`), two pieces each from the table at `0x08bf4520`; "HP" / "HEAT" /
  "ENER" (strings `0x08c7f5d0`) at `0x08c7f5dc` in font style 0; the gauges; the
  OKE's name at (+0x6C, +0x15); its member tab (`bs_memark0` 23 x 25 at (+0x3F, +1),
  palette 1 for team 0). **Real.** The friend strip's marks now use the same palette
  rule (`FUN_08904520`).
- **Action** (`CIndicatorAction`, `FUN_08900240`): the action names (table
  `0x08c7f248`, "Defeated" once down) centred on x 0xF3 just above window 2, and the
  speed "%dKM" right-aligned at (+0x125, +0x14). **Real**, except which action is
  shown: as `FUN_0883f0b4`, the body's motion script number (the game's index into the
  same table; 0x5B while knocked down), the queued turn (`+0xb59c`) in its place when
  that is 0 (idle) or after it, then the weapon layer's script while it is Shoot 1-5
  (0x2A-0x2E). Before 2026-12-19 the port showed Shoot while a weapon fired and never
  the queued turn, so between launcher volleys (the aim script holding the gun) it
  kept "Shoot 1" where PPSSPP shows the body motion alone. Not ported: the two `bs_trnbrk` marks and the flying height.
- **Weapons** (`CIndicatorWeapon`, `FUN_0891315c`), in window 3: per weapon slot a
  row 14 high: the ammunition bar (alpha 0x4D, `bs_wepguage`), the `bs_icon0` icon
  (`FUN_08914174`; the readied weapon blinks on a 0.5 s clock) and the count in
  style 0; options in the right column. **Real.**
- **Weapon name** (`CIndicatorWeaponName`, ported 2026-12-19, `battle_weapon_name.c`),
  drawn right after the weapons under window 3's switch (`FUN_0891464c` ->
  `FUN_08914b30`): the readied slot's name (`FUN_0884372c`: none without a mount) in
  font style (0, 5, 10, 10) at (360 - width + 0x73, y + 6), on `bs_wind01` at
  (360 - width + 0x62, y), with "W" and the slot's digit from `bs_font0`
  (u/v words `0x08bf51bc`, `0x08bf51c4` + slot x 8). White, red `0x7474FF` while the
  slot's rounds are 0. When the readied slot changes (update `FUN_08914470`, with the
  weapon window's update) the old name fades and slides down 156 -> 164 while the new
  one fades in and slides 148 -> 156 over `DAT_08bf51b8` s (0.15), eased
  (e^-4 + 1) - e^(-4t/d); a new watched OKE takes its slot without that. **Real**
  (read). The rest place matched the PPSSPP shots (cloud shot, "W1 Argon Beam Gun");
  the swap and the red name are covered by `hud_radar` only, **not compared with
  PPSSPP**.
- **HIT / DAMAGE list** (`CIndicatorDamageConsole`, ported 2026-12-19,
  `battle_damage_list.c`), in window 8. Each battle update (`FUN_08915348` ->
  `FUN_08902674`) sums the scene's damage history (`COkeDamageHistory`, `Battle.dmg_log`:
  every `FUN_0883d7f4` call of that update, cleared at its start by `FUN_088689c8`) per
  OKE: dealt = HIT, lost = DAMAGE (losses without an attacker, such as overheating,
  the wall or the self-destruct, are DAMAGE too). Within 1/3 s of the OKE's last line
  a sum of the same category adds to it (at most 9999); otherwise a new line, HIT
  first; 9 lines a ring. Draw `FUN_08902940`: the watched OKE's lines, oldest first,
  from (x + 0x10, y + 1), 7 apart, label (`0x08c7f458`) in style 2, amount ("%d%s",
  " P", 6 characters) at x + 0x48 in style 1, HUD colour `0x08bf1d00[category]`
  (green, red). **Real** (read). The attacker of a shell's hit is the hit record's
  +0x14, taken as the port's `Shot.from` (the shooter; matches PPSSPP showing HIT for
  hits dealt). Layout checked in a cloud battle with made-up hits (a temporary hack,
  removed) against PPSSPP sheet 2.3a; a real battle's list: **not compared with
  PPSSPP**.
- **Program log** (`CIndicatorPgChipConsole`, `FUN_08908244`), in window 7: the last
  9 chips each OKE ran, from the chip history at each battle update, command
  (`0x08c7f488`) right-aligned at +0x42 and result (`0x08c7f560`) at +0x43 in font
  style 2, colours `0x08bf3544`. Hidden for a card of state 2 / 3 with word +0x20 = 1.
  **Real.**
- **Font styles 1 and 2** (`CIndicatorFont`): cells of their own width
  (`0x08bf2460`, `0x08bf2560`), queued and drawn after the windows (`FUN_08903708`).
- **Warnings** (`CIndicatorWarning`, ported 2026-12-19, `battle_warning.c`): the
  watched OKE's warning messages, drawn after the markers.
  - Eternal ones while a condition holds, as `bs_jtxt0` rows (160 x 10) at x 160 from
    y 205, 12 apart: OUT OF FIELD (bone 0 past map size / 2 on a map without a
    barricade, `+0xb130`; see "Leaving the map"), OVER HEAT (heat over 100%), ENERGY EMPTY (under 5%),
    DAMAGE LIMIT (HP under 20%). They pulse on a 1.5 s loop. Once the OKE has blown
    up only OUT OF FIELD shows.
  - Short ones from the OKE's event record (`+0xb554`), as `bs_mtxt0` rows (64 x 12)
    at x 416 from y 142, 14 apart, at most 5: shown 0.25 s, hidden 0.15 s, shown 1.5 s,
    faded out in 0.25 s. A slot that runs out of rounds gives "WPN n NoAMO": a gun
    when its last round is shot (`FUN_08851d30` after `FUN_0883a448` sets its out flag;
    not for the launchers' extra slot, `FUN_08842950`), a launcher when its last rounds
    are loaded (`FUN_08848a68`). (Corrected 2026-12-19 after the Windows test: the
    first version only reported the launchers.) A broken part reports the
    first weapon mounted on it (`FUN_088412b0`), which the game also registers as kind
    0, so it shows "WPN n NoAMO" too (the "WPN n DMG" rows are never used: as the code
    reads); a broken part without a weapon gives "SHLD DMG".
  - Sounds for the watched OKE: SE 20-22 when a short one starts (0.2 s apart), and SE
    23 heat / 24 energy / 25 HP / 26 out of field for the last true condition (1.5 s
    apart).
  - The battle menu's Abnormal Status Warning (display word 6) at 1 hides them and
    stops the sounds.
  - Test: `chexa-hud-test`. Cloud shots with the heat forced over 100% show OVER HEAT
    where the owner's PPSSPP shot has it. Not tested on Windows.
- Checked: cloud screenshots of a Test Program battle on the desert against the
  owner's PPSSPP shot (positions of every part above match within a pixel or two).
  Not tested on Windows.
- `chexa-hud-test` checks the radar level rules (no game files needed).
- `chexa-battle-speed-test` (test `battle_speed`) checks the battle speed step counts
  (no game files needed) and, with the EBOOT, the battle menu's rows for each battle
  kind.

## Battle menu, pause and speed

The plan and the game's functions are in `docs/DESIGN.md` ("Plan: the battle menu").
In short:

- **START** pauses and shows PAUSE. START again resumes. It works with the menu open
  too, as in the game.
- **SELECT** opens the battle menu. The battle waits while it is open.
  - Up / down picks a row, and left / right changes its option. A held button repeats
    and stops at the ends; a fresh press wraps around.
  - SELECT or cross closes the menu.
  - Circle on Restart, End Battle or Quit asks the game's question ("Restart battle?"
    etc.) with Yes / No.
- **The rows:** a row shows when both of these allow it: the battle's kind (the masks
  at `0x08bce418`) and the save's battle menu unlocks (menu limit words 0x70-0x81).
  - Kind 1 (Test Program) has Restart and End Battle. Kinds 2 and 6 (Arena, Battle Mode
    missions) have Quit.
  - Story Mode battles use kind 1, because the owner's PPSSPP screenshot of one shows
    Restart and End Battle. The flow that sets this in Story Mode isn't traced.
  - A "NEW" badge marks a row whose unlock is in state 2. Changing the row's option
    clears it, as `FUN_0893c0b4` does.
- **Settings:** the choices are the save's display words (+0x40C08). The HUD reads them
  every frame, so a change shows at once. They stay in the save when you save.
- **Battle speed** (word 11):
  - Normal: one battle step per update.
  - Slow: a step once 0.1 s has gone by, about quarter speed.
  - Frame: a step once 0.5 s has gone by.
  - Fast: the game runs 1/30 s steps without waiting for the screen and draws one frame
    in 30. The port runs 30 steps per drawn frame and stops early after about 12 ms, so
    Fast is as quick as the PC allows. It is faster than on a PSP or in PPSSPP.
  - The camera keeps its speed in every mode, as the help text says.
- **The chip window** now keeps the chips of the last battle step until the next one,
  instead of clearing at each draw. This matches the game, which clears the history at
  each battle update. In Slow and Frame, the white squares stay on the chips that ran.

**Not ported:**
- The battle menu's Replay Camera command (type 13, "only available when viewing a
  replay"): what it does in a replay isn't traced, so the row stays greyed. The replay
  camera itself is ported (see "The replay camera").
- The OKE notes window: the row is shown greyed.
- Lock-on warning sound, damage log and the counter window: the choices are saved, but those HUD parts aren't drawn (Abnormal Status Warning works since 2026-12-19) (see the
  table above).
- After End Battle / Quit, the port goes back to the menus without a result. What the
  game records then isn't traced.
- The cursor's breathing highlight and the menu's slide-in: only the fades are drawn.

**Checked:** cloud screenshots of the menu (15 rows on the test save), PAUSE, and a
Slow and a Fast run (the timer at 296.4 s after Slow, against the battle over in Fast).
**Windows:** the owner confirmed the pause, the menu, the speeds and End Battle (2026-11-29).

## Replays

How the game does it (`CReplayCenter`, the battle scene's `+0xd4c80`):

- **It records inputs, not pictures.** Each of the six OKEs has a `CReplayController`
  (constructor `FUN_08b0e48c`), a pad controller over a 36000-byte buffer: 9000
  run-length entries of 4 bytes (the buttons packed in 12 bits, stick x, stick y and a
  6-bit repeat count; record `FUN_08b0e5ac`, play `FUN_08b0e538` / `FUN_08b0e69c`, seek
  `FUN_08b0e50c`). 9000 is 300 s at 30 updates a second.
- `CBattleScene::ControllerSet` gives a manual OKE the real pad wrapped in the recorder
  (`FUN_08b0ecfc` records every update), or in a replay (`CBattleParam +0x6c8`,
  `FUN_0887e454`) a controller fed from the record. Program-driven OKEs run their chips
  again from the same seed (`CBattleParam`, a new one before each battle, `FUN_0887e46c`).
- Once a second it also keeps each OKE's HP x 10, lock-on target, position x 32 and
  facing x 1024 (`SOkeSecondData`, 12 bytes, 300 of them: `FUN_08a5753c`,
  `FUN_08a5780c`, `FUN_08a5799c`, kept each second by `FUN_08a57b04`). The Replay
  Camera editor's timeline and field view use them. `+0x3a0e0` holds the replay
  camera's keys (`SReplayCameraData`).
- **The Replay Menu** (`CBattleSceneMngr +0x70`, a `CTopMenuWnd` made in the scene
  manager's set-up on parts 0xC / 0xD / 0x85): state 2 (the screen after the battle)
  shows the key guide 0xD3 ("Triangle Replay Menu"); triangle opens state 3
  (`FUN_0887d318`): the title 0xDD in colour 4, the menu under it, help 0xE1 + item.
  Its update (`FUN_0887dd8c`): cross closes it (back to state 2), circle on Start
  Replay goes to state 0xB (the replay, with a fade), Save Replay Data to state 4 (the
  file window `CReplayFileWnd`, `+0x270`), Replay Camera to state 5 (the editor
  `CReplayCameraEditWnd`, `+0x268`). Leaving the result screen with unsaved camera
  changes asks first (state 8, see "The camera editor").
- The menu is left out (`+0x288` = 1) when the scene's menu limit word 0 is 0 or a
  Battle Mode block word (`+0x8a410 + 0x45d74`) is 1; what those two are isn't traced.

The port (`src/game/replay.c`, `battle.c`):

- Every battle is recorded: a copy of the setup (`battle_menu_setup()`), each OKE's
  record as the battle loaded it, the seed, and for **every battle step** its length
  and the pad as the manual chips read it (12 bytes a step). The port keeps the step
  length because its battle runs one step per drawn frame at Normal speed (the game's
  updates are a fixed 1/30 s). Only battles that reach the result screen are kept.
- After the battle, on the result screen, triangle opens the Replay Menu. Start
  Replay runs the battle again from the record, at the Battle Speed setting; START,
  SELECT, the camera modes and the OKE switch work as in a battle, and the battle
  menu's End Battle stops the replay. At its end (or when stopped) the result screen
  comes back with the Replay Menu.
- Save Replay Data opens the Save Replay Data screen (`replay_files.c`, below); Replay
  Camera opens the camera editor (below).
- **Port-only limits:** the port's battle isn't the game's yet (see "The audit"), so a
  record only gives the same battle on the same port build. Each record keeps the
  build's name and the log warns when they differ. The log's last replay line says
  whether the replay ended exactly as the battle did (`[replay] ended after N of N
  steps ...: the same as the battle`).
- The `+0x288` rule isn't followed: the menu is always there after a recorded battle
  (Battle Mode and Story Mode).
- The menu sits at the top left under its title band, as the owner's PPSSPP shot
  shows it (`FUN_0887d318`: y = the band's height + 2). Still a guess: the key guide's
  place (bottom left, at (4, 0xFD - 21)).

### The replay camera

How the game does it:

- **The frames.** `SReplayCameraData` (`CReplayCenter +0x3a0e0`) holds 301 words, one
  per battle second. A used word (bit 31) is a camera frame: bits 0-3 the type, 4-15
  three more settings, 16-24 the length in seconds (1-30, `0x08c248c0`), 25-27 the
  filmed OKE. A frame sits in the slot of its first second.
- **The automatic camera.** When a battle ends (`FUN_08a44a18`) a director
  (`FUN_08a51010`) fills the frames from the per-second data: each second scores 15 for
  a hit, 10 for a shot, 20 for melee, +2 with a lock; it starts with a random
  camera, films each OKE's death, fills the rest with 3-5 s frames and random settings.
- **Playback** (`FUN_0886aefc`, the battle camera's Active mode in a replay,
  `CBattleSceneCamera +0x60` set by `FUN_0886a348(1)` when a replay starts): the second
  is `int(battle time) + 1` (0 in the countdown); the frame covering it plays through
  `CReplayCamera` (`+0x1c0`): `FUN_08a4d2c0` takes a new frame, `FUN_08a4d368` starts
  it on the next update, then runs it. Circle, or a second with no frame, plays one of
  Active's 3 s cuts first (`FUN_0886c704` / `FUN_0886c838`). START's pause holds the
  view, and past the record's end the last view stays. Tracking and Manual work as in
  a battle.
- **The five types** (init / update; the numbers are the game's):
  - 0 Circle OKE (`FUN_08a4e8cc` / `FUN_08a4d9c0`): orbits the OKE at 25 degrees a
    second from a start side (`0x08c857f8`: behind-left, right, front, back by the
    OKE's facing); distance closes from 100, backs off from the body's own (20 a
    second) or holds 60, never under the body's distance nor past 150.
  - 1 Fixed Rear (`FUN_08a4eac8` / `FUN_08a4fde0`): behind the OKE (or its turret) at
    the body's distance, moved 6 to the right or left (`0x08c25128`), raised like
    Tracking when the near plane would sink into the ground.
  - 2 Track (`FUN_08a4f404` / `FUN_08a4dcb4`): a fixed point 50 (ground) or 80 (high,
    30 up) from the OKE, lifted clear of the ground (`FUN_08a4d768`), still or moving
    10 a second towards, away or to either side, looking at the OKE.
  - 3 Circle Pair (`FUN_08a4f830` / `FUN_08a50b00`): round the OKE and its nearest
    enemy (`FUN_0886ab0c`, within 1024) at 15 degrees a second, far enough to keep both
    in the picture (`FUN_08a4d5e8`, at least 40 / 60); on the ground the eye stays 2
    over it. With no enemy it becomes a Circle OKE.
  - 4 Circle All (`FUN_08a4fb50` / `FUN_08a4de38`): round the box of a team's (or
    everyone's) standing OKEs, 25 degrees down, at 15 degrees a second.

The port (`replay_camera.c`, `battle_camera.c` "the replay camera"): the frames and
the director as above. A replay always runs the camera modes, also when an OKE was
driven by the player: the game turns the RC view on only outside a replay
(`FUN_0885f7a0` checks `FUN_0887e454`), so the frames film it (fixed 2026-12-06; before,
a replay of a driven battle kept the chase view). The frames play in the Active camera
mode only, as in the game (the camera update checks the replay flag `+0x60` in mode 0
only). Each replay file keeps the per-second data and the frames
(file version 3; version 1 files still load, with no frames). Playback follows the code
above. **Guesses / stand-ins:** the border test (`FUN_08ae6e80`, "outside the play
field") always says no; the per-second facing is the port's heading; the field's
`FUN_0887e560` tilt for the ground lift is taken as written (`-atan2(y, z)`).
**Checked:** `ctest -R battle_camera` (each type films its OKE, the Circle OKE
distance, the cut without a frame, the hold at the end) and a cloud replay of the
Story Mode battle (the log names each frame as it starts). Not compared with PPSSPP;
Windows: not tested.

### The camera editor (Edit Replay Camera)

How the game does it (`CReplayCameraEditWnd`, ctor `FUN_08a4b378`, Create
`FUN_08a4c244`, update `FUN_08a4c59c`, draw `FUN_08a4cdfc`; the Replay Menu's third
item, scene manager state 5):

- The window covers the screen at (0, 0): the title (CReplayCameraEditString 0x5B,
  colour 4), the **timeline** at (2, 0x14) (`FUN_08a456d4`: six OKE rows of 11 x 13
  cells, 42 seconds in view, the HP of each second, shot / hit / melee marks, the
  frames as boxes, the cursor and the preview time), the filmed OKE's **name panel**
  at (2, 0x76), the frame's **settings list** at (4, 0x8E) and the **preview** at
  (0xC4, 0x76) (`CReplayCameraFieldView`), the key guide (part 0xE0) and help.
- Timeline keys (`FUN_08a452c4`): left / right / up / down move the cursor; triangle
  held with the d-pad moves the frame (left / right) or changes its OKE (up / down); L
  shrinks it, R lengthens it (to 30); circle on an empty second adds a frame, on a
  frame opens its settings; square deletes it; cross leaves.
- Settings keys (`FUN_08a43474`): up / down pick a row, left / right change it (the
  type resets the others), triangle picks random settings, L / R change the length,
  circle goes back, cross restores the settings it opened with.
- Changing frames marks the replay unsaved (`DAT_08cd1c58`); saving it clears that.
  Leaving the result screen with unsaved frames asks first (scene state 8,
  CReplayCameraEditString 0x5F "The changes to the Replay Data are not saved. Is this
  OK?", the cursor on No).

- **The preview** (`CReplayCameraFieldView`, draw `FUN_08a555fc`): the battle's stage
  (sky, surroundings, ground) through its own camera in (0xC6, 0x78, 0x116, 0x54),
  played by a `CReplayCamera` over the frame under the cursor from its first second,
  again and again (`FUN_08a55ef8` / `FUN_08a55178`). Its worker (`FUN_08a539f4`) reads
  the OKEs from the per-second data, not the battle. Each standing OKE is a box
  (`rp_oke_friend.gmo` / `rp_oke_enemy.gmo`, sized by body from `0x08c25630`, lowered by
  `0x08c25880`), with its team flag (bs part 9 `bs_mark1`, the team's palette, a black
  shadow 1 down-right) and member number (part 7 `bs_font0`, u from `0x08c25cdc`) 2.5
  over it (`FUN_08a562c4`). Draw order: the preview's frame `rp_frm3` first
  (`FUN_08a56130`), then the stage and the boxes over its inside, then the flags, then
  the glass `rp_3dvw` last (`FUN_08a56228`); with no frame under the cursor only the
  empty frame is drawn.
- The per-second places (`FUN_08861a30`) are world positions (x, height, z) times 32,
  so the preview stands each box where the OKE stood on the stage.
- The settings list is a `CWndList` (`FUN_0893e3b4`): its cursor bar is colour
  0x3f3f3f with the list's breathing alpha (`FUN_0893ed2c` / `FUN_0888f870`).
- The cursor's marker (rp_parts 0x74, 0x4F, 12 x 8) sits 5 left of the blue line
  (`FUN_08a47ce8`: line at +0x10, marker at +0xB), so it is centred on it.

The port (`replay_camera_edit.c`, the stage through `battle_preview_draw` in
`battle.c`) draws and runs all of the above. Fixed 2026-12-06 after the owner's
PPSSPP shots: the frame used to be drawn over the stage (the washed-out, striped
preview), the places were recorded in the port's field units with only the leap as
the height (the preview filmed from outside the map, under the ground; replay file
version 3 has world places, version 2 files still load with the old places), the
marker sat 5 right of the line and the cursor bar didn't breathe. Also fixed: the preview's flags had the teams' colours swapped (the game's field
view gives palette 1, blue, to team slot 1, which is the port's side 0).
**Cam. Height (Circle Pair):** High Altitude films at the body's pitch x 2
(`0x08c2527c`) from at least 60 away; Ground films from 2 over the ground from at least
40 away. The body table's pitch column (`0x08c7911c`, read by `FUN_0886a798`) is 0 in
the EBOOT's data: the game's start-up code at `0x088744b4` stores it (-7 to -12 degrees
by body; the export doesn't show it). The port used to read the zeros, so High Altitude
looked level like Ground; it now runs those stores (`battle_body_cam_pitch`). Checked
against the owner's PPSSPP Ground / High Altitude pair and ctest `battle_replay`. **Not ported:** the frames' slide
animations, a dead OKE's 0.5 s fade (it just goes), the boxes' lighting (drawn
unlit). The places between seconds are eased straight (the worker's easing isn't
read). Checked in cloud screenshots against the
owner's PPSSPP shots 07-09; Windows: not tested.

### Saved replays (Save / Load Replay Data)

How the game does it (`CReplayFileWnd`: ctor `FUN_08a5a660`, Create `FUN_08a5a988`,
open `FUN_08a58dbc`, update `FUN_08a5ad2c`, draw `FUN_08a5b7e0`):

- Replays are files `REPL<n>.CHE` in a **Replay Data folder**, the save folder
  `ULJM05698REPLAY<n>` (`"REPLAY%d"` at `0x08c26758`). The folder number is kept in
  the shared block at `+0x481EC` (`FUN_0889d2c8` / `FUN_0889d2d8`, 0 in a new game).
  The game's file is its `CReplayCenter`, 0x46690 bytes (`FUN_08ab8114` kind 3).
- The window runs the files through `CSaveMngr` type 6 (exec 7 / 8 list, 10 / 11
  load / save). With no folder it opens the **folder window** (`+0xB8`,
  `FUN_08a5c154`, a wheel of up to 10 folders, parts `rp_folder*`), which asks to
  create one; triangle ("Select Folder", string 0x5E) opens the same window.
- Title `CReplayCameraEditString` 0x5C "Save Replay Data" (colour 4) or 0x5D "Load
  Replay Data" (colour 6), pushed on a cleared stack. Help lines are `CSaveMngr`'s
  (table `0x08c88c18`: 0x17 save, 0x18 load, 0x19-0x1C saving / loading / creating /
  deleting, 1 checking).
- Rows (`FUN_08a5b48c`): part 0x82 `rp_dat_win0` at (0, 0x18 + 0x33 x row), 0xCC of
  them in view (four); the text `[%s]` (0x61, the file name) at (+6, +7) in white
  and the date (0x62, `"     %02d:%02d %02d/%02d/%04d"`: hour, minute, day, month,
  year) at (+6, +0x1C) in black (styles `+0xDC` / `+0xFC`: font 0, 8 / 12 / 12, line
  space 4). When saving, "New Data" (0x60) comes after the files. The cursor
  (`FUN_08a5996c`) is part 0x81's corners and edges, 0xFA x 0x2F, its alpha pulsing.
  The scroll bar (part 0x42) at x 0xFC, 0xE4 high (`FUN_08a59464`).
- The row under the cursor shows its two teams at (0x10E, 0xE) and (0x10E, 0x76)
  (`FUN_08a59bc4`: `CTeamCardDrawer` with the layout at `0x08c26690`: name (0x2C,
  0x11), members (0x38, 0x2D), grid (8, 0x2F)), the player's team first in green.
- Key guide (part 0xE0, string 0x59 "Square Delete, Triangle Select Folder") at
  (0x138, 0xCE).

The port (`src/game/replay_files.c`, the replay kind in `savedata.c`):

- The same folders and names; the file holds **the port's own record** (`replay.h`:
  magic `CHEXA-PC REPLAY`, version 1, the build, the setup, the OKE records, the seed
  and the steps), not the game's `CReplayCenter`: a PSP replay file can't be played
  and the port's can't be played on a PSP.
- Save Replay Data (Replay Menu) and Load Replay Data (System Menu > Replay > Play
  Replay) list the folder; New Data saves as the first free `REPL<n>.CHE` (from 1),
  a file asks "Overwrite Replay Data?", square asks "Delete Replay Data?" (cursor on
  No). "Replay Data saved." closes the screen; Load plays the replay at once and the
  System Menu comes back after it.
- With no folder: Save asks the game's "There's no Reply Data folder ... Create
  Replay Data folder?" and makes an empty folder (PARAM.SFO "Replay Data folder" /
  "Replay Data is stored here.", icon `icon0_replay.png`); Load shows "... Cancel
  loading Replay Data." with Close. An empty folder on Load: "There's no Replay Data
  in the Replay Data folder."
- The messages are drawn as the owner's PPSSPP shots show them: `bf_dlg_w` (part
  0xB0) round the text, Yes / No the pictures `bf_dlgb0` / `bf_dlgl0` /
  `bf_dlgb1` / `bf_dlgl1`. **Guesses / stand-ins:** the game's message class isn't
  traced (sizes and button places are measured on the shots); "Close" has no picture
  in the parts, so the port draws a dark button with text; the panels' 0xCC width is
  measured; the Test Program's teams show no name (as PPSSPP), other battles show the
  setup's team label.
- **Not ported:** the PSP-side checks (no memory stick, corrupt folder). The folder
  window and the movie conversions are ported (below).
- The port's sound shim frees a sound bank only after stopping every voice that
  plays from it (`psp_sas_release_data`): a replay that ends a second after "Battle
  Start" crashed the sound thread before.

**Checked:** `ctest -R battle_replay` now sends each record through a file's bytes
(and refuses a cut file and a wrong magic); `ctest -R savedata_roundtrip` makes
`REPLAY3`, saves, lists, reads back and deletes a file. Cloud runs: Story mission 39
with `--battle-result win`, Save Replay Data (create folder, New Data, saved,
overwrite, delete) compared with the owner's PPSSPP shots; Battle Mode System Menu >
Replay > Play Replay played the saved file (`[replay] ended after 60 of 60 steps ...
the same as the battle`) and came back to the System Menu. **Windows:** not tested.

### The folder window (Select Folder)

How the game does it (`CReplayFolderWnd`: Create `FUN_08a5beac`, open `FUN_08a5c154`,
list `FUN_08a5c2e0`, update `FUN_08a5db60`, input `FUN_08a5e2c4`, draw `FUN_08a5edf0`):

- The Replay Data folders (`REPLAY0`..`REPLAY9`, a PSP LIST of `REPLAY<>`) stand on a
  **wheel**: folder i at the angle the table at `0x08c85830` (30 angles, filled by code at
  `0x08a5f3a8`) gives, placed by `FUN_08a5c8d4`: x = 240 + cos x 175, y = 136 + sin x
  54 - 24, scale (sin + 1) x 0.2 + 0.6, drawn back to front. Each is part 0x83
  `rp_folder` (122 x 59) with a shadow strip, its number in part 0x84
  `rp_folder_font`, and its date. The front folder has the cursor: palette 1 (yellow
  outline) pulsing, the others palette 2 at a quarter alpha.
- Left / right turn the wheel (0.1 s, the game's ease `from + (to - from) x (1 + e^-4
  - e^(-4t/T))`); held, it stops at the ends, a fresh press wraps. Circle picks the
  front folder (or "New Folder", which asks "Create a new Replay Data folder?" and
  makes the first free number), cross goes back. The window fades in over 0.2 s; key
  guide at (0x1A0, 0xCE).

The port (`src/game/replay_folders.c`, `savedata_replay_folders_start` /
`savedata_replay_folder_make_start` in `savedata.c`): the same wheel, ease, parts and
keys. Triangle in Save / Load Replay Data opens it; the picked folder becomes the
save's folder number and the file list is read again. When the save's folder is gone
but others exist, the window opens by itself and cross asks "Cancel saving / loading
Replay Data?" (**guess**: when the game does this, `FUN_08a59098`, isn't traced).

### The result screen (after a battle)

How the game does it (`CBattleSceneMngr` mode 2, draw `FUN_08878160`, data
`FUN_0887b06c`): the battle ends in mode 10 (`FUN_0887a9c0`), then mode 2 draws the
result over the background part 0 `bf_back`: three bands (parts 0x77 / 0x78 / 0x79 at
y 0, 0x7E, 0xFC, 31 x 31 stretched to 480), the enemy row (part 0x76 `rs_enemy`) and
your row (0x75 `rs_friend`) with each OKE's card (`FUN_0887cb4c` -> `FUN_088c04f4`), its
HP bar (part 0xC9) and `rs_broken` (0x74) on a destroyed one, the team names and
emblem, "Average durability" (design string 0xEC, grey) and WINNER / LOSER / DRAW
(battle parts 0x17 / 0x16 / 0x15) sliding in. The key guide (0xD3) says triangle =
Replay Menu, circle = go on. With the Replay Menu open (mode 3) the result is dimmed
with black at alpha 0x80 (`FUN_0888ec28`).

The port (`src/game/battle_result.c`, `oke_card_draw_record` in `oke_card.c`): the same
panels from the battle's records. **Stand-ins / not ported:** the port shows its
"WIN / LOSE" banner over the battle for 1 s before the panels (the game's battle-end
pictures in mode 10 aren't traced); the enemy team's emblem isn't drawn; the other
battle kinds' stat lines (Rating, Time) aren't ported. A robot that left the map has the ESCAPE plate (see "Leaving the map").

**Checked:** `ctest -R battle_replay` (`chexa-battle-test --replay`): six arena team
battles recorded with uneven step lengths and a changing pad, then run again from the
record: every step's digest and the results are the same. Cloud run of Story mission
39 (a real 10.5 s battle, then Start Replay): `[replay] ended after 628 of 628 steps,
10.5 s, result 1: the same as the battle`. **Windows:** not tested.

### Movie conversion (Convert to Low / S. / H. Res.)

How the game does it (System Menu > Replay, rows 1-3 of the popup; the battle scene's
`+0x34` holds 2 / 3 / 4 for them):

- A movie library inside the EBOOT writes an **AVI** (`FUN_08b39e5c`: "00dc" video,
  "01wb" sound): 480 x 272 at 29.97 frames a second (30 x 99900 / 100000), the
  pictures JPEG from the PSP's encoder (`FUN_08b744a8`, `FUN_08b74424` with the level
  from `0x08c4db98` = 100 / 20 / 0 for Low / S. / H. Res.), sound 16-bit stereo at
  44100 Hz (`0x08c4dba4` row 2), at most 330 s (`0x14a`), in `ms0:/VIDEO`, up to 999
  files. The name looks like `CHEXA001` .. (`"%s%03d"` beside `"CHEXA"`), not traced
  through.
- Start `FUN_08b37a34` when the replay starts (scene state 5); each frame of the main
  loop `FUN_08b37bcc` -> `FUN_08b3841c` adds the shown frame and 1471 or 1472 sound
  samples (`0x5bf` / `0x5c0` by an accumulator); `FUN_08b37bb8` stops (the battle's
  end, SELECT). The CPU clock goes up while it runs (`FUN_08805d3c(.., 1)`).
- A status picks the closing message: replay message `0x80 + status` (table
  `0x08c8b77c`): 0 done, 1 stopped with SELECT, 2 the media filled, 3-8 couldn't
  start (no space, 999 files, sound, no media, write-protected, other), 9-10 a
  corrupt file. 0x7E asks "Use Display Mode ...?" (Yes hides the HUD in the movie,
  No keeps the battle's own display settings) and 0x7F is the notice ("Press the
  SELECT button to stop ...").

The port (`src/game/replay_movie.c`, `movie_avi.c`, the capture in
`src/platform/audio.c`):

- The rows open Load Replay Data; the replay read asks 0x7E (Yes / No), shows 0x7F
  (Close), then plays at Normal speed into the file. SELECT stops it; the closing
  message shows over the System Menu. **Guess:** the order of the two messages (after
  the file, not before the list) and where the closing message shows: the game's
  flow between the popup and the scene isn't traced.
- Its own baseline JPEG encoder (4:2:0) and AVI writer (an `idx1` index, MJPG video,
  PCM sound). JPEG qualities 60 / 88 / 100 for Low / S. / H. Res.: the PSP encoder's
  levels aren't JPEG qualities, so these are picked to come near the help text's 45
  / 94 / 228 MB a minute on battle pictures (**a guess**).
- The port's loop isn't 30 Hz, so a movie clock adds each update's time and writes a
  frame (the last shown picture) for every 1/29.97 s passed, each with its share of
  the sound. The sound is every channel's output at its menu level, mixed (not the
  master volume or mute), so the file has sound with `--mute` too.
- Files: `CHEXA001.avi` .. in `ms0:/VIDEO` when `--ms` mounts a memory stick folder,
  else in the `VIDEO` folder of the port's data folder (see
  `docs/mod-features/movie-folder.md`). With 999 files: message 0x84.
- Test: `ctest -R movie_avi` (a JPEG and an AVI written and walked);
  cloud: a conversion of a saved replay decodes in ffmpeg with sound.

## Battle camera modes

The battle menu's Camera Mode (display word 0) picks one of three views of
`CBattleSceneCamera` (`CBattleScene +0xd4800`, update `FUN_0886d5f4`). The port's code
is `battle_camera.c`; battle.c fills in the OKEs and the pad and draws from its eye and
angles.

The game updates the camera once a 30 Hz frame, after the bodies. The port's battle
steps every display frame (1/60 s) but the bodies move only on the steps where a 30 Hz
frame passes (since 2026-12-20, see "Script end"), so the camera (every mode, and the
RC view) steps on those frames too and takes the time since its last step
(`camera_due` in battle.c, at most 0.1 s at once); while the battle doesn't step
(paused, before the start, the slow Battle Speeds) it keeps its own 30 Hz frames, so
the camera buttons move it at the same rate paused or not. Buttons held or pressed on
a display frame without a camera step count on the next one. Eased every display frame, it
closed in on a body that stood still between its steps and the player's OKE shook on
screen (Windows, 2026-12-20).

| Mode | Buttons | What it does |
|---|---|---|
| Active (0, `FUN_0886db78`) | d-pad: turn the view up to 60° off the shot; circle: cut now | TV-style cuts, 3 s each (+0 to 2 s when the OKE in it is firing or being hit), never the same shot twice in a row |
| Tracking (1, `FUN_0886e088`) | d-pad: orbit; triangle / circle: closer / further (10-150); square / cross: look point up / down (-100 to 100) | behind the watched OKE at its table distance, looking at its look height over bone 0 |
| Manual (2, `FUN_0886f628`) | d-pad: turn; triangle / circle: forward / back; L / R: slide; square / cross: up / down; left stick: next / previous OKE | a free camera inside ±270 across and 0-200 high |

Active's shots (`FUN_0886b5c8` picks an OKE of the other team that is in action, else
the next one alive, then a type at random):

- 0 orbit (`FUN_08871044`): a random height, angle, distance (10-80) and turn speed,
  closing in over the cut; with an enemy within 100, from behind the enemy.
- 1 behind (`FUN_08871880`): at the body's distance (+0 to 5), turning to look at its
  target.
- 2 fly-by (`FUN_08872840`): starts 60 out, drifts at 16/s, follows the OKE.
- 3 side view (`FUN_08872f50`): the OKE and its target both in the picture; only when
  they are within 120.
- 4 from beyond (`FUN_088739f0`): past the OKE, looking at its target, turning 10°.
- 5 overview (`FUN_08874228`): during the start countdown, a slow orbit over the middle
  of every OKE.

All views ease at 12 per second and are pushed out of the ground (the near plane's four
corners, `FUN_0886a7c8`). Held buttons speed up (to 3.6 a step and 3.2° a step). The
battle menu stops the camera; START's pause stops Active's cuts, but Tracking and Manual
can still be moved. Tracking's zoom, height and angles and Manual's position carry over
to the next OKE and the next battle, as the game's globals do (`DAT_08c79368`,
`DAT_08c7936c`).

**The RC view (an OKE you drive).** While an OKE has the pad (the battle set-up
`FUN_0885f7a0` sets the camera's flag +0x68), `FUN_0886d5f4` runs the RC view instead of
the menu's mode: InitViewRC (`FUN_0886fbf4`) once, then `FUN_0886ffe8` each update. It
looks at bone 0 plus the body's look height (0x08c79118 +0), from the body's distance
(+8), behind the OKE (its negated facing). The look-at point, the orbit angles and the
distance ease at 12 a second. When the OKE has a lock (+0x9f74, `FUN_0883d540`, set
by the Lock On chips) and the locked OKE is in front of it (`FUN_0887e610`, within
±90°), the view also turns, at 3.6 a second, to pitch at the locked OKE's body
(`FUN_0883ff14`, the body matrix; held to ±60°); the eye stays on the orbit. The
near-plane ground test lifts the eye. Port: `battle_camera_rc_update`.

The enemy an Attack picks (+0x9f78, `FUN_0883d550`) is a different field: the battle
menu's camera modes use it, the RC view doesn't. Until 2026-12-07 the port's RC view
turned to that one, so after a far attack at a close enemy (Story mission 1) the view
tipped down until it showed only the floor. Test: `battle_camera` ("RC: no lock").

**Every view is pulled back by the near distance.** The tail of `FUN_0886d5f4` takes
the camera's near distance (5, `FUN_08b086e4`) off the view matrix's z translation for
every mode, which moves the eye 5 units back along its line of sight. The port skipped
this until 2026-12-05, so your OKE looked about a third bigger than in PPSSPP (Moonlight
filled 54 % of the width in the port, 41 % in PPSSPP). Port:
`battle_camera_pull_back`.

**Guesses and left out:**
- The RC view's tilt is the body table's pitch (+4), stored by the game's start-up
  code (`0x088744b4`, -7 to -12 degrees), which matches the ~9° PPSSPP shows. Until
  2026-12-06 the port read 0 from the EBOOT's data and used a 10° stand-in.
- The RC view's 3-second switch-off when no OKE is driven any more isn't ported.
- "In action" (motion scripts 0x22-0x24, upper body 0x2a-0x2e, reactions 0x57-0x60) is
  taken from the port's state: firing, attacking or flinching.
- The fly-by's lift over a hill between the eye and the OKE (`FUN_08860f50`,
  `FUN_0886d118`) samples the ground along the line instead.
- The field of view, near and far planes are the game's: CBattleScene's two
  CCameraPerspective cameras (`+0x6260`, `+0x63b0`) keep the class's own 30° field of
  view (`0x3f05f92d` radians, `FUN_08b08708`; nothing in the battle sets another) and
  get near 5, far 10000 (`FUN_08b086dc` / `FUN_08b086ec`). The port used 55° and 1 / 4000
  until 2026-12-05, which made every map look zoomed out next to PPSSPP.
- The game scales its button steps by dt × 30 in place each update, which only holds at
  its 30 updates a second; the port scales a copy, the same at 30 a second.
- The replay camera isn't ported (replays play with the ordinary camera modes; see "Replays").

**Checked:** `chexa-battle-camera-test` (36 checks, no disc). Cloud screenshots of Story
mission 39: the countdown overview, Active cuts (overview, behind, fly-by, orbit),
Tracking zoomed out and orbited, Manual flown forward and turned. In that mission the
player's OKE (body 31, a low wide body) sits low in the Tracking view: its look point
(bone 0 at 4.3 + 2.0) is above the drawn body. The old chase view had the same, so it
may be the body's skeleton against its mesh rather than the camera. **Not compared with
PPSSPP yet. Not tested on Windows.**

## Knock-down ragdoll (CRagdoll)

When an OKE is knocked down (`FUN_08843ce8`), the game hands its body to a small
rigid-body simulation, `CRagdoll`, kept at `CBattleOke +0x20e0` (code `0x08a37xxx` to
`0x08a3e4xx`). The body is thrown, spins, sinks or hovers, and when it comes to rest
the OKE stands up again with a get-up script. The port is porting it in four parts
(owner's plan, 2026-12-20):

1. Set-up, throw and free flight (`src/game/ragdoll.c`, PR 230).
2. Ground contacts (the corners of the boxes against the land), so every body uses
   it (2026-12-20).
3. Hits on a body that is already down (`FUN_08a38800`) and landing damage (2026-12-20).
4. Contacts with other OKEs (`FUN_08a38ae0`, `FUN_08a39334`).

What parts 1 and 2 port, read from the machine code:

- **Set-up** (`FUN_08a39074`, at the battle's start): one part per skeleton bone,
  each with its parent, its pivot and its PARTS2 turn limits. The first axis whose
  two limits are both 0 is locked: Y (flag 8), else X (0x20), else Z (0x10). The
  BBOX2 boxes give each part its mass (its boxes' share of the card's weight
  `FUN_089edebc`, by volume), its centre of mass and its inertia. The whole body
  gets the inertia of the box round all the boxes.
- **Start** (`FUN_08a3ba3c`, `FUN_08a3b6d4`): the parts take the current pose, and
  the body is placed at the root bone. It is thrown along the knock-back direction
  (`FUN_08842a94`) at 70 (damage 30 or less) to 100 (damage 200 or more), times 1.5
  when a random number & 7 is 0. It spins at 720 degrees a second about a random
  axis (two more random numbers). Before the start, `FUN_08843ce8` draws two random
  numbers for a spin that the start then overwrites. The port draws them too.
- **Mode** (`FUN_08a38c48`): a flyer either hovers (flags 0x38) or falls (0x208: no
  lift) with a 0.5 s timer. A falling flyer switches to hovering when the timer runs
  out, for another 0.5 s. A flyer falls when the hit was over 3 times the body's
  stagger value, or else 1 time in 8 (`FUN_0884d284`).
- **Step** (`FUN_08a3c378`, once a 30 Hz game frame, one sub-step): each part's
  forces, the children's torque passed up to the parent at 0.1, gravity on the whole
  body, and a hovering flyer's lift when it has energy, (altitude + 4 − (y + vy/30)) / 4
  times its weight (at most 372.4 / g). The body moves by Euler's equations in its own
  frame (RK4), speed capped at 300 and spin at 1440 degrees a second, both × 0.98 a
  step. A flyer's tilt is pulled back towards upright, while other bodies with flag
  0x10 have their x/z spin cleared and their tilt capped at 60 degrees. The joints
  are driven by a two-axis Euler drive within their limits (`FUN_08a3d390`).
- **Ground contacts** (`FUN_08a3cbf4`, part 2): each step every part's box corners
  are checked against the ground (`FUN_08a391a8`: under it when the ground's height
  at the corner, `FUN_0885ff0c`, is above it; the ground's up direction from the
  cell triangle's plane, `FUN_08860018`). A corner that moves into the ground gives
  the **whole body** an impulse (`FUN_08a39334`, `CRagdoll::ResolveImpactCol`):
  j = -1.4 vn / (1/m + n . ((Iw^-1 (r x n)) x r)) along the up direction, plus 0.7 j
  of friction against the sliding, applied to the body's velocity and spin at once.
  The part gets m_part / (m dt) x that impulse as a force, with a torque about the arm
  from the corner to the part's place (the game's order, place - corner). A part with
  a corner under the ground loses its gravity, and one under it without an impulse is
  held up by 100000 x depth x dt^2 x its mass (the damping word `0x08c855ec` is 0). A
  body more than 0.1 under is lifted by the rest and counts as sunk (flag 0x80). Any
  impulse sets the contact flag (2) and starts the down timer (flag 8). An impulse
  over 20 per unit of mass marks a hard hit (0x400), and the biggest impulse is kept
  for the landing level (used by part 3).
- **Barricade walls** (`FUN_08865a2c` for a knocked-down body, `+0xb6ac` 2): no plain
  push. For each wall it reaches, its ragdoll is pushed away from bone 0's place moved
  1 out through that wall (`FUN_08a38ae0`: the direction across the ground to the
  body's centre of mass, m x 300 in the next step, push time raised to 2/15 s; the
  first wall's shift is kept for the second), and when its frame's move goes outward
  it bounces off the wall: the ground's impulse (0.4 bounce, 0.7 friction) at bone 0
  with the wall's inward normal (`FUN_08a38a04`). Windows (PR 231, before this):
  PPSSPP kept every downed body's root within 90.6 of the middle of a 180 map; the
  port let them fly out to 176.5. Test: `battle_ragdoll` case 6 (cloud: 88.0 with the
  bounce, 108.1 without it). Not compared with PPSSPP since the change.
- **Hit while down** (part 3, `FUN_08843ce8` when `+0xb6ac` is 2, then `FUN_08a38800`):
  a hit that would knock the body down (any hit on a flyer, a big one on others) pushes
  its ragdoll instead: no new script and no random numbers. The impulse is
  (70 + 30 x f x (1 - w)) x m x 0.5 along the knock-back direction (`FUN_08842a94`),
  f = (damage - 30) / 170 and w = (m - 1800) / 36400 each kept to 0-1, at the hit
  bone's place (the port uses bone 0 for a hit without a box). The body's velocity
  changes by 35-50 and its spin by the arm, the down timer starts again, and the mode
  is set again as a fall (a flyer stops hovering; the timer halves but never drops
  below what is left).
- **Landing damage** (part 3, `FUN_08840998`): after each step the landing level
  (0-5: the biggest corner impulse of the step / mass, 20 to 50 mapped to 1-5) comes
  off the HP as it is (`FUN_0883d7f4`, part -1, in the damage log). PPSSPP (Windows,
  PR 231): about 4-7 HP a fall. Not ported: `FUN_08861d34` (called for any loss of 1
  or more; not read) and `FUN_0883e290` on the landed flag (its reader isn't found).
- **OKE contacts** (part 4, `FUN_08865a2c` -> `FUN_088628f0` when `+0xb6ac` is 2):
  when a box of one OKE overlaps a box of another (the first such pair, the first
  OKE's box outer), the contact point is that box's centre. With d = the first OKE's
  point (`+0x70`) minus the second's and dv = their velocities' difference (a downed
  body's is its ragdoll's, `+0xb6e0`), each side runs with (d, dv) and (−d, −dv). A
  body that is down gets no plain push: its ragdoll is pushed away from the other
  OKE's point (`FUN_08a38ae0` with 1, as at the walls), and when d and dv point
  against each other it takes the ground's impulse (0.4 bounce, 0.7 friction) at the
  contact point against a surface facing d in 3D (−dv when d is 0; `FUN_08a38a04`).
  A standing OKE keeps its push of 500 away from the body. Test: `battle_ragdoll`
  case 9. Not compared with PPSSPP.
- **Scenery contacts** (`FUN_08865a2c`, the downed branch; ported 2026-12-20): for
  each box of a standing object near the body, each of the body's hit boxes is
  tested by its eight corners in the object box's frame (`FUN_08b0b3a4`). The first
  corner inside picks the box face nearest it among the faces the hit box moved
  towards this step (the model box's centre minus the ragdoll's box centre from
  before the step, `+0x4b40`; `FUN_08b0b24c`), and the ragdoll takes the ground's
  impulse at the hit box's centre against that face's outward normal (`FUN_08a38a04`;
  normals table `0x08c8d0a0`), unless the ragdoll's box centre was already inside.
  When any corner was inside, the ragdoll is also pushed away from the object box's
  centre (`FUN_08a38ae0` with 0: only while 2/15 s or more of push time is left).
  Test: `battle_ragdoll` case 10 (a block 22 ahead of the throw: the centre of mass
  stays in front of it; 21 past its face with no block). Not compared with PPSSPP.
- **Rest for ground bodies**: checked only while sunk (flag 0x80); it rests when its
  speed is under 12 and its spin under 1.2, or when 0.5 s have passed since the first
  contact. It faces the way its back or front points and stands up with 0x5f (face
  down) or 0x60 (face up); move type 3 bodies (except body 0x24) are kept upright
  (tilt at most 60 degrees) and always use 0x60. The OKE is put on the ground when it
  stands up (`FUN_08840018`).
- **Rest** (`FUN_08a396d4`): a flyer comes to rest when its timer runs out; it then
  faces the way its body points (a yaw only) and stands up with script 0x60. On the
  next frame (`FUN_0883e8a8`) the OKE takes the ragdoll's velocity, no spin, that
  facing, and starts the get-up script.
- **Under the floor while getting up:** the ragdoll's pose has no root offset
  (`FUN_08a39044`) and `FUN_0883e8a8` puts a body that doesn't fly at the ground's height,
  so its root bone starts the get-up script on the floor and what hangs below it is under
  the floor until the script lifts it. It shows on body 33 (Nidhogg): the tail is up to 12
  units under for about 0.15 s (cloud, a forced knock-down). Read from the code, not
  compared with PPSSPP.

How the port does it: `battle_sim.c` `rag_begin` / `rag_frame` / `rag_end`. While the
ragdoll runs, the OKE's place, height, velocity and pose come from it each frame
(heading 180, so the body frame is the world frame), and the OKE counts as down.

Unverified points:

- The root bone's place: the port puts the pose's root offset into the root part's
  place at the start, and draws the root bone at the ragdoll's place. The game's
  draw of a downed body was not traced.
- After a flyer stands up, its height is the root bone's height over the ground at
  rest. The game's height after standing up was not traced, and the flight then
  brings the flyer back to its altitude.
- The random numbers are the port's own generator, not the game's, so which hits
  throw farther or fall can't match PPSSPP hit by hit.
- **Battle seed** (2026-12-20): every flow that starts a battle gives it a new seed
  from the clock (`FUN_08b04698` -> CBattleParam `+0x6d0`, `FUN_0887e46c`), and the
  battle seeds its random numbers with it (`DAT_08ccd830`, `FUN_0885ecd4`). Before
  this the port took a seed made from the enemy leader's name and the map, so every
  battle with the same opponent and map rolled the same dice. Windows (PR 232): the
  port's one-hit flyer falls were the heavier fall (1.0 s, 31 frames) in 12 of 16,
  the same throw repeating, where PPSSPP's were 15 frames in 3 of 4 (1 in 8 expected). The timer
  code itself matches the game (`FUN_08a38c48`, `FUN_08a38800`, the rest test in
  `FUN_08a3c378`, the 1-in-8 pick in `FUN_0884d284`; body 25's stagger value is 20).
  The port now draws a new seed in `resolve_stage` (`battle_menu.c`) and keeps it in
  the setup, so a restart, a replay and a network battle's other PCs roll the same
  numbers (the game's restart wasn't traced). Not compared with PPSSPP since.
- Off the map's edge the port's ground keeps the edge height where the game's is 0.
- The port's older ground-slope helper (`ground_normal` in `battle_sim.c`, used by
  mines and bullets) is a finite-difference stand-in; the ragdoll uses the exact
  triangle normal (`terrain_normal`).

Test: `battle_ragdoll` (every body's set-up, the throw speeds, a hovering flyer down
for 0.5 s and a falling one for 1 s, a battle knock-down twice, a ground body, and
every body knocked down on flat ground: all 37 rest and stand up within 0.57-1.03 s,
thrown 36-77 units, none sinks). Windows (PR 230): a flyer's first falls matched
PPSSPP (16 vs 15 frames down, thrown 32.8 vs 32.8; falling 31 vs 30 frames, 56.0 vs
54.6). **The ground contacts (part 2) are not tested on Windows and not compared with
PPSSPP.**

Low gravity (map 07, gravity 19.6), Windows 2026-12-20, port at main after PR 237
against PPSSPP 1.20.4, same knock-down test on stage 7: long floats are the game's
own behaviour, not a port fault. PPSSPP's longest downs were 198 and 151 frames, the
port's longest 144. The median time down was 31 frames in PPSSPP and 43 in the port
(not traced). The wall bounce first looked weaker in the port (0.52 / 0.37); see
"Wall bounce measured" below: it was the read point, and read at the same point
stage 7 matches (body 1 0.49 / 0.51, body 11 0.53 / 0.53, body 31 0.49 / 0.48). The
hits differ run to run (own random numbers, different OKEs), so this compares
behaviour, not single falls.

Wall bounce measured (Windows 2026-12-20, port main bc59a2e, PPSSPP 1.20.4, stage 2
map 180 with barricade, bodies thrown into a wall): the port first seemed to keep
only about 0.32-0.37 of the speed into the wall where PPSSPP kept 0.47-0.52. A
frame-by-frame PPSSPP memory dump of 13 hits showed the game's numbers were read at
the start of Collision (`FUN_08865a2c`), after the next ragdoll step, which already
holds one frame of the wall push (300 per unit of mass, push time 0.1667); the
port's were read right after the bounce, before that push (the push flag showed the
one-frame shift on every hit). Read one frame later, the port's medians are (PPSSPP
/ port): body 1 0.51 / 0.48, 11 0.53 / 0.51, 15 0.30 / 0.26, 17 (hovering) 0.18 /
0.25, 22 0.49 / 0.45, 31 0.48 / 0.44, 36 0.51 / 0.47 (4-15 hits per body). The game's
wall code (`FUN_08865a2c` downed branch, `FUN_08a38ae0`, `FUN_08a38a04`,
`FUN_08a39334`) was compared step by step with the port and matches; the arm from
bone 0 to the centre of mass matches too (body 1 about 0.5, body 17 about 1.8). Left,
not traced: walkers about 0.03-0.05 lower and body 17 about 0.07 higher (small sets);
PPSSPP's push lasted 1-4 frames after a body 1 hit and 2-15 for body 17, the port's
push length wasn't logged on Windows.

Time down of a walker, body 11 (Windows 2026-12-20, stage 2, map 180, PPSSPP memory
read once a 30 Hz frame): a first small set made PPSSPP look like 17-21 frames every
time against the port's 18-41. A larger set (33 PPSSPP falls) shows the same spread
in the game: 16-25 frames mostly, then 31, 47, 48, 48. A walker can only stand up
while sunk (flag 0x80, a corner more than 0.1 under the ground, `FUN_08a3cbf4`); in
PPSSPP every fall that was sunk when the down time reached 0.5 s stood up within
16-21 frames, and every longer fall was not sunk then (also without a wall). The
port (20 falls, main bc59a2e): 17-27 frames, one 47, sunk at 0.5 s in about half
(PPSSPP 12 of 33). Matching behaviour, no change; the settle code
(`FUN_08a3c378`, `FUN_08a38c48`) matches the port.
