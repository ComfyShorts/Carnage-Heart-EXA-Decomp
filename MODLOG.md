# MODLOG

Each change gets an entry in the format of `MODLOG-template.md`, newest first.

The **Branch and commit** line of each entry shows the state when the entry was
written, so many say "not merged" for work that was merged later. The merged pull
requests on GitHub are the record of what reached `main`.

## 2026-12-31: The other cursors fade as in the game

- **Date:** 2026-12-31
- **Branch and commit:** `claude/project-thread-s2fc7q-cursor-glow` (not merged)
- **What changed:** every other cursor now fades with the game's timing (0.6 seconds a round, down to 70 percent) instead of the port's own 1.2 seconds and 30 percent. A question's
  Yes / No / OK button, the frames round OKE cards, teams, match cards and rooms, the dark bars in parts lists, the Shop, Sound Levels and the small popups. Most are steady while a question is open over them.
  Reading the code also showed some wrong shapes, now fixed: the colour windows (Main Color, Accent Color, the emblem palette) and Public / Private have a dark bar with white text instead of a green frame; the emblem
  editor's chosen tool grows a little and fades, without a frame; the frame on an emblem's place is the other picture; marked cells in Notes keep still and have the game's colours.
  The boxes on the emblem canvas (the cursor and a range) no longer fade: they are thin steady lines that turn the colours under them round, so they show on any picture; the palette's box is a pixel lower at its top
  and thinner. The cell under the cursor and a shape being drawn show the chosen colour as see-through as it is.
- **Why:** listed under "Still wrong" in the entry below, measured in PPSSPP on the title question's No.
- **Real or guess or not tested:** read from the export (`FUN_088b4e84`, `FUN_088b4284`, `FUN_088c1328`, `FUN_08a6e844`, `FUN_08a704dc`, `FUN_0893ed2c`, `FUN_088d02cc`, `FUN_088d0da0`, `FUN_088a1e14`, `FUN_08a6d6a0`,
  `FUN_0891ce30`, `FUN_088aef1c`, `FUN_08abfac0` and more in `docs/screens.md`). Looked at in cloud pictures: the title question, Sound Levels, colour window, Public / Private, emblem tools, Notes keyboard, parts and Shop lists,
  card, team and match card lists, popups. Not looked at: Network Play and wireless frames, lesson list, replay lists and camera, the script's page mark. Windows (`29d0fcd`): 80 of 80 battle tests,
  title, F1 and a 3v3 through the results screens. PPSSPP beside it: every fading cursor looked at takes the same 36 frames a round, and the grey levels agree (the questions, Notes key, Barricade popup). It also showed the
  port's emblem canvas box was wrong (a fading white square), fixed after that from `FUN_088c8d54`. The fix on Windows (`ee7ad3c`): 80 of 80 battle tests, and beside PPSSPP the same thin steady box for the cursor, a range and the palette (the software renderer draws a corner a pixel differently). The inverted colour over a coloured picture is compared by the code only: PPSSPP's emblem was black there. The dark bars measured up to 10 grey levels darker in
  the port: that is not the fade but the port keeping the PSP's 16-bit colours (63 becomes 57, 241 becomes 247) where PPSSPP draws in 32-bit. Sound Levels: same timing, levels not comparable. The lesson list was skipped.
  In the cloud the four tests fail that always fail there (`io_disc`, `story_steps`, `music_decode`, `movie_skip`), the others pass.
- **Dead ends:** none.
- **Still wrong:** the league chart's cell for the match being played (`FUN_08932128`) isn't ported from this reading. The Energy / Output slider window has a cursor bar in the game (`FUN_08adf22c`) that the port doesn't draw. PPSSPP's Main Color window shows a "Select Randomly" key hint that the port lacks (the key works).
- **How to test:** `ctest --test-dir build/pc-m32 -R "cursor_breath|gu_render"`
- **Docs updated:** `docs/screens.md`, `docs/DESIGN.md`

## 2026-12-31: The chosen menu row slowly gets lighter and darker

- **Date:** 2026-12-31
- **Branch and commit:** `claude/project-thread-s2fc7q-menu-glow` (not merged)
- **What changed:** in every menu with the dark chosen button (Battle, Test Program, OKE Configuration, Shop, System and so on) the dark picture and its text now fade between full and
  70 percent and back, once every 0.6 seconds, while the menu has the keys. Under a popup, question or list it stays fully dark, and starts from the beginning when the keys come back.
  The Battle Mode and Story Mode hub and the title screen's menu faded too slowly (1.2 seconds) and too far (to 30 percent); they now use the game's numbers. The hub's chosen button also
  stays chosen while a window is over it.
- **Why:** listed under "Still wrong" in the entry below, seen in PPSSPP's top menus.
- **Real or guess or not tested:** read from the export (`FUN_08896aec`, `FUN_08897248`, `FUN_0888f870`, `FUN_0888fc48`, `FUN_08898d30`, `FUN_08899078`, `FUN_088d7c54`, `FUN_088d7efc`). Pictures in the cloud show
  the change in nine menus and a steady row under the Barricade popup. Windows (`54e0d15`): 80 of 80 battle tests, the title, hub, Test Program, OKE Configuration and System
  menus, and a 3v3 through the results screens. PPSSPP beside it: the hub, OKE Configuration, title and Map menus take the same 36 frames a round and look as dark and as light; the row under the Barricade popup and under the title question stays still in both. The Network Play lobby and Recruit Member menus look right too; the team room's is not looked at.
- **Dead ends:** none.
- **Still wrong:** other cursors (the frames around cards and list rows, the Yes / No buttons) still use the old 1.2 second fade (measured in PPSSPP on the title question's No: 0.6 seconds and less deep); each needs its own check. The white popups (Edit Chips,
  Software Setup, the Network Play lobby) are not checked against the game's popup sizes.
- **How to test:** `ctest --test-dir build/pc-m32 -R cursor_breath`
- **Docs updated:** `docs/screens.md`, `docs/DESIGN.md`

## 2026-12-31: The Test Program asks how long a robot may stay off the map

- **Date:** 2026-12-31
- **Branch and commit:** `claude/project-thread-s2fc7q-offmap-window` (not merged)
- **What changed:** setting Barricade to "No Barricade" in the Test Program opens the game's small window for the seconds (1 to 10) a robot may stay off the map. Test Time opens its
  own window (30 to 300 seconds, in tens) instead of changing with left and right on the menu. Matchmaking's two number windows now work and look as in the game: up and down
  only, tens for Match Time, round at the ends, and the off-map time starts at 5 seconds when there was a barricade before. The grey popups of the Battle menus were 1 pixel too low and
  5 pixels too short, with the text 2 pixels too far right; fixed.
  The first Windows test (`e39ed05`: 80 of 80 battle tests) beside PPSSPP then showed more, all fixed: the Test Program also starts at 5 seconds; the button hint
  "Input Off-Map Time Limit"; the chosen menu row stays dark while a popup is open; the menus' text was 3 pixels too low (every menu); the ENEMY card's bar is red all the way;
  Enemy / Friend opens on Enemy with no row marked.
- **Why:** the window was missing (listed under "Still wrong" in the entry below), and Matchmaking's keys and layout were marked as guesses.
- **Real or guess or not tested:** read from the export (`FUN_0882a0a0`, `FUN_08826238`, `FUN_0882a328`, `FUN_08826350`, `FUN_089e2590`, `FUN_089e2b14`, `FUN_0894f0ec`,
  `FUN_08a6fce8`, `FUN_0895ef4c`). Matchmaking's off-map window laid over the owner's PPSSPP shot: every edge within half a PSP pixel. The Test Program's windows and menus were
  laid beside PPSSPP's and look the same after the fixes. In the cloud: a battle with the limit at 3 seconds takes the robot out about 2 seconds later than with 1; two copies in Network Play show the same windows; the
  four tests fail that always fail there (`io_disc`, `story_steps`, `music_decode`, `movie_skip`), the others pass. Windows (`8556728`): 80 of 80 battle tests,
  the windows, popups and six top menus, and a 3v3 through the results screens; OKE Configuration's menu text and the two Select Team lists look the same as PPSSPP's.
- **Dead ends:** I first read the Test Program's start number as "keeps the save's"; PPSSPP showed 5, and `FUN_08829e58` sets it when the popup opens.
- **Still wrong:** in PPSSPP the chosen menu row slowly gets lighter and darker while the menu has the keys; in the port it stays dark. The white popups (Edit Chips, Software Setup, the Network Play lobby) are not checked against the game's popup sizes.
- **How to test:** `ctest --test-dir build/pc-m32 -R value_window`
- **Docs updated:** `docs/screens.md`, `docs/battle.md`, `docs/matchmaking.md`, `docs/DESIGN.md`

## 2026-12-31: Robots that leave the map are out of the battle (ESCAPE)

- **Date:** 2026-12-31
- **Branch and commit:** `claude/project-thread-s2fc7q-map-edge` (not merged)
- **What changed:** on a map without a barricade robots can walk off the battlefield. After more than 1 second outside (or the limit set for the
  battle) a robot is out of the battle, its team may lose by it, and its results card shows ESCAPE. Before, an invisible stop held robots at the edge. The average
  durability that decides a battle counts only robots still in play. Matchmaking asks for the time limit only when the barricade is Off.
- **Why:** PPSSPP recordings of robots walking off the map.
- **Real or guess or not tested:** read from the export (`FUN_0884fa9c`, `FUN_08851d30`, `FUN_08874ec0`, `FUN_0890dfa8`, `FUN_088c04f4`). PPSSPP, eight battles twice each: out of
  play on the same frame in all eight, place equal to 0.03 until then; results card and screen laid side by side for one. A team of three with one robot
  leaving looks right in the cloud and on Windows, not compared with PPSSPP. In the cloud the four tests fail that always fail there, the others pass. Windows (`5311112`): 80 of 80 battle
  tests, lockstep, both kinds of ESCAPE battle and a 3v3 through the results screens. A red line across the screen just after the escape, seen in that test, is fixed since (the radar's border
  line left its window). Windows retest (`2f6e6b0`): 80 of 80, no line in 68 pictures of two battles, a 3v3 won.
- **Also checked:** the smoke when a rolling mine lands after a jump is the same as in PPSSPP (199 of 199 landings), nothing to change.
- **Dead ends:** none
- **Still wrong:** the Test Program's number window for the limit isn't ported (the save's value or 1 second is used). Old replays in which a robot reached the edge may
  play differently, and both PCs in Network Play need the same version.
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_escape`
- **Docs updated:** `docs/battle.md`, `docs/battle-coverage.md`, `docs/screens.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-31: The rolling mine jumps one frame earlier

- **Date:** 2026-12-31
- **Branch and commit:** `claude/project-thread-s2fc7q-mine-turn` (not merged)
- **What changed:** the rolling mine (weapon 50) jumps at a robot on the frame its move brings it within 12 units, not one frame later. Its push
  aims from the new place too. A mine that lands after a jump or a pop-up makes a puff of smoke.
- **Why:** the Windows comparison showed one mine that parted from PPSSPP where PPSSPP's two runs agree.
- **Real or guess or not tested:** read from the export (`FUN_088167a8`). PPSSPP: the first jump comes on the same frame in 15 of 16 rollers, in none
  before. The landing smoke isn't compared with PPSSPP. In the cloud the four tests fail that always fail there, the others pass. Windows (`c6d57eb`): 79 of 79 battle
  tests, lockstep, a 1v1 with that mine and a 3v3 through the results screens.
- **Dead ends:** the first comparison took the difference for PPSSPP's own randomness, as the jump's speed is random
- **Still wrong:** nothing known
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_mine_turn`
- **Docs updated:** `docs/battle.md`

## 2026-12-31: Leaning tanks aim right, and the ground goes on outside the field

- **Date:** 2026-12-31
- **Branch and commit:** `claude/project-thread-s2fc7q-mine-turn` (not merged)
- **What changed:** a tank on a slope raises its gun to the right height when the target is to its side. The ground outside the field
  has the heights of the map's `_distant.dlg` file; before, the field's edge was carried on for ever. The camera and the outermost ring of the
  field use those heights too. Bullets still meet the field's own land only.
- **Why:** the PPSSPP recordings of the mines showed the third mine of a battle leaving in another direction than in the port.
- **Real or guess or not tested:** read from the export (`FUN_0887f078`, `FUN_08b53338`; `FUN_0885ff0c`, `FUN_08860018`, `FUN_08ae6e28`,
  `FUN_088c2d60`, `FUN_088c2bd4`, `FUN_08aa4dd0`, `FUN_08862ce4`). PPSSPP, six battles twice each: the first four mines of every battle now fly, land and stand the same, to
  0.001; later ones have random spread in PPSSPP too. Seven older shot recordings still agree. In the cloud the four tests fail that always fail there, the others pass. Windows (`9682885`): 79 of 79
  battle tests, lockstep, a 1v1 and a 3v3 through the results screens. Old replays with tanks on slopes may not repeat, and both PCs in Network Play need the same version.
- **Dead ends:** height 0 everywhere outside the field made stage 10 right but not stage 20
- **Still wrong:** nothing known. Robots on the field's outermost ring weren't compared with PPSSPP.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_lean_aim|battle_land_round"`
- **Docs updated:** `docs/battle.md`, `docs/DESIGN.md`

## 2026-12-30: Mines that turn

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-mine-turn` (not merged)
- **What changed:** ground mines turn: a thrown one flies unturned, a landed one stands on the slope, a rolling or kicked
  one rolls. They sit on the ground with their lowest point instead of their model's zero point, the roller's push follows the slope, and
  the box used for hits turns with the mine.
- **Why:** the port never turned a mine, so the box used for hits always faced the same way, and the rolling mine sat half in the ground.
- **Real or guess or not tested:** read from the export (`FUN_088167a8`, `FUN_08815948`, `FUN_088156c8`,
  `FUN_08815d7c`, `FUN_08865a2c`). PPSSPP (six battles, twice each): equal, see the entry above and `docs/battle.md`. Windows (`2854d65`): 77 of 77
  battle tests and lockstep; 1v1, 3v3 and pictures not tested. In the cloud the four tests fail that
  always fail there, the others pass. Old replays with mines may not repeat, and both PCs in Network Play need the same
  version.
- **Dead ends:** the older PPSSPP recordings hold no ground mine's place or turn, so they can't check this
- **Still wrong:** the launch smoke of a mine that lands within its first 0.15 s keeps half size (a little larger in the game)
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_mine_turn`
- **Docs updated:** `docs/battle.md`, `docs/battle-coverage.md`, `docs/DESIGN.md`

## 2026-12-30: The first footstep of a movement is silent

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-footstep` (not merged)
- **What changed:** a robot's first footfall after it starts a new movement (a walk, a turn, a step back after a hit)
  makes no sound.
- **Why:** after a hit the port played two footsteps where PPSSPP has only the second.
- **Real or guess or not tested:** read from the export (`FUN_08849334`, which every new body script runs, and the
  constructor). PPSSPP recordings: the sounds of six battles of 16 s are equal, on the same frames (two more are with flyers, which have no footsteps; in one of the six the random
  numbers move one weapon sound), and a walker's 30 s have 105 footsteps in both (before: 107). Only sounds change. In the cloud the four
  tests fail that always fail there, the others pass. Windows (`8902cf7`): 76 of 76 battle tests,
  lockstep, a 1v1 and a 3v3 through the results screens; the walker's 30 s have 105 footsteps there too. Nobody has listened to it.
- **Dead ends:** the first guess was wrong flags at the start of the battle; they are set at every new movement
- **Still wrong:** nothing known
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_body_sounds`
- **Docs updated:** `docs/battle.md`

## 2026-12-30: Effects, swings and falls on slopes

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-slope-falls` (not merged)
- **What changed:** effects at a robot sit at the right height on slopes. A swing no longer hits a robot that stands far
  above or below. The bump sound comes one frame later. A robot that is knocked down no longer stands upright and turned for one
  frame.
- **Why:** the arena wall's effect (first taken for weapon 39's) was 0.3 lower than in PPSSPP, and tanks knocked down on a
  slope had not been compared.
- **Real or guess or not tested:** PPSSPP: the wall's three effects and the bump sound are equal. Ten falls of five tanks
  on slopes are equal to 0.001 from the hit to 1 s after standing up and on to the end, once the recording's random
  start is put in. The swings' rule is read from the export (`FUN_08865a2c`), not compared on a slope. In the cloud
  the four tests fail that always fail there, the others pass. Windows (`cfe4c70`): 76 of 76 battle
  tests, lockstep, a 1v1 and a 3v3 to the end; pictures of every frame of two falls and a melee fight on slopes look
  right. Old replays may not repeat, and both PCs in Network Play need the same version.
- **Dead ends:** none
- **Still wrong:** when a hit makes a robot step back, the port plays two footsteps where PPSSPP has only the second,
  cause not found
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_world_heights|battle_ragdoll"`
- **Docs updated:** `docs/battle.md`, `docs/DESIGN.md`

## 2026-12-30: Tanks lean with the ground, flyers can't stand on it

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-tank-tilt` (not merged)
- **What changed:** a tank on a slope leans with the ground, and its boxes, guns, sight and driving go with
  it. A flyer that comes down on the ground loses 80 hit points a frame, as on stages of heavy gravity.
- **Why:** PPSSPP recordings for PR 294: a tank's shots hit a rock there and the enemy in the port.
- **Real or guess or not tested:** read from the export (`FUN_0884df08`, `FUN_08840130`, `FUN_0887f530`,
  `FUN_0883b3e8`). PPSSPP: shots of six standing tanks equal to 0.01 until random spread starts, the flyer equal in
  every frame until it is destroyed. Five driving tanks
  equal to 0.01 for 16 s. In the cloud the known tests fail that always fail
  there, the others pass. Windows (`6b3d0aa`): 75 of 75 battle tests, a 1v1 and a 3v3 to the end.
  A 3v3 against three flyers on heavy gravity (map 10) now ends in 4 s: one flyer there equals PPSSPP frame by
  frame, the 3v3 itself was not run in PPSSPP. Old replays with tanks may not repeat, and both PCs in Network Play
  need the same version.
- **Dead ends:** the first version took the feet of the last frame's pose and turned after the spin (0.04 off, a wall
  hit one frame late). Taking the turn's angle from its cosine as the game does was no closer.
- **Still wrong:** one hit effect of weapon 39 is 0.3 lower than in PPSSPP, cause not found
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_tank_tilt|battle_flyer_ground"`
- **Docs updated:** `docs/battle.md`, `docs/DESIGN.md`

## 2026-12-30: Bullets, mines and flying pieces meet rocks and buildings as in the game

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-scenery-shots` (not merged)
- **What changed:** a bullet's way in a frame is one straight line, and the nearest robot, rock or piece of
  land on it stops it. A mine is as large as its model. A flying piece is tested against a robot or an object
  only when their outline boxes meet.
- **Why:** the port looked at a bullet only every half unit, took a mine for a small ball and had no
  outline check for flying pieces. Some bullets passed rocks that the game's rule lets them hit.
- **Real or guess or not tested:** read from the export (`FUN_08865a2c`, `FUN_088125e0`, `FUN_08b0c69c`,
  `FUN_08816014`, `FUN_088f0208`). In the cloud the four tests fail that always fail there, the others
  pass. Windows (e313a80): 73 battle tests, lockstep, a 1v1 and a 3v3 pass. PPSSPP: bullets hit rocks on
  the port's frames in five battles (stage 7 in one run of two); in a sixth the tank's tilt moves the shot, see
  below. Old replays may not repeat, and both PCs in Network Play need the same version.
- **Dead ends:** the older weapon recordings can't judge this: their arena is flat and has no rocks in the way.
  One of the new ones (stage 13) can't either: the trial battle left out the stage's heavy gravity
- **Still wrong:** a mine's turning isn't ported, so its box is never turned. Flying pieces against scenery
  aren't compared with PPSSPP, and the mine's new size isn't proven by the recordings. Two older gaps found
  on the way: tanks don't tilt with the ground, and a flyer standing on the ground doesn't lose 80 hit
  points a frame (`docs/battle.md`)
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_scenery_shots`
- **Docs updated:** `docs/battle.md`, `docs/battle-coverage.md`

## 2026-12-30: Robots walk and hover on slopes as in the game

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-rock-contact` (not merged)
- **What changed:** a step downhill follows the ground, feet are measured from the ground under the
  place after the glide, and hovering robots slide down slopes.
- **Why:** nine PPSSPP recordings of robots walking into rocks and buildings left the port's paths on rough land.
- **Real or guess or not tested:** read from the export (`FUN_0884f434`, `FUN_0884df08`). PPSSPP: eight
  battles equal to about 0.04 until the robots touch each other, all touches of scenery on the same frames.
  Three more battles with hovering robots: equal to 0.01 until the first touch. In the cloud the four
  tests fail that always fail there, the others pass. Windows (e10ba5b): 72 battle tests, lockstep, a 1v1
  and a 3v3 pass; rocks and slopes on stage 18 look right by eye. Old replays may not repeat, and both PCs in
  Network Play need the same version.
- **Dead ends:** none
- **Still wrong:** a robot wedged against a building splits from PPSSPP after about 10 s (probably
  rounding, not proven)
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_slope_walk`
- **Docs updated:** `docs/battle.md`

## 2026-12-30: Robots touch rocks and buildings only when their outlines meet

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-rock-contact` (not merged)
- **What changed:** a robot, or its swing, is tested against a rock's or building's boxes only when its
  outline box meets the box round the object's whole model, as the game does for robots since PR 291.
- **Why:** the game skips those touches, the port counted them.
- **Real or guess or not tested:** read from the export (`FUN_08862edc`, `FUN_08b0cd68`). In the cloud
  the four tests fail that always fail there, the others pass. PPSSPP: the first touch is on the port's
  frame in nine battles of nine. Windows (e10ba5b): passes, see the entry above. Old replays may not repeat, and both PCs in Network Play need the same version.
- **Dead ends:** none
- **Still wrong:** flying pieces, and bullets and mines against scenery, don't have this first check yet
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_scenery_outline`
- **Docs updated:** `docs/battle.md`

## 2026-12-30: Mines throw robots backwards, robots push each other on the game's frames

- **Date:** 2026-12-30
- **Branch and commit:** `claude/project-thread-s2fc7q-hit-search` (not merged)
- **What changed:** a mine's blast throws a robot backwards, away from where it faces. The box test
  for touching robots, mines, scenery and flying pieces has the original's two slips: both boxes are
  tested turned the other way round, and several boxes on one bone share the first one's place.
- **Why:** comparing swings, bullets and mines with PPSSPP (all eight battles agree with the
  outline box check of 2026-12-29) showed robots drifting apart after a push or a mine.
- **Real or guess or not tested:** read from the export (`FUN_08865a2c`, `FUN_08b0bec4`). PPSSPP:
  two mine battles now equal to 0.01 until the end; the touches of robots are on the same frames until
  the game's own chance sets in. Robots and flying pieces against scenery: not compared with PPSSPP.
  Cloud: only the four tests fail that always fail there. Cloud, 34 bodies walking into
  a turned rock from 6 sides (204 runs): none gets stuck more often than before; in 11 runs the
  body's middle gets up to 1.1 units into the rock, before in none. Windows (6c1cf90): 70 battle
  tests, lockstep, a 1v1 and a 3v3 pass, about as fast; the mine throws its target back. Rocks and
  buildings weren't met there. Old replays may not
  repeat, and both PCs in Network Play need the same version.
- **Dead ends:** the drift after a touch was first put down to chance alone (2026-12-29).
- **Still wrong:** nothing known here
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_box_slips`
- **Docs updated:** `docs/battle.md`

## 2026-12-29: Robots, bullets and mines touch only when their outline boxes meet

- **Date:** 2026-12-29
- **Branch and commit:** `claude/project-thread-s2fc7q-pair-search` (not merged)
- **What changed:** before the hit boxes are tested, the two outline boxes must meet, as in the
  game: for two robots, melee swings, bullets and mines. Two robots on ground of different height
  are compared at their true heights. A team's own mine is kicked on the outline boxes alone.
- **Why:** the game's outline box of a wide robot at an angle is a little too narrow (a slip in
  the original), so the game misses some touches that the port counted.
- **Real or guess or not tested:** read from the export (`FUN_08b0cd68`, `FUN_08b0c8bc`,
  `FUN_0883f9a0`). PPSSPP, three battles twice each: the first touch is on the same frame, 5.033 s
  for body 14 against 24 (4.867 s before), and it never pushes robots whose outline boxes are
  apart. Swings, bullets, mines and different heights: not compared with PPSSPP. Cloud: only the
  four tests fail that always fail there; 58 of 59 weapon runs are unchanged, 55 differs slightly.
  Windows (99391dc): 69 battle tests, lockstep, a 1v1 and two 3v3 runs pass, no slower. The time
  of the first touch wasn't measured there; pictures of body 14 against 24 show no obvious
  sinking. Melee and mine battles weren't played there. Old replays may not repeat, and both PCs in Network Play need the same
  version.
- **Dead ends:** none
- **Still wrong:** the same first check for flying fragments and scenery isn't ported (the port
  doesn't have their bounds). Later touches can't be compared one by one: PPSSPP's own two runs
  drift apart after the first.
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_pair_search`
- **Docs updated:** `docs/battle.md`

## 2026-12-28: Weapons 17-20, sideways difference: chance (notes only)

- **Date:** 2026-12-28
- **Branch and commit:** `claude/project-thread-s2fc7q-sideways` (not merged)
- **What changed:** notes only, no code.
- **Why:** after the arena wall was fixed, the target of weapons 17-20 still ended a little to the
  side of PPSSPP's.
- **Real or guess or not tested:** measured in the cloud, 60 port runs per weapon next to
  PPSSPP's single recorded run. The first four shots are the same; the fifth and sixth have the
  random spread, and PPSSPP's lie inside the port's range. With one PPSSPP run per weapon a small
  difference in the size of the spread can't be ruled out.
- **Dead ends:** none
- **Still wrong:** nothing known here
- **How to test:** nothing to test
- **Docs updated:** `docs/battle.md`

## 2026-12-27: The arena wall stops a pushed robot as in the game

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-arena-wall` (not merged)
- **What changed:** a robot thrown against the arena wall touches it on the same frames as in
  PPSSPP and comes to rest in the same place. The outline box round a tilted robot has the game's
  own sizes, and the wall pushes against the robot's whole move, step and glide together.
- **Why:** targets of weapons 17-20 and 37-43 touched the wall too often.
- **Real or guess or not tested:** read from the export (`FUN_08b0c9a8`, `FUN_088407a0`). All 59
  weapons were run again next to their PPSSPP logs: the touches are on the same frames for 17-20,
  37-40 and 43; the other weapons end as close as before, up to random scatter. Of the full test
  list only the four tests fail that always fail in the cloud (they need disc files that aren't
  there). The same box is used by the lock-on marker and by blocked sight: read from the export,
  not compared with PPSSPP there. Windows (e96a257): 68 battle tests, lockstep,
  a 1v1 and a 3v3 pass, no slower; every robot stayed inside the wall (at most 88.5 from the
  middle, wall at 90) and the lock-on marker stayed round the target. A robot being pushed into
  the wall wasn't seen close up there. Battles can go differently: old
  replays may not repeat, and both PCs in Network Play need the same version.
- **Dead ends:** a pose that runs one or two frames later, and an outline that is a frame old;
  neither explains PPSSPP's touches.
- **Still wrong:** 17-20 end about 0.5 units apart sideways after the second push (not traced).
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_hit_reactions|battle_weapon_hits|battle_walls"`
- **Docs updated:** `docs/battle.md`

## 2026-12-27: Weapons aim ahead of a moving target; a flinch ends on time

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-weapon49` (not merged)
- **What changed:** with Select and Fire and the fire setting without spread, the weapon's mount
  turns to where a moving target will be, not to where it is. Before, only the shot was led.
  After a flinch a robot takes orders again as soon as the flinch ends (0.33 seconds for body 14);
  before, it refused them for about 1.5 seconds.
- **Why:** weapon 49 (ground mines) seemed to do more damage than in PPSSPP. That was chance, but
  the check showed that the second mine flew in another direction. The late orders showed up in
  the PPSSPP runs of weapon 17 against a walking target.
- **Real or guess or not tested:** read from the export (`FUN_0883c298`). In the cloud the four
  mines fire within 0.01 of PPSSPP's places; the other 58 weapons end as close to their PPSSPP run
  as before, up to random scatter. Of the full test list only the four tests fail that always
  fail in the cloud (they need disc files that aren't there). PPSSPP: weapon 1 against a walking
  target is the same for the whole battle (within 0.12), weapon 17 until the target meets the arena
  wall; weapon 11's random pellets go their own way. Windows (fe3682e): 68 battle
  tests, lockstep, a 1v1 and a 3v3 pass, no robot froze; a flinch wasn't looked at close up. Battles can go differently: old replays may
  not repeat, and both PCs in Network Play need the same version.
- **Dead ends:** random generator, hit boxes, order of the impacts, the fragments' spread and
  speed, the push and spin of a hit: all the same as in PPSSPP. The place of the mines had been
  ruled out too early.
- **Still wrong:** nothing known for weapon 49. A target pushed into the arena wall still touches
  it a few times more than in PPSSPP (weapons 17-20, 37-43).
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_fire_turn|battle_hit_reactions"`; in a battle, a robot that
  uses Select and Fire at a target walking sideways aims a little ahead of it.
- **Docs updated:** `docs/battle.md`

## 2026-12-27: Nidhogg's whole tail

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-32-bones` (not merged; needs the thrusters'
  branch first)
- **What changed:** an OKE's body can have 32 bones, as in the game (it was 24). Body 33 (Nidhogg)
  has 29: the end of its tail with the silver blade shows, can be hit and falls with it.
- **Why:** seen missing next to PPSSPP while the thrusters were compared. No other body has more
  than 23.
- **Real or guess or not tested:** the bones and boxes are the body file's, the limit is the
  game's (`PARTS_MAX`). Windows (2212ea2): 68 battle tests, lockstep, a 1v1 and a 3v3 pass; the
  tail looks like PPSSPP's standing, walking and in a quick move. A forced knock-down and
  blow-up in the cloud: the whole tail falls with the body, stays joined and breaks up. Not
  compared with PPSSPP: the fall. Not looked at on Windows: OKE Configuration, the fall. Battles
  with a Nidhogg can go differently: old replays with one may not repeat, and both PCs in Network
  Play need the same version.
- **Dead ends:** none.
- **Still wrong:** nothing known. When a Nidhogg gets up its tail is under the floor for about 0.15
  seconds. The port with 24 bones did the same, and the game's code reads that way (see
  `docs/battle.md`, "Knock-down ragdoll").
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_body_bones`; look at a Nidhogg in a
  battle or in OKE Configuration.
- **Docs updated:** `docs/battle.md`, `docs/mod-features/debug-menu.md`

## 2026-12-27: Thrusters, dust of moving OKEs, background sounds in story scenes

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-missing-effects` (not merged)
- **What changed:**
  - Bodies 16, 25, 27, 28, 29 and 33 have their thruster flames, lit by the way they push.
  - Tanks leave dust while they drive; a hovering OKE's quick move throws up dust once.
  - Background sounds in story scenes repeat until the scene stops them, and the script command
    that stops the sounds (0x1B), skipped until now, works. Some notices and the end of a script
    stop them too.
- **Why:** found missing during the weapon comparison.
- **Real or guess or not tested:** read from the export. Windows (0daa848): 67 battle tests, a 1v1
  and a 3v3 pass. Next to PPSSPP the tank dust is the same to 0.01 and to the frame; flames,
  quick-move dust and the sounds of scenes 02 and 20 are alike. Not compared: the other scenes,
  loudness, the flames' exact brightness.
- **Dead ends:** the effects 0x29 and 0x2A were first noted as something tanks play when they
  fire. They are the dust described above.
- **Still wrong:** the game fades the music for a notice with its own jingle and brings it back
  after it; the port doesn't.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_move_effects|sound_scene_loop"`; in a
  battle, watch a flyer (body 25, 27, 28 or 29) move and a tank drive.
- **Docs updated:** `docs/battle.md`, `docs/story.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-27: Weapons measured against PPSSPP, part 2

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-weapon-fixes-2` (not merged; needs part 1
  first)
- **What changed:**
  - The Flying Decoy climbs, speeds up and trails as in the game, and falls back after 3 s.
  - Slowing bullets slow along the way they were launched, never under half speed.
  - Mjolnir's bombs fall towards their target.
  - Bullets no longer hit ground outside the map.
  - A body that turns to fire at a target exactly behind it turns left.
  - Smoke of flying wreck pieces has its size and drifts.
- **Why:** the other 39 weapons were logged in PPSSPP and compared with 20 port runs each.
- **Real or guess or not tested:** read from the export and checked against the PPSSPP logs in
  the cloud. Windows (45748f6): 66 battle tests, a 1v1 and a 3v3 pass; the decoy's climb and
  the smoke of broken parts and wreck pieces weren't clearly seen there. Old replays can go
  differently, and both PCs in Network Play need the same version. What is left is in `docs/battle.md`, "Weapons compared with PPSSPP".
- **Dead ends:** a test that put a flyer 20 ahead of the anti-air mine relied on the old slowing;
  it stands 30 ahead now. The ground shots test counts bullets under the ground on the map only.
- **Still wrong:** weapon 49 does more damage than in PPSSPP, also in repeat runs, cause not found.
  Weapon 21 looked the same in 4 PPSSPP runs, but 8 more came close to the port: mostly chance.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_"`; in a battle, a Flying Decoy
  (weapon 59) climbs steeply with a long trail.
- **Docs updated:** `docs/battle.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-27: Weapons measured against PPSSPP, part 1

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-weapon-fixes` (not merged; needs the body
  sounds' branch first)
- **What changed:**
  - Hits, contacts and the arena wall push an OKE as far as in the game (it was 0.6 of that).
  - Walking OKEs no longer walk out through the arena wall.
  - A missile or shell that hits before it splits does its own damage, not its child's.
  - Mines of one kind don't lie on top of each other, and touch with their real size.
  - Stunned OKEs spark, broken parts spark, smoke and spit flames, overheated OKEs smoke.
  - Missile trails and gun sounds start at the muzzle.
- **Why:** 20 weapons were logged frame by frame in PPSSPP and compared with 20 port runs each.
- **Real or guess or not tested:** read from the export and checked against the PPSSPP logs in
  the cloud (`docs/battle.md`, "Weapons compared with PPSSPP", with what is left). Not tested on
  Windows, and nobody has seen the new effects on a screen yet. Old replays can go differently,
  and both PCs in Network Play need the same version.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_"`; in a battle, a hit OKE moves
  further, a stunned one sparks, one with a broken part smokes.
- **Docs updated:** `docs/battle.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-27: The bodies' own sounds in battle

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-body-sounds` (not merged)
- **What changed:**
  - Footsteps on every walking body, one a footfall.
  - A sound when a jump, dash, attack or defend starts.
  - A bump when a wall, another OKE, scenery or a fragment touches the body.
  - A sound when an option is activated.
  - Hovers, tanks and flyers have a running engine that rises while they dash and stops when
    the energy is out or they blow up.
  - Battle sounds follow the camera while they play; a body's sounds move with it.
  - The two scenery explosions played too low (2 and 6 semitones); fixed.
- **Why:** found while listing what is still unchecked about the weapons: the game plays these
  and the port didn't.
- **Real or guess or not tested:** read from the export (functions in `docs/battle.md`, "The
  body's sounds"). Two new tests pass in the cloud. Windows: 65 battle tests, a 1v1 and a 3v3
  pass. Counted against PPSSPP for three bodies: footsteps, jump, landing and engines agree;
  a walker bumps the arena wall far less often, because it walks through it (a fault of the
  wall, fixed separately). Nobody has listened, and the pitch wasn't checked. Not known:
  whether the game's engine sound goes on during a pause, and its voice priorities.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_body_sounds|sound_3d|sound_effects"`,
  then a battle with sound: a walking OKE steps, a tank or hover hums.
- **Docs updated:** `docs/battle.md`, `docs/coverage.md`, `docs/screens.md`, `docs/DESIGN.md`,
  `README.md`

## 2026-12-27: The last partial program chips

- **Date:** 2026-12-27
- **Branch and commit:** `claude/project-thread-s2fc7q-chips` (not merged)
- **What changed:**
  - Scan for OKE counts OKEs by team and kind; before, it asked whether any enemy was near.
  - Scan for Obstacles sees the rocks and buildings, with their height; Assess Battle Area
    knows the map's real size.
  - Scan for Projectiles tells kinds apart, counts, and leaves out bullets flying away.
  - Assess Time looks at the time gone or left as asked.
  - Assess Line of Fire: hills and stage objects count, and only team-mates, not enemies.
  - Firing Direction: the turn and the elevation were mixed up; both work now.
  - Move Reticle and Counter-Type Reticle aim up and down.
  - Input Counter: all 44 sources; heights and headings as in the game.
  - Fire chips are refused for the game's reasons and in its order.
  - Alert shows its red frame and arrow and beeps; the editor plays the sound (triangle).
  - Found by the comparison: the sight goes up to 90 degrees (it stopped at 89.5), and a
    Firing Direction shot leaves as soon as the gun has settled, 5 frames sooner.
  - Several rows in the notes said "partial" for chips finished earlier; corrected.
- **Why:** the owner asked for the partial chips to be checked and finished.
- **Real or guess or not tested:** read from the export (functions in `docs/battle.md`,
  "Ranges, scans and aiming chips"). Compared with PPSSPP on Windows (2026-12-27): 12 chips
  match, with the small differences listed there. Not compared: Scan for Obstacles, Counter
  and Lock-On, Select and Fire's refusals, hills and stage objects. Windows (2026-12-27): 64 battle tests, `late_chips`, `counter_chips`,
  `hud_radar` and full scripted 1v1 and 3v3 battles pass, not played by hand. The Alert beep
  was recorded, not listened to; the editor's sound preview (triangle) is not tested. Two
  older tests were changed because they relied on something the game doesn't do: a target
  exactly behind isn't in a full-circle range, and a fire setting counts only when the
  fire script starts. OKEs can fight differently now, saved replays from before can go
  differently, and in Network Play both PCs need the same build.
- **How to test:** `ctest --test-dir build/pc-m32 -R "late_chips|counter_chips|hud_radar|battle_"`
- **Docs updated:** `docs/battle.md`, `docs/coverage.md`, `docs/program-format.md`,
  `docs/DESIGN.md`, `README.md`

## 2026-12-26: Battle movement compared with PPSSPP

- **Date:** 2026-12-26
- **Branch and commit:** `claude/project-thread-s2fc7q-move-compare` (not merged)
- **What changed:**
  - An order whose motion script the body lacks is refused (tanks no longer slide sideways
    or "jump"; bodies without an attack deal no melee damage).
  - Defense plays the guard script for its time and cuts damage only while it plays.
    Special Move plays the body's own move.
  - Turning while walking or jumping is 2.6 times weaker, as in the game, and a turn kept
    through a jump adds no spin in the air.
  - A Rotate during a walk or a jump ends at its angle; before, it went on.
  - After a hard landing an OKE takes no orders for a few frames.
  - Waiting chips go on when the game's do: fire chips when the fire script ends, Halt n
    after n frames (not n + 1), and any of them when the OKE is hit.
  - Wait looks at the action it names; Action Assessment answers all its numbers.
  - New test `battle_orders`; `battle_walk_speed` leaves out the frame that stops the walk.
- **Why:** the comparison was the next open item; it showed the stand-ins and wrong guesses.
- **Real or guess or not tested:** read from the export (functions in `docs/battle.md`,
  "Orders and the body's scripts"). Nine runs match PPSSPP on every frame. Not compared:
  Defense's damage, Action Assessment. The way a knocked-down body
  faces depends on random numbers and can't be compared. Windows (2026-12-27): scripted battles
  and 64 battle tests pass, not played by hand. A saved replay from before can go differently, and in Network Play both PCs need
  the same build.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_orders|battle_move|battle_walk_speed"`
- **Docs updated:** `docs/battle.md`, `docs/coverage.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Story Mode played through

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-story-play` (not merged)
- **What changed:** Story Mode's lessons 27 and 49 no longer get stuck; scripts hidden on
  OKE Configuration, Hardware and Battle play when you come back to them; menus list only
  what the lessons have opened; lessons and the Battle Arena pay Victory Points and
  medals; "Destroy Enemy OKEs" and "Ally Survival" decide battles as the game does, with
  enemies coming back; the arena opens its opponents lesson by lesson. Test options
  `--story-oke` and `--shots-only`. New tests `story_day_2` to `story_day_44`, more in
  `battle_rules`.
- **Why:** the later days had never been played to the end.
- **Real or guess or not tested:** read from the export (functions in `docs/story.md`,
  part 7, and `docs/battle.md`). Windows (40718c9): lesson days 2, 22, 36 and 44, the
  menus, an arena battle and a full Ally Survival mission pass. Not compared with PPSSPP.
  Lesson 9's script in the replay camera editor: not tested. Lesson 48's example OKE
  loses its battle, cause not found. An arena battle in Battle Mode is now lost when the
  time runs out with an enemy standing.
- **How to test:** `ctest --test-dir build/pc-m32 -R "story_day|battle_rules"`. By hand:
  Story Mode from the start; after lesson 27's arena visit the Shop shows on the menu.
- **Docs updated:** `docs/story.md`, `docs/battle.md`, `docs/DESIGN.md`, `README.md`,
  `docs/mod-features/command-line-options.md`

## 2026-12-25: Battle movement: tanks roll, turn cut, walk cap, 0-frame poses

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-battle-move` (not merged)
- **What changed:** `src/game/oke_script.c`: battles use four movement rules that only
  OKE EDIT's preview had. Tanks roll on instead of stopping dead, a jump or a new move
  during a shot slows the turn, a walk's first two poses stay under 200 km/h, and guns
  at fire setting 1 shoot one frame sooner. New test `battle_move_rules`. The
  `battle_keep_target` test puts its Target Drone back before the attack: the drone now
  rolls out of range when it is hit.
- **Why:** found while porting OKE EDIT's S PLAY and MOTION_TEST.
- **Real or guess or not tested:** read from the export (FUN_0884df08, FUN_0884321c,
  FUN_0884f434, FUN_08a6cd6c); the tank's brake also in the machine code. Battles go
  differently, so the lockstep hash is new: 37b30c86e4363c32. Not tested on Windows yet.
  Not compared with PPSSPP. Replays saved before this can go differently.
- **How to test:** a Test Program with Bad Dream (body 20): drive forward, let go. It
  rolls on for about 18 units.
- **Docs updated:** `docs/battle.md`

## 2026-12-25: The land's shading and faded edge

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-land-shading`, on top of
  `claude/project-thread-s2fc7q-slope-colour` (not merged)
- **What changed:** `src/game/terrain.c`: valleys are darker (`make_shade`), and on maps
  with a painted ground the land's outer edge fades out. New test `land_shading`.
- **Why:** found while porting STAGE GENERATE. The port drew the land without either.
- **Real or guess or not tested:** read from the export (FUN_08aa5014, FUN_0891f014,
  FUN_089262c4, FUN_0892783c). Cloud pictures before and after checked: the change is
  small, the darkest valley of the desert is at 60 %. Scenery places and battle rules
  don't change. Not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** `--map 6` shows the whole desert: soft edges, darker valleys.
- **Docs updated:** `docs/battle.md`, `docs/mod-features/debug-menu.md`

## 2026-12-25: Ground coloured by slope on maps 16-19, 22 and 23

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-slope-colour` (not merged)
- **What changed:** `src/game/terrain.c`: battles use the slope map painter that STAGE
  GENERATE already used. New test `slope_tiles`.
- **Why:** found while porting STAGE GENERATE. Six maps had one repeated ground picture.
  The painter also draws random numbers, so **the trees and rocks on these maps now stand
  in other places**, which should be the game's.
- **Real or guess or not tested:** read from the export (FUN_08aa69d0, FUN_0891eb80).
  Cloud pictures before and after checked. Not tested on Windows yet. Not compared with
  PPSSPP, so the new places are not confirmed.
- **How to test:** `--mission 40` (map 16), `--mission 43` (map 19), `--mission 46`
  (map 22): the ground shows patches of different pictures.
- **Docs updated:** `docs/battle.md`

## 2026-12-25: Solid pictures in some models were half see-through

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-tim2-alpha` (not merged)
- **What changed:** `src/game/gmo.c`: a TIM2 picture's alpha goes from the PS2's scale
  (128 = solid) to the PSP's (255 = solid). New test `gmo_tim2` checks six models from
  the disc.
- **Why:** found while porting STAGE GENERATE. A tower on map 8, rubble on map 9, some
  tree parts on map 19 and six effect models use such pictures. They were drawn half see-through.
- **Real or guess or not tested:** read from the export (FUN_08b5a658, FUN_08b5a888).
  Cloud pictures before and after checked: the tower no longer shows its back wall
  through the front. The lockstep hash is the same. Not tested on Windows yet. Not
  compared with PPSSPP.
- **How to test:** `--gmo land/map08/map08_build02.gmo` shows the tower;
  `--mission 43` is a battle on map 19 (trees).
- **Docs updated:** `docs/battle.md`, `docs/mod-features/debug-menu.md`

## 2026-12-25: Debug menu LAND > STAGE OBJECT EDIT

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-stage-object` (not merged)
- **What changed:**
  - `src/game/debug_stageobj.c` (new): the hit box editor for the stage objects, with its
    windows, camera, scene, load and save (into the port's data folder).
  - `src/game/debug_menu.c`: LAND's first item opens it.
  - `tests/debug_menu_test.c`: about 50 checks. Every model of every stage is loaded (165;
    5 list rows have no model on the disc), and three saved files are the disc's byte for
    byte, except the 12 bytes per box that the game never sets. The STAGE GENERATE checks
    now use their own save folder from the start.
- **Why:** the owner asked for the rest of the debug menu, step after step.
- **Real or guess or not tested:** read from the export (FUN_08af154c and what it calls,
  addresses in the file). The port's own choices are listed at the top of the file. Cloud
  screenshots checked; the lockstep hash equals main's. Not tested on Windows yet. Not
  compared with PPSSPP.
- **Checked twice because it looked like a mistake:** loading moves box centres below 0 up
  by 5 cm. The machine code (0x08af7440, `trunc.w.s`) really does that.
- **Dead end worth knowing:** the STAGE GENERATE test failed for stage 5 at first. The
  cause was a `map05_a.mpp` that I had saved by hand in the build's data folder, which
  Load takes before the disc's.
- **How to test:** `--debug-menu`, LAND, STAGE OBJECT EDIT, then cross, File, Load, a
  stage, a model, Yes: the object stands on a green grid with a box around it.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu LAND > STAGE GENERATE

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-stage-generate` (not merged)
- **What changed:**
  - `src/game/debug_stagegen.c` (new): the tool, its 16 pages, 32 sets of numbers,
    camera, debug objects, save and load (into the port's data folder).
  - `src/game/debug_ask.c` (new): the debug tools' Yes / No box, taken out of
    `debug_okeedit.c`, which now uses it.
  - `src/game/terrain.c`: a land from numbers in memory (`terrain_load_params`), lights
    and fog taken again (`terrain_relight`), and the slope colouring (FUN_0891eb80), for
    this tool only. Battles keep their old land.
  - `src/game/battle.c`: `battle_distant_path`, so the tool shares the battle's table.
  - `tests/debug_menu_test.c`: about 60 checks, among them the tool's land equal to the
    battle's for stages 0, 2, 5 and 15, and every one of the 25 stages made once.
- **Why:** the owner asked for the rest of the debug menu, step after step.
- **Real or guess or not tested:** read from the export (FUN_08ae704c and its modes,
  addresses in the file). The port's own choices are listed at the top of
  `debug_stagegen.c`. Cloud screenshots checked, the lockstep hash equals main's. Not
  tested on Windows yet. Not compared with PPSSPP.
- **Found, not changed (each needs its own pull request, because it changes battles):**
  - Maps 16, 17, 18, 19, 22 and 23 colour the ground by its slope in the game. The
    port's battles skip that, so the ground is one repeated picture there, and the rocks
    stand elsewhere because the random numbers it draws are missing.
  - The land's shading (Cast Shadow) isn't drawn in battles.
  - TIM2 pictures in models keep the PS2's alpha (128 = solid), so the port's alpha test
    can drop solid parts. On the disc: this tool's walker, some scenery of maps 8, 9 and
    19, six effect files and some menu models.
- **Dead end worth knowing:** the walker looked like loose blocks, and I first suspected
  the model loader. Its bones and parts were right; it was the pictures' alpha, and in
  one screenshot a hill stood in front of it.
- **How to test:** `--debug-menu`, LAND, STAGE GENERATE, Generate Execute, circle: a land
  with bushes appears. Select, then the d-pad and triangle: you fly over it.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `docs/battle.md`,
  `README.md`

## 2026-12-25: Debug menu OKE EDIT, step 5c (MOTION_TEST)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-5c` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c`: MOTION_TEST, five scripts played over one another, the
    camera following the OKE.
  - `src/game/oke_script.c`: `oke_motion_set_script` and `oke_motion_action`, the game's
    SetScript and script update by the letter, for the editor only (`solo`). A script of
    type 3 now switches the weapon layer off at its end in S PLAY too.
  - `tests/debug_menu_test.c`: MOTION_TEST's numbers, its walk against the battle's
    player, a shot over the walk, OVERRIDE off, the attack, the reset, and S PLAY after.
- **Why:** the owner asked for the rest of the debug menu, step after step.
- **Real or guess or not tested:** read from the export (FUN_08bb3384, FUN_08bb3298,
  FUN_0883ed94, FUN_0884321c, FUN_088433cc, FUN_088595f4, FUN_08859390, FUN_08859508).
  Cloud screenshots checked, the lockstep hash equals main's. Not ported: the sounds.
  Not tested on Windows yet. Not compared with PPSSPP.
- **Found, not changed:** two more differences in the battle's port. Starting scripts
  0xF-0x17, or a script during a shot, cuts the turning speed to 0.4 in the game
  (FUN_0884321c), and the walk is kept under 200 km/h for a script's first two poses
  (+0xB684).
- **How to test:** OKE EDIT, load OT2, MOTION_TEST: BASE 2, 1st 43, circle, then up: the
  OKE walks and raises its gun.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu OKE EDIT, step 5b (MOTION's S PLAY)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-5b` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c`: S PLAY plays the command list on the OKE, with speed,
    step, loop and physics, the foot points and the swept attack areas. MOTION is
    complete.
  - `src/game/oke_script.c`: the battle's player can run a list on its own
    (`oke_motion_list_*`). What the editor does differently is behind `solo`, so the
    battle's sums are meant to be unchanged.
  - `src/game/battle_hash.c`: leaves out the three fields this step adds to the motion.
    With them in, the lockstep hash differed from main's although the battle was the
    same; without them it is equal (8e046fbb5d74e177).
  - `src/game/render.c`: `render_set_interval`, the game's frames per screen refresh (S
    PLAY runs at 30 a second).
  - `tests/debug_menu_test.c`: S PLAY's walk against the battle's player, turn, loop,
    speed, reset and the attack's frames.
- **Why:** the owner asked for the rest of the debug menu, step after step.
- **Real or guess or not tested:** read from the export (FUN_08badc20, FUN_0884c818,
  FUN_088597e8, FUN_088407a0, FUN_0884df08, FUN_08849924, FUN_08849dc0, FUN_0883ebb8).
  Cloud screenshots checked. Not ported: its sounds and EFFECT's light. Not certain: when
  FORM FLY counts as landed. Not tested on Windows yet. Not compared with PPSSPP.
- **Found, not changed:** two differences in the battle's port. A tank's brake on the
  ground depends on its direction in the game (FUN_0884df08), and a pose of 0 frames
  waits no frame in the game but one in the port.
- **How to test:** OKE EDIT, load OT2, MOTION, S LOAD, S PLAY, circle: the OKE walks.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu OKE EDIT, step 5a (MOTION's pose and script editing)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-5a` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c`: MOTION but for S PLAY (30 of its 31 items). Fixed:
    ASSEMBLY drew the OKE in pose 0; the game draws it without any turn, at the origin,
    and BIND's bone turned to the chosen limit.
  - `src/game/debug_menu.c`: the debug print takes a colour (`debug_print_color`).
  - `src/game/oke_script.c`: the angles-to-quaternion step is its own function
    (`oke_skel_angles`), the same sums as before.
  - `tests/debug_menu_test.c`: new checks for MOTION and the pose drawn.
- **Why:** the owner asked for the rest of the debug menu, step after step.
- **Real or guess or not tested:** read from the export (FUN_08bb0c30, FUN_08bafe38,
  FUN_08baf1d0, FUN_08baee14, FUN_08bad510, FUN_08bb07a8, FUN_08ba37cc, FUN_08ba3ab8,
  FUN_08a6b8ac, FUN_08a6bddc). Cloud screenshots checked. Not tested on Windows yet. Not
  compared with PPSSPP.
- **How to test:** OKE EDIT, load OT2, MOTION: PLAY, then EDIT and hold down: the
  chosen bone turns.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu OKE EDIT, step 4e (ASSEMBLY's CENTER, SYMMETRY, SCALE)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-4e` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c`: CENTER (mode 10), SYMMETRY (0xB, 0xC) and SCALE (0x12):
    all 16 of ASSEMBLY's tools are ported now. Rounding to a step (FUN_089eecb4, also
    used by the camera) took the inner value when exactly halfway; the game takes the
    outer one, fixed.
  - `tests/debug_menu_test.c`: 9 new checks; WRITE's expected numbers are the scaled
    ones, worked out separately in Python.
- **Why:** the owner asked for the rest of the debug menu, step after step.
- **Real or guess or not tested:** read from the export (FUN_08baa3f8 modes 10-0xC and
  0x12, FUN_089eecb4). Cloud screenshots checked. Not tested on Windows yet. Not
  compared with PPSSPP.
- **How to test:** OKE EDIT, load OT2, ASSEMBLY, SCALE: hold right to 1.15, circle: the
  OKE's parts move apart and the factor is back at 1.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`

## 2026-12-25: Debug menu OKE EDIT, step 4d (ASSEMBLY's TIPTOE, WEAPON, ATTACK)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-4d` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c/.h`: the three lists (modes 7, 8, 9), their editors
    (0xE, 0xF, 0x10) and their markers. BBOX's moving, clamping and drawing became
    shared functions.
  - `tests/debug_menu_test.c`: 16 new checks, and the "WEAPON isn't ported" check is
    now "WEAPON opens".
- **Why:** the owner asked for the rest of the debug menu, step after step.
- **Real or guess or not tested:** read from the export (FUN_08baa3f8 modes 7-9 and its
  end, FUN_08ba6450, FUN_08ba6a38, FUN_08ba5b40, FUN_08b224b0). The game keeps its
  marker objects on the draw list in every mode with colour 0; the ATTACK lines are
  then drawn with alpha 0, and blending is on from start-up (FUN_08b764a4(4)), so the
  port doesn't draw them. A cleared ATTACK entry keeps its last line on screen, as in
  the game. Cloud screenshots checked; a WEAPON entry with a size (wire box) wasn't
  looked at. Not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** OKE EDIT, load OT2, ASSEMBLY, then WEAPON, ATTACK or TIPTOE in the
  menu: the markers show on the OKE; circle edits the picked one on the red bone.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`

## 2026-12-25: Debug menu OKE EDIT, step 4c (ASSEMBLY's BBOX)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-4c` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c/.h`: ASSEMBLY's BBOX: the list (mode 6) with every hit
    box drawn, and the box editor (mode 0xD: place, size, HARD). LINK's line marker is
    now a shared function, because the box editor uses it too.
  - `tests/debug_menu_test.c`: 17 new checks (16 on BBOX, 1 on WRITE's file).
  - `docs/DESIGN.md`: step 4c is BBOX alone; TIPTOE, WEAPON and ATTACK are 4d, and
    CENTER, SYMMETRY and SCALE are 4e.
- **Why:** the owner's "next" (step 4c).
- **Real or guess or not tested:** read from the export (FUN_08baa3f8 modes 6 and 0xD,
  FUN_08ba8464, FUN_0883d348, FUN_0884a000, FUN_08b2233c); the 0.05 step and the
  z direction checked in the machine code. Port choices: on a bone without a box
  (none on the disc) circle and square do nothing, where the game reads and writes
  outside its list; a HARD number outside 0..2 (none on the disc) draws no box; the
  editor's markers follow the box in the frame it opens. Cloud screenshots checked;
  not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** OKE EDIT, load OT2, ASSEMBLY, menu down 5 times, circle: wire boxes
  around the OKE's parts. Circle again: the chosen box alone, moved with the d-pad.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`

## 2026-12-25: Debug menu OKE EDIT, step 4b (ASSEMBLY's BIND, the red bone)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-4b` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c`: ASSEMBLY's BIND (mode 5: the six turn-limit rows,
    the keys, the three arcs) and its "all 45 degrees" question (mode 0x13). The chosen
    bone is drawn red in ASSEMBLY, which step 4a missed.
  - `src/game/okemodel.c/.h`: `okemodel_set_bone_color` (COkeObject::SetBoneColor).
  - `src/game/gmo.c/.h`: `gmo_tint` (the model colour, to put it back).
  - `tests/debug_menu_test.c`: 9 BIND checks; WRITE's file has the 45-degree limits.
  - `docs/DESIGN.md`: step 4 now has 4a-4d (BIND moved here; the lists are 4c).
- **Why:** the owner's "next" (step 4b).
- **Real or guess or not tested:** read from the export and machine code
  (FUN_08ba784c, FUN_08b22774 for the arc, the rotations FUN_08b79e5c / FUN_08b797e4,
  FUN_089ef198 for the colours). Port choices: the bone colour is drawn with the
  port's model tint (the colour multiply the model colour uses); how the game draws a
  bone's colour (the GMO node's +0x2C) wasn't traced to the GE. A bone without a
  parent gets its arcs at the pose's root. Not ported: BIND's turn of the bone on
  screen (open, see DESIGN.md). Cloud screenshots checked; not tested on Windows yet.
  Not compared with PPSSPP.
- **How to test:** OKE EDIT, load OT2, ASSEMBLY (see the 4a entry): the chosen bone
  is red. Menu down 4 times, circle (BIND): six rows and coloured fans on the bone.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`

## 2026-12-25: Debug menu OKE EDIT, step 4a (ASSEMBLY's first part)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-4` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c/.h`: ASSEMBLY (GLOBAL 0): the top line (BONE, BONE N,
    PRIM N, TURRET, BODY), R + up / down bone picking, R + left / right broken look,
    the 16-item menu, leaving with select / cross, and ADD, PART, LINK (with its
    three-line marker), POS, TURRET, BODY, BROKEN and DEL (with its Shift-JIS
    question). The other eight items say `(NOT PORTED YET)`. The edits go into the
    OKE data at once, so WRITE saves them.
  - `src/game/okemodel.c/.h`: `okemodel_set_bones` (ASSEMBLY's bones on the drawn
    OKE) and `okemodel_model_parts`.
  - `src/game/oke_script.c/.h`: `oke_scripts_from_text` / `oke_scripts_free` (the
    skeleton made from the edited data's text).
  - `tests/debug_menu_test.c`: 24 ASSEMBLY checks, ending with WRITE's file.
  - `docs/DESIGN.md`: the ASSEMBLY plan (4a, 4b, 4c).
- **Why:** the owner's "next" (OKE EDIT step 4, ASSEMBLY, split in three PRs).
- **Real or guess or not tested:** read from the export and the machine code
  (FUN_08bad150, FUN_08ba9c40, FUN_08baa3f8 modes 0-4 and 0x11, FUN_08ba98ec,
  FUN_08ba91ac, FUN_08b21b44 for the marker). Not read: the offset a new bone gets in
  the game (the port uses 0) and the game's bone limit (the port's is 24). PRIM N is
  always 0 because the game's counter returns 0. Body 34 (abi) has two parts without
  a broken twin, so the port's part numbers there may not match the game's (not
  checked). Cloud screenshots checked; not tested on Windows yet. Not compared with
  PPSSPP (the debug menu can't be reached there).
- **How to test:** `chexa-pc --startup --debug-menu`, down 6 times, circle (OKE EDIT),
  circle, circle (loads OT2), up 3 times, circle (ASSEMBLY). Hold R and press up twice
  (BONE 2), R + right (the hip draws broken). Down, circle (PART), right: the part
  changes. Circle, down, circle (LINK), right: `PARENT 1` and three coloured lines.
  Cross leaves; WRITE then saves `data/okeedit/ot2.txt` with the changes.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu OKE EDIT, step 3 (WRITE)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-3` (not merged)
- **What changed:**
  - `src/game/oke_data.c/.h` (new): the OKE data OKE EDIT works on (COkeEdit
    +0x74B50): every field of a body file, read as FUN_0885bd14 reads it (with the
    older WEAPON / BBOX / PARTS keys) and written as FUN_0885baa4 writes it.
  - `src/game/debug_okeedit.c/.h`: LOAD reads the file into the OKE data (the paint
    and weapons come from it; `oke_file_setup` removed). WRITE asks the Shift-JIS
    question (drawn in the game's font), and Yes writes `data/okeedit/<name>.txt`
    (the game: `host0:okeedit/<name>.txt`). WRITE's question draws no tool name, as
    the game's mode 0xC.
  - `src/game/oke_script.c/.h`: `oke_file_text` gives a body file's text.
  - New test `oke_data`: all 37 body files read and written back; the `debug_menu`
    test's WRITE checks. The `debug_menu` test now skips OKE EDIT without the disc
    (it failed there before, also on main).
- **Why:** the owner's "next" (OKE EDIT step 3 of the plan).
- **Real or guess or not tested:** read from the export. Checked against the disc:
  all 37 files come back identical from `!BODY` on, 29 of them whole (the other 8
  list a sixth WEAPON line that the game's writer doesn't write). Port choice: the
  folder (`data/okeedit/`). Nothing reads the written file (the game reads the pack).
  Not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, down 6 times, circle (OKE EDIT),
  circle, circle (loads OT2), down, circle (WRITE), circle (Yes): look for
  `data/okeedit/ot2.txt` next to the exe.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu OKE EDIT, step 2 (COLOR, EQUIPMENT, EXT)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-2` (not merged)
- **What changed:**
  - `src/game/debug_okeedit.c/.h`: GLOBAL's COLOR (FUN_08ba434c), EQUIPMENT
    (FUN_08ba48cc) and EXT (FUN_08ba4d54), made as in FUN_089f114c cases 5-7. COLOR
    repaints the OKE drawn (FUN_08859da8) and keeps the paint on circle (FUN_0885b6b4)
    or puts it back on cross / select. EQUIPMENT puts the weapons on the OKE drawn
    (FUN_0885a8bc); cross / select keep them (FUN_0885b75c), circle ends without
    keeping. EXT edits COkeEdit's weight / A / B / C (CBattleOke +0x10, start 100 / 0 /
    0 / 0 from FUN_08858aa4), gravity kind (+0xD6118), altitude (+0xB68C), form
    (+0xD611C).
  - Test `debug_menu`: each tool's start values, steps, limits, wraps and keep / drop.
- **Why:** the owner's "next" (OKE EDIT step 2 of the plan).
- **Real or guess or not tested:** read from the export; EQUIPMENT's circle (ends
  without keeping) checked in the machine code at 0x08ba4bf8 because it looks odd. EXT's
  values are only stored: their effect is in ACTION / MOTION_TEST (not ported). Cloud
  run: the three tools draw, COLOR repaints the OKE, EQUIPMENT changes slot 1. Not
  tested on Windows yet. Not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, down 6 times, circle (OKE EDIT),
  circle, circle (loads OT2), down 2 times, circle (COLOR), down, hold right.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu OKE EDIT, step 1 (the frame)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-edit-1` (not merged)
- **What changed:**
  - `docs/DESIGN.md`: "Plan: the debug menu's OKE EDIT", six steps.
  - `src/game/debug_okeedit.c/.h` (new): the editor object (FUN_089eedac / FUN_089ef198)
    and COkeEdit's view: the GLOBAL menu (FUN_089f114c), LOAD (FUN_08ba3dd0), the END
    question, the camera (START, stick, d-pad with square / cross / circle, L steps),
    the OKE in pose 0 with the file's colours, polish and weapons, the axis models on
    the bone, the green grid.
  - `src/game/oke_script.c/.h`: `oke_file_setup` reads a body file's !PAINTCOLOR and
    !EQUIPMENT (FUN_0885a010 / FUN_0885aa80).
  - `src/game/debug_menu.c`: OKE EDIT opens it.
  - Test `debug_menu`: LOAD's moves and patterns, the question, the loaded colours, the
    camera's moves, steps and angle wrap, END.
- **Why:** the owner's "next" (OKE EDIT in several PRs, owner's choice).
- **Real or guess or not tested:** read from the export and the EBOOT. Port choices: the
  PSP message dialogs are plain boxes; the items not ported say so. Not read (marked in
  the code): the order of the object's and the child's updates in a frame, the axis
  models' draw state, where the game puts a root bone's axis (the port: at the pose's
  root offset). Cloud run: LOAD, the question, OT2 loaded with its file colours, the
  camera mode and END work. Not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, down 6 times, circle (OKE EDIT),
  circle, circle (loads OT2), start (camera mode).
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu NET PLAY TEST

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-net-play-test` (not merged)
- **What changed:**
  - `src/game/debug_menu.c/.h`: NET PLAY TEST does DESIGN's Battle Mode set-up and
    returns the new `DEBUG_MENU_NET_PLAY`.
  - `src/game/startup.c`: runs Network Play's lobby with the Battle save; when the lobby
    or a net battle ends, it goes back to the debug menu (`net_from_debug`), not the title.
  - Test `debug_menu`: the result and the return to the same item.
- **Why:** the owner's "next" (small debug tools first).
- **Real or guess or not tested:** 0x08bb4e4c and CNetPlayFlow's end (mode 0xB,
  FUN_0897b8ac -> FUN_08b0d2fc) read from the machine code and the export. Cloud run: the
  lobby opens, cross + Yes comes back to the debug menu, and it opens again. A room or
  battle between two PCs from here: not tested. Not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, down 12 times, circle.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu ADV DEBUG FLAG

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-adv-flag` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: ADV DEBUG FLAG (0x08bb4dc0, update FUN_08804c4c): three rows
    (TUTORIAL COMPLETE NORMAL/COMPLETE/INITIALIZE, TUTORIAL MUST VICTORY, SCENARIO MUST
    VICTORY ON/OFF), up/down/circle with the pad's repeat, cross (fresh) ends. Row 0 sets
    system data +0x10/+0x18 to 0xB/1 (COMPLETE) or -1/0 (INITIALIZE).
  - `src/game/savedata.c`: `savedata_system_word` / `savedata_set_system_word`.
  - Test `debug_menu`: rows, wraps, the system data words, fresh-press cross, kept values.
- **Why:** the owner's choice "Small ones first, OKE EDIT last".
- **Real or guess or not tested:** read from the machine code (the functions aren't in the
  Ghidra export). A search of the EBOOT's code for loads and stores of the three words
  finds only this tool, so they have no effect in the game. The meaning of system data
  +0x10/+0x18 is unknown. Cloud run shows the three lines; not tested on Windows yet. Not
  compared with PPSSPP.
- **Failure recorded:** the debug menu page said this item "calls an empty function"
  (PR 171). Wrong: the `jal 0x37c` target is relative and is the tool's own constructor.
- **How to test:** `chexa-pc --startup --debug-menu`, down 11 times, circle.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`

## 2026-12-25: Debug menu BRIEFING

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-briefing` (not merged)
- **What changed:**
  - `src/game/savedata.c`: `savedata_debug_briefing_new` (0x08bb47e0's set-up): menu words
    at 2 with 0x0B, 0x34, 0x38, 0x3C, 0x3D, 0x6A, 0x6D, 0x6E off (FUN_0895df38); all stock
    owned, Other items 4-6 for sale (FUN_08918de0); maps 0-13 (FUN_0882f680); story step
    0x55 (FUN_0889d4a0); 32 OKE cards (FUN_0889d640).
  - `src/game/debug_menu.c`, `startup.c`: BRIEFING returns `DEBUG_MENU_BRIEFING`; the main
    loop runs the Story Mode hub (`battle_mode_start_story`) and comes back to the menu if
    it ends.
  - Test `debug_menu`: the set-up words.
- **Why:** the owner's "next" (smaller debug tools first, LAND last; owner's choice).
- **Real or guess or not tested:** the set-up is read from the machine code (the function
  isn't in the Ghidra export). Three words DESIGN also sets, the title stack clear and
  the "briefing" memory area aren't kept (no port state for them). Cloud run: the hub
  opens with every item "NEW", Battle has Test Program, Mission (greyed), Battle Arena.
  Not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, down 3 times, circle.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`
- **Known gaps:** at step 0x55 the hub never ends (as the code reads), so there is no way
  back to the debug menu.

## 2026-12-25: Debug menu UTILITY > MSGDIALOG

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-msgdialog` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: UTILITY > MSGDIALOG (ctor `FUN_08bc06dc`, update
    `FUN_08bc0428`): state 0 error dialog 0x80110301, 2 Yes / No dialog (options 0x10)
    with system message 0x79 (table 0x08c8b784, `#T` / `#R` from 0x08c8b9c4 / 0x08c8b9c8
    as `FUN_08abbee8`), 3 button 1 (Yes) -> 0, else end. Port-made boxes stand in for the
    PSP's message dialog: circle picks, cross is back (result 3), left / right move.
  - Test `debug_menu`: the states, Yes repeats, No and back end, the text.
- **Why:** the owner's "next" (debug menu tools one at a time).
- **Real or guess or not tested:** the states, error code, options and text are read
  from the export and the EBOOT. The dialogs' look is a port stand-in (firmware). Cloud
  run: error, question, Yes repeats, No ends. Not tested on Windows yet. Not compared
  with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down 3 times,
  circle (UTILITY), circle (MSGDIALOG).
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`, `README.md`
- **Known gaps:** the firmware's text for the error; the PSP's enter-button setting.

## 2026-12-25: Debug menu SYSTEM > ADHOC over the home network

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-adhoc` (not merged)
- **What changed:**
  - `src/platform/net/adhoc_lan.c/.h` (new): a stand-in for PSP ad hoc between copies
    of the port: a group by name on UDP port 47102 (broadcast + 127.0.0.1, shared port),
    presence, PDP datagrams by port to one member or everyone, matching hellos.
  - `src/game/debug_menu.c`: SYSTEM > ADHOC (ctor `FUN_08bbef30`, update `FUN_08bbe9f8`):
    the CAdhocctl states, circle joins "TEST00" (0x08c3ca9c) through a port-made dialog
    (1 s, cross cancels), PDP socket port 0x10 made once in the group and deleted on
    leaving with its id kept, triangle sends "0123456789" (0x08c3caa4) to everyone,
    square reads up to 5 bytes, R host hello "Hellow World" (0x08c3cab0) every 1000 ms,
    L client listen, cross leaves / ends. `[adhoc]` log lines for each step.
  - Tests `adhoc_lan` (new, three members in one process) and `debug_menu` (the buttons).
- **Why:** the owner's "next"; the owner lifted the offline-only rule for this tool and
  chose the home-network version.
- **Real or guess or not tested:** the state machine and button rules are read from
  the export and the EBOOT. The PSP's network dialog (firmware) is a port stand-in: look
  and 1 s are made up. Cloud: two copies on one Linux machine joined, the second read
  "01234" from the first and heard its hello. Not tested on Windows yet. Not compared
  with PPSSPP.
- **How to test:** two copies of `chexa-pc --startup --debug-menu`, circle on SYSTEM,
  down 10 times, circle; circle in both, triangle in one, square in the other.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/DESIGN.md`,
  `docs/network-play.md`, `README.md`
- **Known gaps:** what the PSP's dialog shows; the second client context's start; the
  matching state after leaving.

## 2026-12-25: Debug menu SYSTEM > GIM IMAGE VIEWER

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-gim-viewer` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: GIM IMAGE VIEWER (ctor `FUN_08bbe7f0`, update
    `FUN_08bbe15c`): interface picture `id` (start 0x86) as a sprite at (x, y), "ID : %d"
    (0x08c3ca94) at (0, 0); circle / triangle size factor +/- 0.1 (0.3-3); square the clear
    colour (6); L / R the picture (0 floor, 0x2F1 wraps to 0, size reset, factor kept);
    held d-pad moves 1 a frame; select resets; cross ends; clear colour white at start and
    kept after.
  - `src/game/ui.c`: `ui_part_load` (a picture of the parts table, loaded on its own and
    released by the caller), so stepping through 754 pictures doesn't fill the cache.
  - Test `debug_menu`: the viewer's buttons and limits.
- **Why:** the owner's "next" (debug menu tools one at a time).
- **Real or guess or not tested:** read from the export. Not read: blend state, frame
  rate. Cloud run: picture 0x86 on white, grey after square, R steps, cross back to the
  list (on grey). Not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down 9 times,
  circle; square for grey, R / L to step, circle / triangle to size.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `README.md`
- **Known gaps:** see "not read" above.

## 2026-12-25: Debug menu SYSTEM > OKE VIEW

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-view` (on top of PR 255; not merged)
- **What changed:**
  - `src/game/debug_menu.c`: OKE VIEW (ctor `FUN_08bbdf90`, update `FUN_08bbac00`):
    card 0's model at the origin in pose 0 on the debug grid, debug camera (stick), ambient
    0xFF404040 (`FUN_08b17ba4`) and a directional light at (-5, 10, 5) (`FUN_08b17cf4`),
    cross ends.
  - `src/game/battle.c`: the per-OKE model set-up of `scene_load` moved into
    `battle_oke_model_load` (same steps, also used by OKE VIEW).
  - Test `debug_menu`: OKE VIEW opens with body 4 (with the disc), stick turn, cross ends.
- **Why:** the owner chose the faithful two-PR port of SYSTEM > OKE VIEW; this is part 2.
- **Real or guess or not tested:** read from the export and the ctor's machine code.
  `FUN_0885bfd0` clears the OKE's in-battle word (+0xb738) and physics word (+0xb73c),
  so the chips (`FUN_0883eb2c`), energy, weapons and movement don't run: only the idle
  script (pose 0). The earlier plan said the program would run; that was wrong. Not
  read: the scene's cull/depth state (PRIM's used). Cloud run: the OKE's legs at the
  grid line, stick tilts the view. Not tested on Windows yet. Not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down 8 times,
  circle: card 1's OKE (AYA-00) on the grid; stick turns; cross goes back.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `README.md`
- **Known gaps:** see "not read" above.

## 2026-12-25: Debug menu: the root test's save (cards, teams, player name)

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-root-save` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: `root_test_save()` after the new game in
    `debug_menu_start()`, from CRootTest (`FUN_08a60ac8`): cards 0-5 new designs
    (`FUN_089f3dd4` = `hw_new_design`) of bodies 4, 0, 10, 0x10, 5, 7 with names and
    file names read from the EBOOT (`0x08c276a0`, 16 bytes a card), paint pattern 0/0/0/
    1/1/1, status 1/1/1/2/2/2, card 5 private; display word 0 = 1; player name
    (`0x08c27784`); teams 0-15 (`FUN_089f38a0` = `savedata_team_create`) "Team %02d" /
    "Owner %02d"; teams 0-2 cards 0-2 on spots 0/4/8 (checked in the machine code: the
    member index is the card in all three), +0x330 1000/2000/3000, +0x334 1000, status 2
    for 1-2; teams 3-15 card 0 spot 0; story step 0.
  - Test `debug_menu`: the cards, names, teams, player name, display word, story step.
- **Why:** the owner chose the faithful two-PR port of SYSTEM > OKE VIEW, which shows
  card 0's OKE; this is part 1.
- **Real or guess or not tested:** read from the export and machine code. Not ported
  (documented): the CCarnageHeart's own CBattleParam (+0: map size 180, the two teams'
  formations at (-20 / 0 / 20, 0, +-20), land generator defaults, clock seed), the
  words at +0x83560 and +0x8a410 +0x45d90, the briefing pictures and the timer.
  Cloud run: DESIGN from the debug menu shows card 1 (body 4) with its name as "?????@"
  (port's menu text is single-byte only). Not tested on Windows yet.
- **How to test:** `chexa-pc --startup --debug-menu`, down four times, circle on DESIGN:
  card 1 is body 4, cards 1-6 are used.
- **Docs updated:** `docs/mod-features/debug-menu.md`
- **Known gaps:** see "not ported" above.

## 2026-12-25: Debug menu SYSTEM > EFFECT

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-effect-test` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: SYSTEM > EFFECT (ctor `FUN_08bbddac`, update
    `FUN_08bba528`): PRIM's debug camera and grid (now shared helpers), the axis object
    (`FUN_08b21b44`: x red, y blue, z green from `0x08c8d340`) at the effect's point, and
    a CEffectMgr list (`FUN_08b0fe5c` Play with life FLT_MAX, no speed, priority 0; at
    most 0x200). L / R (fresh) pick 0-48 round (`FUN_08b10728`), circle (repeat) plays,
    triangle (fresh, `FUN_08b106d4`) stops all, held d-pad moves the point by the
    frame's time (up / down y; up / down + cross z; else right / left x), cross ends.
    Ended effects dropped as `FUN_08b11050`. "EFFECT %d NUM %d" read from the EBOOT
    (`0x08c3c6d8`) at (16, 16).
  - `src/game/battle.c` / `battle.h`: the effect model drawing split into `fx_put` and
    `fx_state_begin` (same calls as before), plus `battle_fx_model_count`,
    `battle_fx_model_loaded`, `battle_fx_model_done` and `battle_fx_draw_free` for
    effects outside a battle.
  - Test `debug_menu`: EFFECT's start, L / R wrap, play, (disc) the effect ends with its
    motion, held movement incl. up + cross, the 0x200 limit, triangle, cross back. The
    not-ported note check moved to OKE VIEW.
- **Why:** the owner asked for the debug-menu tools one at a time ("next").
- **Real or guess or not tested:** read from the export and machine code. The game's
  30 fps for this tool (CRender +0x4E8 = 2) isn't forced: the port stays at 60 as in
  its battles. The effects use the battle's drawing state (white ambient, lights off),
  an assumption already in battle.c; the scene's 0xFF404040 ambient and light are not
  applied (whether the game's effect draw uses them wasn't read). Cloud run: effects 0,
  1, 16 and 18 play at the marker, NUM counts, the marker moves with held right, the
  stick tilts the view; PRIM's picture is byte-identical before / after the camera and
  grid were shared. Not tested on Windows yet; not compared with PPSSPP (no way into the
  debug menu there).
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down seven
  times, circle on EFFECT, then the buttons in `docs/mod-features/debug-menu.md`.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `README.md`
- **Known gaps:** see the lighting and frame-rate notes above.

## 2026-12-25: Debug menu SYSTEM > CHIP

- **Date:** 2026-12-25
- **Branch and commit:** `claude/project-thread-s2fc7q-chip-test` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: SYSTEM > CHIP (ctor `FUN_08bbdc04`, update `FUN_08bbd294`,
    draw `FUN_08bbd124`): one chip (type 1, exit 0, branch 4, bits 6 and 7 set). Fresh
    presses: left / right type -1 / +1 round 1-0x35 (`FUN_089fcda0`: parameters reset,
    directions and bits 6 / 7 kept), L / R exit / branch direction +1 of 8, triangle
    bit 6, circle the cursor, cross ends. Clear colour 0xFF800000.
  - `src/game/oke_soft.c`: `soft_draw_chip_blank` (`FUN_08a0be68`: tile, face, both
    arrows, the "?" mark when `FUN_089fd378` says so), every picture drawn as the game's
    stand-in for a missing picture: `FUN_08b581c4` with no picture calls the list at
    `0x08c8e0c4`, a 1 x 1 white texture.
  - Test `debug_menu`: CHIP's start state, type wrap, parameters, directions, bit 6,
    cursor, cross back; with the disc, `parts/test/` absent (and `parts/soft/` present).
    The not-ported note check moved to EFFECT.
- **Why:** the owner asked for the debug-menu tools one at a time; the owner chose the
  faithful white blocks over the Edit Chips pictures.
- **Real or guess or not tested:** read from the export and machine code. The pictures
  are looked up by short name (`FUN_08ae33c0`, "sd_chip0.gim") or loaded from
  `parts/test/`, which the pack doesn't have; Edit Chips registers its pictures by whole
  path (`FUN_08a9d0b4`), so the lookup finds none (no short-name registration of these
  names was found). Cloud run: a white 64 x 64 square with the exit bar, L / R / left
  change the bars, cross back. Not tested on Windows yet; not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down six times,
  circle on CHIP, then the buttons in `docs/mod-features/debug-menu.md`.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `README.md`
- **Known gaps:** none known.

## 2026-12-24: Debug menu SYSTEM > FONT, text in four directions

- **Date:** 2026-12-24
- **Branch and commit:** `claude/project-thread-s2fc7q-font-test` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: SYSTEM > FONT (ctor `FUN_08bbda90`, update `FUN_08bbccd4`,
    draw `FUN_08bbc97c`): the text at `0x08c3c74c` (read from the EBOOT at run time) in
    the CStyle the settings make (size s: widths s / 2 and s, height s; spacing; colour;
    the direction as the mode), from the corner the direction starts in, with Draw or
    ClipDraw in the screen's box. Fresh presses: circle direction (of 4), triangle clip,
    square spacing (of 17), R size ((s - 6) % 65 + 8), L colour (of 5), select reset,
    start records the draw into a call list (sceGuStart(1) .. sceGuFinish, drawn with
    sceGuCallList) or drops it, left / right only move the font toward 0 (so it stays
    0), cross ends. Clear colour 0xFF800000.
  - `src/game/font.c`: Draw and ClipDraw rewritten from the game's walks for all four
    layout modes (the jump tables at `0x08c8d148`-`0x08c8d1f4`): pen and line steps,
    the clip checks, the clip box's turn and its "too small" / "0 is no limit" rules
    (`FUN_08b16fac`), characters drawn as quarter-turned sprites (corner = mode), CR LF
    as one new line (`FUN_08b17168`), 、 and 。 allowed to hang past the edge in
    ClipDraw (`FUN_08b1710c`), a character that doesn't fit tried again on the next line,
    and no sprite for a single-byte map entry of 0 (the space; `FUN_08b156a8`). New
    `text_layout` (boxes without drawing) for tests. `text_measure` keeps the port's
    mode-0 measure (now with CR LF as one line).
  - Tests: new `font_layout` (the four directions, CR LF, tabs, wrapping, the end of
    the box, the hanging full stop, the box limits, clip in modes 1-3); `debug_menu`
    (FONT's settings, reset, cross back; the not-ported note check moved to CHIP).
- **Why:** the owner asked for the debug-menu tools one at a time.
- **Real or guess or not tested:** read from the export and the EBOOT's machine code
  (the mode jump tables and the char draws from the disassembly). Cloud runs: the four
  directions, clip on, red and bigger text, START freezes the picture (pixel-identical
  after R / L presses) and unfreezes, select resets, cross back. Other text screens
  (OKE Configuration with its help line, the hardware menu, the story's chapter page)
  are pixel-identical to main. Not tested on Windows yet; not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down five times,
  circle on FONT, then the buttons in `docs/mod-features/debug-menu.md`.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/screens.md`, `README.md`
- **Known gaps:** the game's Draw out sizes leave out the last spacing; the port's
  don't (unchanged, not compared). Two half-width katakana (ｶ, ｸ) show as € and §: the
  font sheet's glyphs at those places, as read.

## 2026-12-24: Debug menu SYSTEM > SPRITE

- **Date:** 2026-12-24
- **Branch and commit:** `claude/project-thread-s2fc7q-sprite-test` (not merged)
- **What changed:** `src/game/debug_menu.c`: SYSTEM > SPRITE (ctor `FUN_08bbd880`,
  update `FUN_08bb9ba4`): `title/logo_a.gim` as two CSpriteObjects (`FUN_08b210d4`):
  at (16, 16) z 16 drawn at half size, and at (0, 0) z 18, colour 0x80FFFFFF, the
  picture's middle half (from w / 4, h / 4) drawn at full size; the sprite list draws
  by z, smaller first (`FUN_08b20ddc`), each with sceGuSpriteMode + sceGuDrawSprite
  (`FUN_08b212d8`, `FUN_08b776b0`). Clear colour 0x800000 (kept, as MODEL's). Cross
  ends it. Test `debug_menu` (opens, loads the picture with the disc, d-pad/circle
  stay, cross back; the not-ported note check moved to FONT).
- **Why:** the owner asked for the debug-menu tools one at a time.
- **Real or guess or not tested:** read from the export and the EBOOT's machine code
  (vtables by the ctor's relocations, the sprite list's z sort from the disassembly).
  Not read: the blend state (port: CPicture's default, alpha). Cloud run: both logos
  as described, cross back. Not tested on Windows yet; not compared with PPSSPP.
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down twice,
  circle on SPRITE, cross to go back.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `README.md`
- **Known gaps:** none known.

## 2026-12-21: Debug menu SYSTEM > PRIM, Bezier patches in the GE

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-prim-test` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: SYSTEM > PRIM (ctor `FUN_08bbd78c`, update `FUN_08bb9f0c`):
    `common/simple.gmo` models 0-3 (cube, pyramid, Bezier sphere, wire box) at x -4, 0, 4,
    8, unlit, patch division 4 x 4 (`FUN_08b2233c`); a 16 x 16 grid of unit white lines
    (`FUN_08b21bfc`); a camera 16 back (`FUN_08b0efe8`) that the stick turns by the
    frame's time about x (vertical) and y (horizontal) past 0xA0 / below 0x60 after the
    menus' dead zone (`FUN_08b0eeb4`, `FUN_08b1ed50`); 30-degree field, near 1, far 1000.
    Cross ends it.
  - The clear colour: MODEL sets 0x800000 (`FUN_08b2027c`) and nothing sets it back, so
    the menu and later tools are now drawn on dark blue after MODEL, as the game.
  - `src/game/gmo.c`: `gmo_load_model` (one model block of a multi-model file,
    `FUN_08b09d54`'s index) and the `0x806A` patch draw (`sceGuDrawBezier`).
  - `src/platform/ge.c`: `BEZIER` patches (`do_bezier`: cubic, `PSUB` steps, `PPRIM`
    kind); `prim_begin` split out of `do_prim`. `src/platform/gu.c`: `sceGuDrawBezier`.
  - Tests: `gu` (a patch's curved edge), `debug_menu` (PRIM opens, 4 shapes with the
    disc, stick turns and dead zone, cross back; MODEL's clear colour kept).
- **Why:** the owner asked for the debug-menu tools one at a time.
- **Real or guess or not tested:** read from the export and the EBOOT (stick axes from
  the pad object's vtable to `0x...3188` Lx / `3189` Ly, written from
  `sceCtrlReadBuffer`). Not read: the two model flags cleared after loading
  (`FUN_08b09e78`), the pass's cull state (port: none). Lit Bezier patches blend lit
  control colours (a simplification; PRIM draws unlit). Cloud run: shapes, grid, stick
  turns, cross back. Not tested on Windows yet; not compared with PPSSPP (no way into
  the debug menu in the retail game).
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, down, circle on
  PRIM; I / J / K / L turn the view; cross goes back. `ctest -R "gu|debug_menu"`.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `docs/graphics.md`,
  `docs/controls.md`, `README.md`
- **Known gaps:** spline patches still unsupported.

## 2026-12-21: README known gaps refreshed (docs)

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-readme-gaps` (not merged)
- **What changed:** `README.md` Known gaps: the battle line no longer says OKEs show
  their body's default weapons (PR 187: battle uses the card's weapons) and says what
  was compared with PPSSPP in gap 2; the "Snapshot guide line" is named as what it is
  (OKE Configuration's top-menu key guide, "Rotate Camera", `FUN_088be348`, see
  `docs/screens.md`).
- **Why:** stale lines found at the end of gap 2.
- **Real or guess or not tested:** docs only.
- **How to test:** nothing to run.
- **Docs updated:** `README.md`

## 2026-12-21: The red light (script command 0x20C) is unused (docs, gap 2)

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-red-light` (not merged)
- **What changed:** `docs/battle.md` (effects row): `FUN_08848c40` traced to body
  script command 0x20C (red directional light for n seconds, sine fade); no body
  script on the disc uses 0x20C, 0x20D or 0x210 (scan of bodies 0-36, a temporary
  probe not committed). No code change.
- **Why:** gap 2 item 13, "red muzzle light": found only by reading the code in
  the PR 190 work, not seen in PPSSPP.
- **Real or guess or not tested:** read from the export and the EBOOT's machine
  code; the scan read the port's parsed scripts.
- **How to test:** nothing to run.
- **Docs updated:** `docs/battle.md`
- **Known gaps:** none.

## 2026-12-21: Debug menu SYSTEM > MODEL

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-model-test` (not merged)
- **What changed:** `src/game/debug_menu.c`: SYSTEM > MODEL (ctor `FUN_08bbd6a4`,
  update `FUN_08bb9248`; its vtables at splat 0x49bdf8 + 0x2530 / 0x2560, found by the
  ctor's relocations). It reads `model.txt` (`CStrRead` `FUN_08b0f2a8`); the disc has no
  such file, so the game goes straight to its viewer with no model: a screen cleared to
  0x800000 that cross (a fresh press) ends. The port does the same and logs whether the
  file was found. Test `debug_menu` (opens, d-pad/circle stay, cross back); docs page.
- **Why:** the owner asked for the debug-menu tools one at a time.
- **Real or guess or not tested:** read from the export; `model.txt` is not in the
  disc's pack (checked with `tools/chexa_pack.py list`). Cloud run with the disc: dark
  blue screen, cross back. Not tested on Windows yet.
- **How to test:** `chexa-pc --startup --debug-menu`, circle on SYSTEM, circle on MODEL,
  cross to go back.
- **Docs updated:** `docs/mod-features/debug-menu.md`, `README.md`
- **Known gaps:** the list and the model viewer a `model.txt` would open aren't ported.

## 2026-12-21: OKEs start 16 clear of scenery and each other (gap 2)

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-start-apart` (not merged)
- **What changed:** `src/game/battle_sim.c` placement (`FUN_08869a28`): your team
  first, then the enemy, member order; a place under 16 from a scenery object or an
  OKE placed before moves 16 back from the middle (under half the size - 32 from the
  middle line) else 16 to the game's +x, until clear. `src/game/battle.c`: new
  `scene_load_map` (land and map models) and `scenery_start` run before
  `battle_sim_start`, as the game makes its stage objects (`FUN_0886936c`) before
  placing. Test `battle_map_size` (two small-arena cases + a scenery case).
- **Why:** gap 2 item 12: Windows recording (`radar_mate_*.csv`): on arenas of size
  90 and 126 PPSSPP's mate on spot 1 started behind the leader (16, 26) / (0, 46); the
  port put it at (0, 10) / (0, 14), between the leader and the enemy, so the radar
  showed it in front. The radar itself was right on both.
- **Real or guess or not tested:** read from the export; the test reproduces
  PPSSPP's places exactly. Not tested on Windows yet.
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --map-size -v`
- **Docs updated:** `docs/battle.md` (teams and spawn positions)
- **Known gaps:** the port's scenery is the nature list only; the built map's pieces
  the game also lists aren't checked.

## 2026-12-21: A body in the air keeps its world height over uneven ground (gap 2)

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-ledge-leap` (not merged)
- **What changed:** `src/game/oke_script.c`: after each physics step's move and
  foot step, `physics_step` reads the ground under the new place
  (`OkeMotion.ground_fn`, set by `battle_sim.c` to the battle's ground) and takes its
  change off `h`, so the body's world height stays as the game keeps it (`+0x74`,
  `FUN_0884df08`, ground from `FUN_08840018`). `battle_hash.c` skips the two new
  pointers. Test `battle_lunge` "ledge leap".
- **Why:** gap 2 item 10, Windows recording (`attack_far_*.csv`): PPSSPP's first
  Attack Far took off 0.117 above the ground it landed on and landed one game frame
  later and 1.955 further; the port's leap was the same on any ground.
- **Real or guess or not tested:** read from the export. Cloud test only. Not tested
  on Windows, not compared with PPSSPP yet.
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --lunge -v`
- **Docs updated:** `docs/battle.md` (the attack lunge)
- **Known gaps:** pushes from contacts and walls (outside the step) still keep the
  height over the ground; not traced in the game.

## 2026-12-21: The sight's mark keeps its pitch when the mount can't reach the point (gap 2)

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-held-pitch` (not merged)
- **What changed:** `src/game/battle_sim.c`: the sight's held pitch (`+0x4` flag,
  `+0x20` pitch) and second mark (`+0x80`). `update_turret` sets `Oke.pitch_held`
  when an aimed mount's pitch to the sight's point is on one of its limits, unless
  its pitch to the second mark is off both (`FUN_088509bc` → `FUN_0883c9a0`); cleared
  for Firing Direction. `sight_tick` eases the mark after the point at the held
  pitch while it is set (else `held_pitch` follows the sight's pitch), and the second
  mark after the point at the sight's own angles (`FUN_0884a4d8`). New helper
  `mount_pitch_to` (the `FUN_0887f078` pitch, shared). Test `battle_uphill` "held
  sight pitch" (body 7 slot 2: mark tops at 28 when the target jumps to 90 high;
  without the held flag 94).
- **Why:** gap 2 item 9, Windows recording (`backmount_sight_*.csv`): on bodies 7
  and 16 (Avalanche in the backward slot 2) PPSSPP's mark ran away along the
  ground once the lead lifted the point, while the port's climbed straight up, so
  body 16's drone launch (turned 45° towards that point) went up in the port and
  down in PPSSPP. Bodies 9, 13, 21 and 24 already matched PPSSPP's launches.
- **Real or guess or not tested:** read from the export. Not tested on Windows, not
  compared with PPSSPP yet.
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --uphill -v`
- **Docs updated:** `docs/battle.md` (lock-on and gun sight)
- **Known gaps:** the game sets the flag in the mount loop of every mount it aims;
  the port aims only the readied and firing slots (as before).

## 2026-12-21: A fire chip naming its weapon puts the sight's mark straight on the target (gap 2)

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-sight-start` (not merged)
- **What changed:** `src/game/battle_sim.c`: new `Oke.sight_script`, the aim script
  the sight holds (`+0x14`). Shoot Reticle, Select and Fire and Firing Direction with
  weapon 1-5 set it and the snap flag when it differs (`FUN_0883bf74` / `_bfd0` /
  `_c034` → `FUN_0883af30`); with weapon 0 it takes the readied weapon's without a
  snap. It is cleared each sight frame the weapon layer plays no aim or fire script
  (`FUN_0884a8d4`), and `aim_hold` now snaps on it (`FUN_0883ae20`) instead of on the
  weapon layer's script. Test `battle_uphill` "fire chip snap" (mark on the target on
  its first move; without the fix 164 away).
- **Why:** Windows, PR 242 run (Avalanche on body 31, pad-held Shoot Reticle at the
  body 25 flyer): PPSSPP's mark sits on the flyer from the first sight frame, the
  port's slid in from 20 off over about 5 frames, so the mount's first frames differed.
- **Real or guess or not tested:** read from the export. Not tested on Windows, not
  compared with PPSSPP.
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --uphill -v`
- **Docs updated:** `docs/battle.md` (lock-on and gun sight)
- **Known gaps:** the port's fire-in-progress stand-in (`firing`) counts as an aim
  or fire script for the clearing test.

## 2026-12-21: The sight's pitch takes no extra while the yaw stands still (gap 2)

- **Date:** 2026-12-21
- **Branch and commit:** `claude/project-thread-s2fc7q-middle-drone` (not merged)
- **What changed:** `sight_tick` in `src/game/battle_sim.c`: the pitch's momentum
  extra (up to 50% of the gap) now applies only when this frame's YAW step has the
  pitch step's sign, as `FUN_0884a1c8` reads `+0x68` (the yaw's step) for the pitch
  too. The port had taken that for a decompiler slip and used the pitch's own step.
  Test `battle_uphill` "sight pitch without yaw turn" (5 steps, each exactly half the
  gap or the 30 degree limit; without the fix 4 of 5 carry an extra).
- **Why:** gap 2 item 7. Windows (Avalanche on body 31, manual triangle held, at the
  body 25 flyer straight ahead): PPSSPP's sight pitch went 15.25 -> 45.25 (the limit)
  -> 57.91 -> 63.49, exactly half the gap with no extra; the port's overshot under the
  Shoot Reticle lead, so its mark ran up and back towards the shooter and the
  Avalanche mount turned up sooner. The first drone of each run then launched 0.77-0.85
  of the way up against PPSSPP's 0.39-0.78, and rested further forward (the "middle
  drone").
- **Real or guess or not tested:** read from the export and matched to PPSSPP's
  recorded pitch steps. Not tested on Windows, not compared with PPSSPP after the fix.
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --uphill -v`
- **Docs updated:** `docs/battle.md` (lock-on and gun sight)
- **Known gaps:** the port's weapon script started 6 frames later than PPSSPP's in
  the Windows runs; most likely the test's press timing, not proven.

## 2026-12-20: A mine's volley moves in the frame it is shot (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-dispenser-order` (not merged)
- **What changed:** `shots_frame` in `src/game/battle_sim.c` runs every mine (its
  30 Hz `mine_tick`, which shoots the volleys) first and the bullets after, as the
  game's scene frame runs the dispensers (`FUN_08815c54`) before the bullet manager
  (`FUN_088125e0`). Before, one loop ran the table in slot order, so a volley's
  children that landed in slots below the mine didn't move until the next frame.
  Test `battle_avalanche` "volley from the last slot" (12 children, 0 left unmoved;
  without the fix all 12 wait).
- **Why:** Windows (main bc59a2e, Avalanche on the body 25 flyer, 36 battles): the
  later bomblets on a downed flyer came 2+ frames after the first in 17 of 44 port
  falls against 1 of 16 in PPSSPP; each later hit restarts the fall, so multi-hit
  falls ran about 1.5 frames longer. The down timer rules themselves match the game.
- **Real or guess or not tested:** order read from the export (the scene frame calls
  `FUN_08815c54` then `FUN_088125e0`). Not tested on Windows, not compared with PPSSPP.
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --avalanche -v`
- **Docs updated:** `docs/battle.md` (aerial mines)
- **Known gaps:** children made by a bullet's split during the bullet pass still
  depend on slot order (the game's bullet list order wasn't traced).

## 2026-12-20: Body 11 time down checked against PPSSPP (gap 2, docs only)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-body11-docs` (not merged)
- **What changed:** `docs/battle.md` ("Knock-down ragdoll") records that body 11's
  long downs happen in PPSSPP too. No code change.
- **Why:** an early small set made PPSSPP look like 17-21 frames every time; 33
  PPSSPP falls show 16-48 frames, the long ones when the body isn't sunk at 0.5 s,
  as in the port.
- **Real or guess or not tested:** measured on Windows (PPSSPP memory, port logs).
- **How to test:** nothing to run (docs only).
- **Docs updated:** `docs/battle.md`
- **Known gaps:** none found for this item.

## 2026-12-20: Wall bounce of downed bodies checked against PPSSPP (gap 2, docs only)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-wall-bounce` (not merged)
- **What changed:** `docs/battle.md` ("Knock-down ragdoll") records why the port's
  wall bounce looked weak (0.32-0.37 against 0.47-0.52) and the corrected numbers.
  No code change.
- **Why:** a PPSSPP memory dump showed its speeds were read after the next ragdoll
  step (which holds one frame of the wall push); the port's were read before it.
  Read at the same point the port keeps nearly PPSSPP's speed.
- **Real or guess or not tested:** measured on Windows (port and PPSSPP) and in the
  cloud; the wall code was compared with the export step by step.
- **How to test:** nothing to run (docs only).
- **Docs updated:** `docs/battle.md`
- **Known gaps:** walkers 0.03-0.05 lower, hovering body 17 about 0.07 higher (small
  sets, not traced); the port's push length not compared.

## 2026-12-20: Low-gravity floats checked against PPSSPP (gap 2, docs only)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-lowg-docs` (not merged)
- **What changed:** `docs/battle.md` ("Knock-down ragdoll") records the Windows
  comparison on map 07 (gravity 19.6). No code change.
- **Why:** knocked-down walkers floated for a long time on stage 7 and looked like a
  port bug. PPSSPP floats too, longer (198 and 151 frames against the port's 144).
- **Real or guess or not tested:** measured on Windows (port and PPSSPP). The median
  time down (31 PPSSPP / 43 port) and the wall bounce (0.52 / 0.37) still differ;
  not traced.
- **How to test:** nothing to run (docs only).
- **Docs updated:** `docs/battle.md`
- **Known gaps:** the weak wall bounce (also at normal gravity, 0.47 / 0.32).

## 2026-12-20: Aerial drones move before they damp (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-drone-damp` (not merged)
- **What changed:** `aerial_mine_tick` in `src/game/battle_sim.c` moves the aerial
  mine by its velocity inside its 30 Hz frame, then damps the push across the ground
  (x0.95), then checks the height and searches, as `FUN_088167a8` does. Before, the
  damping came first and the move happened afterwards in `shots_frame`. Test
  `battle_avalanche` "glide" (velocity x 20 frames; old order x 19).
- **Why:** Windows (PR 236 run): every port drone rested exactly 0.95 of PPSSPP's
  distance from the launch (42.9 vs 45.1 and 33.0 vs 34.7 units), so the volleys
  started from the wrong places.
- **Real or guess or not tested:** read from the export. Not tested on Windows, not
  compared with PPSSPP. Mines now move in 30 Hz steps (as ground mines already did).
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --avalanche -v`
  (the "glide" line says 20.00 frames' worth).
- **Docs updated:** `docs/battle.md` (aerial mines)
- **Known gaps:** a launch whose muzzle points up rests where its pitch sends it; one
  PPSSPP shot (run av1, drone 1) rested 6 units further out than the port's, which
  this doesn't explain (pose at the moment of the shot, not traced).

## 2026-12-20: Mines and drones launched along the muzzle in 3D (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-mine-launch` (not merged)
- **What changed:** `fire_at` in `src/game/battle_sim.c` throws a dispenser's mine
  (ground mines and aerial drones such as Avalanche) along the shot's muzzle direction
  in 3D (`gun_shot_dir`, the same one a gun's bullet gets, its spread drawn once),
  instead of level at the target. The mine's turn (`mine_dir`) is that direction's
  part across the ground. Without the skeleton it stays level, as before.
  `tests/battle_test.c` (`--avalanche`) adds "launch along the muzzle": 5 bodies fired
  through the chips, each mine's first velocity checked against its muzzle. The weapon
  sweep's muzzle check allows a ground mine that lands in its first frame (body 24's
  slot 3 mount throws it down from 1.3 over the ground) one frame's throw from the
  muzzle, as a stopped mine can't be traced back along its velocity.
- **Why:** PPSSPP's Avalanche drones leave at different pitches and rest at different
  heights (y about -10, -4 and 1.5 in the Windows run), so they fire at different times.
  The port's all left level with the same speed, rested within a unit of each other
  and fired together. `FUN_08851d30` passes the gun's muzzle matrix (`local_470`) to
  the launch `FUN_08815948`, which multiplies its third row (`+0x20`) by the
  dispenser's speed (`+0x2c`).
- **Real or guess or not tested:** read from the export. Not tested on Windows, not
  compared with PPSSPP. The check runs with fire setting 2 (no spread). Some bodies'
  Avalanche mounts point back and down (bodies 7, 9, 13, 16, 21, 24 in slot 2): the
  drones now leave backwards, as the game's code reads; that follows the port's
  mount bone matrix, which wasn't compared with the game's for these slots.
- **How to test:** `CHEXA_DISC=... ./build/pc-m32/chexa-battle-test --avalanche -v`
  (the 5 "launch along the muzzle" lines; without the fix all say FAIL).
- **Docs updated:** `docs/battle.md` (mine dispensers, aerial mines),
  `docs/battle-coverage.md` (ground mine "throw is level" removed)
- **Known gaps:** PPSSPP comparison of the volley timing still to do.

## 2026-12-20: A new random battle seed each battle (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-battle-seed` (not merged)
- **What changed:** `BattleSetup` gains `battle_seed_set` / `battle_seed` (CBattleParam
  `+0x6d0`); `resolve_stage` draws it (`SDL_rand_bits`) for every battle the menus set
  up, and `battle.c` seeds the battle's random numbers with it. `replay.c` loads
  replays saved before the field (their setup ends at the land seed).
  `tests/battle_rules_test.c` covers both replay sizes.
- **Why:** Windows (PR 232) had the port's downed flyers stay down 31 frames where
  PPSSPP's took 15-24. The ragdoll's timer code matches the game; the port's seed came
  from the enemy leader's name and the map, so the same 1-in-8 "heavier fall" came up
  in 12 of 16 one-hit falls (PPSSPP: 1 of 4). The game seeds each battle from the clock (`FUN_08b04698`,
  `FUN_0887e46c`, `FUN_0885ecd4`).
- **Real or guess or not tested:** read from the export. Cloud: two runs of the same
  story battle logged different seeds. Not tested on Windows, not compared with PPSSPP.
  The game's Restart wasn't traced (the port keeps the seed for a restart).
- **How to test:** `./build/pc-m32/chexa-battle-rules-test -v`; in the game the log
  shows `[battle-menu] battle seed 0x...`, different each battle.
- **Docs updated:** `docs/battle.md` ("Knock-down ragdoll", unverified points)
- **Known gaps:** scripted Windows comparisons no longer repeat the same dice run to
  run (compare by statistics).

## 2026-12-20: Knock-down ragdoll: scenery contacts with a downed body (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-ragdoll-scenery` (not merged)
- **What changed:** `src/game/battle_sim.c` `scenery_downed`, called from
  `scenery_contact_frame` for a body that is down: the game's downed branch of
  `FUN_08865a2c` (corners of each hit box in the object box's frame, `FUN_08b0b3a4` /
  `FUN_08b0b1b0` / `FUN_08b0b24c`, impact `FUN_08a38a04`, push `FUN_08a38ae0` with 0).
  `tests/battle_test.c` `battle_ragdoll` case 10.
- **Why:** downed bodies flew through scenery (left open after part 4).
- **Real or guess or not tested:** read from the export; the face normals from the
  EBOOT (`0x08c8d0a0`). Not tested on Windows, not compared with PPSSPP. Case 10 fails
  without the change.
- **How to test:** `./build/pc-m32/chexa-battle-test --ragdoll -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` ("Knock-down ragdoll")
- **Known gaps:** `+0xaf10` (`FUN_0883e290`, reader not found).

## 2026-12-20: Knock-down ragdoll, part 4: OKE contacts with a downed body (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-ragdoll-contacts` (not merged)
- **What changed:** `src/game/battle_sim.c` `contact_frame` follows `FUN_08865a2c` /
  `FUN_088628f0`: a body that is down (`+0xb6ac` 2) gets no plain push, contact normal
  or random number; its ragdoll is pushed away from the other OKE (`FUN_08a38ae0`) and,
  when the two close in, takes an impact at the first OKE's touching box centre facing
  the other way (`FUN_08a38a04`). Also from the same code: boxes without a bone are
  left out of the touch test, and the on-top fallback direction is the relative
  velocity with the game's sign. `tests/battle_test.c` `battle_ragdoll` case 9.
- **Why:** owner's four-part ragdoll plan (part 4).
- **Real or guess or not tested:** read from the export (`FUN_088628f0`, its caller,
  `FUN_08b0bec4`, `FUN_08a38ae0`, `FUN_08a38a04`). Not tested on Windows, not compared
  with PPSSPP. Case 9 fails without the change (no push on the downed body).
- **How to test:** `./build/pc-m32/chexa-battle-test --ragdoll -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` ("Knock-down ragdoll", contact and barricade rows)
- **Known gaps:** scenery contacts with a downed body (traced, not ported); `+0xaf10`.

## 2026-12-20: Knock-down ragdoll, part 3: hits on a downed body, landing damage (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-ragdoll-hits` (not merged)
- **What changed:** `src/game/ragdoll.c` `ragdoll_hit` (`FUN_08a38800`): an impulse of
  (70 + 30 f (1 - w)) x m x 0.5 along the knock-back at the hit bone, the down timer
  restarted, the mode set again as a fall. `battle_sim.c` `receive_hit`: a knock on a
  body that is down (`FUN_08843ce8`, `+0xb6ac` 2) calls it instead of being ignored;
  `rag_frame` takes each step's landing level (1-5) off the HP (`FUN_08840998` ->
  `FUN_0883d7f4`). `tests/battle_test.c` `battle_ragdoll` cases 7-8.
- **Why:** owner's four-part ragdoll plan. Windows (PR 230/231): PPSSPP pushes a
  downed flyer on every hit (top speed 98-235) and takes about 4-7 HP a fall.
- **Real or guess or not tested:** read from the machine code. Not tested on Windows,
  not compared with PPSSPP. Cloud: all tests pass except the known cloud-only failures.
- **How to test:** `./build/pc-m32/chexa-battle-test --ragdoll -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` ("Knock-down ragdoll", hits row)
- **Known gaps:** OKE contacts with a downed body (part 4); `FUN_08861d34` and
  `FUN_0883e290` (not read).

## 2026-12-20: Knock-down ragdoll, part 2: ground contacts, every body uses it (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-ragdoll-ground` (not merged)
- **What changed:** `src/game/ragdoll.c`: the box corners meet the ground
  (`FUN_08a3cbf4` with `FUN_08a391a8` / `FUN_08a39334`): impulses with 0.4 bounce and
  0.7 friction on the whole body, the part forces and torques they give, no gravity on
  a touching part, the 100000 x depth x dt^2 hold, the lift above 0.1 deep, the sunk /
  contact / down-timer / hard-hit flags. `ragdoll_step` takes the ground.
  `src/game/terrain.c` `terrain_normal` (the cell triangle's plane, `FUN_08860018`),
  `battle.c` passes it as `Battle.ground_normal`. `battle_sim.c`: every body's
  knock-down now runs the ragdoll (the 2.5 s stand-in stays only for a body without a
  skeleton), and the stand-in ground clamp is gone. `tests/battle_test.c`:
  `battle_ragdoll` knocks down a ground body and every body on flat ground;
  `battle_keep_target`'s Attack case turns Knock Down off (A was hit and its ragdoll
  threw it out of the 50 units the case is about).
- **Why:** owner's four-part ragdoll plan; walkers and hovers kept a 2.5 s tilt.
- **Real or guess or not tested:** read from the machine code. Not tested on Windows,
  not compared with PPSSPP. Cloud: all 37 bodies come to rest and stand up in
  0.57-1.03 s; all tests pass except the known cloud-only failures.
- **How to test:** `./build/pc-m32/chexa-battle-test --ragdoll -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` ("Knock-down ragdoll", hit and contact rows)
- **Fix after the first Windows test:** PPSSPP bounced downed bodies off the
  barricade, the port let them fly out (176.5 from the middle against 90.6). Now the
  barricade wall code (`FUN_08865a2c`) pushes a downed body's ragdoll
  (`FUN_08a38ae0`) and bounces it off the wall when it moves outward (`FUN_08a38a04`,
  the same impulse as the ground). `battle_ragdoll` case 6: 88.0 with it, 108.1
  without.
- **Known gaps:** hits on a downed body and landing damage (part 3), OKE contacts
  (part 4).

## 2026-12-20: Knock-down ragdoll, part 1: flyers are thrown and hover (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-ragdoll` (not merged)
- **What changed:** new `src/game/ragdoll.c` / `ragdoll.h`: the game's `CRagdoll`
  set-up (parts, masses, inertia, locked axes), start (throw 70-100 by damage, x 1.5
  one time in 8, 720 degrees a second spin), free-flight step (forces, RK4 body step,
  caps, damping, flyer lift and upright pull, joint drive) and rest (yaw and get-up
  script). `src/game/battle_sim.c`: a flyer's knock-down now starts the ragdoll
  (`rag_begin`), the ragdoll steps once a 30 Hz frame while down (`rag_frame`), and the
  OKE stands up the frame after it settles (`rag_end`, `FUN_0883e8a8`). `battle.c`:
  the stand-in tilt is skipped while the ragdoll runs. `tests/battle_test.c`: new
  `battle_ragdoll`.
- **Why:** in PPSSPP a knocked-down flyer is thrown, sinks and is down 15-30 frames;
  the port kept it level for 2.5 s, so the Avalanche volleys and the 185 mm chest-plate
  hits came out differently. Owner chose a four-part port (2026-12-20).
- **Real or guess or not tested:** read from the machine code. The root bone's place,
  the height after a flyer stands up and the random numbers are unverified (see
  `docs/battle.md`). Not tested on Windows, not compared with PPSSPP. Cloud: all tests
  pass except the known cloud-only failures (io_disc, story_steps, music_decode,
  movie_skip).
- **How to test:** `./build/pc-m32/chexa-battle-test --ragdoll -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` (new "Knock-down ragdoll" section, hits rows)
- **Fix after the first Windows test:** the start now reads every part's place from
  the skeleton bone again (`FUN_08a3ba3c` reads bone `+0x30` into `+0x2a0`); the first
  build kept the root's world place from the last fall, so every repeat knock-down
  threw the flyer 429-1441 units in one frame. `battle_ragdoll` now knocks the same
  flyer down twice (504 units in a frame without the fix, 3.3 with it).
- **Known gaps:** flyers only. Ground contacts (part 2), hits on a downed body and
  landing damage (part 3) and OKE contacts (part 4) aren't ported; walkers and hovers
  keep the 2.5 s stand-in.

## 2026-12-20: Every hit knocks a flyer down, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-flyer-knock` (not merged)
- **What changed:** `src/game/battle_sim.c` `receive_hit`: the knock-down choice follows
  `FUN_0884d284`. Any hit knocks a flyer (move type 4) down; a big hit always knocks
  down a body off the ground that neither hovers nor flies. The game's extra random draw
  for the heavier fall is made (unused by the stand-in). With Knock Down off, a hit that
  would knock down flinches instead, unless the body is a flyer or off the ground and
  not hovering. `tests/battle_test.c`: `battle_hit_reactions` case 6 (a small hit on
  body 25, with and without Knock Down off); `battle_fire_turn`'s aim-point case now
  ends the shots before they hit, so a random flinch can't move the target's boxes.
- **Why:** Windows recording of the Avalanche against the still flyer (body 25):
  per-hit damage and bomblet counts matched PPSSPP, but PPSSPP's flyer was knocked down
  by all 40 hits that found it standing (the port's 10 of 59). Staying level, the port's
  flyer let waiting drones fire together (4.07 volleys by 15 s against 1.80), so the
  damage came sooner.
- **Real or guess or not tested:** read from the game's code. Not tested on Windows,
  not compared with PPSSPP. Cloud: case 6 fails on main and passes now; all battle tests
  pass.
- **How to test:** `./build/pc-m32/chexa-battle-test --hit-reactions -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` (hit reactions row)
- **Known gaps:** the fall itself is still the port's 2.5 s stand-in. In PPSSPP the
  ragdoll throws the flyer 8-70 units, its height swings about 13 over 2 s and it is
  down 15-30 frames; the port keeps it level. That is the parked ragdoll item, and may
  leave the volley timing different.

## 2026-12-20: The lead uses the target's averaged velocity (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-lead-speed` (not merged)
- **What changed:** `src/game/battle_sim.c` `lead_velocity_frame`: each game frame an
  OKE's place goes into a ring of 10, and its lead velocity (`Oke.lead_v`, game
  `+0xaf80`) is the last 9 steps / 9 x 30 x its main script's factor (table
  `0x08bd1a28`, 0x5b while knocked down). `aim_point` leads by it in 3D. `tests/battle_test.c`:
  `battle_fire_turn` checks the velocity for a walk, a hit reaction and a knocked-down body.
- **Why:** Windows recording (body 27, PR 227): shot 5 left 0.43 degrees off PPSSPP's;
  the port led by the last frame's move x 30. A trial of the average (factor 1) brought
  it to 0.07 degrees but still led too far; the factor (0.3-0.5 while a hit reaction
  plays, 0.1 knocked down) was read for this change from the machine code at the end of
  `FUN_08851d30` (0x08854468 onwards).
- **Real or guess or not tested:** read from the game's code. The order is a port
  choice: the game stores the place at the end of each frame, the port at the start of
  the next frame's sight part (same place). Not tested on Windows, not compared with
  PPSSPP. Cloud: the new checks pass (the field is new, so they can't run on main); all
  battle tests pass.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` (aim point section)
- **Order fix (second commit):** the velocity is refreshed for every OKE before any
  OKE's sight runs. At first it ran inside each OKE's own sight step, so OKE 0 led OKE 1
  with a value a frame old. Windows (PR 228 as first pushed): shot 5 yaw 41.16 against
  PPSSPP's 41.24; a trial of this order gave 41.25 / 41.24, the sight point within 0.03
  in frames 60-74 and the mount yaw within 0.010 degrees. The game's +0xaf80 matched
  the port's lead_v within 0.06 a second (factors 1 and 0.1 seen; 0.3-0.5 and 0 not
  seen in PPSSPP).
- **Known gaps:** `Oke.vel_x/vel_y` (the speed shown in km/h, the parts' push) are
  unchanged. No cloud test checks the order between OKEs.

## 2026-12-20: The sight aims at the target's body boxes, not its place (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-sight-boxes` (not merged)
- **What changed:** `src/game/battle_sim.c` `aim_point` now gives the target's aim
  point in all three coordinates (the centre of its BODYBONE boxes, or of its sight
  location's mount, `FUN_0883e2c4`); `sight_tick` and `shot_target` (Select and Fire)
  use it for x and y as well as the height. With a lead, the flight time is the 3D
  distance from the firing slot's muzzle / speed, and the point stays above the ground.
  `tests/battle_test.c`: `battle_fire_turn` checks body 27's sight point.
- **Why:** Windows recording of body 27's gun mounts (body27_turret_ppsspp.csv /
  body27_turret_port.csv): `FUN_088509bc` matched PPSSPP, but the sight point it aims at
  was 0.255 off (the target's place, not its box centre), so shot 3 left 0.089 degrees
  off and every later hit landed elsewhere.
- **Real or guess or not tested:** read from the game's code. A Windows trial of the same
  change (x and y only) matched PPSSPP: shot 3's yaw 43.43, hits on frames 46/70/108,
  shot 9 missing, pushes 47.1/12.2/26.0 (PPSSPP 47.4/12.2/26.0), resting heading 39.995
  (PPSSPP 40.005). The lead part (3D distance from the muzzle) wasn't in that trial: not
  tested on Windows. Cloud: the new check fails on main (0.101 off) and passes now; all
  battle tests pass.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` (aim point section)
- **Known gaps:** the lead uses the target's ground velocity only (no climb or fall).
  Shot 5 in that recording still leaves 0.42 degrees off PPSSPP's while the target
  reacts to a hit (sight point up to 1.4 off, frames 63-71); not traced.

## 2026-12-20: Bullets move once a game frame, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-shot-frames` (not merged)
- **What changed:** `src/game/battle_sim.c`: the bullet and mine loop is now
  `shots_frame`, run once per 30 Hz game frame with a 1/30 s step (`Battle.shot_clock`),
  after the OKEs have fired (`FUN_088689c8` order). A bullet's slowing (`+0x18` a second)
  now comes before its move, like its fall (`FUN_088125e0`). `tests/battle_test.c`:
  `battle_muzzle` checks that each new shot is first seen 1/30 s old; `battle_ground_shots`
  and `battle_shell_gravity` allow steps where the bullets don't move.
- **Why:** Windows recording of each bullet's flight (bullets_ppsspp.csv /
  bullets_port.csv, body 27): the port moved a new shot only 1/60 s in its first frame,
  so it stayed 4.4-4.6 units behind PPSSPP's and some hits came a 60 Hz step late.
- **Real or guess or not tested:** frame order and drag order read from the game's code.
  A Windows trial build with 30 Hz bullets hit on frames 46, 70 and 108, the same as
  PPSSPP, but its 9th shot also hit where PPSSPP's (and main's) missed; not traced.
  Cloud: `battle_muzzle` fails on main (26 of 26 shots 1/60 s old) and passes now; all
  battle tests pass. Not tested on Windows with this commit, not compared with PPSSPP.
- **How to test:** `./build/pc-m32/chexa-battle-test --muzzle -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` (bullets row)
- **Known gaps:** old replays play differently (shots land up to a step sooner). Shot 3's
  aim in that recording was 0.09 degrees off PPSSPP's (43.343 against 43.432); not traced.

## 2026-12-20: Knock-back size and spin as the game works them out (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-knock-push` (not merged)
- **What changed:** `src/game/battle_sim.c` `receive_hit`: the knock-back and spin use
  the damage before it's rounded down; the spin's arm starts at bone 0's place (not the
  body's place), the shot's direction is normalised in 3D, and the 100 cap applies to
  the whole cross product before only its upright part is kept (`FUN_0884d284`).
  New test accessor `battle_bone_place`. `tests/battle_test.c`: `battle_hit_reactions`
  case 5 (a climbing shot).
- **Why:** Windows frame-by-frame recording (knock_ppsspp.csv / knock_port.csv): the
  port's pushes were 0.6% too small (58 against 58.36) and its spins about 1% too big.
  The knock direction itself matched the game; body 27's 6-7 degree gap comes from where
  the shots land (random spread), not from this code.
- **Real or guess or not tested:** read from the game's code; the size gaps were measured
  on Windows. Cloud: the new case fails on main (push 2249.00, spin -100) and passes now
  (2249.20, -90.90). Not tested on Windows, not compared with PPSSPP after the change.
- **How to test:** `./build/pc-m32/chexa-battle-test --hit-reactions -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` (hit reactions row)
- **Known gaps:** the port finds bullet hits up to one 60 Hz step later than the game's
  30 Hz frame (hits 2 and 3 in that recording); not traced yet.

## 2026-12-20: A turn to the target aims at its aim point, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-turn-point` (not merged)
- **What changed:** `src/game/battle_sim.c` `auto_rotate_tick`: the turn while firing
  and Auto Rotate's turn measure the angle to the target's aim point (`+0xaf60`: the
  centre of its BODYBONE boxes, or of the sight location's mount while no fire target
  is set), as `FUN_088503e4` does, not to its place. `tests/battle_test.c`:
  `battle_fire_turn` checks that body 27 settles on a side-on target's aim point.
- **Why:** PPSSPP's body 27 pushes were all 0.0146 rad/s^2 (0.091 degrees of angle)
  above the port's, and Ferdiad's launcher turn ended 0.09 degrees past the target in
  PPSSPP and on it in the port.
- **Real or guess or not tested:** read from the game's code (`FUN_0884fa9c` ->
  `FUN_08841a30`, shooter argument 0 in the machine code, so no lead). Cloud: a body 1
  target side on sits 0.10 degrees off its place; body 27 settles 0.000 off its aim
  point (main: 0.103 off). Not tested on Windows, not compared with PPSSPP after the change.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.
- **Docs updated:** `docs/battle.md` (Auto Rotate row)
- **Known gaps:** body 27's turn rests 1.2 degrees from PPSSPP's after hits; whether
  this change explains it isn't known until the Windows rerun.

## 2026-12-20: Guns fire along the barrel, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-gun-mount` (not merged)
- **What changed:** `src/game/battle_sim.c`: a gun's shot (not a launcher's) leaves
  along its mount bone by the mount kind (table `0x08bd4fac`), turned towards the
  sight's point by at most the body's angle for that mount (`0x08cce2d8`, mostly 0),
  then tilted by the fire setting's spread (`0x08cce2c0`: 0.4 / 2.4 / 0 degrees)
  (`FUN_08851d30`, `FUN_08810edc`, `FUN_08810cd8`). Lead now follows that table (only
  setting 2 leads). The mounts' aim counts the ground between the OKE and an uphill
  point (`update_turret`). `src/game/gamedata.c`: `gamedata_ctor_words` runs a
  start-up constructor's constant stores from the user's EBOOT into a buffer (the two
  tables have no bytes in the file). `tests/battle_test.c`: new `battle_gun_mount`;
  `battle_uphill` now uses Ferdiad and a real Shoot Reticle.
- **Why:** PPSSPP recording, body 27 firing while it turns: 3 of 9 shots hit, the
  port 9 of 9, because the port aimed every bullet at the target.
- **Real or guess or not tested:** read from the game's code (tables from its
  constructors). Cloud: body 27's slot 2 shot stays 10.00 degrees off a far point
  (its limit), slot 1 doesn't turn at all; settings spread at most 0.40 / 2.38 degrees.
  Full ctest passes except the 3 known cloud failures. Not tested on Windows, not
  compared with PPSSPP after the change.
- **How to test:** `./build/pc-m32/chexa-battle-test --gun-mount -v --disc <disc>`;
  rerun the body 27 fire-while-turning recording: hits should drop towards PPSSPP's 3 of 9.
- **Docs updated:** `docs/battle.md` (weapons, reticle and lead, lock-on rows)
- **Known gaps:** launchers (OKE matrix and 45 degrees) and mine dispensers unchanged;
  one fire setting per OKE (the game keeps one per slot). Old replays will play out
  differently.

## 2026-12-20: Spin and velocity brakes under a turning push, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-spin-brake` (not merged)
- **What changed:** `src/game/oke_script.c` `physics_step`: the ground brake (0.4 x 30
  a second) is now two brakes, as in `FUN_0884df08`: one on the velocity, one on the
  spin. A push of the six stops both. A turning push stops them only while the body
  doesn't spin against it: then the spin's brake, and the velocity's too unless the
  body is a walker (`+0xb6b0` 0 or 1). Turning against the spin keeps both. Before,
  any turning push stopped both. `tests/battle_test.c`: `battle_fire_turn` checks one
  frame of both cases (fails without the fix). `docs/battle.md`.
- **Why:** gap 2, body 27's fire turn (0.89 degrees off PPSSPP). While reading
  `FUN_0884df08` for it: PPSSPP's frame-by-frame Ferdiad launcher turn
  (`fire_turn_frames_ppsspp.csv`, 2026-12-19) shows the spin falling 3.36 -> 1.92 ->
  1.04 -> 0.50 deg/s a frame once the fire turn pushes against it past the target;
  the port coasted and ended 0.9 degrees further round.
- **Real or guess or not tested:** read from the game's code. Cloud: only the fire-turn
  launcher case changes among the battle tests (most turn 62.6 -> 49.6 degrees, 0.9 ->
  0.0 off the target at 1.5 s); Rotate, Auto Rotate, walk and lunge tests unchanged.
  Full ctest passes except the 3 known cloud failures. Not tested on Windows, not
  compared with PPSSPP after the change. Body 27 is a flyer, in the air, where neither
  brake works, so this doesn't explain its 0.89 degrees (Windows recording asked for).
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`; in
  a battle, Ferdiad's launcher fire turn should stop on its target as in PPSSPP.
- **Docs updated:** `docs/battle.md` (Walking and turning row)
- **Known gaps:** the slope scaling of both brakes for move type 3 (`FUN_0884df08`
  start, the velocity `+0xb6e0` against the matrix row) isn't ported.

## 2026-12-20: A Move ends by the path walked, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-move-length` (not merged)
- **What changed:** `src/game/battle_sim.c`: a Move's observer adds up the straight
  3D step (height included) from the place it saw last, once per frame, and ends at
  the amount - 0.5 or after one step over 500 (`FUN_0883a768`); it no longer measures
  the straight line from the start. While stunned it doesn't count (`FUN_08840494`).
  New `Oke.obs_h`, `Oke.obs_moved`. `tests/battle_test.c`: `battle_walk_speed` checks
  Move 150's length for four bodies against PPSSPP. `docs/battle.md`.
- **Why:** PR 220's Windows run: a Move lasted longer in the port than in PPSSPP
  (Ferdiad 6.63 s against 6.40 s) and went ~150 units where PPSSPP went 141-149. The
  walk sways and bobs, so the path is longer than the straight line.
- **Real or guess or not tested:** read from the game's code. Cloud, Move 150 forward:
  Ferdiad 6.63 -> 6.43 s (PPSSPP 6.40), body 1 4.97 -> 4.67 (4.67), body 14 2.63 ->
  2.57 (2.53), body 32 3.40 -> 3.37 (3.37); 145 / 141 / 146 / 148.5 units in a line.
  Ferdiad and body 14 are still one frame longer (not traced). Full ctest passes except
  the 3 known cloud failures. Not tested on Windows, not compared with PPSSPP after the change.
- **How to test:** `./build/pc-m32/chexa-battle-test --walk-speed -v --disc <disc>`;
  in a battle, Move 150 should end about where and when PPSSPP's does.
- **Docs updated:** `docs/battle.md` (Walking and turning row)
- **Known gaps:** a turn's observer is still the port's angle sum (the game's
  `FUN_0883a878` measures in 45 degree pieces; Rotate already matches PPSSPP). When a
  display frame runs two physics steps (faster Battle Speeds, slow frames), the port
  adds them as one straight step (game behaviour at those speeds not read).

## 2026-12-20: Planted feet counted by their own height, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-attack-high` (not merged)
- **What changed:** `src/game/oke_script.c` `walk_step`: a planted foot counts when
  its height before the step's pose change is under the ground + 0.3 and it moved at
  least 1e-5 (`FUN_0884f434`, `+0xb0b0` from `FUN_0883e664`), not when it is within
  0.3 of the lowest foot now (a port stand-in). New `OkeMotion.foot_y`.
  `tests/battle_test.c`: `battle_lunge` checks Attack High's distance (20-22; 18.57
  before, fails without the fix). `docs/battle.md`.
- **Why:** PR 219's Windows run: Attack High moved 19.11 in the port, 21.02 in
  PPSSPP. Its swinging foot dips under the planted one, so the port dropped the
  planted foot on those frames.
- **Real or guess or not tested:** read from the game's code. Cloud: High 18.57 ->
  20.86 (about +12%; the Windows gap was +10%), Low 10.03 -> 10.19 (Windows gap +1.7%,
  got +1.6%), Far 30.51 -> 30.25 (PPSSPP's Far is longer; its leap, not traced). Walk
  speed unchanged (22.68). Full ctest passes except the 3 known cloud failures. Not
  tested on Windows, not compared with PPSSPP after the change.
- **How to test:** `./build/pc-m32/chexa-battle-test --lunge -v --disc <disc>`; in a
  battle, Attack High should carry the OKE about as far as in PPSSPP.
- **Follow-up (same PR, Windows 2026-12-20):** Attack Low / High matched PPSSPP, but
  the foot rule changed three bodies' walks: body 1 24.89 -> 30.56 (PPSSPP 30.59: right),
  body 14 57.85 -> 51.80 (PPSSPP 57.89: wrong), body 32 44.19 -> 43.78 (PPSSPP 44.99).
  PPSSPP's walkers bob; the port's stayed at height 0. The game moves the body by the
  counted feet's mean move in y too (`+0xb5c4`), and its ground test (`FUN_0884df08`)
  stands a touching body as high as the deepest counted foot is under its place
  (`+0xb104` = max of `+0xb0f4`). Ported: `walk_step` moves `h` and returns that
  depth, the ground test uses it, the pose blend now comes before the foot step and the
  ground test (as `FUN_088405fc` before `FUN_088407a0`). Cloud: body 1 30.56, 14 57.85
  (per-frame steps and the 0.32 height swing as PPSSPP), 32 45.07, Ferdiad 22.68;
  Attack distances unchanged; Attack Low / High now rise up to 0.9 (not compared).
  `battle_walk_speed` checks the three bodies; `battle_lunge` allows the rise. The
  walk-fire test prints the plain walk speed. Not tested on Windows.

## 2026-12-20: Flyers start low and climb; the body physics steps at 30 Hz (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-hover` (not merged)
- **What changed:** `src/game/battle_sim.c` `flight_setup_oke`: k and the climb and
  sink caps read from the body table's `+0x44` / `+0x48` / `+0x4c` (getters
  `FUN_089ed8f8` / `_920` / `_948` at `0x08c14dc8..dd0`; the port read one word late);
  a flyer starts 10 over the land's highest point (`FUN_08869a28`), still and not in
  the air (`FUN_0884b7ec` sets `+0xb6ac` before the altitude), a hover on the ground.
  `src/game/oke_script.c`: the physics (`FUN_0884df08`) runs once per 30 Hz frame with
  1/30 s right after the scripts (`FUN_0884c818`), not in 1/60 s steps on every
  display frame; new test aid `OkeMotion.step_pushes`. `tests/battle_test.c`:
  `battle_altitude` checks the climb against PPSSPP at 6 frames for bodies 25 and 27;
  `battle_lunge` top bound 2.8 -> 3.0 (30 Hz steps give 2.88); `battle_chip_attacks`
  and `battle_fire_turn` read pushes from the push vectors / `step_pushes` (a 1-frame
  push is now spent inside the frame). `docs/battle.md`.
- **Why:** Windows measurement (PPSSPP vs port, 2026-12-20): PPSSPP's flyers start at
  10.53 on the ground state and climb to ~25 before settling near 20; the port's
  started at 20 in the air, with the wrong k and caps. A script outside the game
  with the right constants matched PPSSPP on all 301 frames only at 30 steps a second.
- **Real or guess or not tested:** read from the game's code and measured in PPSSPP.
  Cloud: climb within 0.01 of PPSSPP at frames 10-300; Rotate 135 126 degrees/s
  (PPSSPP 123-125, before 130), Rotate 45 ends 51.8 (PPSSPP 51.5, before 54.4);
  walk speed unchanged (22.7). Full ctest passes except the 3 known cloud failures.
  Bodies (and the camera following them) now move 30 times a second, as on the PSP:
  not looked at on Windows. Hovering bodies not compared with PPSSPP. Lockstep hashes
  and old replays change. Not tested on Windows.
- **How to test:** `./build/pc-m32/chexa-battle-test --altitude -v --disc <disc>`; in a
  battle with a flyer (body 25 or 27) watch it rise from low at the start, overshoot
  and settle.
- **Follow-up (same PR, Windows result 2026-12-20):** hover, hovering body 17 and the
  turns matched PPSSPP, but the player's OKE shook on screen: the bodies moved 30 times
  a second while the camera still eased every display frame (Rotate 135: sideways
  direction changes on 52 of 58 frames, main 4). `src/game/battle.c` `camera_due`: a
  display frame where the battle stepped but the watched body didn't move passes
  without a camera step, and the next takes both frames' time; the menu camera modes'
  update (`camera_tick`) now runs after the battle step, in `draw_battle`, with the
  presses kept until it runs. While the battle doesn't step the camera steps every
  display frame. Cloud log (temporary hack, removed): the eye moves on 100 of 199
  frames, the same frames as the body. Not tested on Windows.
- **Second follow-up (Windows 2026-12-20, a5b24ea):** the shake was gone (Rotate 135
  0 of 58 direction changes, Tracking 0 of 58), but a pause that began on a held frame
  froze the camera for the whole pause and it jumped 53-59 units on resume:
  `camera_due` didn't note the battle step it held for, so every paused frame looked
  like a step without a move. Now it notes it; while the battle stands still the
  camera keeps its own 30 Hz frames (camera buttons the same speed paused or not); a
  step takes at most 0.1 s; buttons held on a held frame count on the next step (a
  one-frame tap was lost every second time). Cloud log (temporary, removed): pausing
  on either frame, the camera keeps easing in the pause and steps at most 0.12 on
  resume. Not tested on Windows. Camera buttons now turn about 60% as fast as
  before (30 steps a second instead of 60; not compared with PPSSPP).

## 2026-12-20: HUD gun sight at the sight's own point, with the weapon's second mark (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-gun-sight` (not merged)
- **What changed:** `src/game/battle_sim.c` / `.h`: new `battle_gun_sight`
  (`FUN_0883c5a4`): the sight's own point (`FUN_0883b3e8`) and the second mark where
  the held weapon's muzzle points (slot `+0x20` / mount kind table `0x08bd4fac`,
  `FUN_0883b73c`). `src/game/battle.c`: the HUD draws `gunsite` there (black copy one
  pixel down-right, then white, 18 x 16) and `gundot` added to the screen at the second
  mark (`FUN_089063f0`, `FUN_0890521c`, `FUN_089052e4`), instead of one mark at the
  eased point (`gunsite` locked, `gundot` not). `tests/battle_test.c`:
  `battle_fire_turn` checks shown / hidden, 200 ahead, second mark on for a gun and
  off for a launcher. `docs/battle.md`.
- **Why:** found while tracing PR 217: the game's HUD sight isn't the eased mark.
- **Real or guess or not tested:** read from the game's code. Guess: the sense of the
  kind 0-3 turns (2 up, 3 down) and the stand-in for `+0x14` (weapon layer playing
  0x2a-0x33). Cloud screenshots (temporary hack readying a weapon in mission 0): the
  sight with its shadow and the dot in it. Full ctest passes except the 3 known cloud
  failures. Not tested on Windows, not compared with PPSSPP.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`;
  in a battle, ready a weapon and watch the sight: a red dot rises with the gun and
  settles in the cross.
- **Follow-up (same PR, Windows result 2026-12-20):** on Ferdiad the cross matches
  PPSSPP (y 80 vs 79.5) and the dot settles in it (8 pixels off on frame 1 only, not
  traced); kind 2 puts the dot above, kind 3 below, as guessed. On flyers the port drew
  the cross at ground level (body 25: y 119 vs PPSSPP 73; body 27: 118 vs 74), because
  the sight was measured from the ground; PPSSPP's sight point sits at the flyer's
  height (17.4 / 21.9). Now the sight point, the tracker and the mark's aim height
  start from new `place_height` (ground under the centre + `motion.h`, the OKE's place
  `+0x60`). Test: `battle_fire_turn` flyer 27 (sight and mark within 0.5 of its height;
  fails without the fix). Not tested on Windows yet. The port's flight height itself
  (19.7 for body 27) was not compared with PPSSPP here.

## 2026-12-20: The sight's mark starts at the world's origin; the turret aims from its own bone (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-mount-yaw` (not merged)
- **What changed:** `src/game/battle_sim.c`: the mark (`+0x70`) starts at the world's
  origin and goes back there on every sight reset (`FUN_0883ada0`); `sight_tick` runs
  only while a weapon is readied or firing (`FUN_0884a8d4`'s gate on `+0x14` /
  `+0x10`); the turret's yaw is read from its parent bone, the mount's muzzle only
  when that mount has both yaw limits 0 (`local_7c`); the pitch is turned to the
  slot's `+0x74` yaw (new `muzzle_yaw`, `FUN_08851d30`), not to 0.
  On the frame a new aim script starts (the snap flag) the mark jumps to the aim
  point instead of easing (`FUN_0884a4d8`).
  `src/game/battle.c`: the HUD gun sight shows only while a weapon is readied
  (`FUN_0883c5a4`). `tests/battle_test.c`: `battle_fire_turn` checks the mark and the
  point on the frame after Start Reticle and the settled launcher yaw / torso, and
  frames 1-11 with the origin 45 degrees right against PPSSPP.
  `docs/battle.md`.
- **Why:** PR 216's Windows run: with Start Reticle alone PPSSPP settles at launcher
  yaw 0.59, torso 0.00, the port at 0.00 / 0.59; on frame 1 PPSSPP's launcher yaw goes
  to its 30 degree limit and the torso turns 3.6 degrees away, then back.
- **Real or guess or not tested:** read from the game's code. Cloud: settled yaw
  0.59, torso 0.00 (main 0.00 / 0.59). Windows (first commit, without the jump):
  frame 1 = PPSSPP (yaw 30.0, torso -3.6; Ferdiad at world -40, 40, the origin 45
  degrees right) but the 45 degree swing worse, as PPSSPP's mark jumps to 200 ahead;
  with the jump, a cloud test at that place: torso within 0.22 of PPSSPP over frames
  1-11, launcher yaw within 3.5 (PPSSPP's mark steps +20 / +20 on frame 2, the port's
  +20 / +8.4: not traced). The jump is not tested on Windows.
  `+0x14` is taken as "readied or firing" (the port keeps no separate copy). Full
  ctest passes except the 3 known cloud failures. Not tested on Windows. Found, not
  changed: the HUD draws the sight at the sight's own point (`FUN_0883b3e8`), not at
  the eased mark.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-20: Mount aim from the muzzle, with the game's snap and limit rules (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-mount-snap` (not merged)
- **What changed:** `src/game/battle_sim.c` / `.h`: `update_turret`'s mount aim
  (`FUN_088509bc` / `FUN_0887f078`) now measures from the slot's muzzle (new
  `muzzle_model`, also used by `muzzle_point`) and takes the pitch after turning the
  direction back about the model's up axis; a pitch below -100 deg is flipped; a yaw
  goal outside the limits goes to the upper limit; new `Oke.aim_snap` (sight `+8`),
  set when `aim_hold` starts a different aim script (`FUN_0883ae20`), makes the next
  aimed mount jump to its goal (`FUN_0883c9a8`). `tests/battle_test.c`:
  `battle_fire_turn` checks the launcher's pitch at frames 6-9 of the arm raise
  against PPSSPP's. `docs/battle.md`.
- **Why:** PR 215's Windows run: with Start Reticle then Move Reticle 45 deg right
  PPSSPP's launcher pitch read 50.6, 60.6, 65.3, 67.4 at frames 6-9; the port's
  50.3, 55.5, 57.4, 60.0.
- **Real or guess or not tested:** rules read from the game's code. Guesses: slot
  `+0x74` = 0 and the sign of the un-turn (`FUN_08b53338`). Cloud: 48.7, 61.0, 66.7,
  69.3 (within 3 deg; fails without the fix). Still different: frame 1 (PPSSPP yaw 30,
  pitch -16.6; port 4.0, -20.3), the settled pitch after the Move Reticle (port 71.5,
  PPSSPP 69.3) and the torso's first steps. Full ctest passes except the 3 known
  cloud failures. Not tested on Windows, not compared with PPSSPP since the change.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-20: The mounts follow the sight one frame late, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-sight-point` (not merged)
- **What changed:** `src/game/battle_sim.c` / `.h`: new `Oke.sight_pt`, the sight's
  point (`+0x40`) taken by `shot_target` at the start of each 30 Hz sight frame,
  before `fire_control_frame` and `sight_tick` (`FUN_0883c298` before `FUN_0884a8d4`);
  `update_turret` aims the mounts and turret at it instead of a point taken after the
  sight moved. `tests/battle_test.c`: `battle_fire_turn` checks that after a Move
  Reticle on the frame after Start Reticle the mounts part from Start Reticle alone
  at frame 3. `docs/battle.md`.
- **Why:** PR 214's Windows test, frame by frame: PPSSPP's mounts with Start Reticle
  then Move Reticle matched Start Reticle alone through frame 2; the port's parted at
  frame 2. `FUN_0884fa9c` calls `FUN_0883c298` (point = mark `+0x70`) before
  `FUN_0884a8d4` moves the mark, so the point is a frame old.
- **Real or guess or not tested:** read from the game's code. Cloud: parts at frame
  3 (without the fix 2). Full ctest passes except the 3 known cloud failures. Not
  tested on Windows, not compared with PPSSPP since the change. Not changed: the lead
  the game adds to that point (slot `+0x58` unread), shots still aim at the point at
  the shot, and the mid-swing pitch lag (cause not traced).
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-20: The aim builds up a frame later, at 30 Hz, as in the game (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-arm-raise` (not merged)
- **What changed:** `src/game/battle_sim.c`: `update_turret` (`FUN_088509bc`) now
  runs once a 30 Hz frame at the end of `oke_sight_step`, before the chips, instead
  of after them in every 60 Hz `oke_step`. `tests/battle_test.c`: `battle_fire_turn`
  checks Ferdiad's aim weight (0, 0.12, 0.24 at the end of frames 0-2 after Start
  Reticle) and that the launcher's pitch settles at frame 10; `battle_gun_aim`'s
  put-away check now steps one game frame (two 1/60 s steps). `docs/battle.md`.
- **Why:** Windows, frame by frame against PPSSPP: when a weapon is readied the
  port's launcher reached its aim 2-3 frames early. Its aim weight rose in the chip's
  own frame (PPSSPP: the next frame) and its mounts stepped every 60 Hz step, half a
  frame ahead.
- **Real or guess or not tested:** frame order read from the game's code
  (`FUN_0884fa9c` ends with `FUN_088509bc`). Cloud: weight 0 / 0.12 / 0.24, pitch done
  at frame 10 (PPSSPP 10, before 8 on Windows); torso with the target 45 degrees
  right done at frame 13 (PPSSPP 15). Full ctest passes except the 3 known cloud
  failures. Not tested on Windows, not compared with PPSSPP since the change. Left:
  first mount steps and torso frames 2-3 differ by a few degrees; aim script start
  frame (see docs/battle.md).
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-20: The torso stays on the target after a launcher volley (gap 2)

- **Date:** 2026-12-20
- **Branch and commit:** `claude/project-thread-s2fc7q-volley-torso` (not merged)
- **What changed:** `src/game/battle_sim.c`: `shot_target` follows `FUN_0883c298`:
  the target only while aiming (fire state 3) with Select and Fire, the Firing
  Direction angle only while aiming in mode 3, otherwise the sight's mark.
  `update_turret` now always aims at that point (the old "readied only" level
  direction along the sight is gone). `tests/battle_test.c`: `battle_fire_turn`
  checks Ferdiad's torso faces the target 2 s after its launcher volley.
  `docs/battle.md`.
- **Why:** Windows found a regression from PR 212: after Ferdiad's launcher volley
  its torso twisted away and the arm swung across its front. The volley fires no
  shells, so the launcher slot keeps `firing` set; with `aiming` now cleared after
  the fire script, `shot_target` fell through to the stale Firing Direction angle.
  The game's point (`+0x40`) is the mark in that state.
- **Real or guess or not tested:** read from the game's code. Cloud: torso 21.1
  degrees with the target 22.1 off the facing (without the fix -24.1); full ctest
  passes except the 3 known cloud failures. Not tested on Windows, not compared
  with PPSSPP.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-19: The gun drops between bursts; sight before chips (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-gun-drop` (not merged)
- **What changed:** `src/game/battle_sim.c`: new `fire_control_frame` (the fire
  control leaves state 3, `aiming`, the frame after its fire script ends, with the
  game's mode 2 / 3 handling) and `sight_reset` (`FUN_0883b1d0`, shared with Start
  Reticle 5); the gun raise moved into the 30 Hz sight frame; the sight part of the
  frame (`oke_sight_step`: lock check, fire control, sight, turn, homing, gun raise)
  now runs for every OKE before the chips, as in the game, so PR 209's
  `fire_turn_latch` is gone. `g_battle_chip_hook` (tests only) lets a test act in the
  chip phase. `tests/battle_test.c`: `battle_fire_turn` checks the gun drops the
  frame after the fire script ends and rises 0.048 a frame for 21 frames (body 27);
  tests that set the fire state by hand now start the fire script as a chip does.
  `docs/battle.md`.
- **Why:** PR 211's Windows test: PPSSPP's gun raise (`+0xb10c`) drops to 0 one frame
  after the aim script starts and climbs back over 21 frames, so body 27's second
  burst fires at row 59; the port kept it at 1 and fired at 55. `FUN_088509bc` zeroes
  it outside fire state 3; `FUN_0884a8d4` ends state 3 once `FUN_0884421c` says the
  fire is finished.
- **Real or guess or not tested:** read from the game's code. Cloud: drop at the
  frame after the script's end, 21 frames up, burst 1 unchanged from PR 211; full
  ctest passes (3 cloud-only failures). Every chip's effect now reaches the sight a
  frame later (game order): Start Reticle, Lock On, Move Reticle, Firing Direction.
  Not tested on Windows, not compared with PPSSPP. Battles and replays change again.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-19: Shots run after the scripts in each frame (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-shot-order` (not merged)
- **What changed:** `src/game/battle_sim.c` `oke_step`: the 30 Hz `fire_step` loop
  moved after `oke_motion_step` (scripts + physics); `launcher_load` (PR 209) is gone,
  `fire_step` now loads in the same frame. `tests/battle_test.c`:
  `battle_fire_turn` checks body 27's gun arms on its `0x20b`'s frame and its fire
  script ends one frame after the last shot. `docs/battle.md`.
- **Why:** PR 210's Windows test: body 27's first fire script lasted 35 frames, PPSSPP
  36, so later volleys drifted ahead (70 against 75). In the game's frame
  (`FUN_0884c818`) the shots (`FUN_08851d30`) come after the script run
  (`FUN_08859390`) and the physics (`FUN_088407a0`): the `0x208 1` closing a fire
  script (`FUN_0883a4d8` on the slot record) still sees the last round loaded in the
  frame it's shot. The port shot first, so the script ended in the last shot's frame.
- **Real or guess or not tested:** order read from the game's code. Cloud: armed at
  step 20 (main 22), last shot 92, script ends 94 (main 92); full ctest passes (3
  cloud-only failures). Also: a gun is armed and a launcher's `0x20b 0` volley fires
  in the command's own frame (one frame sooner than before). Not tested on Windows,
  not compared with PPSSPP. Battles and replays play out differently again.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-19: Chips run on the game's 30 Hz frames (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-chip-frames` (not merged)
- **What changed:** `src/game/battle_sim.c` `battle_sim_step`: each OKE's chip
  program runs once a 30 Hz frame with a 1/30 s step (`Oke.chip_clock`, in step with
  the sight, script and shot clocks), not every 60 Hz step with 1/60 s.
  `tests/battle_test.c` + `CMakeLists.txt`: new `battle_chip_frames`.
  `docs/program-format.md`, `docs/battle.md`.
- **Why:** PR 209's Windows test: the launcher's fire turn ran the right 12 frames
  but started one frame after PPSSPP's. The game calls `CBattleOkePgChip::Update`
  (`FUN_088573dc`) once a frame with the frame's step (`FUN_0883eb2c` ->
  `FUN_08840494`), so a chip never acts between frames; in the port a chip on the
  in-between 60 Hz step started the fire script and the turn half a frame early.
- **Real or guess or not tested:** call order and step read from the game's code.
  That this is the whole one-frame difference is not proven: not tested on Windows,
  not compared with PPSSPP. Every chip now acts on frame steps, so all chip timing
  moves by up to half a frame; the cloud ctest suite passes (apart from the 3
  cloud-only failures). Lockstep hashes change.
- **How to test:** `./build/pc-m32/chexa-battle-test --chip-frames -v --disc <disc>`.

## 2026-12-19: The fire turn stops when the launcher loads (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-launcher-turn` (not merged)
- **What changed:** `src/game/battle_sim.c`: `auto_rotate_tick` reads the fire
  state as the last 30 Hz frame left it (`fire_turn_latch`, new
  `Oke.fire_turn_rounds` / `fire_turn_volley`), and a launcher's `0x20b` loads the
  volley right after the script ran (`launcher_load`), not in the next frame's
  `fire_step`. `tests/battle_test.c`: `battle_fire_turn` checks the turning push
  runs from the frame after the fire script's first to the `0x20b`'s frame.
  `docs/battle.md`: "Frame order" in the Auto Rotate row.
- **Why:** frame-by-frame Windows measurement (PPSSPP vs port, Ferdiad, Lightning
  Stunner, target 45 degrees right): PPSSPP pushes 12 frames and stops at 45.26;
  the port pushed 14 frames and swung to 51.5. The game runs the turn
  (`FUN_0884fa9c` -> `FUN_088503e4`) before the chips (`FUN_08840494`) and the
  scripts (`FUN_0884c818`), and `0x20b` calls `FUN_08848a68` from the script
  (`FUN_088597e8` -> `FUN_0885910c`).
- **Real or guess or not tested:** frame order and load read from the game's code.
  Cloud: push steps 3-13 = 6 frames for a 6-frame script (main: 1-15, 8 frames).
  Turret-less bodies' gun turns also start one frame later now (same rule). Not
  tested on Windows, not compared with PPSSPP after the change. The smaller braking
  difference the measurement showed (spin falls to 0.62 a frame in the port, 0.58 in
  PPSSPP) is not changed.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-19: The idle script plays from the battle's start; action label (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-volley-gap` (not merged)
- **What changed:** `src/game/oke_script.c` `oke_motion_reset`: the body script
  starts as 0 (idle), not -1, as `CBattleOkeAction`'s constructor (`FUN_08859200`)
  does. `src/game/battle.c` `draw_action`: the action names follow `FUN_0883f0b4`
  (body script, queued turn `+0xb59c`, weapon layer's Shoot 1-5 script).
  `tests/battle_test.c`: the `battle_fire_turn` launcher case checks the launcher
  eases up after the aim. `docs/battle.md`: "Script end" and the Action HUD row.
- **Why:** PR 207's Windows test: between launcher volleys PPSSPP raises the launcher
  over 0.4-0.5 s and its label goes back to "Still"; the port snapped it up in about
  0.1 s and kept "Still+Shoot 1".
- **Real or guess or not tested:** both read from the game's code. Cloud: the barrel
  is at 0.23 up on the volley's first frame, 0.89 later (before: 0.94 at once). Not
  tested on Windows, not compared with PPSSPP after the change. The idle script
  running from the start also changes how a standing OKE's turns settle (body 27's
  fire turn peaked at 48.3 instead of 53.7; PPSSPP 47.5, one run).
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-19: Launchers keep their fire pose while they fire (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-launcher-pose` (not merged)
- **What changed:** `src/game/battle_sim.c` `update_turret`: no mount is aimed while
  the weapon layer plays a fire script 0x2a-0x2e and the sight's weapon is a
  launcher (`FUN_088509bc`: category 4 + `FUN_08842950` clears the slot's aim
  flag). `tests/battle_test.c`: `battle_fire_turn` checks Ferdiad's launcher barrel
  points up while firing. `docs/battle.md`: Gun aiming paragraph.
- **Why:** PR 206's Windows test: in PPSSPP Ferdiad holds the launcher straight up
  while it fires; the port kept aiming it level at the target.
- **Real or guess or not tested:** read from the game's code. Cloud: barrel's
  upward part 0.94 while firing (main -0.02). Not tested on Windows, not compared
  with PPSSPP after the change. Found, not changed: the game aims only the sight's
  slot (plus type-6 / `+0xb120` cases); the port also aims the firing slot.
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-19: The body turns to its target while it fires (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-fire-turn` (not merged)
- **What changed:** `src/game/battle_sim.c`: `auto_rotate_tick` follows all of
  `FUN_088503e4`: firing (`fire_rounds_left`, `FUN_088418f8`) on a body that may
  turn for it (`body_turns_to_fire`, `FUN_08841980`) turns it to the target by a
  turning push at body table `+0x38` x 0.2; Firing Direction cancels the turn unless
  `FUN_08841980` allows it and is then measured to its direction. Firing
  Direction's direction is now fixed in the world at the chip (`FUN_08841ab8`), not
  turned with the body. New ctest `battle_fire_turn`. `docs/battle.md`: Auto
  Rotate row.
- **Why:** the last unported branch of the game's turn-to-target function (gap 2
  follow-up after PR 201).
- **Real or guess or not tested:** read from the game's code. Most bodies have a
  TURRET line, so in the game only their launchers turn them; turret-less bodies
  (25, 27, 28 checked) turn for any weapon. Not tested on Windows, not compared with
  PPSSPP. Port mapping: the port has one firing slot, so the sight's slot must be
  that one. The angle is to the target's place (the game's aim point `+0xaf60` not
  read).
- **How to test:** `./build/pc-m32/chexa-battle-test --fire-turn -v --disc <disc>`.

## 2026-12-19: A new body script ends the old script's pushes (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-auto-rotate-stop` (not merged)
- **What changed:** `src/game/oke_script.c`: `end_pushes()` runs when the body
  script changes (`oke_motion_start`) and when it stops (`oke_motion_stop`): pushes,
  turning pushes, planted feet, brake and armed attack segments end, as
  `FUN_08849334` does from SetScript. `tests/battle_test.c`: `battle_auto_rotate`
  has a "stopped mid-push" case. `docs/battle.md`: Auto Rotate row.
- **Why:** Windows comparison of Auto Rotate (cone 15 round straight back, target
  45 degrees right): PPSSPP ended at 126.5 degrees, the port at 146. Its log showed
  the turn script stopping right after its push started again, and the push still
  turning the body for 10 more frames. In the game SetScript
  (`FUN_0883ed94` -> `FUN_0884321c`) calls vtable `+0x1ec` with 1 (`FUN_08849334`)
  after the same-script check, which zeroes those timers.
- **Real or guess or not tested:** the rule is read from the game's code. In the
  cloud the case went from 147.7 to 133.9 degrees (stop at 127.2). Not tested on
  Windows, not compared with PPSSPP after the change. Not ported from the same
  function: `+0x20` / `+0x24` and the scripts 0x27-0x29 records at `+0xa308`.
- **How to test:** `./build/pc-m32/chexa-battle-test --auto-rotate -v --disc <disc>`.

## 2026-12-19: Walking speed: lifted foot no longer stays planted (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-walk-speed` (not merged)
- **What changed:** `src/game/oke_script.c`: planted-foot timers count as spent
  under 1e-5, as in the game. New ctest `battle_walk_speed`. `docs/battle.md`:
  "Walking speed" section.
- **Why:** Windows measurement: same 16-frame walk cycle as PPSSPP, but the port's
  HUD speed dropped to 42 km/h once every 8 frames (PPSSPP never under 80) and it
  walked 21.5 units/s against 22.5-22.9. Traced: `FUN_0884f434` timer rule; the port's
  float dust kept the lifted foot planted one more 1/60 s step, and the mean of both
  feet nearly stopped the body.
- **Real or guess or not tested:** the rule is real. Port now 22.65 / 22.71 units/s
  (forward / back), slowest frame 72 km/h. Not tested on Windows, not compared with
  PPSSPP after the change. The port's speed still swings more from frame to frame
  than PPSSPP's HUD (not traced). Found, not changed: the port's foot walk also
  counts the heading change, the game's doesn't (`FUN_088405fc`).
- **How to test:** `./build/pc-m32/chexa-battle-test --walk-speed -v --disc <disc>`.

## 2026-12-19: Scripts hand over at their last stance pose (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-motion-pace` (not merged)
- **What changed:** `src/game/oke_script.c`: `oke_motion_step` starts the idle script
  0 over once the body script is done by the game's rule (`script_done`: past the
  last command, or at the last command when it is pose 0). `tests/battle_test.c`:
  `battle_lunge` and `battle_chip_attacks` leave a last pose 0 out of the pose sum;
  Far's frame range is 21-30 (was 27-36). `docs/battle.md`: "Script end" section,
  lunge table re-measured.
- **Why:** PR 202's Windows test: Attack Low showed 0.87 s in the port, 0.69 s in
  PPSSPP. Traced: `FUN_08859390` -> `FUN_08858bb4` (done at a last pose 0) ->
  `FUN_088595f4` (idle script, counter 0, `FUN_08858b2c`). Every body script ends on a
  6-frame pose 0, so each ran 0.2 s long.
- **Real or guess or not tested:** the rule is real. Port Attack Low on body 31: 0.73 s
  (PPSSPP 0.69 on Windows, measured before this change from the HUD). Not tested on
  Windows, not compared with PPSSPP after the change. Turn numbers unchanged (the
  turn ends by its observer first). Walking speed (5 % slow) and the long Auto Rotate
  coast are not changed and not traced.
- **How to test:** `./build/pc-m32/chexa-battle-test --lunge -v --disc <disc>`; in a
  battle, the HUD shows "Attack Low" for about as long as in PPSSPP.

## 2026-12-19: Standing turn speed matches the game (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-turn-speed` (not merged)
- **What changed:** `src/game/oke_script.c`: `oke_motion_step` runs the motion
  scripts on a 30 Hz clock (new `OkeMotion.script_clock`); a pose's wait counts as
  spent under 1e-5; the turning push fades out towards its cap (new
  `OkeMotion.spin_cap`), and the script commands 0x204 / 0x205 now go through
  `oke_motion_walk_turn`. `src/game/battle_sim.c`: a turn's observer that is done
  also ends both turning pushes. New ctest `battle_turn_speed`; `battle_turn` and
  `battle_auto_rotate` limits adjusted (below); `docs/battle.md`: new "Turn speed"
  section, lunge table re-measured.
- **Why:** PR 201's Windows test showed the standing turn about a third faster than
  PPSSPP (Rotate 135: 170 vs 125 degrees/s, ends 175 vs 139.5). Traced:
  `FUN_08859390` once a 30 Hz frame from `FUN_0884c818`; `FUN_08a6cd6c` 1e-5 rule;
  `FUN_0884df08` push x (cap - |spin|) / cap with cap `+0xb678` = value x
  `0x08cce2cc` (0.26666668, `FUN_08855f0c`); `FUN_08840494` zeroes `+0xb670/+0xb674`
  when the turn observer is done.
- **Real or guess or not tested:** the rules are real. Port now: 130 degrees/s, ends
  143.1 (Rotate 135) and 54.4 (Rotate 45); PPSSPP 125, 139.5, 51.5. The 3-4 degrees
  more coast are not traced (the port's physics still steps at 1/60 s). Not compared
  with PPSSPP after the change; not tested on Windows. Every script now runs at the
  game's pace, so walks, swings and fire poses change timing too: the battle ctests
  pass, but those weren't compared with PPSSPP either. Test limits changed:
  `battle_turn` allows 12 small back-steps in 2 s (one per pose change; 9 measured),
  `battle_auto_rotate`'s walking case allows half a degree past the cone's edge.
- **How to test:** `./build/pc-m32/chexa-battle-test --turn-speed -v --disc <disc>`
  prints both turns; in a battle, Rotate 135 should take about as long as in PPSSPP.

## 2026-12-19: Auto Rotate's running turn (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-auto-rotate` (not merged)
- **What changed:** `src/game/battle_sim.c`: `t_auto_rotate` now sets the game's
  running mode (on / off, cone width and direction) instead of a one-off turn, and is
  refused (12) without a lock; new `auto_rotate_tick` (with `auto_turn_order`) runs
  each 30 Hz frame before the attack homing; Cancel Lock On is refused (12) without
  a lock and, like a lost lock, turns the mode off; a Jump in the mode drops a
  queued turn. `oke_script.c`: `oke_motion_walk_turn` (the turning push, shared with
  the queued turn). New Oke fields `auto_rot`, `auto_turning`, `auto_half`,
  `auto_dir`. New ctest `battle_auto_rotate`. `docs/battle.md`: new Auto Rotate row.
- **Why:** gap 2 listed Auto Rotate as a stand-in. Traced: chip `FUN_08847064`
  (`FUN_08843708` lock check, `+0xb118/+0xb124/+0xb128`), per-frame
  `FUN_088503e4` (cone `FUN_088206b4` -> `FUN_0887e86c`, speed `+0xb12c` = 20 x
  min(1, |2a|/pi), turning push `FUN_088484f8`/`FUN_088485cc`, turn order
  `FUN_088447a4` -> `FUN_088446fc` + `FUN_08843514`), lock drops `FUN_08840db4` and
  `FUN_088465dc`, Jump `FUN_08844808`.
- **Real or guess or not tested:** the rules above are real. Port choices: the
  angle is measured to the target's place (the game uses `+0xaf60`, from
  `FUN_08841a30`, not read); the port's idle script before any has played (-1)
  counts as the idle script 0. Not ported: the turn while a weapon fires and the
  Firing Direction case of the same function, and the mode's status check
  (`FUN_08846040` case 0xf). Not run on Windows; not compared with PPSSPP.
- **Test:** `ctest -R battle_auto_rotate` (or `chexa-battle-test --auto-rotate -v`).

## 2026-12-19: melee double damage logged as a known difference (gap 2, docs only)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-melee-rate` (not merged)
- **What changed:** `docs/battle.md`: a new row "Melee damage per swing vs PPSSPP".
- **Why:** the PR 199 Windows test showed a port swing doing 804 P where PPSSPP did
  402 P. Traced: not the step rate (the port's collision already runs at 30 Hz, as
  the game's); the game's hit handler keeps no per-swing record either. The game's
  knock-down ragdoll throws the body out of the swing; the port's stand-in tilt
  leaves it there, so later frames of the swing hit again.
- **Real or guess or not tested:** the reading is real; the hit count comes from a
  scratch run (victim HP raised to 20000: 5 hits in one swing at 0.350 to 0.783 s,
  the first knocking it down). No code changed.
- **Test:** none (docs only).

## 2026-12-19: melee swings hit team-mates (gap 2, melee friendly fire)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-melee-ff` (not merged)
- **What changed:** `melee_frame` in `src/game/battle_sim.c` no longer skips OKEs of
  the attacker's team; it still skips the attacker itself and OKEs at 0 HP (as the
  bullet test does). New ctest `battle_melee_mate`. `docs/battle.md`: the melee
  team row and the targets row.
- **Why:** gap 2 found that bullets and melee in the game have no team test (bullets
  ported in PR 195). `CBattleScene::Collision` (`FUN_08865a2c`) takes its melee pairs
  from an AABB tree of attack-segment bounds (scene `+0x84`, filled by
  `FUN_0883f9a0`) against body bounds (scene `+0x58`, `FUN_0883f7e0`); the pair
  maker `FUN_08b0cd68` tests bounds only, and the loop skips a pair only when both
  are the same OKE (`+0x18`).
- **Real or guess or not tested:** the reading is real. Keeping the 0 HP skip
  follows the port's bullet test; whether a wreck's body bounds stay in the tree
  was not traced. The test: the lesson Agrios
  swings at the drone 10 ahead after the drone joins its team, and hits it (0 hits
  on main). Not run on Windows; not compared with PPSSPP.
- **Test:** `ctest -R battle_melee_mate` (or `chexa-battle-test --melee-mate -v`).

## 2026-12-19: map size used as the save holds it (gap 2, "Test size 900")

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-map-size` (not merged)
- **What changed:** `battle_map_size()` in `src/game/battle_sim.c` (the size with no
  range check, 540 only when unset) replaces the 180-540 clamps in the placement,
  the out-of-field clock, the barricade and the radar (`battle.c`);
  `savedata_test_map_size()` returns the saved size as it is; the Test Program
  passes a size the menu can't offer straight to the battle (180 / 360 / 540 still
  go through the stage's forced size as before). New ctest `battle_map_size`.
  `docs/battle.md`: the spawn row, and the parked wide-angle side-hit difference.
- **Why:** gap 2 noted that with an edited save's map size of 900, PPSSPP put the
  enemy 400 m away and the port 240 m. The game's Test flow (`FUN_08823774`) copies
  the whole `CBattleParam`, and the placement (`FUN_08869a28`) scales the spots by
  `FUN_0887e2f0` (+4) / 540 with no check; only the menu's setter `FUN_0887e2b8`
  refuses sizes outside 180-540. 240 x 900 / 540 = 400.
- **Real or guess or not tested:** the reading is real. Only reachable with an edited
  save. The test checks 180 / 360 / 540 / 900 (80 / 160 / 240 / 400 apart); on main
  900 gave 240. Not run on Windows; not compared with PPSSPP beyond the gap 2 note.
- **Test:** `ctest -R battle_map_size` (or `chexa-battle-test --map-size -v`).

## 2026-12-19: hit reactions: a flinch starts again on each hit, sides un-mirrored (gap 2, side hits)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-flinch-restart` (not merged)
- **What changed:** `src/game/battle_sim.c` `receive_hit`: a flinching hit starts
  the flinch again even while one plays; no flinch off the ground or while a
  script's lift (0x20e) runs, unless the body hovers; no flinch while knocked down;
  the flinch's left/right scripts and the knock-back's 30-degree turn are no longer
  mirrored. New ctest `battle_hit_reactions`. `docs/battle.md`: the hit reaction
  row, and two stale clauses in "what's still approximate" (3D boxes, Damage
  Settings).
- **Why:** after PR 195 the Windows test (one Ferdiad off to the side, Tungsten)
  showed the same first hits in PPSSPP and the port (1, 3, 3, 3, 1 P), but in
  PPSSPP the target then staggers and every later shell hits hard while it is
  pushed back; in the port it took one big hit and went back to 3 P. In the game's
  hit handler (`FUN_0884d284`) the flinch is `FUN_088436d0` -> `SetScript`
  (`FUN_0883ed94`), and `FUN_0884321c` starts 0x57-0x60 again even when the same
  script is playing; the port skipped a flinch while one played, so a hit during
  the stagger (when the aim point has dropped with the pose and the shell meets the
  body) didn't keep it going. The gate the game does have: `bVar11` is cleared
  when the move type (`+0xb6b0`) isn't 2 and `+0xb6ac` != 0 or `+0xb640` > 0
  (`+0xb640` is set by `FUN_08849084`, the 0x20e lift). The side: f = yaw(hit record
  `+0x30`) - yaw(body z row `+0x50`), yaw = `FUN_0887e4b4` = atan2f(x, z); the
  port's field (x, y) is the game's (x, z) and its heading is 180 - yaw, so the
  port's angle is -f, which the old code didn't take into account. The knock-back
  (`FUN_08842a94`) takes 0.5 when (shot x (centre - hit)).y > 0 (vcrsp.t), which in
  the port's axes is uy ox - ux oy; the port had the opposite sign, so the push
  turned away from the centre line.
- **Real or guess or not tested:**
  - the restart, the gate and both sides: real, read. The test fails on main in all
    four parts (9 failures) and passes with the fix.
  - whether this closes the Windows side-hit gap: **not tested**. The first stagger
    is still a 1-in-20 roll per small hit in both (Mersenne Twister in the game, the
    port's own generator), so it can come earlier or later than in PPSSPP.
  - not ported (read, left for later): off the ground a big hit always knocks down
    unless the body hovers or flies; a flyer (move type 4) is knocked down by every
    hit; a knocked-down body's ragdoll is pushed on each hit (`FUN_08843ce8`).
- **Test:** `cd build/pc-m32 && CHEXA_DISC=<disc> ctest -R battle_hit_reactions`
  (or `chexa-battle-test --hit-reactions -v`). Full ctest: all pass but the three
  known environment failures (io_disc, story_steps, music_decode).
## 2026-12-19: the lock and the fire target kept apart (gap 2, three enemies)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-keep-target` (not merged)
- **What changed:** `src/game/battle_sim.c`: `lock_of()` (+0x9f74) and
  `current_target()` (`FUN_0883d560`: +0x9f78, else the lock); `enemy_in_range()`
  no longer writes the target. Lock On writes the lock; Select and Fire writes
  `attack_target` (+0x9f78) on success; Attack picks for every kind, preferring the
  lock inside its 50-unit / 90-degree range, and writes only `attack_target`; Scan
  for OKE writes nothing; Auto Rotate turns to the current target when it is in
  range instead of searching; Cancel Lock On clears the target too; the target place
  judges and the gun sight read the lock; shots get the current target.
  `drop_lost_targets()` drops either target when that OKE is wrecked or over 1.5 x
  the search range away. New ctest `battle_keep_target`. `docs/battle.md`: several
  enemies row.
- **Why:** gap 2, row 2.12 with three enemies: PPSSPP kept one target until it died,
  the port switched every few seconds. In the port every search chip (Scan for OKE,
  Select and Fire, Auto Rotate, Attack) moved the one target. In the game only Lock On
  (`FUN_088464b0`) and Counter Lock On (`FUN_088475a0`) write +0x9f74 (the only other
  writes clear it: `FUN_088465dc`, `FUN_08840db4`, the battle reset); Select and Fire
  (`FUN_08845038`) and Attack (`FUN_08844a88`, after `FUN_088424c0`) write +0x9f78;
  Scan for OKE (`FUN_08854694`) and Auto Rotate (`FUN_08847064`, only sets +0xb118 and
  its angles) write neither. `FUN_08840db4` drops both past 1.5 x +0x9f8c (2D,
  `FUN_0881ee54`, infinite when +0xb6a8 is 0).
- **Real or guess or not tested:**
  - who writes and clears the two targets, the 1.5 x drop, Attack's lock preference,
    which chips read the lock (`FUN_08846638`, `FUN_088468f8`, `FUN_0883baa4` via
    `FUN_0883d540`) and which the current target: real, read.
  - second commit, after the Windows run showed the switching was still there: the
    2.12 program only uses Lock-On (params 00 2d 6e 00 02 06) with Start / Shoot
    Reticle. Lock On (`FUN_088464b0`) now uses its options: b6 high nibble the team
    (0 other, 1 own, 2 any), b7 the kind (5 and 6 swapped; `FUN_0882098c`: 5 any, 6
    not flying, else that movement type), b6 low nibble 0 nearest / 1 farthest / 2
    least off the facing (`FUN_0881f9ec` / `FUN_0881fb68` / `FUN_0881fd00`), only OKEs
    in play and nearer than the search range (`FUN_0887e86c`). That program asks for
    "least off the facing", which is why PPSSPP stayed on the enemy straight ahead
    while another was nearer. Real, read.
  - still stand-ins: the nearest-enemy fallback when there is no target; Scan for
    OKE ignores its team, kind and range options; Auto Rotate is still a one-off
    turn, not the game's running turn (`FUN_088503e4`).
  - **not compared with PPSSPP** after the second commit. Windows: **not tested**.

## 2026-12-19: bullets hit OKEs by their 3D boxes (gap 2, Avalanche vs flyer)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-bullet-boxes` (not merged)
- **What changed:** `src/game/battle_sim.c`: the bullet loop tests each step's
  segment (old position to new) against every OKE's hit boxes in 3D
  (`segment_box`, `shot_box_hit`, boxes cached once a step in `ShotTargets`), the
  nearest box wins; only the shooter is left out, while the bullet is 0.3 s old or
  less. OKEs without a skeleton keep the old footprint test (`hit_box`). New ctest
  `battle_bullet_boxes`. `docs/battle.md`: hit box and several-enemies rows.
- **Why:** gap 2 (parked Avalanche item): in the port Avalanche bomblets destroyed
  the stadium flyer in about 8.7 s; in PPSSPP it survived 15 s. The port's
  `hit_box()` used `oke_body_box_at()`, which ignores height, so any bullet over or
  under an OKE's footprint hit it. The game (`CBattleScene::Collision`
  `FUN_08865a2c`) tests the bullet's step, from the position copied before the move
  (node +0x00, `FUN_088125e0`) to the new one (+0x10), against each of the 32 boxes
  (`FUN_08849684`, bone -1 skipped, half size = size x 0.5) with a slab test
  (`FUN_08b0ad60`: t 0..1, entry t, 0 when it starts inside) and keeps the nearest
  (+0xdc). The pairs come from an AABB tree (`FUN_08b0cc18` / `FUN_08b0cd68`) with
  no team test, and the only skip is the shooter (+0x1a4) while the age (+0x194,
  after this frame's move) is 0.3 s or less (`DAT_08bca558`); the hit handler
  `FUN_0884d284` has no team test either.
- **Real or guess or not tested:**
  - the segment, boxes, nearest entry and shooter rule: real, read.
  - **friendly fire**: real, read; this is a behaviour change: a team-mate's bullet
    now hurts (blasts already did). Melee segments still skip team-mates in the port
    (the game skips only the attacker): not changed here.
  - ground and scenery are still found in half-unit samples of the step; an OKE box
    wins within its sample (the game compares exact t for all three): small guess.
  - the 40-unit broad test across the field is the port's (the game's AABB tree only
    speeds it up).
  - the test fails without the fix (4 of 6 cases) and passes with it. In the cloud,
    Avalanche at a flyer (body 27, 80 ahead) now lands 1 of 12 bomblets (57 damage)
    instead of 5 (295): **not compared with PPSSPP** yet. That it also explains the
    Tungsten hits at 240 m: likely, **not checked**. Windows: **not tested**.

## 2026-12-19: weapon waits and shots on the game's 30 Hz frames (gap 2, heat)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-fire-frames` (not merged)
- **What changed:** `src/game/battle_sim.c`: `fire_step()` (the weapon slots' waits
  `FUN_0883a3e8` and shots `FUN_0883a448`) runs on a 1/30 s clock (`Oke.fire_clock`)
  instead of once per sim step. New ctest `battle_fire_frames`. `docs/battle.md`:
  time between shots row.
- **Why:** gap 2 row 2.12: the port's heat reached 100% at 30.5 s against 34.9 s in
  PPSSPP. The heat code matches the game exactly (heat per shot `FUN_08856304` via
  `FUN_0883d960`, cooling each 1/30 s in `FUN_08851d30`, the 120 % cap, the limit
  `FUN_089ed718`); measured in the shots, heat rose at the same speed per shot and
  per second on both, but the port had fired about 3 rounds more by 20 s. The game
  steps the battle at 30 fps (dt 2/60) and a slot may shoot only when its wait was 0
  as the frame began; the port stepped at the display's 1/60 s, so the wait ran out
  half a frame sooner each shot.
- **Real or guess or not tested:**
  - the wait rule and the game's 2/60 battle step: real, read (earlier PRs 84 and 120).
  - the test fails without the fix (4-frame guns 0.133 s gaps, game 0.167 s) and
    passes with it: real.
  - that this closes the 2.12 heat gap: **not compared with PPSSPP** yet. The
    0.1-0.2 s earlier first shot seen in gap 2 may have other causes too (not traced).
  - fire_step now sees new fire orders up to 1/60 s later (at the next 30 Hz frame),
    as the game does. Windows: **not tested**.

## 2026-12-19: battle HUD HIT / DAMAGE list (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-damage-list` (not merged; built
  on `claude/project-thread-s2fc7q-weapon-name`)
- **What changed:** `src/game/battle_sim.c/.h`: `Battle.dmg_log`, the scene's damage
  history of one step (`log_damage` at every HP loss: shell and melee hits with the
  shooter, `lose_hp` without one), cleared at the start of `battle_sim_step`. New
  `src/game/battle_damage_list.c/.h` (`CIndicatorDamageConsole` lines);
  `src/game/battle.c` updates it with the program log and draws it in window 8
  (`draw_damage_list`); the HUD text queue holds 96 lines (was 48). Tests:
  `hud_radar` 9 new checks, new ctest `battle_damage_log`.
- **Why:** the PPSSPP shots of gap 2 show a list at the top right, green "HIT nn P"
  for hits dealt and red "DAMAGE nn P" for hits taken; the port showed nothing.
- **Real or guess or not tested:**
  - update `FUN_08902674`, draw `FUN_08902940`, the line rules (`FUN_08902b70`,
    `FUN_08902cb0`), the ring (`FUN_08b7ee4c`), the history (`FUN_0883d7f4`,
    `FUN_089ecf80`, cleared by `FUN_088689c8`): real, read. Texts, format, colours
    read from the EBOOT at run time.
  - the hit's attacker = `Shot.from`: the game passes the hit record's +0x14; that it
    is the shooter is inferred (PPSSPP shows HIT on the shooter's list).
  - the text queue size 96: port choice (the game's queue size not read).
  - layout vs PPSSPP: matched with made-up hits (temporary hack, removed). A real
    battle's list: **not tested** on screen (the cloud test battles don't fire),
    **not compared with PPSSPP**. Windows: **not tested**.

## 2026-12-19: battle HUD weapon name box (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-weapon-name` (not merged)
- **What changed:** new `src/game/battle_weapon_name.c/.h` (`CIndicatorWeaponName`:
  update, swap clock, rows); `src/game/battle.c` updates it with the weapon window and
  draws it right after the weapon window (`draw_weapon_name`). `tests/hud_test.c`: 9
  new checks. `docs/battle.md`: the HUD list.
- **Why:** the PPSSPP shots of gap 2 show the readied weapon's name ("W1 Argon Beam
  Gun") above the ammunition box; the port drew nothing there.
- **Real or guess or not tested:**
  - update `FUN_08914470`, draw `FUN_0891464c`, `FUN_08914b30`, the places, colours,
    swap length and easing: real, read; numbers and u/v read from the EBOOT at run time.
  - a readied slot without a mount draws nothing: port choice (the game would pass a
    NULL name to its own assert); not seen in a battle.
  - rest place and look vs PPSSPP: matched (cloud battle shot next to the gap 2 sheet 2.3a).
  - the swap animation and the red name in a real battle: **not tested** on screen
    (unit test only), **not compared with PPSSPP**. Windows: **not tested**.

## 2026-12-19: OKE bodies are drawn with back faces culled (gap 2, Agrios yellow blocks)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-oke-cull` (not merged)
- **What changed:** `src/game/okemodel.c` `draw_bones()` turns back-face culling on
  (counter-clockwise front faces) while it draws an OKE body, then puts the old state
  back. Every screen that draws OKEs goes through it (battle, OKE Configuration,
  Snapshot, part viewer, Software angle views, model viewer). `okemodel_parts_gmo()`
  added for the test. `tests/oke_view_test.c`: new check "Agrios dh06 plates".
- **Why:** the Windows and PPSSPP shots of PR 187 showed two yellow blocks behind the
  Agrios' head and small clear pieces at the ends of its shoulder wings, on every
  loadout and on main. They are one-sided plates in the body model (`part-dh`,
  material `dh06`). The game draws with culling on (the frame's reset state
  `FUN_08b20770`: `sceGuEnable(CULL_FACE)`, `sceGuFrontFace(1)`), so from behind they
  vanish; the port drew OKEs with culling off.
- **Real or guess or not tested:**
  - the game's reset state and the GMO runtime's state bits (`FUN_08b64170`): real, read.
  - the blocks are material 64 (`dh06`): real (hiding that one material in the port
    removed exactly the blocks).
  - the test fails without the fix (369 pixels from behind) and passes with it (28): real.
  - a cloud battle shot from behind shows only the plates' thin edge, like PPSSPP: real
    (cloud, low resolution).
  - the clear wing-end pieces going away: **not checked** in the cloud (too small at
    that resolution); expected from the same cause.
  - Windows and PPSSPP comparison: **not tested** yet.
- **How to test:** `ctest -R oke_view`. In the game: a battle with an Agrios seen from
  behind; the two blocks behind the head and the clear wing-end pieces should be gone,
  as in PPSSPP.
- **Docs updated:** `docs/graphics.md` "OKE bodies: back faces culled".
- **Known gaps:** a material's own culling state (render state 3) isn't read; flying
  broken pieces are still drawn without culling.

## 2026-12-19: Battle: OKEs carry their card's weapon shapes (gap 2, 2.13)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-empty-mounts` (not merged)
- **What changed:**
  - `src/game/okemodel.c` / `.h`: `okemodel_set_battle_weapons()`. It puts each mount
    back on the part its `PARTS2` line gives it (kept at load), then the card's weapons
    on (`okemodel_set_weapons`, `FUN_0885a8bc`).
  - `src/game/battle.c`: each battle OKE's model gets its card's five weapons (hardware
    `+0x258`) after loading.
  - `tests/oke_view_test.c`: "battle mounts" check on body 16. That is the one body whose
    file defaults (WA01/WB01/WC01) differ from its `PARTS2` parts (WA02/WB05/WC02).
    Empty slots must show the `PARTS2` parts, and each of the 62 card weapon shapes
    must go on without moving the other mounts.
- **Why:** in the gap 2 shots, the port's OKE showed housings that PPSSPP's didn't
  (left shoulder, behind the head). The port drew the body file's `!EQUIPMENT` default
  weapons in battle. That came from a reading that `FUN_0885bfd0` only calls
  `FUN_0885b794`, but it calls `FUN_0885b938` first, which overwrites the file's weapon
  list (`+0x2C`) with the card's (`FUN_089ed2dc`, hardware `+0x258`). So a battle OKE
  shows its card's weapons.
- **Tested:** `oke_view` passes. A cloud Test Program run logs the Agrios' mounts as the
  card's shapes (WA02, WB06, WD02, WC05) where main used the defaults (WA01, WB07, WD02,
  WC03). Not tested on Windows and not compared with PPSSPP after the fix.

## 2026-12-19: Battle HUD: "WPN n NoAMO" also when a gun runs out (PR 186 fix)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-warnings` (not merged)
- **What changed:** `battle_sim.c` `fire_step`: a slot whose last round is shot raises its
  empty event (`FUN_08851d30`: `FUN_0883a448` sets the out flag when `+0x44` reaches 0,
  then `FUN_0883cd50` unless `FUN_08842950` says it is a launcher's extra slot 4/5).
  `battle_warning` test checks it. battle.md corrected.
- **Why:** the owner's Windows test: PPSSPP shows "WPN 3 NoAMO" when Hornet (slot 3) runs
  out and "WPN 1 NoAMO" for Tungsten; the PR showed nothing (only launchers reported).
- **Tested:** see the PR. The red weapon name of an empty slot (CIndicatorWeaponName) is
  part of the weapon name window, not ported yet (next gap 2 item).

## 2026-12-19: Battle HUD: the warning messages (OVER HEAT and the others, gap 2, 2.12)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-warnings` (not merged)
- **What changed:**
  - New `src/game/battle_warning.c/.h`: `CIndicatorWarning` (update `FUN_08911930`,
    draw `FUN_08911b4c`). Eternal warnings (OUT OF FIELD, OVER HEAT, ENERGY EMPTY,
    DAMAGE LIMIT, `bs_jtxt0`) while their condition holds; short warnings from the
    OKE's event record ("WPN n NoAMO", "SHLD DMG", `bs_mtxt0`); their sounds (SE
    20-26); hidden by the battle menu's Abnormal Status Warning.
  - `src/game/battle_sim.c/.h`: the event record as counts (`Oke.ev_empty`,
    `ev_broken`, `ev_shield`): a launcher slot emptied in `load_pod`, a part broken
    (`report_part_break`, `FUN_088412b0`); `Oke.out_time` (`+0xb130`).
  - `src/game/battle.c`: draws the watched OKE's lists after the markers, updates
    them with the weapon window's clock.
  - `tests/hud_test.c`: 11 warning checks.
- **Why:** gap 2 row 2.12: PPSSPP shows a red OVER HEAT over the legs at 100% heat;
  the port had none of `CIndicatorWarning`.
- **Tested:** `chexa-hud-test` passes. Cloud shots with the heat forced over 100% and
  forced reports (temporary hack, removed) show OVER HEAT where PPSSPP draws it and the
  short list at the right (`/mnt/project-files/readme-gaps/warnings/`). Not tested on
  Windows; the sounds aren't heard in the cloud.
- **Docs updated:** battle.md (Battle HUD "Warnings", battle menu "Not ported").
- **Known gaps:** as the code reads, a broken weapon shows "WPN n NoAMO" (the game
  registers it as kind 0) and only launchers report running out; both kept as the
  game does, not compared with PPSSPP.

## 2026-12-19: Battle: a gun's muzzle flash lights the shooter's model (gap 2, 2.2b)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-muzzle-light` (not merged)
- **What changed:**
  - New `src/game/fx_light.c/.h`: CEffectLightUser (Play `FUN_08b1837c`, Update
    `FUN_08b185d0`, colours `FUN_08b186d0`): up to 8 timed lights, faded by the time left,
    the first two drawn.
  - `battle_sim.c`: the muzzle flash's effect is marked with its shooter
    (`BattleFx.light_oke`, renderer only).
  - `battle.c`: `oke_light_update` plays a white directional light for the flash model's
    length on the shooter's model and fades it each frame; `oke_light_push` turns the
    first two on in GE lights 2 and 3 around that OKE's model (`FUN_08a6a074`).
  - `tests/battle_test.c` `--muzzle-light`, ctest `battle_muzzle_light`. Docs: battle.md
    "Effects", battle-coverage row 7.
- **Why:** gap 2 row 2.2b: the 185 mm Shell's flash looked bigger and brighter in PPSSPP.
  The flash model is the same (`ef_mzl02` for weapons 17-18, checked against the jump table
  of `FUN_0884cc40`); the light that goes with it was missing. Whether it explains all of
  the difference in the shots is not known (it lasts 3 frames).
- **Tested:** `battle_muzzle_light` passes (list rules, fading, 38 flashes in arena battles
  marked for their shooter, lengths 0.067-0.167 s); all 52 battle/hud/replay ctests pass.
  A cloud run of mission 43 plays the lights (temporary log, removed). Not tested on
  Windows. Not compared with PPSSPP.

## 2026-12-19: Battle: Napalm Rain and Black Panther set the target burning (gap 2)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-burning` (not merged)
- **What changed:**
  - `src/game/battle_sim.c` `receive_hit`: a hit with flag 8 sets `Oke.burn_left`
    (`+0xb13c`) to the bullet's word 3 / 30 s, after the heat and the stun
    (`FUN_0884d284`). New `burn_frame`, called first in `collision_frame` each 30 Hz
    frame: while burning, 12 heat (6 with armour type 4), the time runs down by 1/30,
    and every 0.1 s (`+0xb140`) a flame `ef_fir01` (0x21) plays at a random bone
    (`FUN_08851d30`, 0x08852344-0x08852420).
  - `src/game/battle_sim.h`: `burn_left`, `burn_fx`, `BURN_FX`.
  - `tests/battle_test.c` `--burning`, ctest `battle_burning`.
  - `docs/battle.md` "Burning", `docs/battle-coverage.md` row 3.
- **Why:** gap 2 shots: after Napalm Rain or Black Panther hits, the target in PPSSPP
  kept burning (flames on the body, heat still rising); the port had no burning at all.
- **Tested:** `battle_burning` passes (1 s burn = 360 extra heat, 180 with armour type 4,
  10 flames 0.1 s apart; Black Panther's hit sets 2.667 s; Napalm's rows carry flag 8 and
  120/80). All 51 battle/hud ctests pass in the cloud. Not verified: bone count source,
  burning on a wreck. Not tested on Windows. Not compared with PPSSPP.

## 2026-12-19: Battle: a mine's launch smoke at half size, 1.5 s (gap 2, 2.6/2.7)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-mine-smoke` (not merged)
- **What changed:**
  - `src/game/battle_sim.c` `mine_smoke()`: the smoke a mine trails for its first 0.15 s
    (effect 0x22, `ef_smk00`) is played with a life of 1.5 s and size 0.5.
  - `battle_sim.h`: `MINE_SMOKE_FX`, `MINE_SMOKE_LIFE`, `MINE_SMOKE_SCALE`.
  - `tests/battle_test.c` `ground_mines_test`: each mine plays 5 half-size launch puffs
    with a 1.5 s life. The jump and pop-up smoke (also 0x22) stays full size.
- **Why:** in the gap 2 shots the port's mine and Avalanche launches made a large white
  glare where PPSSPP shows thin puffs. `CBattleDispenser::Update` (`FUN_088167a8`) plays
  this smoke with `FUN_08b0fe5c(1.5, ..., 0x22, matrix, ..., 1)`. The matrix is the mine's
  own (`+0x60`) with its three diagonal entries halved, and the last argument is 1. For a
  camera-facing effect (type 2), that flag makes the draw (`FUN_08b11198`, `+0x4a & 1`)
  size the camera's axes by the matrix's row lengths. A dispenser's matrix starts as the
  identity (`FUN_08815948`) and only turns while a ground mine rolls, so the smoke is
  half size. The port played it at full size with no life limit.
- **Tested:** `battle_ground_mines` and all battle/hud ctests pass in the cloud. The
  cloud shots of a Valkyrie launch are too small to judge. Not tested on Windows and not
  compared with PPSSPP. Not done: a mine already rolling within its first 0.15 s would
  be a little larger in the game, because the port doesn't keep the roll.

## 2026-12-19: Battle: hot OKEs turn orange (gap 2, 2.12)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-heat-glow` (not merged)
- **What changed:**
  - `src/game/battle.c`: new `battle_oke_tint()`. Each frame the game sets the OKE
    model's colour (`FUN_08851d30` → `FUN_08a6aa2c` → every material's colour): white,
    and from 70% heat (`FUN_0883d8e0`, heat / limit) a mix towards orange, t = (ratio -
    0.7) / 0.3 up to 1: red 255, green 255 - 127 t, blue 255 (1 - t); a running Shield
    sets 0xffffc0c0 over it. The port only had the shield colour.
  - `tests/hud_test.c`: 7 checks of the colour.
- **Why:** gap 2 row 2.12: PPSSPP tints the OKE from about 75% heat to solid orange at
  100%; the port had no tint.
- **Tested:** `hud_radar` passes. Cloud shots with the heat forced (temporary hack,
  removed) to 0, 85% and 100% show the Test Program target's white bands turning orange
  (`/mnt/project-files/readme-gaps/heat-glow/`). Not tested on Windows; not compared with
  PPSSPP after the fix.
- **Docs updated:** battle.md (heat and shield lines).
- **Known gaps:** the red "OVER HEAT" text (HUD `CIndicatorWarning`, also behind the
  HIT / DAMAGE list) is not ported yet. The port's heat reached 100% sooner than
  PPSSPP's in the 2.12 shots (30.5 s against 34.9 s); not traced yet.

## 2026-12-19: Battle: the barricade pushes OKEs back instead of pinning them (gap 2, 2.7b)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-flyer-glow` (not merged)
- **What changed:**
  - `src/game/battle_sim.c` `wall_frame`: follows Collision (`FUN_08865a2c`). The box is
    the one round the OKE's hit boxes (`+0xb164`, `oke_bounds`), its middle +- 0.8 x its
    half size. A wall it reaches pushes it back in by `FUN_0883f688(oke, n, 1)`: 600,
    plus 30 x 30 x the outward part of this frame's move (`+0xb030`, the move a 30 Hz
    frame), into the knock-back (`+0xb040`, `FUN_0883f660`), like the contact push of
    500. The position is no longer clamped. The effect (0x2e, 0x2f on a damaging
    barricade) plays at bone 0 moved onto the wall. Only OKEs that haven't blown up
    (`+0xb6a8`) are tested. New `battle_wall_push()`.
  - `tests/battle_test.c` `walls_test`: the push values, and a walker and a flyer
    driven out at 30 units/s must leave the wall within a second and the effect must stop.
- **Why:** in the gap 2 shots (row 2.7b) an Avalanche hit knocked a flyer into the
  stadium wall; in PPSSPP the wall flashed briefly and the flyer flew back (123 m to
  79 m), in the port it stayed in a turquoise bubble (0x2e) to the end of the battle.
  The port's old code clamped the position each frame (a guess), so a flyer with no
  ground brake stayed against the wall and replayed the effect every frame.
- **Tested:** `battle_walls` passes; with the old `wall_frame` it fails for the flyer
  (effect on all 90 frames). All battle ctests pass in the cloud. Not tested on
  Windows; not compared with PPSSPP after the fix.
- **Docs updated:** battle.md (map row, new barricade row), battle-coverage.md, DESIGN.md.
- **Known gaps:** `+0xaf10` = 1 (`FUN_0883e290`) is set by the game but its reader isn't
  found; the ground step `+0xb5c0` is taken as 0; a knocked-down body is pushed the
  plain way (the game pushes its ragdoll, which the port doesn't have).

## 2026-12-19: Battle: aerial mines on heavy-gravity stages (kind 2), and mine pieces

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-mine-gravity` (not merged)
- **What changed:**
  - `src/game/battle_sim.c`: an aerial mine on a stage of gravity kind 2
    (`FUN_0885fcd4`) follows the game's other branch of `CBattleDispenser::Update`
    (`FUN_088167a8`): (1 − 9.8) × dt a frame of upward speed, moved in its 30 Hz frame,
    and on touching the ground (`FUN_088156c8`) its sound and effect
    (`FUN_08816014`), 2 pieces (`FUN_088f04a8`) and the end. A mine that spends its
    volleys now throws its 2 pieces too (ground mines across the ground).
  - `src/game/battle_sim.h`: `Battle.gravity_kind2`; `BattleBreak` gets a mine-pieces kind
    (`scenery` −2, `pieces`, `hop`, `at`). `src/game/battle.c`: sets the flag and draws
    those pieces with the existing debris.
  - `tests/battle_test.c` (`battle_avalanche`): spent-mine pieces, and a gravity-kind-2
    run (lands and ends within 0.15 s, 1 blast effect, 1 sound, 2 pieces).
- **Why:** battle.md / battle-coverage.md listed this branch as missing under the name "low-gravity branch"; the stages of gravity kind 2 are in fact the heavy ones (stage 10: 294 against the usual 117.6).
- **Tested:** 55 battle/HUD/replay/camera/net ctests pass. Not tested on Windows; not
  compared with PPSSPP.
- **Docs updated:** battle.md, battle-coverage.md.
- **Known gaps:** the landing test uses the mine's point, not its model's lowest point.

## 2026-12-19: Battle: bs_mark3 over the watched OKE, and who gets a badge

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-mate-mark` (not merged)
- **What changed:**
  - `src/game/battle.c`: the badges over the OKEs (`CIndicatorMarker`, `FUN_089056a0`)
    leave out the scene's pad OKE (`FUN_0885fd78`: the OKE the player drives, none in a
    replay, while it isn't wrecked) instead of always the watched OKE. So the watched
    OKE has its own badge unless the player drives it, and `bs_mark3` (bs part 0x1d) is
    drawn over that badge. Each pass draws all badges, then the mark, then all numbers,
    as the game does. New `g.pad_oke`, `battle_marker_pick()`.
  - `tests/hud_test.c`: 7 checks of `battle_marker_pick`.
- **Why:** battle.md listed `bs_mark3` as "not ported, which team-mate isn't traced".
  Traced: it marks the watched OKE itself (the entry whose index is its `+0x9f70`).
- **Tested:** `hud_radar` passes; 51 battle/HUD/replay/camera ctests pass. Cloud shots:
  a CPU Test Program battle shows the blue "1" badge with the two-winged `bs_mark3`
  under it over our Agrios; a pad-driven one shows no badge over it.
  Not tested on Windows; not compared with PPSSPP.
- **Docs updated:** battle.md (badges and lock-on rows).
- **Known gaps:** the marker's range limit and the ring at the target's feet.

## 2026-12-19: Docs: knock-down contact (state 2) needs the ragdoll

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-s2fc7q-knockdown` (not merged)
- **What changed:** `docs/battle.md`'s contact row now says what the game's knock-down
  contact branch does (`FUN_088628f0` with `+0xb6ac` = 2): it acts on the body's
  `CRagdoll`, not on the OKE. No code: the port has no ragdoll, only the 2.5 s tilt.
- **Why:** the README / battle.md gap list named this branch as unported; tracing it
  showed it can't be ported without porting `CRagdoll` first.
- **Tested:** nothing to test (docs only).
- **Known gaps:** `CRagdoll` itself (about 4,000 lines, `0x08a37xxx`-`0x08a3e4xx`).

## 2026-12-18: Battle: Change Camera View views 5 and 6

- **Date:** 2026-12-18
- **Branch and commit:** `claude/project-thread-s2fc7q-camera-views` (not merged)
- **What changed:**
  - `src/game/battle_camera.c/.h`: the RC view's view 5 (looks at the gun sight's aim
    point from behind the OKE while a weapon is readied, `FUN_0886ffe8` /
    `FUN_0883fb3c`) and view 6 (frames the OKE and its lock, `FUN_0886bf94` /
    `FUN_0886c178` / `FUN_0886c5dc`); a look-at view (`BattleCamera.look_at`,
    `FUN_0886d5f4`).
  - `src/game/battle.c`: the sight's state and aim point per OKE, view 6's zoom factors
    read from the EBOOT (`0x08bd7f0c`).
  - `tests/battle_camera_test.c`: views 5 and 6.
- **Why:** battle gaps from battle.md, item 3.
- **Real or guess or not tested:**
  - Rules and numbers: real (Ghidra export; the aspect is CCameraPerspective's +0x144
    read from the vtable's +0x14 getter at `0x08b087fc`; FUN_08b482a4 is atan2f(y, x)).
  - Second pass (owner: no guesses): view 6 frames each OKE's place (+0x60 = +0x70,
    FUN_0883d4bc), not bone 0; view 5 tests +0xb6a8 (until the final blast), not "HP
    left"; the sight point is the place + the sight's direction x distance
    (FUN_0883b3e8); the ground lift uses the stale +0x70 angles as the game does.
  - Port limit: the OKE matrix is its heading only (no tilt), as everywhere in the port.
  - No cloud shot (needs a driven OKE). Not tested on Windows, not compared with PPSSPP.
- **How to test:** `ctest -R battle_camera -V` (lines "RC: view 5/6"). In game: drive
  an OKE with the pad whose program runs Change Camera View 5 (with a weapon readied)
  or 6 (with a lock).
- **Docs updated:** battle.md.
- **Known gaps:** the RC view's 3-second switch-off.

## 2026-12-19: --fast turns vsync on (scripted runs could hang in the graphics driver)

- **Date:** 2026-12-19
- **Branch and commit:** `claude/project-thread-9ov54r-fast-vsync` (not merged)
- **What changed:** `--fast` now turns vsync on for that run (`psp_platform_force_vsync`,
  `src/platform/sdl_platform.c`, `src/pc/main.c`). `settings.ini` is unchanged; the
  display log line says `vsync on (--fast)`.
- **Why:** scripted `--fast` runs on Windows sometimes never quit. On the owner's PC
  (NVIDIA, driver 621.47, GPU renderer, vsync off in settings) the window thread was
  stuck in `SDL_RenderPresent` -> `SDL_WaitAndAcquireGPUSwapchainTexture` ->
  `vkAcquireNextImageKHR` (SDL waits with no time limit), so it never counted frame N or
  asked the game to quit. The game thread kept drawing (~500 frames a second).
- **Real or guess or not tested:**
  - where it hangs: real (thread samples of 8 hung runs on Windows)
  - vsync on avoids it: real as measured (8 of 160 hangs with vsync off, 0 of 140 on,
    runs taking turns; same build and driver)
  - why the driver never answers: unknown. OBS's Vulkan capture layer ruled out (2 of 18
    hangs with it disabled)
  - normal play (no `--fast`) with vsync off: 0 of 20 title runs hung; too few to rule it out
  - the change itself: real (cloud: `--fast` with `vsync = no` logs `vsync on (--fast)`,
    settings.ini still says no); on Windows **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then
  `.\CarnageHeartEXA-PC.exe --startup --skip-movie --fast --shot 300 t.png --frames 320`
  a few dozen times: every run should end in about 3 s, and the log says `vsync on (--fast)`.
- **Docs updated:** `docs/mod-features/fast-forward.md`.
- **Known gaps:** the port still waits forever if the driver never hands over a picture
  (possible in play too, not seen); a time limit there would be a separate change.

## 2026-12-18: Scripted F1 runs no longer hang; the [ge] reserve warning says what's in the way

- **Date:** 2026-12-18
- **Branch and commit:** `claude/project-thread-9ov54r`, `cfd9879` (not merged)
- **What changed:**
  - `src/pc/main.c`, `src/platform/sdl_platform.c`, `psp_shim.h`: `--settings-menu PAGE`
    no longer lets the menu pause the game in that run (`psp_platform_menu_pause_off`).
    `settings.ini` is unchanged, and opening F1 by hand still pauses as before.
  - `src/platform/ge.c`: when the VRAM address window `0x04000000-0x041FFFFF` can't be
    reserved on Windows, each memory block in it is logged (`[ge]   0x...-0x... committed,
    private (heap, stack or VirtualAlloc), ...`, or the DLL / file name).
  - `CMakeLists.txt`: CTest `settings_overlay_startup` (`--startup --settings-menu general
    --window-shot 60 --frames 90`; skips without the disc).
- **Why:** the Windows smoke tests' F1 shot hung, on main too. Cause: with `--startup`,
  `--frames` and `--window-shot` count the game's frames, and the menu's "Pause the game
  while this menu is open" (on by default) stops the game's vertical blanks
  (`sceDisplayWaitVblankStartCB`), so the game never draws a frame and the count stays at 0.
  The `[ge] can't reserve` warning comes and goes between runs: the range is already taken
  before `main()` starts, which points at Windows' per-run random memory layout (ASLR). What
  sits there is unknown; the new log lines will say.
- **Real or guess or not tested:**
  - hang cause: real (cloud, Linux, with the disc: `settings_overlay_startup` timed out
    after 120 s with "game paused (settings menu open)" without the fix, passed in 1.6 s with it)
  - cloud CTest with the disc: 130 of 133 pass; io_disc, music_decode, movie_skip fail
    because sound/ and movie/ weren't staged (known)
  - the warning's cause being ASLR: guess (it's the first line of `main()`, and it comes and goes)
  - the new log lines: compiled with MinGW, **not tested** on Windows
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then in
  `C:\chexa-pc-windows`: `.\CarnageHeartEXA-PC.exe --startup --skip-movie --settings-menu general
  --window-shot 60 f1.png --frames 90`. It should exit by itself after about 1.5 s and save
  `f1.png` with the menu over the title. If `[ge] warning: can't reserve` ever appears, the
  lines under it name what holds the range.
- **Docs updated:** `docs/mod-features/settings-overlay.md`, `docs/mod-features/command-line-options.md`.
- **Known gaps:** the warning is only explained, not fixed; a fix waits for what the log shows.

## 2026-12-18: Battle: landing dust and landing sound

- **Date:** 2026-12-18
- **Branch and commit:** `claude/project-thread-s2fc7q-dust` (not merged)
- **What changed:**
  - `src/game/oke_script.c/.h`: `OkeMotion.landed` (the game's `+0xb198`), set when
    the body touches down after more than 0.1 s in the air (`FUN_0884df08`).
  - `src/game/battle_sim.c/.h`: `landing()` plays the body's landing sound (body sound
    table word at `0x08c83f40`, `FUN_089f2868`) and its dust effect (`0x08bd1c00` by
    body: 0x26-0x28, `ef_dst00`-`02`) on the ground under the OKE, and the dust follows
    the OKE while it plays (`FUN_08851d30` -> `FUN_08b10514`; `BattleFx.follow`).
  - `tests/battle_test.c`: `battle_jump` also checks the dust (right effect, on the
    ground, on the OKE every frame) and one landing sound per landing.
- **Why:** battle gaps from battle.md, item 2 ("dust (0x26-0x28)" was listed as not ported).
- **Real or guess or not tested:**
  - Trigger, 0.1 s rule, tables, follow: real (Ghidra export). The game's flyer
    touch-down goes through the same flag; the port's flyers weren't checked.
  - Cloud shot (temporary hack making every OKE hop, not committed): a faint pale ring
    round the feet. Not compared with PPSSPP. Not tested on Windows.
- **How to test:** `ctest -R battle_jump -V`; in a battle, an OKE with a Jump chip or
  Attack Far kicks up dust where it lands.
- **Docs updated:** battle.md.
- **Known gaps:** thrusters (0x24/0x25) still not ported.

## 2026-12-18: Docs: battle.md's stale "0x20E dash" row

- **Date:** 2026-12-18
- **Branch and commit:** `claude/project-thread-s2fc7q-dash` (not merged)
- **What changed:**
  - `docs/battle.md`: the melee table's "Command 0x20E's dash: Not ported" row now says
    it is ported. `oke_script.c` already runs 0x20E (`FUN_08849084`, channel 4 along
    the body's up row, `OkeMotion.lift`) with gravity while airborne; Attack Far's
    lunge and the Jump chip use it. The row was older than that work.
- **Why:** battle gaps from battle.md, item 1 (owner's choice 2026-12-18).
- **Real or guess or not tested:** docs only. ctests `battle_lunge` and `battle_jump`
  pass in the cloud on current main (Far leap 2.68 high, 0.40 s in the air). Not
  compared with PPSSPP.
- **How to test:** nothing to run (docs only).
- **Docs updated:** battle.md.
- **Known gaps:** none new.

## 2026-12-18: Debug menu: DIALOG TEST

- **Date:** 2026-12-18
- **Branch and commit:** `claude/project-thread-s2fc7q-dialog-test` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: DIALOG TEST (`FUN_08bb4d34` -> `FUN_088b896c`; window
    `FUN_088b8c7c`, update `FUN_088b8e74` (not in the export, read from the EBOOT),
    draw `FUN_088b8f1c`): clear colour 0x800000, "No.%d:%d:%d" (read from the EBOOT)
    at (0x14, 4), circle opens a CDialogWnd (no text, type 1) with `ui_ask`, cross ends.
  - `tests/debug_menu_test.c`: DIALOG TEST open / line / circle / cross.
- **Why:** README known gap 4, debug menu step 5.
- **Real or guess or not tested:**
  - Buttons, dialog type, clear colour, line: real. The three numbers are 0 in the ctor
    and nothing read writes them (they may be written by code not read): shown as
    -1, 0, 0. The dialog's slide-in isn't ported (only its fade, as everywhere).
  - Cloud shot. Not tested on Windows. Not compared with PPSSPP.
- **How to test:** `CarnageHeartEXA-PC.exe --debug-menu`, DIALOG TEST, circle, cross.
- **Docs updated:** debug-menu.md, README, screens.md.
- **Known gaps:** BRIEFING, BATTLE SCENE, OKE EDIT, NET PLAY TEST and most SYSTEM tools.

## 2026-12-13: Debug menu: SYSTEM > UTILITY (OSK)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-utility-osk` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: SYSTEM > UTILITY is now its sub-menu (`FUN_08ae25bc`:
    MSGDIALOG, OSK). OSK (`FUN_08bc05a8`) opens the port's text keyboard on
    "CarnageHeart" (read from the EBOOT, `0x08c8bbd0`), limit 12, and keeps the
    accepted text for the next open as the game's static buffer does.
  - `tests/debug_menu_test.c`: UTILITY list, OSK open / OK / kept text / cancel.
- **Why:** README known gap 4, debug menu step 4.
- **Real or guess or not tested:**
  - Items, start text, limit, keep-on-OK: real. Title: the game's is Shift-JIS and the
    port's keyboard is ASCII, so none is shown (a port difference).
  - MSGDIALOG not ported (`FUN_08bc0428`: error dialog 0x80110301, then message 0x79
    with options 0x10, again while the answer is 1): the port has no message dialog.
  - Cloud shot of the keyboard. Not tested on Windows.
- **How to test:** `CarnageHeartEXA-PC.exe --debug-menu`, SYSTEM > UTILITY > OSK.
- **Docs updated:** debug-menu.md, README, screens.md.
- **Known gaps:** MSGDIALOG, the other SYSTEM tools.

## 2026-12-13: Debug menu: SYSTEM > PAD (button tester)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-pad-test` (not merged)
- **What changed:**
  - `src/game/debug_menu.c`: SYSTEM > PAD (`FUN_08bbd9ec`, update `FUN_08bbae58`): five
    rows (labels and the 14 button names read from the EBOOT) showing held, released,
    pressed, repeat and the fourth press kind; cross ends it.
  - `src/game/pad.c/.h`: `pad_released` (`FUN_08b0e9d4`).
  - `tests/debug_menu_test.c`: PAD rows.
- **Why:** README known gap 4, debug menu step 3.
- **Real or guess or not tested:**
  - Layout, labels, rows, buttons: real. Row 5 ("Delay", `FUN_08b0eaf4`): the port's
    `pad_trigger` (a fresh press) stands in; the game's meaning wasn't read.
  - Cloud run: holding circle shows CI on the Push row. Not tested on Windows.
- **How to test:** `CarnageHeartEXA-PC.exe --debug-menu`, SYSTEM > PAD, press buttons.
- **Docs updated:** debug-menu.md, README, screens.md.
- **Known gaps:** the other SYSTEM tools.

## 2026-12-13: Debug menu: SOUND TEST (BGM, SE, VOICE)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-sound-test` (not merged)
- **What changed:**
  - `src/game/debug_sound.c/.h` (new): the three SOUND TEST tools (BGM `FUN_08bb7960`,
    SE `FUN_08bb6824`, VOICE `FUN_08bb83b8`): 20-row lists of the BGM table, SE table and
    the 29 voice files (pointer table `0x08c8b63c`), master volume line, header and rows
    with the game's format strings read from the EBOOT (each checked for its
    conversions first); up / down / L / R / left / right with repeat and first-press
    wrap; circle plays, square stops, cross restores the volume and returns.
  - `src/game/sound.c/.h`: `sound_se_count`, `sound_se_row`, `sound_se_stop_all`
    (`FUN_08b27a60`).
  - `src/game/debug_menu.c/.h`: the three items run the tools; `debug_menu_step_pad`
    passes pressed / repeat / trigger.
  - `tests/debug_menu_test.c`: the tools' cursor, paging, volume wrap and texts.
- **Why:** README known gap 4, debug menu step 2.
- **Real or guess or not tested:**
  - Layout, columns, buttons: real (the three updates). The vtables were found by
    applying the EBOOT's relocations (the `lui 0` + `addiu` pairs point into the second
    segment, base `0x49bdf8`).
  - The master volume is the port's category volume (the game's is CSoundDriver's own,
    `+0x4194`): a stand-in. SE triangle and select reload: not ported.
  - Cloud run: all three lists drawn, SE 1 played (muted run). Music and voice files
    aren't in the cloud copy, so they weren't heard. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`;
  `CarnageHeartEXA-PC.exe --debug-menu`, SOUND TEST > BGM TEST, circle on a track.
- **Docs updated:** debug-menu.md (SOUND TEST section), README, screens.md.
- **Known gaps:** the other debug tools.

## 2026-12-13: The game's debug menu (--debug-menu): the menu tree

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-debug-menu` (not merged)
- **What changed:**
  - `src/game/debug_menu.c/.h`: the game's `CDebugMenu` (`FUN_088b8434` ..
    `FUN_088b861c`): the top menu (13 items) and the SYSTEM / LAND / SOUND TEST
    sub-menus, names and the 8 x 8 debug font read from the EBOOT; ENTRANCE, DESIGN
    (OKE Configuration) and BATTLE MODE run; the other items show "(not ported yet)".
  - `src/game/startup.c`: main loop states for the menu and Battle Mode run from it.
  - `src/pc/main.c`: `--debug-menu` (implies `--startup`).
  - `tests/debug_menu_test.c`, ctest `debug_menu`.
  - Docs: `docs/mod-features/debug-menu.md` (new), mod-features README,
    command-line-options.md, screens.md, README known gaps, DESIGN.md plan.
- **Why:** README known gap 4 (owner chose "menu first, then tools one by one").
- **Real or guess or not tested:**
  - Menu layout, font, buttons, item list: real (read from the export and the EBOOT).
  - The root test's save seed isn't ported (a new game stands in): a gap.
  - Cloud run: menu, SOUND TEST sub-menu, DESIGN and BATTLE MODE shown. Not tested on
    Windows. Not compared with PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then
  `CarnageHeartEXA-PC.exe --debug-menu`.
- **Docs updated:** see above.
- **Known gaps:** every tool except ENTRANCE / DESIGN / BATTLE MODE.

## 2026-12-13: Cursor breathing on Damage Settings, Battle Arena and Notes

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-cursor-breath` (not merged)
- **What changed:**
  - `src/game/ui.c/.h`: `ui_frame_color`, `ui_breath_bar` (a bar's alpha times the
    breathing) and `ui_breath_tint` (a picture cursor tinted grey 0.5 + 0.5 v), both as
    `FUN_088b4e84` draws a CCursorWnd.
  - Damage Settings (Test Program and Matchmaking, `+0xA0`, started by `FUN_088b53a4`),
    Battle Arena's Select Opponent list (`+0x298`, `FUN_0880eb90`; its measured grey
    0x6D6D6D is now colour 8 at the breathing alpha), Notes' cursor (`+0x2B4`,
    `FUN_088aaa34`, steady under menus and the keyboard) and its template / Copy from
    Card lists (`+0xD4`, `FUN_088a5770`) now breathe as the game's. Notes' cursor
    pulsed with the port's older 0.3 .. 1 sine before.
  - `tests/cursor_breath_test.c`, ctest `cursor_breath`.
- **Why:** README known gap 4, follow-up to the Customize Music breathing (PR 168).
- **Real or guess or not tested:**
  - which cursors breathe: real (every `FUN_088b3cc0` / `FUN_088b4284` caller in the
    export); the bar and tint formulas: real (`FUN_088b4e84`).
  - Cloud run: the Damage Settings bar pixel goes 57 -> 115 grey and back. Arena and
    Notes not shot. Not compared with PPSSPP; not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; Test Program >
  Damage Settings: the dark cursor box pulses lighter and back.
- **Docs updated:** screens.md (Battle Arena, Damage Settings, Notes).
- **Known gaps:** another CCursorWnd (`+0x980`, picture 0xB6, in an object made by the
  OKE Configuration and Team Formation managers, `FUN_088cc604`) also breathes; which
  screen it is wasn't pinned down, so not ported. The port's other cursors still use
  the older `ui_pulse` (other classes, not read).

## 2026-12-13: Docs: the battle menu has no lesson guide in the game

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-battle-guide` (not merged)
- **What changed:** docs only (story.md lesson guide row, DESIGN.md plan step 4).
- **Why:** README known gap 4 listed the battle menu's guide arrows (group 8) as not
  ported. The game builds the guide flags for that group (`FUN_0893b5f4`,
  `FUN_0893b69c` -> `FUN_0893a860`) but only the menus outside battle read them
  (`FUN_0893a850`'s callers); the battle menu (`FUN_08835708`), `FUN_0882c210` and
  `FUN_0887bffc` read only the limits.
- **Real or guess or not tested:** real (every caller of `FUN_0893a850` listed from the
  export); not compared with PPSSPP.
- **How to test:** nothing to run.
- **Docs updated:** story.md, DESIGN.md.
- **Known gaps:** none for this item.

## 2026-12-13: Customize Music: the cursor bar breathes

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-music-breath` (not merged)
- **What changed:**
  - `src/game/ui.c/.h`: `UiBreath` (`ui_breath_start / set / step / value`), the game's
    breathing pair of time values at a cursor bar's `+0x114` (`FUN_0888f3d8` family:
    `FUN_0888f474`, `FUN_0888fc48`, `FUN_0888f870`).
  - `src/game/bgm_custom.c`: the bar of the pane taking input breathes, the other is
    steady (`FUN_088b4284` on open and on each pane change); the bar's alpha is times the
    value (`FUN_088b4e84`). `bgm_custom_bar_alpha` for the test.
  - `tests/bgm_custom_test.c`: the tracks' bar breathes 0.7 .. 1, the lists' stays 1,
    and they swap on cross.
- **Why:** README known gap 4 (Customize Music breathing).
- **Real or guess or not tested:**
  - loop times, eases and the 0.7 base: real (read from the code).
  - `FUN_0888f870` also returns 1 on a flag from `FUN_08bc2d40`, an empty function in
    this build: taken as never set (guess).
  - Cloud run: the bar's pixel goes 57 -> 115 grey and back every 36 frames. Not
    compared with PPSSPP; not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, Battle Mode save,
  System Menu > Customize Music: the dark cursor bar gently pulses lighter and back.
- **Docs updated:** screens.md (Customize Music lists row).
- **Known gaps:** other cursor bars of the same class (`CCursorWnd`, e.g. the parts list
  `+0x2B4`, Damage Settings) also breathe by the code; the port's other menus still use
  the older `ui_pulse` approximation.

## 2026-12-13: Story Mode: its own OKE card and team counts, the Shop's card items

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-story-cards` (not merged)
- **What changed:**
  - `src/game/savedata.c/.h`: the story's most OKE cards (`+0x2B74`) and teams
    (`+0x2B78`), and `savedata_cards_shown` / `savedata_teams_shown` (Story Mode: those
    counts; Battle Mode: 32 / 16).
  - `src/game/shop_menu.c`: Other items of types 0 / 1 add their value to those counts
    (`FUN_08a721a8`).
  - `src/game/scene.c`: when a lesson switches on Select OKE Card with the count at 2, it
    becomes 8 (`FUN_088e15e0`).
  - Card grids (Select OKE Card, Notes and Software's Copy from Card, Team Formation's
    members and the sim card numbers) and team lists (Team Formation, Battle Arena's Select
    Team, Mission) use the counts; the two team numbers after Story's last get the network
    mark `bf_neticon` (`FUN_08acc45c`).
  - `tests/story_cards_test.c`, ctest `story_cards`.
- **Why:** README known gap 4 ("Shop: Story Mode card items, types 0 / 1").
- **Real or guess or not tested:**
  - counts, the 2 -> 8 rule and the Shop item values: real (read from the code and the
    EBOOT's item table); ctest `story_cards` passes.
  - Story step 48 cloud run: Select OKE Card has 8 cards (13 downs wrap back to card 04).
  - Not compared with PPSSPP; not tested on Windows. The `bf_neticon` place is a guess
    beside the number.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, load a Story save,
  OKE Configuration > Select OKE Card: only the story's cards (8 after the first lessons).
- **Docs updated:** screens.md (Shop Other items, Notes), story.md (story block table).
- **Known gaps:** a story saved by the port before this change that bought card items
  doesn't get them back; team trades and the network lists still count 32 / 16.

## 2026-12-13: Story Mode: the lessons' guide arrows

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-lesson-guide` (not merged)
- **What changed:**
  - `src/game/lesson_guide.c/.h` (new): the lesson's guide entry (`+0x2B28`, ops
    0x2D / 0x2E), its (group, item) pair from the EBOOT's table at `0x08c815f8`, the
    item check (`FUN_0893c16c`) and the screen check (`FUN_0895ea0c`).
  - `src/game/ui.c/.h`: `UiMenuItem.guide`; menus draw the bobbing left arrow
    (`bf_u_arr0`) beside the item the lesson leads to (`FUN_08897248`, `FUN_08899078`).
  - `src/game/menu_title.c/.h`: `menu_title_guide`; the title bands show the circle
    button and the U-turn arrow when the lesson's item is elsewhere (`FUN_089610ac`,
    +0x57C), not while a script window is up.
  - The menus set their items' words: the hub, OKE Configuration, Customize, Hardware,
    Software, Team Formation, Battle, Test Program, its field menu, Battle Arena,
    Mission, Matchmaking, Shop, System Menu. Their screens set the title check.
  - `key_guide_draw_key` (one button), `savedata_story_2b28`, `scene_active`.
  - `tests/lesson_guide_test.c`, ctest `lesson_guide`.
  - Docs: story.md, screens.md, DESIGN.md plan.
- **Why:** README known gap 4 ("lesson input lock"). The game locks nothing; the
  old note was a misreading.
- **Real or guess or not tested:** rules, places, pictures and the 0.4 s bob read from
  the code; which manager's title check wins when two run in the same frame (OKE
  Configuration with Hardware or Software open) is a guess (the sub-screen's). The
  battle menu's guide (group 8) isn't drawn. Cloud shots with a temporary hack forcing
  the entry: the arrow on the hub's OKE Configuration, on OKE Configuration's Hardware
  and Hardware's CPU, and the mark on Battle's title. Not compared with PPSSPP; not
  tested on Windows; not seen in a real lesson run.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; Story Mode,
  take a lesson that asks you to open a menu: an arrow bobs beside the item to choose,
  and on a wrong screen the title band shows the circle button and a U-turn arrow.

## 2026-12-13: Docs: crash option blast and shields are already ported

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-crash-docs` (not merged)
- **What changed:**
  - `docs/battle.md` (wreck row) and `docs/coverage.md` (Options row, the gaps list and
    the suggested order) said the crash option's blast damage and the shields weren't
    ported, and that flyers ignore Set Flying Altitude. All three are in the code:
    `final_blast` in `battle_sim.c` (PR 109, `FUN_0884c24c` -> `FUN_0881f11c`), the
    shield's x 0.7 (PR 109) and `t_set_altitude` (PR 144). Docs only, no code change.
- **Why:** README known gap 4 ("crash option's blast damage") turned out to be stale.
- **Real or guess or not tested:** `chexa-battle-test --options -v` run on Linux
  2026-12-13: Self-Destruct wrecks its OKE and the neighbour loses 599 HP; a Shield
  turns a 70 hit into 49; 0 failures. Not compared with PPSSPP.
- **How to test:** nothing to build; read the two docs.

## 2026-12-13: Menus: OKE Config parts list slides, Assign Button checklist cursor

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-list-slides` (not merged)
- **What changed:**
  - `src/game/oke_menu.c`: the OKE Configuration parts lists (`FUN_088db208`) slide
    their cursor bar (1/12 s, `FUN_088b3f40`), slide the rows in from 16 px when the
    list scrolls a row, and slide the scroll bar's thumb (`FUN_088b2b7c`); a wrap jumps.
    The name under the bar is white only where the bar covers it.
  - `src/game/ui.c/.h`: `ui_scroll_thumb_y`, `ui_scroll_bar_at` (the bar with its thumb
    at a given place).
  - `src/game/oke_param.c`: Assign Button's checklist (`FUN_08a700c0`) slides its
    cursor like the other lists (1/6 s, 1/60 s round) and, held, stops at the ends.
  - `tests/value_window_test.c`: thumb place checks.
- **Why:** README known gap 4 ("checklist cursor, long-list scroll").
- **Real or guess or not tested:** times and rules read from the code; the rows' clip
  area is a guess; the checklist tick's 1/12 s change and the Edit Chips value lists'
  own scroll aren't ported (not read far enough). Cloud shots of the Body list show
  the rows mid-slide. Not compared with PPSSPP; not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, OKE
  Configuration > Hardware > Body: hold down past the 8th row: the rows, the bar and
  the thumb glide instead of jumping. Edit Chips: a Button Input chip's Assign Button
  checklist: the cursor glides; holding down stops at the last row.
- **Docs updated:** `docs/screens.md`.

## 2026-12-13: Battle: aim at the target's part (Change Sight Location, BODYBONE)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-target-part` (not merged)
- **What changed:** `src/game/battle_sim.c`, `oke_script.c/.h`, `battle_sim.h`:
  - the body file's `BODYBONE` line is read (`OkeScripts.body_bone`, CBattleOke
    `+0x9700`): an OKE is aimed at the centre of that bone's hit boxes (`FUN_0883e2c4`
    via `FUN_0883d5e8`) instead of bone 0;
  - Change Sight Location's value (`+0x9f80`) now picks the target's weapon mount: its
    bone's boxes while a weapon is fitted there and the part has HP, else the body;
  - it is used by the gun sight, the gun's aim height, the launcher lob, and every
    bullet carries it (`Shot.target_part`, game `+0x1ac`, handed to split children)
    for its homing and split time;
  - new ctest `battle_aim_part`; `battle_shell_gravity` now measures where the shell
    comes down through the aim point's height (the point is higher than bone 0 was).
- **Why:** README known gap 4, battle item "Selecting a target part (weapon mounts)".
- **Real or guess or not tested:**
  - real: the rules (read from `FUN_0883e2c4`, `FUN_0883dd78`, `FUN_08849564`, the body
    file writer naming `+8` BODYBONE, and `+0x9f80` as the weapon loop's part);
  - kept at bone 0 on purpose (the game uses `FUN_0883d5c0` there): blasts, mine
    child bullets, Projectile Deflector; Assess Line of Fire not changed;
  - the Lightning Stunner check now hits 21 of 60 shells (13 before), as the shells
    come down at body height;
  - not compared with PPSSPP; not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle
  where your OKE's program uses Change Sight Location (W1) on a locked target: the
  reticle shows `W1` and shots go for that weapon; break it and they go for the body.
  `chexa-battle-test --aim-part -v`.
- **Docs updated:** `docs/battle.md`, `docs/coverage.md`, `docs/program-format.md`,
  `docs/DESIGN.md`.
- **Known gaps:** the game's own lead in `FUN_0883e2c4` (target velocity x distance /
  speed) is still the port's `aim_point` stand-in for x/y.

## 2026-12-13: Battle: the stun status (Stunner bullets, type 6 armour)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-battle-anim` (not merged)
- **What changed:** `src/game/battle_sim.c`: the game's stun (CBattleOke `+0xb144`,
  `FUN_0883de64`), which the port didn't have:
  - bullets with flag 4 (6, 7, 22: weapons 7, 8, 23) stun the OKE they hit, at the
    bullet's rate (40 / 60 / 100); type 6 additional armour stuns a melee attacker
    (rate 100) when the hit part is still on; type 5 armour on the hit part protects;
  - the time depends on the stunned OKE's CPU (a faster CPU longer, TP-16 never);
  - while stunned the OKE's chip program, move observer, sight and firing stop, and the
    attack's homing turn is skipped;
  - log line `OKE n stunned for t s (rate r)`; new ctest `battle_stun`.
  - `copy_card_from_save` (PR 161) now skips without the disc instead of failing, as
    one shell line instead of a fixture.
- **Why:** README known gap 4, battle items ("Armour type 6 hurting the attacker"),
  which turned out to be this missing status; owner chose to port it as one PR.
- **Real or guess or not tested:**
  - the rules and numbers: real (read from the code, tables from the EBOOT);
  - which port functions match the skipped game functions: the program, the observer,
    the sight, the trigger and the homing turn are clear; `FUN_088503e4` has no port
    counterpart; a per-part timer the stun zeroes isn't ported;
  - weapon sweep: weapons 7 and 8 stun their target (33 cases each); weapon 23 (the
    Lightning Stunner, a launcher) didn't in the sweep because the sweep fires one
    volley at a small target 50 ahead and the shells' 8 degree cone lands them just
    beside it. Traced (owner asked): its shells only stun on a direct hit (bullet 0x16
    has no blast flag 0x20, so a ground hit does nothing, `FUN_08813fa4`). The lob aims
    at the shooter's target OKE (`FUN_08811940` -> `FUN_0881efcc` with `FUN_0883d560`:
    +0x9f78, else +0x9f74), not at the reticle's mark: the port now does that too (no
    target in Firing Direction). New check in `battle_stun`: 20 shells each at 50 /
    100 / 150 ahead hit 13 times and stun 12 times (the same before the aim change:
    there the mark sits on the target);
  - not compared with PPSSPP; not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle
  where an OKE with a Stunner-type gun (weapons 7 / 8) hits one with a fast CPU: the
  target should stand still briefly after hits; the Lightning Stunner (weapon 23)
  stuns when a shell lands on the body. `chexa-battle-test --stun -v`.
- **Docs updated:** `docs/battle.md` ("Stun", the melee table).
- **Known gaps:** nothing is drawn for a stunned OKE (not found in the code).

## 2026-12-13: Software Setup Copy from Card: From Save Data

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-copy-save` (not merged)
- **What changed:** `src/game/oke_soft.c` (Software Setup > Copy from Card):
  - Copy from Card first opens the game's small list of the two ways (mode 0x20):
    "From Another OKE Card" (the old card list) and "From Save Data" (CSoftString 0x21,
    help 0x244 / 0x245);
  - From Save Data picks a Story or Battle Data file (the port's two plain menus, as
    Notes' Copy from Card), lists that save's 32 cards (title 0x21) and copies the chosen
    card's program over this card's after the same question (0x182 / 0x183); this save's
    cards are kept aside while the other's are shown and put back afterwards;
  - cross on a card list goes back to the two ways with the "Software Setup" title;
  - status 4+ cards are refused as private, as `FUN_08a81fe8` does;
  - new ctests `copy_card_saves` + `copy_card_from_save`.
- **Why:** README known gap 4 (Copy from Card "another save file" not ported).
- **Real or guess or not tested:**
  - the modes, strings and rules: real (read from `FUN_08a83b64` and its cases);
  - the menu's place and width follow Example Solution's list (same frame part 0x99
    and placement call `FUN_08a9578c`): not compared with PPSSPP;
  - cloud run: menu, kind, files, other save's cards, question, copy and the back path
    all seen (shots). Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, Software
  Setup > Copy from Card > From Save Data > Battle Data > a save > a card > Yes.
- **Docs updated:** `docs/screens.md` (Copy from Card row).
- **Known gaps:** refusals show on the help line, not the game's dialog (as before).

## 2026-12-13: OKE Config parts lists: the part viewer slides in

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-parts-slide` (not merged)
- **What changed:** `src/game/oke_menu.c`: when a parts list opens in OKE
  Configuration > Hardware (Body, CPU, armour, weapons, options), the part viewer at
  the top right slides in from half its width to the right while its frame fades in,
  over 1/12 s, as the Shop's viewer does since PR 155.
- **Why:** README known gap 4 (the parts lists' viewer slide, noted in PR 155).
- **Real or guess or not tested:**
  - the slide: real (`FUN_088f4bc4`, called by each list's open, places the viewer at
    0x1E0 - width and runs `FUN_088de768`: +w/2 to 0 and alpha 0 to 1, 1/12 s);
  - the 3D model isn't faded: not read (same as the Shop);
  - cloud shots: 3 frames after opening the CPU list the viewer is offset right and
    faint, at 1 s it is in place. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, OKE
  Configuration > Hardware > CPU (or any part): the viewer slides in.
- **Docs updated:** `docs/screens.md` (The parts lists row).
- **Known gaps:** none new.

## 2026-12-13: Stick camera eases like the game's in the direction and range views

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-angle-camera` (not merged)
- **What changed:** `src/game/soft_angle.c` (Software Setup > Edit Chips > Specify Range
  and the Direction editors): the stick camera is now the game's `CAnalogRotator`
  (`FUN_08b04840` / `FUN_08b048f8` / `FUN_08b04ce4` / `FUN_08b050ec`):
  - the stick byte becomes a level: nothing within 64 of the centre (half the throw),
    then 1..63 out to the edge (the port used a 20% dead zone and a straight scale);
  - the turn speed is 0.0212 (round) / 0.0159 (up and down) rad x level / 63 a frame;
  - when the level changes, the speed eases from the speed it has now to the new one
    over 1/6 s (half-sine), so the camera starts and stops smoothly.
  - `soft_angle_input` takes the frame time; the test `value_window` checks the stick
    levels and the ease.
  - docs/screens.md: the Direction row wrongly said the stick wasn't ported at all.
- **Why:** README known gap 4 (direction / elevation camera ease).
- **Real or guess or not tested:**
  - the rotator, its numbers and the ease: real (read from the code);
  - that the byte read by `FUN_08b0ebb4` / `FUN_08b0ebfc` is the raw stick: guess from
    the call chain, not compared with PPSSPP;
  - cloud run: full tilt turns the range view, a half tilt (180) doesn't. Not tested on
    Windows or with a real stick.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Software
  Setup > Edit Chips > a Lock-On chip > Specify Range: tilt the stick (or IJKL).
- **Docs updated:** `docs/screens.md` (Range editor, Direction / elevation rows).
- **Known gaps:** the elevation view has no stick camera in the game either.

## 2026-12-13: Mission screen checks the team against the mission's rules

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-mission-slides` (not merged)
- **What changed:** `src/game/battle_menu.c` (Story Mode > Battle > Mission):
  - the mission's rule set (`CRegulationDataBase`) is built from its record as
    `FUN_08886d0c` does, and the mission team is checked with `team_rules_check_team`
    (`FUN_0881bb74`);
  - Start Mission is greyed (`FUN_0881c25c`) with help 0x2F / 0x30 when no usable team
    is selected, and with the game's breach line (`FUN_08b7c75c`, strings 0x1C-0x26)
    when the team breaks a rule; those help lines are red; circle on it only beeps. The
    port's old pop-up messages (0x2F, 0x1C) on Start Mission are gone.
  - a log line `mission rules: team N, Start Mission on/greyed (help 0x..)[: text]`;
    the `mission_screen` ctest now expects "Start Mission on (help 0x2E)".
  - The Mission windows have no slide-in in the game (`FUN_0881da8c` only shows them;
    the menu's open is the one animation, already ported): docs corrected.
- **Why:** README known gap 4 (Mission screen slide-ins and rule checks).
- **Real or guess or not tested:** read from the code (real). The breach path was seen
  only with a temporary local hack (mission 39 given record 18's rules), since the
  missions with rules are lessons the cloud run doesn't reach. Not compared with
  PPSSPP; not tested on Windows.

## 2026-12-13: Parameter sub-menu panels and value windows fade and slide in

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-param-submenu` (not merged)
- **What changed:** `src/game/oke_param.c` (Edit Chips > a chip's parameter sub-menu,
  modes 0x13-0x15):
  - opening the sub-menu fades the chip window (`CPgChipRefWnd`) and the value panel
    (`CPgChipInfoWnd`) in over 1/6 s (`FUN_08a84270`);
  - each value window (list, Assign Button's checklist, dial, the second dial after
    "Value" / "Specify Altitude") comes in from half its width to the right and fades
    in over 1/12 s (`FUN_08a8e358`, `FUN_08bb5014`, `FUN_08bb66f4`, `FUN_08a93f28`);
  - the info list beside it fades in over 1/12 s (`FUN_08a88ba4`);
  - a list's cursor slides to its row over 1/6 s, 1/60 s when it goes round
    (`FUN_0893cd14` -> `FUN_0893e2ac`), its white text cut to the bar; a held up / down
    now stops at the list's ends and a fresh press goes round (the port went round
    when held too).
  - `src/game/picture.c`: `draw_alpha_set` / `draw_alpha_apply`, one alpha for every
    picture, text and fill drawn while it is set (a window's fade over all its pieces);
    `src/game/ui.c`: `UiPopup.slide` / `cursor_at` for a sliding list cursor.
  - `tests/value_window_test.c` checks the slide offsets, the cursor times (step, going
    round, 2-row lists, mouse) and the alpha.
- **Why:** README known gap 4 (Parameter sub-menu animations).
- **Real or guess or not tested:** times and distances read from the code (real); the
  ease is the game's time-value curve (1 + e^-4 - e^(-4t/T)) as for the other windows.
  Not read: Assign Button's checklist cursor (jumps, goes round when held) and a long
  list's scroll ease. Not compared with PPSSPP; not tested on Windows.

## 2026-12-13: Customize Music cursor bars slide, track list scrolls smoothly

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-music-slides` (not merged)
- **What changed:** `src/game/bgm_custom.c` (System Menu > Customize Music, input
  `FUN_08888af8`):
  - both cursor bars (lists `+0x294`, tracks `+0x3FC`) slide to their new row over
    1/12 s (`FUN_088b3f40`);
  - the track list's rows slide 17 px over 1/12 s when it scrolls (`+0x564`,
    `DAT_08bdc54c`);
  - a wrap places everything at once;
  - the bars' colours cross-fade 8 <-> 9 over 1/18 s when the pane changes
    (`FUN_088b40ac`). The tracks' bar is now colour 9 while the lists take input, as in
    the game (the port drew it colour 8 always);
  - the white text inside a bar is drawn through a scissor on it, like the game's
    stencil.
  - `bgm_custom_bar_y` / `bgm_custom_scroll` for the test; `tests/bgm_custom_test.c`
    checks the bar mid-slide, at rest, a wrap, and the 17 px scroll.
- **Why:** README known gap 4 (Customize Music cursor and list scroll slides).
- **Real or guess or not tested:** times, distances and colours read from the code
  (real). The tracks' clip rectangle is a guess. The bar's breathing (`+0x114`) isn't
  ported (its use in the draw wasn't found). Not compared with PPSSPP; not tested on
  Windows.
- **How to test:** System Menu > Customize Music: move up and down (the bar glides),
  open a list (the bars' colours swap smoothly), scroll the tracks past the 12th (the
  list slides up).

## 2026-12-13: Shop viewer and map window slide in; body hidden while the list moves

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-shop-windows` (not merged)
- **What changed:** `src/game/shop_menu.c`:
  - opening a part category slides the viewer in from half its width (64 px) to the
    right while its frame fades in (`FUN_08a74510` -> `FUN_088de768`);
  - in Other, the map window slides in from 0x45 to the right and fades in each time it
    appears (`FUN_08a73208` -> `FUN_0882f950`);
  - both over 1/12 s (`DAT_08bc60e0`);
  - in Body, the body model isn't drawn while the list moves: up or down held with room
    to move, or within 0.25 s of the last move (`FUN_08a75008`, `+0x67C`). The frame
    stays (`FUN_088de34c` only switches the model).
- **Why:** README known gap 4 (Shop windows' slide-in, body view while scrolling).
- **Real or guess or not tested:** distances, times and the hide rule read from the code
  (real). The viewer's fade is drawn on the frame only; whether the game's alpha reaches
  the 3D model wasn't read, so the model is at full alpha while sliding. Not compared with
  PPSSPP; not tested on Windows. Cloud frames show all three.
- **How to test:** Battle Mode > Shop > Body: the viewer slides in from the right; press
  down: the body disappears for a quarter second, then shows the new body. Shop > Other:
  the map picture slides in from the right.

## 2026-12-13: Shop item list scrolls and its cursor slides like the game's

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-shop-slides` (not merged)
- **What changed:** `src/game/shop_menu.c`: the Shop's item list (`CShopSelectWnd`,
  input `FUN_08a75ca4`, draw `FUN_08a7604c`). Moving past the shown rows scrolls one row
  and the rows slide in from 16 px away; the cursor bar slides to its new row; both over
  1/12 s on the time-value ease. A wrap (up on the first item, down on the last) places
  everything at once, as in the game. The white text inside the bar is drawn through a
  scissor on the bar, like the game's stencil, so it stays right while the bar moves.
- **Why:** README known gap 4 (Shop: list and cursor slide).
- **Real or guess or not tested:** times, distance and wrap rule read from the code
  (real). The rows' clip rectangle is a guess (the rows' area). Not compared with PPSSPP;
  not tested on Windows. Cloud frames show the bar sliding and the list scrolling.
- **How to test:** Battle Mode > Shop > Other (11 maps for sale in a new game): press
  down past the eighth row; the list moves up smoothly, and the cursor bar glides between
  rows.

## 2026-12-13: Every menu opens with the game's slide and fade

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-menu-open` (not merged; built on
  `claude/project-thread-s2fc7q-hardware-page`)
- **What changed:** `src/game/ui.c/.h`: `ui_menu_open` now does the game's open instead of
  the port's guess (32 px over 1/6 s). A `CTopMenuWnd` slides in from half its button
  picture's width to the left (`FUN_08ad6f98`, `+0xa4` from `FUN_08ad62b0`); a root menu
  (Battle Mode / Story Mode top menu) from 0x78 to the left (`FUN_08ad9630`). Both fade
  0 -> 1 over 1/12 s. This reaches all of the port's `ui_menu_open` calls (about 75, in
  battle_menu, oke_menu, oke_soft, oke_custom, oke_notes, oke_param, team_menu, shop_menu,
  matchmake, the Network Play rooms, the Replay menu, entrance). `ui_menu_open_page` from
  the Hardware page-turn PR is folded into it. `ui_menu_close` is unchanged.
- **Why:** owner OK (2026-12-13) after the Hardware page-turn PR found that the game uses
  one open animation for all these menus.
- **Real or guess or not tested:** distances and times read from the code (real); the
  game calls these opens from 27 + 2 places and opens the Hardware menu with them too
  (`FUN_08ad8880`). Not checked one by one that the game re-opens each port menu at
  the same moments the port does (for example on return from a sub-screen). The close is
  still the port's. Not compared with PPSSPP. Cloud frames: Battle Mode top menu and OKE
  Configuration menu slide in over about 5 frames.
- **How to test:** open any menu screen (Battle Mode top menu, OKE Configuration, Team
  Formation, Shop): the buttons come in quickly from the left while fading in.

## 2026-12-13: Hardware menu page turn slides like the game's

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-hardware-page` (not merged)
- **What changed:** `src/game/ui.c/.h`: new `ui_menu_open_page` (folded into `ui_menu_open` by the next entry), the game's `CTopMenuWnd`
  open (`FUN_08ad6f98`): the buttons slide in from half the button picture's width to the
  left (`+0xa4`, `FUN_08ad62b0`) while fading 0 -> 1, both over 1/12 s. `src/game/oke_menu.c`:
  right / left on the Hardware menu (`FUN_08ad8ad4`) now opens the new page with it,
  instead of the port's general open slide (32 px over 1/6 s).
- **Why:** README known gap 4 listed the Hardware page slide as not ported.
- **Real or guess or not tested:** slide distance, time and fade read from the code (real).
  The ease is the time-value ease the port already uses (assumed same as `FUN_08ad7248`).
  What happens to the old page during the turn isn't read (the port hides it at once). Not
  compared with PPSSPP. Checked on cloud frames 600-606 (new page invisible on the press
  frame, sliding in, settled by about 5 frames).
- **How to test:** OKE Configuration > Hardware, press right then left: the other page
  slides in from the left over about 1/12 s while fading in.
## 2026-12-13: Hardware info window slides and fades in

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-hardware-anim` (not merged)
- **What changed:** `src/game/oke_menu.c`: the info window on the Hardware menu (the
  part's stats, right side) now opens like the game's (`FUN_089f44e4`). Each time the
  Hardware menu is entered (from OKE Configuration, or back from a parts list or
  slider), it slides in from half its width to the right and fades in over 1/12 s.
  `src/game/ui.c/.h`: `ui_five_piece_alpha` (the stripe window with an alpha).
- **Why:** README known gap 4 (small screen animations).
- **Real or guess or not tested:**
  - Start x, alpha 0 -> 1 and 1/12 s: real (the code and the EBOOT's constants at
    `0x08bc60d8`-`e0`). The constants are read from the file before the start-up
    constructors run; they look like plain constants, but that is not checked.
  - Ease: the game's time-value ease (k = 4), as the port's other tweens.
  - Cloud shots frames 519-530: `/mnt/project-files/readme-gaps/topmenu/hardware-info-open-frames-519-530-cloud.png` (real).
  - Not done: the page slide between Hardware pages (`FUN_08ad6f98`); the port still
    uses its own menu open slide there.
  - Windows, PPSSPP comparison: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, OKE Configuration
  > Hardware on a card in use: the info window on the right slides in from the right and
  fades in (very quick, 5 frames). Open Body and back out with cross: it does it again.

## 2026-12-13: Snapshot window "fade-in" gap: the game has none (docs only)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-snapshot-fade` (not merged)
- **What changed:** `docs/screens.md` Snapshot row: the "window's fade-in isn't ported" note
  is replaced by what the code shows. The Snapshot window (`+0x6ee0`) is created with a
  fixed alpha and no parent (`FUN_08a76f08`, `FUN_08ae27a8`), its activate
  (`FUN_08ae34fc`) only marks it active, and nothing starts a fade on it. The port's
  full-alpha drawing already matches.
- **Why:** README known gap 4 listed this fade as missing.
- **Real or guess or not tested:** read from the code and the EBOOT's vtable at
  `0x08c9c890` (real). Not compared with PPSSPP.
- **How to test:** nothing to test (docs only).

## 2026-12-13: Damage Settings cursor slides between rows

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-damage-slide` (not merged)
- **What changed:** `src/game/damage_wnd.c/.h`: the cursor box of the Damage Settings
  window (Test Program, and Matchmaking's copy) slides to the new row over 1/12 s like
  the game's (`FUN_088b3f40`, slide time `+0x158` = 1/12 s set in `FUN_088b3c6c`).
  `damage_wnd_update` now takes the frame time.
- **Why:** README known gap 4 (small screen animations).
- **Real or guess or not tested:**
  - Slide target (8, 6 + 14 row, 0x42 x 0xE) and time: real (read from the code).
  - The ease curve: a guess. It is the game's common time-value ease
    (`1 + e^-4 - e^(-4 t / time)`, seen in `FUN_08805254` and others); this box's own
    reader wasn't traced.
  - Cloud shots frames 740-770 show the box sliding over about 5 frames (real):
    `/mnt/project-files/readme-gaps/topmenu/damage-cursor-slide-frames-740-770-cloud.png`.
  - Windows, PPSSPP comparison: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, Battle Mode >
  Battle > Test Program > Damage Settings, press up / down: the dark box glides to the
  next row instead of jumping.

## 2026-12-13: Battle Mode top menu picture rises in

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-topmenu` (not merged)
- **What changed:** `src/game/battle_menu.c`: the picture of the item under the
  cursor on the Battle Mode top menu (and the Story Mode hub, same screen) now rises in
  like the game's (`FUN_08a60530`, `FUN_08a6070c`, `FUN_08805254`): each time the menu
  comes on top or the item changes, over 0.25 s it moves up from 1/10 of its height
  lower and fades from 0.2 to full, on the game's exponential ease.
- **Why:** README known gap 4 (small screen animations).
- **Real or guess or not tested:**
  - Timings, start values and ease: real (read from the code).
  - Cloud shots frames 380-460 show it rising and fading in (real):
    `/mnt/project-files/readme-gaps/topmenu/`.
  - Restarting it when the menu comes back on top after a sub-screen: read from
    `FUN_08838468` (state 1 entry), not compared with PPSSPP.
  - "Back to the title?" on cross: not ported. The game's top menu code reads only
    circle, so the game may ignore cross there; the port's cross goes back to the title.
    Not checked against PPSSPP.
  - Windows: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start Battle
  Mode, move the cursor up and down on the top menu: the big picture top right slides
  up a little and fades in each time.

## 2026-12-13: Own maths functions, so Windows and Linux battles stay in step

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-netmath` (not merged)
- **What changed:** new `src/game/dmath.c` / `dmath.h`: the port's own `sin cos tan
  atan atan2 asin acos exp log log10 log2 pow hypot` (double and float), worked out in
  double with only `+ - * /` and `sqrt`, then rounded once. `src/game/dmath_force.h` is
  force-included into every C file of `chexa_core` (CMakeLists.txt), so the usual names
  go to these with no game file changed. `-ffp-contract=off` on every target (no fused
  multiply-add). The game's text files (OKE scripts in `oke_script.c`, model files in
  `okemodel.c`) are read with the own `dm_sscanf` (`%d %f %Ns`) instead of `sscanf`.
  The Network Play build id is now only the git commit (no `-windows` / `-Linux`).
  New test `chexa-dmath-test` (ctest `dmath_accuracy`).
- **Why:** README known gap: a Windows PC and a Linux PC could not play Network Play
  together. The owner's lockstep run gave a different battle hash on Windows than on
  Linux because the two C maths libraries round the last bit differently.
- **Real or guess or not tested:**
  - Every function is within one float step of the C library over 400 000 inputs each
    (real, cloud). Where they differ by one step, my result equals the double-precision
    reference and the 32-bit glibc `sinf`/`logf` don't (real, cloud check): the 32-bit
    Linux library is the less exact one.
  - The test's fingerprint `9100f18c0195e674` is the same built 32-bit and 64-bit, at
    -O0/-O2/-O3 and with -march=haswell (real, cloud). The Windows (MinGW) fingerprint:
    **not tested** (Wine crashes in the cloud container). Every game C file compiles
    with the MinGW compiler and the force-include (real, syntax check only).
  - All battle, map, terrain and seed ctests still pass on Linux (real). The lockstep
    hash on Linux changed from `12bf318a6a47efa3` to `fe9aaf70a8d690ff` (same 2598
    steps, same 617 shots), because the 32-bit glibc results were the ones a step off.
  - Windows and Linux giving the same lockstep hash: **not tested**.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, copy
  `build/win32/chexa-dmath-test.exe` and `build/win32/chexa-battle-lockstep-test.exe`
  to `C:\chexa-pc-windows`, then in that folder run `chexa-dmath-test.exe` (must end
  `fingerprint 9100f18c0195e674` and `all passed`) and
  `chexa-battle-lockstep-test.exe --disc C:\psp\chexa --elf EBOOT.elf` (the last hash
  must be `fe9aaf70a8d690ff`, the Linux one).

## 2026-12-13: Set Flying Altitude chip works (read from the EBOOT's machine code)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q` (not merged)
- **What changed:** the Set Flying Altitude chip (0x2C) now changes a flying OKE's
  height. Before, it did nothing. Mode "up" adds 10 to the flying altitude, "down" takes
  10 away (kept to 20-100), and a number sets it. Only flying bodies (movement type 4)
  take it; walkers, tanks and hovering bodies refuse it (result 6) and nothing changes.
  The chip is done at once (it never waits). The flying OKE then climbs or sinks to the
  new height at its own climb and sink speed, which the port already had.
- **Why:** README known gap. The chip's function isn't in the Ghidra export, so it was
  read from the EBOOT's machine code (`0x08844e54`, the +0x98 slot of the chip target's
  vtable at `0x08C8F4FC`).
- **Real or guess or not tested:**
  - the chip's rules (type 4 only, result 6, +10 / -10 / set, 20-100, no wait): real
    (machine code).
  - the flyer reaching the new height: real in the cloud (`battle_altitude`: every
    body, every mode); how fast and how much it swings: the port's existing flight step,
    not compared with PPSSPP.
  - Windows: not tested.
- **How to test:** `ctest -R battle_altitude` (needs `CHEXA_DISC`). On Windows, see the
  pull request's steps: a card with a flying body and the chip in its program climbs in
  Test Program.
- **Docs updated:** `docs/battle.md` (the chip's paragraph; the stale "flying bodies
  aren't simulated" line removed), `docs/program-format.md`, `docs/coverage.md`,
  `docs/battle-coverage.md`, `README.md`.
- **Known gaps:** a flyer swings by up to about 2.5 units round 100 before settling,
  as the port's flight step does; not checked against PPSSPP.

## 2026-12-13: OKEs cast the game's shadow

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-shadows` (not merged)
- **What changed:** every OKE in battle now has the game's shadow: a soft dark spot
  (`shadow/kage00.gim` round, or `kage01.gim` rounded square for the long bodies) on
  the ground under it, twice the body's shadow box, turned with the OKE and lying on
  the land's cells so it follows the hills. New `src/game/shadow.c`, drawn from
  `battle.c` after the land and scenery; `terrain.c` gives the cells' corners.
- **Why:** README known gap ("OKEs cast no shadow").
- **Real or guess or not tested:**
  - pictures, per-body table (`0x08c8a120`), spot size and placement, cell choice,
    projection and render states: real (Ghidra export, `FUN_08a711a8`,
    `FUN_08a713cc`, `FUN_08a718e0`, `FUN_08a71828`).
  - the blend (the game's draw keeps the scene's), fog restored after, and drawing
    before the OKEs: guess.
  - the look: checked only on a cloud screenshot (Mission 1, before / after); not
    compared with PPSSPP; Windows not tested.
- **How to test:** `ctest -R battle_shadow` (needs `CHEXA_DISC`). In the game, any
  battle: a dark soft spot under each OKE, also under flying ones (on the ground).
- **Docs updated:** `docs/battle.md` ("Shadows"), `docs/startup.md`, `README.md`.
- **Known gaps:** not in the 3D previews that use `battle_preview_draw`; the land's
  3 x 3 divided cells don't exist in the port, so the shadow uses the 2 x 2 cells.

## 2026-12-13: Story Mode later steps run in the cloud (docs only)

- **Date:** 2026-12-13
- **Branch and commit:** `claude/project-thread-s2fc7q-story` (not merged)
- **What changed:** no code. `docs/story.md` gains part 6, the results of a scripted
  cloud run through the later steps, and the mission route used; its Mission row now
  describes the real Mission screen (PR 88). README's Story Mode row and known gap say
  exactly what was and wasn't checked.
- **Why:** README known gap "later steps are less tested than the first lessons".
- **Real or guess or not tested:**
  - all 85 steps start; all 11 missions reach the battle and, won by
    `--battle-result win`, move the story on; the ending plays and Story Data is saved;
    lesson days 7-13 open their Lesson screens and start the first lesson: real (cloud
    run, logs and screenshots).
  - later lessons played to the end, real (unforced) mission battles, music: not tested.
  - Windows: not tested.
- **How to test:** the mission route in `docs/story.md` part 6.
- **Docs updated:** `docs/story.md`, `README.md`.
- **Known gaps:** listed in `docs/story.md` part 6.

## 2026-12-12: Official art left out of the Windows package (build scripts only)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-vzzyao` (not merged)
- **What changed:** `tools/build_windows.sh` now fills the package's `icons/` folder from
  `res/icons/` only (the fan-made logos). The local, git-ignored `icons/` folder (Artdink's
  official art: box art, key art, and anything else you keep there) is no longer copied
  into `dist/CarnageHeartEXA/`; the build prints a line saying it was left out.
  `tools/deploy_windows.sh` copies that local folder into `DEST\icons\` after the package,
  so your own install (`C:\chexa-pc-windows`) still has the art. Before this change a file
  in the local `icons/` won over one of the same name in `res/icons/`; now `res/icons/` is
  the only source for the package.
- **Why:** for v0.1.0 and v0.2.0 the official art had to be removed from the release
  folder by hand before zipping. Now `dist/CarnageHeartEXA/` can be zipped as it is.
- **Real or guess or not tested:**
  - package `icons/` holds only `res/icons/` files: real (checked in the cloud by running
    the changed block against a scratch folder with a fake official-art file).
  - deploy copies local `icons/` into `DEST/icons/`: real for the same scratch test; the
    full `tools/build_windows.sh && tools/deploy_windows.sh` on WSL/Windows: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then
  `ls dist/CarnageHeartEXA/icons` shows only `CHexa1.ico CHexa1.png CHexa3.ico CHexa3.png`
  and `ch exa 2.png`; `C:\chexa-pc-windows\icons` still has your official art too.
- **Docs updated:** `docs/windows.md` (package and deploy sections).
- **Known gaps:** none known. Files already in `C:\chexa-pc-windows\icons` are never deleted.

## 2026-12-12: Docs brought up to date with main (docs only)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-6bh2qz` (not merged)
- **What changed:**
  - `README.md`: the "Current state" is now tables by area (menus, OKE Configuration,
    chip editor, battle, Story Mode, Matchmaking, replays, Network Play, graphics /
    settings / input), each line with its Windows status, plus a "Known gaps" list and
    one "Build and run" section with the Windows one-liner
    `tools/build_windows.sh && tools/deploy_windows.sh`. Corrected: the first-start ISO
    setup and Transfer Match Data were tested by the owner on Windows; parts of Network
    Play were too; a Windows PC and a Linux PC can't play each other. Added: JUMP chip,
    weapon list panel, flying / hovering bodies, option parts, scenery, Customize Music,
    Snapshot. The top banner is unchanged (owner's choice).
  - `docs/mod-features/`: `unlock-all.md` and `manual-oke-button-hints.md` now give the
    F1 > Port features checkboxes; `settings-overlay.md` gets the Big see-through effects
    row, the paint-pattern checkbox in the Port features table, the current
    `settings.ini` keys and a line on the F1 text-box fix;
    `command-line-options.md` adds `--button-prompts`, `--land-seed` and the scripted
    input flags (`--hold`, `--type`, `--mouse`, `--click`, `--wheel`, `--drag`,
    `--rdrag`, `--mdrag`); the index fixes the Snapshot line (ported in PR 50), widens
    the Network Play row and lists the port's Network Play choices and the JUMP slide
    stand-in under "Small differences".
  - `docs/DESIGN.md`: the repository table lists `src/overlay/`, `src/platform/net/`,
    `src/game/net/` and the GPU renderer; the platform-layer overview describes the GPU
    renderer (default) and the network layer; a note says every "Plan" section below has
    been merged.
  - `docs/coverage.md`: the summary and the in-battle parts rows (bodies, options,
    energy, engine output, heat) follow PRs 84, 87 and 109.
  - `docs/screens.md`: Customize Music is ported (the Shop table said it wasn't).
  - `docs/README.md`: lists `network-play.md`.
  - `STATUS.md`: a current-status section, a "Dead ends" table, and the old sections'
    headings say where they were merged.
  - This note at the top of `MODLOG.md`.
- **Why:** the docs had fallen behind main (owner's request: someone opening the repo
  should understand what it is, how far it has got and how to build it).
- **Real or guess or not tested:**
  - each Windows status: taken from project notes of the owner's reports; "Not reported"
    where no result was written down (real as a record, not a new test).
  - the F1 labels, `settings.ini` keys and command-line flags: checked against
    `src/overlay/overlay.cpp`, `src/platform/settings.c` and `src/pc/main.c` on main
    (real).
  - every relative link in the `.md` files resolves (checked with a script; real).
  - no code changed, so nothing to build or run.
- **How to test:** read `README.md` on the branch's GitHub page and follow a few links;
  nothing to build.
- **Docs updated:** the files above.
- **Known gaps:** `docs/coverage.md`'s chip rows for Status Assessment and Input Counter
  (fuel readings) were not re-checked against the code. The many older "not merged"
  Branch lines in this log are left as written.

## 2026-12-12: Audit clean-up: chip names from the EBOOT, game text out of comments, licence notes

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-ywr79s` (not merged)
- **What changed:**
  - `pgchip_type_name()` (`src/game/pgchip.c`) no longer keeps a copy of the game's 53 chip
    names. It reads them from the game's own table in EBOOT.elf (pointers at `0x08c85100`,
    file address `0x481100`), as Software Setup, Battle Mode and Matchmaking already do.
    Without a loaded EBOOT it returns "chip 0xNN". `tools/okedb.py dump` does the same from
    `orig/EBOOT.elf`.
  - About 110 comments that quoted the game's messages word for word now describe them in
    a few words instead (for example "the cancel-load question"). Short screen and menu
    titles stay as names. No code or displayed text changed.
  - `LICENSE`, `README.md` and `res/psp-buttons/README.md` name ENet (MIT) and say that the
    PNG versions of the StrategyWiki button pictures in
    `src/overlay/gen/psp_button_icons.h` stay under CC BY-SA 3.0; the generated header (and
    `tools/build_button_icons.sh`, which writes it) now says so at the top.
  - README: Obst. Dam. now breaks scenery (PRs 112-116), the old "no breakable obstacles"
    line is gone.
- **Why:** the public-sharing audit (AGENTS.md rule 2: don't copy the game's tables or
  strings; licence notes incomplete; stale README line).
- **Real or guess or not tested:**
  - the table address and reading method: real (the same table `oke_soft.c` `chip_name()`
    and `matchmake.c` read).
  - the names read from the EBOOT are the same as the old copy: not tested (no disc in the
    cloud). They are only used in the port's manual-OKE button hints (for chips other than
    the move / fire ones) and in test logs.
  - `okedb.py` reading: checked on a made-up ELF only; not tested on the real EBOOT.
  - cloud Linux build: real, no warnings. ctest: 96 pass or skip; the 26 battle tests that
    need the disc fail with "SKIP: game files not found" (they don't use the skip code; same
    before this change). Windows: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle with a
  manual OKE whose Button Assignment leads to a chip that isn't a move or fire chip: the hint
  shows that chip's name as before. Linux with the disc: `ctest --test-dir build/pc-m32`.
- **Docs updated:** `LICENSE`, `README.md`, `res/psp-buttons/README.md`.
- **Known gaps:** a few fallback strings shown on screen (for example the save screens' "same
  name" question) are written in the code; they were left alone so nothing on screen
  changes. Docs still name the chips (that is describing the program format).

## 2026-12-12: Remove official art from res/ (public repo audit)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-ywr79s` (not merged)
- **What changed:** deleted `res/art/` (the PSP box cover `157997_front.png`, the key art
  `157999_front.png` and `CHexa2.png`, and copies of the fan-made logos) and
  `res/icons/marder.png` (a character portrait). Added `res/art/` to `.gitignore`.
- **Why:** the repo-before-sharing audit found Artdink's official art in git, against the
  2026-12-11 rule that official art stays in the ignored `/icons/` folder.
  `tools/build_windows.sh` copies all of `res/icons/` into the release package, so
  `marder.png` would have shipped in the next zip.
- **Real or guess or not tested:**
  - the box cover and key art are official Artdink art: real (Artdink logo, CERO mark).
  - `marder.png` is official art: guess (game style, no source given).
  - the files stay in older commits; this does not rewrite history (owner's choice).
  - Windows build: not tested (only files under `res/` changed, no code).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; the build log's
  `== icons:` line no longer lists `marder.png` (it still lists your local `/icons/` files).
- **Docs updated:** none.
- **Known gaps:** history still holds the pictures (commits `c139a2d`, `3ff9325`).

## 2026-12-12: Edit Chips weapon list panel; Jump chip jumps

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-dr48al` (not merged)
- **What changed:** (1) Edit Chips: picking a weapon number (Start Reticle, Shoot
  Reticle and the other weapon choices) now shows the game's list of the OKE's fitted
  weapons at the top right ("1 Tungsten Shell, 2 ..."), and the same kind of list for
  option numbers, the body's attacks, Lock-On's OKE types and Weapon / Option
  (`CInfoListWnd`, `oke_param.c`). (2) Battle: the Jump chip plays the body's jump
  script, so the OKE leaves the ground and lands, instead of sliding along the floor at
  270 km/h. New orders are refused while a walking body is in the air, as in the game.
- **Why:** owner's report with PPSSPP / port screenshots (2026-12-12).
- **Real or guess or not tested:**
  - the panel's place, size, rows and text: real (`FUN_08a88ba4`, `FUN_08a8d130` and
    friends, `CInfoListWnd` `FUN_0891820c` / `FUN_08917c80` / `FUN_08917e54`), checked on
    a cloud shot of Start Reticle against the owner's PPSSPP shot. The Lock-On and
    Weapon / Option panels and the page arrows: not tested (no shot).
  - the jump script table `0x08bd24c0` and the refusal while airborne
    (`FUN_088437d4`, body types 2 Hover / 4 Flying exempt): real.
  - jump height and distance match PPSSPP: not tested (they come from the body's
    scripts and the ported physics).
  - nothing tested on Windows.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_jump|battle_muzzle"`
  (needs the disc). In the game: Edit Chips, place Start Reticle, choose Weapon Number:
  the weapon list appears at the top right. Story Mode JUMP lesson: the OKE jumps.
- **Docs updated:** `docs/screens.md` (Value windows), `docs/battle.md` (Jump, orders
  in the air), `docs/coverage.md` (0x20).
- **Known gaps:** the panel's 1/12 s fade-in. A body without jump scripts still slides
  (port's stand-in).

## 2026-12-12: GPU renderer: frame pacing and big see-through effects drawn smaller

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-1lxx3n` `775e093` (merged into main as PR 136)
- **What changed:** (1) The game thread now waits for the graphics card when it gets
  two frames behind (a fence per frame shown, `pace_frame` in `gpu.c`), and `--perf`
  shows that wait as "GPU wait". (2) Big see-through 3D effects (additive or
  alpha-blended, depth-tested, no depth writes, covering their area at least twice) are
  drawn into a smaller picture and laid over the game's picture in one pass. Default:
  at the internal resolution (the anti-aliasing's extra size skipped). New setting
  Settings > Graphics > **Big see-through effects** (`effects_resolution`: full, auto,
  half, quarter).
- **Why:** an OKE pushing into the map barrier at 8x + 2x anti-aliasing made the game
  crawl and Windows say "Not Responding" (owner, 2026-12-12). The game adds the
  barrier's glow every frame (faithful), so about ten full-screen copies are drawn; at
  4x without anti-aliasing it stayed at 60 fps, so it is GPU fill rate.
- **Real or guess or not tested:**
  - the hang being the unbounded GPU queue: guess from the code (no wait for the GPU
    anywhere on the game thread; SDL's present waits for all earlier work), not
    measured on the owner's PC.
  - the smaller-picture path gives the same picture: real in the cloud (lavapipe),
    `gpu_ge_fx` tests at 2x+2xAA, 8x+2xAA and 4x, all modes, 0 pixels differ.
  - the speed-up on a real card, and the barrier battle itself: **real** on the owner's
    Windows PC (2026-12-12): 8x + 2x anti-aliasing, three OKEs bumping the barrier, no
    slowdown (the build before this change crawled and showed "Not Responding"). The GPU
    wait number was not measured.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then run with
  `--perf`, 8x + 2x anti-aliasing, a battle where an OKE pushes into the barrier. The
  game should stay responsive; the `[perf] game:` line's "GPU wait" shows how far the
  card is behind (near 0 = keeping up). Try Big see-through effects = Full size to
  compare. ctests `gpu_ge_fx`, `gpu_ge_fx_16x`, `gpu_ge_fx_noaa`, `settings_file`.
- **Docs updated:** `docs/DESIGN.md` (plan), `docs/graphics.md` (new section),
  `docs/mod-features/effects-resolution.md` (new), mod-features README, README.
- **Known gaps:** the effects drawn smaller don't write the picture's alpha / stencil;
  whether the barrier glow alone was the whole cost on the owner's card is unknown
  until the GPU wait number comes back.


## 2026-12-12: Camera follows your manual OKE on the away team

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:** `battle.c` battle start: the watched OKE is the first manual OKE of
  side 0, else the first manual OKE of any side, else OKE 0 (was side 0 only).
- **Why:** owner's Windows test: in an offline Matchmaking battle their manual OKE was on
  the away side, so the camera and HUD followed the other team's OKE while the pad drove
  their own.
- **Real or guess or not tested:** guess that the game follows the manual OKE on either
  side (offline every manual OKE reads the one pad; not traced). Builds; not tested in
  the cloud (the test save has no manual OKE); Windows: not tested.

## 2026-12-12: Matchmaking Ranking matched to PPSSPP

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:** `matchmake.c` draw_ranking: league W/L/D counts in colour 8 (dark
  grey) with no leading zero, one pixel higher (traced `FUN_08a3f4cc`; added after the
  owner's PPSSPP league shot); names and places dark grey 0x404040
  (were white, unreadable on the light window); the chart/table no longer drawn behind
  the Ranking. docs/matchmaking.md guesses list updated.
- **Why:** owner's PPSSPP shot of the Ranking vs the port's.
- **Real or guess or not tested:** colour measured from the PPSSPP shot (the trace said
  white; the source of the dark colour is not traced). Cloud: offline tournament
  Ranking shot. Windows: not tested.

## 2026-12-12: Matchmaking in Network Play: frozen battle + manual OKE rule fixes

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet, goes on PR 134)
- **What changed:**
  - `netplay_battle.c/.h`, `matchmake.c/.h`, `battle_menu.c`: Matchmaking's network block
    split in two: the screen (0x0707) and the cards (new 0x0708). Each is sent only when
    it changes, and the countdown goes out rounded up to whole seconds.
  - `matchmake.c` (`check_entries`), `team_rules.c/.h` (`team_rules_card_port`,
    `team_rules_net`): manual OKEs counted per controller port and per card, as the
    game does (`FUN_08b88c20`); text 0x6D in Network Play.
  - docs/team-rules.md updated.
- **Why:** owner's Windows test: (1) after Start Match the battle froze (timer stuck,
  nobody moved) when the countdown ran: the host re-sent the whole ~15 KB block every
  frame because the countdown changed every frame, and the reliable queue held up the
  pads; (2) the second PC couldn't bring a manual OKE ("There's a team that violates
  the rules").
- **Real or guess or not tested:**
  - real (traced): per-port / per-card manual count and 0x6D;
  - port's own: the split block and once-a-second countdown;
  - tested: two cloud copies, countdown left to run out: battle starts and the timer
    counts down on both. Manual OKEs over the network: not tested (the cloud test save
    has none). Windows: not tested.

## 2026-12-12: Matchmaking in Network Play (S3)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - `matchmake.c/.h`: Network Play mode. The save's cards are kept aside while it lasts
    (`matchmake_net_begin` / `_end`), the host's used with their entries cleared;
    Select Team lists the room's two teams; Change Match Name / Transfer greyed with
    0xC2; the host's screen state + card block (`matchmake_net_fill`) and a client's
    side (`matchmake_net_apply`, `matchmake_net_tick`).
  - `netplay_battle.c/.h`: message 0x0707 (Matchmaking's block, resent on a client's
    ask).
  - `battle_menu.c`: Matchmaking opens on every PC from the network Battle screen;
    the host's match battles go out with PR 7a's start; a client's start from
    Matchmaking is a match battle.
  - Docs: network-play.md 3.6, matchmaking.md, mod-features/network-play-pc.md,
    DESIGN, README.
- **Why:** last part of the owner's "just do them all"; the owner chose "Room's 2
  teams, like the Arena".
- **Real or guess or not tested:**
  - real (traced): Matchmaking's synchroniser like the other Battle screens, 0xC2
    greying in wireless play;
  - port's own: the block and its contents, room teams only, cards kept aside and
    changes during Network Play not kept;
  - tested: two game copies in the cloud: the client follows the host's screens
    (cards, Rules, number box, Select Team, questions), a 2-team tournament battle
    gave the same result and ratings on both, the Ranking and Finish? follow.
    `ctest` 115 / 118 (the usual cloud-only three). Windows: **not tested**.

## 2026-12-12: Matchmaking's Start Match (offline)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - `src/game/match_schedule.c/.h` (new): the battle order of tournaments and leagues
    (CTournamentGame / CLeagueGame), the league table's cells and the ranking.
  - `src/game/match_progress.c/.h` (new): the running match: kept team records, each
    battle's teams, map and seed (Fixed Random Number Mode), results, the rating
    (FUN_08839acc), Finish / Stop.
  - `src/game/game_rng.h` (new): the game's MT19937, shared with startup.c.
  - `matchmake.c/.h`: the progress screens (tournament tree / league table with results,
    countdown, Change Battle Card, display modes, Ranking, Stop / Finish questions,
    "Battle stopped."), in place of the 0x61 stand-in.
  - `battle_menu.c`, `battle.c`, `battle_pause.h`: battle kind 3 (Matchmaking) built
    from the card; the result goes back into the match; a battle quit from the battle
    menu stops it.
  - `battle_result.c/.h`: the result screen's Rating view (square) for kind 3.
  - `savedata.c/.h`: `savedata_team_set_word`.
  - `tests/match_schedule_test.c` + ctest `match_schedule` (orders, play-throughs,
    table, ranking, rating).
  - Docs: matchmaking.md "Start Match", DESIGN plan, README.
- **Why:** the owner's "just do them all": Matchmaking's offline Start Match first, then
  Matchmaking in Network Play.
- **Real or guess or not tested:**
  - real (traced): the flow, battle order, map / seed draw, rating, ranking scores and
    sort, progress inputs, countdown, texts, key guides, league display modes, colours;
  - guesses: the tree's winner lines, value places in league cells, which cells
    Change Battle Card steps over, the Ranking's white text on a light window (traced
    white, hard to read: needs a PPSSPP shot), the battle seed +0x6d0 (not ported);
  - tested: `ctest -R match_schedule`; cloud game runs of a 3-team tournament (2 battles,
    ratings 1020 / 980 then 1039 / 981, Ranking, Finish) and a 3-team half league.
    Windows: **not tested**.

## 2026-12-12: Team Formation's Wireless Connection between PCs (Network Play plan, PR 8)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - `src/game/net/team_swap.c` (new): the "matching room" and the link between two PCs
    for the 2-player team swap (pcnet: host on the game port or the next free one, LAN
    announcements, request / answer / refusals, the exchange's packets 1-4).
  - `src/game/team_wireless.c` (new): CNetModeMngr's screens (the matching room, the
    sender's and the receiver's exchange) and dialogs, with the game's texts.
  - `team_menu.c`: Transfer Team Data > Wireless Connection opens it (mode 0xD) instead
    of logging "isn't ported".
  - `team_trade.c`: `team_trade_file_check` (checkData FUN_089d6f0c's 1 / 2 / 3).
  - `ui.c`: dialogs without buttons (CDialogWnd type 2).
  - `tests/team_swap_test.c` + ctest `team_swap`.
  - Docs: network-play.md 5.1, DESIGN plan, mod-features/network-play-pc.md, README.
- **Why:** PR 8 of the Network Play plan (owner: "just do them all").
- **Real or guess or not tested:**
  - real (traced): the screens' layout, texts, states, the packet types, sender /
    receiver steps, the check, the install in the first free cards;
  - port's own: the messages between PCs, the next-free-port rule, the team file
    (header and sum) as the data, no progress window, the dock window not drawn
    (place unknown), the default answer of "Receive %s's data?" on Yes (not traced);
  - tested: `ctest -R team_swap`; two game copies in the cloud (a team sent and
    installed as team 4, "Sender disconnected." on leaving). Windows: **not tested**.

## 2026-12-12: F1 settings text boxes take letters again

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s`, `84aaf16` (merged, PR 131)
- **What changed:** `sdl_platform.c` `typing_update` no longer starts / stops SDL's
  text input while the F1 settings menu is open. It used to stop it every pump (the
  game wasn't asking for text then), which undid the settings menu's own start: its
  text boxes (Network page name, address) took Backspace but no letters.
- **Why:** the owner's bug report (2026-12-12, parked until now).
- **Real or guess or not tested:** port bug, no game behaviour involved. Built in the
  cloud; typing into the F1 boxes can't be driven there: **not tested** (Windows test
  by the owner).

## 2026-12-12: the Battle Arena in Network Play (Network Play plan, PR 6c)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s`, `86b2863` (merged, PR 130)
- **What changed:**
  - `battle_menu.c`: in Network Play the host's Battle Arena item opens the arena
    on every PC; NetUi v3 carries the arena's opponent, list cursor, chosen team,
    team cursor and the host's opponent range; Select Team lists the two room teams
    (`net_arena_teams`, numbered 17 / 18); "Start Battle Arena?" yes builds the arena
    battle and sends it as PR 7a's start; a client starts it as an arena battle.
  - `team_card.c`: `team_card_list_draw_teams` / `team_card_list_mouse_n` draw and
    point at any list of team cards (the old calls are unchanged).
- **Why:** PR 6c (owner chose Battle Arena only; Matchmaking waits for its matches to
  be ported offline).
- **Real or guess or not tested:**
  - real (traced, docs/network-play.md 3.6): the arena keeps CPU opponents, its
    Select Team adds the two network teams in Network Play;
  - port choice: the host's 16 saved teams aren't listed (the other PCs don't have
    them); each PC shows its own medals in the opponent list;
  - tested with two copies in the cloud (arena screens followed, Team 02 vs Olshguy,
    same result on both, no desync); Windows: **not tested**.

## 2026-12-12: pause and battle menu in network battles (Network Play plan, PR 7b)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s`, `db64ee0` (merged, PR 129)
- **What changed:**
  - `netplay_lockstep`: each frame's entry carries the pause and menu flags
    (`NETLOCK_FLAG_*`, the game's entry bytes +4 / +5); `netlock_flags`,
    `netlock_flags_others`; the history check covers them.
  - `battle_pause.c`: a network mode (`battle_pause_set_net`): START / SELECT (and
    SELECT / cross in the menu) only set or clear this PC's flag; the pause and the
    menu follow this PC's own flag as frames come back (`battle_pause_net_frame`); the
    "Paused" / "Viewing the menu." window for other players' flags
    (`CNetBattlePauseInfoWnd`, `bs_tsu_winall`); the menu's rows masked with 0x107F
    (`battle_menu_row_mask_net`).
  - `battle.c`: in a network battle START / SELECT work once the battle runs; a frame
    where any port has a flag passes without a battle step; the local pause doesn't
    stop the lockstep; the pad sent while the menu is open is released.
  - ctest netplay_lockstep: +3 flag checks.
- **Why:** step 7b of "Plan: network battles" (docs/DESIGN.md).
- **Real or guess or not tested:**
  - real (traced, docs/network-play.md 4.1): the flags in the pad entries, freezing
    on any port's flag, own flag opens / closes, the info window's texts, place, parts
    and tweens, the network menu mask;
  - guess: the info window's colour of the picture (white with the tween's alpha, as
    the code reads); the menu's pad sent as released (the battle is frozen then
    anyway);
  - tested with two copies in the cloud (pause, menu, both info texts, no desync);
    Windows: **not tested**.

## 2026-12-12: network battles (Network Play plan, PR 7a)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s`, `03c299c` (merged, PR 128)
- **What changed:**
  - New `src/game/net/netplay_lockstep.c/.h`: the game's input lockstep
    (controller4net.cpp): pads stamped `delay` frames ahead (3 / 4 / 5 by players,
    FUN_088af9c0), sent unreliably with the last 2 x delay + 1 frames (the PR 4
    packet), a frame steps only when every live port has it (FUN_088afc70), histories
    must agree (FUN_088b1808), dropped ports read as released; plus the port's desync
    check (hashes every 30 frames).
  - `netplay_battle.c`: messages START 0x0704 (the host's BattleSetup), PAD 0x0705
    (unreliable; the port must be the sender's), HASH 0x0706; a player leaving drops
    their port.
  - `battle_menu.c`: the host's "Start battle?" yes builds the battle and sends it; a
    client starts the host's; room OKEs keep their card number in the setup; the
    player port of each manual OKE (`battle_menu_net_port`, FUN_088656cc); back from the
    battle the host drives again.
  - `battle_sim`: `net_pads` and a pad per port; a manual OKE reads its `pad_port`.
  - `battle.c`: a network battle steps at the fixed 1/30 s by the lockstep, Normal
    speed, START / SELECT off (7b), the local pad kept out of the state, the camera on
    the PC's own manual OKE, a hash sent every 30 frames; a desync or the end of
    Network Play stops it and goes back to the Battle screen with the notice.
  - ctest netplay_lockstep (17 checks).
- **Why:** step 7a of "Plan: network battles" (docs/DESIGN.md).
- **Real or guess or not tested:**
  - real (traced): lockstep scheme, delay table, the manual OKE per player port and the
    host's for an OKE nobody brought;
  - port's own: the start message with the whole setup, the desync check, both PCs
    showing the result from the Friend side;
  - tested with two copies in the cloud: same 30 s battle and result on both, no
    desync, back to the Test Program, a player quitting mid-battle; manual OKEs over
    the network: **not tested in the game** (no manual OKE in the test save); Windows:
    **not tested**.

## 2026-12-12: the Test Program in Network Play (Network Play plan, PR 6b)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - Re-scoped PR 6b from Battle Arena to the Test Program after the trace
    (docs/network-play.md 3.5): Battle Arena keeps its CPU opponents in Network Play;
    the Test Program has the per-player rules.
  - `battle_menu.c`: circle on Test Program in Network Play opens it. The host runs
    it as offline (`update_stack`, split out of `battle_menu_update`); the state block
    (`NetUi` version 2) carries the screen stack, all cursors, the settings, both
    battle teams, Register Member's state and the host's help line; a client applies
    it (`net_apply`) and draws. Start Test's yes shows a port notice until PR 7.
    Network Play's questions now use their own dialog (`net_ask`). The popups and the
    damage window open through small helpers shared by host and client.
  - Select OKE to Test lists the room's OKEs and the simulation OKEs
    (`team_members_set_net`); network cards show the network mark (bf_neticon) and
    numbers 33-38, simulation OKEs 39 / 40 (`oke_card_set_net`).
  - The manual OKE rule counts per player in Network Play (`team_rules_set_owner`,
    FUN_088917c4): text 0x2A; Start Test refuses with 0x57 (FUN_08827008).
  - `savedata.c`: owners of the room's OKEs (`savedata_net_card_set_owner`, set by
    both rooms at the hand-over) and `savedata_test_keep` (the save's battle teams
    and Test Program settings put aside during Network Play).
  - `NETBATTLE_UI_MAX` 256 -> 512 bytes.
  - ctest team_rules: 6 network rule checks.
- **Why:** step 6b of "Plan: the Battle screen in Network Play" (docs/DESIGN.md).
- **Real or guess or not tested:**
  - real (traced): the Test Program as the network setup screen, the network card
    range and mark, the per-player manual OKE rules and their texts;
  - port choices / guesses: only the room's OKEs are listed (the game also lists the
    host's own cards; how they'd reach the others isn't traced), the simulation
    OKEs' numbers 39 / 40, the sync block is the port's own;
  - tested with two copies in the cloud (teams, map, map size, time, damage,
    condition, Start Test question and notice); manual OKE rules tested by ctest only;
    Windows: **not tested**.

## 2026-12-12: the Battle screen after a room (Network Play plan, PR 6a)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - Both rooms now hand over when everybody has entered (no more "isn't in the PC
    port yet" notice there): the lobby closes but keeps the session, and the start-up
    loop opens the Battle screen in Network Play (`battle_mode_start_net`, phase 6).
  - New `src/game/netplay_battle.c/.h`: the session after the room and the port's UI
    synchroniser (host sends its screen's state block when it changes, message
    0x0701; a client asks for it at once, 0x0703; the host's end, 0x0702) and the
    game's notices when players leave (0xB1, 0x0B, 0x0D) or the host ends (0x06).
  - `battle_menu.c`: `battle_menu_start_net` shows the Battle menu alone (each PC
    with its own save's items, Story or Battle play mode). The host drives it; a
    client's cursor and questions follow. circle on an item: a port notice (6b / 6c
    network them); cross: "End network play and return to Title Screen?" (0x11).
  - `pad_set_released` (pad.c): the game's NetPlayChildController: a client's buttons
    read as released on the host's screens; its own notices take its buttons.
  - ctest netplay_net: the client gets the host's newest state (a repeated one isn't
    sent again) and the end.
- **Why:** step 6a of "Plan: the Battle screen in Network Play" (docs/DESIGN.md); the
  owner chose that clients follow the host's screen changes, as the game does.
- **Real or guess or not tested:**
  - real (traced, docs/network-play.md 3.4): the Battle screen after the room, the
    client's buttons released, the host's changes followed, back to the title at the
    end, the texts;
  - guesses: that the Battle screen's cross asks 0x11 (the game asks it from the
    battle menu), which of 0x05 / 0x06 the client sees, the root titles; the port's
    state block is its own (the game sends a UI path, modes and 0x104 bytes);
  - tested with two copies in the cloud (Team and Member rooms, screenshots in the
    project files, network-play/pr6a); Windows: **not tested**.

## 2026-12-12: the Member Recruitment room (Network Play plan, PR 5c)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - New `src/game/netplay_member_room.c/.h`: the game's Member Recruitment room
    screen, run by the lobby while it is in a member room: the menu Register Member /
    Enter Registration, Team A and Team B's three slots each, the OKE card list with
    the game's register check and its refusals, taking an OKE out, moving it on the
    team's formation grid (triangle held), every player's cursor in their colour, the
    players' plates with team lamps, the questions, waiting and the start. All text is
    the game's (EBOOT.elf).
  - The host keeps the slots (clients send their OKE card; the host checks it and
    sends everyone the room's state); every PC rebuilds the two teams in the unsaved
    Network Play slots NET_TEAM(1) (Team A) / NET_TEAM(0) (Team B) with new helpers
    `savedata_net_team_make` / `savedata_net_team_set_member`.
  - `netplay_lobby.c` runs the room instead of the plate-only screen of PR 5a.
  - After the start: the same port message as the team room (the host's battle menu
    is PR 6).
  - ctest team_rules: 11 new checks of the register rules (other player's slot, blank,
    overloaded, team weight, second manual OKE, teams follow the slots).
- **Why:** step 5c of the Network Play plan (docs/DESIGN.md, "Plan: the Network Play
  screens").
- **Real or guess or not tested:**
  - items, greying, help lines, key guides, titles, slot and grid places, plates and
    lamps, register check, refusals, questions: real (traced, docs/network-play.md 3.3);
  - guesses: where the cursor starts, the spot a new OKE takes, which manual OKEs the
    game counts, where the slot frames sit (measured from the pictures), the formation
    grid's look (the team card's grid pictures), Team A / B labels and emblems not drawn;
  - tested with two copies in the cloud (screenshots in the project files,
    network-play/pr5c); Windows: **not tested**.

## 2026-12-12: the Team Recruitment room (Network Play plan, PR 5b)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - New `src/game/netplay_team_room.c/.h`: the game's Team Recruitment room screen,
    run by the lobby while it is in a team room: the menu Register Team / Enter
    Registration (greyed until a team is registered), the team list with the team
    rule check and its refusals, the host's and the client's team cards, the
    registration questions, waiting with the game's help lines and key guide, and the
    start once both players have entered. All text is the game's (EBOOT.elf).
  - The teams travel as the Team Trade file (`team_trade_pack`, any team in use;
    `team_trade_net_install` checks it). The other player's team is kept in new
    unsaved slots `NET_TEAM(slot)` / `NET_CARD(slot, k)` (savedata.h), which the team
    card, OKE card and emblem drawers now accept.
  - After the start the game would open the host's battle menu (PR 6): for now a
    port message says it isn't there yet and the room goes back to its menu.
  - ctest netplay_net: a registered team reaches slot 1 with its card, a bad file is
    refused, a cleared slot is empty, an unused team can't be registered.
- **Why:** step 5b of the Network Play plan (docs/DESIGN.md, "Plan: the Network Play
  screens").
- **Real or guess or not tested:**
  - items, greying, help lines and their red, key guide, titles, card places, team
    list, rule check and refusals, questions: real (traced, docs/network-play.md 3.2);
  - the rule set: the default one (everything allowed, 3 OKEs; the game's +0x70 isn't
    traced); that each player sees the other's team as soon as it is registered, and
    the message after the start: the port's;
  - the key guide shows circle as the game's text does, but the game's code cancels
    with cross (the cancel button, 0x4000), so the port does too;
  - two copies in the cloud (Linux) registered, entered, cancelled, left and reached
    the start; Windows **not tested**.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`. Two copies on
  Battle Data saves. First: Network Play > Recruit Team > Normal Room. Second: Enter
  Room > the room > Yes. Each: Register Team > a team that passes the rules > circle.
  Both cards should show both teams. Each: Enter Registration > Yes. Both should show
  "Preparing to start game..." and then the port's message.
- **Docs updated:** docs/mod-features/network-play-pc.md (the Team Recruitment
  room), docs/network-play.md 3.2 + status, docs/DESIGN.md, README.

## 2026-12-12: the Network Play lobby (Network Play plan, PR 5a)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - Title > **Network Play** now loads a save (as Continue does) and opens the game's
    Network Play lobby instead of logging "isn't ported" (`entrance_network`, startup
    mode 5).
  - New `src/game/netplay_lobby.c/.h`: the start-up notices, the lobby menu (Enter
    Room / Recruit Team / Recruit Member, greyed as the game greys them), the Normal /
    High Speed Room choice, the room list (room plates with every player's name), the
    join question and refusals, End Wireless Play, and a waiting room screen. All text
    is the game's `CNetPlayString` table, read from EBOOT.elf.
  - The port's own **Connect by Address** (triangle on the lobby menu): joins the
    address typed last on the F1 Network page.
  - Network layer: a player record now says whether the player loaded Battle Data (the
    plate shows "Story Mode" / "Battle Mode"); a joining PC may enter either room speed
    (`NET_SPEED_ANY`).
- **Why:** step 5a of the Network Play plan (docs/DESIGN.md, "Plan: the Network Play
  screens").
- **Real or guess or not tested:**
  - texts, menu items, greying rules, help lines, notices, join checks, plate pictures
    and sizes: real (traced, docs/network-play.md 3.1);
  - Team rooms on the left and Member rooms on the right, the cursor frame, the notice
    button label, the room screen (only the plate and the wait text): guesses until a
    PPSSPP screenshot;
  - three copies in the cloud (Linux) made, listed, entered, left and closed rooms;
    Windows **not tested**.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`. Start two
  copies (or two PCs). On both: Title > Network Play > load a Battle Data save. On the
  first: Recruit Member > Normal Room. On the second: Enter Room (it lights up after a
  second), pick the room, circle, Yes. Both should show the room card with both names.
  Press cross on the first and answer Yes: the second should say "Member recruitment
  has been disbanded."
- **Docs updated:** docs/mod-features/network-play-pc.md (the lobby, Connect by
  Address), docs/network-play.md 3.1 + status, docs/DESIGN.md, README.
- **Known gaps:** registering teams / OKEs in the rooms (PR 5b / 5c), the host's battle
  menu and network battles. A connection that never answers waits until cross.

## 2026-12-12: the game's network layer (Network Play plan, PR 4)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - New `src/game/net/netplay_net.c/.h`: rooms (kind, speed, state, host and
    members, room number), the lobby list, joining with refusals (full, closed, other
    speed, other build), typed reliable / unreliable messages that the host passes
    on, and the battle pad packet (frame + 11 history entries).
  - Transport: `pcnet_drop_later`; hosts hold a few spare connections so a player too
    many hears "full"; LAN payload up to 480 bytes.
  - CMake writes `gen/chexa_build_id.h` (git commit + platform) for the build check.
  - `settings.ini` `[network] id`: this install's player id.
  - New test `chexa-netplay-net-test` (ctest `netplay_net`).
  - docs/network-play.md: the room object and hello note, traced.
- **Why:** step 4 of the Network Play plan: what the Network Play screens (PR 5) use.
- **Real or guess or not tested:**
  - room fields kind / speed / state / members: real (`FUN_089ba834`-`FUN_089ba8d4`,
    `FUN_089b3f38`, `FUN_089ca1f0`); +0x38 = MAC and +0x48 = room id are guesses;
  - byte layouts are the port's own (no PSP compatibility, by design);
  - the test passes in the cloud on Linux; Windows **not tested** (no visible change
    in the game yet).
- **How to test:** `tools/build_windows.sh`, then run
  `build\win32\chexa-netplay-net-test.exe` (copied next to `SDL3.dll`): it should
  end with "all passed".

## 2026-12-12: the network transport and the F1 Network page (Network Play plan, PR 3)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - New `cmake/enet.cmake`: ENet 1.3.18 (MIT) downloaded when configuring, checked by
    SHA-256; `tools/build_windows.sh` copies its licence into `licenses/`.
  - New `src/platform/net/pcnet.c/.h`: the transport (host / connect, reliable and
    unreliable channels, LAN discovery, this PC's address).
  - New `src/platform/net/net_check.c/.h` and the F1 **Settings > Network** page:
    player name, ports, last address, and a connection check between PCs.
  - `settings.ini` gets a `[network]` section; `--settings-menu network`.
  - New test `chexa-pcnet-test` (ctests `pcnet_players`, `pcnet_check`); the settings
    test checks the new section.
  - Docs: `docs/mod-features/network-play-pc.md`, settings-overlay.md, README,
    DESIGN.md, network-play.md.
- **Why:** step 3 of the Network Play plan: the layer the game's Network Play will use.
- **Real or guess or not tested:**
  - nothing here comes from the game: it is the port's own replacement for the PSP's
    ad hoc radio;
  - six processes on one Linux PC: tested in the cloud (both tests pass);
  - Windows, Windows Firewall, two real PCs, virtual LAN apps and the internet:
    **not tested**.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then F1 >
  Settings > Network: Host in one copy, Find games or Connect to `127.0.0.1` in a
  second copy (or on a second PC).

## 2026-12-12: fixed-step, deterministic battles (Network Play plan, PR 2)

- **Date:** 2026-12-12
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - New `src/game/battle_hash.c`: `battle_state_hash`, a fingerprint of a battle's
    state for the coming lockstep.
  - New `--fixed-step` (`battle_pause.c`): Normal-speed battles in 1/30 s steps, at
    most 4 per drawn frame. Off by default. Doc:
    `docs/mod-features/fixed-battle-step.md`.
  - New test `chexa-battle-lockstep-test` (ctest `battle_lockstep`); fixed-step checks
    added to `chexa-battle-speed-test`.
  - docs/network-play.md: the PSP's battle step rate, traced.
- **Why:** step 2 of the Network Play plan: battles must run identically on every PC.
- **Real or guess or not tested:**
  - the PSP's step rule (frame length, skipped step while a pad is missing): real
    (`FUN_08864c64`, main loop);
  - the simulation is deterministic at the fixed step (3600 steps, two processes): tested
    in the cloud on Linux; the same exe on Windows is **not tested**;
  - battle.c's map ground, scenery and debris aren't in the test yet (PR 7);
  - a cloud game run with `--fixed-step` reached a mission battle that played normally.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a battle
  with `CarnageHeartEXA-PC.exe --fixed-step`; it should play as usual.

## 2026-12-11: the team rule check (CBreachRegulation)

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - New `src/game/team_rules.c`: the game's team rule check (`FUN_08891fc8`), the
    repair it runs on a team (`FUN_08890f04`) and Register Member's answers
    (`FUN_08ac8144`).
  - Register Member (Team Formation and the Test Program's Select OKE to Test) now
    refuses a team over 3 spots (Hades 3, Nidhogg 2), a second manual OKE, an
    overloaded OKE and blank cards, with the game's messages in a dialog; the Test
    Program also refuses a manual OKE when the other team has one.
  - Team Formation trims teams that break the rules when it opens and after a team is
    installed or imported; the Test Program trims its two battle teams when it starts.
    Each dropped member is logged (`[team] rules: ...`).
  - Matchmaking checks the entered teams against the Match Card's own rules, greys View
    Match Chart and Start Match, and Select Team shows why a team breaks them.
  - New test `chexa-team-rules-test` (ctest `team_rules`, 29 checks, needs the EBOOT).
- **Why:** owner's choice after PR 118: Export refused a team (weight 6) the game would
  never let you build.
- **Real or guess or not tested:**
  - the checks, the trims, answer codes and message strings: real (Ghidra export);
  - the dialog's "Close" button label: guess; Matchmaking's row mark: not drawn;
  - checked in the cloud with the disc (Team Formation trim and weight dialog, Matchmaking
    greying and help); Windows: builds (cross-compiled), **not tested** on real Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then see the
  steps in docs/team-rules.md and the PR description.

## 2026-12-11: Transfer Match Data (Network Play plan, PR 1)

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:**
  - Matchmaking > Transfer Match Data now works: **Import**, **Export** and **Export
    Results** open the save list of the `MATCH` / `RATE` folders
    (`data/saves/ULJM05698MATCH/`, `ULJM05698RATE/`), with New Data, the keyboard on
    `MATC<n>` / `RATE<n>`, overwrite questions and the game's own messages.
  - New `src/game/match_export.c` (CExportMatchData / CExportRatingData: build, check,
    install, delete), `src/game/blowfish.c` (the game's Blowfish; tables from the
    EBOOT, keys from the pack), savedata kinds `SAVE_MATCH` / `SAVE_RATE`, kind-aware
    texts in `save_files.c`.
  - Deleting an installed Match Card also deletes its installed teams and OKE cards.
  - New test `chexa-match-transfer-test` (ctest `match_transfer`).
- **Why:** step 1 of the Network Play plan (offline file exchange first).
- **Real or guess or not tested:**
  - file layouts, checks, install, Blowfish (matches the standard test vector), key
    files, message texts: real (Ghidra export + EBOOT; checked in the cloud with the
    disc);
  - count window showing the file's numbers added in, which teams/OKEs a delete frees,
    what the rating file is for: guess (marked in docs/matchmaking.md);
  - the CMatchCardWnd preview while importing and the game's message box: not ported
    (messages go to the help line);
  - Windows: builds (cross-compiled), **not tested** on real Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle Mode >
  Matchmaking: make a card with two teams, Transfer Match Data > Export > New Data >
  START; then Import, choose the file: "Match Card loaded." and a new card (installed)
  in Select Match Card. Linux: `ctest --test-dir build/pc-m32 -R match_transfer`.
- **Docs updated:** `docs/matchmaking.md` ("Transfer Match Data"), `docs/network-play.md`
  (status, where the files are), `README.md`.
- **Known gaps:** CMatchCardWnd preview; the "create folder?" question (the port makes
  the folder without asking, as for Battle Data); Export Results only works for rated
  cards made outside the game.

## 2026-12-11: Network Play research and plan (docs only)

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-7dbe8s` (not committed yet)
- **What changed:** new `docs/network-play.md` (the game's network calls, screens,
  battle sync, Transfer Data status, plan and PR list); `docs/DESIGN.md` "Plan: Network
  Play between PCs". No code.
- **Why:** owner's ask to restore Network Play and Transfer Data; plan before code.
- **Real or guess or not tested:**
  - network calls, classes, PDP port 1444, 0x38-byte input packet, lockstep: real
    (Ghidra export + EBOOT strings);
  - High Speed room = shorter input delay, hello note layout, team transfer format:
    guess / not traced (marked in the doc);
  - discovery / VPN advice: not tested.
- **How to test:** nothing to run; read `docs/network-play.md`.
- **Docs updated:** `docs/network-play.md` (new), `docs/DESIGN.md`.
- **Known gaps:** see "What still needs tracing" in `docs/network-play.md`.

## 2026-12-11: Every OKE can wear every body's Paint Pattern 4 (port option)

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-deaq45` (not merged)
- **What changed:**
  - New option, off by default: F1 > Port features > **All OKEs can use every unique
    paint pattern** (`settings.ini` `all_paint_patterns`, `--all-paint-patterns`).
    On, OKE Customization > Design pages on past 1-4 to 5, 6, 7... (every other body's
    Paint Pattern 4, in the Body list's order), four to a page, with ◄ ► arrows
    (the emblem strip's pictures), L / R a page, mouse on the numbers and arrows. The
    help line names the body the pattern came from.
  - Each body's paint is drawn for its own texture layout, so a pattern is **copied by
    shape** (a "bake"): each painted texel of the wearer takes the nearest painted
    point of the source body, both squeezed into one box. Unpainted parts stay. Done in
    the background, kept for the session; battles wait for it.
  - The save: +0x244 always keeps the game's 0-3; the borrowed pattern goes in bits
    16-23 of +0x254, which the game never reads. Option off = the own pattern.
  - New: `paint_patterns.c`, ctest `paint_patterns`, `--oke-paint` / `--oke-wear` for
    the model viewer, triangle capture in `gmo.c`, indexed texel get / set in
    `picture.c`.
- **Why:** owner's ask (pattern 4 is unique per body; wear any body's on any body).
- **Real or guess or not tested:**
  - every body has its own four paint files, materials pick pictures by index: real
    (COkeFile table 0x08c1a66c, FUN_089f2c7c / FUN_089f2d24; checked on all 37 bodies);
  - a straight file swap scrambles the textures: real (cloud shots);
  - +0x254 bits 16-23 unused by the game: real (only FUN_089ed5b0 / FUN_089ed580 test
    bits, FUN_089ed570 / FUN_089ed578 copy the word); not tried on a PSP;
  - the bake, the pages, mouse and pad paging, the fallback: cloud tested (ctest
    paint_patterns, cloud runs of the Design window);
  - battle with a borrowed pattern: **not tested**; Windows: **not tested**.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, F1 > Port features >
  tick the option, then OKE Configuration > OKE Customization > Design: arrows show, right
  past 4 gives 5 on page 2, the OKE changes after about a second, the help line names the
  source body. Untick the option: the box is 1-4 again and the OKE shows its own pattern.
- **Docs updated:** `docs/mod-features/all-paint-patterns.md` (new), mod-features README,
  `command-line-options.md`, README, `docs/DESIGN.md`, `docs/screens.md`.
- **Known gaps:** placed designs on very different shapes are mostly lost; results are
  not kept between sessions.

## 2026-12-11: Battle: the last OKE blows up before the battle ends

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - The battle no longer ends the moment the last enemy reaches 0 HP. As in the game,
    an OKE counts as standing until its wreck's final blast. Once a team has none left
    (or every OKE is out of energy, the time is up, or a Defeat Leader leader has blown
    up), the battle keeps running for 2 s: the wreck flies apart, after 1 s the stage
    darkens, and at 2 s the result banner shows.
  - The darkening is a black layer over the 3D view of the same strength as the game's
    light dimming (light × (fade × 0.8 + 0.2)), not the game's own light change.
- **Why:** owner: in PPSSPP the last OKE blows up, the screen fades, then the result.
- **Real or guess or not tested:** real timing and rules (`FUN_088689c8`, `FUN_0881f908`,
  `FUN_0881f860`, `FUN_0881ed9c`, `+0xd4b8c`, `FUN_08864c64`, `FUN_088632cc`); the black
  layer is a stand-in. ctests battle_energy, battle_rules, battle_rules_fights updated;
  47/47 battle tests pass in the cloud. Not tested on Windows or against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, win a 1v1: the
  enemy's wreck blows apart, the screen darkens for about a second, then the banner.
- **Docs updated:** `docs/battle.md`.

## 2026-12-11: Battle: flying fragments hit OKEs

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - The big pieces of a destroyed OKE, and rock shards, now hit OKEs as in the game:
    the piece vanishes (two small bits hop off), a small hit spark plays at the part it
    hit, and the OKE takes a hit for the piece's damage (30-60 for OKE pieces, 30/60/90
    for shards), through the normal hit handling (armour, part damage, flinch, push).
  - Any team can be hit. An OKE that has already blown up isn't (so a wreck's pieces
    never hit the wreck itself); one at 0 HP that hasn't blown up yet still is.
- **Why:** owner asked for the last fragment gap.
- **Real or guess or not tested:** real (`FUN_08865a2c`, `FUN_0884c818` / `+0xb6a8`,
  `FUN_0884c24c`). Seen in a cloud battle with a test hack (not committed): four pieces
  of a wreck 6 units away hit the player's OKE for 30-51. ctest battle_scenery_block (d).
  Not tested on Windows or against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, destroy an enemy
  right next to your OKE (or a team-mate): your OKE's HP drops a little more when the
  wreck flies apart, with small sparks on it.
- **Docs updated:** `docs/battle.md`, `docs/battle-coverage.md`.

## 2026-12-11: Battle: flying fragments hit scenery

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - The big pieces a destroyed OKE flies apart into, and the rock shards from broken
    scenery, now hit rocks and buildings. On a hit the piece ends (two small bits hop
    off), a hit spark (effect 7) plays, and the rock takes damage: 30 to 60 for an OKE
    piece (30 + its boxes' volume), 30 / 60 / 90 for small / medium / large shards. A rock
    can break from this like from a shot.
  - The small bits never collide, as in the game.
- **Why:** owner asked for the last scenery gap (wreck pieces not hitting scenery).
- **Real or guess or not tested:** real (`FUN_08865a2c`, `FUN_088f13dc`, `FUN_088f0b00`,
  `FUN_088f0e00`, `FUN_088ef670`, `FUN_088f0764`). Seen working in a cloud desert battle
  with a test hack (not committed). ctest battle_scenery_block. Not tested on Windows or
  against PPSSPP. Not ported: fragments hitting OKEs.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, destroy 3 or 4
  enemies next to the same rock: pieces that touch the rock vanish (with a small hit
  spark, often hidden in the explosion) instead of flying through it, the rock loses HP
  (30-60 per piece) and a small desert rock breaks.
- **Docs updated:** `docs/battle.md`, `docs/battle-coverage.md`.

## 2026-12-11: Battle: OKEs bump into scenery, melee breaks it

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - OKEs can no longer walk through rocks and buildings: a body touching a scenery box
    is pushed back out and its walk into the box stops, the same way two OKEs push apart.
  - Melee swings damage scenery: each frame an armed attack segment overlaps a box, the
    object loses the body's attack for that segment. It breaks at 0 HP like a shot one,
    otherwise sound 0x56 plays. Any OKE's swing counts (no team check, as in the game).
- **Why:** owner asked for solid, breakable scenery (part 2 of 2).
- **Real or guess or not tested:** real (`FUN_08865a2c`, `FUN_0883f688`, `FUN_08b0b57c`,
  `FUN_0883f788`, `FUN_0883f1ec`, `FUN_08aac39c`). Not ported: the bone-physics body path
  (`FUN_0883f7b0` = 2) and wreck fragments hitting scenery. ctest battle_scenery_block.
  Not tested on Windows or against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a desert
  battle, walk the OKE into a rock (it stops), then melee it until it breaks.
- **Docs updated:** `docs/battle.md`, `docs/battle-coverage.md`.

## 2026-12-11: Battle: scenery can be shot and broken

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Rocks and buildings now have the game's collision boxes (`_n.bbx` intact, `_d.bbx`
    broken) and HP (their volume, 50 to 1200).
  - Bullets stop on them, play their hit effect and sound, and take their attack off
    the HP (only when the Test Program's Obst. Dam. switch is on).
  - At 0 HP an object throws rubble and either blows up (area damage to nearby OKEs,
    40 to 180) or plays the break sound, then shows its broken model or disappears.
  - Mines that touch a rock blow up.
  - The rubble is the map's own rock-shard models (`mapNN_piece_s/m/l.gmo`), as in PPSSPP;
    the first version threw the small generic pieces. Desert rocks have no broken model, so
    they vanish when broken, which matches the game.
  - Rocks with a broken model now show only the intact one; before, the port drew both
    on top of each other.
- **Why:** owner asked for shootable scenery (part 1 of 2; OKEs bumping into scenery is part 2).
- **Real or guess or not tested:** real (`FUN_08aab88c`, `FUN_08aab080`, `FUN_08aac39c`,
  `FUN_08813fa4`, `FUN_0886150c`, `FUN_088f18b4`, `FUN_08aac624`, `FUN_08aac784`).
  Simplified: bullets test points every half unit along their step (the game tests the
  segment), the mine is a 1-unit ball. ctest battle_scenery. Not tested on Windows or
  against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a battle on
  a map with rocks (the desert) and shoot one: shots stop on it, and enough hits break
  it into rubble.
- **Docs updated:** `docs/battle.md`, `docs/battle-coverage.md`.

## 2026-12-11: Battle: Earthquake and Polar Bear shells split and hunt mines

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Earthquake and Polar Bear shells now split after half a second into 8 children,
    as the game does. Before, they never split in the port (their split row has no
    reach, and the port only split rows with a reach).
  - The children fly at mines (either side) within 100 of the split, one mine each in
    turn, and blow them up. Polar Bear children split again near their mine.
- **Why:** batch audit gaps (owner asked to start them).
- **Real or guess or not tested:** real (`FUN_08811940`, `FUN_08815ec0`, `FUN_08816218`,
  `FUN_08816354`, `FUN_088125e0`). Unsure: rows with no child (Sonic Blaster wave,
  Jamming Fog) would also end at their split time by the code; left as they were because
  PPSSPP shows the fog lasting longer. ctest battle_mine_homing. Not tested on Windows or
  against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, fit Earthquake or
  Polar Bear, start a battle against an OKE with mines and fire near them: the shell
  breaks into 8 and the pieces dive onto the mines.
- **Docs updated:** `docs/battle-coverage.md`.

## 2026-12-11: Battle: barricade walls at the map edge

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Maps with a barricade now have walls at the map size's edge (for example 180 m from
    the middle on a 360 m map). Before, OKEs could walk to the edge of the whole terrain.
  - An OKE that walks into a wall is stopped, and the wall's effect plays where it touches.
  - On a damaging barricade it plays the other wall effect, and the OKE loses 50 HP each
    frame it touches the wall.
- **Why:** batch audit gaps (owner asked to start them).
- **Real or guess or not tested:** real (`FUN_08865a2c`, `FUN_0885ecd4`: CBattleParam `+0x10`,
  `FUN_0883e2a4`). Guesses: the OKE's box half width (the port's `OKE_RADIUS`) and how far
  it is pushed back. ctest battle_walls. Not tested on Windows or against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a Test Program
  battle with a small map (180 m) and a barricade, and drive into the edge: the OKE stops
  and the wall lights up. With the damaging barricade, its HP drops while it touches.
- **Docs updated:** `docs/battle-coverage.md`.

## 2026-12-11: Jamming Fog fix: no fog on effects, radar range follows visibility

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Model effects are drawn without the stage's fog, as the game sets them up. Before,
    the fog puffs showed as large solid blue squares in a Jamming Fog.
  - The radar's range (the "500M" under it, and which blips it shows) now follows the
    visibility: it shrinks while a Jamming Fog is out, as in PPSSPP (375M, 162M, 91M).
- **Why:** owner's Windows test and PPSSPP shots of Jamming Fog.
- **Real or guess or not tested:** real (`FUN_08b0f91c` -> `FUN_08b09e78(model, 2, 0)`;
  `FUN_08820a14`). All battle ctests pass. Not tested on Windows yet.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, fire a Jamming Fog:
  soft blue clouds, no squares; the radar's distance drops and recovers.
- **Docs updated:** `docs/battle.md` (Fog).

## 2026-12-11: Battle audit: Jamming Fog; families 4, 7, 8 re-read

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Jamming Fog now works. Two thirds of a second after it is fired it releases a cloud of 28
    fog puffs that spread out in a fan. While it is out, every OKE's search range drops
    to 50, and it recovers at the stage's rate afterwards.
  - On maps with fog, the fog gets thicker and bluer while the Jamming Fog is out.
  - Effects can now move (velocity), have a life time and a size (the renderer uses them).
  - Families 4, 7, 8 re-read against the game code: no change needed; new gaps written
    in `docs/battle-coverage.md` (arena wall effect, scenery hits).
- **Why:** batch audit (owner asked to continue with families 4, 7, 8, 9); reading
  `FUN_088125e0` showed the Jamming Fog branch was never ported.
- **Real or guess or not tested:** real (`FUN_088125e0`, `FUN_088614d0`, `FUN_088689c8`,
  `FUN_08820a14`, `FUN_08864650`, `FUN_08b10fa0`). Guess: the puffs' size 0.25. ctest
  battle_jamming_fog (28 puffs, visibility 500 -> 50 -> 500); all battle ctests pass. Not
  tested on Windows or against PPSSPP; no cloud screenshot.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, fit a Jamming Fog,
  fire it in a battle: a fog cloud spreads out after about half a second. On a map with
  fog (for example a Frozen Planet map) the distance turns hazy blue.
- **Docs updated:** `docs/battle-coverage.md`.

## 2026-12-11: Battle audit: Sonic Blaster wave rings, Flying Decoy trail

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:** a Sonic Blaster wave now leaves its shockwave rings (effect 0x30,
  `ef_snbwav`) every 16 units along its flight, and a Flying Decoy leaves its effect
  (0x2b, `ef_dec00`) every 2.5 units for its first 1.8 s. Before, neither was played.
- **Why:** owner's Windows test: the Sonic Blaster had no shockwave.
- **Real or guess or not tested:** real (`FUN_088125e0`: distance flown kept in bullet
  +0x1a0, effect played at the bullet's matrix and stepped along its +z). ctest
  battle_sonic checks the rings (3 for 56 units flown). Not tested on Windows or against
  PPSSPP; no cloud screenshot.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then fire a Sonic
  Blaster in a battle: rings trail the wave.
- **Docs updated:** `docs/battle-coverage.md`, `docs/battle.md`.

## 2026-12-11: Battle audit family 11: broken parts, flying debris, shield tint

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - A broken part is drawn as its damaged `_b` model and stays on the OKE (before, it and
    everything attached below it vanished). Three small pieces fly off it.
  - A destroyed OKE, after its blast, flies apart: every part flies off as its `_b`
    model, spinning and smoking, throwing pieces, and two more pieces hop off where each
    part lands.
  - Debris falls at the stage's own fragment gravity.
  - An OKE running a Shield is tinted blue-purple, as in PPSSPP.
  - New port call `sceGumStoreMatrix` (a real libgum call the port lacked).
- **Why:** batch audit (families 10 and 11); owner's PPSSPP shield shot.
- **Real or guess or not tested:** real (`FUN_088412b0`, `FUN_08a6a7ac`, `FUN_088f04a8`,
  `FUN_088f13dc`, `FUN_088ef87c`, `FUN_088f00e0`, `FUN_08ab15c8`). Guesses: the push the
  pieces get from a hit is the shot's velocity; the OKE is no longer drawn whole once it
  flew apart. The smoke's scale isn't drawn. Cloud run: 23 fragments for an Agrios wreck,
  all 38 Agrios parts have a `_b` twin; all battle ctests pass. Not tested on Windows or
  against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then any battle:
  shoot an arm off (it stays, damaged, and bits fly) and destroy an OKE (it breaks into
  pieces that tumble to the ground). Run a Shield option: the OKE turns blue-purple.
- **Docs updated:** `docs/battle-coverage.md`, `docs/battle.md`.

## 2026-12-11: Battle audit: flyers start 10 over the map's highest point

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:** a flying OKE's height is now the map's highest point + 10, rounded
  up to tens and kept within 20-100 (it used the ground under the OKE). The battle's land
  is now loaded before the simulation starts, so the simulation knows the ground from the
  first frame (it was loaded after, so the first battle started on flat ground).
- **Why:** owner's PPSSPP shots: a Mockingbird shows H:30M on a flat Test Program map;
  the port gave 20.
- **Real or guess or not tested:** real (`FUN_08869a28` start point, `FUN_08820d44`
  height, `FUN_08862ce4` highest point `+0xd4b84`). The land region scanned is the port's
  drawn land (the game scans its land grid's cells): close, not checked. All battle ctests
  pass in the cloud; not tested on Windows.
  The battle camera now follows the OKE's height off the ground (a flyer's height or a
  leap): it stayed at ground level, so a driven flyer was out of view above it.
  The status window now shows a flying body's height, "H:%dM" (`FUN_0890073c`), as the
  game does.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a Test
  Program battle with a flying body on a flat map: the status window shows H:30M at its
  left, as in PPSSPP.
- **Docs updated:** `docs/battle-coverage.md`.

## 2026-12-11: Battle audit family 10: option parts, heat damage and the wreck blast

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Running options of part 1 or 6-10 add 2 heat a frame (they already cost 0.5 energy);
    Self-Destruct adds 200.
  - Self-Repair gives 1 HP a frame up to max.
  - Cooling now follows the game: the cooling part's value a frame, +1 with armour type 4,
    +10 per running Self-Cooling, plus the stage's radiation level (some stages heat OKEs).
    The old stand-in (8% of the limit a second) is gone.
  - Overheating costs 1 HP a frame, 2 at 119% or more.
  - Self-Destruct destroys the OKE when its timer ends; its wreck blast scales with the
    number of crash parts (radius 50 x factor, 20-800 damage to OKEs in range).
  - Without crash parts a wreck bursts at up to 4 random bones (effects 0x13 / 0x14).
  - Radar Enhancement doubles the search range (500 to 1000).
  - Shield takes damage x 0.7. Projectile Deflector bends bullets near the OKE.
- **Why:** batch audit; these options did nothing in the port.
- **Real or guess or not tested:** real (`FUN_08851d30`, `FUN_0883d960`, `FUN_0883d7f4`,
  `FUN_08861a10`, `FUN_0884c24c`, `FUN_0881f11c`, `FUN_08810af8`, `FUN_0881103c`,
  `FUN_0884d284`). Not drawn: the shield tint and the heat orange tint. New ctest
  `battle_options`; all battle ctests pass in the cloud; not tested on Windows or against
  PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then give an OKE
  Self-Destruct next to an enemy and run it: it blows up and hurts the enemy. An OKE that
  keeps firing until the heat gauge is full now loses HP.
  Linux: `ctest --test-dir build/pc-m32 -R battle_options -V`.
- **Docs updated:** `docs/battle-coverage.md`, `docs/battle.md`.

## 2026-12-11: Battle audit family 6: decoys lure missiles, Interference jams them

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - The Flying Decoy's own bullet climbs (it aims 1 over itself) instead of chasing an enemy.
  - A turning missile whose target let go of a Flying Decoy less than 1.8 s ago turns to the
    nearest such decoy instead.
  - A turning missile whose target runs the Interference option aims only every 0.2 s, at
    the target moved 15 units at random sideways and up or down; in between it flies straight.
- **Why:** batch audit (the brief's "Odin wobble" `FUN_0881ed88` turned out to be this
  Interference flag, read per target OKE).
- **Real or guess or not tested:** real (`FUN_088125e0`, `FUN_088113f8`, `FUN_0881ed88`,
  `FUN_0883dfec`); the missile's x and y axes are taken from its flight (level x): guess.
  New ctest `battle_missiles`; all battle ctests pass in the cloud; not tested on Windows or
  against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then fire a homing
  missile weapon at an OKE that uses Flying Decoy or Interference: the missiles swerve to
  the decoy, or zig-zag and often miss.
  Linux: `ctest --test-dir build/pc-m32 -R battle_missiles -V`.
- **Docs updated:** `docs/battle-coverage.md`.

## 2026-12-11: Battle audit family 5: ground mines as the game runs them

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Ground mines (weapons 49-53) are thrown, fall and land, then act by their dispenser
    row: the roller (Death Sphere) rolls at its target and jumps at it within 12 units; the
    pop-up (Caracalla) jumps up and fires while it falls; the others fire from the ground.
    Two of them only look for targets above them (anti-air) and leave walkers alone.
  - Any mine, ground or aerial, blows up when it touches an OKE of another team, with the
    dispenser's attack and heat; an OKE of its own team that touches it (its layer only
    after 0.3 s) kicks it away.
  - Aerial mines only come down to the height of FLYING enemies (the game's search takes
    move type 4 only); over a walker they keep their own height.
- **Why:** batch audit; the ground mines were a stand-in.
- **Real or guess or not tested:**
  - states, gravity, damping, searches, jump and pop speeds, firing, contact, kick: real
    (`FUN_088167a8`, `FUN_08815948`, `FUN_088151f8`, `FUN_08815430`, `FUN_088156c8`,
    `FUN_0881504c`, `FUN_08865a2c`).
  - flat push, level throw, 1-unit mine box, no roll/tilt drawn: guesses / simplifications.
  - all 38 battle ctests pass in the cloud (new `battle_ground_mines`, `battle_avalanche`
    updated); not tested on Windows or against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle with
  Death Sphere near an enemy walker: the ball rolls at it, hops at it and blows up on it.
  Caracalla: it lands, pops up when an enemy comes near and fires on the way down.
  Linux: `ctest --test-dir build/pc-m32 -R "battle_ground_mines|battle_avalanche" -V`.
- **Docs updated:** `docs/battle-coverage.md`, `docs/battle.md` (hits row).

## 2026-12-11: Battle audit family 3: area blasts, mine clearing, Sonic Blaster wave

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:**
  - Bullets whose stats row has flag 0x20 (12 bullet types: launcher shells, some
    missiles and bombs) now blast where they hit an OKE or the ground: every OKE of another
    team whose bone 0 is within 30 units takes max(10, (30 - d) / 30 x 50) damage, and the
    blast effect plays (0x30 on an OKE, 0x10 on the ground) as well as the bullet's own.
    Only the shooter is left out, so team-mates within 30 are hurt too (the blast compares
    the bullet's shooter index with each OKE's; real as read, the field's meaning is
    deduced from the judge counting losses by the other field).
  - Those of kind 0x11 instead blow up every mine within 30 (each with its dispenser's
    effect and sound); so does a split with no child of that kind.
  - A Sonic Blaster wave ends every missile (a bullet that accelerates) of either side
    within 30 units, with its ground effect, and blows up mines within 30.
- **Why:** batch audit: the sweep found 221 cases where these blasts were missing.
- **Real or guess or not tested:**
  - blast radius, damage, effects, kinds: real (`FUN_08813fa4`, `FUN_0881f11c`,
    `FUN_08816138`, `FUN_08816014`, `FUN_0881098c`, `FUN_08811580`).
  - the blast's hit has no body part (bone -1, class 0): guess (the record's box word is 0).
  - the wave's bend of gun shots (`FUN_08810af8`): not ported.
  - sweep 0 failures, all 37 battle ctests pass in the cloud; not tested on Windows or
    against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle where an
  OKE fires a launcher at a walker: the shell's landing shows an extra blast ring and the
  enemy loses HP even on a near miss. Linux: `ctest --test-dir build/pc-m32 -R "battle_weapon_sweep|battle_sonic" -V`.
- **Docs updated:** `docs/battle-coverage.md` (new), `docs/battle.md` (effects row).
- **Known gaps:** see `docs/battle-coverage.md`.

## 2026-12-11: Battle audit family 2: the mines' child bullets get their models and smoke

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:** the renderer knew bullet rows 0-71 only; rows 72-76 (the bullets mines
  fire) were drawn as coloured lines with no smoke. It now knows all 77
  (`BATTLE_BULLET_ROWS`), and `battle_shot_models` gives the renderer and the tests the
  same models.
- **Why:** the sweep's MODEL check.
- **Real or guess or not tested:** real (row count from the bullet tables); cloud ctests pass;
  not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, a battle with a mine
  weapon (for example Avalanche): its shells are models, not lines.
- **Docs updated:** `docs/battle.md` (bullets row).

## 2026-12-11: Battle audit family 1: flying and hovering bodies hold their height

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:** bodies of move type 4 (flyers) start at a height of 20-100 and hold it
  (at least 15 over the ground), type 2 (hovers) float 1.5 over the ground, both with a
  small bob, climb and fall limited by the body table; only while the stage's gravity kind
  isn't 2 and the OKE has energy. Before, flyers stood on the ground and their guns fired
  from under it.
- **Why:** the sweep's MUZZLE check (129 cases: bodies 25, 27, 28, 29, 34).
- **Real or guess or not tested:** real (`FUN_0883f7d0`, `FUN_0884df08`, `FUN_088431a4`,
  body table `0x08c14d80`). The start height is the spawn point's height clamped to
  20-100: real as read, but the port's spawn height may differ from the game's. Not tested
  on Windows or against PPSSPP (asked for a screenshot in the PPSSPP list).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, a battle with a flying
  body: it flies about 20 up and its shots leave the gun in the air.
  Linux: `ctest --test-dir build/pc-m32 -R battle_weapon_sweep -V`.
- **Docs updated:** `docs/battle.md` (motion notes).

## 2026-12-11: Weapon sweep test (battle audit)

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-b3jap1` (not merged)
- **What changed:** new ctest `battle_weapon_sweep` (`chexa-battle-test --weapon-sweep`,
  `--weapon-list` prints the inventory) that fires every weapon every body can carry in
  every slot (1923 cases) and checks mounts, aim, firing, muzzles, counts, splits, models,
  effects, NaN, stuck bullets and blasts. Shots now report how they end
  (`Battle.shot_end`).
- **Why:** owner's batch audit brief.
- **Real or guess or not tested:** test only; skips without the disc.
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_weapon_sweep -V` with the disc.
- **Docs updated:** `docs/battle-coverage.md`.

## 2026-12-11: Agrios weapon 2 aims its gun; aerial mines (Avalanche) fly and show their drone

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-5kh7lh` (not merged)
- **What changed:**
  - Gun aiming turns each mount's **aim bone**, the second number of its `WEAPON2` line
    (`+0x9794` in `FUN_088509bc`), not the first. On the Agrios (body 31) weapon 2's mount
    (bone 16) sits on weapon 1's gun (bone 15); the port turned bone 16, which can't turn, so
    a readied or firing weapon 2 (for example Particle Explosive) left the gun pointing up
    the raised arm. Now bone 15 is aimed and the gun points at the target.
  - Aerial mines (Avalanche, Kraken, Wisp, Forest Fire, Valkyrie) follow the game's aerial
    branch of `CBattleDispenser::Update` (`FUN_088167a8`): climb to the muzzle + 30-50, bob,
    take an enemy's height, search by height, fire their volley (Avalanche: 12 shells) with
    effect 0x20 and end with effect 0x22.
  - Every mine is drawn as its dispenser model (`ef_wkd00`... the drone, `ef_wjd00`... the
    land mines) instead of a coloured line; the first 0.15 s trails smoke (effect 0x22).
- **Why:** owner's report with PC port shots: Particle Explosive lifted the gun into the air;
  Avalanche only sent out blue lines.
- **Real or guess or not tested:**
  - aim bone = WEAPON2's second number: real (`FUN_088509bc` reads `+0x9794`, filled by
    `FUN_08849608`); checked for every body with a probe: only body 31 slot 2 differs.
  - that the owner's OKE is an Agrios: guess (it matches the shots and is the only body
    where this goes wrong).
  - aerial mine flight, searches, volley and effects: real (read from `FUN_088167a8` and
    `FUN_08815948`); per-frame units converted to per second.
  - Avalanche never fires at a walking OKE (it holds 15 over the ground and wants targets
    within 8 of its height): real as the code reads, **not checked against PPSSPP**.
  - the drone model's turn (launch direction, upright): guess (the game keeps the muzzle's
    full turn).
  - all 33 battle ctests pass in the cloud (new `battle_avalanche`, `battle_gun_aim` extended);
    cloud screenshots show the drone hovering. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle with an
  Agrios carrying Particle Explosive in weapon 2: Start Reticle / Shoot 2 keeps the gun level
  at the target. An OKE with Avalanche: a small rotor drone flies out, climbs and hovers.
  Linux: `ctest --test-dir build/pc-m32 -R "battle_avalanche|battle_gun_aim" -V`.
- **Docs updated:** `docs/battle.md` (weapons row: aerial mines; hits row; gun aiming).
- **Known gaps:** the aerial mines' low-gravity branch and contact test, Kraken's blast on
  contact, the bullet 0x46 aim clamp; no PPSSPP comparison yet.

## 2026-12-11: The program's own messages use its new name

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-bfiani` (not merged)
- **What changed:** user-facing text inside the exe no longer says "chexa-pc" or uses
  `\psp\chexa`: the F1 Folders page's portable note (example now `\Games\MyDisc`), the
  settings.ini comment, the log lines and `--controls` / `--list-gamepads` hints now say
  CarnageHeartEXA-PC or "the port". Kept on purpose: the old `%APPDATA%\chexa-pc` folder the
  one-time copy reads, and the replay files' build tag.
- **Why:** owner's ask before the v0.1.0 release.
- **Real or guess or not tested:** Linux build and settings / portable / rom_setup tests pass;
  not tested on Windows.
- **How to test:** F1 > Settings > Folders: the note names `\Games\MyDisc`.
- **Docs updated:** none (docs keep `C:\psp\chexa` as a developer example).
- **Known gaps:** none.

## 2026-12-11: run.bat no longer names C:\psp\chexa

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-bfiani` (not merged)
- **What changed:** the package's `run.bat` runs `CarnageHeartEXA-PC.exe --startup %*` (no
  `--default-disc C:\psp\chexa`), and neither it nor README.txt, the F1 Folders page's help
  text or deploy_windows.sh's last line mentions that folder. Docs updated to the new search
  order (settings, `disc\`, `data\game`, then `--default-disc` only when given).
- **Why:** owner's ask before the public release: that path is the owner's own folder.
- **Real or guess or not tested:** generated run.bat / README.txt checked in the cloud (printf
  output); Linux build compiles; not tested on Windows. An install that relied on run.bat's
  `C:\psp\chexa` now needs F1 > Settings > Folders > Game files set once (or the ISO setup).
- **How to test:** `tools/build_windows.sh`, then `dist/CarnageHeartEXA/run.bat` and
  `README.txt` have no `C:\psp\chexa`.
- **Docs updated:** `docs/windows.md`, `docs/mod-features/command-line-options.md`,
  `portable-install.md`, `rom-setup.md`, `settings-overlay.md`.
- **Known gaps:** none.

## 2026-12-11: MIT license for the project's code

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-bfiani` (not merged)
- **What changed:** `LICENSE` (MIT, "ComfyShorts and contributors"), with a note on what it
  doesn't cover (the game, third-party libraries, the CC BY-SA button pictures, the logo
  pictures). README's license section and AGENTS.md updated. The Windows package's
  `licenses/` now also holds `CarnageHeartEXA-PC-LICENSE.txt`, and `licenses/README.txt`
  credits the PSP button pictures (StrategyWiki contributors, CC BY-SA 3.0).
- **Why:** needed before the first public release; the owner chose MIT (decision card).
- **Real or guess or not tested:** license compatibility with SDL (zlib), Dear ImGui (MIT) and
  FFmpeg (LGPL, separate DLLs): guess from the licenses' usual reading, not legal advice.
  Package step: script checked with `bash -n` only (FFmpeg can't be fetched in the cloud).
- **How to test:** `tools/build_windows.sh`, then `dist/CarnageHeartEXA/licenses/` has
  `CarnageHeartEXA-PC-LICENSE.txt` and README.txt names the button pictures.
- **Docs updated:** `README.md`, `AGENTS.md`, `docs/windows.md`.
- **Known gaps:** none.

## 2026-12-11: One-click start (double-click the exe) and the exe renamed CarnageHeartEXA-PC.exe

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-bfiani` (not merged)
- **What changed:** started with no arguments (a double-click), the program starts the game
  (`--startup`); with no game files set up that opens the ISO setup window first, so the same
  file sets up and then plays. When the console window is its own (Explorer), it is closed and
  the log goes to `data\log.txt`. The Windows exe is now `CarnageHeartEXA-PC.exe` (CMake
  `OUTPUT_NAME` on Windows; the target and the Linux build stay `chexa-pc`). The package's
  README.txt leads with "Double-click CarnageHeartEXA-PC.exe". `deploy_windows.sh` points out
  an old `chexa-pc.exe` in the destination (never deletes it).
- **Why:** the owner tested PR 104 (setup worked on Windows from PowerShell) and wants the whole
  process from one double-clickable program, under a new name.
- **Real or guess or not tested:**
  - PR 104's setup on real Windows with the owner's ISO: real (owner's test, 2026-12-11)
  - no-argument start opens the setup window, then the game once set up: real in the cloud Linux
    build; Windows build compiles as `CarnageHeartEXA-PC.exe`: real
  - closing the console and `data\log.txt` on a double-click: not tested (Windows only)
  - a console window may flash for a moment before it closes: guess, not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh /mnt/c/chexa-pc-setup-test2`,
  delete `EBOOT.elf` there, double-click `CarnageHeartEXA-PC.exe`: setup window; after setup the
  game; close it and double-click again: straight to the game; `data\log.txt` has the log.
- **Docs updated:** `docs/windows.md`, `docs/mod-features/rom-setup.md`, `portable-install.md`,
  every page that named `chexa-pc.exe`.
- **Known gaps:** the exe has no icon of its own yet.
- **Also (owner's ask):** the package / release folder is now `dist/CarnageHeartEXA/` (was
  `dist/chexa-pc-windows/`); `deploy_windows.sh`'s default destination stays `C:\chexa-pc-windows`
  so the owner's saves and settings there aren't left behind.

## 2026-12-11: First-start game files setup from the player's ISO

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-bfiani` (not merged)
- **What changed:** when the game is started and no game files or no decrypted EBOOT are
  found, a setup window opens before the game: step 1 asks for the player's ISO (file
  picker, Enter, or drag and drop onto the window), checks it is Carnage Heart EXA
  NPUH-10188 and copies `PSP_GAME` (without `SYSDIR`) into `data/game/`; step 2 asks for
  the decrypted EBOOT that PPSSPP dumps, checks its size and SHA-256 and copies it to
  `data/game/EBOOT.elf`. New options `--iso FILE` (or a bare path, e.g. an ISO dropped onto
  the exe or run.bat), `--eboot FILE`, `--reset-iso`; F1 > Settings > Folders > "Set up the
  game files again from an ISO". `data/game` is searched after `disc/` and before run.bat's
  `C:\psp\chexa`. New code: `src/platform/rom_setup.c/.h` (ISO 9660 reader, PARAM.SFO,
  hand-written SHA-256, setup window). The Windows package's README.txt explains it.
- **Why:** the owner wants a public release that players set up from their own ISO, with no
  game data in the zip.
- **Real or guess or not tested:**
  - the disc's EBOOT.BIN is encrypted (`~PSP`) and BOOT.BIN is all zeros, so the EBOOT can't
    come from the ISO: real (checked on the owner's C:\psp\chexa). Owner chose the PPSSPP
    dump over decryption code.
  - setup from an ISO built with xorriso from the owner's files (PARAM.SFO, encrypted
    EBOOT.BIN, chexa.idx, common.dat, voice.dat, one bgm) + the EBOOT, then the title screen:
    real in the cloud Linux build; also resume at step 2, `--reset-iso` keeping the EBOOT,
    wrong-file messages (window screenshots)
  - the owner's real UMD ISO: not tested (it is in WSL, out of the cloud's reach)
  - PPSSPP's dump being byte-identical to the owner's EBOOT.elf (so the hash check accepts
    it): guess (decryption should be deterministic); not tested
  - PPSSPP's dump file name `NPUH10188_EBOOT.BIN` and folder `PSP\SYSTEM\DUMP`: from PPSSPP's
    current source; not checked against v1.20.4
  - Windows build compiles (MinGW, no FFmpeg in the cloud): real; running on Windows (file
    picker, drag and drop, folder rename): not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh /mnt/c/chexa-pc-setup-test`,
  then in `C:\chexa-pc-setup-test` delete `EBOOT.elf` and run `chexa-pc.exe --startup` from
  PowerShell: the setup window should open; pick your ISO, then `C:\psp\chexa\EBOOT.elf`
  (or your PPSSPP dump); the game should start. Cloud: `ctest --test-dir build/pc-m32 -R rom_setup`.
- **Docs updated:** `docs/mod-features/rom-setup.md` (new), `docs/mod-features/README.md`,
  `command-line-options.md`, `portable-install.md`, `settings-overlay.md`, `docs/DESIGN.md`
  ("First-start setup from the player's ISO"), `docs/windows.md`, `README.md`.
- **Known gaps:** plain .iso only (no .cso); only NPUH-10188; the setup window uses SDL's
  small built-in font.

## 2026-12-11: PSP button pictures in the F1 menu's Controls page

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-rhf50c` (not merged)
- **What changed:** the Settings > Controls page's left (PSP) column shows a picture of each button
  instead of its name (d-pad, ○ × △ □, L, R, START, SELECT, stick directions); the name shows when the
  mouse rests on it. The owner's SVGs (from StrategyWiki) are in `res/psp-buttons/`;
  `tools/build_button_icons.sh` turns them into PNGs inside `src/overlay/gen/psp_button_icons.h`
  (committed), read at start-up with `SDL_LoadPNG_IO`. CMake now asks for SDL 3.4 (was 3.2).
- **Why:** the owner asked for icons instead of words in that column.
- **Real or guess or not tested:**
  - all 16 pictures load and show in the cloud Linux build: real (new ctest `settings_controls_icons`
    plus a window screenshot)
  - Windows build compiles (MinGW, without FFmpeg): real; running on Windows: not tested
  - icon license CC BY-SA 3.0: guess from StrategyWiki's site license; each file's page not checked
    (the site blocked the cloud browser)
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, run the game, press F1, open
  Settings > Controls: each row starts with the button's picture; hover one to see its name.
- **Docs updated:** `docs/mod-features/controls-button-icons.md` (new), `docs/mod-features/README.md`,
  `docs/mod-features/settings-overlay.md`, `README.md` credits, `res/psp-buttons/README.md`.
- **Known gaps:** none known.

## 2026-12-11: Odin splits near its target with any fire chip; shots aim up at higher targets

- **What:** every shot now takes the OKE's target (the searched or locked enemy), not only Select and Fire's, so an Odin fired with Shoot Reticle splits near the enemy instead of flying on until it hits the ground. The gun sight now has a pitch as well as a yaw, and Shoot Reticle's shots fly at the sight's 3D mark, so they rise to an enemy up a slope; the HUD sight is drawn at that height.
- **Why:** owner's Windows test of PR 102: Odin only split on hitting a hill, and shots at a higher enemy flew level.
- **Game code:** `FUN_08851d30` passes `FUN_0883d560` (+0x9f78, else +0x9f74) to `FUN_08811940` for every fire mode; `FUN_0883baa4` / `FUN_0884a1c8` / `FUN_0884a4d8` / `FUN_0883b3e8` give the sight its pitch and 3D mark.
- **Files:** `src/game/battle_sim.c`, `src/game/battle_sim.h`, `src/game/battle.c`, `tests/battle_test.c`, `CMakeLists.txt`, `docs/battle.md`.
- **Tests:** `battle_split` (now also Odin by Shoot Reticle), new `battle_uphill`; all battle ctests pass in the cloud. Not tested on Windows, not compared with PPSSPP.
- **Not changed:** Napalm Rain's fire lasts about half a second per bomblet, as its effect data says (not compared with PPSSPP).
- **Commit:** `487022e`

## 2026-12-11: Odin missiles split, Napalm Rain bursts into burning bomblets

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-nw52az`, `b069329` (not merged)
- **What changed:**
  - The bullet table at `0x08c69c74` is now finished the way the game finishes it at
    start-up: a static constructor (`FUN_08814920`) writes each bullet's spread cone,
    turn rate and fall. The port runs that constructor on its copy of the EBOOT
    (`gamedata.c`, `run_initializers`); the values aren't copied into the repo.
  - Bullets that split now split (`FUN_08811580`): Odin's missile releases 10 homing
    sub-missiles near its target; the missile pods (Black Panther ... Ragnarok) and
    Muramasa-type weapons split the same way; the explosives (weapons 11-13) burst
    into pellets in front of the target.
  - Napalm Rain's (and Cluster Hammer's) shells burst where they hit the ground into 4
    bomblets thrown out sideways; each bomblet lands with the fire effect.
  - Guided missiles turn towards their target, accelerate to their top speed and end
    after their fuse (`FUN_088125e0`).
  - The fire effect (effect 0x31, `ef_fire5.gim`, the game's "fast billboard") is now
    drawn (`battle.c`, `draw_billboards3d`).
  - Shotgun pellets and launcher shells spread by the game's cone (8-10 degrees)
    instead of the port's stand-in spread.
  - The smoke puff and sound that the port played when a missile was fired now play
    where it splits, as the game does (`FUN_08811580` is the split, not the launch).
  - Every ballistic bullet now falls at 9.8 (the constructor's value); before, only
    the launcher shells fell.
- **Why:** the owner's PPSSPP comparison: Odin's missiles splinter into sub-missiles
  with their own trails, the port showed one explosion; Napalm Rain had no fire.
- **Real or guess or not tested:**
  - constructor values, split rows, split conditions, children's cone/speed/turn/fuse,
    ground-flag split along the ground's up: **real** (code read in the Ghidra export
    and the EBOOT's machine code).
  - fire billboard keys, unit square, additive blend: **real** (`0x08c7b38c`,
    `0x08c8bf7c`, `FUN_08b10a08`); which of sin/cos is which in the turn: **guess**
    (only the spin direction would differ).
  - "has a target" = Select and Fire's aim, time to target = straight distance /
    speed, the ground cut from the port's terrain heights: **guess**.
  - Odin split, children aimed at the target, Napalm Rain's 4 bomblets 75-85 degrees
    off up and fires: tested by ctest `battle_split`; all 31 battle ctests pass in the
    cloud. Seen on screen in a cloud battle (a debug hack, not committed, made OKE 0
    fire Odin / Napalm Rain): `odin-split-cloud.png`, `napalm-fire-cloud.png` in the
    project files.
  - Napalm Rain's bomblets fly 50-140 units before landing (9.8 fall, 60-80 speed):
    **not sure** this matches PPSSPP; it's what the table gives.
  - **Not tested** on Windows, **not compared** with PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a Test
  Program battle with an OKE carrying Odin (and one with Napalm Rain) and a program
  that uses Select and Fire on the enemy. Odin's missile should burst short of the
  enemy into about 10 small missiles with smoke trails that curve in from different
  sides; Napalm Rain's shells should leave fires where they land and throw out small
  bomblets that start fires around them.
- **Docs updated:** `docs/battle.md` (effects row, damage row, new "Splitting bullets"
  row), `README.md`.
- **Known gaps:** the guided missiles' wobble against some targets (`FUN_0881ed88`),
  decoys (`FUN_088113f8`), Lightning Stunner's no-child burst (kind 0x11,
  `FUN_08816138`), Mjolnir's homing (`+0x24`), the smoke stopping after a guided
  missile's fuse (`FUN_08810024`).

## 2026-12-11: icons/ folder in the Windows release

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-0npvqw` (not merged)
- **What changed:** `tools/build_windows.sh` copies the repository's `icons/` folder into
  `dist/chexa-pc-windows/icons/`, so `tools/deploy_windows.sh` puts it next to
  `chexa-pc.exe` (`C:\chexa-pc-windows\icons`), together with the new `res/icons/`.
  Owner's choice: the fan-made logo icons (CHexa1, CHexa3, `ch exa 2.png`) are in git in
  `res/icons/`; Artdink's official art (boxart, CHEXA.png, CHexa2) stays in the
  git-ignored `icons/` folder on the owner's PC.
- **Why:** owner's ask (thread "Add icon folder to the portable release").
- **Real or guess or not tested:**
  - the copy step: cloud-tested with the packaging lines alone (both folders, only
    res/icons/, neither), not a full Windows build. **Not tested** on Windows.
- **How to test:** copy boxart.png, CHEXA.png, CHexa2.ico/.png into `icons/` in the repo, then
  `tools/build_windows.sh && tools/deploy_windows.sh`; the build prints `== icons: ...`
  and `C:\chexa-pc-windows\icons` holds the files.
- **Docs updated:** `docs/windows.md` (package contents, deploy).
- **Known gaps:** the exe has no embedded icon of its own (offered as an option).

## 2026-12-11: Launcher shells and grenades fall under gravity

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-lkaodg`, `cc2e338` (not merged)
- **What changed:**
  - Ballistic bullets now fall: each step their vertical speed loses the bullet row's
    `+0x30` x the stage's bullet gravity scale (`Shot.fall`, `battle_sim_step`).
  - Launcher shells (Napalm Rain, Cluster Hammer, Lightning Stunner) lob: they leave at
    the bullet's base speed, turned up to 30 degrees towards the target, with an
    upward kick that brings them down on the target (`fire_at`). Without a target
    (Shoot Reticle or Firing Direction) they get a fixed kick of half their speed.
  - Mjolnir's bullet (speed 0, fall 196) now drops from the muzzle instead of flying
    at the port's 100 fallback speed.
  - On stages of gravity kind 2 (gravity 294) the bullet gravity scale is 15, as the
    game sets it (`Battle.bullet_gravity`, `terrain_gravity_kind`).
- **Why:** the shells flew in a straight line; the game arcs them (owner's gap list).
- **Real or guess or not tested:**
  - fall per step and the order (velocity first, then move): real (FUN_088125e0).
  - lob formula (30 degree turn, speed `+0xc`, lift 0.5 x `+0x30` x distance / speed,
    lift = speed / 2 with no target): real (FUN_08811940, FUN_08810edc, double
    0x08bcb7f0 = 0.5 read from the EBOOT).
  - scale 15 on gravity kind 2: real by the code (FUN_0885f580, FUN_0885fcd4,
    FUN_08ab14cc), but it looks odd (shells barely travel there), so **not sure**
    until someone sees a launcher on such a stage in PPSSPP.
  - "has a target" = the port's Select and Fire aim: **guess** (the game asks
    FUN_0883d560 for the target and drops it in reticle modes; mapped, not traced).
  - muzzle direction before the 30 degree turn: stand-in (level towards the aim
    point; the port has no muzzle matrix).
  - Mjolnir drop: real by the table, **not tested** in a battle.
  - ctest `battle_shell_gravity` passes (shell rises 23, lands 3 units from a target
    240 away; scale 15 lands short); all 30 battle ctests pass in the cloud.
  - **Not tested** on Windows, **not compared** with PPSSPP, not looked at on screen.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a Test
  Program battle with an OKE carrying Napalm Rain (or Cluster Hammer / Lightning
  Stunner) and a program that uses Select and Fire on the enemy. The shells should arc
  up and come down on the enemy instead of flying in a straight line. With Shoot
  Reticle they arc to a fixed distance (about 250 units on normal gravity).
- **Docs updated:** `docs/battle.md` (new "Bullet gravity and the launcher lob" row,
  launcher and hits rows), `docs/coverage.md`, `README.md`.
- **Known gaps:** hits on OKEs are still found with a vertical column, so a lobbed
  shell can hit an enemy it flies over; the game's target point is a body part
  (FUN_0881efcc), the port uses bone 0's height; no PPSSPP comparison yet.

## 2026-12-11: Turn the OKE in OKE Configuration with a mouse drag

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-bs4h5q`, `90710db` (not merged)
- **What changed:** port feature (not in the game). In OKE Configuration (top menu,
  Hardware, parts lists, sliders, Privacy Level, OKE Customization) a left-button drag on
  the OKE in the background turns it like the stick / IJKL: drag right / left goes round,
  down / up tilts, 0.01 rad a pixel (Snapshot's speed), same tilt limits, stays turned.
  The drag area sits under the menus and windows, so their clicks are unchanged; the
  windows over the model (card, weight, part info, parts list, part viewer, slider and
  Customization windows) block it. New `mouse_target_drag` in `mouse.c`: while a drag
  that began there is going on (and on the frame it ends), other items don't take
  hover, so dragging across the menu column doesn't move the menu cursor.
- **Why:** owner's ask (thread "Drag the OKE view with the mouse").
- **Real or guess or not tested:**
  - the turn it adds to is the game's own (+0x18bf4 / +0x18bf8, as the stick): real.
  - the mouse speed and directions: port's choice (same as Snapshot's drag).
  - cloud-tested (offscreen screenshots): top menu drag right turns it; drag from the
    model over the menu leaves the cursor on Select OKE Card; a drag starting on the card
    window does nothing; clicking Hardware still opens it and a vertical drag tilts;
    Body parts list and OKE Customization drags turn it. ctest `oke_view` (mouse turn
    lines) and `mouse_input` pass. **Not tested** on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, OKE
  Configuration: hold the left button on the OKE and drag; then click the menus.
- **Docs updated:** `docs/mod-features/mouse-oke-view.md` (new), `docs/mod-features/README.md`,
  `docs/mod-features/mouse-menus.md`, `README.md`.
- **Known gaps:** no wheel zoom or right-drag move here (the game has neither on this
  view; Snapshot keeps its own). Notes and Name OKE screens are left out.

## 2026-12-11: Emblem Library: Delete in the Custom row

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-vcg49v`, `5889d4f` (not merged)
- **What changed:** in the saved emblems' row (Custom / Import Emblem), L (Q key) or a
  click on "Delete" in the guide line asks "Delete emblem-NNNN.bmp from the Emblem
  Library?" (Yes / No, No first); Yes removes the file (`emblemlib_delete`, plain names
  only) and the row is read again with the cursor kept. New mode `E_USER_DELETE`.
- **Why:** owner asked for a way to remove saved emblems so the row doesn't clutter.
- **Real or guess or not tested:** the port's own feature. Cloud-tested: three saves,
  Delete with the key + Yes removed emblem-0003.bmp and the row showed two; a click on
  the guide's Delete opened the question. ctest `emblem_library` covers delete and its
  refusals. **Not tested** on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, Emblems: click
  **Custom**, pick a saved emblem, press **Q** (or click "Delete"), choose Yes: it
  disappears from the row and from `data\emblem-library\`.
- **Docs updated:** `docs/mod-features/emblem-library.md`, README index row.
- **Known gaps:** deleted files don't go to the Recycle Bin.

## 2026-12-11: Emblems: the OKE close-up turns only a little and springs back

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-vcg49v`, `074b1fd` (not merged)
- **What changed:** in the emblem editor (Placement and the other modes that turn the
  view), the stick / IJKL no longer adds up an unlimited turn. As in the game
  (`FUN_088ca56c`), the turn is set each frame from where the stick is: at most about
  0.25 rad (14 degrees) each way, back to the place's close-up when let go. New
  `oke_view_emblem_turn` in `src/game/oke_view.c`.
  - Port feature, same PR: a left drag on the close-up turns it like the stick (40 px of
    drag = the stick pushed fully, same limit, springs back on release; `view_turn` in
    `oke_emblem.c`). Owner's ask. Cloud-tested (drag right / down and left / up, release).
- **Why:** owner's report with PPSSPP shots: in PPSSPP the view goes straight to the
  chosen place and turns only a little; in the port the turn had no limit and stayed,
  so picking place 1 / 2 / 3 could show the wrong side.
- **Real or guess or not tested:**
  - the formula: real, read from the EBOOT's machine code (`FUN_088ca56c`: integer
    (v x 100 - 0x3200) / 128, then x 0.25 / 100 as doubles from 0x083e31c0 / c8; stored
    to +0x18bf8 / +0x18bf4). Which of the two double helpers multiplies and which divides
    is inferred (the other way gives 400 rad, impossible).
  - which modes turn: kept as the port had it (the game's per-mode table
    `0x083e3570` was read too; it matches for Placement, the tools, drawing, samples).
  - cloud-tested: Placement, stick held right = small turn, released = back to the
    preset, places 1-3 each framed; ctest `oke_view` checks the formula.
    **Not tested** on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, Emblems >
  Placement: hold I/J/K/L (or the stick): the view leans a little and comes back when
  you let go; left / right goes straight to each place.
- **Docs updated:** `docs/screens.md` (Emblems row), `docs/mod-features/mouse-emblem-editor.md`
  (drag the OKE view).
- **Known gaps:** none known.

## 2026-12-11: Emblems: Import a picture from the PC

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-vcg49v`, `a3b642e` (not merged)
- **What changed:** a blue **Import** button under Custom (Pencil's button picture with
  "Import"), or square on the tool column, opens SDL's file picker (PNG / BMP). The
  picture is fitted to 32 x 32 (longer side to 32, shape kept, centred, area average)
  and 16 colours (exact when it has few enough, else median cut; under-half-alpha
  pixels -> entry 0 with alpha 0), put on the canvas as one Undo step (palette clamped
  as the samples are) and saved to the Emblem Library. Guide line on the tools:
  "#tCustom  #sImport". `emblemlib_from_rgba` / `emblemlib_import` in
  `src/game/emblemlib.c`. `CHEXA_EMBLEM_PICK=FILE` skips the picker for test runs.
- **Why:** owner asked for an image importer under Custom (mock-up 2026-12-11). Owner
  first said emblems are 36 x 36; they are 32 x 32 (0x200 bytes at 4 bits, the canvas,
  the game's BMP check), owner confirmed.
- **Real or guess or not tested:**
  - emblem size 32 x 32, 16 colours: real.
  - resize / colour reduction: the port's own design.
  - cloud-tested: a 200 x 120 PNG with a clear corner imported (centred, 16 colours,
    saved as emblem-0001.bmp, row opened on it); ctest `emblem_library` covers exact
    colours, clear pixels, fitting, 16 colours, a PNG file, a missing file.
  - **Not tested:** the Windows file picker, full screen with the picker open,
    Windows at all.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, Emblems: click
  **Import** (or press A on the tool column), pick a PNG. It appears on the canvas and
  in the Custom row; the help names `emblem-NNNN.bmp`.
- **Docs updated:** new `docs/mod-features/emblem-picture-import.md`, README index row,
  `docs/mod-features/emblem-library.md`.
- **Known gaps:** no JPG / GIF; no preview or crop before importing.

## 2026-12-11: Emblem Library: Custom button

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-vcg49v`, `1ffdc74` (not merged)
- **What changed:** a purple **Custom** button (Undo's button picture with "Custom" in
  the port's font) at (0xDA, 0x1E), between the canvas and the picture at its size. A
  click (in the tools or while drawing) or triangle on the tool column opens the saved
  emblems' row (the Import Emblem row) directly. The small picture of the emblem at its
  size is moved 6 px right (0xFB -> 0x101) so it no longer touches the button (owner's
  ask; the game draws it at 0xFB). The tool column's guide line gets
  "Custom Emblems" after the game's guide. With no saved emblems, the help says so.
- **Why:** owner asked for a separate, easy-to-spot icon so the saved emblems don't need
  the Sample list first (mock-up 2026-12-11).
- **Real or guess or not tested:** the button and the key are the port's own design.
  Cloud-tested: the key opens the empty row with the message, Save Emblem there, a
  click on the button opens the row with the saved emblem. **Not tested** on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, Emblems: click
  **Custom** (or press S on the tool column). The saved emblems row opens under the OKE view.
- **Docs updated:** `docs/mod-features/emblem-library.md`, README index row.
- **Known gaps:** the button's text is small at 1x scale.

## 2026-12-11: Emblem Library (save emblems, pick them from Import Emblem)

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-vcg49v`, `8017d38` (not merged)
- **What changed:**
  - Save Emblem (port feature): in the emblem editor's Sample row and Import Emblem
    row, square (A key, or a click on "Save Emblem" in the guide line) writes the
    picture as `emblem-NNNN.bmp` into the library folder; the Import Emblem row then
    opens with the new emblem selected and the help window names the file.
  - Import Emblem (the game's own, triangle in Sample) now reads `data/emblem-library/`
    when no `--ms` memory stick folder is set; with `--ms DIR` it reads
    `DIR/PICTURE/CHE/` as before. Files are read in name order.
  - New `src/game/emblemlib.c` (folder, list, BMP read / write); the game's BMP parser
    moved there from `oke_emblem.c`. The palette's alpha is kept in the port's own
    files (palette spare byte + `CH` mark).
- **Why:** owner asked to save custom emblems and see them in the row under the OKE view.
  The row and the Import option were already native; the game can't write the files,
  and the port had no memory stick folder by default, so the row was empty.
- **Real or guess or not tested:**
  - Import Emblem = native mode 0xC reading `ms0:/PICTURE/CHE/` BMPs: real (already
    ported from `FUN_088ce900` / `FUN_088cc18c`, see `docs/screens.md`).
  - Save Emblem, the data folder, name order, the alpha mark: the port's own design.
  - cloud-tested: save with the key (two saves numbered 0001 / 0002), save with a mouse
    click, a saved emblem picked from Import Emblem replaces the canvas, the file opens
    as a normal 32 x 32 16-colour BMP; ctest `emblem_library` passes (round trip with
    alpha, unmarked files solid, bad sizes refused, numbering, listing).
  - **Not tested** on Windows, **not tested** with `--ms`, **not tested** in the team
    emblem editor (same code path).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then OKE
  Configuration > Emblems. Draw something, pick **Sample**, press **A** (or click
  "Save Emblem"): the row switches to your saved emblems with the new one framed and the
  help says "Saved to the Emblem Library as emblem-0001.bmp". Check that
  `data\emblem-library\emblem-0001.bmp` exists beside `chexa-pc.exe`. Pick a preset
  (circle), open Sample again, press **S** (Import Emblem): your emblem is there; confirm
  it and the canvas shows it again.
- **Docs updated:** new `docs/mod-features/emblem-library.md`, README index row,
  `docs/mod-features/mouse-emblem-editor.md`, `docs/screens.md` (Emblems row),
  `docs/DESIGN.md` (Emblem Library section), `README.md` what-works line.
- **Known gaps:** no names or in-game delete for saved emblems; 50 files at most (the
  game's limit).

## 2026-12-11: Battle maps: each battle's own land seed; ground height from the cell's triangle

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-2e409k`, `7209682` (not merged)
- **What changed:**
  - Each battle now gets its land generator seed the way the game gives it
    (`CPresetStage::CreateLand`, `FUN_08a35844`): Test Program, the arena and every
    selectable map take a **new random seed each battle**, so the rocks, hills and
    (on built maps) buildings change from one battle to the next, as on PPSSPP. Story
    battles take their stage's fixed seed from the game's table. Before, the port
    always used the map file's seed, which no battle in the game uses.
  - The seed is kept in the battle setup, so Restart and saved replays rebuild the
    same land. Replays saved before this load with the file's seed (the land they were
    recorded on).
  - Ground height is now the plane of the cell's triangle under the point
    (`FUN_08926d04`), not a blend of the cell's four corners. OKEs, shots hitting the
    ground and the rocks use it.
  - Debug viewer: `chexa-pc --map N --land-seed HEX` shows a map with a given seed.
- **Why:** owner asked to make rock and building placement match PPSSPP.
- **Real or guess or not tested:**
  - the seed rule (table `0x08c21854`, modes 1 random / 2 fixed): real (export).
  - the generator itself: real and **checked against the game's memory**: the owner's
    PPSSPP save states of a Desert and a Mass Driver Test Program battle were unpacked;
    with the seed found in them (`0x062AE4DF`, `0x9AF143BD`) the port ends with the
    game's exact random generator state, all 20 desert rocks and the Mass Driver pieces
    stand on the game's squares, and the 20 rock heights agree to 0.001 (they were up
    to about 0.4 off with the old height blend).
  - the random seed itself: the game draws it from its own system random numbers
    (`FUN_08b0474c`), the port from `SDL_rand_bits()`; both differ every battle, so a
    port battle and a PPSSPP battle won't show the same layout (by design of the game).
  - "Select Randomly"'s map choice is still the port's (from the stages you own); the
    game picks from its own list (`FUN_08a35a24`). Not changed.
  - cloud tested: new tests `desert_seed`, `built_seed`; a cloud Test Program battle on
    Desert logs `land seed 0x1F4F26AD (random)` and builds that land; full ctest only
    the usual disc-file failures (io_disc, story_steps, music_decode, movie_skip).
    **Not tested on Windows.**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle Mode
  > Test Program > Map: Desert > Start Test. Note where the rocks are, End Battle and
  start again: the rocks should be somewhere else (as on PPSSPP). Restart from the
  battle menu should keep the same rocks. In the log: `[battle-menu] stage 6: land
  seed 0x........ (random)`. Cloud: `ctest -R "seed|desert|built"`.
- **Docs updated:** `docs/battle.md` ("Terrain": checked against the game, new "The
  battle's seed" and "Ground height", "Built maps' pieces", "Scenery (rocks)"),
  `README.md`.
- **Known gaps:** rocks and buildings are still not obstacles; distant mountains
  height not looked at; the table's last column (a header word, 1 on stages 3 and 17)
  is not used by the port (what it does is not traced).

## 2026-12-11: Chip grid: drag the mini-map's view frame, drop a chip onto a RETURN

- **Date:** 2026-12-11
- **Branch and commit:** `claude/project-thread-114e5g`, `45dbee1` (not merged)
- **What changed:**
  - Mini-map drag (port feature): in Software Setup's grid, press the left button inside
    the mini-map's white frame and drag to scroll the grid; a press elsewhere on the
    mini-map centres the frame there. The view stays put until the cursor moves or the
    zoom changes, then follows the cursor again. The mini-map was a click blocker
    before; now it is a mouse target in the grid's modes (`minimap_drag`,
    `minimap_map`, `view_range` in `src/game/oke_soft.c`).
  - Dragging a chip with the mouse onto a RETURN now moves it there (the RETURN is
    replaced). Before, a drop onto a RETURN gave the error sound. Drops onto other
    chips are still refused.
- **Why:** owner asked for both (quicker scrolling of big grids; RETURN cells count as
  empty and the Move command already overwrites them).
- **Real or guess or not tested:**
  - frame position from the view: real (same formula as the game's mini-map draw,
    FUN_08a2dab8, already in `draw_minimap`); the drag itself is the port's.
  - drag limits = the views the cursor alone can reach (follow_cursor's scroll box):
    the port's choice.
  - Move overwriting a RETURN: real (`pgchip_clip_paste` writes every chip of the
    block over whatever is there, as the game's Move does); the mouse drop now uses
    the same rule.
  - cloud-tested on a 6 x 6 grid (test save card 1): frame drag at 100 %, click to
    centre, 75 % zoom (x centred, y drags), cursor move returns the view, chip dropped
    onto a RETURN made by moving its chip away. **Not tested** on the 15 x 15 grid
    with sub areas, **not tested** on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, open Software
  Setup > Edit Chips on a big grid. Drag the white frame on the mini-map (top right):
  the grid scrolls with it and stays there after you let go. Click a corner of the
  mini-map: the frame jumps there. Press an arrow key: the view goes back to the
  cursor. Then drag any chip onto a RETURN cell: the chip lands there, the RETURN is
  gone.
- **Docs updated:** new `docs/mod-features/minimap-drag.md`, README index row,
  `docs/mod-features/mouse-chip-grid.md` (RETURN drop, mini-map note).
- **Known gaps:** keyboard / pad can't move the frame; with zoom out a side that fits
  is centred and can't be dragged.

## 2026-12-07: OKEs walk and shoot at the same time (fire scripts on the weapon layer)

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-4p0kvn`, `cf2b032` (not merged)
- **What changed:** the fire scripts (0x2a-0x2e) now play on the weapon animation layer
  added in PR 91, as in the game, instead of replacing the main script. A chip program
  that walks (Move) and fires (Select and Fire, Firing Direction, Shoot Reticle) keeps
  walking while the upper body runs the fire animation and the shots go out. Before,
  each Move cancelled a fire script that hadn't pulled the trigger yet, and each fire
  chip stopped the walk. The weapon layer now runs the full script interpreter (the
  same one as the main layer), and the fire scripts' closing command (0x208 1) holds
  their last pose until the burst is done. Dashes, quick turns, attacks, defense, body
  actions and every flinch/knock-down drop the weapon layer (script type 2). Energy
  each frame charges the main script and the weapon script, so walking and firing
  costs both.
- **Why:** owner asked for it as the follow-up to PR 91 (aim lean).
- **Real or guess or not tested:**
  - script types from table 0x08bd693c, SetScript by type (FUN_0883ed94 ->
    FUN_0884321c / FUN_088433cc), both layers run by FUN_08859390 -> FUN_088597e8,
    0x208 value 1 (FUN_08849248 -> FUN_0883a4d8), fire category on the weapon layer
    (FUN_0884cee8 / FUN_0883eff4), energy (FUN_088410ac), Halt Action 3 dropping a
    launcher's layer (FUN_08844278): real, from the code.
  - "a slot still has shots to go" = the port's firing weapon after its trigger
    pulled (the port has one firing slot, the game checks all six): guess/approximation.
  - fire timing, volleys, gun-raised check and energy costs per script: unchanged
    (battle_fire_rate, battle_launcher, battle_energy pass).
  - battles change: in the arena sweep 1362 of 2450 battles now end by destruction
    (815 before), because OKEs that move and shoot no longer cancel their own shots.
  - cloud-tested: all battle ctests pass, new ctest `battle_walk_fire`; mission 10
    screenshots show the Agrios walking forward with its gun arm up and firing.
    Not tested on Windows; not compared with PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a Test
  Program with a program that moves and fires in the same loop (for example Move
  forward, then Select and Fire, then back to the start). The OKE should keep walking
  while it raises its gun arm and shoots, with the gun pointing at the target (level),
  not at the sky. ctests `battle_walk_fire`, `battle_gun_aim`.
- **Docs updated:** `docs/battle.md` (Poses row, Energy row, Assess Target Movement),
  `docs/DESIGN.md` (How a battle is put together).
- **Gun aiming (added after the owner's PPSSPP shots, 2026-12-07):** the owner saw that
  in PPSSPP the gun never points up while aiming. The aim/fire poses raise the arm but
  leave the gun bone out (FLAG); the game then turns the gun bone at the target with
  `CBattleOke::UpdateTurret` (FUN_088509bc) through COkeMotion's "ext pose", weighted by
  a value that rises while a weapon is readied or firing. Ported: PARTS2 turn limits and
  the TURRET bone are now read, OkeMotion has the ext pose (applied after both layers,
  FUN_08a6b8ac), battle_sim.c `update_turret()` sets it every frame for the readied or
  firing slot's mount bone (pitch then yaw, limits, step rate) and the turret yaw.
  - real, from the code: the weight and its rate, the slot/turret choice, the limits,
    the angle order and the step rule (half above 3 degrees, x0.45 within 30).
  - guess: the origin (mount pivot instead of the slot's +0x30 point), the 30 Hz step
    scaling, the yaw measured after the pitch with the yaw taken out as atan2 of the
    horizontal distance (the float argument Ghidra dropped from FUN_0887f078).
  - cloud-tested: ctest `battle_gun_aim` (the Agrios' barrel within 1.2 degrees of a
    target straight ahead; weights off when put away); mission 10 shot
    `walk-fire/gun-aim-before-after.png` shows the gun level instead of pointing up.
    Not compared with PPSSPP side by side; not tested on Windows.
- **Known gaps:** the game's fire-control state machine (switching weapons mid-fire),
  launchers in slots 5-6 ignored by 0x208 1 in the game (not modelled), a script
  file's own type (cmd 0x210 header; none of the bodies checked use it), the gun
  aiming's launcher/lock-on slot cases.

## 2026-12-07: OKE leans into its aim (weapon animation layer)

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-gyw7yo`, `f2ac2fd` (PR 91, not merged)
- **What changed:** when a chip program readies a weapon with Start Reticle, the OKE now
  plays that weapon's aim pose (script 0x2f + slot) on a second animation layer, the
  "weapon layer". Only the bones the pose doesn't flag move (the torso, arms and gun),
  so the OKE leans and raises its gun while its legs keep standing or walking. Putting
  the weapon away, Halt Action 0 or a knock-down drops the layer. Pose files' `FLAG`
  lines are now read, so poses that leave bones out (the aim poses) no longer move those
  bones on the main layer either.
- **Why:** the owner asked for the last visual piece of the launcher/energy work (PR 87):
  in PPSSPP the OKE visibly leans into its aim, in the port it stood upright.
- **Real or guess or not tested:**
  - weapon layer, script types (table 0x08bd693c), FLAG masks, layer blend and overlay
    (FUN_08a6cd6c, FUN_08a6b784, FUN_08a6bbc4), when the aim script plays and when the
    layer drops (FUN_0884a8d4, FUN_0883b87c, FUN_088434a8): real, from the code.
  - switching to the new weapon's pose as soon as another weapon is readied: guess.
  - fire scripts still on the main layer: port gap, moved in a later PR (owner's choice).
  - fire timing and the gun-raised check are unchanged.
  - cloud-tested (ctest `battle_aim`, all battle tests pass; a mission 10 screenshot
    shows the Agrios raising its gun arm). Not tested on Windows; not compared with a
    PPSSPP shot of the same body.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a Test Program
  with a program that uses Start Reticle (for example your Ferdiad: Start Reticle W2,
  lock-on, fire). Within a few frames of the reticle chip the OKE should lean forward
  and raise its weapon, and stay that way while it stands or walks. ctest `battle_aim`.
- **Docs updated:** `docs/battle.md` (Poses row, Energy row).
- **Known gaps:** fire scripts on the weapon layer (walk and shoot at once), the game's
  fire-control states.

## 2026-12-07: Pull and Drag in Edit Chips (square on the chip grid)

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-1f6k83`, `d155422` (not merged)
- **What changed:** holding square (the port's A key) in Edit Chips now does what the
  game does. On an empty cell it is **Pull**: arrows show which neighbouring chips can be
  pulled into the cell; press a direction to pull that chip in (the chips joined to it
  move along so the program stays connected), press the opposite direction while still
  holding to take it back, release to keep it. On a chip it is **Drag**: arrows show
  where the chip can go, a direction moves it (and the cursor with it). The solver that
  decides which chips move is a new file, `src/game/pgchip_deform.c` (the game's
  CPgChipDeformArea classes). The mouse can do it too: hold the middle button and point.
- **Why:** the owner saw "Pull" on the guide of an empty cell, but the key did nothing.
- **Real or guess or not tested:**
  - mode 0xD, empty cell = Pull, chip/Return = Drag, help strings 0x253-0x257 and
    0x294-0x295: real (FUN_08a7d644, FUN_08a7b1b4, FUN_08a7e048).
  - which directions work and how chips move (kinds 4, 2, 3, 1, 0, push rules, the
    START column following its chip): real, a straight translation of the solver.
  - direction input as a chord of d-pad keys pressed within 5 frames: real (FUN_08b1ed50).
  - press applies at once with an undo step; opposite direction while held takes it
    back: real (FUN_08a2ad48).
  - arrow pictures (sd_cara2/sd_cara3), rects, offsets, quarter-turns, palette flag,
    1/6 s eased slide: real (FUN_08a32bb8, tables 0x08C1E9E0 / 0x08C1F268).
  - arrows drawn over the chips and under the cursor: guess.
  - the chip grid's cursor is now the game's picture `sd_crsl0` (soft picture 6),
    drawn whole at the cell and tinted gray: 1.0, or 0.6 while a direction is done:
    real (CPgChipCursor's draw FUN_08a20bb0, FUN_08a209e8). Before, the port drew a
    square menu frame there; the owner's PPSSPP shots show the rounded lime cursor.
  - rerunning the connection/enabled marks over the whole area after a move: port choice.
  - middle mouse button and pointer direction: port addition (doc updated).
  - cloud-tested (Pull, Drag, take back, mouse). Not compared with PPSSPP; not tested
    on Windows. Compared with the owner's PPSSPP shots (Pull, Drag): arrow pictures,
    places and help lines match.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; ctest
  `chip_deform`. In Software Setup > Edit Chips, put the cursor on an empty cell next to
  a chip, hold A, press the direction its arrow points (away from the chip), release: the chip moves into the
  cell. Hold A on a chip and press an arrow: it moves one cell.
- **Docs updated:** `docs/program-format.md` (Pull and Drag), `docs/screens.md`,
  `docs/DESIGN.md` (Pull and Drag), `docs/mod-features/mouse-chip-grid.md`, `README.md`.
- **Known gaps:** look not checked against PPSSPP. Drag plays the cursor sound when the
  chip moves (real); Pull plays none, as the code reads.

## 2026-12-07: driving view no longer tips to the floor after a far attack

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-p64lja` (not merged)
- **What changed:** the view behind an OKE you drive (the RC view) now turns towards
  your OKE's lock-on target (+0x9f74), as the game's `FUN_0886ffe8` does, instead of
  the enemy your last attack picked (+0x9f78). A far attack without a lock leaves the
  view at its normal tilt.
- **Why:** the owner saw the view pitch down until it only showed the floor after a
  far attack that auto-aimed at a drone in Story mission 1.
- **Real or guess or not tested:**
  - the RC view reads +0x9f74 (`FUN_0883d540`), the menu camera modes +0x9f78
    (`FUN_0883d550`): real (read in the export for `FUN_0886ffe8`, `FUN_0886c178`,
    `FUN_08871c98`, `FUN_0886b410`, `FUN_088739f0`).
  - the turn itself (pitch at the target from the eye, ±60°, 3.6/s, added to the
    body's tilt): real, checked against the machine code at 0x08870a50-0x08870c40;
    the port already matched it.
  - the point it turns to: the port uses bone 0's height; the game uses the body
    matrix (`FUN_0883ff14`, bone +0x9700): a close stand-in.
  - cloud run of `--mission 0` (triangle, square, circle, cross pressed): the view
    stays level after the attack; before the fix it tipped down. Not tested on
    Windows, not compared with PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; ctest
  `battle_camera`. In Story mission 1, do a far attack at a drone: the view should stay
  behind your OKE at its normal tilt.
- **Docs updated:** `docs/battle.md` (Battle camera modes, the RC view).
- **Known gaps:** in the same run, the OKE's attack still carries it into the drone,
  so the two models overlap (not looked into here).
## 2026-12-07: Story Mode's Mission screen (the briefing's windows)

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-rk50l7` (not merged)
- **What changed:** Battle > Mission in Story Mode now opens the game's mission screen
  (`CBattleMissionMngr`) instead of playing the briefing over Battle's menu and going
  straight to the team list. The screen has the title "Mission", a menu with Select
  Team and Start Mission, the chosen team's card, the mission info window (MISSIONnn,
  the mission's name, Conditions, Enemy Info, Map), the rules window when a lesson
  bans parts, and the stage's pictures as a slide show. The briefing script plays
  over it, so Chi-Ling's / Partita's highlight boxes now frame real windows. Select
  Team opens the team cards and comes back; Start Mission asks "Start mission?" and
  Yes starts the battle.
- **Why:** the owner's report: "What happened to the mission briefing screen during
  story mode?!" (the orange highlight box pointed at an empty spot). The port never
  had this screen; nothing recent broke it.
- **Real or guess or not tested:**
  - window positions, sizes, rows, strings, parts, the menu words (0x35 + 0xD / 0xE)
    and the flow between modes: real (from `FUN_0881d210`, `FUN_0881cb44`,
    `FUN_08962300`..`FUN_08962c80`, `FUN_089630b8`..`FUN_08963e3c`,
    `FUN_089643ac`..`FUN_08964ef0`, and the start-up code at `0x089650b0` that fills
    the stage picture table).
  - the team: the save's mission team word (+0x40C04, FUN_0889ce20), which Select
    Team sets (FUN_088847f8) and the lessons' op 0x2C sets to 0: real. So on the
    lessons' missions, where the save's menu words hide Select Team, Start Mission
    fights with that team (fixed after the owner's Windows test: three saves showed
    only Start Mission, and the port had no team for it).
  - "You don't have a team selected." (0x2F) with no team and "...your team is not set
    up yet" (0x1C) with an empty team: guesses at where the game shows them.
  - the team rule checks (strings 0x1C-0x26) aren't ported; the lesson input lock
    isn't enforced (as before).
  - checked in a cloud run (software renderer) on mission 39 (story step 48): the
    briefing over the screen, Select Team, Start Mission, Yes, the battle starts.
    Rules window checked on lesson records 18, 25 and 30 with a temporary switch.
    **Not compared with PPSSPP; not tested on Windows.**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`. In Story Mode
  choose Battle > Mission. The briefing plays over the mission screen: the info window
  sits bottom right, the stage pictures fade in turn on the left, the team card top
  right. After the script: Select Team, pick your team, then Start Mission, Yes.
  ctest `mission_screen` (CHEXA_DISC set) checks the same route.
- **Docs updated:** `docs/screens.md` (new "Mission (Story Mode)" row),
  `docs/story.md` (Missions).
- **Known gaps:** the windows' slide-in animations; the rules checks on Start
  Mission; the look isn't checked against a PPSSPP screenshot yet.

## 2026-12-07: A readied weapon's aiming pose costs energy

- **Date:** 2026-12-07
- **Branch:** `claude/project-thread-kemcsv` (PR 87)
- **What changed:** while Start Reticle has a weapon out, the game holds that weapon's aiming pose (script 0x2f + slot) in the weapon layer, and that script costs 0.1 energy a frame like any other (`FUN_0883b87c` → `FUN_0883ae20` → `FUN_088433cc`, table `0x08bd1870`). The port now counts it in `energy_frame` when no fire script plays. It still doesn't play the pose itself (the OKE doesn't lean into its aim).
- **Why:** the owner's PPSSPP runs: a Moonlight with a weapon readied drained ~3.3 energy a second standing still, ~0.25 with nothing readied. The port spent 0.27 in both cases.
- **Test:** `ctest -R battle_energy` (new "weapon readied" line, about 11x idle). All 26 battle tests pass.
- **Not done:** playing the 0x2f-0x33 pose scripts; walking while readied looks a little dearer in the port than in PPSSPP (within the screenshot error).

## 2026-12-07: Launcher volleys, the gun-raised check and battle energy

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-kemcsv` `e298a1c` (not merged)
- **What changed:**
  - Launchers (Napalm Rain, Cluster Hammer, Lightning Stunner) fire volleys: each
    trigger loads up to 4 rounds into the launcher slot and fires them in the same
    frame; the launcher script loops until the rounds asked for are gone.
  - Guns shoot only once the gun is fully raised (fire setting 1, launchers and the
    burst scripts 0x27-0x29 are exempt); Firing Direction waits 0.2 s more.
  - The fire setting's frames are added to the weapon scripts' modifier-1 poses
    (+2 / 0 / +8 frames for settings 0 / 1 / 2).
  - Energy is spent: by the scripts playing (per-script table), by every push and turn,
    by railgun rounds and by running options; Extra Energy Tank and Regeneration Armor
    give it back. At 0 an OKE drops to its idle script every frame and can't move or
    shoot; when every OKE standing is at 0 the battle ends and is judged. The ENER bar,
    Judge Status energy and counter 0x18 show the real value; the load weight uses the
    energy left.
  - New tests `battle_launcher`, `battle_energy`; `battle_teams` accepts the
    out-of-energy end.
- **Why:** the owner asked for the two gaps left after PR 84.
- **Real or guess or not tested:**
  - volley slot, `0x20b` count, `0x209` loop, fire check, energy costs, recharge, zero
    energy and the battle end: real (export: `FUN_08848a68`, `FUN_0883a448`,
    `FUN_0884114c`, `FUN_088414b8`, `FUN_088410ac`, `FUN_08851d30`, `FUN_0884fa9c`,
    `FUN_0881ed9c`), numbers read from the EBOOT.
  - Firing Direction's settle time is a stand-in (always 0.2 s: the port has no turret
    angle). The chip program keeps running at 0 energy: not checked in the game.
  - Launcher shells still fly flat (no gravity / lob).
  - Cloud: in the team battles energy fell about 3-35 a second; one
    (team 69 vs 94) now ends at 116 s with every OKE out of energy.
  - Windows and PPSSPP side by side: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then any battle:
  the ENER bar (under HEAT) should shrink while OKEs move and fire.
  In WSL:
  `ctest --test-dir build/pc-m32 -R "battle_launcher|battle_energy|battle_teams"`.
- **Docs updated:** `docs/battle.md` (Launcher volleys and the fire check, Energy, the
  counter and status rows), `docs/DESIGN.md` (plan), `README.md`.
- **Known gaps:** heat from running options, the end fade, the burst scripts
  0x27-0x29, launcher shell gravity.

## 2026-12-07: Installed Data left out of the System Menu

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-k1tp3f` (PR 85, not merged)
- **What changed:** the System Menu no longer shows Installed Data (item id 7), like
  Backlight. New page `docs/mod-features/no-installed-data-item.md`.
- **Why:** the owner's choice (decision card): the PSP item installs the game's data to
  the memory stick, which means nothing on a PC.
- **Real or guess or not tested:** id 7 = Installed Data: real (the only System Menu id
  the port had no case for besides Backlight, and the owner's screenshot shows it
  between Sound Levels and Title Screen); hidden in the menu: not tested in a run.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; Story Mode hub >
  System Menu: Save Game, Load Game, Sound Levels, Title Screen.
- **Docs updated:** `docs/mod-features/no-installed-data-item.md`, its README index.
- **Known gaps:** none.

## 2026-12-07: Prompts follow the English game's ○ / × swap; lesson and dialogue mouse

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-k1tp3f` (PR 85, not merged)
- **What changed:** the owner's Windows test showed "X Paste" on the card copy, but X
  cancels. The English game swaps circle and cross for menu presses (`FUN_08b0e160`
  turns a 0x2000 query into 0x4000 and back), so its guides and text call the confirm
  button × and back ○, while the code (and the port, with Z on circle) confirms with
  circle. Menu prompts now swap them: a guide's × and "press the × button" show the
  circle key (Z, left click), ○ the cross key (X, right click). Held buttons ("keep the
  × button held down") and battle buttons ("press ○ to fire", Assign Button, Notes tags,
  battle hints) are not swapped. Also the mouse: a left click goes to the next page of
  the lesson / story dialogue, lesson cards can be pointed at and clicked, and Stop
  Lesson can be clicked.
- **Why:** the owner's test (Paste prompt wrong; lesson and dialogue not clickable).
- **Real or guess or not tested:**
  - the swap: real (`FUN_08b0e160` in the Ghidra export; every English lesson line
    says × to confirm and ○ to go back; held checks and the chips read the buttons as
    they are);
  - the sentence test for battle / held words: guess (checked on all lesson lines with
    ○ / ×);
  - dialogue click and lesson card click: real (cloud run: clicks advanced
    tutorial01a / 01b and started lesson 2); Stop Lesson click: not tested;
  - Windows: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; Select OKE Card,
  S (copy), the guide shows `Z` + left mouse `Paste` and Z pastes; Lesson 1 says
  "press the Z key"; click the dialogue and a lesson card.
- **Docs updated:** `keyboard-mouse-prompts.md`, `mouse-menus.md`.
- **Known gaps:** the title bar hint isn't swapped.

## 2026-12-07: Keyboard and mouse button prompts

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-k1tp3f` (not merged)
- **What changed:** the screens show the PC keys instead of PSP buttons (a port
  feature, on by default). Guide lines get key caps with your first bound key, plus a
  small mouse picture where a click or the wheel does the same. Help text, lesson and
  story dialogue and the Assign Button list swap phrases such as "the ○ button" to
  "the Z key". The lesson guide, Stop Lesson, the chip grid zoom hint, the Notes tags
  and tag keyboard, and `--battle-hints` show keys too. Setting: F1 > Port features >
  **Button prompts** (Keyboard and mouse / Keyboard only / PSP buttons), live;
  `settings.ini` `[port] button_prompts`; `--button-prompts`. New file
  `src/game/key_prompt.c`.
- **Why:** the owner asked for every PSP button prompt to be replaced with keyboard and
  mouse ones.
- **Real or guess or not tested:**
  - guide lines on OKE Configuration, card list, Hardware, Software Setup, Edit Chips,
    OKE Customization, emblems, Notes, Test Program, Matchmaking: real (cloud shots,
    no overlap seen);
  - help text phrases (emblem "Keep the X key held down"), lesson dialogue ("press the
    X key"), lesson guide, Stop Lesson: real (cloud shots);
  - phrase list: real (collected from the EBOOT strings and all 68 `adv/*.chs`);
  - Assign Button list and `--battle-hints`: not tested in a screenshot (unit test of
    the phrase only);
  - Windows: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then open OKE
  Configuration > Select OKE Card (bottom left should read `A Delete  S Copy` in key
  caps), and Lesson 1 (dialogue says "press the X key"). F1 > Port features > Button
  prompts > PSP buttons brings the game's pictures back at once. Unit test:
  `build/pc-m32/chexa-key-guide-test -v`.
- **Docs updated:** `docs/mod-features/keyboard-mouse-prompts.md` (new), its README
  index, `settings-overlay.md`, `docs/controls.md`, `docs/DESIGN.md`, `README.md`.
- **Known gaps:** lesson pictures with buttons drawn in them stay PSP; only the first
  bound key is shown; the Notes keyboard's D-pad key keeps its picture.

## 2026-12-07: bullets fly straight over hills and hit the ground (railgun shock wave)

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-uhzdiu` (not merged)
- **What changed:** a bullet's height is now its height in the world. Before, the port
  kept "height over the ground under the bullet", so over hills every shot rose and
  dipped with the ground on its way to the enemy. Now it flies in a straight line
  (CBattleBulletManager FUN_088125e0), and a bullet that goes below the ground ends
  there with its bullet row's ground effect and sound (FUN_0881086c). For the railgun
  (60 / 80 mm Pellet, bullets 18-19) that is `ef_skw01`, a shock wave ring flat on the
  ground, and sound 50. The sim gets the terrain's height through a new
  `Battle.ground` callback (battle.c).
- **Why:** the owner saw bullets follow the map's contours in the port but not in
  PPSSPP, and saw railgun effects in PPSSPP that the port never showed.
- **Real or guess or not tested:**
  - straight 3D flight, the 500-unit limit on height too: real (FUN_088125e0).
  - ground hit effect `+0x10` and sound `+0x18`: real (FUN_0881086c, table 0x08bca59c).
  - ground test by the terrain's height at half-unit steps instead of the map's
    triangles (FUN_08813fa4 kind 3): a close stand-in.
  - the muzzle's world height uses the ground under the OKE's centre (where the model
    stands): port choice.
  - the railgun's muzzle ring (`ef_snc00`), hit effect (`ef_drg00`), firing sound 0x22
    and hit sound 42 were already played since PR 70; checked again in a cloud battle
    (sounds started, effects drawn). Not compared with PPSSPP; not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; ctest
  `battle_ground_shots` (CHEXA_DISC set). In a battle on a hilly map (Battle Mission
  39-49 in Story, or Battle Mode maps with hills), shots should cross hills in straight
  lines, and misses that reach the ground should leave a hit effect there; a railgun
  miss leaves a flat ring spreading on the ground.
- **Docs updated:** `docs/battle.md` (Bullets and missiles, Effects, Hits, Battle
  sounds, Missing).
- **Known gaps:** which OKE a shot hits is still tested in the field plane (a shot can
  still hit an OKE it would fly over); grenade gravity (`+0x30`) isn't simulated;
  obstacle hits (FUN_0881074c) aren't; replays recorded before this change can play
  out differently, since shots that hit the ground now end early.
## 2026-12-07: Time between a weapon's shots

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-iwio22` `7d1a48a` (not merged)
- **What changed:** each weapon slot waits its weapon's real time between shots, which
  is the weapon's frames (4 for machine guns up to 19 for the biggest guns) × the
  body's rate × option 8 × the fire chip's setting. The wait carries across fire
  chips. Before, every weapon fired every 0.1 s, and each new fire chip reset the wait.
  New test `battle_fire_rate`.
- **Why:** the owner saw their OKE shoot much faster in the port than in PPSSPP.
- **Real or guess or not tested:**
  - the wait and its parts (`FUN_0883a3e8`, `FUN_0883a448`, `FUN_0884299c`,
    `FUN_088426c0`, `FUN_08842760`, tables `0x08bd5a34`, `0x08bd1800`, body `+0x2c`):
    real (export), the numbers are read from the EBOOT.
  - in 30 arena fights no weapon fired faster than its wait (65 weapons): real, cloud
    test; with the old 0.1 s the test fails.
  - Windows / PPSSPP side by side: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle:
  guns should fire at their own pace (a 12-frame gun about every 0.4 s), not all every
  0.1 s. In WSL:
  `ctest --test-dir build/pc-m32 -R battle_fire_rate`.
- **Docs updated:** `docs/battle.md` (Time between shots; the old "a burst fires
  every 0.1 s" removed).
- **Known gaps:** launcher multi-round volleys, the 0x20b count, and the gun-raised
  check (`FUN_0884114c`) aren't modelled.

## 2026-12-07: OKE move speed (move brake and load percent)

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-iwio22` `0298688` (not merged)
- **What changed:** motion scripts now run the game's command 0x206, an extra brake
  that every move script uses next to its pushes, and every command with modifier 0 is
  scaled by the OKE's load percent (weight against payload, options, low HP), as
  `CBattleOkeScript::Update` does. Bad Dream driven forward now tops out near 105 km/h
  instead of 376-444 km/h. Heavier OKEs move, turn and play attack / weapon scripts
  more slowly, lighter ones faster. New test `battle_tank_speed`.
- **Why:** the owner's battle with Bad Dream (body 20, a tank): the RC camera looked far
  too close going backward and too far going forward. The camera matched the game; the
  tank ran at 376 km/h where PPSSPP showed 110-114, and the camera's look-at point lags
  a fast OKE.
- **Real or guess or not tested:**
  - 0x206 brake (`FUN_088491fc`: `+0xb67c` / `+0xb680`, used in `FUN_0884df08`): real
    (export and machine code).
  - load percent (`FUN_0884fa9c`, `FUN_088415a0`, `FUN_088416dc`) and the scaling
    (`FUN_08858c8c` / `d44` / `ddc`): real; energy weight uses the card's energy because
    the port doesn't use energy up in battle (approximation).
  - 105 km/h for the lesson Agrios card with Bad Dream's body (load 75%): real, cloud
    test. The owner's own Bad Dream: not tested.
  - RC camera code against `FUN_0886fbf4` / `FUN_0886ffe8`: checked, unchanged.
  - Fire rate: only the script part changes (heavier = slower weapon scripts); the
    gun's own shot spacing (`BURST_GAP`) is still a stand-in, not checked.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle
  driving Bad Dream: forward should read about 100-120 KM on the speed readout, and
  the camera should stay about as close as standing still. In WSL:
  `ctest --preset m32 -R battle_tank_speed` (needs the disc at /mnt/c/psp/chexa).
- **Docs updated:** `docs/battle.md` (Walking and turning, Movement modifiers, Move
  brake).
- **Known gaps:** energy isn't spent in battle; modifiers 1-3 left out; gun shot
  spacing is a stand-in.
## 2026-12-07: Test Program Damage Settings and Conditions

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-wi7r0o` (not merged)
- **What changed:** Battle > Test Program's **Damage Settings** and **Conditions** items
  open their screens instead of logging "isn't ported". Damage Settings is the game's
  `CDamageSettingWnd` (Knock Down, Weapon Dam., Armor Dam., Obst. Dam., each On / Off;
  up / down, left / right, circle keeps, cross drops; mouse clicks On / Off). Conditions
  is a 4-row popup (Durability Left %, Remaining OKEs, OKEs & Durability, Defeat
  Leader). Both are saved in the save's `CBattleParam` (+0x18 and +0). The test battle
  uses them: Knock Down off = no knock-downs; Weapon / Armor Dam. off = those parts keep
  their HP (weapons can't be lost / armour doesn't wear); the condition picks the winner
  at time out, and Defeat Leader ends the battle when a leader falls. The window's code
  moved out of `matchmake.c` into `src/game/damage_wnd.c`, shared by both screens.
  `BattleSetup` gained `condition` and `damage_off[4]`; replays saved before this still
  load (with the default rules).
- **Why:** the owner's screenshot showed both items weren't ported.
- **Real or guess or not tested:**
  - screens, positions, strings, input: real (`FUN_08827c98`, `FUN_088b53d4` /
    `FUN_088b56a4` / `FUN_088b59cc`, `FUN_08826468`, `FUN_08826554`); checked on cloud shots;
    not yet compared with a PPSSPP shot of the Test Program's copy; not tested on Windows
  - winner by condition, Defeat Leader end: real (`FUN_088689c8`, `FUN_08874ec0`)
  - knock-down / part damage switches: real (`FUN_08851d30`, `FUN_088412b0`); guess: every
    weapon mount counts as a weapon part (the game also checks the weapon is in use)
  - Obst. Dam.: saved and shown, no effect (no breakable obstacles in the port)
  - Arena / missions: still condition 0 and all damage on (their own rules not passed in)
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle >
  Test Program > Damage Settings (turn Knock Down off, circle) and Conditions (pick
  Defeat Leader), Start Test. `ctest -R battle_rules` (no disc needed) and
  `chexa-battle-test --rules -v` (with the disc) check the rules.
- **Docs updated:** `docs/screens.md` (Damage Settings / Conditions row), `docs/battle.md`
  (end of the battle, Damage Settings), README.
- **Known gaps:** the cursor's slide animation; Obst. Dam.; arena / mission conditions.

## 2026-12-07: Chip Grid Library layout fixes

- **Date:** 2026-12-07
- **Branch and commit:** `claude/project-thread-ose29e` (after PR 81, not merged)
- **What changed:** the size badge sits inside the grid box (the box picture's right
  11 columns are its see-through edge, so the badge, name clip, cursor frame and mouse
  area use that narrower width); the note's text starts 15 px in, clear of the
  window's blue left edge; the key guide shows L and R as two separate buttons; the
  darker strip inside the note window's left edge (x + 8 .. x + 24) is filled white
  like the rest of the note (owner's ask; not while editing, the box is yellow then).
- **Why:** the owner's Windows screenshots (badge over the box edge, note text touching
  the edge, L / R buttons overlapping).
- **Real or guess or not tested:** real on a cloud shot (all three); not tested on
  Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, open Software >
  Chip Grid Library.
- **Docs updated:** none (no change to how it is used).
- **Known gaps:** none known.

## 2026-12-06: Chip Grid Library (save and load whole chip programs)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-ose29e` (not merged)
- **What changed:** a new last item in Software Setup, **Chip Grid Library** (a port
  feature, not in the game). It saves the OKE's whole program (main, both subs, starts,
  counter names) under a name with a note of any length, one text file per grid in
  `data/chip-library/`, and loads a saved grid into any OKE. Size tabs All / 16c / 36c /
  100c / 323c with coloured badges; compact boxes (number, name, badge) on the left, the
  note on the right, the details (capacity, fits / too big, date, source OKE, chip
  counts by kind in the chips' colours, total) in the help window. Saving always opens
  the note. TRIANGLE: Rename, Edit Note, Overwrite, Delete. Loading uses Copy from
  Card's rule (`pgchip_copy_software`) and can be undone. New multi-line typing mode in
  the platform layer (`psp_text_multiline`: Ctrl+Enter, Delete, Home / End, Page Up /
  Down, multi-line paste). New files `src/game/chiplib.c`, `chiplib_screen.c`, test
  `tests/chiplib_test.c`.
- **Why:** the owner asked for a library of chip grids to apply to any OKE (design #2
  with tabs chosen by the owner).
- **Real or guess or not tested:**
  - Real (cloud runs with the owner's disc, test save): save with a typed name and a
    multi-line note, the note editor by keyboard and by pad (CIRCLE keyboard, TRIANGLE
    new line, SQUARE delete), tabs by L / R and by click, hover selects, wheel scrolls a
    long note, load of a 16c grid into a 36c OKE and of a 323c grid into it (cut, as
    warned), Undo afterwards restores the old program (screenshots compared), Rename,
    Delete with its question.
  - Real: chip kinds come from the game's table (`pgchip_kind`): 0 Process, 1
    Conditional Branch, 2 Action Order, 3 Direction Order (checked by logging every
    chip's kind and name).
  - Unit test `chip_library` passes (file round trip with LF and CRLF, numbering,
    delete, load, note wrapping).
  - Not tested: Windows (the full Windows build couldn't download FFmpeg in the cloud;
    the changed files compile with the MinGW compiler); the 11-item menu (Story Mode
    with Example Solution shown) where the buttons go 18 px apart.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then OKE
  Configuration > a card > Software > Chip Grid Library. Press SQUARE, type a name,
  Enter, type a note, Ctrl+Enter. The grid shows with its number, name and badge; its
  note on the right and details at the bottom. Choose it on another OKE and press
  CIRCLE, Yes: the program is loaded. `ctest -R chip_library` for the unit test.
- **Docs updated:** `docs/mod-features/chip-grid-library.md` (new),
  `docs/mod-features/README.md`, `docs/mod-features/keyboard-typing.md`,
  `docs/DESIGN.md` ("The Chip Grid Library"), `README.md`.
- **Known gaps:** clicking in the note doesn't move its cursor; list shows 5 grids at a
  time; no sorting other than by number; no import of a grid file from elsewhere other
  than copying it into the folder.

## 2026-12-06: the mouse in the replay folders and Matchmaking

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc` (after PR 79, not merged)
- **What changed:** Select Replay Folder: a click on a folder turns the wheel one step
  at a time until it is at the front, a click on the front folder opens it.
  Matchmaking: Select Match Card (point / click), Select Team (point; click = enter /
  unregister), Match Time arrows, Damage Settings rows and On / Off, Select Map
  (click to move, click the cursor's picture to mark).
- **Why:** the owner asked for the two gaps left after PR 79.
- **Real or guess or not tested:**
  - Real (cloud runs, test save with made-up replay folders and files): New File
    turned to the front by a click, its Create question answered No by a click,
    Folder 2 opened by a click, the file list's rows hovered; Match Card 2 picked, Team
    01 entered by a click, Armor Dam. set Off, Match Time raised and lowered by its
    arrows, a map moved to and marked.
  - Not tested: Windows; the off-map time window by mouse (same code as Match Time).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; steps in the PR.
- **Docs updated:** `docs/mod-features/mouse-menus.md`.
- **Known gaps:** View Match Chart's league cursor (the league table isn't ported).

## 2026-12-06: the mouse in the remaining screens

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc` (PR 79, merged 2026-12-06)
- **What changed:** point and click in the screens the owner listed: Select Map
  (click a picture, click again to choose), Select Opponent, Select Team (Battle Arena,
  Team Formation, Test Program), Hardware parts lists, the Energy / Output gauge,
  Privacy Level, Notes (cells, template list, symbol keyboard), Paint Pattern and
  Polish, Snapshot (left drag turns, right drag moves, wheel zooms), Sound Levels (rows
  and bars), Customize Music (lists; tracks tick on click), Replay Data files and their
  questions. `mouse.c`: `mouse_target_all`, `mouse_wheel`.
- **Why:** the owner's screenshots of every screen where the mouse did nothing.
- **Real or guess or not tested:**
  - Real (cloud runs, test save): Select Map picked Wasteland by two clicks; Select
    Opponent hover + click; Select Team (Battle Arena, Team Formation) hover + click;
    Weapon 1 list hover, click opened Ammo Amount; Notes cell click then edit, symbol
    keyboard key typed; Paint Pattern 3 and Polish 4 set by click; Snapshot turned,
    moved and zoomed; SE level set by a drag on its bar; Customize Music list opened and
    a track ticked by click.
  - Not tested: Windows; the Replay Data list (the test save has no replays); the
    Energy / Output gauge and Privacy Level by mouse; Notes' template list by mouse.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; steps in the PR.
- **Docs updated:** `docs/mod-features/mouse-menus.md`, `docs/DESIGN.md`, `docs/controls.md`.
- **Known gaps:** replay folders' turning row; Matchmaking's own lists; marking notes
  still needs triangle.

## 2026-12-06: the mouse in the emblem editor

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc` (PR 78, merged 2026-12-06)
- **What changed:** in the emblem editor the pointer over the canvas is the cursor;
  the left button held draws (Pencil), the right held erases; Line / Rectangle / Oval
  by drag or two clicks, Paint by click; the tool column (also switching tools while
  drawing), palette swatches, Select Area dragged out, the lifted range dragged and
  clicked down, the Move / Copy / Delete column, the samples strip and its arrows,
  placement buttons; the colour window (emblem palette and Customization) takes
  pointing at rows and click / hold on its bars. `mouse.c`: `mouse_target_ex`,
  `mouse_held`. `chexa-pc --rdrag`.
- **Why:** the owner asked for the mouse in emblem making (plan step 4).
- **Real or guess or not tested:**
  - Real (cloud runs, test save, card 1): a pencil stroke and a right-button erase
    stroke drawn; a rectangle dragged out (preview while dragging) and drawn; Paint
    clicked; a sample picked by pointing and clicking; Select Area dragged, Copy
    clicked, the copy dragged and clicked down; R set to 50 by a click and G to 89 by a
    drag in the palette window; placement 1 switched on by a click.
  - Not tested: Windows; the user's own pictures strip; Customization's colour window
    by mouse (same code); Undo after mouse strokes (uses the game's snapshot).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; steps in the PR.
- **Docs updated:** `docs/mod-features/mouse-emblem-editor.md` (new), mod-features
  README, `mouse-menus.md`, `docs/controls.md`, `docs/DESIGN.md`, `README.md`.
- **Known gaps:** Select Area still starts with triangle; flip / turn not on the mouse.

## 2026-12-06: chip grid mouse fixes from the owner's Windows test

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc` (PR 77, not merged)
- **What changed:**
  - Change Counter Name: the keyboard opened on "CNT-A" (5 of 5 characters, with a
    '-' that the A-Z / 0-9 check refuses), so every OK failed. It now opens empty when
    the name can't pass the check, and typed lower-case letters count as capitals.
  - Select Area: press on a cell, drag out the area, let go for the menu.
  - Shift + wheel and a sideways wheel / touchpad swipe press left / right.
  - A dragged chip follows the pointer (its cell pale, the target framed). The grid
    holds still while the left button is down on it, and a press that doesn't move
    the pointer more than 3 pixels is a click: a click near the edge used to scroll the
    grid under the pointer and drop the chip on another cell.
- **Why:** the owner's Windows test of PR 77.
- **Real or guess or not tested:**
  - Real (cloud runs): counter A renamed by typing "ab" + Enter ("AB" shown); Select
    Area dragged from (0, 0) to (1, 1) opened the menu with the 2 x 2 area framed; a chip
    dragged right showed under the pointer and moved. ctest `mouse_input`: sideways and
    Shift + wheel.
  - Guess: where the game's own counter name keyboard starts (not traced).
  - Not tested: Windows; a real tilting wheel / touchpad.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; steps in the thread.
- **Docs updated:** `docs/mod-features/mouse-chip-grid.md`, `mouse-menus.md`.
- **Known gaps:** as before (dials, Ctrl + wheel, mini-map); the grid can't be dragged to scroll.

## 2026-12-06: the mouse in the chip grid (Software Setup)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc` (PR 3 of the keyboard-and-mouse plan, not merged)
- **What changed:**
  - Grid cells take clicks: click to move the cursor, click the cursor's cell for circle
    (picker / settings / exits), drag a chip to move it (refused onto a chip). The exit
    step, Select Individually / Area, paste and Move Start Location take clicks too.
  - The chip picker (chips and tabs), the chip settings menu, value lists (Assign
    Button's checklist: click ticks), Copy from Card's list, counters and macro lists
    take point and click. The title band, key guide / help and mini-map block clicks.
  - `mouse.c`: `mouse_take`, `mouse_confirm`, `mouse_dragging`, `mouse_release` (a
    click quicker than a frame is a release in place); up to 1024 targets.
  - `chexa-pc --drag N X Y M X2 Y2` for scripted drags.
- **Why:** the owner asked for the mouse "especially" in chip grid software configuration.
- **Real or guess or not tested:**
  - Real (cloud runs, test save, Edit Chips): click moved the cursor; dragging the
    second chip one cell right moved it (log "chip dragged from 0 (1, 0) to 0 (2, 0)");
    a click on the cursor's chip opened Start Reticle's menu; clicking Weapon Number
    opened its list, clicking Weapon 1 closed it, clicking Confirm went to the exits,
    clicking the cell to the right pointed the arrow there, clicking the chip finished.
    Two clicks on a blank cell opened the picker; a tab click changed the page; pointing
    moved the picker's cursor. ctest `mouse_input` covers take / release / drag.
  - Not tested: Windows; the card / counter / macro lists, Move Start Location,
    paste and Select Area by mouse (same code path as the tested ones); zoom levels.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; steps in the PR.
- **Docs updated:** `docs/mod-features/mouse-chip-grid.md` (new), mod-features README,
  `mouse-menus.md`, `docs/controls.md`, `docs/DESIGN.md`, `README.md`.
- **Known gaps:** number dial arrows, Specify Range / direction / elevation dragging,
  Ctrl + wheel zoom, mini-map clicks.

## 2026-12-06: the mouse in Register Member (Select OKE to Test, Team Formation)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc` (PR 76, not merged)
- **What changed:** `src/game/team_members.c` registers the three OKE slots (point moves
  the cursor, click picks a card for the slot) and, while changing the formation, the
  nine squares of the 3 x 3 grid (point moves the OKE, click places it).
- **Why:** the owner's second Windows test: nothing on Select OKE to Test could be clicked.
- **Real or guess or not tested:**
  - Real (cloud run, Test Program route): pointing at Second OKE moved the cursor; a
    click on Third OKE opened the card grid; a click on card 4 registered it in slot 3;
    triangle then a click on the bottom right square moved it from spot 4 to spot 8.
  - Not tested: Windows; Team Formation's copy of the screen (same code).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; steps in PR 76.
- **Docs updated:** `docs/mod-features/mouse-menus.md`.
- **Known gaps:** the chip grid (PR 3); Select Team and other lists still wheel only.

## 2026-12-06: mouse fixes from the owner's Windows test, and the battle's Time Display

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc` (PR 76, not merged)
- **What changed:**
  - The pointer now hides: Dear ImGui's backend showed the system pointer again every
    frame while the F1 frame rate counter was on (`ImGui_ImplSDL3_UpdateMouseCursor`);
    the overlay now sets `ImGuiConfigFlags_NoMouseCursorChange` while the menu is closed.
  - A left click on a screen with no clickable items no longer presses circle (on the
    chip grid it opened the menu of the chip under the cursor).
  - The save lists and the OKE card grid take point and click.
  - Battle menu → Time Display → Elapsed Time now shows the time gone. This was never
    ported (the mouse did change the setting; the pad's change had no effect either):
    the game's FUN_08915a50 picks FUN_0885fc00 (left) or FUN_0885fc20 (limit x 10 - left
    x 10) by window 0's display setting (+0xD0, filled by FUN_08916cb8).
- **Why:** the owner's Windows test of PR 76: saves and cards not clickable, Elapsed Time
  did nothing, the pointer never hid, a click on the chip grid opened a chip's menu.
- **Real or guess or not tested:**
  - Real (cloud run): a click on TESTDATA in Continue's list loaded it; pointing at card 2
    moved the cursor, a click on card 4 edited card 4; Elapsed Time showed 4.2 s counting
    up after closing the menu. ctest `mouse_input` updated (no-target click does nothing).
  - Real (read in imgui_impl_sdl3.cpp): the backend skips the cursor when that flag is set.
  - Not tested: the pointer hiding on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; steps in PR 76.
- **Docs updated:** `docs/mod-features/mouse-menus.md`.
- **Known gaps:** chip grid and its menus (PR 3), parts lists and other lists.

## 2026-12-06: the mouse in menus

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc`, `cb8207a` (not merged)
- **What changed:** the mouse works in menus. Pointing at an item moves the cursor
  there; a left click picks it (as circle); a right click is cross everywhere; the wheel
  presses up / down. Covered: every `UiMenu` column (the game's CTopMenuWnd, incl. the
  top menus), the title menus, popup lists, Yes / No / OK questions, the text keyboard's
  letters, and the battle menu (rows and their choices). On a screen with nothing to
  click, a left click is circle. The system pointer hides after 3 s still or when a key
  or pad button is pressed. The F1 settings menu keeps the mouse to itself while open.
  New `--mouse`, `--click`, `--wheel` options for scripted runs.
- **Why:** the owner asked for the mouse in menu navigation (PR 2 of the plan in
  `docs/DESIGN.md`).
- **Real or guess or not tested:**
  - Real (cloud runs, owner's disc, test save): OKE Configuration hover moved the cursor
    to Name OKE, a click opened the keyboard, a click on "O" moved its cursor, right click
    cancelled it, two wheel notches moved down two items; Test Program's Enemy / Friend
    popup: hover and click opened Friend; Select OKE Card's "Delete this design?": hover
    on Yes, click No kept the card; "Start battle?" Yes by click started the battle; the
    battle menu: hover moved to Time Display, a click on Elapsed Time chose it, a click on
    Restart asked, right click answered No. Shots:
    `/mnt/project-files/keyboard-mouse/pr2-mouse-menus.png`.
  - Real: ctest `mouse_input` (window to PSP pixels in a 2x window, hover, click then
    circle on the next frame only, click outside, no-target click, right click, wheel,
    settings menu open).
  - Not tested: a real mouse on Windows, the pointer hiding, fullscreen / stretched
    aspect mapping (the code scales by the aspect's width; untested), a touchpad.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; see
  `docs/mod-features/mouse-menus.md`.
- **Docs updated:** `docs/mod-features/mouse-menus.md` (new), the mod-features README,
  `docs/controls.md`, `docs/DESIGN.md`, `README.md`.
- **Known gaps:** card grids, parts lists, Select Map / Team / Opponent, save and replay
  lists, the chip grid and the emblem editor take only the wheel and right click so far.

## 2026-12-06: typing names on the PC keyboard

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-jblqoc`, `ca5816d` (not merged)
- **What changed:** wherever the game asks for text (player name, Name OKE, notes and
  template names, macro and counter names, save names, team names, Matchmaking card
  names), the port's text keyboard now also takes text typed on the PC keyboard:
  letters, digits, space and punctuation type; Backspace deletes; Enter is OK; Escape
  cancels (it no longer quits while the keyboard is open); Ctrl+V pastes one line. The
  arrow keys still move the letter grid's cursor and the gamepad works as before. The
  keyboard window shows a second hint line with these keys, and triangle is written out
  (the font drew the old `/\` as `/¥`). New `--type N TEXT` for scripted runs.
- **Why:** the owner asked for full keyboard typing in every text input (first of the
  keyboard-and-mouse PRs, plan in `docs/DESIGN.md`).
- **Real or guess or not tested:**
  - Real (cloud run, owner's disc, test save): Name OKE, `--type` cleared "Simulation 1",
    typed "My Tank #1 zz" (stopped at 12 characters), two Backspaces, Enter: the card is
    named "My Tank #1". Escape cancelled without quitting.
  - Real: ctest `keyboard_typing` drives the real event pump with pushed SDL events
    (text, Z, Down, Backspace, Enter, keypad Enter, Escape, F1 menu open and closed).
  - Not tested: real key presses on Windows (the cloud can only push events), Ctrl+V,
    an IME, the other text entries in a game run (they all call the same `osk.c`).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start the game,
  OKE Configuration → Name OKE, and type; see `docs/mod-features/keyboard-typing.md`.
- **Docs updated:** `docs/mod-features/keyboard-typing.md` (new),
  `docs/mod-features/README.md`, `docs/mod-features/on-screen-keyboard.md`,
  `docs/mod-features/controls-and-rebinding.md`, `docs/controls.md`, `docs/screens.md`,
  `docs/DESIGN.md` (plan), `README.md`.
- **Known gaps:** ASCII only; no text cursor inside the name; counter names aren't
  limited to A-Z / 0-9 (as before).

## 2026-12-06: Start Test Program uses the OKE in progress (port option)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-s7zklr`, `cc586be` (not merged)
- **What changed:**
  - Software Setup's **Start Test Program** now always puts the OKE being edited (with the
    program as it is on the grid) on the Friend team as Friend 1, on Friend 1's spot, when
    it isn't on the Friend team already. Friends 2 and 3 stay. The enemy team, map, map
    size, barricade, test time, damage settings and conditions still come from Battle >
    Test Program, whose team list is not changed.
  - An empty Friend team no longer stops the test (an enemy is still needed).
  - The question is always the game's "Start Test Program?" (0x187) while the option is
    on, because the OKE in progress is always in the test.
  - New option **F1 > Port features > Start Test Program uses the OKE in progress**,
    `settings.ini` `[port] test_oke_in_progress`, **on by default** (the owner asked for
    it always); off = the game's own behaviour. The first port option whose default isn't
    the game's.
- **Why:** the owner wanted to test the program they are writing without registering the
  OKE in Battle > Test Program first.
- **Real or guess or not tested:**
  - Real (cloud run, owner's disc, test save with Simulation 1 as Enemy 1 and Simulation 2
    as Friend 1): editing Simulation 1, Start Test Program asked "Start Test Program?",
    Yes started "Simulation 1 vs Simulation 1"; the log says the OKE in progress is
    Friend 1. Shots: `/mnt/project-files/software-setup/test-oke-in-progress-*.png`.
  - Real: ctest `settings_file` checks the new key's default and parsing.
  - Not tested: option off in a game run (code path is the old one); an empty Friend team
    in a game run; Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then see
  `docs/mod-features/test-program-oke-in-progress.md`.
- **Docs updated:** `docs/mod-features/test-program-oke-in-progress.md` (new),
  `docs/mod-features/README.md`, `docs/mod-features/settings-overlay.md`,
  `docs/screens.md` (Start Test Program row), `README.md`.
- **Known gaps:** no unit test of the team building itself (it needs the battle menu's
  state); there's no command-line option for it.

## 2026-12-06: internal resolution up to 8x, picture effects, more graphics options

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-pg9mzx`, `336e653` (PR 73, not merged)
- **What changed:**
  - Internal resolution up to **8x** with the GPU renderer (5x-8x added; 6x = 2880 x 1632,
    8x = 3840 x 2176) and anti-aliasing up to **4x**; GPU resolution x anti-aliasing at
    most 16 (7680 x 4352). Software keeps 4x / 8x. One function for both limits
    (`settings_scale`). The menu shows what is really used, the drawing size, a graphics
    memory estimate (orange above 1 GB) and a red note if the card couldn't make the picture.
  - New page **Settings > Picture effects** (GPU): brightness, contrast, gamma, saturation,
    sharpening (contrast-adaptive), FXAA, in one shader pass (`post.frag`) that is skipped
    when all are at their defaults. **Scanlines** (both renderers).
  - Graphics page: **Frame rate corner** for the FPS counter, **Reset all graphics settings**
    (asks first). New `settings.ini` keys: `fps_corner`, `brightness`, `contrast`, `gamma`,
    `saturation`, `sharpen`, `fxaa`, `scanlines`.
- **Why:** the owner asked for at least 6x internal resolution and more graphics settings.
- **Real or guess or not tested:**
  - Real (cloud, lavapipe = Vulkan on the CPU): ctest `gpu_ge_draw_6x` and `_8x` match the
    software GE at that size; `gpu_ge_draw_16x` (8x + 2x AA) matches VRAM inside shapes and
    the averaging; `gpu_present` checks every effect against its formula; `settings_file`
    checks limits, keys and the reset. Game run at 6x + 2x AA in the cloud: title and story
    drawn by the GPU (676 GPU frames, 1 software).
  - Guess: the graphics memory estimate (two shown buffers, not measured); 16x fitting every
    desktop GPU (Vulkan only promises 4096 x 4096; a failure is caught and shown).
  - Not tested: Windows / the RTX 3060 (speed at 6x-8x, the effects' look, scanlines);
    gamepad use of the new sliders.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start the game, F1 >
  Graphics > Internal resolution 6x (then 8x), Show the frame rate on, play a battle; F1 >
  Picture effects, move each slider and see the picture change; Reset buttons.
- **Docs updated:** `docs/DESIGN.md` ("Plan: higher internal resolution and more graphics
  options"), `docs/mod-features/` (internal-resolution, settings-overlay, README, new
  colour-adjustments, sharpening, fxaa, scanlines), `README.md`.
- **Known gaps:** effects don't apply with Software (except scanlines); MSAA, bloom,
  texture upscaling, CRT curvature left out (see DESIGN.md).

## 2026-12-06: Map 12 (training area) floor drew black

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-loa2qh` (commit pending, not merged)
- **What changed:** maps 12, 13, 17 and 23 now load their floor pictures and scenery /
  building models from the folder the game uses (12 -> map02, 13 -> map09, 17 and 23 ->
  map16), via `terrain_files_map` in `src/game/terrain.c`, used by `terrain_load` and the
  battle scene's model loader (`src/game/battle.c`).
- **Why:** owner report: the stadium-style training map had a black floor with only the
  wall showing. That map is 12; the port looked for `land/map12/...`, which the disc
  doesn't have, so the floor had no texture and the building pieces were missing.
- **Real or guess or not tested:**
  - Real: the number swap is in the game's name builders `FUN_08aab128` / `FUN_08aab1fc` /
    `FUN_08aab330`, and the floor-picture table at `0x08c7fc10` lists map02 / map09 /
    map16 pictures for maps 12 / 13 / 17 and 23 (read from the EBOOT).
  - Checked in the cloud (software renderer only, the cloud has no GPU): `--mission 10`
    (map 12) before = black floor, after = grey floor tiles and building pieces. New ctest
    `shared_map_files`.
  - Not tested: Windows; the GPU renderer (the fix only changes which files load, so it
    should not depend on the renderer); maps 13, 17 and 23 in a battle; no PPSSPP battle
    shot of map 12 to compare tile layout against.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then start the same
  Test Program battle (or any early story mission): the arena floor should be grey tiles
  with markings and some crate/building pieces, not black.
- **Docs updated:** `docs/battle.md` ("Built maps' floor": shared folders).
- **Known gaps:** `mapNN_light.gmo` and `piece_s/m/l.gmo` are still not loaded for any map.

## 2026-12-06: Move chip's side arrows, Start Test Program and Example Solution

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-caluim` (commit pending, not merged)
- **What changed:**
  - Sprites whose corners are swapped on one axis now draw their picture turned a quarter
    (as the PSP does), not mirrored (`src/platform/ge.c`, software and GPU paths). The Move
    chip's Left / Right arrows now point left / right (they showed down / up).
  - Software Setup's Start Test Program: the game's Yes/No (0x187 / 0x188), then the test
    battle with the Test Program settings, then back to Software Setup.
  - Software Setup's Example Solution: the list from the disc's `answers.conf`
    (`src/game/soft_example.c`), the three paste kinds (program; program + hardware;
    program + hardware + notes) with the game's questions.
- **Why:** the owner's screenshots showed wrong arrows and both menu items unported.
- **Real or guess or not tested:**
  - Real: the face word's corner byte and the GE's quarter turn; modes 0x2D / 0x27-0x2A,
    the questions, the listed test (`FUN_08934164`), the copied hardware fields.
  - Checked in the cloud: the chip face sheet; the Start Test Program dialog and battle
    and the return; the Example list against the owner's PPSSPP shot; pastes of type 0 and 2.
    New checks in ctest `chip_faces` (Move arrow direction, answers.conf parse and titles).
  - Guess: the music on return from the test battle; the message when a test team is empty
    (port's); the list's bottom bound 223 is measured from PPSSPP.
  - Not tested: Windows; the GPU renderer's turned sprite; the lesson script after a paste
    (not ported).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; place a Move chip
  and set Movement Direction Left / Right; with test teams set, Software Setup > Start Test
  Program > Yes; in Story Mode after some lessons, Software Setup > Example Solution.
- **Docs updated:** `docs/screens.md`, `docs/graphics.md`, `README.md`.
- **Known gaps:** the list's slide-in; the lesson script mode 0x35.

## 2026-12-06: muzzle flashes, hit sparks and explosions use the game's effects

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-w8o0mb-effects` (stacked on the lock-on fix, not merged)
- **What changed:** the battle now plays the game's own effect models
  (`effect/ef_*.gmo`, read from the disc) instead of the growing discs: a muzzle flash
  when a gun fires (beam rings for the beam guns), the launch smoke for launchers, a
  spark where a bullet hits an OKE, and the part bursts, melee hits and final blast.
  `gmo.c` now plays a GMO's motion (bone translate/rotate/scale and material colours
  over time); `battle_sim.c` records which effect plays where; `battle.c`
  `draw_fx3d` draws them. New ctest `battle_effects` (needs the disc).
- **Why:** the owner asked for the follow-up to the bullet models: muzzle flashes,
  sparks and explosions like PPSSPP.
- **Real or guess or not tested:**
  - Real: the effect list `0x08c7b204` (49 names, type), who plays which effect
    (`FUN_0884cc40` muzzle by weapon, `FUN_08811580` launch, `FUN_0881062c` hit),
    placement by type (`FUN_08b11198`), ends with its motion (`FUN_08b11050`), the
    motion format (checked on all 49 effect files; `ef_dm03`'s scale curve 0, 6, 0
    checked by the test).
  - Guess: lit with the lights off and white ambient (as the missile smoke), cull off,
    linear curves held before the first and after the last key.
  - Checked in cloud close-ups (beam ring, hit sparks, explosions show and end). Not
    compared with PPSSPP frame by frame. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a battle:
  guns flash at the muzzle when they fire, hits on an OKE spark, a wreck bursts and
  blows up with the game's explosion.
- **Docs updated:** `docs/battle.md` (Effects, explosions rows), `docs/graphics.md`
  (GMO motion).
- **Known gaps:** ground hits (shots hitting the ground aren't simulated), dust, the
  thrusters, the flamethrower billboards (0x31 and up) and the bullet flag 0x20's extra
  effect aren't played; the effects' velocity and acceleration aren't used.

## 2026-12-06: badges and lock-on brackets sit on the OKE again

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-w8o0mb` `98ce0a7` (not merged)
- **What changed:** the HUD's screen position of a 3D point (`bcam_project`, new in
  `src/game/battle_camera.c`, used by `project` in `battle.c`) now uses the same view
  as the 3D scene: the battle camera's 30 degree lens and its own up direction. It
  still used a 55 degree lens and a level camera from before the camera fix (PR 27),
  so the badges, the lock-on brackets and the gun sight sat between the OKE and the
  middle of the screen, and the brackets were too small.
- **Why:** the owner's lock-on comparison with PPSSPP: the brackets didn't go round
  the OKE.
- **Real or guess or not tested:** real (the scene's own sceGumLookAt /
  sceGumPerspective). New check in `battle_camera` ctest: 12 points match the 3D view
  within 0.001 pixel. Checked in a cloud battle (chase view). Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a battle
  with a lock-on: the brackets go round the enemy and the badge sits over it, also
  when the enemy is far from the middle of the screen.
- **Docs updated:** `docs/battle.md` (Lock-on reticle row).
- **Known gaps:** none known for the placement.

## 2026-12-06: the bodies' camera pitch (Cam. Height High Altitude, RC view tilt)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-o7b044`, `0b94fe4` (not merged)
- **What changed:** the camera pitch of each body (table `0x08c79118` +4) is now read the
  way the game fills it: by running the game's own start-up stores from the EBOOT
  (`battle_body_cam_pitch` in `src/game/battle.c`). The EBOOT's data has zeros there.
  Circle Pair "High Altitude" now films from above; the RC view's 10° stand-in tilt is
  gone (it uses the body's pitch); every camera that uses the body pitch (Active camera
  shots, Circle OKE, rear views) now tilts down by it.
- **Why:** the owner's PPSSPP shots show High Altitude looking down; the port's was level.
- **Real or guess or not tested:**
  - Real: the stores at `0x088744b4` (lui / ori / mtc1 / swc1 to `0x08c7911c + 16 x body`),
    -7 to -12 degrees; High Altitude = pitch x 2 (`FUN_08a4f830`, `0x08c2527c`).
  - Checked in the cloud: Ground vs High Altitude preview shots; new check in ctest
    `battle_replay` (body pitches -6.5 to -12.5, body 0 = -9).
  - Not tested: Windows; the Active / RC cameras in a real battle against PPSSPP.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; Replay Camera,
  a Circle Pair frame, switch Cam. Height: High Altitude looks down from above.
- **Docs updated:** `docs/battle.md` (camera editor, RC view).
- **Known gaps:** none new.

## 2026-12-06: bullets and missiles drawn as the game's models, with smoke trails

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-w8o0mb` (commit pending, not merged)
- **What changed:** shots are no longer only blue lines. Each bullet draws the game's
  own bullet models (`effect/ef_*.gmo`, read from the disc): rockets and missiles show
  their body and flame, turned along their flight. Missiles and rockets leave a white
  smoke trail that thins and fades over half a second. Bullets with no model in the
  game's table still show the old line. Code: `bullet_model`, `draw_bullet3d`,
  `smoke_update`, `draw_smoke3d` in `src/game/battle.c`, the smoke ring in the new
  `src/game/missile_smoke.c`. New ctests `battle_bullet_models` (every bullet row's
  models load, needs the disc) and `battle_missile_smoke` (the ring, no disc).
- **Why:** the owner's PPSSPP comparison: missiles in the port were blue lines.
- **Real or guess or not tested:**
  - Real: model list `0x08c7a498` (`FUN_0889a1f4`), bullet rows `0x08bca59c`
    (models, second model scale, smoke width and offset, roll), the draw with lighting
    off (`FUN_0881026c`); the smoke manager's ring, timing and shape (`LAB_08961740`,
    `FUN_08961768`, `FUN_08961860`, `FUN_08961954`, `FUN_08961528`), its alpha floor
    `0x08c82628` and its lighting (`FUN_08961f18`). The smoke was invisible at first:
    its material's diffuse colour is black, and the game draws it lit by ambient
    light only, which the port now does.
  - Guess: the smoke points' drift is only their own slowing speed (the game's
    random drift isn't read).
  - Checked in the cloud (CPU renderer, desert Test Program route, a temporary
    camera that follows a shot): rocket body, flame and a white trail behind it.
  - Not tested: Windows, the GPU renderer; not compared with PPSSPP frame by frame.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a
  battle where an OKE fires missiles or rockets. They should look like small
  rockets with a flame and a white smoke trail, not blue lines.
  `ctest --test-dir build/pc-m32 -R "battle_bullet_models|battle_missile_smoke"`.
- **Docs updated:** `docs/battle.md` (HUD table: "Bullets and missiles", "Effects,
  explosions").
- **Known gaps:** muzzle flashes, hit sparks and explosions (the game's effect
  library, `CEffectMgr`) are still the old stand-in discs; shot heights are only
  drawn.

## 2026-12-06: lock-on reticle, distance and part text match PPSSPP

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-w8o0mb` (commit pending, not merged)
- **What changed:** when the watched OKE has locked on, the target now gets the game's
  lock-on reticle: four red corner brackets round the target (flying in for 0.2 s on a
  new lock), a leader line from the bottom-right corner in the team colour, the
  distance (`260M`) over it and the aimed part (`BODY`, or `W1`-`W5` after Change Sight
  Location) under it. The gun sight shows the shots the firing weapon still has to send
  (the yellow `3` in the PPSSPP shots). Code: `draw_lock_on` / `lock_update` in
  `src/game/battle.c`, `oke_bounds` in `src/game/battle_sim.c`. New ctest
  `battle_lock_box`.
- **Why:** the owner's PPSSPP comparison: the port showed only the badge over a locked
  OKE.
- **Real or guess or not tested:**
  - Real (read from `CIndicatorMarker`'s draw `FUN_089056a0`, `FUN_089063f0`,
    `FUN_08904f90`, `FUN_08904b20`): the bracket tables `0x08bf2d3e` / `0x08bf2d7e`,
    colours, the 136 pixel fly-in over 0.2 s, the text strings and places, the 2D
    distance, the 1.5 NDC limit. Tables, strings and colours are read from the EBOOT.
  - Real: the target box is the box round all the body's hit boxes (`FUN_0883f7e0`).
  - Guess: the number by the sight is the port's burst counter (the game adds two
    counts of the weapon slot, `+0x48 + +0x4c`, read as the shots left).
  - Checked in the cloud (CPU renderer, desert Test Program route, chase camera):
    brackets, line, `262M` / `BODY` drawn like the PPSSPP shots.
  - Not tested: Windows, the GPU renderer.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start a Test
  Program battle with a program that locks on (TG-LOCK). Red corner brackets should
  close in round the enemy, then a red line with the distance in metres over it and
  `BODY` under it; while a burst fires, a number by the yellow sight.
  `ctest --test-dir build/pc-m32 -R battle_lock_box` (needs the disc).
- **Docs updated:** `docs/battle.md` (HUD table: "Lock-on reticle").
- **Known gaps:** the `bs_mark3` team-mate mark, the sight's second mark (`gundot` with
  the sight), and every flying body stands partly under the ground in the port (an
  older gap) so its box is low too.

## 2026-12-06: replays film with their camera frames; preview flag colours

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-o7b044`, `cbf504a` (not merged)
- **What changed:** a replay of a battle where the player drove an OKE now uses the
  replay's camera frames (the camera modes run in every replay; `cam_modes_on` in
  `src/game/battle.c`). The Edit Replay Camera preview's flags now have the right team
  colours (`draw_field_view`, `src/game/replay_camera_edit.c`).
- **Why:** the owner's replays kept the chase view instead of the frames they edited;
  the preview showed red flags over blue boxes.
- **Real or guess or not tested:**
  - Real: the RC view is turned on only outside a replay (`FUN_0885f7a0`, `FUN_0887e454`);
    the field view's flag palette is the team slot (`FUN_08a562c4`), with blue rows =
    slot 1 (table `0x08c857d8` = {1, 0}).
  - Real: Cam. Height only changes the distance and ground hug in the game's code (the
    pitch column is 0 for every body); not compared with PPSSPP.
  - Checked in the cloud: preview flags match their boxes; ctest battle and story tests pass.
  - Not tested: a replay of a driven battle (the cloud route has no driven OKE); Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`; fight a battle
  driving an OKE, edit frames in Replay Camera, then Start Replay with the battle camera
  on Active: the camera follows your frames.
- **Docs updated:** `docs/battle.md` (replay camera, camera editor).
- **Known gaps:** frames play only with the Active camera, as in the game; the preview
  camera can pass through rocks and trees (only the ground is avoided, as in the code).

## 2026-12-06: Notes menu matches PPSSPP; template files and Copy from Card ported

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-6a6eox`, `3dd0144` (PR 65, not merged)
- **What changed:**
  - Notes' square menu (Paste Template File / Copy from Card / Delete All) and the
    marking menu (Move / Copy / Delete / Save Template File) sit down the screen's left
    under the title band, as PPSSPP shows, instead of at the right. The key guide hides
    while a menu is open; Copy from Card's help line is the game's 0x131.
  - The button keyboard (tags): the title bands hide while it's open, and the list, its
    help line, key guide and cursor stay visible under the dim, as PPSSPP shows. The
    keys themselves were already in the game's places (the owner's port window was just
    smaller than the PPSSPP one).
  - New: Paste Template File (list of 8 templates, the template follows the cursor
    until circle), Save Template File (pick a template, name it on the keyboard), Copy
    from Card > From other OKE Card (card grid, "Currently editing OKE Card." / "This
    OKE Card is blank." notices, "Copy notes?") and > From Save Data (Story / Battle
    Data, then a save file, then that save's card grid).
  - The 8 templates are saved in the shared block (`savedata_note_template*`); new
    games name them "Template File 1".."8"; older port saves get those names back.
  - New checks in `tests/savedata_test.c` (template names, place, save and load).
- **Why:** the owner's PPSSPP comparison of the Notes screens; two menu items said
  "isn't ported".
- **Real or guess or not tested:**
  - Real (from the code): `CCommentWnd` `FUN_088ab054` (menus), `FUN_088ac188`,
    `FUN_088a8f80`, `FUN_088ac360`, `FUN_088ac564`, `FUN_088ac96c`, `FUN_088acc1c`,
    `FUN_088a9154`, `FUN_088a93a8`, `FUN_088abe74`, `FUN_088a8b5c`, `FUN_088a8cdc`;
    `CCommentSelectWnd` `FUN_088a5770` / `FUN_088a5d60`; `CCommentSceneDataBase`
    `FUN_088a50dc` .. `FUN_088a5400`; draws `FUN_088a9cc8`, `FUN_088aa07c`.
  - Checked in the cloud against the owner's 5 PPSSPP shots (keyboard, menu, template
    list, Copy from Card popup, Delete All): places and sizes match.
  - Guess: the OKE viewer keeps drawing behind the card grid; the help under "Delete
    all notes?" follows PPSSPP (0x128), not the code (0x132).
  - Stand-in: From Save Data's Story / Battle popup and file list (the game uses the
    PSP's own load list).
  - Not tested on Windows. The card grid and From Save Data have no PPSSPP shot yet.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then OKE
  Configuration > Notes. Square: the menu is at the top left. Triangle two notes,
  circle, Save Template File, circle, OK the name; then square > Paste Template File
  pastes them where the cursor is (move with the d-pad, circle to keep). Square > Copy
  from Card > From other OKE Card: pick another card, Yes copies its notes.
- **Docs updated:** `docs/screens.md` (Notes row).
- **Known gaps:** windows' slide-in animations; Story Mode's card count in the grid.

## 2026-12-06: Edit Replay Camera preview matches PPSSPP

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-o7b044`, `621608b` (PR 64, not merged)
- **What changed:** the Edit Replay Camera screen's live preview now shows the stage
  clearly, filmed from the right place. Four fixes: the preview's frame is drawn under
  the 3D view instead of over it (`draw_preview`, `src/game/replay_camera_edit.c`);
  the replay's per-second OKE places are recorded in world units with the ground
  height (`replay_record_second` in `src/game/replay.c`, new `battle_oke_world_pos` in
  `src/game/battle.c`; replay file version 3); the blue cursor marker is centred on
  its line; the settings cursor bar breathes like the game's list cursor.
- **Why:** the owner's port shots showed a washed-out, striped, pink preview with the
  camera at the map's edge, next to PPSSPP's clear view.
- **Real or guess or not tested:**
  - Real: draw order frame, stage, flags, glass (`FUN_08a555fc`, `FUN_08a56130`,
    `FUN_08a56228`); marker at line - 5 (`FUN_08a47ce8`); cursor bar 0x3f3f3f with the
    breathing alpha (`FUN_0893ed2c`).
  - Real (from the camera code, not read in `FUN_08861a30` itself): the per-second
    places are world positions, because the editor's camera and the director use
    them as world points. The height is ground + leap (guess: the game may store the
    model's own point).
  - Checked in the cloud: the Story Mode battle route into the editor, before / after
    shots; new check in ctest `battle_replay` (fails on main, passes here).
  - Not tested: Windows, the GPU renderer (the cloud has only the CPU renderer). In
    one cloud shot the bottom of the preview is black with the camera low; not sure
    if that is the CPU renderer's clipping or a real gap.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, fight any
  battle, at the result press triangle, pick Replay Camera. The preview should show
  the stage in full colour, with only faint stripes on its glass, and the OKE boxes
  where the OKEs were. `ctest --test-dir build/pc-m32 -R battle_replay` (needs the disc).
- **Docs updated:** `docs/battle.md` (camera editor: preview).
- **Known gaps:** the boxes are unlit (the game lights them), a dead OKE's fade, the
  frames' slide animations. Replays saved before this fix keep the old places.

## 2026-12-06: chip editor popups, Yes/No dialog and selection look match PPSSPP

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-53mcmk` (commit pending, not merged)
- **What changed:**
  - The parameter value windows (lists, Assign Button's checklist, number dials) are
    drawn and placed as the game does: `draw_list` / `draw_dial` / `value_window_place`
    in `src/game/oke_param.c`, new `UiPopup` options (`frame_part`, `mark_color`,
    `text_dx`) and `ui_popup_frame_part` in `src/game/ui.c`.
  - The Yes/No question (`ui_ask_draw`) is the game's `CDialogWnd`: picture window sized
    to the text, picture Yes / No buttons, no dark overlay. This changes every Yes/No
    question in the port. Copy OKE Card's question shows the copy guide and help text.
  - Select Area's Move / Copy / Delete / Save Macro menu is a left column of buttons
    (`open_range_menu` in `src/game/oke_soft.c`); selected chips draw pale with a frame
    round the selection instead of orange fills.
  - "SELECT Zoom n%" shows only while zoomed out (doc page updated).
  - New test `value_window` (`tests/value_window_test.c`).
- **Why:** the owner's PPSSPP comparison batches 2 and 5 (Assign Button, Copy OKE Card,
  selection, Scan for OKE popups, Specify Range popup place).
- **Real or guess or not tested:**
  - Real: window place `FUN_08a9578c` / `FUN_08896950`; `CListWnd` `FUN_0893e3b4`,
    `CPopupMenu` `FUN_08a8c4bc`; `CNumListWnd` `FUN_089e10e0` / `FUN_089e2b14` /
    `FUN_089e2dac`; `CDialogWnd` `FUN_088c0ba0` / `FUN_088c0ed0` / `FUN_088c1328`;
    pale tiles `FUN_08a0c008` mode 1 from `FUN_08a2b9c0`.
  - Guess: the minus sign's place in the digit picture; part 0x99's empty bottom rows.
  - Not ported: the windows' slide-in and fade, the cursor's ease, the dialog's open
    animation.
  - Checked in the cloud: cloud screenshots against the owner's PPSSPP shots (popups,
    dialog, selection, menu); ctest passes except the 3 known disc tests.
  - Not tested on Windows.

## 2026-12-06: Hades textures no longer scrambled (GMO texture scale)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-9g9tew`, `debaf58` (not merged)
- **What changed:** model textures whose width or height isn't a power of two are now
  drawn with the texture scale the game's GMO runtime uses, so they stay on the picture.
  `gmo_texture_scale` in `src/game/gmo.c`, used by `draw_part_now`.
- **Why:** the owner saw Hades' legs, feet and body panels covered in noisy black/gold/red
  blocks in OKE Configuration.
- **Real or guess or not tested:**
  - Real: the GMO runtime sets UV scale = width / next power of two, height / next power
    of two for such pictures (`FUN_08b58d64`, sent as GE commands 0x48/0x49 in
    `FUN_08b581c4`).
  - Real: every textured GMO on the disc with such a picture has UVs running 0 to 1
    across the picture (checked with a script over all 629 GMO files), so the scale fits
    them all.
  - Checked in the cloud: `--startup --oke 14` (Hades) and `--oke 7`, GPU and
    `--software`: the scrambled blocks are gone. New check in `chexa-part-view-test`.
    Full ctest: only the usual cloud failures (io_disc, music_decode, movie_skip).
  - Checked on Windows by the owner (2026-12-06): OKE Configuration > Hardware with
    their red/gold Hades card looks right.
  - Not tested: PPSSPP side by side.
- **How to test:** OKE Configuration > Hardware with a Hades card: legs, feet and body
  panels show clean panel art. `ctest --test-dir build/pc-m32 -R part_view` (needs the
  disc): "Hades' 21 non-power-of-two pictures get their UV scale (21 right)".
- **Docs updated:** `docs/graphics.md` (new section on GMO textures that aren't a power of two).
- **Known gaps:** none known for this fix.

## 2026-12-06: battle shots start at the weapon's muzzle

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-dyo8vo` (commit pending, not merged)
- **What changed:** a gun's shot now starts at the end of the weapon on the OKE model
  and flies from there towards the aim point's height, instead of starting at the body's
  centre 4 units over the ground. The shot's trail no longer reaches back behind the
  muzzle on its first frames. `muzzle_point` in `src/game/battle_sim.c`; the whole
  `WEAPON2` line is read now (`mount_ofs`, `mount_spread` in `src/game/oke_script.h`);
  `oke_skel_point` in `src/game/oke_script.c`; `Shot.z` / `Shot.vz` (drawn by
  `draw_shots3d` in `src/game/battle.c`).
- **Why:** the owner saw the beam come out of the middle of the model, not the gun.
- **Real or guess or not tested:**
  - Real: the muzzle is the mount bone's matrix moved by the `WEAPON2` offset
    (`CBattleOke::UpdateGameAfter`, `FUN_08851d30`: `FUN_08b7a464` on model node
    `+0x9790`, `FUN_08b7a17c` with `+0x97a0`); the line's format
    `"%d %d %f %f %f %f %f %f"` (`0x08bd70a0`) and where `CBattleOkeSetupBody` keeps it
    (`+0x7f0`, copied by `FUN_08849608`).
  - Real: the four-barrel step for mounts with a width / height (`+0x97b0` / `+0x97b4`),
    by the slot's rounds left, when the body's word at `0x08bd5290` is 0.
  - Guess: which rounds count is used for the barrel step (the port uses the count
    before the shot is taken off); the aim height (the target's bone 0); a ground
    mine dropping from the muzzle at 30 a second.
  - Shown only: hits are still found in the field plane, so the shot's height doesn't
    change what it hits.
  - Checked in the cloud: new ctest `battle_muzzle`; a Test Program battle (Agrios vs
    Simulation 1) with a temporary forced-fire hack: on main the shot comes out of the
    top of the body, on this branch out of the right hand. That picture was taken on an
    older main by mistake; on current main only the ctest was re-run (the menus moved,
    the screen check wasn't repeated).
  - Not tested: Windows; PPSSPP side by side.
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_muzzle` (needs the disc):
  "muzzle: 20 shots checked, 0 bad". In the game: any battle where an OKE shoots; the
  beam starts at the gun.
- **Docs updated:** `docs/battle.md` (weapons row, hits row).
- **Known gaps:** the shot still flies in the field plane towards the aim point, not
  along the barrel's direction; the effect library's muzzle flash isn't ported.

## 2026-12-06: GPU renderer step 6 (anti-aliasing and anisotropic on the GPU; GPU the default)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - `gpu.c` + new `shaders/box.frag`: anti-aliasing on the GPU. It draws at resolution x
    anti-aliasing and averages each n x n block when the picture is shown; the
    copy-back to VRAM uses the same average (was a bilinear blit).
  - `ge.frag`: anisotropic filtering (ge.c's method), and the texel steps for the
    mipmap level worked out exactly as ge.c does (from u/w, v/w, 1/w).
  - `settings.c`: `backend = gpu` is the default. `sdl_platform.c`: if the GPU can't
    start, the window is made again the usual way ("Present with" applies).
    `--software` draws with the CPU for one run.
  - `display.c`: `--shot` screenshots copy the GPU picture back only on the frames they
    take (it was every frame while a shot was pending).
  - Settings menu texts; tests `gpu_ge_draw_aa`, `gpu_ge_draw_aniso`; `settings_test`.
- **Why:** step 6 of the GPU renderer plan; the owner chose GPU as the default.
- **Real or guess or not tested:**
  - test drawings: anti-aliased picture = exact block average; mipmaps match Software
    with 0 pixels off, with and without anisotropic 8x (lavapipe)
  - the game (cloud, lavapipe): a battle at 2x + anti-aliasing 2x + anisotropic 8x
    looks like Software in window shots; the speed can't be judged there
  - on Windows: **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then compare
  menus, story and battles between Drawing: GPU and Software (or `run.bat --software`).
- **Docs updated:** `docs/mod-features/gpu-renderer.md`, `settings-overlay.md`,
  `command-line-options.md`, `docs/mod-features/README.md`, `docs/DESIGN.md`, `README.md`.

## 2026-12-06: GPU renderer step 5 (the CPU stops drawing what the GPU draws)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - `gpu.c`: a displayed buffer becomes GPU-only after 30 whole frames on the GPU; the
    GPU picture is copied back into VRAM (scaled to 1x on the GPU, converted to the
    buffer's format) when something reads it; back to both renderers after a frame
    with something the GPU can't draw. Exit log: GPU-only frames, both, copy-backs.
  - `ge.c`: skips the software raster for GPU-only buffers; copies back before texture
    and CLUT reads, block transfers out of the buffer, and software drawing into it.
  - `display.c`: display snapshots (replay movie) and `--shot` screenshots copy back first.
  - `--gpu-both` keeps the CPU drawing every frame (step 4 behaviour).
  - `gpu_ge_draw` tests: skipping, copy-back on a block transfer and a snapshot, and the
    switch back after a logic op.
- **Why:** step 5 of the GPU renderer plan: until now the GPU picture cost extra CPU
  time instead of saving it.
- **Real or guess or not tested:**
  - test drawings, 1x-4x: tested (lavapipe)
  - the game (cloud, lavapipe, 2x): battle, menus, OKE card picture retake match
    Software; game-thread time in battle 35-48 ms (Software) -> 17-20 ms (GPU-only)
  - replay movie conversion and opening movie with GPU-only: covered by the snapshot
    test and the reload path, not run in the game
  - on Windows: **not tested**; the real speed-up needs the owner's PC
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then from a Command
  Prompt in the game folder `run.bat --perf > log.txt 2>&1`, Drawing: GPU, Internal
  resolution 2x; play a battle, quit, and check the `[perf] game:` fps lines and the
  `[gpu]` lines at the end of `log.txt`.
- **Docs updated:** `docs/mod-features/gpu-renderer.md`, `docs/mod-features/command-line-options.md`,
  `docs/DESIGN.md`, `README.md`.

## 2026-12-06: GPU renderer step 4 (fog, stencil, mipmaps: battles on the GPU)

- **Date:** 2026-12-06
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - `ge.c` / `gpu.c` / shaders: fog and the separate specular colour; the stencil test
    and operations on a real depth-stencil buffer (alpha copied into the stencil when
    the test is off); pixel masks as colour write masks; mipmaps (all levels uploaded,
    the level worked out as the software GE does it); textured lines and points.
  - Texture coordinates interpolated in screen space (u/w, v/w, 1/w, w = 1 for the GPU):
    fixes black corners in battle where the GPU's own clipping lost big floor triangles
    near the camera.
  - Dithering is left out on the GPU (8 bits a channel instead), documented.
  - `gpu_ge_draw` tests: a fog triangle, specular, a textured line, a stencil sequence,
    a pixel mask, mipmapped floors, at 1x-4x.
- **Why:** step 4 of the GPU renderer plan: battles were all shown from the CPU's
  picture (fog, stencil, mipmaps).
- **Real or guess or not tested:**
  - test drawings vs the software picture, 1x-4x: tested (lavapipe)
  - the game (cloud, lavapipe, 2x): a battle drawn by the GPU (2725 frames GPU, 18
    software in the run) and matching the software picture at 2x; the black-corner fix
    checked on 8 battle frames
  - the stencil-from-alpha copy is an approximation (fine for the battle shadows seen)
  - on Windows: **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, `run.bat`, Drawing:
  GPU, Internal resolution 2x. Battles sharp now; on quit the log says
  `[gpu] frames shown: ...` with most frames drawn by the GPU.
- **Docs updated:** `docs/mod-features/gpu-renderer.md`, `docs/DESIGN.md`, `README.md`.

## 2026-12-05: GPU renderer step 3 (textures on the GPU)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - `ge.c`: textures decoded to RGBA with the software GE's `texel()` and kept on the
    GPU by a hash of place, format, CLUT and bytes (hashed again only when they may have
    changed); texture coordinates and clip w per vertex; the sprite filter chosen at
    the GPU's size; alpha test on the GPU.
  - `gpu.c`: texture cache (1024 / 256 MB, least recently used out), samplers, the
    fragment uniforms; `ge.frag` does the texture functions and the alpha test.
  - The log says at exit how many frames the GPU drew and how many came from software.
  - `gpu_ge_draw` tests now cover textures (8888, 4444, 5551, CLUT4, CLUT8, swizzled,
    wrap/clamp, nearest/bilinear, minified, every texture function, the alpha test, a
    perspective quad) at 1x to 4x.
- **Why:** step 3 of the GPU renderer plan.
- **Real or guess or not tested:**
  - test drawings vs the software picture, 1x-4x: tested (lavapipe)
  - the game (cloud, lavapipe, 2x): menus and story scenes drawn by the GPU, same as
    Software at 2x apart from 16-bit rounding/dither; a battle shown from software (fog)
  - on Windows: **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, `run.bat`, Drawing:
  GPU, Internal resolution 2x. Menus and story scenes sharp; battles 1x for now. On
  quit the log says `[gpu] frames shown: ...`.
- **Docs updated:** `docs/mod-features/gpu-renderer.md`, `docs/DESIGN.md`, `README.md`.

## 2026-12-05: GPU renderer step 2 (untextured drawing on the GPU)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - `gpu.c`: GPU copies of the displayed buffers (colour + depth, at the internal
    resolution), a pipeline per state (colour/alpha/depth writes, depth test, blend
    factors and ops), batches submitted at the end of each display list, VRAM copied up
    when the game writes the buffer itself or by a block transfer.
  - `ge.c`: primitives aimed at a displayed buffer also go to the GPU (clears, flat and
    Gouraud triangles, sprites, lines, points; culling on the CPU). What the GPU can't
    draw yet marks the copy incomplete until the next full clear.
  - Display: shows the GPU copy when it is complete, else the software picture. In GPU
    mode the software GE draws only 1x.
  - New shaders `ge.vert` / `ge.frag`; new test `tests/gpu_ge_test.c`.
- **Why:** step 2 of the GPU renderer plan.
- **Real or guess or not tested:**
  - GPU vs software on a test scene at 1x and 2x, drawn on a separate thread: tested
    (`gpu_ge_draw`, `gpu_ge_draw_2x`, lavapipe); 26 edge pixels of 130560 differ at 1x
  - the incomplete/complete switch and the game-written pixel: tested (same test)
  - with the game: **not tested** (no disc in the cloud this session); on Windows:
    **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, `run.bat` with
  Drawing: GPU. The game should look as before (1x even with Internal resolution 2x),
  with `[gpu] not on the GPU yet: textures` in the log and no crash.
- **Docs updated:** `docs/mod-features/gpu-renderer.md`, `docs/DESIGN.md`, `README.md`.

## 2026-12-05: GPU renderer step 1 (device, shared renderer, present shader)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - New `src/platform/gpu.c`: an SDL_GPU device (Vulkan), the window's SDL_Renderer
    made on it (`SDL_CreateGPURenderer`), and the finished picture uploaded and drawn
    through the port's own shader into a GPU texture the renderer shows.
  - Settings > Graphics > Drawing: Software (default) / GPU (in development), next
    start; `settings.ini` `backend`. If the GPU can't start, the usual renderer.
  - Shaders: GLSL in `src/platform/shaders/`, `tools/build_shaders.sh` makes the
    SPIR-V headers in `gen/` (committed: the build needs no shader tools).
  - `tools/setup_pc_deps.sh`: the Linux SDL is built with Vulkan and SDL_GPU (for the
    tests; it loads Vulkan only when asked).
  - Plan change: Vulkan first on Windows too (DESIGN.md).
- **Why:** step 1 of the GPU renderer plan the owner approved.
- **Real or guess or not tested:**
  - device, shared renderer, present shader, picture unchanged at 480 x 272 and
    960 x 544: tested (`gpu_present`, Mesa lavapipe in the cloud)
  - the F1 menu drawn on the GPU renderer: checked with a window shot in the cloud
  - on Windows with the RTX 3060: **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, `run.bat`, F1 >
  Graphics > Drawing: GPU, close, restart. The log shows `[gpu] GPU device: vulkan` and
  `renderer gpu`; the game looks and runs as before; F1 still works.
- **Docs updated:** `docs/mod-features/gpu-renderer.md` (new), `settings-overlay.md`,
  `docs/mod-features/README.md`, `docs/DESIGN.md`, `README.md`.
- **Known gaps:** the game is still drawn by the CPU (steps 2-6).

## 2026-12-05: Internal resolution, supersampling and anisotropic filtering

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - Settings > Graphics > Resolution: **Internal resolution** 1x-4x and
    **Anti-aliasing** off / 2x / 3x (supersampling). Off by default. The GE draws every
    primitive aimed at a displayed buffer twice: into VRAM as before, and into a
    "shadow" N times larger with its own depth buffer, which the window shows.
  - Settings > Graphics > Textures: **Anisotropic filtering** off / 2x-16x (samples
    along the slant of mipmapped 3D textures). Off by default.
  - `settings.ini`: `resolution`, `antialiasing`, `anisotropy` in `[graphics]`.
- **Why:** the owner asked to start the high-resolution renderer plan (DESIGN.md).
- **Real or guess or not tested:**
  - VRAM byte-identical at 1x, 2x, 3x, 4x: tested (`gu_render`, and `gu_render_scaled`
    runs every renderer check with the 2x copy on, 1 and 4 threads)
  - sharper edges in the large picture, a row the game wrote shown from VRAM,
    supersampling's in-between colours, anisotropic keeps level 0 on a slant: tested
    on test drawings
  - SDL3 shows the larger texture at full window resolution under the 480 x 272
    logical presentation: checked with SDL's software renderer in the cloud
  - speed: test drawing on 4 cloud threads 1x 4.3 ms, 2x 17 ms, 3x 33 ms; in a real
    battle: **not tested** (no disc in the cloud)
  - with the game, and on Windows: **not tested**
  - render-to-texture pictures (emblems, card pictures) stay 1x: known, by design for
    now
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, `run.bat`, F1 >
  Graphics: Internal resolution 2x, turn on Show the frame rate, enter a battle. Edges
  and textures are sharper; note the frame rate. Then Anti-aliasing 2x: smooth edges.
  Anisotropic 4x: the distant battle ground is sharper.
- **Docs updated:** `docs/mod-features/internal-resolution.md` (new),
  `docs/mod-features/settings-overlay.md`, `docs/mod-features/README.md`,
  `docs/graphics.md`, `docs/DESIGN.md`, `README.md`.
- **Known gaps:** sharp render-to-texture (step 3); lines and points are drawn as
  thicker copies, not checked against how they should look.

## 2026-12-05: Replay movie conversion (.avi)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-bmklc9`, the first commit after PR 52
- **What changed:**
  - System Menu > Replay > Convert to Low / S. / H. Res. open Load Replay Data; the
    replay read asks Display Mode (0x7E), shows the notice (0x7F), then plays into a
    `.avi` movie; SELECT stops; the closing message (0x80 + status) shows after.
  - `movie_avi.c`: the port's own JPEG encoder and Motion JPEG AVI writer (480 x 272,
    29.97 frames a second, 44100 Hz stereo PCM). `replay_movie.c`: the file, the movie
    clock, the statuses.
  - `audio.c`: a capture of every channel's output (`psp_audio_capture_*`);
    `files.c`: `psp_io_host_path`.
  - Files go to `ms0:/VIDEO` with `--ms`, else `data/VIDEO` (non-native, documented in
    `docs/mod-features/movie-folder.md`).
- **Why:** owner asked for every remaining Replay step ("do them all").
- **Real or guess or not tested:**
  - the format, frame rate, sound rate, 330 s, 999 files, messages and statuses: real
    (export, see battle.md "Movie conversion")
  - the JPEG qualities 60 / 88 / 100, the file name `CHEXA%03d.avi`, the order of the
    two messages and where the closing one shows: guesses
  - `ctest -R movie_avi`; cloud: converted a saved replay (Display Mode Yes and No,
    SELECT stop), ffmpeg decodes it with sound; Windows: not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, save a
  replay, System Menu > Replay > Convert to S. Res., pick it, No, Close: the replay
  plays, then "Movie file conversion successfully completed."; open
  `data\VIDEO\CHEXA001.avi` in a video player.

## 2026-12-05: Replay camera (automatic frames, playback, camera editor)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-bmklc9`, the first commit after PR 52
- **What changed:**
  - Battles keep each OKE's per-second data (HP, shot / hit / melee, lock, place,
    facing) and, at the end, the game's automatic camera frames (`replay_camera.c`).
    Replay files are version 2 (old files still load).
  - Replays film themselves with those frames: the five camera types of
    `CReplayCamera` in `battle_camera.c` (Circle OKE, Fixed Rear, Track, Circle Pair,
    Circle All); circle or a gap plays an Active cut.
  - The Replay Menu's Replay Camera opens the camera editor (`replay_camera_edit.c`):
    timeline, name panel, settings, keys, and the preview (the stage through the
    frame's camera, OKE boxes with team flags); leaving the result screen with unsaved
    frames asks first.
- **Why:** owner asked for every remaining Replay step ("do them all").
- **Real or guess or not tested:**
  - frames, director, camera types, editor layout, keys and strings: real (export, see
    battle.md "The replay camera" and "The camera editor")
  - the border test, the port's heading as the facing: stand-ins
  - slide animations, the boxes' lighting, a dead OKE's fade: not ported
  - `ctest -R "battle_camera|battle_replay"`, cloud screenshots against the owner's
    PPSSPP editor shots; Windows: not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, play a battle
  to its end, triangle, Start Replay: the camera cuts between the frames (the log
  names each). Triangle again, Replay Camera: the editor; move, lengthen and change a
  frame, cross, then circle on the result screen asks about unsaved changes.

## 2026-12-05: Replay folder window and the battle result panels

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-bmklc9`, d8fbc03 (PR 52)
- **What changed:**
  - Save / Load Replay Data: triangle (Select Folder) opens the game's folder wheel
    (`replay_folders.c`): the Replay Data folders on a turning wheel, New Folder, the
    picked folder becomes the save's folder number.
  - `savedata.c`: lists the `REPLAY<>` folders and makes a folder by number.
  - After a battle the port draws the game's result panels (`battle_result.c`): both
    teams' cards with HP bars and broken marks, names, emblem, average durability,
    WINNER / LOSER / DRAW; the Replay Menu dims them as the game does.
  - `oke_card_draw_record` draws a card from a battle record (not a saved card).
- **Why:** owner asked for every remaining Replay step ("do them all").
- **Real or guess or not tested:**
  - wheel places, ease, timings, parts, keys, panels, places, strings: real (export,
    see battle.md "The folder window" and "The result screen")
  - the 1 s port banner before the panels, when the folder window opens by itself:
    guesses / stand-ins
  - enemy emblem, Rating / Time lines: not ported
  - `ctest -R savedata_roundtrip` covers folder make and list; cloud screenshots
    checked against the owner's PPSSPP Replay Menu shot; Windows: not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, win or lose a
  battle: the result panels show; triangle dims them under the Replay Menu. Save Replay
  Data > triangle: the folder wheel; left / right turn it, circle picks, New Folder
  makes one.

## 2026-12-05: OKE Configuration's Snapshot

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-chftjz` (not merged)
- **What changed:**
  - The top menu's Snapshot works (was "isn't ported"). It is the game's way to frame
    the OKE card's own icon picture, not a photo saved to a file. The menu and the card
    window hide, the title band says "Snapshot", the key guide shows "Rotate / Move /
    Zoom In / Zoom Out / Change Background / Reset", a grey square marks the part that
    becomes the icon and the OKE is drawn from the icon's camera.
  - Controls: stick turns, d-pad moves, L zooms in, R zooms out, triangle changes the
    grey, square resets, circle keeps it (the card picture is taken again), cross leaves
    without saving.
  - The card picture now uses the card's zoom and move words too (they were ignored).
  - After the owner's PPSSPP shots: the Snapshot window (`FUN_08a77008`): everything round
    the icon square darkened (black at half alpha), a white outline round the square
    and a white cross at its middle.
- **Why:** the owner found Snapshot logging "isn't ported".
- **Real or guess or not tested:**
  - what the mode does, the buttons, steps, limits, sounds, the square, the strings and
    the card fields: real (export: `FUN_088be640`, `FUN_088bf2f8`, `FUN_088bcdac`,
    `FUN_088bd2a4`, `FUN_088fde78` mode 3, `FUN_088fd7f0`, `FUN_08a772b4`..`FUN_08a773f4`)
  - which way the d-pad moves the picture on screen: checked against the owner's PPSSPP
    shot (right moves the OKE left)
  - the help line keeping the item's help text during Snapshot: checked against PPSSPP
  - the window's fade-in: not ported (drawn at full alpha)
  - `chexa-snapshot-cam-test` passes; cloud screenshots of the screen, zoom, turn and the
    new card picture look right; full ctest passes except the known partial-disc fails
  - compared with PPSSPP: layout, darkening, outline, cross, help line and d-pad
    direction match the owner's 3 shots (different OKE, so the exact framing isn't
    compared); on Windows: not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle Mode
  (with Snapshot bought in the Shop, or the F1 menu's "Unlock all Shop items" and buy it)
  > OKE Configuration > Snapshot. Turn with the stick, move with the d-pad, zoom with
  L / R, triangle for the grey, circle: the card window's picture shows the new framing.
  Cross instead: the picture stays as it was.
- **Docs updated:** `docs/screens.md` ("Snapshot", card picture), `docs/DESIGN.md` (plan),
  `README.md`.
- **Known gaps:** the top menu's own "Rotate Camera" key guide (the code shows one; the
  port draws none, not checked against PPSSPP).

## 2026-12-05: Battle replays, step 2 (Save / Load Replay Data, System Menu Replay)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-bmklc9` (not merged)
- **What changed:**
  - New `src/game/replay_files.c` / `.h`: the game's `CReplayFileWnd` screen for Save
    Replay Data and Load Replay Data (file rows, New Data, the cursor, both teams of the
    row under the cursor, scroll bar, key guide, help lines, and the messages: create
    the folder?, created, saved, overwrite?, delete?, no folder / no data).
  - `savedata.c`: the replay kind (`SAVE_REPLAY`, folders `ULJM05698REPLAY<n>`, the
    folder number at the shared block's +0x481EC, files of any size), making an empty
    folder, deleting a file. `src/platform/savedata.c`: MAKEDATA with no file name
    makes the folder alone.
  - `replay.c`: the replay file format (the port's own record behind the game's names).
  - `battle.c`: the Replay Menu at the top left (owner's PPSSPP shot); Save Replay Data
    works; a replay from the System Menu returns to it.
  - `battle_menu.c`: System Menu > Replay opens the game's popup (Play Replay, Convert
    to Low / S. / H. Res.); Play Replay opens Load Replay Data and plays the file.
  - `team_card.c`: the replay screen's team panel.
  - Sound fix: closing a sound bank now stops every voice still reading it
    (`psp_sas_release_data`); a replay that ended one second in crashed the sound
    thread.
  - Tests: `battle_replay` sends each record through a file's bytes; `savedata_roundtrip`
    makes a Replay Data folder, saves, lists, reads back and deletes a file.
- **Why:** the owner's report that Replay isn't ported (step 2 of 4), with the owner's
  11 PPSSPP shots as the reference.
- **Real or guess or not tested:**
  - folder and file names, folder number, strings, help lines, title colours, row /
    cursor / text / date / panel / scroll bar / key guide places: real (export)
  - the message box size and button places, the panel width (0xCC), the popup width
    (0x80): measured on the owner's PPSSPP shots
  - "Close" drawn as text on a dark button (no picture found): port's stand-in
  - the file contents: port's own (a PSP replay can't be played, nor the other way)
  - the folder window (Select Folder) and the movie conversions: not ported
  - on Windows: not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`. Fight any
  battle to the end, press triangle on the result screen, pick Save Replay Data: with
  no folder yet it asks to create one (Yes), then circle on New Data saves
  `REPL1.CHE` ("Replay Data saved."). Then System Menu > Replay > Play Replay: the
  file is listed with its date and both teams on the right; circle plays it, and the
  System Menu comes back at its end. Square on a file asks to delete it.
- **Docs updated:** `docs/battle.md` ("Saved replays"), `docs/screens.md` (System Menu
  Replay row, Replay Data save kind), `docs/DESIGN.md`, `README.md`.
- **Known gaps:** the folder window (triangle), the Replay Camera editor, the movie
  conversion, the per-second OKE data; the Total Play Time window on the System Menu.

## 2026-12-05: Customize Music (System Menu)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-u8n47s` (not merged)
- **What changed:**
  - The System Menu's Customize Music opens the game's window (`src/game/bgm_custom.c`,
    CBgmCustomWnd): the three play lists (Battle Mode, OKE Configuration, battles) with
    what each plays, and a track list to tick tracks (triangle), listen (square), keep
    (circle) or cancel (cross). Triangle on a list with 2+ tracks changes Repeat /
    Shuffle / Random.
  - The choices go into the save's BGM Player settings (new setters in `savedata.c`)
    and the lists are rebuilt at once (`music.c`); keeping the Battle Mode list fades
    the music out over 0.2 s and starts the new list.
  - Software Setup now plays the OKE Configuration list (`music_design`, FUN_0888d9d4;
    Story Mode plays row 0x11) and Battle Mode's list again when it closes. Before,
    the port never played that list.
  - New test `chexa-bgm-custom-test` (CTest `bgm_custom`).
- **Why:** the owner's log showed `"Customize Music" isn't ported` (Shop item 0x1D
  unlocks the menu item).
- **Real or guess or not tested:**
  - window layout, input, strings, sounds, save words, list rebuild, format cycle, the
    0-or-1-ticked rule: real (export of FUN_08887bf4..FUN_0888c358, machine code at
    0x088891cc for the 0-or-1 branch)
  - Software Setup playing list 1: real (CSoftDesignFlow FUN_08a789fc calls FUN_0888d9d4);
    the menu music starting again when Software Setup closes: guess (the Battle Mode
    flow re-initialising, FUN_088377e8, calls FUN_0888d2ac)
  - stencil text inside the cursor bar, the cursor's breathing and the list's slide
    while scrolling: not ported (the port draws the cursor's row white and jumps)
  - compared with PPSSPP: **not tested** (no PPSSPP shot of this screen yet); on real
    Windows: **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start the port,
  Continue a Battle Data file that has Customize Music (buy it in the Shop, or tick
  "Unlock all Shop items" in F1 > Port features), System Menu > Customize Music.
  Circle on "Battle Mode", tick two tracks with triangle, circle: the left shows
  "Repeat Play (3 Songs)" and the menu music changes. Square on a track plays it.
  In the cloud: `ctest -R bgm_custom` (needs the disc).
- **Docs updated:** `docs/screens.md` ("System Menu", new "Customize Music", "Music",
  "Next"), `docs/DESIGN.md` (plan), `README.md`.
- **Known gaps:** no PPSSPP comparison yet; the Total Play Time window and the two
  windows the game hides during this screen aren't ported anyway.
## 2026-12-05: Deep bone chains on OKE models (Moonlight's launcher, arm and gun)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-2866bu` (not merged)
- **What changed:**
  - OKE models draw each part under one matrix push that walks its bone chain from the
    root, instead of one push per bone level (`src/game/okemodel.c`, `draw_bone`; the
    battle's motion skeleton uses the same code).
  - libgum counts pushes that found the stack full (`gum_push_misses`, port-only,
    `src/platform/gu.c`).
- **Why:** the owner's PPSSPP shots of Moonlight with Weapon 3 = Flying Decoy: the
  launcher box stands on top of the dome; in the port only its top showed through. The
  model matrix stack holds 8 matrices (`render.c`); Moonlight's chain body > turret >
  arm > forearm > hand > gun ran past it, the push did nothing, and the pop after it
  dropped the turret's place, so every bone drawn after (right arm, Weapon 1 gun,
  Weapon 3 launcher) sat 0.64 too low.
- **Real or guess or not tested:**
  - the cause: real (printed the matrix each bone was drawn with: bone 17 at y 5.66
    instead of 6.30; the data puts the launcher's foot on the dome's surface)
  - Moonlight's launcher now stands on the dome in cloud screenshots, as in PPSSPP: real
  - Norlander, Blockhead and Nidhogg (deep chains too) also change; Nidhogg's tail is
    now one chain instead of pieces stacked under the body. Not compared with PPSSPP
  - Sem (shallow chains) draws pixel for pixel the same as before: real
  - the weight: the owner's same build shows 9194 kg in the port and in PPSSPP, so the
    earlier gaps came from different builds in the two saves (real)
  - on Windows: not tested
  - `chexa-oke-view-test`: draws all 37 bodies (pose and motion skeleton) with two outer
    pushes; no push finds the stack full (it found 32 before the fix)
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then OKE
  Configuration > Hardware on Moonlight with Weapon 3 = Flying Decoy: the olive launcher
  box stands on top of the dome, in front of the antenna. Rotate the camera: the right
  arm and the Weapon 1 gun hang at the same height as the left side.
- **Docs updated:** `docs/graphics.md` (libgum's matrix stack and OKE models), STATUS.md.
- **Known gaps:** `gmo.c`'s own bone drawing still pushes per level (not checked);
  Norlander, Blockhead and Nidhogg not compared with PPSSPP.

## 2026-12-05: Battle lights (OKEs and ground lit, polish shines in battle)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-w9edl7` (not merged)
- **What changed:**
  - `terrain.c` reads each stage's lights from its parameter file (ambient at 0xF0, two
    directional lights at 0x100), `terrain_lights()`.
  - `battle.c` applies each OKE's polish level to its model and draws the OKEs with GE
    lighting on: the stage's ambient and lights (`oke_lights_on` / `oke_lights_off`).
  - The ground's vertex shading now uses the stage's ambient and lights (ambient +
    diffuse x max(N.L, 0)) instead of the old 0.45 + 0.55 x N.L stand-in.
  - Logs: `[battle] OKE n: polish level m`, `[terrain] map nn lights: ...`.
  - New test `stage_lights` (map 01's light values).
- **Why:** the owner asked for the polish shine and the game's shading in battle after
  PR 43 (the battle drew its models unlit).
- **Real or guess or not tested:**
  - the file layout, the lights' type and colours, the global ambient, the OKE draw
    pushing the lights: real (export: `FUN_0886936c`, `FUN_08924f50/60`,
    `FUN_08b17cf4`, `FUN_08b17ccc`, `FUN_08b214d4`, `FUN_08a6a074`, `FUN_08b180c0`)
  - ground: the game lights the land with the GE (`FUN_08927090`), but its vertex
    colours and the material state there aren't read: white is assumed (guess). The
    desert ground is still darker than in PPSSPP (about 100 vs 140 in the red channel),
    as before this change: the cause is not found (not the lighting)
  - scenery, sky, distant models: drawn unlit as before; not traced
  - not ported: battle-end dimming, the OKE fade's ambient alpha
  - 3v3 desert battle in the cloud: GE command time up about 0.3-0.5 ms a frame, raster
    the same (cloud timings are noisy)
  - full ctest passes except the four known partial-disc fails
  - on Windows: not tested
- **How to test:** start any battle with an OKE whose polish is level 5 (OKE
  Customization > Polish): its painted parts show a white shine on faces turned up
  towards the sun; at level 1 none. Every OKE is shaded (darker on faces away from the
  light) on every map.

## 2026-12-05: Battle replays, step 1 (record every battle, Start Replay)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-bmklc9` (not merged)
- **What changed:**
  - New `src/game/replay.c` / `replay.h`: every battle is recorded (its setup, each
    OKE's record, the seed, and every battle step's length and pad).
  - `battle.c`: on the result screen, triangle opens the game's Replay Menu (title
    0xDD, Start Replay / Save Replay Data / Replay Camera, help 0xE1-0xE3, key guide
    0xD3). Start Replay runs the battle again from the record; End Battle in the battle
    menu stops it; at its end the result screen comes back. Save Replay Data and Replay
    Camera are greyed (later PRs).
  - `chexa-battle-test --replay` and the ctest `battle_replay`.
- **Why:** the owner's report that Replay isn't ported (System Menu > Replay, step 1 of 4).
- **Real or guess or not tested:**
  - the game re-runs the battle from recorded pad input and the seed (CReplayCenter,
    CReplayController, ControllerSet): real (export)
  - the menu's strings, parts 0xC / 0xD / 0x85, title colour 4, triangle on state 2,
    cross / circle handling: real (export)
  - the key guide's and the menu's places on the screen: guess (no PPSSPP shot yet)
  - recording step lengths instead of fixed 1/30 s updates: port's own (its battle runs
    one step per drawn frame)
  - replays stay in step: real for the port's battle (ctest `battle_replay`, six team
    battles step by step; cloud Story mission 39: 628 of 628 steps, "the same as the
    battle"); a record from another port build may play out differently
  - on Windows: not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then in Battle
  Mode or Story Mode fight any battle to the end. On the WINNER / LOSER screen press
  triangle: "Replay" title and three buttons; circle on Start Replay plays the same
  battle again (the OKEs move exactly as before); at its end the result screen comes
  back. Cross closes the menu; circle on the result screen goes on as before.
- **Docs updated:** `docs/battle.md` (new "Replays" section, not-ported lists),
  `docs/DESIGN.md`, `docs/screens.md` (System Menu Replay row), `README.md`.
- **Known gaps:** Save Replay Data, System Menu > Replay (Play Replay list), the Replay
  Camera editor and the movie conversion aren't ported; the `+0x288` rule that hides
  the menu isn't followed; the per-second OKE data isn't kept yet.

## 2026-12-05: Settings menu round 2: rebinding, audio, pause, texture options

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:**
  - The F1 / START + SELECT menu **pauses the game** while open (on by default;
    General > "Pause the game while this menu is open"). The display clock leaves the
    paused time out and the audio device pauses.
  - **Controls page rebinds** keys and gamepad inputs (click a binding or +, press the
    new one; Remove; Escape cancels), plus stick-moves-D-pad, deadzone and "Restore the
    default controls". Live at once, saved to `controls.ini` when the menu closes.
  - New **Audio** page: master, music, effects, mute, mute in the background, audio
    driver (next start). New `[audio]` section in `settings.ini`.
  - **Graphics:** aspect ratio (PSP's / 16:9 / 16:10 / 4:3, stretches the same
    picture), and a Textures section: texture filtering (game's / always nearest /
    always bilinear), trilinear filtering, PSP dithering (on = as the PSP).
  - The GE now does the PSP's **dithering** (DTE, the DITH1-4 matrix) when the game
    turns it on and draws into a 16-bit buffer. Before, it was ignored.
  - Not added, on purpose: an FPS cap of 30 (the game's `dt` comes from the display's
    frame interval and battles step once a frame, so it would change battles) and HUD
    scaling (the HUD is part of the one 480 x 272 picture).
  - Plan for internal resolution / supersampling AA / anisotropic filtering written in
    `docs/DESIGN.md` ("Planned: a high-resolution renderer"); nothing built yet.
- **Why:** the owner asked for all three follow-ups (rebinding, audio, pause) and more
  graphics options from their list.
- **Real or guess or not tested:**
  - the dither matrix registers (0xE2-0xE5, signed 4-bit, added before the 16-bit
    write) and DTE: real for the PSP's GE (as PPSSPP documents and does); whether this
    game turns DTE on at all: **not tested** (no disc in the cloud; the log line
    `[ge] the game draws with dithering on` will say)
  - texture filter override, trilinear, dithering: tested on test drawings
    (`chexa-gu-test`, 1 and 4 threads)
  - pause, rebinding (keyboard and virtual gamepad), controls.ini written on close,
    pause off lets the game run: tested (`chexa-overlay-input-test`)
  - settings.ini new keys: tested (`chexa-settings-test`)
  - audio levels and pause with real sound, the look of the texture options in the
    game, aspect ratio in a real window: **not tested** (cloud has no disc or sound)
  - full ctest: 51/51 pass (disc tests skipped). The Windows exe compiles (MinGW) and
    imports only SDL3 and system DLLs. On Windows: **not tested**
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start with
  `run.bat`, press F1. General: the game stops behind the menu (music too) and resumes
  on close. Audio: lower Music, hear the music drop. Controls: click Z next to
  circle, press M, close the menu: M confirms. Graphics > Textures: Always smooth blurs
  textures; Trilinear smooths the battle ground in the distance.
- **Docs updated:** `docs/mod-features/settings-overlay.md`,
  `docs/mod-features/controls-and-rebinding.md`, `docs/mod-features/README.md`,
  `docs/DESIGN.md`, `README.md`.
- **Known gaps:** high-res renderer (internal resolution, AA, anisotropic) is only a
  plan; "level of depth" from the owner's list is waiting for the owner to say what
  they mean.

## 2026-12-05: OKE Customization polish shine and Polish window

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-w9edl7` (not merged)
- **What changed:**
  - The GE now does lighting (`src/platform/ge.c`): ambient, diffuse and specular per
    vertex, the four lights, colour material, and the separate specular colour added
    after the texture. New libgu calls: `sceGuLight`, `sceGuLightColor`,
    `sceGuLightAtt`, `sceGuModelColor`.
  - `gmo.c` reads the materials' ambient, specular (with power) and emission records
    and sends them while lighting is on.
  - `okemodel_set_polish`: the card's polish level gives every painted material the
    game's specular colour and power. The design viewer (`oke_view.c`) draws the model
    with the game's light from the camera, so level 5 shines and level 1 doesn't.
  - The Polish window: the red outline marker (was a white fill) sliding over 0.2 s,
    "Lv" and the level in the game's number pictures (was plain text).
- **Why:** the owner's PPSSPP comparison of OKE Customization at polish 1 and 5: the
  port's model looked the same at every level.
- **Real or guess or not tested:**
  - polish tables, which materials take them, the light (type, colours, place at eye -
    look-at), the separate specular mode: real (export + machine code of
    `FUN_088fd7f0`, `FUN_08859da8`, `FUN_08a6c3f0`, `FUN_08b64170`)
  - the global ambient being white in the viewer: real-ish (the light user's default
    and the GE init set 0xFFFFFFFF; no other write found), and the unlit look at level 1
    matching PPSSPP supports it
  - lighting in world space with H = L + (0, 0, 1): as PPSSPP does; real hardware not
    checked
  - lit alpha: the port keeps the diffuse alpha (its emblem and fade changes use it);
    the game uses the ambient alpha (guess that it never differs here)
  - the marker box: real (`FUN_08ae3fbc`); its line ends leave a 1-pixel tail at the
    bottom right in the port, PPSSPP (upscaled) shows none: not sure which is right
  - `chexa-gu-test` (lighting case) and `chexa-oke-view-test` (polish case) pass; full
    ctest passes except the known partial-disc fails
  - on Windows: not tested
- **How to test:** OKE Configuration > OKE Customization > Polish, press right to
  level 5: the model gets a white shine on the faces turned to the camera, which moves
  as you rotate with the stick; at level 1 there is none. The marker is a red box.
- **Docs updated:** `docs/graphics.md` (lighting), `docs/screens.md` (OKE
  Customization, the polish on the model), `docs/battle.md`, `docs/coverage.md`, README.
- **Known gaps:** battle models are still unlit, so no polish in battle; the Snapshot
  screen isn't ported.

## 2026-12-05: The equipped weapons show on the OKE model

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-2866bu` (not merged)
- **What changed:**
  - The OKE model now shows the weapon that is fitted: each body has a bone per weapon
    slot (the `WEAPON2` lines of `okeedit/<body>.txt`) and up to 50 weapon shapes in its
    model (`part-WA01` .. `part-WE10`). A table in the EBOOT (`0x08bd2fe0`) picks the
    shape for the weapon's type, body and slot (`FUN_0885a8bc`, `src/game/okemodel.c`,
    `okemodel_set_weapons`).
  - A model starts with its body file's `!EQUIPMENT` default weapons; OKE Configuration
    (and the OKE card's picture) then puts the card's weapons on (`oke_view.c`).
  - `tools/chexa_pack.py` takes the game folder from `CHEXA_USRDIR` (for the cloud).
- **Why:** the owner's PPSSPP shots: swapping Weapon 1 between Nobelium Shell, Gallium
  Beam Gun and 215 mm Shell changes the gun on the model; the port always drew the same one.
- **Real or guess or not tested:**
  - the shapes, the table and the bones: real (read from the code and the machine code of
    `FUN_08a6af0c` / `FUN_08a6ac8c`); Sem with those three weapons matches the owner's
    PPSSPP shots in cloud screenshots
  - an empty slot keeps the last shape: real (the code skips it)
  - battle shows the body's default weapons, not the card's: what the code says, not
    checked against PPSSPP
  - the weight total: the port's sum is the game's function for function
    (`FUN_089edebc`); the 100 kg difference in the owner's shots is not explained yet
  - on Windows: not tested
  - `chexa-oke-view-test`: every body, slot and weapon (2034 shapes, 16 the model lacks
    on the nh body, kept as the game does) passes
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then OKE
  Configuration > Hardware > Weapon 1 on a Sem: fit Nobelium Shell (short assault gun),
  Gallium Beam Gun (long thin gun) and 215 mm Shell (thick cannon); the gun on the model
  changes each time.
- **Docs updated:** `docs/screens.md` (The OKE beside the menus), README.
- **Known gaps:** battle not compared with PPSSPP; weight difference not found.

## 2026-12-05: Specify Range 3D views and the info panel's range picture

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-53mcmk` (not merged)
- **What changed:**
  - Specify Range (Polar / Cartesian) is now the game's full-screen 3D view
    (`soft_range_draw` in `src/game/soft_angle.c`): the compass or square floor, the
    distance labels for the range's zoom level (50m / 100m ... 400m / 800m), the range as
    a yellow-to-red sector or box, the card's OKE, the game's camera that backs off as
    the range grows (eased over 1/3 s), and the Long / Short / Direct. / Width or
    Breadth / Height / X Loc. / Y Loc. window at the top right.
  - The parameter screen's info panel draws the range picture (fan or box on
    `sd_csys0`), the orange frame while the cursor is on Specify Range, and the four
    values, in place of the "Specify Range / Polar Coordinate System" text.
  - `gmo.c`: a whole-model colour (`gmo_set_tint`) for the floor's grey and fades.
  - The old flat stand-in range window is gone.
- **Why:** the owner's PPSSPP comparison shots of Assess Battle Area's Specify Range.
- **Real or guess or not tested:**
  - models, levels, camera, colours, value window, info panel: real (read from the
    code; compared with the owner's PPSSPP shots in cloud screenshots)
  - the floor's shade at higher levels is a little lighter than PPSSPP (the model colour
    applied as a multiply: a guess); the cross-fade's per-frame alpha: the port's
  - on Windows: not tested
  - `chexa-chip-face-test` adds the range levels against the shots (98 m, 115 m, a 200 m
    box at 185 m) and three Assess Battle Area face checks; full ctest passes except the
    known partial-disc fails (io_disc, story_steps, music_decode)
- **How to test:** Edit Chips, place Assess Battle Area (Conditional Branch page), choose
  Specify Range > Polar Coordinate System: a 3D compass with a yellow-red sector and the
  value window top right; up / down change Long and the rings relabel (50m/100m to
  100m/200m) as the camera backs off. Cartesian shows the square grid and a box.
- **Docs updated:** `docs/screens.md` (Range editor, Software), README.
- **Known gaps:** the Specify Range popup's place and look (PR 3, with the other popups);
  the stick's ease.

## 2026-12-05: Move Reticle screens and chip-face pictures

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-53mcmk` (not merged)
- **What changed:**
  - Chip faces: the scan range pictures (a white fan or box over glyph 0x6F / 0x70 with
    the far and near distances, "100M 0M") on the scan, judge and fire chips, and the
    direction / elevation dials on Select and Fire and Move Reticle (`oke_soft.c`).
  - Specify Direction / Specify Elevation are now the game's full-screen 3D views
    (new `src/game/soft_angle.c`): the compass models from `parts/soft/gmo/`, the
    arrow, the card's OKE, the game's camera, and the value box ("Direct. 10°").
  - `gmo.c` decodes TIM2 pictures inside GMO files (the compass labels).
  - The parameter screen's info panel draws the game's angle pictures and labels,
    and sits at x -4 as the game's (`oke_param.c`).
  - Titles (CSoftString 0x25-0x27) and key guides (0x1A3-0x1AD) of the value,
    direction and elevation windows, placed as `UpdateKeyGuide` does.
- **Why:** the owner's PPSSPP comparison shots of the Move Reticle editor and the
  chip picker.
- **Real or guess or not tested:**
  - range pictures, dials, 3D views, value box, titles, guides: real (read from the
    code; compared with the owner's PPSSPP shots in cloud screenshots)
  - on Windows: not tested
  - `chexa-chip-face-test` (3 new dial cases) passes; the full ctest passes except the
    known partial-disc fails (io_disc, story_steps, music_decode)
- **How to test:** Software > Edit Chips, place a Move Reticle chip, open
  Specify Direction: a 3D compass with FRONT / RIGHT / LEFT / BACK, 25m / 50m, a yellow
  arrow and the OKE; left / right turn the arrow. The Conditional Branch picker's scan
  chips show a small fan with "100M 0M".
- **Docs updated:** `docs/screens.md` (The chip areas, Direction / elevation), README.
- **Known gaps:** the stick's camera rotation isn't ported; the info panel's range
  pictures (`FUN_08a044d0`) are still text; the value box is about 1 px taller than
  PPSSPP's.

## 2026-12-05: START + SELECT opens the settings menu, portable install, Shop locked by default

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-wpf71j` (not merged)
- **What changed:**
  - **START + SELECT** pressed together on a gamepad opens and closes the F1 settings
    menu; the Guide / Home button no longer does. F1 stays on the keyboard. So the game
    never acts on that press, a lone gamepad START or SELECT is held back up to 100 ms
    for the other one (`controls_menu_combo` in `controls.c`); held alone longer it is
    the game's, a quick tap still reaches the game. The menu's Close button now reads
    "Close (F1 / START+SELECT)".
  - **Portable install:** `settings.ini`, `controls.ini` and the saves now live in
    `data\` next to `chexa-pc.exe` instead of `%APPDATA%\chexa-pc` (new
    `src/platform/portable.c`). Paths in `settings.ini` are read from the exe's folder;
    the folder picker stores a folder inside the port's folder as relative (`disc`) and
    one elsewhere on the same drive without its letter (`\psp\chexa`). Game files are
    also looked for in a `disc\` folder next to the exe before run.bat's
    `C:\psp\chexa`. **Old data:** on Windows, the first start that makes `data\`
    copies the old `%APPDATA%\chexa-pc` settings.ini, controls.ini and saves into it,
    never over a file, and leaves the old folder untouched (the owner can delete it
    after checking). If `data\` can't be made, that run falls back to `%APPDATA%`.
    `CHEXA_DATA` names another data folder; `CHEXA_SETTINGS` / `CHEXA_CONTROLS` still work.
  - **Shop:** the owner reversed the earlier decision. The Shop is now the game's by
    default; the "Keep the Shop locked" option is gone and a new **Unlock all Shop
    items** checkbox (Port features, off by default; `unlock_shop` in settings.ini;
    `--unlock-shop`) unlocks everything when on. `--shop-locked` and an old
    `shop_locked` line are accepted and ignored. "Unlock every chip and part" is unchanged.
  - run.bat comment, the package README.txt and deploy_windows.sh's messages updated.
- **Why:** the owner asked for START + SELECT on the controller, a self-contained port
  that can live on a USB drive, and an opt-in Shop unlock.
- **Real or guess or not tested:**
  - the START + SELECT timing rules (combo fires once, game sees neither button, lone
    START after 100 ms, tap delivered, other buttons untouched): real (CTest
    `controls_mapping`)
  - START + SELECT through the real event pump with SDL's virtual gamepad opens and
    closes the menu, the game never sees the combo's START / SELECT, Guide no longer
    toggles: real (CTest `settings_overlay_input`)
  - relative / drive-less paths, Windows and Linux rules, the drive letter changing,
    the copy never overwriting and leaving the old folder alone: real (CTest
    `portable_install`, run on Linux with Windows-style paths)
  - `unlock_shop` off by default, read / written, old `shop_locked` ignored: real
    (CTest `settings_file`); the unlock itself unchanged (`oke_parts`, needs the disc,
    not run in the cloud this time)
  - all 51 Linux tests pass (the disc tests skip, no game files in the cloud): real
  - the Windows exe compiles and imports only SDL3.dll and system DLLs (no libstdc++ /
    libgcc): real (cloud MinGW build; FFmpeg's download is blocked in the cloud, so
    built without it)
  - the 8BitDo Pro 3's Start + Select on Windows, the 0.1 s delay feeling fine in
    battle (START pauses there), the migration from `%APPDATA%` on the owner's PC,
    running from a USB drive with another letter, the folder picker's short paths on
    Windows: **not tested**
  - the Shop locked by default in a running game: **not tested** (one-line change in
    `start_mode`; no disc staged)
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then on Windows
  double-click `run.bat` in `C:\chexa-pc-windows`. A `data` folder appears there with
  your old settings.ini and saves copied in (log: `[data] first start of this install:
  copied N file(s)`). Press Start + Select on the 8BitDo: the menu opens, the game
  doesn't pause or open its menu. Port features shows "Unlock all Shop items",
  unticked. Linux: `ctest --test-dir build/pc-m32 -R "controls|settings|portable"`.
- **Docs updated:** `docs/mod-features/portable-install.md` (new),
  `docs/mod-features/settings-overlay.md`, `shop-unlocked.md`,
  `controls-and-rebinding.md`, `command-line-options.md`, the mod-features README,
  `docs/controls.md`, `docs/windows.md`, `docs/DESIGN.md` ("The portable install"),
  `README.md`.
- **Known gaps:** the combo isn't rebindable (it follows whatever pad buttons are bound
  to START and SELECT); no combo on the keyboard (F1 there).

## 2026-12-05: The F1 settings menu (PC overlay) and settings.ini

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-7ouiyv` (not merged)
- **What changed:** a PC settings menu over the game, opened with **F1** or the
  gamepad's **Guide / Home** button, drawn with Dear ImGui (downloaded at configure
  time by `cmake/imgui.cmake`, not kept in the repo). Laid out like the owner's
  reference (Ship of Harkinian): tabs along the top (Settings, Port features), pages
  down the left (General, Graphics, Controls, Folders; Features), blue widgets, titled
  sections, Close and Quit on the right. Settings: fullscreen (also **F11**), picture
  filter (sharp / smooth / pixel art), fit (keep shape / whole-number / stretch),
  vsync, FPS counter, SDL renderer, raster threads, window size, the disc / saves /
  EBOOT folders (with Browse), unlock-all, shop-locked, battle hints, and the menu's
  opacity and size. They are saved in `settings.ini` next to `controls.ini`. New options
  `--default-disc` (run.bat now uses it, so the menu's disc folder can win),
  `--settings-menu PAGE` and `--window-shot N FILE`. While the menu is open the game
  sees no buttons; Escape closes the menu instead of quitting.
- **Why:** the owner asked for a PC-native overlay settings menu (their PDF and
  screenshots).
- **Real or guess or not tested:**
  - settings.ini read / write / bad lines: real (CTest `settings_file`)
  - the menu draws, every page: real (cloud screenshots, offscreen SDL, software
    renderer; CTest `settings_overlay`)
  - F1, Guide, Escape, F11 and no keyboard or gamepad input reaching the game while
    the menu is open: real (CTest `settings_overlay_input`, SDL's virtual gamepad)
  - all 50 Linux tests pass: real (cloud, no game files, so the disc tests skip)
  - the Windows exe compiles and links with no new DLL (libstdc++ static): real (cloud
    MinGW build without FFmpeg). Running it on Windows: **not tested**
  - first Windows run failed: "libstdc++-6.dll was not found". Cause: the owner's
    `build/win32` was configured before this branch, and the toolchain file's
    `-static-libstdc++` only reaches a build folder on its first configure. Fixed by
    setting the static runtimes in `CMakeLists.txt` (reproduced in the cloud with an
    old build folder: the exe imported libstdc++-6.dll before, not after), and
    `build_windows.sh` now stops if the exe needs a MinGW runtime DLL: real
  - filter, fit, vsync, fullscreen on a real monitor; the folder pickers; the renderer
    choice; the 8BitDo's Home button reaching SDL as Guide: **not tested**
  - the menu over a running game (title or battle): **not tested** in the cloud (no
    disc staged); only over the empty window
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start the game
  with `run.bat`, press F1: the menu opens over the game. Try each page; close it (F1,
  Escape or Close) and check `%APPDATA%\chexa-pc\settings.ini`. Linux:
  `ctest --test-dir build/pc-m32 -R settings`.
- **Docs updated:** `docs/mod-features/settings-overlay.md` (new), the mod-features
  README, `command-line-options.md`, `window-and-scaling.md`,
  `controls-and-rebinding.md`, `docs/windows.md`, `docs/DESIGN.md` ("The port's
  settings menu"), `README.md`.
- **Known gaps:** rebinding inside the menu, audio settings, pausing while open; no
  internal resolution, widescreen, MSAA or frame interpolation (the software GE draws
  at 480 x 272; see DESIGN.md). The WSL 32-bit Linux build needs
  `tools/setup_pc_deps.sh` run again for the 32-bit libstdc++, or it builds without the
  menu.

## 2026-12-05: Emblems on the OKE model (clear emblem colour, table address)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-apvb4x` (PR 37, not merged)
- **What changed:**
  1. A shown emblem place now sets its materials' colour to 0xFFFFFFFF, as the game
     does (FUN_08a6b464 -> FUN_08b091e8; a hidden place gets colour 0). On bodies 5,
     23 and 24 the model files give the emblem materials colour 0x00FFFFFF (alpha 0),
     so the port drew them fully clear: no emblem on those bodies at all, in OKE
     Configuration, the Emblems close-ups, the snapshot and battle. New
     `gmo_set_material_color` / `gmo_material_color`.
  2. The emblem-place table (0x08c2b65e, bodies 31, 34, 35, 36) was read from a wrong
     address (0x0042F79E, right is 0x0042765E), so it matched no body. Only bodies 35
     (gs) and 36 (gaz) change: their eight emblem materials now all show (before,
     five never did).
- **Why:** the owner saw no emblem on several bodies (the biped, the hover and the
  four-legged crab shapes: bodies 5, 23, 24). Card 01's first body (8) had its emblem
  on places 2 (top) and 3 (back) only, which the front view doesn't show; that one was
  drawing correctly.
- **Real or guess or not tested:**
  - alpha-0 emblem colours on bodies 5, 23, 24 (all four paints), and none elsewhere:
    real (read from every body's model files in the cloud)
  - the game's show/hide colours: real (FUN_08a6b33c / FUN_08a6b464)
  - emblem now drawn on bodies 5, 23, 24: real (cloud screenshots, OKE Configuration)
  - table address and contents: real (read from the EBOOT)
  - the layer flags the game also sets on a shown place (0xC000, FUN_08b63024 /
    FUN_08b63064) are not ported; their meaning is unknown (guess: no visible effect)
  - Placement toggles with Circle and Cross leaves (FUN_088cdbec masks 0x2000 /
    0x4000); the game's own key guide (CHardString 0xC1) says "x On / Off". PPSSPP's
    behaviour: not tested
  - battle (same okemodel_set_emblem call): not tested in a battle
  - Windows build: not tested
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then pick a card
  with the biped, hover or crab body, OKE Configuration > Emblems > Placement, turn a
  place on with Circle: the emblem shows in the close-up and on the model. CTest
  `oke_view` checks bodies 5, 23, 24 and body 35's eight materials.
- **Docs updated:** none.
- **Known gaps:** the 0xC000 layer flags above.

## 2026-12-05: Faster drawing for battles with several OKEs (raster threads)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-h01js8` (not merged)
- **What changed:** the software renderer (`src/platform/ge.c`) is faster and now
  draws on several CPU threads. Hidden pixels no longer sample their texture, the
  mipmap level skips `log2f` when the texture is magnified, the per-pixel helpers are
  inlined, and each frame's shapes are queued and drawn in bands of 8 rows by up to 8
  threads. New option `--raster-threads N` (default: the CPU's threads, at most 8;
  `1` = the old one-thread drawing). `chexa-gu-test` takes `--threads N` and checks a
  buffer drawn into, read as a texture and drawn over in one list.
- **Why:** the owner saw heavy slowdown in battles with more than one OKE a side. In
  the cloud a 3-on-3 Desert battle ran at 18-19 fps with 41-45 ms of work a frame,
  nearly all of it the rasterizer, which had grown with the fog/rocks (PR 25) and
  mipmap (PR 27) changes.
- **Real or guess or not tested:**
  - cause (rasterizer time, not logic or chips): real, measured with `--perf` and
    `perf` in the cloud, and by building the commits before PR 25 and PR 27.
  - 3-on-3 Desert battle 18-19 fps -> 59-60 fps on 4 cloud threads: real (cloud).
  - same picture: real for every frame checked (3-on-3 battle, missions 21 and 41,
    Battle Mode menus, a Story Mode battle) with 1, 2 and 4 threads, byte for byte.
  - the speed on the owner's Windows PC: **not tested** (expected faster still: more
    and quicker cores). The Windows code compiles with MinGW in the cloud; the full
    Windows package couldn't be built there (FFmpeg download blocked).
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then from
  `C:\chexa-pc-windows` run `run.bat --perf`, start a 3-on-3 battle (Battle > Test
  Program, three OKEs on each side). The log's first lines say
  `[ge] rasterizing on N threads`; every 2 s `[perf] game:` should show about 60 fps
  and `0 late` or close. Run once more with `run.bat --perf --raster-threads 1` to
  compare (that is the old speed). `ctest -R gu_render` runs both renderer tests.
- **Docs updated:** `docs/graphics.md` ("Multi-OKE battles and the raster threads"),
  `docs/DESIGN.md` (Graphics), `docs/mod-features/raster-threads.md` (new),
  `docs/mod-features/README.md`, `docs/mod-features/command-line-options.md`.
- **Known gaps:** a primitive that textures from the buffer it draws into is drawn on
  one thread (rare). The window's own scaling (`SDL_Blit...Scale`, ~5% of a core on the
  main thread) is unchanged.

## 2026-12-05: Matchmaking card stacks (3D carousel)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-xkzexv` (not merged)
- **What changed:** the cards scrolled out of view in Select Match Card and Select Team
  now show as the game's stack of tilted cards below (and above) the list
  (`ui_card_stack_draw` in ui.c). Team Formation's and the Battle Arena's Select Team
  get it too (same list code). Matchmaking's Select Team got its scroll bar; Select
  Match Card draws its third row under the key guide as the game does.
  The green cursor frame on Select Team (Team Formation, Battle Arena, Matchmaking)
  no longer runs into the next card: it is as wide as the row - 1 and as high as the
  row pitch, 2 px above the card (it used the 0x70-high card picture).
- **Why:** the owner's PPSSPP shots show the stacks; the port had none. The owner saw
  the cursor frame overlap the 2nd card on Windows.
- **Real or guess or not tested:**
  - geometry (cylinder, 3 degree step, camera places, viewport, card pictures 0x2F1 /
    0x34 / 0x33, which cards are drawn and in what order): real, read from
    FUN_08aceeb4 / FUN_08acf2dc / FUN_08acf72c / FUN_08ad1948 and the Match Card copy
    FUN_08940eb4 / FUN_08943358; checked against the owner's shots (within 3 px).
  - which of the two maths routines is sine and which is cosine: worked out from the
    shots (the other way round puts the stack in the wrong place).
  - Team Formation / Battle Arena stacks: not compared with PPSSPP.
  - cursor frame: measured from the owner's PPSSPP shot (lines at y 14-15 and 116-117,
    x 189-190 and 463-464 for the first card); the port's now lands on the same pixels.
    The entered-team frame is 1 px off on the 2nd card (rows 0x68 apart in the port,
    0x69 in the shot).
  - Windows: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle Mode >
  Battle > Matchmaking > Select Match Card: a fan of card tops under the two cards, to
  their left. `chexa-card-stack-test -v` checks the places.
- **Docs updated:** `docs/matchmaking.md`.
- **Known gaps:** the stack's scroll ease and slide-in animations.

## 2026-12-05: Matchmaking screens

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-xkzexv` (not merged)
- **What changed:** Battle > Matchmaking now opens the game's Matchmaking screens
  (new `src/game/matchmake.c`): the top menu, Select Match Card (new / delete cards),
  Rules, Limited and its five limit lists, Match, Match Time, Map (Select Map with
  several maps, Map Size, Barricade and the off-map time), Damage Settings, Conditions,
  Select Team, View Match Chart (shuffle, Fixed Random Number Mode), Change Match Name,
  Transfer Match Data's menu and "Start battle?". The cards are kept in the Battle Mode
  save block, as the game keeps them. The popup list (`UiPopup`) can now scroll and mark
  rows, and its window can be drawn on its own (`ui_popup_frame`).
  After the owner's 16 PPSSPP shots: Rules' map window without its top, the game's
  number boxes (digits, arrows, "s"), popup row colours / heights / outside scroll bar
  (shared with the Test Program popups, which now mark their current value), Select
  Team's ENTRY stamp, the Transfer count window, Select Map's cursor and arrows
  (`battle_menu_draw_stage_arrows`), and the tournament tree with VICTORY.
  Second pass ("still different"): menu button text at x + 8 as the game's
  CTopMenuWnd (was 12, every sub menu), the league table (CLeagueWnd) with its cursor,
  the tree's lines with the game's shadow and colour, team boxes at x 2, the tree
  builder traced (same split as the port's).
- **Why:** the owner asked for all the Matchmaking screens. Matchmaking is an offline
  tournament / league between team cards, not network play (only string 0xC2 mentions
  wireless play).
- **Real or guess or not tested:**
  - menus, items, help strings, greying, popup lists and widths, card data and
    defaults, messages: real (read from `CMatchMakeMngr` and its windows).
  - places checked against the owner's PPSSPP shots; the measured-only parts (popup
    heights and colours, number box layout, tree boxes, byes) are listed as guesses
    in `docs/matchmaking.md`.
  - checked in cloud screenshots; not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle Mode >
  Battle > Matchmaking. Make a card in Select Match Card, change its rules, enter two
  teams in Select Team (triangle, then circle), look at View Match Chart.
- **Docs updated:** `docs/matchmaking.md` (new), `docs/screens.md`, `README.md`.
- **Known gaps:** Start Match's matches (CMatchMakeProgressMngr) don't run: "Yes" shows
  "Battle stopped..." (0x61). Transfer Match Data's file lists, the team rule check,
  installed cards, the card stacks, the PSP system keyboard look.

## 2026-12-05: Battle Arena screens match the game

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-r9ytdj` (not merged)
- **What changed:**
  - Battle Arena top menu: the chosen team's card at the top right and the
    opponent's info window (title BATTLE ARENA Bnn, name, Conditions, Enemy Info,
    Map, Victory Points, medal) at the bottom right, over a slideshow of the
    opponent's three pictures. The port's own panels are gone.
  - Select Opponent: the game's list window (12 rows, medals, scroll bar), the
    opponent's own help text, and the tall info window with Match Time and the map
    picture. Battle Mode lists B01..B50 (ids 50..99), Story Mode S01..S50.
  - Select Team: Team Formation's card list (shared through `team_card_list_draw`).
  - The arena battle now uses the opponent's barricade setting instead of always 1.
- **Why:** the owner's PPSSPP shots of the three screens differed from the port.
- **Real or guess or not tested:**
  - layout, strings, values, slideshow timing, list behaviour: real (read from
    `CBattleArenaMngr` and its windows in the export and machine code; strings and
    tables are read from the EBOOT). Checked in the cloud against the owner's shots.
  - cursor bar grey 0x6D6D6D: measured from the shot (guess at the source).
  - the info frame's middle piece tiling (top 4 rows of the texture): guess that
    matches the shot.
  - the empty team card having no number: guess.
  - Windows: not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle
  Mode > Battle > Battle Arena; open Select Opponent, move through the list, pick
  one, then Select Team; the member pictures on the team cards show the OKEs.
  `chexa-savedata-test` checks the medal reader.
- **Docs updated:** `docs/screens.md` (Battle Arena row).
- **Known gaps:** Story Mode unlock filter, the rules window (square), list
  slide animations, the 3D background, the VP and medal award after a win.

## 2026-12-05: Everything in the Shop unlocked by default (Battle Mode)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-j8vwgq` (not merged)
- **What changed:** when Battle Mode starts (new game, save loaded at the title, or the
  System Menu's Load Game), everything the Shop has for sale is bought for free: bodies
  14 and 33 (Hades, Nidhogg), the nine extra Battle Field maps, Customize Music and
  Snapshot. No Victory Points are spent. The Shop's code is unchanged and stays in the
  menu; anything put on sale later still sells there. New option `--shop-locked` turns
  the unlock off. Story Mode is not touched. New file `src/game/shop_unlock.c`; the
  Shop's Other-item effect is now `shop_apply_other` so the unlock reuses it.
- **Why:** the owner wants all Shop items available from the start, and the Shop kept
  for modding later.
- **Real or guess or not tested:**
  - what the Shop sells in a new Battle Mode game and what each Other item does: real
    (the game's new-game stock `FUN_08918d5c`, the Other table read from the EBOOT).
  - the unlock: tested in the cloud (`oke_parts` test, and a `--startup` run on a test
    save: the log shows 19 items unlocked, Shop opens and closes at once with nothing
    for sale; with `--shop-locked` the Shop shows 7 categories). Not tested on Windows.
  - Select Map showing the nine maps and Customize Music / Snapshot showing in their
    menus: follows from the code (same effect as buying them), not looked at in a shot.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, start Battle
  Mode, then Battle > Map > Select Map (the extra maps), OKE Configuration > Body list
  (Hades, Nidhogg), the System Menu (Customize Music), and the Shop (closes at once).
  `ctest -R oke_parts` checks it.
- **Docs updated:** `docs/mod-features/shop-unlocked.md` (new), its index
  `docs/mod-features/README.md`, `command-line-options.md`, `unlock-all.md`.
- **Known gaps:** a save made with the unlock keeps the items even with
  `--shop-locked`. The how-to for adding modded items to the Shop is not started.

## 2026-12-05: Shop screens matched to PPSSPP

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-66qhjt` (not merged)
- **What changed:**
  - Shop top menu and lists: the top-right window is now the game's Victory Points
    window ("Victory Points" and the points with a P), the same one as the Battle
    screen's.
  - Item lists: the game's window size (0xE0 x 0x8D) and frame borders, a dark cursor
    bar with white text, prices as the game's number pictures with the P unit (blue,
    white under the cursor), the game's scroll bar beside the list. Items the player
    can't afford are no longer greyed (the game doesn't).
  - Parts (Body .. Option): the spinning part window at the top right (a body as a
    close-up in its default greys) and the full-width specs strip along the bottom
    (OKE Type, Durability, OKE Weight, Payload, ... with units), the same windows as
    OKE Configuration's parts lists. The port's own text panel is gone.
  - Body weight: the specs strip shows the body plus its full energy (Hades 11960 kg),
    as the game; the port showed the body alone (11400).
  - Other (maps): the map's picture in its own framed window, without the name.
- **Why:** the owner's port/PPSSPP screenshot pairs of the Shop, Body and Other screens.
- **Real or guess or not tested:**
  - window places, sizes, parts, text colours, number pictures, viewer mode 5, specs
    modes, map window and picture table: real (CShopMngr's Initialize `FUN_08a73798`,
    `FUN_08a74510`, `FUN_08a7604c`, `FUN_0882f79c` / `FUN_0882fa04`, arguments read in the
    machine code where the export dropped them).
  - the list names at +0xB: guess from PPSSPP (the code reads +0x1E from a getter not
    pinned down).
  - Hades 11960 kg: real (matches PPSSPP; `oke_parts` test).
  - cloud screenshots of the top menu, Body, Other and Weapon lists compared by eye
    with the owner's PPSSPP shots. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Battle Mode >
  Shop: the Victory Points window at the top right; Body shows Hades / Nidhogg with
  4000P / 3000P, the turning body at the right and the stats strip (OKE Weight 11960kg);
  Other shows the map list with 200P prices and the map picture in a frame.
  `ctest -R oke_parts` (needs the disc).
- **Docs updated:** `docs/screens.md` (Shop: Categories, Item list, Item info).
- **Known gaps:** the list's and cursor's slides, the windows' slide in, the body view
  hiding while scrolling; the top menu's selected button looks ~5 px shorter than
  PPSSPP's (shared menu code, not changed).

## 2026-12-05: Fix garbled OKE card pictures (regression from the mipmap change)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/fix-card-pictures` (not merged)
- **What changed:** pictures made from pixels at run time (`picture_from_pixels`: the
  48 x 48 OKE card pictures and the card emblems) now carry their one mipmap level,
  and `picture_bind` always binds the frame's own data as level 0.
- **Why:** after PR 27 the cards in Select OKE to Test, Register Member and the Test
  Program ENEMY / FRIEND boxes showed noise. PR 27's `picture_bind` binds the levels
  from a list only GIM files filled in; these pictures had none, so the GE got a level
  count of -1 and no texture address.
- **Real or guess or not tested:** reproduced in the cloud on main (Select OKE to Test
  noise) and fixed (the cards show their OKEs again). Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then Test Program
  > Select OKE to Test, and Register Member. `ctest -R gu` (the new check: "a picture
  made from pixels draws its own texels").
- **Docs updated:** `docs/graphics.md` (mipmaps).
- **Known gaps:** none known.

## 2026-12-05: Built maps' pieces: buildings, tanks and crates

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-ny9ctp` (not merged)
- **What changed:**
  - Built maps (Mass Driver, Waste Disposal Site and the others painted by the
    built-map painter) now get the game's pieces: the generator's step 1 (edges,
    roadsides and diagonal lines of each flat area) and step 2 (8 x 8 patterns), on a
    grid of half-cell squares, drawn with the map's `buildNN.gmo` models and shown as
    yellow boxes on the radar like the desert's rocks.
  - The shadow map's random numbers are now drawn on built maps too, before the
    pieces, as the game's generator does.
- **Why:** the owner's Mass Driver and Waste Disposal shots have towers, tanks and
  crates that the port didn't show.
- **Real or guess or not tested:**
  - the generator: real (`FUN_08aa77f8` and its placers, read in the export, the
    sort comparators in the machine code; all tables read from the EBOOT).
  - where the pieces land: not checked against PPSSPP (needs the heights and the
    whole random sequence to match). Checked in the cloud: towers on Mass Driver,
    crates on Waste Disposal. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle on
  Mass Driver and on Waste Disposal Site. `ctest -R "built_"` (needs the disc).
- **Docs updated:** `docs/battle.md` ("Built maps' pieces"), `docs/DESIGN.md`.
- **Known gaps:** the pieces don't block movement or shots; map number aliases
  (12, 13, 17, 23) for the build models aren't applied.

## 2026-12-05: Built maps' floor: clusters, roads and slope tiles

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-ny9ctp` (not merged)
- **What changed:**
  - Maps whose parameter file marks them as built (block 0 byte 0x1F = 1: Mass
    Driver, Waste Disposal Site, the Special Research Area, Beginning Training and
    others) get the game's floor painter instead of one tile everywhere: flat areas
    found as clusters, roads out from the three biggest, slope and ramp tiles from
    each cell's corner heights, plain floor tiles from the `b` and `c` sets.
  - Their land draws one whole tile per cell from sets a-d (up to 12 variants).
  - The port's copy of the game's qsort now sorts multi-int elements too (the
    cluster list sorts (label, count) pairs); plain int sorts are unchanged (the
    desert tests still give the same numbers).
- **Why:** the owner's Mass Driver and Waste Disposal shots showed the port's floor as
  one repeated tile, where PPSSPP has roads, panels and slope edges.
- **Real or guess or not tested:**
  - the clustering, corner codes, roads and tile choice: real (`FUN_08aa5240`,
    `FUN_08aa6ee0` and helpers, read in the export, the unclear parts checked in the
    machine code). The tile tables are read from the painter's code at run time.
  - where the roads fall: depends on the heights, which aren't checked against the
    game yet. Checked in the cloud: Mass Driver and Waste Disposal show road and
    panel tiles like PPSSPP's. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a battle on
  Mass Driver and on Waste Disposal Site. `ctest -R built_tiles` (needs the disc).
- **Docs updated:** `docs/battle.md` ("Built maps' floor"), `docs/DESIGN.md` (plan
  steps 1-3 done).
- **Known gaps:** the built maps' pieces (buildings, tanks, crates) aren't ported yet.

## 2026-12-05: Battle camera pulled back 5 units, the game's RC view, texture mipmaps

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-ny9ctp` (not merged)
- **What changed:**
  - Every battle view is pulled back 5 units along its line of sight, as the game's
    camera update does (the near distance taken off the view matrix). Your OKE is
    about a quarter smaller on screen.
  - A battle where you drive an OKE (button chips) uses the game's RC view instead
    of the port's old chase view: behind the OKE at its body's distance, easing at
    12 a second, turning to pitch at a target in front. The Change Camera View chip
    now turns and zooms it (views 0-4).
  - Textures use their mipmap levels: the GE reads every level and picks one per
    pixel by the texel step; `picture_bind` binds all of a GIM file's levels. The
    battle's 3D draws use the frame's filter (7, 1) instead of the port's (1, 1).
- **Why:** the owner's Plains, Wasteland and Mass Driver shots (same body, Moonlight)
  showed the port's OKE too big next to PPSSPP, and Mass Driver's walls and floor
  speckled.
- **Real or guess or not tested:**
  - the 5-unit pull-back: real (`FUN_0886d5f4`'s tail, `FUN_08b086e4` = near).
  - RC view: real (`FUN_0886fbf4`, `FUN_0886ffe8`, `FUN_0886a4b8`, read in the export
    and the machine code), except a 10° tilt kept as a stand-in: by the code the view
    is level, PPSSPP shows it about 9° down. Views 5 and 6 aren't ported.
  - mipmaps: the game binds every level (`FUN_08b581c4`) and its frame state is
    filter 7 / 1 (real); the GE's level of detail rounding is a guess.
  - checked in the cloud with a forced driven OKE: Plains and Mass Driver, smoother
    walls and floor far away. Not tested on Windows; Moonlight itself not tested.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then the same
  Plains / Mass Driver battles with Moonlight. `ctest -R "battle_camera|gu"`.
- **Docs updated:** `docs/battle.md` ("Battle camera modes", Change Camera View),
  `docs/graphics.md` (mipmaps).
- **Known gaps:** the RC view's tilt (above); the battle runs about 5 % slower in the
  cloud with per-pixel mipmap levels.

## 2026-12-05: Battle maps: the game's 30° camera, sky and distant hills at 3/4 size, planet glow

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-ny9ctp` (not merged)
- **What changed:**
  - The battle camera's field of view is 30° (was 55°), with near 5 and far 10000
    (was 1 and 4000). Everything past the player's OKE is about twice as big on
    screen: trees, rocks, pillars, the enemy, the distant hills.
  - The sky and the distant landscape are drawn at 0.75 scale at the world's origin,
    as the game sets them up; the sky used to follow the camera at full size.
  - GMO materials with a blend function (chunk 0x8094) are drawn with it, so the
    Frozen Planet's planet is an additive glow instead of a picture in a black box.
- **Why:** the owner's Plains, Wasteland, Special Research Area and Frozen Planet
  shots (port next to PPSSPP) all showed the port zoomed out: small scenery, low
  hills, small enemy, sky where PPSSPP shows hillside.
- **Real or guess or not tested:**
  - 30°, 5, 10000: real (CCameraPerspective's constructor `FUN_08b08708` and the
    battle set-up's calls; nothing in the battle changes the field of view).
  - sky and distant at 0.75 scale, fixed at the origin: real (constructors
    `FUN_088a009c`, `FUN_088c35b8`; their updates read in the machine code).
  - the blend factor numbering and the depth-write state: guess (only one value, 0 /
    6 / 1, is on the disc, and additive fits a glow). The planet was not seen in a
    cloud shot (the 30° camera rarely looks that high): not tested.
  - checked in the cloud: Plains (map 00) now shows the green hillside behind the
    field, Wasteland (map 01) the orange haze with large pillars, Frozen Planet (map
    03) white and hazed, Desert (map 06) higher hills. Not tested on Windows.
- **How to test:** `tools/build_windows.sh && tools/deploy_windows.sh`, then a Free
  Battle on Plains, Wasteland, Frozen Planet and Special Research Area. `ctest -R
  "battle_camera|frozen_fog"`.
- **Docs updated:** `docs/battle.md` (camera notes, "Stadium and distant scenery",
  "Fog", "GMO notes").
- **Known gaps:** the Special Research Area and the other maps whose parameter byte
  0x1F is 1 (02, 04, 05, 08-15, 21, 24) still lack the game's pieces (containers,
  buildings, towers: `FUN_08aa77f8`) and floor painter (`FUN_08aa6ee0`). Scenery
  positions on Plains differ from PPSSPP (random number drift, as on the desert).
  Fog on Frozen Planet looks lighter than PPSSPP's (not chased).

## 2026-12-05: Title menu labels 2 px lower (measured)

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:** the title menu's button labels (Start Game, Continue, Network
  Play, and the Story / Battle menu after it) are drawn 2 px lower.
- **Why:** the owner's PPSSPP shot has them 2 px lower than the port. The port's
  placement follows `FUN_088d7efc` (y + dy -4 + (button 24 - text 18) / 2) and the
  font code down to the sprite; no reason for the 2 px was found, so the owner chose a
  measured correction (`MENU_TEXT_NUDGE` in `entrance.c`). The copyright line already
  matched.
- **Real or guess or not tested:** measured, not from the code. A cloud screenshot
  now matches the PPSSPP shot row for row. Not tested on Windows.
- **How to test:** start the port: the labels sit centred on the buttons as in PPSSPP.
- **Docs updated:** `docs/screens.md` (CEntranceWnd row).
- **Known gaps:** the cause of the 2 px is unknown. The help line text looked about
  1 px lower in PPSSPP too (not changed).

## 2026-12-05: Select Map lists only the maps the save has

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:** Battle Mode's Select Map row now holds only the maps the save has
  (plus "RANDOM"); maps not bought from the Shop are left out instead of showing as
  olive boxes. The row also shows the cut-off picture at the left edge, the arrows
  show only when there is a map that way, and choosing a locked map is gone.
- **Why:** the owner's port shot showed the Shop maps as empty olive boxes after
  Docking Bay; PPSSPP stops at Docking Bay. The game's list relayout (`FUN_08aaf7a4`)
  places only the switched-on entries, and the cursor's arrows follow whether an entry
  exists before / after it (`FUN_08aafae4`, `FUN_08ab0be0`).
- **Real or guess or not tested:** from the game code and compared with the owner's
  PPSSPP shot in the cloud (a save with three maps gives the same row and arrow as the
  shot). With every map switched on (a temporary test change, not committed) all 25
  pictures load, the Shop maps included. Not tested on Windows. No automatic test
  (the row needs the disc's order table).
- **How to test:** Battle Mode > Test Program > Map > Select Map: the row ends at
  the last map you own; buy a map in the Shop and it appears with its picture.
- **Docs updated:** `docs/screens.md` (Map row).
- **Known gaps:** the cursor jumps instead of easing, and the fading cursor frame
  (part 0x5A) isn't drawn.

## 2026-12-05: Picture cache full: battle clock, radar numbers and battle menu bars missing

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-v72775` (not merged; PR 25)
- **What changed:** the picture cache grows from 256 to 2304 slots, and a picture that
  can't load is logged once instead of every frame.
- **Why:** the owner's console filled with `[picture] can't load parts/bs/bs_tnum0.gim
  ... (cache full)` in a desert battle. Pictures are never freed in the port, so after
  enough menus the 256 slots were used up: the battle clock (`bs_tnum0`, `bs_sec0`),
  the radar's numbers (`bs_ranum`) and the battle menu's bars (`bs_menb*`, `bs_menl*`)
  couldn't load, which is why the clock was missing and the battle menu showed plain
  text with a thin help line.
- **Real or guess or not tested:** checked in the cloud: with the cache cut to 100
  slots the clock disappears, with the fix it shows; the battle menu with its pictures
  loaded matches the PPSSPP shot (grey bars, green selection, two-line help). Not
  tested on Windows. The cache still never frees anything, so memory use grows over a
  session (see `docs/graphics.md` "Pictures").
- **How to test:** play through several menus, then a battle: the clock shows at the
  top right, and the battle menu (SELECT) has its bars. `ctest -R scene_files` loads
  275 pictures at once.
- **Docs updated:** `docs/graphics.md` ("Pictures").
- **Known gaps:** pictures aren't released when a screen closes (the game does).

## 2026-12-05: Desert fog, rock pillars and boulders, radar rock dots

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-v72775` (not merged; same PR as the
  battle HUD entry below)
- **What changed:**
  - The GE renderer now does fog (it was ignored before), and battles turn on the
    stage's own fog from its parameter file. On the desert that is a pink haze from 100
    to 2500 units, so the far hills fade as in PPSSPP.
  - The desert's rock pillars and boulders are drawn: the game's generator scatters 20
    of them with a random walk on a 48 x 48 grid, each one of three rock models with
    one of 16 turns, standing on the ground.
  - The radar shows each rock's collision boxes as small yellow squares, as the game
    does (these were the yellow dots in the PPSSPP shots).
- **Why:** the owner's side-by-side shots (port vs PPSSPP, same direction) showed no
  rocks, no yellow radar dots and a harsher sky and hills.
- **Real or guess or not tested:**
  - Real (from the game's code): the fog values and when fog is on (`FUN_0886936c`,
    `FUN_08b214d4`, `FUN_08927090`); the scatter (`FUN_08aa53cc`, `FUN_0892137c`,
    `FUN_08aacebc`); the placement (`FUN_08aad64c`); the radar boxes (`FUN_088630a8`,
    `FUN_0890ce64`, `FUN_0890ea88`) and their colour (texel 0 of `bs_radm2`).
  - Not checked: that the 20 rocks stand where the game puts them (it needs the whole
    terrain generator's random sequence to match the game's); whether the game fogs
    the sky (the port doesn't).
  - Checked: cloud screenshots of a Test Program battle on the desert (rocks, dots,
    hazy hills). New unit check in `gu_render` (fog), new test `desert_scenery`; ctest
    in the cloud: only the usual disc-file failures (io_disc, story_steps,
    music_decode, movie_skip). Not tested on Windows.
- **Not bugs (checked):** in the owner's shots Ferdiad is a different OKE in each
  game (other body model, a 10 x 10 program full of chips vs a small one, no second
  team member, radar LV04 vs LV03), so the weapon window (110 / 30 vs 220 / 3), the
  chip grid, the program log's CANCEL lines and the camera distance follow from that.
  The radar's disc, rings and turning arena square already matched.
- **How to test:** Battle Mode > Test Program, Map > Select Map > Desert, Start Test.
  You should see rock pillars and boulders on the sand, small yellow squares on the
  radar, and the far hills fading pink. `ctest -R "desert|gu_render"`.
- **Docs updated:** `docs/battle.md` ("Scenery (rocks)", "Fog", "Missing", status
  table), `docs/graphics.md` (fog), `README.md`.
- **Known gaps:** the rocks aren't obstacles yet (OKEs and shots pass through, and
  the Scan for Obstacles chip doesn't see them); the desert's distant mountains are
  lower and further than in PPSSPP (where the game places them isn't read yet); GE
  lighting is still missing, so models are a little brighter than in PPSSPP.

## 2026-12-05: Battle HUD text, weapons and program log; desert ground tiles

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-v72775` (not merged)
- **What changed:**
  - The battle HUD now draws the game's program log (the left panel listing the last
    9 chips the watched OKE ran, like `IF-BTN:BLUE`), the weapon window (weapon icons,
    ammunition counts and bars, option uses), the status window's "HP / HEAT / ENER"
    labels, the OKE's name in the HP bar, its member tab ("1"), the orange team marks
    beside the bottom bar (one per live team member), the action text above the bar
    ("Still", "Shoot 1", ...) and the speed ("0KM").
  - The friend strip's member marks use the game's palette rule.
  - The desert (and other maps whose terrain file says so) now paints its ground with
    the game's three tile layers (rock, gravel, rippled sand by height, five variants
    each) blended at their edges, instead of one rock tile everywhere.
- **Why:** the owner's battle screenshots (port vs PPSSPP) showed these HUD parts
  missing and the desert's ground looking wrong.
- **Real or guess or not tested:**
  - Real (from the game's code): every HUD position, table and string listed in
    `docs/battle.md` "Battle HUD"; the tile painter `FUN_08aa69d0` and the blended
    tile passes `FUN_0892783c`.
  - Guess: which action name shows (the port's motion script number stands in for the
    game's motion state; Shoot 1-5 while firing).
  - Checked: cloud screenshots of a Test Program battle on the desert; the HUD parts
    sit where they do in the owner's PPSSPP shot. ctest: only the usual disc-file
    failures in the cloud (io_disc, story_steps, music_decode, movie_skip); new test
    `desert_tiles` passes.
  - Not checked: whether the ground layers fall where PPSSPP shows them (the heights
    themselves aren't verified). Not tested on Windows.
- **How to test:** Battle Mode > Test Program: pick an Enemy and a Friend, Map >
  Select Map > Desert, Start Test. You should see the program log under the chip
  window, the weapon window at the bottom right, "HP / HEAT / ENER", the name and tab
  in the status window, the action text and the speed, and sand / gravel / rock
  patches on the ground. `ctest -R desert_tiles` checks the painter's numbers.
- **Docs updated:** `docs/battle.md` ("Battle HUD", "Ground tiles", "Missing", the
  status table), `README.md`.
- **Known gaps:** the desert's rock pillars and other scenery aren't drawn (and so
  aren't on the radar); the `bs_trnbrk` marks, the flying height, the weapon name
  pop-up, the damage console and counter window; maps with the other painter
  (`FUN_08aa6ee0`) keep one tile.

## 2026-12-05: Chip labels and the chip help line in Edit Chips

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - Every chip face now has the game's small labels under or beside the main
    picture: Shoot Reticle "W1 10", Start Reticle "ON" over "W1", Special Move's
    number, counter names, distances, times, percentages and their units, Counter
    Input's source pictures, and so on (`face_extra` in `src/game/oke_soft.c`).
  - The help line describes the chip under the cursor from its settings, as the game
    does: "Fire 10 shot(s) of Weapon 1 in Normal Mode." (new `src/game/chip_help.c`).
    A chip with an error shows the error in red on the help line. The parameter menu
    shows the edited chip's sentence, and the red warning on Processing Mode for an
    endless Move / Rotate.
  - The port's stand-in status box under the mini-map ("(5, 7) Shoot Reticle") is
    removed: the game shows the chip and its error on the help line instead. Its
    mod-features page is deleted. The zoom's Fit area keeps the same size.
- **Why:** the owner's Edit Chips shots against PPSSPP (chip grid, and a chip clicked).
- **Real or guess or not tested:**
  - Real: the face routines (table `0x08C1F150`, `FUN_08a10730`..`FUN_08a1328c`) and
    their helpers (`FUN_08a0d2d8`..`FUN_08a10254`); `MakePgChipHelp` `FUN_08a96f9c` and
    its caller `FUN_08a95424`; three arguments the export dropped were read from the
    machine code (the comparison byte for types 0x1A, 0x1C, 0x2E).
  - Checked: Shoot Reticle's sentence equals the PPSSPP shot word for word (test);
    cloud screenshots of Edit Chips and the parameter menu; a sheet of all chip faces;
    `chexa-chip-face-test` (ten new face checks, help sentences for every type); ctest.
  - Not checked on screen: a counter operation's sentence with its arrow (Shift-JIS)
    character; the faces of chips not in the test save against PPSSPP.
  - Not tested: real Windows.
- **How to test:** OKE Configuration > a card > Software > Edit Chips; move the cursor
  over chips and read the help line; circle on a chip and read it again.
- **Docs updated:** `docs/screens.md` (The chip areas, Edit Chips), `docs/DESIGN.md`
  (zoom), `docs/mod-features/` (status box page removed), `README.md`.
- **Known gaps:** the scan range and angle pictures (sector / rectangle fans and the
  direction / elevation dials) aren't drawn; the parameter windows' button guides
  stay where the port had them.

## 2026-12-05: System Menu: Sound Levels, Load Game, Backlight removed

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - **Sound Levels** opens the game's volume window (BGM, SE, VOICE bars). Left /
    right change a volume, up / down move, triangle on VOICE plays the sample voice,
    cross closes. Music, sound-effect and voice volumes now really change the sound,
    and the saved volumes are applied when the game starts.
  - **Load Game** asks Story Data or Battle Data, lists that kind's saves, loads the
    one chosen and restarts Battle Mode or Story Mode with it (from either mode).
  - **Backlight** is left out of the System Menu (a PC has no PSP backlight). This is
    not native: `docs/mod-features/no-backlight-item.md`.
- **Why:** the owner's System Menu screenshot ("Load Game, Sound Levels and Replay
  aren't ported", remove Backlight).
- **Real or guess or not tested:**
  - Real: `CSoundVolumeWnd` (Create `FUN_08aa3004`, input `FUN_08aa3bf8`, draw
    `FUN_08aa4270`), the system data volumes (+0 / +4 / +8, `FUN_0889c130`..), the
    sound categories (`FUN_08b2c2e8`, `FUN_08b35770`, `FUN_08b3551c`), Load Game's
    kinds (`FUN_08a61820`) and its end (`FUN_08abb0b8` case 6).
  - Guess: the cursor bar colour in Sound Levels; the Story / Battle popup and file
    list stand in for the PSP's own load list.
  - Uncertain: a new system block has the voice volume at 0, yet voices are heard on
    the PSP. The port starts a block still at the untouched defaults (1, 1, 0) with
    voice 1 (port's choice; the owner reported the VOICE bar did nothing before).
  - Checked: cloud screenshots of Sound Levels and the Load Game popup and list;
    Load Game from Battle Mode into Battle Mode and into Story Mode (logs); ctest.
  - Not tested: real Windows; hearing the volume change (the cloud has no audio).
- **How to test:** Battle Mode > System Menu > Sound Levels / Load Game.
- **Docs updated:** `docs/screens.md` (System Menu), `docs/mod-features/`.
- **Known gaps:** Replay (owner chose a later PR), Customize Music, Installed Data;
  the system data isn't written when Sound Levels closes.

## 2026-12-05: Map menu, Select Map picture row, Map Size and Barricade popups

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - Map Size and Barricade now open the game's small popups (180 / 360 / 540 m;
    No / Normal / Damaging Barricade) with the cursor on the current value. Before,
    pressing circle on them did nothing (the port used left / right instead).
  - The Map menu shows the stage window on the right as the game does (mode 1):
    "FIELDnn" and the stage name on a top band, then the picture, Map, Air Temp. and
    Barricade. A random stage shows "RANDOM" and "Select Randomly".
  - Select Map is now the game's picture row: three pictures and part of a fourth,
    yellow arrows beside the cursor's picture, the name bar under them and the
    "Select Randomly" key guide. Left / right move (wrapping), circle picks,
    triangle picks randomly, cross goes back. Place 0 of the row is the "RANDOM"
    picture, as in the game's order table.
  - Locked stages show the `bf_mpil` picture and can't be chosen.
- **Why:** the owner's Map menu, Select Map and Map Size screenshots (port vs PPSSPP),
  and "clicking on Map Size does nothing".
- **Real or guess or not tested:**
  - Real: the popups (`CPopupMenu` places and strings 14-19, help 0x45 / 0x46),
    `CStageInfoWnd` mode 1 (`FUN_08aa8f2c`: "FIELD%02d" from the order table,
    `FUN_08aae854`, "RANDOM" and stage 0x19's name), the order table with "RANDOM"
    at place 0, `CStageSelectWnd` at (0, 0x50), pictures 136 apart, name window at
    y 164, key guide string 54.
  - Guess (matched to PPSSPP, not found in the code): the pictures' shadow, the
    arrows (`sd_arro1` turned a quarter, drawn as a strip because the port's sprites
    can't turn), the name bar's 8 x 16 text, and `bf_mpil` as the locked picture.
  - Checked: cloud screenshots of the Map menu, both popups, Select Map, a random
    stage, and ctest (only the expected disc-file failures).
  - Not tested: real Windows.
- **How to test:** Battle > Test Program > Map.
- **Docs updated:** `docs/screens.md` (Map).
- **Known gaps:** the game's random choice marks several stages (`+0x6c4`); the port
  keeps one (stage 25).

## 2026-12-05: Select OKE to Test: the Enemy / Friend popup and Register Member

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - Select OKE to Test now opens the game's small Enemy / Friend popup.
  - Choosing a side opens the same Register Member screen as Team Formation (three
    slots, team card, formation, key guide), on that test team; up / down change team.
  - The card grid lists the 32 cards, then Target Drone and the other simulation OKE
    as 33 and 34.
  - Register Member's code moved from `team_menu.c` to `team_members.c` so both
    screens share it. Team Formation is unchanged on screen.
  - New `UiPopup` (CPopupMenu) in `ui.c`, for the Map Size and Barricade popups next.
- **Why:** the owner's Select OKE to Test screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: `FUN_08827c98` (popup and card), `FUN_08a6fce8`, `FUN_08a700c0`,
    `FUN_08829970`, CBattleTestString 0x25, 0x2C, 0x2F, 0x30, 0x3F-0x43.
  - Guess: the popup's cursor bar look and its y, matched to the PPSSPP shot.
  - Checked: cloud screenshots of the popup, slots, card grid, a registered Target
    Drone, and Team Formation's Register Member and card grid.
  - Not tested: real Windows.
- **How to test:** Battle > Test Program > Select OKE to Test.
- **Docs updated:** `docs/screens.md` (Select OKE to Test).
- **Known gaps:** the weight / manual-OKE / team-count checks aren't ported.

## 2026-12-05: Test Program screen as the game draws it

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - The Test Program screen now shows the game's ENEMY and FRIEND team cards (pictures,
    names, formation grid), "VS", "Test time" with the time, and the map panel (stage
    picture, Map size, Air Temp., Barricade) instead of the port's own boxes.
  - The test teams and settings (stage, map size, test time, barricade) are now kept in
    the save where the game keeps them, so they survive a save and load. A new game
    starts at 120 s, 540 m, Normal, as in the game (the port used 30 s).
  - The Test Time button no longer shows the value (the game's doesn't).
  - The simulation OKEs (Target Drone) are game cards 32 + 6 and 32 + 7 with their own
    names and pictures; they were "Simulation OKE 1 / 2" before.
  - New team cards get "no card" members as the game's constructor sets them (before,
    the port left card 0 there). Older port saves are repaired on entering the Test
    Program.
- **Why:** the owner's Test Program screenshot (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: `FUN_08830e0c`, `FUN_08831168`, `FUN_08831424`, `FUN_08acacb8`, `FUN_08aa8d00`,
    `FUN_08aa97d4`, `FUN_08aa8f2c`, `FUN_08aa887c`, `FUN_0887e190`, `FUN_0889c51c`,
    `FUN_08824084`, `FUN_08ad321c`, `FUN_0889f260`.
  - Checked: cloud screenshots against the owner's PPSSPP shot; savedata test cases.
  - Not tested: real Windows; Story Mode's Test Program (type 9 cards drawn as type 8).
- **How to test:** Battle Mode > Battle > Test Program; register an Enemy and a Friend.
- **Docs updated:** `docs/screens.md` (Test Program, Select OKE to Test).
- **Known gaps:** Select OKE to Test's own screen, the Map menu and its popups come in
  the next PRs; the cursor on the member being chosen is the port's until then.

## 2026-12-05: Battle screen's Victory Points and record windows

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - The Battle screen (Test Program / Battle Arena / Matchmaking) now shows the game's
    "Victory Points" window at the top right and the record window under it: "Test
    Programs Run", "Battle Arena Record" with medals, "Number of Battles" (Story Mode:
    the rows of its menu items, with "Completed Missions").
  - The picture of two OKEs the port drew there was the port's own; removed.
  - After a test, arena or mission battle, its record goes up by one, as in the game.
- **Why:** the owner's Battle menu screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: `FUN_0888206c`, `FUN_08821a50` and its rows, `FUN_0885e0c4` / `FUN_0885e358`,
    the records at `+0x481F0`.
  - Checked: a cloud screenshot against the owner's PPSSPP shot.
  - Not tested: real Windows; Story Mode's rows; medals (the test save has none).
- **How to test:** Battle Mode > Battle.
- **Docs updated:** `docs/screens.md` (Battle (select)).
- **Known gaps:** the arena's medal and Victory Points award after a win aren't ported.

## 2026-12-05: OKE card pictures taken as the game takes them

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - The port now takes each OKE card's picture (the 48 x 48 close-up on the card) when
    you leave Hardware Setup, OKE Customization or Emblems on a card in use, as the
    game does. Before, it never took one, so cards designed in the port showed an
    empty dark grey box.
  - Port-only repair: cards in use whose picture is blank get it when OKE
    Configuration or Team Formation opens
    (`docs/mod-features/card-picture-repair.md`).
  - Platform: `sceGuCopyImage` (a GE block transfer) and `psp_gu_frame_buffer`.
  - `okemodel_bone_position`: where a bone sits in a pose.
- **Why:** the owner's report "there were no icons in the select OKE card menu".
- **Real or guess or not tested:**
  - Real: `FUN_08a77758` (background, snapshot camera, copy of the 0x60 square halved
    to 0x30), `FUN_088fde78` mode 3 (table `0x08c7e300`), the close-up viewport in
    `FUN_088fb530`.
  - Checked: all 12 test-save cards retaken in the cloud and compared with the
    pictures the game stored in them: same framing and size.
  - Guess: the colour reduction (median cut, not the game's `FUN_08a37184`).
  - Failures on the way: the first try read the frame buffer while the frame was
    still being built (every card got the same stale picture); the second copied from
    the draw buffer, but `render.c` swaps buffers before the packet runs; the third
    drew the shared viewer model, which the screen recoloured later in the same
    packet. The fix uses the displayed buffer at build time and a model of its own.
  - Not tested: real Windows; a card made from scratch in the port (tested by
    retaking the test save's cards).
- **How to test:** see the PR.
- **Docs updated:** `docs/screens.md` ("The OKE card's picture"),
  `docs/mod-features/card-picture-repair.md`.
- **Known gaps:** the card's picture zoom and pan words aren't applied.

## 2026-12-05: Team Formation as the game draws it

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - The game's team card: number, name, owner, the members' names and pictures,
    the emblem, the formation grid, and "Battles No." and "Rating" in Battle Mode.
  - Top menu: the card shows the selected team, and nothing shows when no team is
    selected (it used to show an empty window).
  - Select Team: a column of team cards with the cursor and a scroll bar, under the
    "Select Team" title, instead of a text list.
  - Register Member: the team card at the top right, the formation grid beside it,
    and three panels (First / Second / Third OKE) with the member's card or the
    "ENTRY" picture; left / right move between them, as in the game (it was up /
    down). The button guide "Select OKE / Unregister / Formation".
  - Picking an OKE for a team uses the Select OKE Card grid.
  - "No team is selected" and the other Team Formation warnings are red.
  - Each OKE card keeps its own picture, so a screen with several cards can't show
    one card's picture on another.
- **Why:** the owner's Team Formation screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: `CTeamCardDrawer` (`FUN_08acd908` and its parts), layout `FUN_08ad2c84`,
    `CTeamMemberCardListWnd` (`FUN_08ac86f0`, `FUN_08ac9cf0`), `CTeamFormationWnd`
    (`FUN_08abe480`, `FUN_08abe5c8`), help colours `FUN_08ac77d4`.
  - Checked: cloud shots of every screen, compared with the owner's shots.
  - Guess: the spacing of Select Team's cards (0x68, measured; the game bends them
    on a carousel); the key guide's part and place.
  - Not tested: real Windows; Story Mode's team card; installed teams.
- **How to test:** Battle Mode > Team Formation: Select Team, Register Member,
  then circle on a slot.
- **Docs updated:** `docs/screens.md` (Team Formation).
- **Known gaps:** an OKE that takes more than one spot isn't shown across slots;
  the grid marks don't slide; the "new" mark and the card shine aren't drawn.

## 2026-12-05: Select OKE Card as the game's card grid; help text wraps

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:**
  - Select OKE Card (and choosing where to copy) shows the cards as the game does:
    two columns of full card windows, two rows at a time, with the game's number
    pictures, the green cursor frame and a scroll bar on the right. Up, down, left
    and right move between cards.
  - The button guide "Delete / Copy" at the bottom left ("Paste" while copying), and
    the game's help lines for these screens.
  - On every screen, a help line too long for one row now wraps onto a second row
    as in the game, instead of running off the right edge.
  - The card grid is shared code, ready for Team Formation's Register Member.
- **Why:** the owner's Select OKE Card screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: `COkeCardSelectMngr` (`FUN_089e9618`, `FUN_089eaa08`, `FUN_089ebc94`),
    help box `FUN_088ffcac` / `FUN_088ffec0`, FSTRING::ClipDraw `FUN_08b164c4`.
  - Checked: cloud shots of the grid, scrolling, copy mode, the wrapped help line;
    ctest (only the four partial-disc tests fail, as before).
  - Guess: the exact wrap test (a character starts a new line when it would pass
    464 px).
  - Not tested: real Windows; the delete question against PPSSPP.
- **How to test:** OKE Configuration > Select OKE Card.
- **Docs updated:** `docs/screens.md` (Select OKE Card row).
- **Known gaps:** the game's 3D carousel is drawn flat; the stacked card edges and
  the "new" / key marks aren't drawn.

## 2026-12-05: Notes laid out as the game's

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 18, merged)
- **What changed:**
  - The ten notes now sit in one white panel, as in the game, instead of seven
    separate boxes. Your OKE shows faintly through it.
  - A scroll bar on the right.
  - The button guide at the bottom left ("Select Individually", "Edit All", and the
    guides for marking, moving and copying), on the game's dark band.
  - The cursor box is the game's size.
- **Why:** the owner's Notes screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: panel `FUN_088ace40`, cursor `FUN_088ab724`, window and scroll bar
    `FUN_088a6a10` / `FUN_088b28d0`, guide strings `FUN_088a7900` / `FUN_088a7bac` /
    `FUN_088a7d44` / `FUN_088a7dac`, band `FUN_088aa55c`.
  - Checked: cloud shot of the screen.
  - Guess: which guide shows while a menu is open (the last one, as the game doesn't
    change it there).
  - Not tested: real Windows; marking, moving and copying against PPSSPP.
- **How to test:** OKE Configuration > Notes.
- **Docs updated:** `docs/screens.md` (Notes and OKE viewer rows).
- **Known gaps:** the scroll bar's thumb jumps instead of sliding.

## 2026-12-05: Emblems: the OKE close-up, the button guide and the game's grid

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 17, merged)
- **What changed:**
  - A close-up of your OKE on the right of the Emblems screen, in its own framed
    window, looking at the emblem place the editor is on. In Placement, moving
    between places 1-3 swings the camera to each place. The analog stick turns it.
  - The button guide under the canvas ("Rotate Camera", "L R Select Color", and the
    other modes' guides), from the game's own strings.
  - The grid lines are faint, as in the game, with the middle two lines brighter.
- **Why:** the owner's Emblems screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: window and view `FUN_088ccb10` / `FUN_088d2814`, camera presets
    `FUN_088fde78` (table `0x08c7d770`), place change `FUN_088cbba0`, guide strings
    `FUN_088d2554`, grid `FUN_088c8380`.
  - Checked: cloud shots of the screen and of Placement moving through the places.
  - Guess: the easing between places is linear over 1/6 s; the close-up shows the
    card's saved emblem, not your edits before you leave.
  - Not tested: real Windows; a side-by-side with PPSSPP on the same card.
- **How to test:** OKE Configuration > Emblems. Move the analog stick, then pick
  Placement and press left / right.
- **Docs updated:** `docs/screens.md` (Emblems and OKE viewer rows).
- **Known gaps:** the team emblem editor has no close-up (the game has none there
  either).

## 2026-12-05: OKE Customization laid out as the game's

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 16, merged)
- **What changed:**
  - The colour info window on the right: "Paint Pattern n", "Polish Level n", and
    Main and Accent colour swatches that show the colour and the polish, as in the
    game. It replaces the card window, which the game doesn't show here.
  - The Paint Pattern window: the game's size and frame, the big number pictures, a
    dark box under the current number with the number in white, sliding as you move,
    and the saved pattern marked. Polish uses the same frame and the game's width.
  - "Rotate Camera" in the button strip at the bottom left.
  - The menu keeps its selected button while a window is open.
  - The help line now stays "Change the color of your OKE..." in every part of this
    screen, as the game does (the port used to show each item's own line, which the
    game never shows).
- **Why:** the owner's OKE Customization screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Real: setup `FUN_088ba534`, info window `FUN_088a30dc` / `FUN_088a31f8` /
    `FUN_088a3310`, swatch `FUN_088a4528` / `FUN_088a4bf0`, design window
    `FUN_088a07a8` / `FUN_088a0b80`, frame `FUN_08ae2b28` / `FUN_08ae4e78`, help
    `FUN_088bc9fc`; sizes read from the machine code where the export lost them.
  - Checked: cloud shots against the owner's PPSSPP shot.
  - Guess: the white digit under the cursor is clipped with a scissor (the game uses
    the stencil); same look.
  - Not tested: real Windows; Main / Accent Color and Polish against PPSSPP.
- **How to test:** OKE Configuration > OKE Customization, then Design, Main Color,
  Polish.
- **Docs updated:** `docs/screens.md` (OKE Customization row).
- **Known gaps:** the windows' slide-in animations are the port's.

## 2026-12-05: Chip grid: no more light lines; the zoom hint moves to the button strip

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 16, merged)
- **What changed:**
  - The thin light lines across the chip grid (one down, one across, near the
    cursor) are gone. They were a port bug: the floor tiles' screen places were
    worked out in single precision, and for one column and one row the rounding came
    out a pixel different from the tile beside it, leaving a 1-pixel gap where the
    background showed through. The places are now worked out in double precision and
    each tile runs to where the next one starts.
  - The port's zoom hint (`SELECT Zoom 100%`) is now in the button-hint strip above
    the help line, at its right end (a line higher when the game's hints fill the
    strip), instead of in the dark info box.
- **Why:** the owner's chip grid screenshots (port vs PPSSPP).
- **Real or guess or not tested:**
  - Checked: cloud shots with the background replaced by magenta show no gaps at
    100% and 75%, before (gap at x 143 and y 143) and after.
  - Not tested: real Windows.
- **How to test:** Edit Chips: no light lines on the grid; press SELECT and watch the
  hint at the bottom right change (100%, 75%, 50%, 33%, Fit).
- **Docs updated:** `docs/mod-features/chip-grid-zoom.md`,
  `docs/mod-features/chip-grid-status-box.md`, `docs/screens.md`.
- **Known gaps:** the game's button sheet has no SELECT picture, so SELECT is text.

## 2026-12-05: Placed-chip menu (parameter sub-menu) laid out as the game's

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** circle on a placed chip now shows the game's layout: the
  sub-menus as the game's button column under the title band; the chip itself in a
  small striped window at the bottom left, on top of the help line; and a wide striped
  panel to its right listing the chip's settings ("Assign Button 4", "Button Status
  Press Any Once"), numbers in the game's digit pictures with their unit, text in the
  game's blue, and a faint white bar under the row the cursor is on. The status box
  (cell and chip name) is hidden here, as in PPSSPP. The help window's top is now
  `UI_HELP_Y` in `ui.h`.
- **Why:** the owner's PPSSPP "Button Assignment" screenshot.
- **Real or guess or not tested:**
  - Real: `SetupSubMenu` `FUN_08a8ddbc`, `CPgChipRefWnd` `FUN_08a13b08` /
    `FUN_08a13dc4`, `CPgChipInfoWnd` `FUN_08a06084`, its rows `FUN_08a063f0` /
    `FUN_08a03c24` / `FUN_08a04828` / `FUN_08a041d8`, values `FUN_08a09a30`,
    numbers `FUN_08a05150` / `FUN_08a052ac` / `FUN_08a0521c`, highlight `FUN_08a05a4c`.
  - Checked: cloud shots of Action Assessment, Lock-On (two columns) and Halt (digits
    with the "/30s" unit) against the PPSSPP shot's layout.
  - Guess: the help window's top (226) is still the port's, and the windows sit on it.
  - Not tested: real Windows; the Button Input chip itself (the test save has none).
- **How to test:** OKE Configuration > Software > Edit Chips, Circle on a placed chip.
- **Docs updated:** `docs/screens.md` (Parameter sub-menu row).
- **Known gaps:** the range / direction pictures in the panel's left column are text;
  the list and dial windows that open from the menu keep the port's places.

## 2026-12-05: Chip list (picker) laid out as the game's; striped windows' exact layout

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** the chip list that opens from Edit Chips now has the game's striped
  window at the game's place, the five page tabs above it in the game's order and look
  (Process, Conditional Branch, Action Order, Direction Order, All Sorts; the current
  one bright, drawn over the title band), the chip name in its own small window under
  the list, and the game's scroll bar. The port used to label the pages with the wrong
  tab pictures (page 0 showed "Action Order"). The striped windows everywhere
  (`CStripeWnd`) are now drawn exactly as the game does (edges kept at 16 px, the
  light stripe before the bottom edge); the shared drawing moved to `ui.c`.
- **Why:** the owner's PPSSPP chip list screenshot.
- **Real or guess or not tested:**
  - Real: `FUN_08a16bc8` (sizes and place), `FUN_08a1736c` (draw and clip),
    `FUN_08a14e28` (tabs), `FUN_08a16870` / `FUN_08a16a74` (name window),
    `FUN_08ab2d60` / `FUN_08ab317c` / `FUN_08ab31cc` (striped window).
  - Checked: cloud shots against the owner's PPSSPP shot (place, tabs, name bar, scroll
    bar), and the Hardware screen's windows still match.
  - Guess: the scroll bar's thumb counts rows (the game counts pixels).
  - Not tested: real Windows.
- **How to test:** Edit Chips, Circle on an empty cell: the list opens with the tabs
  on top; L / R move the bright tab; the chip's name shows in the small bar below.
- **Docs updated:** `docs/screens.md` (the chip list row).
- **Known gaps:** the cursor is still the port's; the window looks a little see-through
  over the grid (not compared, PPSSPP's list was full there).

## 2026-12-05: Chip faces: numbers, mirrored arrows, Halt and Wait labels

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** Rotate and Move chips show their amount ("30°", "120m") instead of
  nothing; Rotate left's arrow is mirrored as in the game; Halt shows its time
  ("STOP 14/30s"); Wait shows its condition (ALL, MOVE, ...). Every face glyph now uses
  its table's flip and turn bytes.
- **Why:** the owner's PPSSPP Edit Chips screenshot ("30°", "STOP 14/30s", a
  left-turning Rotate arrow).
- **Real or guess or not tested:**
  - Real: `FUN_08a0d2b0` (glyph word split), `FUN_08a10a4c` / `FUN_08a10938` (numbers),
    `FUN_08a0d43c` / `FUN_08a0d2d8` / `FUN_08a0d524` (number drawing), `FUN_08a10760`
    (Halt), `FUN_08a10820` (Wait).
  - Guess: byte 3 is the sprite's corner (quarter turn) as `picture_draw_ex` takes it;
    read from the call chain, not checked on a sideways Move in PPSSPP.
  - Checked: `chexa-chip-face-test` renders them (new checks for each); the sheet
    matches the owner's PPSSPP shot for Rotate left 30° and STOP 14/30s.
  - Not tested: real Windows.
- **How to test:** Edit Chips on a program with Rotate, Move and Halt chips: the
  numbers show under the arrows and under STOP.
- **Docs updated:** `docs/screens.md` (the chip areas row).
- **Known gaps:** the other types' small numbers and marks (Assess Analog's stick and
  others) still aren't drawn. Your port shot showed "ANY" where PPSSPP shows "ANY F":
  the port draws the label the chip holds, and the two programs differ elsewhere
  too (a Return where PPSSPP has a chip), so the saves likely differ; not a code bug
  as far as I can tell.

## 2026-12-05: Edit Chips grid frame and floor

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** the chip grid now has the game's rounded metal frame (with the notches
  along the top) and its patterned floor. Empty cells show the floor instead of grey boxes.
- **Why:** the owner's PPSSPP Edit Chips screenshot.
- **Real or guess or not tested:**
  - Real: `CAreaWnd`'s floor (`FUN_08a2c7d4`, pictures `sd_soct0`-`3`, sizes 0x40 / 0x10
    from `FUN_08a0bd64`..`7c`) and frame (`FUN_08a2cddc`, `sd_wind1`), and that empty
    cells draw no tile (`FUN_08a2b3d8`).
  - Guess: the floor is clipped to the area's window (PPSSPP shows no floor outside it).
  - Checked: cloud shot against the owner's PPSSPP shot (frame place and look match).
  - Not tested: real Windows; the zoomed-out levels (the port's zoom) were not looked at
    closely.
- **How to test:** Software Setup > Edit Chips: a rounded frame round the grid, START in
  a notch at the top, empty cells patterned rather than grey.
- **Docs updated:** `docs/screens.md` (the chip areas row).
- **Known gaps:** the floor pictures are partly see-through, so the menu background's
  thin light lines show through in places; whether PPSSPP shows the same isn't checked.

## 2026-12-05: Edit Chips button guide

- **Date:** 2026-12-05
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** Edit Chips now shows the game's button guide above the help line
  ("Select Individually / Drag / Rotate Destination", with "Rotate Branch" on judge
  chips and "Pull" on empty cells). The chip list, chip picking, Move Start Location and
  the exit step show theirs too.
- **Why:** the owner's PPSSPP Edit Chips screenshot.
- **Real or guess or not tested:**
  - Real: which text per mode and per cell (`FUN_08a94ae4`), the picture
    (`parts/soft/cm_btn_p.gim`, `FUN_08a9d03c` type 0), place (x 2, or 0x1DE - width in
    the chip list; on top of the help window).
  - Checked: cloud shot of Edit Chips against the owner's PPSSPP shot: same place, same
    text for a chip; judge chip shows L Rotate Branch as the code says.
  - Not tested: real Windows. Square (Drag / Pull) itself still isn't ported.
- **How to test:** Software Setup > Edit Chips: the guide sits just above the help text
  and changes between empty cells, chips and judge chips.
- **Docs updated:** `docs/screens.md` (Edit Chips row).
- **Known gaps:** the paste modes' flip / turn guides are left out (the port can't flip
  or turn a pasted block yet).

## 2026-12-04: Part window: the part leans as it spins

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** the spinning part in the parts screen's preview window now leans
  sideways as it turns, as in PPSSPP. Before, the port did the game's two turns in the
  other order, so the part always stood upright on screen.
- **Why:** the owner's PPSSPP Weapon 1 shot shows Tungsten Shell tilted diagonally.
- **Real or guess or not tested:**
  - Real: the order of the turns (`FUN_088fa634`: x turn built first, y turn applied to
    it). The order alone explains the shot: with the old order the part's axis can only
    lean toward or away from the camera, never sideways.
  - Checked: cloud shots of Tungsten Shell at four moments: it leans and the lean swings.
  - Not tested: real Windows; the game's light (still not ported).
- **How to test:** OKE Configuration > Hardware > Weapon 1: the shell in the right-hand
  window leans and sways as it spins.
- **Docs updated:** `docs/DESIGN.md` (the spinning part window).
- **Known gaps:** none known.

## 2026-12-04: Parts list scroll bar as the game draws it

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** the parts lists' scroll bar is now the game's: a separate box right
  of the list (picture part 0x42), a dark well and a white thumb. Before, the port drew a
  thin bar of its own.
- **Why:** the owner's PPSSPP Weapon 1 screenshot shows the bar as its own dark box.
- **Real or guess or not tested:**
  - Real: `CCtrlScrollBarListAnim` (`FUN_088b2f00`, `FUN_088b2b7c`): place, size, well
    inset, thumb size and position.
  - Checked: cloud run on the Body list (thumb moves as the list scrolls).
  - Not tested: real Windows; not compared pixel by pixel with PPSSPP.
- **How to test:** OKE Configuration > Hardware > Body, scroll down: the box right of the
  list has a white thumb that moves down.
- **Docs updated:** `docs/screens.md` (parts lists row).
- **Known gaps:** none known.

## 2026-12-04: Ammo Amount prompt when choosing a weapon

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-p7piz7` (PR 14, not merged)
- **What changed:** choosing a weapon (not "None") in a Weapon list now opens the game's
  "Ammo Amount" prompt beside the list. Up / Down change the amount, Circle fits the
  weapon with it, Cross goes back to the list. While it is open the weight and the
  bottom strip ("Ammo Amount", "Weight") follow the amount. Before, the port fitted the
  weapon at once with 100 rounds or the old amount.
- **Why:** the owner's PPSSPP screenshot (Tungsten Shell, 110 rounds, weight 8160 where
  the port showed 8100: 10 rounds x 6 kg).
- **Real or guess or not tested:**
  - Real: when it opens, start value, range and step (`FUN_088db208`, `FUN_089e306c`),
    input (`FUN_089e2590`, `FUN_089e33dc`, `FUN_089e34b0`), layout and pictures
    (`FUN_089e10e0`, `FUN_089e2b14`, `FUN_089e283c`, `FUN_089e2dac`, `FUN_089e1fac`), the
    specs window's mode 1 (`FUN_088dd7fc`), fitting (`FUN_088f45c4`).
  - Checked: cloud run: Tungsten Shell on Target Drone, two ups from 0 gave 10 (step 5,
    capacity 990), weight and strip followed, circle fitted it with 10 rounds.
  - Guess: the frame's border width; when the game's range is invalid (it keeps the last
    one) the port clamps instead.
  - Not tested: real Windows; the window's slide-in.
- **How to test:** OKE Configuration > Hardware > Weapon 1, Circle on a weapon: the
  prompt opens; Up / Down change it in steps of 5 (most guns) or 1; Circle fits it, and
  the Hardware info window shows the new Ammo Amount and Weight.
- **Docs updated:** `docs/screens.md` (parts lists row).
- **Known gaps:** none known beyond the above.

## 2026-12-04: Hardware screen rebuilt from the game's code

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:** OKE Configuration > Hardware no longer shows the port's made-up
  white table and the card window. It now has the game's layout: the category buttons
  on two pages (Body .. Weapons, then Energy, Output and Options) with an arrow, turned
  with Left / Right; the weight window at the top right; an info window under it with
  the part the card holds in the selected category (labels, numbers and units); and the
  button guide strip "Rotate Camera / Change Menu" at the bottom left, with the game's
  button pictures. Menu buttons everywhere now draw unselected text in the game's grey
  (7F7F7F) instead of dark grey.
- **Why:** the owner's PPSSPP screenshot of the Hardware screen.
- **Real or guess or not tested:**
  - Real: page split and arrow (`FUN_088f9694`, `FUN_08ad7cd4`, `FUN_08ad8ad4`,
    `FUN_08ad8cd4`); info window place, size, heights, rows and units (`FUN_089f42f8`,
    `FUN_089f4474` read from the machine code for 0xB4 x 0x8C, `FUN_089f5ab0`,
    `FUN_089f4850` .. `FUN_089f6050`); guide strings and switching (`FUN_088f9010`, the
    screen's draw); guide layout and colours (`FUN_0891b438`, `FUN_0891b26c`, `FUN_08919c04`);
    button text colour (`FUN_08897248`).
  - Checked: cloud screenshots of Weapon 1 and Engine Output on page 2 against the
    owner's PPSSPP shot: buttons on the same rows (28, 47, 66 ..), arrow, windows and
    guide in place, values match (Tungsten Shell 76 P / 44 P / 40 P).
  - Guess: when "Rotate Camera" is left out (the port shows it whenever the card is in
    use); the page change animation is the menu's open slide.
  - Not tested: real Windows; Body, CPU, armour and option info windows were not
    screenshotted (same code path as the weapon one).
- **How to test:** Battle Mode > OKE Configuration > Hardware. Up / down moves through
  the categories; the window on the right shows the fitted part; Left or Right shows
  Energy, Engine Output and the options and back.
- **Docs updated:** `docs/screens.md` (Hardware row, "Button guides").
- **Known gaps:** the info window's fade; the stripe window is still the port's
  five-piece approximation.

## 2026-12-04: Battle Mode menu layout and help text size

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:** the Battle Mode and Story Mode top menus use the game's
  `CTopMenuWndRoot` layout: buttons 27 px apart (were 32), text 32 px from the button's
  left (was 40), and the selected button grows and pulses as in the game. The picture on
  the right (chip panel, robot, weapon) is at (182, 10) (was (192, 32)). The help text at
  the bottom uses the font's own size, 8 x 16 (was 6 x 12), on every screen.
- **Why:** the owner's PPSSPP screenshot of Battle Mode showed tighter buttons, the
  picture higher and larger help text.
- **Real or guess or not tested:**
  - Real: pitch 0x1B, places and the selected button's growth (`FUN_08ad9150`,
    `FUN_08899078`, `FUN_088999e4`, `FUN_08899e0c`); picture place (`FUN_08a604e8` with
    0x1D6 - 0x120, 10); help style from the font's cell sizes (`FUN_08b15d98` ->
    `FUN_08b15df0`).
  - Checked: a cloud screenshot of Battle Mode lies on the PPSSPP one (scaled) to within
    a pixel or two; the help text's width now matches on Battle Mode and Weapon 1.
  - Guess: the pulse curve is the port's old approximation of `FUN_0888f870`; the
    selected text takes the pulse as alpha, as the code reads.
  - Not tested: real Windows; the Story Mode hub was not screenshotted.
- **How to test:** start the game, load a save, open Battle Mode: the five buttons sit
  closer together, the picture on the right is higher, and the help text is larger.
- **Docs updated:** `docs/screens.md` (Battle Mode top menu row).
- **Known gaps:** the picture's rise-in animation.

## 2026-12-04: title bands stacked as the game does

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-p7piz7` (not merged)
- **What changed:** the title bar at the top left of the menu screens is now the game's
  stack of bands (`src/game/menu_title.c`, CMenuTitleWnd). Each screen shows its own
  name ("Hardware", "Weapon 1", "Edit Chips", "Software Setup", a chip's settings such as
  "Button Assignment") with the earlier screens' bands peeking out behind it, instead of
  "OKE Configuration" everywhere. Battle Mode has the trophy band (`bf_ttl7`), Team
  Formation the team colour (3), the System Menu "System" on colour 6. Bands slide in and
  out as in the game. The band sits 30 px further left and the text is 16 px (it was 14).
- **Why:** the owner's PPSSPP screenshots (Battle Mode, Hardware, Weapon 1, Edit Chips,
  Button Assignment) showed other titles, a trophy icon and stacked bands.
- **Real or guess or not tested:**
  - Real: the band places, text place and size, animations and push / pop rules
    (`FUN_0895f74c`, `FUN_089610ac`, `FUN_0895ef54`); the titles and colours each screen
    pushes (see docs/screens.md, "Title bands").
  - Real: band counts match the PPSSPP shots (3 on Hardware, 4 on Weapon 1 and Edit Chips).
  - Checked in the cloud: screenshots of Battle Mode, Select OKE Card, OKE Configuration,
    Hardware, Weapon 1, Software Setup, Edit Chips and Start Reticle's settings.
  - Guess: Team Formation's From Save Data sits on Transfer Team Data; Team
    Formation's other titles aren't matched to its modes.
  - Not tested: on real Windows; the Lesson screen (no band yet), Shop categories, Team
    Formation and the System Menu were not screenshotted.
- **How to test:** `cmake --build --preset m32 && ./build/pc-m32/chexa-menu-title-test -v`
  (all "ok"). In the game: Battle Mode shows a trophy band; OKE Configuration >
  Hardware > Weapon 1 shows "Weapon 1" with three bands behind it.
- **Docs updated:** `docs/screens.md` ("Title bands", and the OKE Configuration, Software
  Setup, System Menu, Team Formation rows).
- **Known gaps:** the guide arrow beside the band; the Lesson screen's "Lesson" band.

## 2026-12-04: parts list icons, name colours and cursor bar

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-k53gga` (not merged)
- **What changed:** on OKE Configuration's parts lists every armour, additional armour,
  weapon and option name has its icon before it, as does the name in the specs strip
  below. Names are coloured by the weight the OKE would have with that part on: green
  under 70 % of the payload, dark grey up to 100 %, orange up to 130 %, red over. The
  cursor is now the game's solid dark-grey bar with the name in white (it was the yellow
  pulsing frame). Bodies and CPUs have no icon, as in the game; "No Weapon" / "none"
  rows have no icon and the specs strip shows nothing for them. New `part_weight_state`,
  `part_state_color` and `part_icon` in `src/game/oke_parts.c`.
- **Why:** the owner's PPSSPP screenshot (Weapon 1, Gravestone, Cluster Hammer) showed
  icons and green names the port didn't draw.
- **Real or guess or not tested:**
  - Real: the colours and what they mean (`FUN_088dad64` puts the part on a copy of the
    card and takes `FUN_089edf40`'s weight state; `FUN_088da22c` maps it to
    0xFF539C56 / colour 8 / 0xFF0F84DF / 0xFF1717D4), the cursor's colour 8 bar
    (`FUN_088b3b8c`, no picture) and the white name inside it (stencil passes in
    `FUN_088db7a4` / `FUN_088dc490`), the icon pictures (parts 7 `bf_icon1` and 0x9F
    `bf_icon2`) and cells (`FUN_088d88a4`, `FUN_088d8770`), the places (+0xB / +0x1E,
    specs +0x12 / +0x24). So green means "fitting this part keeps the OKE light (under
    70 % of its payload)", not owned or unlocked.
  - Real: in PPSSPP Napalm Rain sits on the light bar (fitted) and Cluster Hammer under
    the dark cursor; 6760 / 10200 is 66 %, so the other two names are green.
  - Checked in the cloud: screenshots of the Body list and a weapon list (Target Drone,
    test save): colours, icons and bars as described. The Cluster Hammer list itself was
    not reproduced.
  - Guess: none in the rules. The cursor doesn't slide between rows as the game's does.
  - Not tested: Windows.
  - The body texture in the PPSSPP shot is the owner's own paint (Gravestone, paint
    pattern 1 with brown / red colours; the port draws pattern 1 the same way). No change.
- **How to test:** `ctest --test-dir build/pc-m32 -R oke_parts` (needs the disc): passes,
  with the new icon and colour checks. In the game: Battle Mode → OKE Configuration →
  Hardware → Weapon 1: icons before the names, the cursor row dark with a white name,
  other names green / dark grey / orange / red by the weight shown top right when you
  move onto them.
- **Docs updated:** `docs/screens.md` (the parts lists), `README.md`.
- **Known gaps:** the cursor's slide animation; the scroll bar is still the port's.
## 2026-12-04: the weapon's shot count on the parts screen

- **Date:** 2026-12-04
- **Branch and commit:** `claude/weapon-shot-count` `fdab53d` (PR #10, Windows checked by the owner: matches PPSSPP)
- **What changed:** on the weapon lists, Destruct. P. now shows the power, a mark and the
  number of pieces a shot fires when there is more than one, as the game draws it (for
  example Cluster Hammer "70x4P", Particle Explosive "32x8P"). Plain shells and beams
  show the power alone. New `weapon_shots` in `src/game/oke_parts.c`.
- **Why:** the last gap left on the parts screens after PR #9.
- **Real or guess or not tested:**
  - Real: the count is `FUN_088561ac`, read from the EBOOT's machine code: the weapon's
    own count (table at `0x08bd5a24`); when that is 1, the bullet's piece count
    (`0x08c69414` + 0x1C a bullet, 0 for a single bullet) or the missile's +4 x +8.
    The drawing (`CDrawNumeric`'s second number after the mark) was already ported.
  - Checked in the cloud: screenshots of the Cluster Hammer and Particle Explosive lists.
  - Checked by the owner on Windows: matches PPSSPP.
- **How to test:** `ctest --test-dir build/pc-m32 -R part_view` (needs the disc): passes,
  with a new shot count check. In the game: a weapon list with a grenade, a missile or
  a cluster weapon shows "power x count" under Destruct. P.
- **Docs updated:** `docs/screens.md` (the parts lists), `docs/DESIGN.md`.
- **Known gaps:** the main OKE view's eye (same camera function as the close-up).

## 2026-12-04: docs/mod-features, one page per non-native feature (docs only)

- **Date:** 2026-12-04
- **Branch and commit:** `claude/project-thread-1e1hbc` (commit pending, not merged)
- **What changed:** new folder `docs/mod-features/` with a page for each thing the
  port adds that the PSP game lacks: chip grid zoom, the chip grid status box,
  `--battle-hints`, keyboard / gamepad / `controls.ini`, the key names in the title
  bar, the text keyboard stand-in, the window and `--scale`, `--unlock-all`, and the
  other command-line options. Each says what it does, the buttons or keys, and its
  limits. `README.md` there indexes them and lists what was checked and found to be the
  game's own (camera modes, battle menu, System Menu, part window and others).
  `docs/controls.md` points to the folder. No code changed.
- **Why:** the owner's standing rule: every non-native feature gets its own document.
- **Real or guess or not tested:**
  - Real: every button, key and option on the pages was read from the code on `main`
    (`a98671c`): `controls.c` defaults, `oke_soft.c` (SELECT in five grid modes),
    `osk.c` (the keyboard's buttons), `battle.c` (`build_hints`), `main.c` (options),
    `sdl_platform.c` (Escape, resizable letterbox window).
  - Real: "native" for the camera modes, battle menu, System Menu and part window
    comes from their MODLOG entries and docs, which trace them to the game's code.
  - Not tested: nothing was run; docs only. "A part fitted under `--unlock-all` stays
    on the saved card" and "counter names with small letters" are marked not tested on
    their pages.
  - Not found: an OKE Configuration view zoom added by the port. The game has its own
    (L / R in a separate view mode, probably Snapshot), not ported.
- **How to test:** nothing to build. Read `docs/mod-features/README.md` on GitHub and
  try the buttons it lists in the game.
- **Docs updated:** `docs/mod-features/` (new), `docs/controls.md`.
- **Known gaps:** none known. New features must add their page in the same PR.


## 2026-11-29: parts screen numbers, units and the body close-up camera

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-c2m92k` (commit pending, not merged)
- **What changed:** on OKE Configuration's parts lists the numbers are drawn with the
  game's own digit pictures, with their units after them (kg, P, GJ and the CPU, weapon
  and option units), in the specs strip and the weight window; the weight is tinted
  green, orange or red by the weight state as in the game. The Body list's close-up now
  places its camera as the game does, so the body sits where PPSSPP shows it. New
  `src/game/numeric.c` (the game's `CDrawNumeric`); `part_view_body_camera` in
  `src/game/part_view.c`; `oke_body_box_range` in `src/game/oke_script.c`. The
  screenshot option now takes up to 64 `--shot` frames (was 8).
- **Why:** the two gaps left after PR #8 (the owner's PPSSPP screenshot of the Body list).
- **Real or guess or not tested:**
  - Real: the digit pictures (parts 0xDE / 0xDF), the unit picture and its table at
    `0x08c7af50` (read from the EBOOT at run time), each cell's unit and the weight
    window's places and tints, all from the export (`FUN_088c4814`, `FUN_088c4610`,
    `FUN_088ddd18` and the cell functions, `FUN_089f664c` / `FUN_089f67a8`).
  - Real: the close-up's eye swings round the origin, not the look-at. The export loses
    this; it comes from the machine code at `0x088fd7f0` (the eye is the translation row
    of the matrix the pitch and yaw calls multiply).
  - Checked in the cloud: screenshots of the Body list next to the owner's PPSSPP shot
    (Moonlight): digits, units and colours match; the close-up from the front matches
    within about 2 px. The old "16 px low" estimate came from shots at different turns.
  - Guess: none new in the numbers. The turn's sign follows `oke_view.c` (the flipped
    sign was tried and looks clearly wrong next to PPSSPP).
  - Not tested: Windows.
- **How to test:** `ctest --test-dir build/pc-m32 -R part_view` (needs the disc): passes,
  with the new unit, picture and camera checks. In the game: Battle Mode → OKE
  Configuration → Hardware → Body, put the cursor on Moonlight: "800P", "4440kg",
  "2200GJ", "1700P" in blue digits, "6714 / 12800 kg" at the top right with the weight in
  green, and the close-up framed like PPSSPP (top of the body near the top of the window,
  feet at the bottom).
- **Docs updated:** `docs/DESIGN.md` ("the parts screen's number pictures and the body
  close-up"), `docs/screens.md` (the parts lists), `README.md`.
- **Fix (2026-12-04):** on the owner's WSL `part_view` failed to start: "libavcodec.so.62:
  cannot open shared object file". The test now uses the number drawing, which pulls in
  code linked to libavcodec, and the test wasn't in the CMakeLists list of programs that
  get the `.deps` library folder baked in (RPATH). Added it, and the four other tests
  missing from that list (`oke_view`, `counter`, `chip_judge`, `chip_edit`). Real: the
  error and the missing list entries; checked in the cloud that the five binaries now
  carry the RPATH. Not tested: the cloud build has no libavcodec, so the owner's run is
  the real check.
- **Known gaps:** the weapon's shot count after its power isn't drawn; the main OKE view
  (`oke_view.c`) should turn its eye round the origin too (small difference, not
  changed); Shop prices and the card number are still text.

## 2026-11-29: parts screen fixes from the owner's PPSSPP screenshots

- **Date:** 2026-11-29
- **Branch and commit:** `claude/part-view-fixes` (commit pending, not merged)
- **What changed:** the five-piece windows on the parts lists (weight, specs and the part
  window) are drawn as top edge, repeated light-dark stripes, bottom edge, so they are
  striped and dark like PPSSPP instead of see-through. The parts list shows 8 rows, so
  the cursor's row is no longer hidden under the specs window. The Body list's Heat
  Resist is the body's heat value scaled by the on-board energy (it showed 100).
- **Why:** the owner's Windows and PPSSPP screenshots of the Body list.
- **Real or guess or not tested:**
  - Real: the pictures' contents (read from the disc: rows 0-8 top, 2-row stripes,
    11-row bottom); 8 rows and 1700 for Moonlight match PPSSPP; the body's heat value is
    the body table's +0x10.
  - Guess: which stripe picture the game repeats; the Heat Resist scaling away from 100 %
    on-board energy.
  - Checked: the spin direction is already clockwise from above (the owner's check), no
    change.
  - Not tested: Windows.
- **How to test:** `ctest --test-dir build/pc-m32 -R "oke_parts|oke_view|part_view"`: all
  pass. In the game: OKE Configuration → Hardware → Body: the windows are striped, 8
  names show and the highlighted one is fully visible, Heat Resist shows four digits.
- **Docs updated:** `docs/DESIGN.md`, `docs/screens.md`.
- **Known gaps:** the Body close-up sits about 16 px low; units and number pictures.

## 2026-11-29: the spinning part window on the parts lists

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-klb1pg` (commit pending, not merged)
- **What changed:** OKE Configuration's parts lists now show the game's small window at
  the top right (352, 35) 128 x 128, with the part under the cursor turning in 3D: CPUs,
  armour, additional armour (drawn over the card's armour plate, as the game does),
  weapons and options use their own models from `parts/hard/gmo/`; the Body list shows a
  close-up of the body's OKE model. New `src/game/part_view.c`. Also fixed in `gmo.c`: a
  bone can draw several parts; the reader kept only the last one, so 18 of the 96 part
  models drew half (a CPU showed only its green ring).
- **Why:** the owner noticed PPSSPP's turning part window, which the port left out.
- **Real or guess or not tested:**
  - Real (from the Ghidra export, `CEquipmentViewerWnd` and the viewer at `+0xD0`): the
    window's place and size, its frame pictures 0xD4-0xD8, which model each part shows
    (the table at `0x08c7d3c0`, read from your EBOOT), the camera 24 back with a 30-degree
    view, the 0.47 rad tilt, the angle losing the frame's time (about one turn in 6.3 s),
    the body viewer's pitch -0.4, +0.018 a frame, its table at `0x08c7e9f0` and its view
    rectangle. The multi-part bones: checked on all 96 models.
  - Checked in the cloud screenshots: the MP-100H looks like the one in the owner's
    PPSSPP screenshot (a pod with two side cylinders) and about the same size in the window.
  - Guess: which way it turns; the body's camera (the export loses the turn of its eye
    offset), so how close the body looks; the body's colours (the card's); no light; the
    window's see-through inside (PPSSPP's is dark grey with stripes).
  - Not tested: Windows, the spin side by side with PPSSPP, the Body list against PPSSPP.
- **How to test:** `cmake --build --preset m32 && ctest --test-dir build/pc-m32 -R part_view -V`:
  15 `ok` lines and `OK`. In the game: Battle Mode → Continue → OKE Configuration →
  Hardware → CPU: the window at the top right shows the CPU under the cursor turning
  slowly; move the cursor and it changes. Try Weapon, Option, Additional Armor and Body.
- **Docs updated:** `docs/DESIGN.md` ("Plan: the spinning part window"), `docs/screens.md`
  (the parts lists row).
- **Known gaps:** the window's dark inside, the light, the equipment icon before the
  names (still not drawn), the window's slide-in.

## 2026-11-29: the System Menu and the player-name keyboard

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-kobtfp`, `513ab73` (not merged)
- **What changed:** System Menu (Battle Mode and the Story Mode hub) now opens the
  game's own menu instead of the port's "Save your progress?" question. The items
  come from the save's menu limits: Save Game, Load Game, Sound Levels, Customize
  Music, Replay, Backlight, Change Player Name, Installed Data, Title Screen. Save Game
  opens the file list at once. Change Player Name opens the keyboard ("Enter Player
  Name", 12 characters) and writes the name into the save and into the owner name of
  the player's teams. Title Screen asks "Return to Title Screen?" and goes back to the
  title. Starting a new Battle Mode game now asks for the player's name ("Input Player
  name", starting from "Player") instead of skipping it.
- **Why:** the owner: "the system menu only seems to have the ability to save with no
  character entry".
- **Real or guess or not tested:**
  - Real (read from the game's code): the nine items and their ids, which menu-limit
    word shows each, the texts and help lines (design strings 0xA7 / 0xB8 + id), what
    Save Game, Change Player Name and Title Screen do, the keyboards' titles, starting
    text and 12-character limit, where the name is stored.
  - Port's guess: the System Menu's title band and title text, the Title Screen
    question starting on No.
  - Tested in the cloud with the owner's disc (offscreen, screenshots looked at):
    a new Battle Mode game asks the name, the System Menu shows 7 items, Change Player
    Name shows that name and changes it, Save Game writes `NEWDATA.CHE` with the name
    in it ("Player Name:" line in PARAM.SFO), Title Screen goes back to the title from
    Story Mode. The owner's Story Data `AA.CHE` shows 6 items, without Change Player
    Name (its menu-limit word is 0 in that save).
  - **Not tested:** on real Windows; against PPSSPP (which items PPSSPP shows in Story
    Mode at that point).
- **How to test:** `ctest --test-dir build/pc-m32 -R savedata_roundtrip` (4 new name
  checks). In the game: Start Game → Battle Mode → Yes: a keyboard titled "Input
  Player name" with "Player" in it; Start accepts. Then System Menu: a list of items;
  Change Player Name opens a keyboard with your name.
- **Docs updated:** `docs/screens.md` (new "System Menu" section, phase 7 row, the
  gaps list), `docs/story.md` (System Menu row).
- **Known gaps:** Load Game, Sound Levels, Customize Music, Replay, Backlight and
  Installed Data only show their name in the help line. The keyboard is still the
  port's stand-in for the PSP's.

## 2026-11-29: zoom levels for Software Setup's chip grid

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-isv1as`, `4058882` + `21de7cf` (PR #5, not merged)
- **What changed:** in Software Setup, SELECT now cycles the chip grid's zoom: 100 %
  (the game's view), 75 %, 50 %, 33 % and **Fit**, which shows the whole program
  (main area and both sub-programs) at once. Small programs skip levels they don't
  need (a 6 x 6 program goes 100 / 75 / 50 / Fit). The level is shown in the info box
  at the top right ("Zoom 50 %  (SELECT)") and kept until the game is closed. Zoomed
  out, the cursor still scrolls the grid with the game's scroll box (in screen
  pixels), a side that fits on screen is centred, and the mini-map's white "visible
  part" frame grows with the zoom. New pure functions `soft_zoom_fit`,
  `soft_zoom_scale`, `soft_zoom_next`, `soft_grid_px` and a test,
  `chexa-soft-zoom-test` (no game files needed).
- **Why:** the owner can't see their whole chip program while editing: at the game's
  full size only about four cells fit across the screen.
- **Real or guess or not tested:**
  - Real (Ghidra export): the game has no zoom. `CPgChipWnd::Create` (`FUN_08a25f84`)
    makes the window at scale 1.0 and nothing changes it; the only "scale level" in the
    program code is `PGCHIP::CRange`'s (range chips). Edit Chips (`FUN_08a7d644`) reads
    cross, circle, triangle, square, L, R; no pad query in `CSoftDesignMngr`'s code reads
    SELECT or START. So SELECT is free there, and 100 % stays the default.
  - Port's choice: the levels, SELECT as the button, where Fit puts the grid (x 4 to
    the info box, y 24 to the help line at 226; the 24 is the title band's height as
    the port draws it, a guess), centring, keeping the level between visits.
  - Checked in the cloud (Linux, 32-bit build, the owner's EBOOT and disc staged into
    the cloud machine, nothing committed): `chexa-soft-zoom-test` passes; screenshots
    of a 6 x 6 and a 15 x 15 + 7 + 7 program at every level look right (kept out of the
    repo). The full test suite: 27 pass, 4 skip, 3 fail only because the staged disc
    copy lacks voice.dat, the music and the movie folder (io_disc, story_steps,
    music_decode); not caused by this change.
  - Windows: the MinGW cross build compiles with no warnings (built without libavcodec,
    since the cloud can't download FFmpeg); not run. Not tested on real Windows, nor with a
    real controller's Back button. No PPSSPP comparison is possible: the game has no zoom.
- **How to test:** `cmake --build --preset m32 && ctest --test-dir build/pc-m32 -R soft_zoom -V`:
  you should see `passed: 0 failure(s)` and lines like
  `15 + 7 + 7: SELECT from 100% goes 75% 50% 33% Fit 100% 75%`. In the game: Battle
  Mode, OKE Configuration, Software, Edit Chips; press Right Shift (or the
  controller's Select / Back) a few times. The grid shrinks each press, the box at the
  top right says the level, and at Fit the whole program is on screen.
- **Fix (second commit):** the test failed on the owner's WSL with `libavcodec.so.62:
  cannot open shared object file`: `chexa-soft-zoom-test` links the game library, which
  links libavcodec from `.deps/sysroot`, but it wasn't on CMake's list of programs that
  get that folder baked in (RPATH). Added it. Reproduced in the cloud after installing
  libavcodec (same error before, passes after).
- **Docs updated:** `docs/DESIGN.md` ("Plan: zoom levels for the chip grid"),
  `docs/controls.md` (SELECT in Software Setup, the real / port's table),
  `docs/screens.md` (the chip areas row), `README.md`.
- **Known gaps:** at Fit a 15 x 15 program's cells are about 10 pixels in the PSP's
  480 x 272 frame (20 on the default 2x window): the program's shape, chip colours and
  arrows read, the chip faces are hard to make out. A sharper Fit would need the grid
  drawn at the window's resolution. The level isn't saved in the config file.
## 2026-11-29: battle camera modes (Active, Tracking, Manual)

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-qmst2f`, `df19e12` (PR #4, not merged)
- **What changed:**
  - The battle menu's **Camera Mode** now changes the camera:
    - **Active:** TV-style cuts every 3 s between six kinds of shot (orbit, behind,
      fly-by, side view of two OKEs, from beyond, and an overview during the start
      countdown). The d-pad turns the view, circle cuts at once.
    - **Tracking:** behind the watched OKE. The d-pad orbits, triangle / circle zoom,
      square / cross raise and lower the look point.
    - **Manual:** a free camera. The d-pad turns, triangle / circle fly, L / R slide,
      square / cross go up and down, the left stick picks the watched OKE.
  - The camera now updates in the battle update (it used to in drawing), stops while the
    battle menu is open, and keeps moving in START's pause (Active's cuts wait).
  - Files: new `src/game/battle_camera.c` / `.h`; `battle.c` (feeding it, the stick
    switch, the view's up vector); new test `tests/battle_camera_test.c`.
- **Why:** the owner asked for the camera options; the menu saved the choice but the
  camera never changed.
- **Real or guess or not tested:**
  - **Real:** the three modes, the six shots and how they are picked, the limits, the
    button steps and the easing, read from `CBattleSceneCamera` (`FUN_0886d5f4`,
    `FUN_0886db78`, `FUN_0886e088` / `FUN_0886eeec`, `FUN_0886f628` / `FUN_0886ad98`,
    `FUN_08871044`-`FUN_08874228`).
  - **Guesses:** "in action" from the port's firing / attacking / flinching state; the
    fly-by's lift over a hill; the field of view (the port's 55°).
  - **Not ported:** the RC view for a battle where you drive an OKE (the old chase view
    stays there), the Change Camera View chip's views, the replay camera.
  - **Not tested:** on Windows, and not compared with PPSSPP.
- **How to test:** `ctest --test-dir build/pc-m32 -R battle_camera` (31 checks, "OK").
  In a battle: SELECT, Camera Mode, pick each one and close the menu. Active should cut
  every few seconds; Tracking should sit behind your OKE and move with the d-pad and face
  buttons; Manual should fly with the d-pad, face buttons and L / R.
- **Docs updated:** `docs/battle.md` ("Battle camera modes", the camera rows),
  `docs/DESIGN.md` (the plan), `README.md`.
- **Known gaps:** the player's OKE in Story mission 39 (body 31) sits low in the
  Tracking view, as it did in the old chase view: possibly its skeleton against its mesh,
  not checked.

## 2026-11-29: battle menu (SELECT), pause (START) and battle speed

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-qmst2f`, `d225302` (PR #4, not merged)
- **What changed:**
  - **SELECT** in a battle opens the game's battle menu. It holds the display options
    and Battle Speed, with the help text at the bottom and Restart / End Battle / Quit
    and their Yes / No question.
  - **START** pauses, with the PAUSE banner.
  - **Battle Speed** changes how often the battle steps:
    - Normal: every update.
    - Slow: every 0.1 s.
    - Frame: every 0.5 s.
    - Fast: as fast as the PC can go.
  - The chip window keeps the last step's chips until the next step.
  - Files: new `src/game/battle_pause.c` / `.h`; `battle.c` (input, stepping, drawing);
    `battle_menu.c/.h` (the battle's kind); `savedata.c/.h` (a setter for the display
    words).
- **Why:** the owner's report: Start and Select did nothing in missions. The owner
  needs the battle speed to see where a robot's program gets stuck.
- **Real or guess or not tested:**
  - **Real:**
    - the menu's rows, text, layout and pictures (`CBattleMenuWnd`, `FUN_08835708` /
      `FUN_08835b40`);
    - the row masks per battle kind and the unlocks;
    - the radar level rules;
    - the pause window;
    - the speed rule (`CBattleScene` update at `0x08865100`).
  - **Guesses:**
    - Story Mode battles use the Test Program's rows (Restart, End Battle), going by the
      owner's PPSSPP screenshot. The game's flow for this isn't traced.
    - Fast's real rate depended on the PSP's CPU. The port runs 30 steps per drawn
      frame, within about 12 ms.
    - After End Battle / Quit, the port goes back to the menus with no result.
  - **Not ported:** the camera modes, the replay camera, the OKE notes window, the
    cursor's breathing highlight.
  - **Checked:** test `battle_speed` passes. Cloud screenshots show the menu, PAUSE, Slow
    (the timer at 296.4 s) and Fast (the battle over in a few seconds).
    **Windows (owner, 2026-11-29):** pause, the menu, the speeds and End Battle
    confirmed.
- **How to test:** build and deploy, then start a mission.
  - Press START (Space): PAUSE shows and the timer stops. Press START again to resume.
  - Press SELECT (Right Shift, or Back / Select on the pad): the menu opens over a
    darkened screen.
  - Go down to Battle Speed and press left / right. The timer and the robots then move
    at that speed.
  - SELECT or cross closes the menu. End Battle asks "End battle?", and Yes leaves the
    battle.
- **Docs updated:**
  - `docs/DESIGN.md` (plan);
  - `docs/battle.md` (table rows, the "Battle menu, pause and speed" section, tests);
  - `README.md`.
- **Known gaps:** the gaps listed under "Not ported".

## 2026-11-29: each OKE's own colours and emblem in battle

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-qmst2f`, `d225302` (PR #4, not merged)
- **What changed:** in battle every OKE now wears its own main / accent colours and
  emblem from its hardware block, instead of the paint files' placeholder red (pink)
  on every robot. `src/game/battle.c` (scene load).
- **Why:** the owner's report: the equipped colour scheme changed in missions and all
  robots, friend or foe, had the same colours.
- **Real or guess or not tested:**
  - Real: the game's battle setup recolours each OKE from its card
    (`CBattleOkeSetupBody::SetupPaint` `FUN_0885a678`, `FUN_08859da8`), the same
    routine the design viewer uses, which the port already had.
  - Checked by a cloud screenshot (story step 48: the enemies grey / blue instead of
    pink). No automated test for the battle wiring. **Windows: confirmed by the owner
    (2026-11-29).**
  - The polish / specular colour (+0x250) isn't ported.
- **How to test:** build and deploy, start any mission: your OKE has the colours shown
  in OKE Configuration (e.g. Bernie dark green and red), and the enemies have their own.
- **Docs updated:** `docs/battle.md` ("Colours, polish and emblem" row).
- **Known gaps:** polish; the floor still uses one tile texture.

## 2026-11-29: battle HUD like PPSSPP (windows, round radar, chip window) and chip faces

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-qmst2f`, `2729548` (PR #4, not merged)
- **What changed:**
  - Battle HUD: windows are translucent again (the 3D effects pass left blending off);
    only the windows the game shows are drawn, in the game's order, from the save's
    display settings and unlocks; the port's own name / team / percent text is gone;
    HUD text uses the game's 8 x 8 font and colours; the button hints need
    `--battle-hints`.
  - The round OKE radar (the default): heading-up, centred on the watched OKE, zoom
    levels LV01-LV04, range rings, red field edge clipped to the disc, team marks with
    numbers, "LVxx" and "500M".
  - The chip-program window: a small picture of the watched OKE's program, chips
    coloured by group with their arrows, white squares on the chips run this frame.
  - Chip grid faces: Rotate (0x1F), Quick Rotation (0x22) and the other table-picked
    faces no longer draw scattered glyphs; Move / Rotate show the infinity mark.
- **Why:** the owner's PPSSPP comparison screenshots of Battle Mission 7 and the chip
  grid.
- **Real or guess or not tested:**
  - Window table, visibility rules, draw order, font, radar, chip window, face glyph
    mask: real (from the Ghidra export; tables read from the EBOOT at run time).
  - Radar mark cull radius 36 px: guess (`DAT_08c7f5c8` is set at start-up).
  - Clearing the radar window's stencil first: port's choice, to get what PPSSPP shows.
  - Pink squares in the chip window (result not 0): not checked against the game.
  - Map radar (display setting 1): not compared with PPSSPP.
  - Checked by cloud screenshots (Linux, story step 48) only. **Windows: not tested.**
- **How to test:**
  - `cmake --preset m32 && cmake --build --preset m32`
  - `build/pc-m32/chexa-hud-test -v`: 12 "ok" lines, then OK.
  - `build/pc-m32/chexa-chip-face-test --disc /path/to/disc -v`: "default chips' face
    glyphs inside sd_cicn0's table (0 out of range)" and "Rotate (0x1F) default face:
    glyph 5".
  - In a battle with the HUD windows unlocked (e.g. Battle Mission 7 from your save):
    the radar at the bottom left is a dark disc with your OKE's mark in the middle
    pointing up, "LV0x" and "500M" under it, and the red field edge when near it; the
    chip window at the top left shows the program with white squares moving. Compare
    with PPSSPP.
- **Docs updated:** `docs/battle.md` (new "Battle HUD" section, the HUD rows),
  `docs/screens.md` (chip faces), `README.md` (tests list).
- **Known gaps:** weapon gauge, damage console, counter channel and alerts; radar
  shots / beams / mines; face numbers (e.g. a Rotate's angle); the floor uses one tile
  texture for the whole map and the OKEs' paint colours look wrong (both not fixed
  here).

## 2026-11-29: the parts list screen in the game's layout (lesson boxes)

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-oif4f0`, `2137de2` (not merged)
- **What changed:** OKE Configuration's parts lists (Hardware → Body, CPU, Armor
  Thickness, Additional Armor, Weapon, Option) are drawn as the game places them: the
  list at the top left (2, 24) 164 x 141 with 16 px rows, a weight window at the top
  right (292, 2) 188 x 30 (the weight with the part under the cursor, "/", the
  payload) and a specs strip along the bottom (-10, 165) 500 x 62 with the part's name
  and its numbers in the game's cells. Before, the port drew its own layout (a wider
  list with a title and a big panel on the right), so Chi-Ling's orange box in the
  lessons pointed at empty space. New numbers in `oke_parts.c` for the cells (body type,
  CPU speed and memory, the armour, additional armour and option tables, weapon power,
  launch heat and impact heat). `scene_highlights` (scene.c) collects a script's
  highlight boxes for the test.
- **Why:** the owner's screenshots of the Armor Thickness and CPU lessons: the box
  wasn't over anything.
- **Real or guess or not tested:**
  - Real: the box code already matched the game (`FUN_088e6e30` op 0x29); the boxes'
    numbers are the disc's (read from the owner's ISO, not copied into the repo); the
    windows' places and sizes, the rows, the cells' places and which numbers go in them
    (CHardDesignMngr's Initialize and the windows' draw functions, see docs/DESIGN.md).
  - Checked offline (a Python copy of the test's rules on the boxes read from the ISO,
    nothing committed): with the new layout every box of tutorial12c / 16c / 23d lands on
    a window or a cell except (312, 22, 68, 38); with the old layout none did.
  - Guess / port's: how the five-piece windows (parts 0xCA-0xCE, 0xCF-0xD3) are
    stretched, the scroll bar's look, the "on the card" bar's colour 10 at full alpha,
    text instead of the number pictures. Not drawn: the viewer window (part picture),
    the equipment icon, the weapon's shot count, the ammo window.
  - Not tested: the C test with the disc (the cloud has no EBOOT.elf; it skips), the
    screen itself, Windows, PPSSPP comparison. The new stat numbers are not checked
    against PPSSPP.
- **How to test:** on WSL, `cmake --build --preset m32 && ctest --test-dir build/pc-m32 -R oke_parts -V`.
  You should see `oke_parts` pass and, with `-V`, no `MISS` line except one for
  `tutorial12c box (312, 22, 68, 38)`. In the game: Story Mode, retake the Armor
  Thickness lesson (Lesson Day with "Armor Thickness"); the box should sit on the list,
  then on the weight at the top right, then on the specs strip at the bottom.
- **Docs updated:** `docs/DESIGN.md` (plan), `docs/screens.md` (the parts lists row),
  `STATUS.md`.
- **Fix after the owner's first run:** `chexa-oke-parts-test` failed to start on WSL
  ("libavcodec.so.62: cannot open shared object file"): the test now uses `scene.c`,
  which links the music code, and the test wasn't in CMakeLists.txt's list of programs
  that get the `.deps` library path (RPATH). Added it there.
- **Owner's Windows run (2026-11-29):** the boxes land on the list, the weight window,
  the specs strip and the CPU cells. The box (312, 22, 68, 38) is on the lesson's
  "Armor Overview" slide (the weight number), which the script shows as its background:
  that was right all along. The five-piece windows look streaky (the port's guess at
  how the pieces are laid out).
- **Known gaps:** the five-piece windows' look; the list's per-row weight colours and
  size icons (seen on the slides). Other screens whose layout is "the port's" (the Hardware
  menu, Select OKE Card, Team Formation) may have the same problem in their lessons.

## 2026-11-29: STATUS.md and MODLOG for the late chips merge

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-7e9amh` (restarted from main after PR #1)
- **What changed:** STATUS.md and the late chips' MODLOG entry say PR #1 is merged
  into main (`52892b9`) and that the owner's WSL run with the disc passed 33 of 33.
- **Why:** the owner asked for it.
- **Real or guess or not tested:** docs only; the test count is the owner's report.
- **How to test:** read STATUS.md.
- **Docs updated:** `STATUS.md`, `MODLOG.md`.
- **Known gaps:** none.

## 2026-11-29: the late chips that did nothing (target judges, options, line of fire)

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-7e9amh`, `1ffdaf9` (merged into main as `52892b9`, PR #1)
- **What changed:** 10 of the 11 chips that did nothing in battle now act, written
  from their `CBattleOke` code in the Ghidra export: Determine Remaining (0x0A),
  Assess Target Movement (0x15), Target Code (0x16), Target Lock-On Alert (0x17),
  Target Weapon (0x18), Assess Line of Fire (0x19), Activate Option (0x2D), Change
  Sight Location (0x30), Change Camera View (0x33) and Alert (0x34). Options now have
  uses and a run time, and Input Counter 0x20-0x23 read the uses left. All in
  `src/game/battle_sim.c`; new fields in `battle_sim.h`.
- **Why:** the coverage audit (`docs/coverage.md`) listed them as doing nothing; most
  programs from Story step 26 on use them.
- **Real or guess or not tested:**
  - Real (from the export): Determine Remaining, Target Movement (with the action
    categories of `FUN_0884cee8`), Target Code, Lock-On Alert, Target Weapon, Activate
    Option's uses / refusals / run time, Change Sight Location's stored value, the
    Alert and Camera View parameters.
  - Guess: the option timer counting down by frame time; Line of Fire's aim point (the
    target's bone 0, or 200 ahead without a lock) and start point without a readied
    weapon; Line of Fire's team table fallback (own team) when the EBOOT can't be read;
    the alert clearing itself when its time runs out; Camera View's "next mode" from no
    mode yet.
  - Port's: the stand-in Jump / Defense / firing count by their action kind in Target
    Movement; Line of Fire's ground and obstacle checks never block (flat ground, no
    obstacles in the battle).
  - Tested in the cloud: new `chexa-chip-judge-test` (ctest `late_chips`, no disc)
    passes 47 of 47; `ctest --test-dir build/pc-m32` 33 of 33 pass, but the 26 tests
    that need the disc were skipped there.
  - Tested on WSL after the merge (the owner's run, with the disc): ctest 33 of 33
    pass on main.
  - **Not tested**: Windows; PPSSPP comparison.
- **How to test:** `cmake --build --preset m32 && ctest --test-dir build/pc-m32`: all
  pass, including `late_chips`. `build/pc-m32/chexa-chip-judge-test -v` prints one
  "ok" line per check and "PASS: 47 of 47 checks passed". In the game,
  `--debug-actions` logs "alert:" and "camera view:" lines when those chips run.
- **Docs updated:** `docs/battle.md` ("The target judges and the other late chips",
  the Input Counter table, the audit table), `docs/coverage.md`,
  `docs/program-format.md` (the chip tables), `docs/DESIGN.md` (the plan), `README.md`
  (tests list).
- **Known gaps:** Set Flying Altitude (0x2C) still does nothing: its function isn't in
  the export (needs `asm/` from WSL) and flying isn't simulated. Options have no
  effects. Change Sight Location doesn't change the aim (`FUN_0881efcc` missing). Alert
  and Camera View change nothing on screen. Line of Fire can't see ground or obstacles.

## 2026-11-29: STATUS.md for the --mission and --unlock-all changes

- **Date:** 2026-11-29
- **Branch and commit:** main
- **What changed:** STATUS.md has a new top section on the `--mission` range check
  and `--unlock-all` covering parts: what changed, the merge commits, what was tested
  on WSL and what isn't tested yet. The counter chips' test count notes 32 of 32 now.
- **Why:** the owner asked for it.
- **Real or guess or not tested:** docs only; the numbers are from the test runs
  recorded in the two entries below.
- **How to test:** read STATUS.md.
- **Docs updated:** `STATUS.md`.
- **Known gaps:** none.

## 2026-11-28: --unlock-all offers every part too

- **Date:** 2026-11-28
- **Branch and commit:** `unlock-all-parts` (not merged). Branched
  from `mission-range-check` (`f867ec5`), so it carries the `--mission` fix.
- **What changed:** with `--unlock-all`, OKE Configuration's parts lists (bodies, CPUs,
  armour, additional armour, weapons, options) offer every part, in Story Mode and
  Battle Mode, as the chip editor already offered every chip. One line in `owned()`
  (`src/game/oke_parts.c`). The save isn't changed: without the flag nothing differs.
- **Why:** the owner asked for it, to test parts in Story Mode without playing to them.
- **Real or guess or not tested:**
  - The flag is the port's, not the game's (a testing aid).
  - Tested on WSL: `oke_parts` new check: a new Story save with the flag lists 153
    parts, the same as a new Battle Mode save (151) plus bodies 14 Hades and 33
    Nidhogg; without the flag the Story save lists 1. With `owned()` reverted the
    check fails (checked). `ctest --test-dir build/pc-m32` 32 of 32 pass. The Windows
    build compiles.
  - Not tested: the screens in the running game (OKE Configuration with the flag), and
    Windows.
- **How to test:** `ctest --test-dir build/pc-m32 -R oke_parts` passes;
  `build/pc-m32/chexa-oke-parts-test -v | grep unlock` prints "153 parts listed
  (Battle Mode 151, Story without it 1), bodies 37 (Battle Mode 35)". In the game:
  `chexa-pc.exe --disc C:\psp\chexa --startup --unlock-all`, Story Mode, OKE
  Configuration: every list is full, Hades and Nidhogg among the bodies.
- **Docs updated:** `docs/coverage.md`, `docs/screens.md` (the parts lists).
- **Known gaps:** Hades and Nidhogg still show in the Shop in Battle Mode (it reads the
  save, which the flag doesn't change). The Shop's "Other" items aren't touched.

## 2026-11-28: --mission refuses numbers past the mission records

- **Date:** 2026-11-28
- **Branch and commit:** `mission-range-check` (not merged)
- **What changed:** `--mission N` accepts only 0 to 48. Anything else (49, 200, -1,
  `abc`, `3x`, empty) prints "--mission: 'X' is not a mission number (0 to 48)" and
  exits with code 2 before loading anything. `MISSION_COUNT` moved from
  `battle_menu.c` to `battle_menu.h` so `main.c` uses the same number.
- **Why:** there was no upper check. `--mission 49` and `--mission 200` built a battle
  from the bytes after the table (seen before the fix: "Battle Mission 2" on stage 1 or
  0, then "[battle] can't read" with garbage). `atoi` also turned `abc` into mission 0.
- **Real or guess or not tested:**
  - Real: 49 records (the existing `MISSION_COUNT`, `CBattleMissionDataBase`).
  - Tested on WSL: the bad values above are refused with exit 2; `--mission 0` and
    `--mission 48` still start Battle Mission 1 and 49; new ctest `mission_range`;
    `ctest --test-dir build/pc-m32` 32 of 32 pass. The Windows build compiles.
  - Not tested: on Windows.
- **How to test:** `cmake --build --preset m32 && ctest --test-dir build/pc-m32 -R
  mission_range` ("1 tests passed"); `build/pc-m32/chexa-pc --mission 49; echo $?`
  prints the message and 2.
- **Docs updated:** `docs/battle.md` (the `--mission` paragraph).
- **Known gaps:** none.

## 2026-11-28: merge the counter chips into main, STATUS.md

- **Date:** 2026-11-28
- **Branch and commit:** merged `claude/project-thread-r2vkex` (`d38a898`) into main as
  `729d941` (branch kept), pushed. STATUS.md and this entry: on main, not
  committed yet.
- **What changed:** main now has the 7 counter chips. STATUS.md says so, lists the
  guesses and what isn't done, and points to `docs/coverage.md`.
- **Why:** the owner asked for the merge and a status update.
- **Real or guess or not tested:**
  - Tested on WSL with the game files: `ctest --test-dir build/pc-m32`, 31 of 31 pass
    (including `battle_presets`, `battle_teams`, `pgchip_all_records`, which the cloud
    run skipped); `counter_chips` 75 of 75 checks.
  - Not tested: Windows, comparison with PPSSPP.
- **How to test:** `cmake --preset m32 && cmake --build --preset m32 && ctest --test-dir
  build/pc-m32`: "100% tests passed, 0 tests failed out of 31".
- **Docs updated:** `STATUS.md`.
- **Known gaps:** as in the entry below.

## 2026-11-29: the counter chips in battle

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-r2vkex`, `d38a898` (merged into main as `729d941`)
- **What changed:** the 7 counter chips (Input 0x05, Control 0x06, Send 0x07, Receive
  0x08, Assess 0x1A, Counter-Type Reticle 0x28, Counter and Lock-On 0x31) now work in
  battle instead of doing nothing. Each OKE has 8 counters (value x 100) and each team
  shares 8 channels. New `src/game/pgcounter.c` (the arithmetic), new test
  `chexa-counter-test` (ctest `counter_chips`). Move Reticle's sight code is shared
  with Counter-Type Reticle (`sight_to`), with no change to what it does.
- **Why:** programs from story step 44 on (and many arena / late opponents) branch on
  counters; Assess Counter always said "no", so they took one path only.
- **Real or guess or not tested:**
  - Real (read from the Ghidra export): the storage and clamps, the team channels,
    all 19 Control Counter operations and their refusals, Assess Counter's
    comparison, Counter-Type Reticle, Counter and Lock-On's number rule, and 36 of the
    44 Input Counter sources.
  - Guess: power's base (the export loses that argument), the world origin and zero
    heading for the position / heading sources, the sign of the direction / elevation
    to the target, Counter and Lock-On's range check (a +-500 square; the function's
    body is missing), OKE numbers in the port's order, counters starting at 0.
  - Not done: Input Counter's fuel (reads full), options 0x20-0x23, action code
    0x10 / 0x15, the sight's elevation.
  - Tested (cloud, no disc): `chexa-counter-test`, 75 of 75 checks pass; the whole
    ctest run passes, but every test that needs the disc was skipped there.
  - Not tested: the battle tests with the game files (`battle_presets`,
    `battle_teams`, `pgchip_all_records`), Windows, and any comparison with PPSSPP.
- **How to test:** `cmake --preset m32 && cmake --build --preset m32`, then
  `build/pc-m32/chexa-counter-test -v` (every line "ok", last line
  "PASS: 75 of 75 checks passed") and `ctest --test-dir build/pc-m32` (all pass).
  In the game: a story step 44 program that sends a counter from one OKE and
  branches on it in another should now take the branch, as in PPSSPP.
- **Docs updated:** `docs/battle.md` ("Counters", the audit row, the presets note),
  `docs/coverage.md`, `docs/program-format.md` (counter chip bytes), `docs/DESIGN.md`
  (the plan), `README.md` (new files).
- **Known gaps:** the Input Counter sources above; nothing compared with PPSSPP yet.

## 2026-11-29: coverage audit of chips and parts (docs only)

- **Date:** 2026-11-29
- **Branch and commit:** `claude/project-thread-96esrd`, not committed yet (not merged)
- **What changed:** new `docs/coverage.md`: every chip type (53) and every part
  category, marked handled / partial / stand-in / not done, with the code or test
  behind each mark. No code changed.
- **Why:** testing so far only covered the first lesson days; the owner asked whether
  the later chips and parts were taken into account.
- **Real or guess or not tested:**
  - Real: each chip's status is read from `src/game/battle_sim.c` (its `CPgChipTarget`
    table) and the docs it cites.
  - Real (owner's run): Button Input is unlocked first (step 2), all 52 by the end;
    step 44 unlocks the counter chips 6, 7, 8, 0x1A, 0x28, 0x31.
  - Real (owner's full run, same day): the chips are listed by the story step that
    unlocks each one, all 52 (`chexa-story-test -v 2>/dev/null | grep "unlocks chip"`).
  - Not tested: nothing was built or run; the Ghidra export was not opened.
- **How to test:** read `docs/coverage.md`; run the command above and compare.
- **Docs updated:** `docs/coverage.md` (new).
- **Known gaps:** the Story order of parts is not extracted; which bodies fly or hover
  is not mapped; missile guidance status is unsure.

## 2026-11-28: melee-lunge (the Far attack leaps, gravity per stage)

- **Date:** 2026-11-28
- **Branch and commit:** `melee-lunge`, not committed yet (not merged)
- **What changed:**
  - The motion step has a height, a vertical speed and an airborne flag. 0x20E pushes
    up (channel 4); gravity acts while airborne; the 12/s brake works only on the
    ground; landing is at 0.3 above the ground; 0x208 value 0 holds the script while
    airborne.
  - Gravity comes from the map (`terrain_gravity`: CHLG +8 → CStageSetup → 117.6 /
    19.6 / 294), logged as `[battle] map NN gravity G`.
  - The model, its marker and its attack segments are raised by the leap's height.
  - `--debug-actions` logs an `[attack]` line every frame of an attack: distance along
    and across, height, top, airborne, speeds.
  - `chexa-battle-test --lunge` (CTest `battle_lunge`) and a gravity check in the
    story test; `--dump-script BODY ID` prints a body's motion script.
- **Why:** the play-test report: the lunge was too short and the OKE didn't leap.
- **Real or guess or not tested:**
  - Real (Ghidra export): Low and High have no push; Far's 0x20E + 0x200 pushes; gravity
    only while airborne; the brake only on the ground; the 0.3 contact; 0x208; the
    stage gravity table; no range scaling (modifier 0 at 100, or 4).
  - Real (tests): Far leaps 2.68 high for 0.40 s and moves 30.5 forward; Low and High
    stay on the ground; Auto picks 0x22 far off and 0x24 near; map 07 is 19.6, maps 10
    and 13 are 294. Without the up push the test fails (7.3 forward, no height).
  - Guess: zeroing the downward speed on landing (not in the export's landing branch);
    the expected numbers are worked out by hand from the game's rules, not measured
    in PPSSPP.
  - Not tested: on Windows; against PPSSPP; how it looks (a screenshot can't show the
    height); the camera during a leap (stays on the ground point).
  - Known: poses run a step longer than their frames (Low 35 for 32, High 46 for 42);
    fixing it broke `battle_turn`, so it's left and recorded.
- **How to test:** `ctest --test-dir build/pc-m32 -R "battle_lunge|story_steps"`, or
  `build/pc-m32/chexa-battle-test --lunge -v` (six lines, Far: top 2.68, airborne 0.40
  s, moved 30.48). On Windows: mission 1 with `--debug-actions`, press Circle at the
  start: the Agrios leaps forward; the log shows `[attack] ... airborne` lines with
  the height up to about 2.7.
- **Docs updated:** `docs/battle.md` ("The four attacks", "The attack lunge",
  `--debug-actions`), `docs/DESIGN.md` (plan), `README.md`, `oke_script.h`.
- **Known gaps:** flying and hovering bodies, 0x208 value 1, the flat ground in the
  simulation, the camera height.

## 2026-11-28: story-save-mission, part 2 (Battle lists items by their menu words)

- **Date:** 2026-11-28
- **Branch and commit:** `story-save-mission` `1786d17` (not merged)
- **What changed:**
  - The Battle screen lists an item only when its menu word (0x35 + item) is on, as
    the game's `setupTopMenu` (`FUN_088838f8`) does. A word at 2 shows the "new" mark,
    and choosing the item clears it (`FUN_0893bb9c`). Story Mode never lists
    Matchmaking; Battle Mode never lists Mission.
  - A greyed Mission shows help 0x15 instead of Mission's usual help (`FUN_08882d20`).
  - Story test: a new story's Battle lists Mission alone (after `tutorial01a`, which
    turns its word on); with all four words on, Story Mode lists Test Program and
    Battle Arena but not Matchmaking; Battle Mode's new game lists Test Program,
    Battle Arena and Matchmaking, not Mission.
- **Why:** the owner asked for it after part 1 found the port listed all four items
  whatever the words said.
- **Real or guess or not tested:**
  - Real: the listing rule, the "new" mark and its clearing, the Story / Battle Mode
    exclusions, help 0x15 (all from the Ghidra export); the tests above.
  - Real (Linux app, a copy of the owner's NEWDATA): Battle shows Mission alone,
    enabled after lesson 4's `tutorial04d`.
  - Not tested: on Windows; Battle Mode in the app (the unit test covers its new
    game); a Story save from later days, where scripts turn on Test Program and
    Battle Arena.
  - Not drawn: the game's lesson highlight on an item (`FUN_0893c16c`).
- **How to test:** `ctest --test-dir build/pc-m32 -R story_steps`. On Windows: load
  NEWDATA, OKE Configuration, back, Battle: the list has Mission only.
- **Docs updated:** `docs/story.md` (Battle's menu)
- **Known gaps:** the lesson highlight.

## 2026-11-28: story-save-mission (Battle > Mission stayed greyed in lessons 4 and 5)

- **Date:** 2026-11-28
- **Branch and commit:** `story-save-mission`, `0115803` (from `main`; not merged)
- **What changed:**
  - The Battle screen's menu (Test Program, Mission, ...) is now built each time
    Battle is opened. It was built once when the hub started, so Mission kept the
    greyed state it had then.
  - New `chexa-story-test` checks: on day 1, Mission is greyed before a lesson's
    mission, enabled after `tutorial04d`, greyed again after `tutorial04_succeed`.
  - `chexa-story-test --trace-day1` prints the mission word and the menu words after
    each of day 1's scripts (a diagnostic).
- **Why:** the owner's four Story saves (AA, NEW, NEWDATA, NEWDATAM) never offered
  Mission on Windows.
- **Findings (from the saves, copies in a temp folder; the saves aren't in the repo):**
  - All four are at story step 2 (day 1's lessons) with mission word -1. AA is in
    lesson 5 with `tutorial05c` waiting on OKE Configuration; NEWDATA is in lesson 4
    with `tutorial04d` waiting there; NEW has lessons 1-2 done and no lesson taken;
    NEWDATAM is in lesson 2.
  - Mission is greyed while the mission word is below 0, in the game too
    (`FUN_08882d20`). On day 1 the word is set only by the lesson script that sends
    the player to Mission (`tutorial03b`, `tutorial04d`, `tutorial05c`) and cleared by
    the lesson's success script. So -1 is right for where each save stopped, and a
    fresh game at the same point has -1 too.
  - The bug: lessons 4 and 5 set the word from OKE Configuration. The Battle menu,
    built when the hub opened, kept Mission greyed. Lesson 3 sets it on the Battle
    screen itself, which already rebuilt the menu, so a new game through lesson 3
    worked. Loading only made it likelier, since the next lessons are 4 and 5.
  - Loading restores the same state a fresh game has at that point (lesson taken,
    next script hidden). It also replays the day's opening script over the hub, as
    the game's `hideEventScriptBeforeBriefing` does.
  - The lesson 3 card change (op 0x2C) is not involved: it changes the team and card
    only.
- **Real or guess or not tested:**
  - Real: the Mission rule (`FUN_08882d20`); the day-1 scripts that set and clear
    the mission word (`--trace-day1`); the saves' fields; the cause (the test fails
    without the fix: "Battle opened after it: Mission enabled").
  - Real (Linux app, copies of the owner's saves): NEWDATA loaded, OKE Configuration
    played `tutorial04d` (mission 1), and Battle showed Mission enabled; before the
    fix it was greyed. AA: `tutorial05c` set mission 2; the Battle screen wasn't
    reached in that scripted run (the lesson goes on into the chip editor).
  - Guess: that the game rebuilds the menu on each visit. `CBattleSelectFlow` is
    created per visit, and the Mission check runs in its setup.
  - Not tested: on Windows; NEW and NEWDATAM in the app (no lesson is waiting on a
    mission there; Mission opens in lesson 3 as in a new game).
  - No migration: the saves hold the right values; nothing in them is wrong.
  - NEWDATAM has `+0x2B28` (the input limit) at 0, not -1. The port never reads it,
    so it does nothing here.
- **How to test:** `ctest --test-dir build/pc-m32 -R story_steps`. On Windows: load
  NEWDATA, choose OKE Configuration (lesson 4's next script plays), go back, choose
  Battle: Mission is no longer greyed.
- **Docs updated:** `docs/story.md` (Battle's menu, Continue)
- **Known gaps:** the Battle screen listed all four items in Story Mode; fixed in
  part 2 above.

## 2026-11-28: chip-grid-fullsize (the chip editor at full size, with the mini-map)

- **Date:** 2026-11-28
- **Branch and commit:** `chip-grid-fullsize`, `d98e0d0` (from `chip-pad-emblem`; not merged)
- **What changed:**
  - Software Setup's chip grid is drawn at full size over the whole screen, as the
    game does (it was half size inside a framed box). Cells sit where the game puts
    them (0x50 apart, the first 0x2D into its area).
  - The grid scrolls by the game's rule: the cursor is kept inside a box, and the
    grid moves by however far the cursor would leave it.
  - The mini-map at the top right: the layout's background, a small cell per chip
    coloured by kind and showing its exits, the cursor, and a frame for the part of
    the grid on screen.
  - The status box moved under the mini-map; the title band is drawn over the grid.
  - `chexa-chip-face-test` checks the mini-map's layout and size for each layout, and
    the scroll rule.
- **Why:** the owner asked for it after Task C found the game's editor is zoom 1.0
  with a mini-map.
- **Real or guess or not tested:**
  - Real (from the Ghidra export): cell places, the scroll box and its rule, the
    mini-map's layouts, size, place, pictures, palettes per kind, cell selection by
    exit and branch, the cursor colour, the visible-part frame formula.
  - Guess: the nine-slice drawing (border sizes are the game's, the slicing is the
    port's); easing the grid instead of gliding the cursor; the title band on top.
  - Not understood: layouts 0 and 1's backgrounds are 96 x 80 for a 76 x 76 map.
  - Not tested: on Windows, and against PPSSPP side by side. Looked at in Linux
    screenshots only (layout 3, the test save's Simulation 1).
- **How to test:** `ctest --test-dir build/pc-m32 -R chip_faces` (prints OK). In the
  game: OKE Configuration > a card > Software > Edit chips. The grid fills the
  screen; moving the cursor right or down past the middle scrolls the grid; the
  mini-map at the top right shows the chips as small coloured squares, an orange
  square at the cursor and a white frame around the part on screen.
- **Docs updated:** `docs/DESIGN.md` (plan), `docs/screens.md`
- **Known gaps:** the mini-map's other-mode cursors; the area windows' frames; the
  cursor's glide; layouts 0 and 1's background size.

## 2026-11-28: chip-pad-emblem (Button Assignment's pad face, chip face check)

- **Date:** 2026-11-28
- **Branch and commit:** `chip-pad-emblem`, `83de233` (from `oke-config-view`; not merged)
- **What changed:**
  - The red Button Assignment chip (type 0x1B) now shows the game's pad: the d-pad,
    the four face buttons and L / R, with the chip's chosen buttons lit, and the
    mode's label (ALL, ANY, ANY F, ANY L, ANY C). It was the only chip type drawn
    with a blank tile. Grid and chip list share the drawing, so both show it.
  - New test `chip_faces` (`chexa-chip-face-test`): renders every chip type through
    the software GE with the user's chip pictures and checks each draws a face over
    its tile; checks each of the 10 button bits lights part of the pad and the 5
    modes' labels differ. `--png FILE` writes a sheet of all chips (game art: keep
    it in orig/).
- **Why:** the owner saw red Conditional Branch chips without an emblem.
- **Real or guess or not tested:**
  - The pad face: **real** (`FUN_08a12e5c`, `FUN_08a0f800`, `FUN_08a0f8b0`, tables
    `0x08c1edc4` / `0x08c1ee14`). Checked by the new test, which fails without the
    fix (type 0x1B: 0 pixels of face).
  - Button Input (type 9) is one glyph, as before: **real** (`FUN_08a12ee4`).
  - All 19 red types (0x0A-0x1C) now draw a face: **real** (test). Their numbers
    and small marks (e.g. Assess Analog's stick picture and value) are still not
    drawn: **not ported**, as before.
  - The parameter menus: Assign Button's checklist was already there; the chip
    shown beside the menus is still a text box: **not ported**.
  - Zoom and mini-map: the game draws the areas at zoom 1.0 (full size) and has a
    mini-map window at the top right (`CPgChipWnd::CInfoWnd`). **Real** from the
    code, **not ported**: it means reworking the editor's view, so I am asking first.
  - Correction to oke-config-view: the bottom-left guide exists (CDesignString
    0x8A), in a separate full-screen view mode of OKE Configuration (`FUN_088be640`),
    most likely Snapshot. **Real** that the string and mode exist; that it is
    Snapshot: **guess**. Not ported.
  - No PPSSPP screenshot of the chip editor was found in orig/; compared with the
    code only. Windows: **not tested**.
- **How to test:** `ctest --test-dir build/pc-m32 -R chip_faces -V` (each red type
  with its pixel count, then the pad checks, OK). In the game: OKE Configuration →
  Software → Edit Chips → circle on an empty cell → Conditional Branch page: Button
  Assignment shows the pad with ALL.
- **Docs updated:** `docs/screens.md` (Software Setup: the chip areas; the OKE beside
  the menus).
- **Known gaps:** full-size areas and the mini-map; Snapshot; the faces' numbers and
  small marks; Rotate / Quick Rotation draw scattered glyphs with default parameters.

## 2026-11-28: oke-config-view (OKE Configuration: paint, emblem, camera, title band)

- **Date:** 2026-11-28
- **Branch and commit:** `oke-config-view`, `9c7cfae` (not merged)
- **What changed:**
  - The OKE beside the menus is now painted with the card's main and accent colours.
    The story's Agrios (card 2) is grey and pale grey with its blue panels, not red.
  - The card's emblem goes on the model, in the slots the card turns on. The black
    triangle on the chest was the paint file's placeholder emblem.
  - The view is mode 1's (480 x 272 from x 20, so the model sits 25 px further left).
    The analog stick (or I/J/K/L) turns the camera round and up and down.
  - The title band is `bf_ttl2` (blue, gear) instead of `bf_ttl1` (purple, cap).
  - GMO files keep palette-only images and image names, and materials can be hidden.
  - New `--stick N F X Y` option to script the analog stick. New test `oke_view`; the
    story test checks card 2's mark as loaded; `oke_parts` checks the mode-1 view.
- **Why:** differences from PPSSPP on OKE Configuration reported by the owner.
- **Real or guess or not tested:**
  - Header: colour 2 for OKE Configuration, 1 only for the Lesson screen. **Real**
    (`FUN_0895ef54` callers; CMenuTitleWnd loads `bf_ttl0-7`).
  - Paint: the mask twins and the colour rule. **Real** (`FUN_08a6c3f0`,
    `FUN_08859da8`, `FUN_0885b938`; the twins and masks read from the user's
    `paint0.gmo`). The test checks every marked entry against the formula.
    That the twin's palette frame 1 is what `FUN_08b08924(tex, i, 1)` returns:
    **guess**, strongly supported (0x0000FF / 0xFF0000 words only in those frames).
    The specular colour (`+0x250`) is **not ported**.
  - Emblem: card pixels / palette into `EMBLEM01`, slots from `+0x254`. **Real**
    (`FUN_08a6b050`, `FUN_08a6b33c`, `FUN_08a6b464`, table `0x08c2b65e`). The test
    checks the table's materials are the three drawn with `EMBLEM01`. Card 2's
    emblem is blank (all index 0, alpha 0), so nothing shows.
  - Mode-1 view, stick rate 0.0006 rad per unit per frame, clamps -1.0208 .. pi/2,
    yaw wrap. **Real** (`FUN_088fb530`, `FUN_088fd20c`, `FUN_088fd7f0`).
    Raw stick without a dead zone: **guess** (the vtable call behind `FUN_08b0ebb4`
    wasn't followed). The exact yaw wrap: **guess** (Ghidra's form mirrors).
    Resetting the turn when OKE Configuration opens: **guess**.
  - "Bigger, closer": distance, field of view and look-at height match the code; I
    found no cause for a bigger model. Which way yaw and pitch turn is **not
    settled**: the close-up presets suggest the yaw sign is mirrored. Left as it was.
  - "Rotate Camera" hint at the bottom left: **not found** (EBOOT strings, part
    names, disc text). Not drawn.
  - Auto/Manual: the port's rule is the game's (`drawWeightLine`, `FUN_089f85b0`).
    Card 1 is Manual and card 2 as loaded is blank (no mark), Auto once any
    non-pad chip is placed. So a different mark on the same card number is a
    save-state difference. **Real** (story test).
  - Windows: **not tested**.
- **How to test:** `cmake --build build/pc-m32 && ctest --test-dir build/pc-m32` (28 tests
  pass); `build/pc-m32/chexa-oke-view-test -v` lists each check. In the game, Story Mode
  → OKE Configuration: the blue gear band, a grey Agrios without the chest triangle;
  push the stick (or I/J/K/L) to turn it.
- **Docs updated:** `docs/screens.md` (OKE Configuration: top menu, the OKE beside the
  menus), `README.md` (`--stick`).
- **Known gaps:** specular colour; lighting and hangar; yaw/pitch sign; battle models
  are still drawn unpainted and without emblems (`battle.c`, not part of this task).

## 2026-11-28: melee-control (the Software Setup card, pad control, walking while turning)

- **Date:** 2026-11-28
- **Branch and commit:** `melee-control` (commit in this branch; not merged)
- **What changed:**
  - Scene op 0x2C now sets the battle team: team 0 becomes that card alone. After
    lesson 3 the story fights with card 2, the card Software Setup programs. Before,
    it kept fighting with card 1, the lesson-3 manual Agrios.
  - A Rotate during a walk, or a Move during a turn, now keeps both going, as the
    game's turn queue (`+0xb59c`) does: the OKE walks and turns at once.
  - New `--debug-actions` log (game and `chexa-battle-test`): who drives each OKE, then
    per frame chip → action → motion script, pushes, armed segments, position.
  - New tests: `battle_move_turn`, `battle_chip_attacks`, and story-test checks of the
    lesson card ops.
- **Why:** play-test of main on Windows. Every attack chip was a small forward lunge,
  the pad moved an OKE whose card showed Auto, and Up/Down + Left/Right did only one.
- **Real or guess or not tested:**
  - The cause of the first two reports was the unhandled op 0x2C. **Real**:
    `FUN_088e6e30` case 0x2c; the story test reads the real scripts (`tutorial03a`
    card 1, `tutorial03_succeed` card 2). Card 1's only Attack chip is Auto, and Auto
    out of reach plays the Far lunge 0x22.
  - The attack chips on a program OKE (Low 0x24, High 0x23, Far 0x22, Auto by range)
    were already right. **Real**: `battle_chip_attacks` passed before any change. It
    checks script id, the segments armed and the push channels against the script's
    own commands, the whole script plays, and the held pad changes nothing.
  - Pad control only for an OKE whose program has a pad chip, the same test as the
    card's Manual mark. **Real** (`FUN_0885f244`, `FUN_089ee26c`). The port's rule
    was already this; no mission setting is involved. The second controller kind
    (`+0x6c8`) not followed.
  - The turn queue: Rotate while walking, Move while turning, Halt 0/1/2. **Real**
    (`FUN_088445b0`, `FUN_08844450`, `FUN_08844278`, `FUN_08848844`).
  - The queued turn is applied for the walk pose's time with the body's `+0x3C`:
    **guess** on the time argument (Ghidra hides the float registers). It agrees with
    the data: turn script 5 uses the same value 4 over 5-frame poses.
  - Before the fix (same test, old metric): Up+Right moved 2.4 forward, turned 671°,
    0 frames queued. After: walked 33.3 along its facing (Up alone 32.5), turned 382.6°
    (Right alone 382.1).
  - In the app: `--story-step 48` to a mission battle logged "op 0x2C: the battle team
    is now card 2 alone" and `oke0 ... program (no pad chip)`. **Real** (Linux build).
  - On real Windows: **not tested**. Old saves still hold team 0 = card 1, see Known gaps.
- **How to test:**
  - `ctest --test-dir build/pc-m32` → 27/27 pass.
  - `build/pc-m32/chexa-battle-test --move-turn -v` → four OK lines (walked ~30,
    turned ~380°).
  - `build/pc-m32/chexa-battle-test --chip-attacks -v` → five attack lines with
    "manual 0" and "the same run", plus the lesson OKE "manual 1".
  - On Windows, start the battle with `--debug-actions` (add it to the command in
    `run.bat`). The log's `[actions] oke0 ... program` line says the pad doesn't
    drive it.
- **Docs updated:** `docs/battle.md` ("The Software Setup card: which OKE fights, who
  drives it, walking while turning", the walking row), `docs/story.md` (op 0x2C),
  `README.md` (`--debug-actions`).
- **Known gaps:**
  - A story save made before this fix still has team 0 = card 1. A new story works.
    Replaying lesson 3 (OKE Controls) to its win should also set it, since its
    succeed script runs op 0x2C: **not tested**.
  - Not ported: the `+0xb6b0`/`+0xb6ac` check in `FUN_08848844`, SetScript's script
    types (`FUN_08859720`), most of Attack's `FUN_08843b74` start check.
  - The plan wasn't written to `docs/DESIGN.md` first; the architecture is unchanged.

## 2026-11-28: deploy-windows

- **Date:** 2026-11-28
- **Branch and commit:** `deploy-windows`, `a6e91d5` (merged into main as `c998dd6`)
- **What changed:** new `tools/deploy_windows.sh [DEST]`: builds the Windows package
  and copies it to `DEST` (default `/mnt/c/chexa-pc-windows` = `C:\chexa-pc-windows`),
  keeping everything already there, and adds `EBOOT.elf` from `/mnt/c/psp/chexa` or
  `orig/` if it's missing.
- **Why:** to get a fresh build onto the Windows side in one step without losing the
  EBOOT, saves or config there.
- **Real or guess or not tested:**
  - building and copying to `/mnt/c/chexa-pc-windows`: real (ran once; it copied the
    package and `EBOOT.elf` from `/mnt/c/psp/chexa`, and printed `C:\chexa-pc-windows`)
  - existing files kept: real (checked with a scratch destination holding its own
    `EBOOT.elf`, `controls.ini` and `saves/`: all left as they were)
  - running the deployed copy on Windows: not tested
- **How to test:** `tools/deploy_windows.sh`; it ends with "Deployed to
  C:\chexa-pc-windows" and lists what it copied and kept.
- **Docs updated:** `README.md`, `docs/windows.md` ("Copying it to Windows")
- **Known gaps:** the package's own files in `DEST` (for example a `run.bat` you edited
  there) are replaced by the new build's.

## Backfilled history (written 2026-11-28)

The entries below were written afterwards from `git log` on main, the commit messages
and `docs/`. They summarise each merged branch; the full details are in the commit
(`git show <hash>`). Unless an entry says otherwise, every claim is **from the commit
message, not re-checked for this log**. Fields the commits don't record say "not
recorded". Each test named below is a CTest name: run it with
`ctest --test-dir build/pc-m32 -R <name>` (game files needed, otherwise it skips).

## 2026-11-28: play-fixes

- **Date:** 2026-11-28
- **Branch and commit:** `play-fixes`, `1a24b98` (merged as `b5e90a8`)
- **What changed:** in battle, an attack now turns the OKE towards its target. Each
  audio channel has its own buffer and keeps 60 ms queued, and `--perf` counts
  underruns. Saving and loading use the game's file list, so there can be many saves
  (New Data plus a name keyboard). OKE Configuration shows the OKE model with the
  game's camera framing.
- **Why:** problems found playing the Windows build: a strange melee lunge, crackling
  audio, only one save slot, and no OKE model / a camera that looked too far back.
- **Real or guess or not tested:** the attack turn, the save list layout and the
  camera values: real (read from the game's code). That the audio change fixes the
  Windows crackle: guess, not tested on real Windows. The camera's turn direction:
  guess.
- **How to test:** tests `battle_circle`, `savedata_roundtrip`, `oke_parts`; in the
  app, `--perf` prints an "audio: N underruns" line.
- **Docs updated:** `docs/battle.md`, `docs/screens.md`
- **Known gaps:** UI differences seen on Windows weren't investigated yet (photos
  pending). Team Formation's From Save Data still uses a plain list of up to 12 files.

## 2026-11-28: lesson-fixes

- **Date:** 2026-11-28
- **Branch and commit:** `lesson-fixes`, `3ec351c` (merged as `bd0f01d`)
- **What changed:** the OKE card panel and its Auto / Manual mark, the lesson
  highlight frame, Story Mode chip unlocks (with `--unlock-all`), the chip list's
  layout, and the four melee attacks (Low, High, Far, Auto).
- **Why:** differences between PPSSPP and the port in the story lesson.
- **Real or guess or not tested:** see the commit message and `docs/battle.md` /
  `docs/screens.md` / `docs/story.md`, which label each part.
- **How to test:** test `battle_attacks`, `story_steps`
- **Docs updated:** `docs/battle.md`, `docs/screens.md`, `docs/story.md`
- **Known gaps:** not recorded

## 2026-11-28: mission1-fixes

- **Date:** 2026-11-28
- **Branch and commit:** `mission1-fixes`, `265a574` (merged as `d14db2c`)
- **What changed:** the stage map size, melee swings, the pose blend and box contact
  in Story Mode mission 1.
- **Why:** problems seen playing mission 1.
- **Real or guess or not tested:** not recorded beyond the commit message
- **How to test:** tests `battle_melee`, `battle_turn`, `battle_contact`
- **Docs updated:** `docs/battle.md` (Mission 1 section)
- **Known gaps:** not recorded

## 2026-11-28: battle-play

- **Date:** 2026-11-28
- **Branch and commit:** `battle-play`, `27bb714` (merged as `609f77a`)
- **What changed:** manual control of an OKE, the game's start signal, the timer and
  badges, the stadium.
- **Why:** to make the battles playable by hand, as in the OKE Controls lesson.
- **Real or guess or not tested:** `docs/battle.md` lists what is real and what is a
  stand-in.
- **How to test:** test `battle_manual` (`chexa-battle-test --manual`)
- **Docs updated:** `docs/battle.md`, `docs/controls.md`
- **Known gaps:** see `docs/battle.md`

## 2026-11-28: windows

- **Date:** 2026-11-28
- **Branch and commit:** `windows`, `00920d5` (merged as `9e25639`)
- **What changed:** a native Windows build cross-compiled with MinGW-w64
  (`tools/build_windows.sh`), `--list-gamepads`, saves under `%APPDATA%`.
- **Why:** to run the port on Windows without WSL.
- **Real or guess or not tested:** the commit says it was tested under Wine 10.
  Wine is not proof of real Windows behaviour.
- **How to test:** `tools/build_windows.sh`, then run `dist/chexa-pc-windows/run.bat`
  on Windows; test `list_gamepads`
- **Docs updated:** `docs/windows.md`
- **Known gaps:** not recorded

## 2026-11-28: controls

- **Date:** 2026-11-28
- **Branch and commit:** `controls`, `e73b6a5` (merged as `afe7ad2`)
- **What changed:** gamepad support, every PSP button on the keyboard, rebindable
  controls, `--controls`.
- **Why:** to play with a controller or a keyboard.
- **Real or guess or not tested:** not recorded
- **How to test:** test `controls_mapping`; `chexa-pc --controls` prints the table
- **Docs updated:** `docs/controls.md`
- **Known gaps:** not recorded

## 2026-11-28: map-fixes

- **Date:** 2026-11-28
- **Branch and commit:** `map-fixes`, `8f2ed9e` and `78efd76` (merged as `133c93f`)
- **What changed:** the model view's `--map` works without a model; the battle scene
  uses the game's sky table and the OKE file sets.
- **Why:** not recorded
- **Real or guess or not tested:** not recorded
- **How to test:** test `map_view`
- **Docs updated:** not recorded
- **Known gaps:** not recorded

## 2026-11-28: small-items

- **Date:** 2026-11-28
- **Branch and commit:** `small-items`, six commits (merged as `2604450`)
- **What changed:** Team Formation's Enter Team Name, Emblems and Transfer Team Data;
  Save Macro and Paste Macro in the chip editor; thermal erosion in the terrain; the
  battlescene file set closed on exit; start-up switching from the boot file set to
  gamecommon as the game does.
- **Why:** not recorded
- **Real or guess or not tested:** not recorded
- **How to test:** not recorded
- **Docs updated:** `docs/startup.md` and others (not recorded in detail)
- **Known gaps:** not recorded

## 2026-11-27: story-finish

- **Date:** 2026-11-27
- **Branch and commit:** `story-finish`, four commits (merged as `49808f7`)
- **What changed:** the ending movie, the lessons, the backlog, voice volumes and
  fade times.
- **Why:** to finish the Story Mode port started in `story-mode`.
- **Real or guess or not tested:** `docs/story.md` lists what is real and what is a
  stand-in.
- **How to test:** test `story_steps`
- **Docs updated:** `docs/story.md`
- **Known gaps:** see the end of `docs/story.md`

## 2026-11-27: story-mode

- **Date:** 2026-11-27
- **Branch and commit:** `story-mode`, five commits (merged as `53c421b`)
- **What changed:** Story Mode's New Game, the step list and Story Data, the scene
  player, the briefing hub and mission battles, scene music and voices, the lessons'
  first scripts and highlights. `--story-step N` starts on a step.
- **Why:** to port Story Mode.
- **Real or guess or not tested:** the lessons were partly a stand-in at this point
  (per the commit message).
- **How to test:** tests `story_steps`, `scene_files`
- **Docs updated:** `docs/story.md`
- **Known gaps:** see `docs/story.md`

## 2026-11-27: chip-edit

- **Date:** 2026-11-27
- **Branch and commit:** `chip-edit`, three commits (merged as `737190b`)
- **What changed:** Software Setup: editing chip programs in OKE Configuration, with
  each chip's parameter sub-menus.
- **Why:** to edit OKE programs as in the game.
- **Real or guess or not tested:** macros, the test program and example solutions
  were not ported at this point (per the commit message).
- **How to test:** test `chip_edit_roundtrip`
- **Docs updated:** `docs/screens.md`
- **Known gaps:** see "Software Setup" in `docs/screens.md`

## 2026-11-27: oke-edit

- **Date:** 2026-11-27
- **Branch and commit:** `oke-edit`, two commits (merged as `99c9116`)
- **What changed:** OKE Configuration's emblems (samples, your own pictures, range
  selection), names, notes, privacy, customization and energy settings.
- **Why:** to port the rest of OKE Configuration.
- **Real or guess or not tested:** `docs/screens.md` and `docs/battle.md` say what is
  real and what is a stand-in.
- **How to test:** not recorded
- **Docs updated:** `docs/screens.md`, `docs/battle.md`
- **Known gaps:** see `docs/screens.md`

## 2026-11-27: perf

- **Date:** 2026-11-27
- **Branch and commit:** `perf`, `5a4e26f` (merged as `8d71787`)
- **What changed:** an optimized build, `--perf`, and a faster software rasterizer,
  so the port runs at 60 fps.
- **Why:** the port ran slower than the PSP's 60 frames a second.
- **Real or guess or not tested:** the numbers are in `docs/graphics.md`.
- **How to test:** `build/pc-m32/chexa-pc --disc DIR --startup --perf`
- **Docs updated:** `docs/graphics.md` ("Performance")
- **Known gaps:** not recorded

## 2026-11-27: movie

- **Date:** 2026-11-27
- **Branch and commit:** `movie`, `50e67ed` (merged as `1b97c28`)
- **What changed:** the opening movie plays through `sceMpeg` on libavcodec.
- **Why:** to show the game's opening movie.
- **Real or guess or not tested:** not recorded
- **How to test:** tests `movie_decode`, `movie_skip`
- **Docs updated:** `docs/screens.md` ("Opening movie")
- **Known gaps:** not recorded

## 2026-11-27: sound

- **Date:** 2026-11-27
- **Branch and commit:** `sound`, four commits (merged as `db85368`)
- **What changed:** sound effects (the `sceSas` mixer on SDL3 audio), music
  (`sceAtrac3plus` on libavcodec, the BGM player), PulseAudio in the 32-bit build, and
  stopping audio before SDL quits.
- **Why:** to add the game's sound.
- **Real or guess or not tested:** not recorded
- **How to test:** tests `sound_effects`, `music_decode`
- **Docs updated:** `docs/screens.md` ("Sound", "Music")
- **Known gaps:** not recorded

## 2026-11-27: shop

- **Date:** 2026-11-27
- **Branch and commit:** `shop`, `a7b0039` (merged as `6a636b0`)
- **What changed:** the Shop: categories, item lists with prices, buying with Victory
  Points. `--make-test-save` adds 5000 Victory Points.
- **Why:** to port the Shop.
- **Real or guess or not tested:** not recorded
- **How to test:** see "Shop" in `docs/screens.md`
- **Docs updated:** `docs/screens.md`
- **Known gaps:** not recorded

## 2026-11-27: oke-config

- **Date:** 2026-11-27
- **Branch and commit:** `oke-config`, `d53442e` (merged as `02cb3fd`)
- **What changed:** OKE Configuration: card select, hardware and the program view.
- **Why:** to port OKE Configuration.
- **Real or guess or not tested:** some parts were stand-ins (per the commit message).
- **How to test:** test `oke_parts`
- **Docs updated:** `docs/screens.md`
- **Known gaps:** see `docs/screens.md`

## 2026-11-27: team-formation

- **Date:** 2026-11-27
- **Branch and commit:** `team-formation`, `bf3f4d9` (merged as `c620b02`)
- **What changed:** Team Formation, and battles between teams of up to three OKEs.
  `--make-test-save` writes 12 preset cards and two teams.
- **Why:** to port Team Formation.
- **Real or guess or not tested:** not recorded
- **How to test:** tests `battle_teams`, `savedata_roundtrip`
- **Docs updated:** `docs/screens.md`, `docs/battle.md`
- **Known gaps:** not recorded

## 2026-11-27: save-data

- **Date:** 2026-11-27
- **Branch and commit:** `save-data`, `ff139e2` (merged as `b754b09`)
- **What changed:** the start-up save-data check, load and save, and battles using the
  saved OKEs. `--make-test-save` writes a test save.
- **Why:** to port saving and loading.
- **Real or guess or not tested:** not recorded
- **How to test:** test `savedata_roundtrip`
- **Docs updated:** `docs/screens.md` ("Save data"), `docs/battle.md`
- **Known gaps:** not recorded

## 2026-11-27: battle-select

- **Date:** 2026-11-27
- **Branch and commit:** `battle-select`, `ab9b008` (merged as `f33c9a2`)
- **What changed:** the game's Battle Mode screens (top menu, Test Program, Battle
  Arena), with the battle started from them.
- **Why:** to reach battles through the game's own menus.
- **Real or guess or not tested:** not recorded
- **How to test:** not recorded
- **Docs updated:** `docs/screens.md`, `docs/battle.md`
- **Known gaps:** not recorded

## 2026-11-27: battle-real (merged twice)

- **Date:** 2026-11-27
- **Branch and commit:** `battle-real`, twelve commits (merged as `138dfac`, then again
  as `d7d51d6`)
- **What changed:** GMO models and OKE bodies, terrain generation, a 3D battle view,
  the HUD, movement by motion scripts and the game's physics, weapons, damage, hit
  boxes and reactions; then the gun sight and lock-on, reticle chips, bullets in
  flight and mines.
- **Why:** to replace the battle's stand-ins with the game's behaviour.
- **Real or guess or not tested:** `docs/battle.md` lists what is real and what is a
  stand-in.
- **How to test:** test `battle_presets`
- **Docs updated:** `docs/battle.md`
- **Known gaps:** see `docs/battle.md`

## 2026-11-26: pc-port

- **Date:** 2026-11-26
- **Branch and commit:** `pc-port`, `4609609` (merged as `87c9cfa`)
- **What changed:** the PC port's skeleton: CMake/Ninja, a 32-bit build, SDL3 window,
  and a logging stub for each of the 299 PSP imports (`tools/gen_shim_stubs.py`).
- **Why:** to start the native port.
- **Real or guess or not tested:** not recorded
- **How to test:** `cmake --preset m32 && cmake --build --preset m32`
- **Docs updated:** not recorded
- **Known gaps:** everything after the skeleton

## 2026-11-26: work committed directly on main (startup, graphics, title screens, first battles)

Not a merged branch: these commits went straight to main after `pc-port` was merged.

- **Date:** 2026-11-26
- **Branch and commit:** `main`: `375a31f` (file shim, chip interpreter), `efb7904`
  (start-up path), `357cfdb` (software GE renderer), `6542b74` (GIM textures, sprites,
  pad, EBOOT strings), `1f76c72` (title screen and mode menu), `e14453a` (Battle Mode
  playable with preset OKEs)
- **What changed:** the `sceIo` file layer and the chip interpreter, the game's
  start-up path up to the first graphics call, a software renderer for the PSP's
  graphics chip (GE), the title screen and its Story Mode / Battle Mode menu, and
  first battles between preset OKEs running their chip programs.
- **Why:** the first steps of the port: start-up, graphics, title/mode screens and
  battles.
- **Real or guess or not tested:** not recorded beyond the commit messages
- **How to test:** tests `io_disc`, `pgchip_one_record`, `pgchip_all_records`,
  `startup_path`, `gu_render`, `battle_presets`
- **Docs updated:** `docs/startup.md`, `docs/graphics.md`, `docs/screens.md`,
  `docs/battle.md`, `docs/program-format.md`
- **Known gaps:** not recorded

## 2026-11-26: before the port (main)

- **Date:** 2026-11-26
- **Branch and commit:** `main`: `ef2855d`, `f5cb746`, `36ab5b7`, `bcb990f`
- **What changed:** the `.gitignore`; a splat split that rebuilds the EBOOT
  byte-for-byte (`make check`); the import list (`docs/imports.md`); the chip program
  format document and its check against the shipped OKE records.
- **Why:** to understand the executable before porting it.
- **Real or guess or not tested:** `docs/program-format.md` labels its claims
  confirmed / likely / guess.
- **How to test:** `make setup && make split && make check` (needs `orig/EBOOT.elf`)
- **Docs updated:** `docs/imports.md`, `docs/program-format.md`
- **Known gaps:** not recorded

The README's own edits (five "Update README.md" commits on 2026-11-27) were made by the
owner on GitHub and aren't summarised here.
