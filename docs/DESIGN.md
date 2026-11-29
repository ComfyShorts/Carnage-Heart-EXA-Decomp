# How the project works

A plain-language map of the project for someone new to decompilation. It links to the
detailed docs instead of repeating them. Anything marked **(not verified)** is a
summary that wasn't checked against the code when this page was written.

## What a "non-matching decomp" is

The game ships as one PSP executable, `EBOOT.BIN`: MIPS machine code. A decompilation
turns that machine code back into readable source code.

- A **matching** decomp writes C that compiles back to the exact same bytes. That
  needs the original compiler and a lot of trial and error.
- A **non-matching** decomp, like this one, writes C that **behaves** like the game,
  without trying to produce the same bytes. That is enough for a PC port, and it lets
  the code be written plainly.

The repository has two separate parts:

1. **The split**: `make split` cuts your own decrypted EBOOT into assembly
   (`asm/`, `assets/`, `eboot.ld`, all gitignored), and `make check` reassembles them
   byte-for-byte. It is a reference for reading the code, not part of the port. See
   the README ("How the split works") and [imports.md](imports.md).
2. **The PC port**: hand-written C that does what the game's code does, running on a
   PC instead of a PSP. That's everything under `src/`.

To learn what a game function does, we read a Ghidra export (`orig/ghidra_export.c`,
gitignored and never copied) and describe the behaviour in our own C. Addresses in
comments and docs are "splat" addresses; Ghidra's are 0x08804000 higher.

## The repository

| Path | What it is |
|---|---|
| `src/game/` | The game, rewritten by hand: start-up, the screens and menus, Battle Mode, the battle itself, Story Mode, saves, sound and movie players. Each file says which game functions it follows. See [src/game/README.md](../src/game/README.md) |
| `src/platform/` | The **PC platform layer**: the PSP's system calls ("imports") rewritten on SDL3, one file per subsystem (`files.c`, `kernel.c`, `threads.c`, `input.c`, `audio.c`, `gu.c`, `ge.c`, `display.c`, `savedata.c`, `video.c`, `atrac.c`, `sas.c`, ...) |
| `src/pc/main.c` | The program's entry point: command-line options, mounting the disc, opening the window, starting the game |
| `tests/` | Test programs run by CTest (see "Tests" below) |
| `tools/` | Python and shell helpers: the split, the import list, the pack format (`chexa_pack.py`), the dependency setup (`setup_pc_deps.sh`), the Windows build (`build_windows.sh`), screenshot diffs (`png_diff.py`) |
| `docs/` | How each part works and what is still a stand-in |
| `config/`, `include/`, `Makefile` | The split's configuration |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | The port's build |

Never in the repo (gitignored): `iso/`, `orig/`, `asm/`, `assets/`, `build/`, `dist/`,
`saves/`, `.venv/`, `.deps/`, `eboot.ld`.

## How the PSP system calls are rewritten on SDL3

The game talks to the PSP through 299 system functions (listed in
[imports.md](imports.md)): open a file, start a thread, draw a triangle, play audio,
read the buttons. The port gives each of them a C function with the same name and
arguments, in `src/platform/`, built on SDL3 and the host OS:

- **Files** (`files.c`): the game's paths such as `disc0:/PSP_GAME/USRDIR/...` map to
  the disc folder you pass with `--disc`, read-only and case-insensitive like a UMD.
- **Threads and timing** (`kernel.c`, `threads.c`): each PSP thread is an SDL thread.
  The PSP runs one thread at a time; here they really run in parallel, and the game's
  own locks keep shared data safe (see the comment at the top of `kernel.c`).
- **Graphics** (`gu.c`, `ge.c`, `display.c`): the game drew through Sony's `libgu`
  library and the GE graphics chip. The port has its own `libgu` (`gu.c`) that builds
  the same display lists, a software renderer that executes them (`ge.c`), and a
  display that hands the finished 480x272 frame to SDL (`display.c`,
  `sdl_platform.c`). See [graphics.md](graphics.md).
- **Input** (`input.c`, `controls.c`): keyboard and gamepads stand in for the PSP's
  buttons. See [controls.md](controls.md).
- **Sound and video** (`audio.c`, `sas.c`, `atrac.c`, `video.c`): the PSP's audio
  channels are SDL audio streams; the effects mixer (`sceSas`) is rewritten; music
  (ATRAC3plus) and the movies (`sceMpeg`) are decoded by libavcodec, loaded
  dynamically. See "Sound" in [screens.md](screens.md).
- **Saves** (`savedata.c`): `sceUtilitySavedata*` writes folders laid out like a
  memory stick's `PSP/SAVEDATA`. See "Save data" in [screens.md](screens.md).

Every import logs its first call, and imports that are still stubs are listed at exit,
so missing pieces show up in the log.

## How the disc and EBOOT.elf are read at run time

The repository contains no game data. Everything the game needs comes from your own
copy at run time:

- **The disc folder** (`--disc DIR`, for example `/mnt/c/psp/chexa` or
  `C:\psp\chexa`): models, textures, sounds, scripts, OKE designs. The game keeps most
  of them in a pack: an index (`chexa.idx`) and archives (`common.dat`, `voice.dat`),
  read by `src/game/packfile.c` with its decompressor in `lz.c`. `src/game/fileio.c`
  is the game's file layer, including "file sets" (bundles loaded in one read).
- **The decrypted EBOOT** (`orig/EBOOT.elf`, or `--elf FILE`): some text and tables
  live in the executable, not the pack (menu strings, help lines, part data). Instead
  of copying them, `src/game/gamedata.c` opens your EBOOT and reads them by address
  (`gamedata_word`, `gamedata_string`). Without it, interface text is missing.

## Chip programs and the interpreter

An OKE (the game's robot) is programmed with a grid of "chips". How a program is
stored in an OKE design and how the battle runs it is documented in
[program-format.md](program-format.md).

- `src/game/okedb.h`: the layout of one OKE design (hardware and software).
- `src/game/pgchip.c` / `pgchip.h`: the interpreter that steps through the chips each
  battle tick, as the game's `CBattleOkePgChip` does. It asks the battle for answers
  (is an enemy in range? is a button held?) and orders actions (move, turn, fire)
  through a table of callbacks that the battle provides.
- `src/game/pgchip_edit.c`, `oke_soft.c`, `oke_param.c`: the chip editor in OKE
  Configuration (Software Setup). See "Software Setup" in [screens.md](screens.md).

The planned mod (a text CLI instead of the grid) would build on this format. It
doesn't exist yet.

## How a battle is put together

See [battle.md](battle.md) for the details and the list of stand-ins.

- `battle_menu.c`, `team_menu.c`, `oke_menu.c`, `shop_menu.c`: the Battle Mode
  screens that choose the OKEs, teams and map.
- `battle_sim.c`: the simulation. Each OKE runs its chip program through `pgchip.c`;
  the answers and actions are the game's (sensing, weapons, damage, hit boxes).
- `oke_script.c`: each body's motion scripts (walking, turning, attacks) and the
  physics that move the body.
- `battle.c`: the 3D scene (terrain from `terrain.c`, OKE models from `okemodel.c`),
  the HUD and the camera.
- Manual control: the lesson OKE reads the pad through its Button Input chips; see
  "Manual" in [battle.md](battle.md).

**(not verified)** The header comment of `battle_sim.h` still describes firing and
damage as stand-ins; later commits ported them, so that comment may be out of date.

## How Story Mode is put together

See [story.md](story.md). In short:

- Story Mode is one linear list of 85 steps (`storydb.c` reads the game's table from
  your EBOOT). `story.c` walks it the way the game's `CTutorialFlow` does: chapter
  title cards, story scenes, lessons, missions, then the ending.
- `scene.c` is the scene player: it runs the `.chs` scripts in `adv/` (dialogue,
  pictures, music, voices, the lesson highlights).
- The briefing hub (the game's `CBriefingMngr`) is the Battle Mode screens with the
  hub's items, in `battle_menu.c`; `lesson.c` has the lesson cards. Lessons and
  missions fight with the same battle code as Battle Mode.
- Progress is saved as Story Data (see "Save data" in [screens.md](screens.md)).

## Start-up and the frame loop

`--startup` runs the game's own start-up path (`src/game/startup.c`): the entry point,
the C runtime start-up, `main`, `CApplication::Init`, then a frame loop drawing the
current screen through CRender (`render.c`). The first screen is the entrance
(`entrance.c`: logo, opening movie, title, menus). See [startup.md](startup.md) and
[screens.md](screens.md).

## Plan: the chip editor at full size, with the mini-map (done on `chip-grid-fullsize`)

What the game does (from the Ghidra export; details in `docs/screens.md`, "Software Setup"):

- `CPgChipWnd` sits at screen (0, 0) at zoom 1.0. A cell is 0x40 px and cells are 0x50
  apart. In an area, cell `c` starts at `0x50 c + 0x2D` (`FUN_08a20840`, `FUN_08a1f794`).
  The port put cells at half size and at `0x50 c + 0x30`.
- Scrolling (`FUN_08a2e854`): the cursor's 0x40 x 0x40 rectangle must stay inside a box.
  The box runs from x 0x50 to (0x1E0 - 0x50 - max(0x50, 0x1F0 - mini-map x)) wide, and
  from y 0x50, 0x70 high (built in `CPgChipWnd::Create` for `FUN_08a20494`). When the
  cursor leaves it, the whole window moves by the overshoot. There is no clamp at the
  areas' edges.
- The mini-map, `CPgChipWnd::CInfoWnd` (`FUN_08a2d4ec` create, `FUN_08a1fbd4` draw):
  - Layout ("base type", `FUN_08a1ff4c`): a main area 4, 6 or 10 wide with no sub
    areas, or 15 with two 7s, gives layout 0, 1, 2 or 3. Any other layout has no map.
  - Size: offset x 2 + (cell + step) x columns, and the same for rows, with the cell,
    step and offset per layout read from the EBOOT (`0x08c20650`, `0x08c2074c`,
    `0x08c206ce`).
  - Place: x 0x1E0 - width, y 0 (top right).
  - Drawn in this order:
    1. the layout's background, picture type 39 + layout (`sd_minw2`..`5`);
    2. each chip that isn't a Return and has an exit, as a small cell of `sd_minw0`:
       u = layout's start + size x branch-direction index, v = start + size x
       exit-direction index (`0x08c205d0`, `0x08c204a0`); the palette frame comes
       from the chip's kind (`0x08c20514`);
    3. the cursor, as an additive nine-slice of `sd_minw1` (colour FC 7F 6A, 2-px
       border, `FUN_08a2de88`);
    4. the part of the grid on screen, as an additive nine-slice of `sd_minw1`
       (4-px border, `FUN_08a2dab8`).
  - The game's picture types are the port's `soft_pic` index + 4 (`FUN_08a9d03c` reads
    the name table from 0x08c8aac8).

Steps:

1. Layout: scale 1, the view the whole screen, cells at `+0x2D`, the box scroll rule.
   Check: a unit test of the scroll rule, and a screenshot.
2. The mini-map: layout, background, chips, cursor, visible frame. Check: the test
   compares each layout's computed size with its background picture, and renders the
   map for a shipped design.
3. Docs, MODLOG, README.

Not planned: the other modes' mini-map cursors (Select Area etc., `FUN_08a2e41c`,
`FUN_08a2e13c`), the area windows' frames, and the cursor's glide (the port keeps its
smoothing on the view).

## Plan: the attack lunge and the leap (done on `melee-lunge`, steps 1-4)

What the game does (Ghidra export; details in `docs/battle.md`, "The attack lunge"):

- The attack scripts (Agrios, body 31): Low 0x24 and High 0x23 have no push at all;
  they move only by planted feet (0x20F) and poses. Far 0x22 pushes up (0x20E, value
  11, 1 frame) and forward (0x200, value 28, 1 frame) together, then waits while the
  body is airborne (0x208 value 0, `FUN_08849248`: `+0xb6ac` != 0).
- A push is value x 67.5 for frames / 30 s; the up push is channel 4 (`+0xb610`,
  `FUN_08849084`). The physics step (`FUN_0884df08`) adds the up channel into the
  acceleration, adds gravity (`+0xb6b4`) only while airborne (`+0xb6ac` = 1), and brakes
  (12/s) only on the ground with no push active. After moving, the body is grounded
  when the ground is within 0.3 of it; leaving that makes it airborne, touching down
  lands it.
- Gravity is per stage: the map's CHLG file (`land/param/mapNN_a.mpp`) word +8 picks a
  `CStageSetup` row (`0x08c39138`, 16 bytes), whose first word picks 117.6, 19.6 or 294
  (`0x08c392c8`).
- No range scaling: Attack (`FUN_08844a88`) only picks the script; the scripts'
  modifiers are 0 (scaled by the OKE's `+0x10`, 100 from the constructor
  `FUN_08858aa4`, no other writer found) or 4 (unscaled).
- The port braked as soon as the 1-frame push ended, kept the OKE on the ground and
  skipped 0x208, so the Far lunge was about a quarter of the game's.

Steps:

1. `oke_script.c`: a height and vertical speed, the 0x20E channel, gravity, the
   airborne flag and its 0.3 landing test on the battle's flat ground, the brake only
   on the ground, 0x208 value 0. `battle_sim`: gravity from the map; the model drawn
   at its height; the melee segment raised by it.
2. `--debug-actions`: a line per frame while an attack runs (position, height,
   velocities, airborne).
3. `chexa-battle-test --lunge`: per chip (Low, High, Far, Auto near and far) the
   distance, the highest point and the time, against values worked out from the
   game's rules.
4. Docs, MODLOG.

Not planned: flight and hovering bodies (`+0xb68c`, the vertical speed clamps
`+0xb694` / `+0xb698`), slopes and terrain heights in the simulation (the ground stays
flat), 0x208 value 1 (waits for weapons).

## Plan: the counter chips (done on `claude/project-thread-r2vkex`, steps 1-4)

What the game does (Ghidra export, `CBattleOke`; details in `docs/battle.md`, "Counters"):

- **Storage.** Each OKE has 8 counters, 32-bit integers at `+0xaf18`, holding the
  value x 100 (so 1.5 is 150). Every write is clamped to -9,999,999 .. 9,999,999.
- **Team channels.** The OKE manager (`scene + 0xd28e0`) has 8 channels per team at
  `+0x38 + team * 0x20 + channel * 4`. Send Counter (0x07, `FUN_08847cd0`) copies
  counter b2 into channel b3 of the sender's team; Receive Counter (0x08,
  `FUN_08847d48`) copies channel b3 into counter b2. The other team has its own 8.
- **Control Counter** (0x06, `FUN_088555ac`): the operand is the 32-bit value in
  bytes 2-5, or counter b6-high when that is below 8; the result goes to counter
  b6-low. Byte 7 is the operation: 0 set, 1 add, 2 subtract, 3 multiply, 4 divide,
  5 whole part, 6 power, 7 absolute, 8 larger, 9 smaller, 10 square root, 11 sin,
  12 cos, 13 tan, 14 arctan (degrees), 15 NOT, 16 AND, 17 OR, 18 XOR. Divide by 0,
  square root of a negative and tan of 90 degrees refuse (0xE, 0xF, 0x10) and leave
  the counter alone.
- **Assess Counter** (0x1A, `FUN_08847c58` + `FUN_08a184f0`): counter b6-low against
  the value (or counter b6-high); byte 7: 0 "at least", 2 "equal", else "at most".
- **Input Counter** (0x05, `FUN_08854c1c`): 44 sources (b3) written x 100 into counter
  b2: team counts, time, random, own and target position / heading / distance / speed,
  HP, heat, fuel ratios, ammo, buttons, the stick, the sight. Sources about the target
  refuse (0xC) without one; source 8 (target number) writes 0 instead.
- **Counter and Lock-On** (0x31, `FUN_088475a0`): counter b2 / 100 - 1 is an OKE
  number; not itself and passing a range check (`FUN_088604e0`, size `+0x9f8c` = 500),
  it becomes the target. Otherwise 0xD.
- **Counter-Type Reticle** (0x28, `FUN_08847b3c`): Move Reticle with the direction from
  counter b2 (clamped +-180 degrees) and the elevation from counter b3 (+-90); b4 = 1
  makes it relative. Needs a readied weapon (0x11).

Steps:

1. `src/game/pgcounter.c`: the counter maths (clamp, Control Counter's 19
   operations, the comparison, the team channels), no battle state, so it can be
   tested without the disc.
2. `battle_sim.c`: the counters and channels in `Oke` / `Battle`, the 7 chips, and
   every Input Counter source the port has state for.
3. Tests: `chexa-counter-test` (no disc: every operation, the clamps, refusals, the
   chip bytes through the interpreter), and `chexa-battle-test --counters` (disc:
   Send/Receive between team-mates and not to the enemy, Input Counter sources,
   Counter and Lock-On, Counter-Type Reticle).
4. Docs (`battle.md`, `coverage.md`, `program-format.md`), MODLOG.

Stays unknown or partial: Input Counter sources whose state the port lacks (fuel,
options 0x20-0x23, the action code 0x10 / 0x15, the sight's elevation); the zero
direction of the heading sources (7, 0x0E) and the world origin for positions; what
`FUN_088604e0` checks exactly (its body is missing from the export).

## Plan: the remaining no-op chips (branch `claude/project-thread-7e9amh`)

Before this branch 11 chips did nothing in battle (`docs/coverage.md`). What the game
does, read from the Ghidra export (`CBattleOke`'s `CPgChipTarget` slots):

- **Determine Remaining** (0x0A, `FUN_088456e4`): b4 picks what to count: 0 the readied
  weapon's rounds (0 with none readied or its mount broken off), 1-5 that slot's
  rounds (0 if broken off), 6 and up the uses left of option slot b4 - 6 (`+0xa2a0`).
  Compared with the 16-bit b2 by the usual three-way test (b5).
- **Assess Target Movement** (0x15, `FUN_08846c94`): needs a lock (`+0x9f74`). b2 0-8
  asks the target's action category (`FUN_0884cee8`; 2 becomes 0x1c, "turning, or a
  turn queued"); 9 its shield option (option type 9) is running; 10 its heat is over
  the limit; 11 it has locked on to this OKE.
- **Assess Target Code** (0x16, `FUN_08846de8`): the target's body id equals b2; b2 0x25
  and up compares the body's class (body table -4) with b2 - 0x25. With no lock, a
  negative b2 (0x80-0xFF) is "true".
- **Assess Target Lock-On Alert** (0x17, `FUN_08846ed0`): how many live OKEs (either
  team) have this OKE as their lock (`FUN_0881f400`), "at least" b2.
- **Assess Target Weapon** (0x18, `FUN_08846f34`): the type (weapon table +0) of the
  target's weapon slot b2 equals b3; b3 15 means any of types 15-18, b3 16 "that
  slot's mount is broken off". Slots past the body's slot count read 0.
- **Assess Line of Fire** (0x19, `FUN_08847320`): a segment from the readied weapon's
  mount bone (or a default bone) to the aim point on the target. b2 0 the ground
  (terrain triangles), 1 another OKE of a team from table `0x08bd7804`, 2 the
  stage's obstacle models, 3 any of them.
- **Change Sight Location** (0x30, `FUN_088471f0`): needs a lock; stores b2 - 1 at
  `+0x9f80`, which the aim point (`FUN_08841a30` -> `FUN_0881efcc`) uses while no
  Attack target is set. `FUN_0881efcc` has no body in the export.
- **Activate Option** (0x2D, `FUN_08844f28`): option slot b2. 10 when no uses are left,
  11 while it still runs; otherwise one use is spent and its timer gains the option
  table's frames / 30 s (`0x08bd600c`). Uses start from `0x08bd5fe0` for each of the
  body's option slots (`FUN_089ed7ac`).
- **Alert** (0x34, `FUN_08848474` -> `FUN_08900e1c`): display type b3 and sound type b2
  (5 = off) for b4 seconds, kept in the OKE's alert object (`+0xb56c`).
- **Change Camera View** (0x33, `FUN_08847dbc`): the battle camera's mode b2 (0-6, 7 =
  the next one) and b3, only for the OKE the camera follows.
- **Set Flying Altitude** (0x2C, slot +0x98): its function is not in the export.

Steps:
1. Judges with full game logic: Determine Remaining, Target Movement, Target Code,
   Lock-On Alert, Target Weapon (one helper for `FUN_0884cee8`'s categories).
2. Activate Option's bookkeeping (uses, timers) so Determine Remaining and Target
   Movement 9 read real numbers. The options' effects stay not done.
3. Line of Fire with what the battle simulation has: OKE hit boxes (flat ground and
   no obstacles, so 0 and 2 never block). Change Sight Location stores its value.
4. Alert and Camera View keep their state for battle.c; nothing is drawn or played
   yet. Set Flying Altitude stays a no-op until flying bodies exist.
5. Tests in a new `chexa-chip-judge-test` (no disc), then docs and MODLOG.

## Plan: the parts list screen in the game's layout (branch `claude/project-thread-oif4f0`)

**Problem.** In the lessons, Chi-Ling's orange box (script op 0x29) points at empty
space on OKE Configuration's parts lists (Hardware → Armor Thickness, CPU, Weapon...).
The box code is right: `scene.c` reads op 0x29's x, y, w, h exactly as the game does
(`CEventScriptWnd` `FUN_088e6e30`), and the numbers come from the disc's lesson scripts.
The screen under it is wrong: `draw_parts` in `oke_menu.c` was a stand-in layout (a
178-wide list with a title and a big info panel on the right).

**What the game does** (`CHardDesignMngr` Initialize, the code at `FUN_088f6748`'s caller;
the windows' own code beside each):

| Window | Class / code | Place on the 480x272 screen |
|---|---|---|
| The list | `CEquipmentSelectWnd` (+0x864), create `FUN_088d91a0`, draw `FUN_088dc490` / `FUN_088db7a4` | (2, 0x18) 0xA4 x 0x8D, frame `bf_swnd2` (part 0x99, border 8); rows 16 px, name at (+0xB, +8 + 16 r), the current part's mark and the cursor 0x98 x 0xC at (+8, +8 + 16 r), 9 rows, a scroll bar at x +0xA4 when 9 or more |
| The weight | +0xD0, create `FUN_089f6500` / `FUN_089f664c`, draw `FUN_089f68a8` | (0x1E0 - 0xBC, 2) 0xBC x 0x1E, parts 0xCA-0xCE; message 0x27 at (+6, +9), the weight at (+0x2E, +8) coloured by its state, "/" at (+0x64, +9), the payload at (+0x6C, +8): the card as it would be with the part under the cursor (`FUN_088dad64`) |
| The specs | +0x114C, create `FUN_088dcb90` / `FUN_088dcd0c`, draw `FUN_088dce10` | (-10, 0x18 + 0x8D) 500 x 0x3E, parts 0xCF-0xD3; the part's name at (+0x24, +5); cell (row, column): label at (+0x12 + 0x60 c, +4 + 0x1A r), number at (+0x12 + 0x60 c, +0x12 + 0x1A r); a text cell's value at (+0x1E + 0x60 c, +0x12 + 0x1A r) in colour 0xA08160 |
| The viewer | `CEquipmentViewerWnd` (+0x1350), `FUN_088de520` | (0x1E0 - 0x80, 0x23) 0x80 x 0x80: the part's picture or the OKE |

The cells per kind: body `FUN_088dceec`, CPU `FUN_088dd15c`, armour `FUN_088dd2c8`,
additional armour `FUN_088dd440`, weapon `FUN_088dd7fc`, option `FUN_088dd534`.

**Steps.**
1. `oke_parts.c`: the numbers the cells need that the port doesn't have yet (body type,
   CPU speed and memory, the armour, additional armour and option tables, a weapon's
   power, launch heat and impact heat), read from the EBOOT as the rest.
2. `oke_menu.c`: `draw_parts` rebuilt as the three windows above; the windows' places
   in one exported layout (`oke_parts_layout`) so a test can read them.
3. `scene.c`: `scene_highlights` runs a script headless and returns its op 0x29 boxes.
4. Test (`oke_parts`, needs the disc): every box of the Armor Thickness, CPU and Weapon
   lessons lands on a window of the layout (edges within 4 px) or on a cell's label and
   number. The old layout fails it.

**Left out / guesses** (listed again in `docs/screens.md`): the viewer window (since
ported, see "the spinning part window" below), the equipment icon before the name, the
ammo window (mode +0x294), the game's number pictures (text instead), the scroll bar's
look. The box (312, 22, 68, 38) of the Armor Thickness lesson ("the weight turns
yellow") isn't on the parts screen: the script shows a slide then ("Armor Overview",
seen on the owner's Windows run), and the box sits on the slide's weight number.

## Plan: the spinning part window on the parts lists (branch `claude/project-thread-klb1pg`)

**Problem.** On OKE Configuration's parts lists PPSSPP shows a small window at the top
right where the part under the cursor turns slowly (the owner's screenshot: a CPU).
The port left it out (see "Left out" above).

**What the game does.** The window is `CEquipmentViewerWnd` (CHardDesignMngr `+0x1350`):

| What | Game code | Value |
|---|---|---|
| Window | create `FUN_088de520`, frame `FUN_088de444` | (0x1E0 - 0x80, 0x23), 0x80 x 0x80 (`FUN_088de5ec`); frame of five pictures, parts 0xD4-0xD8 |
| Which model | SetMode `FUN_088de8e0(kind, id, kind2, id2)`, index `FUN_088dea48` | kind 1 body, 2 CPU, 3 armour, 4 additional armour, 5 weapon, 6 option (callers `FUN_088f3af4`, `FUN_088f3c48`, `FUN_088f3de0`, `FUN_088f45c4`, `FUN_088f4a28`). Index into the 0x60 model names at `0x08c7d3c0` (`parts/hard/gmo/...`): armour id, CPU id + 0xC, additional armour id + 0x13, option id + 0x1A, weapon id + 0x24; id 0 of the last three shows nothing |
| Second model | the same | additional armour (kind 4) also draws the card's armour thickness model (hardware `+0x280`, `FUN_089ed414`) |
| The 3D view | `FUN_088fa2c4` / `FUN_088fa634` (the viewer at `+0xD0`) | viewport at the window + 4, 0x78 x 0x78; CCamera's default 30-degree field; camera 24 back (`-0x3e400000` = -24.0 in the camera matrix) |
| The spin | `FUN_088fa634` | the model matrix: turned 0.47 rad round x (`0x3ef0a3d7`), then by the angle round y; each draw the angle loses the frame's time (`FUN_088deac8` passes it on), wrapping at +-pi. So about 1 rad a second, one turn in 6.3 s |
| Bodies | `FUN_088de5fc`: a design viewer (as `DAT_08c7a860`) in mode 4 | the body under the cursor; pitch -0.4 (`0xbecccccd`), yaw +0.018 each update (`FUN_088fd20c` mode 4), starting from the default framing's (`FUN_088fde78` mode 2); distance = the body's 0x08c7ebb0 word / the third float of `0x08c7e9f0` (3 a body), the look-at height + its second float (`FUN_088fd7f0`); the view at (0x165, 0x28) 0x73 x 0x76 (`FUN_088fb530` modes 4 / 5, x plus the window's slide `+0x1ab64`) |

**Found on the way.** A GMO bone can draw several parts (one 0x804E record each).
`gmo.c` kept only the last, so the part models drew half (hcpu04: only the green ring).

**Steps.**
1. `gmo.c`: a bone draws every part it lists.
2. New `src/game/part_view.c`: the model index, loading (kept while the index stays),
   the spin, drawing in the window's viewport; bodies through `okemodel`.
3. `oke_menu.c`: set the model when the cursor moves, update the spin, draw the frame
   (parts 0xD4-0xD8) and the model on the parts lists.
4. Test `part_view` (needs the disc): the index table against the game's mapping, every
   index loads a model with parts, the spin after a second. Screenshots in the cloud.

**Guesses** (to check against PPSSPP): which way the angle turns the model (the VFPU
rotation sign, as for the OKE view); the order of the two turns; the body's eye (the
export loses the VFPU turn of the offset (0, second float, distance), the port turns it
as `oke_view.c` does) and so how close the body looks (with these numbers it is a
close-up that overflows the window, clipped to it); the body's colours (the card's);
the yaw restarting at 0.45 on each body; no lighting (the game sets a light,
`FUN_08b0f17c`, not ported); the window's inside (PPSSPP shows it dark grey with
stripes; the port's five-piece frame leaves it see-through, the same open question as
the other five-piece windows). Wrapping below -pi is as decompiled (`pi - (a + pi)`,
which flips the sign; the turn jumps by under 0.05 rad), probably a decompiler slip.

## Tests

The tests are small programs in `tests/`, registered with CTest in `CMakeLists.txt`.
They need the game files; without them they print SKIP and exit with 77, which CTest
counts as skipped, not failed.

```sh
cmake --preset m32 && cmake --build --preset m32
ctest --test-dir build/pc-m32                # all of them
ctest --test-dir build/pc-m32 -R battle      # just the battle tests
```

Some examples: `io_disc` (the file layer), `gu_render` (renderer pixels),
`pgchip_all_records` (every shipped OKE program steps without errors),
`battle_presets` and the other `battle_*` tests (headless battles), `savedata_roundtrip`,
`story_steps`, `startup_path`. Each fix should come with a test; see `AGENTS.md`.

## The 32-bit build and Windows

- The build is 32-bit (`-m32`) on purpose: pointers and `long` are 4 bytes, as on
  the PSP, so the game's data structures keep their layout. `tools/setup_pc_deps.sh`
  puts the 32-bit libraries in `.deps/` without root.
- The Windows build is cross-compiled from Linux/WSL with MinGW-w64 by
  `tools/build_windows.sh`, into `dist/chexa-pc-windows/` (the exe, the SDL3 and
  FFmpeg DLLs, `run.bat`). See [windows.md](windows.md).
- Wine runs the Windows build on Linux for quick checks, but it is not proof: Windows
  behaviour is confirmed only by the owner on real Windows.

## Other docs

[startup.md](startup.md), [graphics.md](graphics.md), [screens.md](screens.md),
[battle.md](battle.md), [story.md](story.md), [program-format.md](program-format.md),
[controls.md](controls.md), [windows.md](windows.md), [imports.md](imports.md).
